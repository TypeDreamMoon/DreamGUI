// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Core/Text/DreamGlyphSdf.h"

#if WITH_FREETYPE
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H

// The plugin's own copy of msdfgen, as the single source file that is meant to be included into one
// translation unit -- the same shape SlateCore and the engine's SVGDistanceField module compile. A
// launcher engine has only msdfgen.tps in Engine/Source/ThirdParty/msdfgen, so the pair is generated
// and committed under ThirdParty/ (see ThirdParty/README.md), and DreamGUI.Build.cs puts that folder
// on the include path. MSDFGEN_PARENT_NAMESPACE wraps the library, which is why every call below reads
// msdfgen:: -- SlateCore compiles its own copy of msdfgen for its SDF fonts, and in a monolithic build
// two sets of identically named symbols that are subtly not the same code is worse than a link error.
THIRD_PARTY_INCLUDES_START
#define MSDFGEN_PARENT_NAMESPACE DreamMsdfgen
#include "msdfgen.cpp"
THIRD_PARTY_INCLUDES_END

namespace DreamGlyphSdfLocal
{
	// Corners sharper than ~171 degrees are treated as corners when colouring edges.
	constexpr double CornerAngleThreshold = 3.0;
	constexpr int32 MaxSide = 4096;
	// How far apart, in pixels at the sample size, the rows are that check a reoriented contour's fill.
	constexpr double FillCheckRowPixels = 0.25;
	// At most this many rows per contour: a contour taller than 256 sample pixels is checked more coarsely.
	constexpr int32 MaxFillCheckRowsPerContour = 1024;

	/**
	 * Give inconsistently wound contours one winding, the way Slate does before it generates a field -- but only when that
	 * leaves the glyph's fill alone. msdfgen's orientContours reads each contour's direction off the crossing order along a
	 * scanline, which is the even-odd rule. FreeType, and every other renderer of a TrueType or CFF outline, fills by the
	 * nonzero rule, under which contours may overlap: a composite accent over its base, a CJK stroke across another. There
	 * orientContours can turn a correctly wound contour round, and the overlap becomes a hole (the ogonek of Roboto's
	 * U+0105, a bar of DroidSansFallback's U+C624). Slate pairs it with Skia's overlap removal, which is not here. So the contours are
	 * oriented on a copy, and the copy is kept only when it fills exactly what the original fills under the nonzero rule.
	 * That can only change where a contour was turned round, so that is where it is checked: along rows a quarter of a
	 * sample pixel apart, over each such contour's height. A glyph that only had a contour wound the wrong way, apart from
	 * the others, keeps its fill and is repaired; one whose overlaps would change keeps its own winding.
	 * Returns whether the shape was changed.
	 */
	bool OrientKeepingNonzeroFill(DreamMsdfgen::msdfgen::Shape& InOutShape, double UnitsPerPixel)
	{
		using namespace DreamMsdfgen;
		msdfgen::Shape Oriented = InOutShape;
		Oriented.orientContours();

		// The rows across every contour orientContours turned round. Reversing a contour reverses its edge order, so its
		// first edge is a different edge afterwards.
		TArray<double> Rows;
		const double Step = FillCheckRowPixels * UnitsPerPixel;
		for (int32 ContourIndex = 0; ContourIndex < (int32)InOutShape.contours.size(); ContourIndex++)
		{
			const msdfgen::Contour& Before = InOutShape.contours[ContourIndex];
			const msdfgen::Contour& After = Oriented.contours[ContourIndex];
			if (Before.edges.empty() || After.edges.empty() || Before.edges.front()->point(.5) == After.edges.front()->point(.5))
			{
				continue;
			}
			double Left = 1e240, Bottom = 1e240, Right = -1e240, Top = -1e240;
			Before.bound(Left, Bottom, Right, Top);
			const int32 RowCount = FMath::Clamp((int32)FMath::CeilToDouble((Top - Bottom) / Step), 1, MaxFillCheckRowsPerContour);
			const double RowStep = (Top - Bottom) / RowCount;
			for (int32 Row = 0; Row < RowCount; Row++)
			{
				// Off the integer font units a vertex sits at, so no row runs exactly along one.
				Rows.Add(Bottom + (Row + 0.5618) * RowStep);
			}
		}
		if (Rows.Num() == 0)
		{
			return false;
		}

		const msdfgen::Shape::Bounds Bounds = InOutShape.getBounds();
		const double XFrom = Bounds.l - 1.0;
		const double XTo = Bounds.r + 1.0;
		const double Tolerance = 0.01 * UnitsPerPixel;
		msdfgen::Scanline BeforeLine, AfterLine;
		for (const double Y : Rows)
		{
			InOutShape.scanline(BeforeLine, Y);
			Oriented.scanline(AfterLine, Y);
			if ((XTo - XFrom) - msdfgen::Scanline::overlap(BeforeLine, AfterLine, XFrom, XTo, msdfgen::FILL_NONZERO) > Tolerance)
			{
				return false;
			}
		}
		InOutShape.contours.swap(Oriented.contours);
		return true;
	}

	// How far apart, in sample pixels, the rows are that measure where contours overlap, and at most how many there are.
	constexpr double OverlapRowPixels = 0.5;
	constexpr int32 MaxOverlapRows = 1024;

	/**
	 * Area, in square sample pixels, where two or more contours fill the same point: along rows half a sample pixel apart,
	 * the length over which the nonzero winding is two or more. A glyph drawn the usual way -- one contour per closed shape,
	 * holes wound the other way -- winds 0 or 1 everywhere and measures 0; so does a glyph whose contours only meet.
	 */
	double MeasureOverlapPixels(const DreamMsdfgen::msdfgen::Shape& InShape, double UnitsPerPixel)
	{
		using namespace DreamMsdfgen;
		// One contour can overlap itself as well as another: a stroke that loops back over the one before it.
		const msdfgen::Shape::Bounds Bounds = InShape.getBounds();
		if (!(Bounds.t > Bounds.b))
		{
			return 0.0;
		}
		const int32 RowCount = FMath::Clamp((int32)FMath::CeilToDouble((Bounds.t - Bounds.b) / (OverlapRowPixels * UnitsPerPixel)), 1, MaxOverlapRows);
		const double RowStep = (Bounds.t - Bounds.b) / RowCount;
		TArray<TPair<double, int32>> Crossings;
		double OverlapUnits = 0.0;
		double X[3];
		int Dy[3];
		for (int32 Row = 0; Row < RowCount; Row++)
		{
			// Off the integer font units a vertex sits at, so no row runs exactly along one.
			const double Y = Bounds.b + (Row + 0.5618) * RowStep;
			Crossings.Reset();
			for (const msdfgen::Contour& Contour : InShape.contours)
			{
				for (const msdfgen::EdgeHolder& Edge : Contour.edges)
				{
					const int Count = Edge->scanlineIntersections(X, Dy, Y);
					for (int Index = 0; Index < Count; Index++)
					{
						Crossings.Emplace(X[Index], Dy[Index]);
					}
				}
			}
			Crossings.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
			int32 Winding = 0;
			for (int32 Index = 0; Index < Crossings.Num(); Index++)
			{
				if (Index > 0 && FMath::Abs(Winding) >= 2)
				{
					OverlapUnits += (Crossings[Index].Key - Crossings[Index - 1].Key) * RowStep;
				}
				Winding += Crossings[Index].Value;
			}
		}
		return OverlapUnits / (UnitsPerPixel * UnitsPerPixel);
	}
}
#endif

#if WITH_FREETYPE
namespace DreamGlyphSdfLocal
{
	// The worker and the first draw must agree down to the last texel. Compute the
	// outline bounds, advance and padding once per pass with identical rounding.
	bool Prepare(FT_Outline* Outline, double Scale, float SpreadPixels, float BoldPixels,
		DreamMsdfgen::msdfgen::Shape& Shape, FDreamGlyphSdfResult& Out, DreamMsdfgen::msdfgen::Vector2* Translation = nullptr)
	{
		using namespace DreamMsdfgen;
		if (Outline == nullptr || !(Scale > 0.0) || !FMath::IsFinite(Scale) ||
			!(SpreadPixels > 0.0f) || !FMath::IsFinite(SpreadPixels))
		{
			return false;
		}
		if (Outline->n_points <= 0)
		{
			// Space-like glyph: an advance and nothing to draw.
			return true;
		}
		if (BoldPixels > 0.0f)
		{
			// The outline is unscaled, so its coordinates are plain font units and the strength is too:
			// the 26.6 convention only applies to scaled outlines.
			const double BoldUnits = BoldPixels / Scale;
			FT_Outline_Embolden(Outline, (FT_Pos)FMath::RoundToInt(BoldUnits));
		}

		if (msdfgen::readFreetypeOutline(Shape, Outline, 1.0) != 0 || Shape.contours.empty())
		{
			return false;
		}
		Shape.normalize();
		// The atlas row 0 is the top; msdfgen's bitmaps are bottom-up unless told otherwise.
		Shape.inverseYAxis = true;

		const msdfgen::Shape::Bounds Bounds = Shape.getBounds();
		if (!(Bounds.r > Bounds.l && Bounds.t > Bounds.b))
		{
			return true;//degenerate outline: treat as empty
		}

		const double WidthPx = (Bounds.r - Bounds.l) * Scale + 2.0 * SpreadPixels;
		const double HeightPx = (Bounds.t - Bounds.b) * Scale + 2.0 * SpreadPixels;
		if (!(WidthPx > 0.0 && WidthPx <= MaxSide - 1 && HeightPx > 0.0 && HeightPx <= MaxSide - 1))
		{
			return false;
		}
		Out.Width = FMath::CeilToInt(WidthPx) + 1;
		Out.Height = FMath::CeilToInt(HeightPx) + 1;
		const double SpreadUnits = SpreadPixels / Scale;
		const double PadX = (Out.Width - WidthPx) * 0.5 / Scale;
		const double PadY = (Out.Height - HeightPx) * 0.5 / Scale;
		if (Translation) *Translation = msdfgen::Vector2(-Bounds.l + SpreadUnits + PadX, -Bounds.b + SpreadUnits + PadY);
		Out.Left = (float)((Bounds.l - SpreadUnits - PadX) * Scale);
		Out.Top = (float)((Bounds.t + SpreadUnits + PadY) * Scale);
		return true;
	}

	// The first pass only needs the signed distance near a stroke. Seed the
	// antialiased contour from FreeType's coverage, then propagate its distance
	// with two chamfer sweeps. Keep the outline's sign even where a stem is
	// just one pixel wide. The worker supplies exact corner distances later.
	void MakePreviewField(TArray<uint8>& Mask, int32 Width, int32 Height, float Spread)
	{
		const float Texel = 127.5f / Spread;
		const int32 Axis = FMath::Clamp(FMath::RoundToInt(Texel), 1, 127);
		const int32 Diagonal = FMath::Clamp(FMath::RoundToInt(Texel * 1.41421356f), 1, 180);
		for (uint8& Sample : Mask)
		{
			if (Sample != 0 && Sample != 255)
			{
				const float Distance = (float(Sample) - 127.5f) / 255.f;
				// Match the byte conversion of the bitmap-derived distance field.
				Sample = uint8(FMath::Clamp(127.5f + Distance * Texel, 0.f, 255.f));
			}
		}
		// Across a hard black/white boundary the edge is halfway between two
		// pixel centres. Clamp the contribution from the opposite side there.
		const auto Sweep = [Axis, Diagonal, Width, Height](uint8* Row, int32 Step)
		{
			const int32 Pitch = Width * Step;
			for (int32 Y = 1; Y < Height - 1; ++Y, Row += Pitch)
			{
				uint8* P = Row;
				for (int32 X = 1; X < Width - 1; ++X, P += Step)
				{
					const int32 Current = P[0];
					const int32 A = P[-Step], B = P[-Pitch];
					const int32 C = P[-Pitch - Step], D = P[-Pitch + Step];
					if (Current < 128)
					{
						const int32 Nearest = FMath::Min(127 - Axis / 2, FMath::Max(A, B) - Axis);
						const int32 Corner = FMath::Min(127 - Diagonal / 2, FMath::Max(C, D) - Diagonal);
						P[0] = uint8(FMath::Max3(Current, Nearest, Corner));
					}
					else
					{
						const int32 Nearest = FMath::Max(128 + Axis / 2, FMath::Min(A, B) + Axis);
						const int32 Corner = FMath::Max(128 + Diagonal / 2, FMath::Min(C, D) + Diagonal);
						P[0] = uint8(FMath::Min3(Current, Nearest, Corner));
					}
				}
			}
		};
		if (Width > 2 && Height > 2)
		{
			Sweep(Mask.GetData() + Width + 1, 1);
			Sweep(Mask.GetData() + Mask.Num() - Width - 2, -1);
		}
	}

	bool Load(FT_Face Face, uint32 Index, float Em, float Bold, double& Scale, float& Advance)
	{
		if (!Face || !Face->units_per_EM || !(Em > 0.0f) || !FMath::IsFinite(Em)
			|| FT_Load_Glyph(Face, Index, FT_LOAD_NO_SCALE | FT_LOAD_IGNORE_TRANSFORM | FT_LOAD_NO_HINTING | FT_LOAD_NO_AUTOHINT | FT_LOAD_NO_BITMAP)
			|| Face->glyph->format != FT_GLYPH_FORMAT_OUTLINE)
		{
			return false;
		}
		Scale = double(Em) / Face->units_per_EM;
		Advance = float(Face->glyph->metrics.horiAdvance * Scale) + FMath::Max(0.f, Bold);
		return true;
	}
}
#endif

bool FDreamGlyphSdf::GeneratePreview(FT_FaceRec_* Face, uint32 GlyphIndex, float PixelsPerEm, float SpreadPixels, float BoldPixels, FDreamGlyphSdfResult& Out)
{
	Out = FDreamGlyphSdfResult();
#if !WITH_FREETYPE
	return false;
#else
	double Scale;
	float Advance;
	if (!DreamGlyphSdfLocal::Load(Face, GlyphIndex, PixelsPerEm, BoldPixels, Scale, Advance))
	{
		return false;
	}
	DreamMsdfgen::msdfgen::Shape Shape;
	FT_Outline Outline = Face->glyph->outline;
	TArray<FT_Vector, TInlineAllocator<128>> Points;
	if (Outline.n_points > 0)
	{
		Points.Append(Outline.points, Outline.n_points);
		Outline.points = Points.GetData();
	}
	if (!DreamGlyphSdfLocal::Prepare(&Outline, Scale, SpreadPixels, BoldPixels, Shape, Out))
	{
		return false;
	}
	Out.Advance = Advance;
	if (!Out.Width || !Out.Height) return true;

	// FreeType takes bottom-up 26.6 positions in a top-down mask. Keep its
	// original unscaled point data available to shaping and subsequent loads.
	for (int32 Index = 0; Index < Outline.n_points; ++Index)
	{
		Points[Index].x = FMath::RoundToInt((Outline.points[Index].x * Scale - Out.Left) * 64.);
		Points[Index].y = FMath::RoundToInt((Outline.points[Index].y * Scale + Out.Height - Out.Top) * 64.);
	}
	const int32 Count = Out.Width * Out.Height;
	TArray<uint8> Mask;
	Mask.SetNumZeroed(Count);
	FT_Bitmap Bitmap{};
	Bitmap.width = Out.Width;
	Bitmap.rows = Out.Height;
	Bitmap.pitch = Out.Width;
	Bitmap.pixel_mode = FT_PIXEL_MODE_GRAY;
	Bitmap.num_grays = 256;
	Bitmap.buffer = Mask.GetData();
	if (FT_Outline_Get_Bitmap(Face->glyph->library, &Outline, &Bitmap))
	{
		return false;
	}

	// The regular field shader reads median RGB for the face and A for
	// effects. A scalar field in all four channels works for both paths.
	DreamGlyphSdfLocal::MakePreviewField(Mask, Out.Width, Out.Height, SpreadPixels);
	Out.Pixels.SetNumUninitialized(Count * 4);
	for (int32 I = 0; I < Count; ++I)
	{
		FMemory::Memset(Out.Pixels.GetData() + 4 * I, Mask[I], 4);
	}
	return true;
#endif
}

bool FDreamGlyphSdf::GenerateMTSDF(FT_FaceRec_* Face, uint32 GlyphIndex, float PixelsPerEm, float SpreadPixels, float BoldPixels, FDreamGlyphSdfResult& Out)
{
#if !WITH_FREETYPE
	return false;
#else
	Out = FDreamGlyphSdfResult();
	double Scale;
	float Advance;
	if (!DreamGlyphSdfLocal::Load(Face, GlyphIndex, PixelsPerEm, BoldPixels, Scale, Advance))
	{
		return false;
	}
	const bool bGenerated = GenerateMTSDFFromOutline(&Face->glyph->outline, Scale, SpreadPixels, BoldPixels, Out);
	if (bGenerated)
	{
		Out.Advance = Advance;
	}
	return bGenerated;
#endif
}

bool FDreamGlyphSdf::GenerateMTSDFFromOutline(FT_Outline_* Outline, double UnitsToPixels, float SpreadPixels, float BoldPixels, FDreamGlyphSdfResult& Out)
{
#if !WITH_FREETYPE
	return false;
#else
	using namespace DreamMsdfgen;
	using namespace DreamGlyphSdfLocal;
	Out = FDreamGlyphSdfResult();
	msdfgen::Shape Shape;
	const double Scale = UnitsToPixels;
	msdfgen::Vector2 Translate;
	if (!Prepare(Outline, Scale, SpreadPixels, BoldPixels, Shape, Out, &Translate))
	{
		return false;
	}
	if (!Out.Width || !Out.Height) return true;
	const msdfgen::Shape::Bounds Bounds = Shape.getBounds();
	// A glyph wound the other way round as a whole (PostScript outlines run counter-clockwise) would produce an inside-out
	// field; checked from a point outside the glyph, as Slate does. Reversing every contour leaves the nonzero fill as it is.
	{
		const msdfgen::Point2 OuterPoint(Bounds.l - (Bounds.r - Bounds.l) - 1, Bounds.b - (Bounds.t - Bounds.b) - 1);
		if (msdfgen::SimpleTrueShapeDistanceFinder::oneShotDistance(Shape, OuterPoint) > 0)
		{
			for (msdfgen::Contour& Contour : Shape.contours)
			{
				Contour.reverse();
			}
		}
	}
	// Then contour by contour: a contour wound against the rest -- the dot of an i, say -- would otherwise be read as a
	// hole in nothing and vanish from the field. Only where the fill stays what FreeType fills (see the helper).
	OrientKeepingNonzeroFill(Shape, 1.0 / Scale);
	// Contours that overlap rather than meet: measured on the outline as it will be drawn, so the font can say so. msdfgen's
	// overlap support keeps most of such a glyph, but where strokes cross -- worst where one contour loops back over itself
	// -- its distances, the true one in alpha included, can read the wrong side of the outline: a gap, or a seam along the
	// edge that runs inside the other stroke. No mend of the texels afterwards puts that right; merging the contours before
	// the field is made does, and a font file with its overlaps removed needs nothing.
	Out.OverlapPixels = (float)MeasureOverlapPixels(Shape, 1.0 / Scale);

	const double SpreadUnits = SpreadPixels / Scale;

	msdfgen::edgeColoringInkTrap(Shape, CornerAngleThreshold);

	TArray<float> FloatPixels;
	FloatPixels.SetNumUninitialized(Out.Width * Out.Height * 4);
	TArray<uint8> ErrorCorrectionBuffer;
	ErrorCorrectionBuffer.SetNumZeroed(Out.Width * Out.Height);
	msdfgen::BitmapRef<float, 4> FloatBitmap(FloatPixels.GetData(), Out.Width, Out.Height);
	msdfgen::generateMTSDF(
		FloatBitmap,
		Shape,
		msdfgen::SDFTransformation(msdfgen::Projection(msdfgen::Vector2(Scale), Translate), msdfgen::Range(-SpreadUnits, SpreadUnits)),
		msdfgen::MSDFGeneratorConfig(true, msdfgen::ErrorCorrectionConfig(
			msdfgen::ErrorCorrectionConfig::EDGE_PRIORITY,
			msdfgen::ErrorCorrectionConfig::CHECK_DISTANCE_AT_EDGE,
			msdfgen::ErrorCorrectionConfig::defaultMinDeviationRatio,
			msdfgen::ErrorCorrectionConfig::defaultMinImproveRatio,
			ErrorCorrectionBuffer.GetData())));

	// BGRA in memory (FColor order): the three fields in R, G, B and the true distance in A.
	Out.Pixels.SetNumUninitialized(Out.Width * Out.Height * 4);
	for (int32 i = 0; i < Out.Width * Out.Height; i++)
	{
		const float* Src = FloatPixels.GetData() + i * 4;
		uint8* Dst = Out.Pixels.GetData() + i * 4;
		Dst[0] = msdfgen::pixelFloatToByte(Src[2]);//B
		Dst[1] = msdfgen::pixelFloatToByte(Src[1]);//G
		Dst[2] = msdfgen::pixelFloatToByte(Src[0]);//R
		Dst[3] = msdfgen::pixelFloatToByte(Src[3]);//A
	}
	return true;
#endif
}
