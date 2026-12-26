// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR && WITH_FREETYPE

#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Core/Components/DreamText.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIFontData_DistanceField.h"
#include "Core/DreamUISettings.h"
#include "Core/DreamUITextData.h"
#include "Core/Text/DreamGlyphSdf.h"
#include "Core/Text/DreamTextLayout.h"
#include "Driver/DreamDriverRig.h"
#include "Engine/World.h"

namespace DreamFirstFrameTest
{
	// Reproduce a cold first frame with no synchronous field budget. The worker
	// may finish at any time, but only an explicit drain can change the atlas.
	struct FColdPage
	{
		FDreamDriverRig Rig = FDreamDriverRig::Headless(FIntPoint(1280, 720));
		UDreamUISettings* Settings = GetMutableDefault<UDreamUISettings>();
		TGuardValue<bool> Async{Settings->bAsyncGlyphRasterization, true};
		TGuardValue<bool> Preview{Settings->bImmediateGlyphPreview, true};

		FColdPage()
		{
			UDreamUIFontData_FreeTypeRender::SetAsyncGlyphSyncBudgetOverride(0);
		}

		~FColdPage()
		{
			UDreamUIFontData_FreeTypeRender::SetAsyncGlyphSyncBudgetOverride(-1);
		}

		UDreamUIFontData_DistanceField* Font(const TCHAR* File, bool bEditor = false)
		{
			auto* Result = NewObject<UDreamUIFontData_DistanceField>(Rig.GetWorld());
			Result->SetFontFilePath(FPaths::Combine(FPaths::EngineContentDir(),
				bEditor ? TEXT("Editor/Slate/Fonts") : TEXT("Slate/Fonts"), File), false);
			Result->InitFont();
			Result->PrepareForLayout(0.f);
			return Result;
		}

		UDreamText* Label(UDreamUIFontData_DistanceField* Face, const TCHAR* Value, float Size = 42.f)
		{
			UDreamWidget* Widget = Rig.MakeWidget(TEXT("Title"), nullptr, FVector2D(1040, 110));
			if (!Widget) return nullptr;
			auto* Text = Widget->CreateNewVisual<UDreamText>();
			if (!Text) return nullptr;
			Text->SetFont(Face);
			Text->SetSmallTextRaster(EDreamTextSmallTextRaster::Off);
			Text->SetFontSize(Size);
			Text->SetText(FText::FromString(Value));
			return Text;
		}
	};

	bool WholeLabel(const UDreamText* Text, int32 Count)
	{
		if (!Text) return false;
		const FDreamTextDisplayList& List = Text->GetCacheTextGeometryData().GetDisplayList();
		int32 Emitted = 0;
		for (const auto& Item : List.Items)
		{
			if (Item.Kind != EDreamTextItemKind::Glyph) continue;
			if (Item.Glyph.bPending || !Item.bEmit || Item.Glyph.Width <= 0.f || Item.Glyph.Height <= 0.f) return false;
			++Emitted;
		}
		return !List.bHasPendingGlyphs && Emitted == Count;
	}

	// Read the inner rectangle of the same atlas cell before and after refinement.
	bool ReadCell(UDreamUIFontData_DistanceField* Font, const FDreamUICharData& Data, TArray<uint8>& Bytes)
	{
		FDreamUIFontMemoryInfo Info;
		Font->GetMemoryInfo(Info);
		FDreamUICoverageGlyph Region;
		Region.SliceIndex = Data.SliceIndex;
		Region.MinUV = Data.MinUV;
		Region.Width = FMath::FloorToInt((Data.MaxUV.X - Data.MinUV.X) * Info.AtlasSliceSize);
		Region.Height = FMath::FloorToInt((Data.MaxUV.Y - Data.MinUV.Y) * Info.AtlasSliceSize);
		return Font->GetCoverageGlyphTexelsForTesting(Region, Bytes);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamTextFirstFrameShapeTest,
	"DreamGUI.Text.FirstFrame.PreviewAndFinalUseTheSameOutlineAndProjection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamTextFirstFrameShapeTest::RunTest(const FString&)
{
	using namespace DreamFirstFrameTest;
	FColdPage Page;
	Page.Rig.BindTest(this);
	if (!TestTrue(TEXT("headless canvas"), Page.Rig.IsUsable())) return false;
	auto* Latin = Page.Font(TEXT("Roboto-Regular.ttf"));
	auto* Cjk = Page.Font(TEXT("DroidSansFallback.ttf"));
	for (auto* Font : { Latin, Cjk })
	{
		const uint32 Code = Font == Latin ? uint32('W') : 0x6C49u;
		FDreamUIGlyphKey Key;
		if (!TestTrue(TEXT("resolve a real glyph"), Font->ResolveCodepoint(Code, Key))) return false;
		for (float Bold : { 0.f, 1.5f })
		{
			FDreamGlyphSdfResult First, Final;
			auto* Face = Font->GetFreeTypeFace(Key.FaceIndex);
			if (!TestTrue(TEXT("first pass"), FDreamGlyphSdf::GeneratePreview(Face, Key.GlyphIndex, 64.f, 12.f, Bold, First))
				|| !TestTrue(TEXT("worker pass"), FDreamGlyphSdf::GenerateMTSDF(Face, Key.GlyphIndex, 64.f, 12.f, Bold, Final))) return false;
			TestTrue(TEXT("same cell, origin and advance"), First.Width == Final.Width && First.Height == Final.Height &&
				First.Left == Final.Left && First.Top == Final.Top && First.Advance == Final.Advance);
			if (!TestTrue(TEXT("BGRA bytes"), First.Pixels.Num() > 0 && First.Pixels.Num() == Final.Pixels.Num())) return false;
			int32 Intersection = 0, UnionCount = 0;
			bool bScalar = true;
			for (int32 I = 0; I < First.Pixels.Num(); I += 4)
			{
				const uint8 Sample = First.Pixels[I];
				bScalar &= Sample == First.Pixels[I + 1] && Sample == First.Pixels[I + 2] && Sample == First.Pixels[I + 3];
				const bool A = Sample >= 128, B = Final.Pixels[I + 3] >= 128;
				Intersection += A && B;
				UnionCount += A || B;
			}
			TestTrue(TEXT("all channels usable for both face and effects"), bScalar);
			TestTrue(FString::Printf(TEXT("U+%04X, bold %.1f: matching ink (%d / %d)"), Code, Bold, Intersection, UnionCount),
				UnionCount > 50 && Intersection >= UnionCount * .90);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamTextFirstFrameRefinementTest,
	"DreamGUI.Text.FirstFrame.QueuedLettersAndColdFallbackDrawBeforeDrainAndRefineInPlace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamTextFirstFrameRefinementTest::RunTest(const FString&)
{
	using namespace DreamFirstFrameTest;
	FColdPage Page;
	Page.Rig.BindTest(this);
	if (!TestTrue(TEXT("headless canvas"), Page.Rig.IsUsable())) return false;
	auto* Font = Page.Font(TEXT("Roboto-Regular.ttf"));
	Font->SetFallbackFonts({Page.Font(TEXT("DroidSansFallback.ttf"))});
	const FDreamUICharData Metrics = Font->GetCharData('W', 42.f, false);
	TestTrue(TEXT("a metrics query can enqueue without drawing"), Metrics.bPending && Metrics.Width == 0);
	auto* Text = Page.Label(Font, TEXT("W中文W"));
	if (!TestTrue(TEXT("the first layout draws every character"), WholeLabel(Text, 4))) return false;
	const auto& Cache = Text->GetCacheTextGeometryData();
	const int32 Runs = Cache.GetLayoutRunCount();
	const auto Size = Cache.GetPreferredSize();
	const FDreamUICharData First = Font->GetCharData('W', 42.f, false);
	const FDreamUICharData Second = Font->GetCharData(0x4E2D, 42.f, false);
	TestTrue(TEXT("Latin and fallback are immediately drawable"), !First.bPending && !Second.bPending && Second.FaceIndex == 1);
	TestTrue(TEXT("refinement is still asynchronous"), Font->GetPendingAsyncGlyphCount() >= 3);
	TestEqual(TEXT("the promised advance did not change"), First.XAdvance, Metrics.XAdvance, .05f);
	FDreamUIFontMemoryInfo Before;
	Font->GetMemoryInfo(Before);
	TArray<uint8> Start, End;
	if (!TestTrue(TEXT("preview texels exist"), ReadCell(Font, First, Start))) return false;
	Font->WaitForAsyncGlyphs();
	const FDreamUICharData Ready = Font->GetCharData('W', 42.f, false);
	TestTrue(TEXT("read final cell"), ReadCell(Font, Ready, End));
	TestTrue(TEXT("the full field replaces the scalar preview"), End.Num() == Start.Num() && End != Start);
	TestTrue(TEXT("same atlas location"), Ready.MinUV == First.MinUV && Ready.MaxUV == First.MaxUV && Ready.SliceIndex == First.SliceIndex);
	FDreamUIFontMemoryInfo After;
	Font->GetMemoryInfo(After);
	TestEqual(TEXT("no duplicate cached fields"), After.FieldGlyphs, Before.FieldGlyphs);
	TestTrue(TEXT("same dimensions and no relayout"), Text->GetCacheTextGeometryData().GetLayoutRunCount() == Runs &&
		Text->GetCacheTextGeometryData().GetPreferredSize() == Size);
	Text->SetFontStyle(EDreamUITextFontStyle::Bold);
	Text->SetText(FText::FromString(TEXT("换装新字")));
	TestTrue(TEXT("a label change has no one-frame gap"), WholeLabel(Text, 4));
	Font->WaitForAsyncGlyphs();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamTextFirstFrameResetTest,
	"DreamGUI.Text.FirstFrame.AnOldWorkerDoesNotWriteThroughARepackedCell",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamTextFirstFrameResetTest::RunTest(const FString&)
{
	using namespace DreamFirstFrameTest;
	FColdPage Page;
	Page.Rig.BindTest(this);
	if (!TestTrue(TEXT("headless canvas"), Page.Rig.IsUsable())) return false;
	auto* Font = Page.Font(TEXT("Roboto-Regular.ttf"));
	auto* Text = Page.Label(Font, TEXT("M"));
	if (!TestTrue(TEXT("first allocation"), WholeLabel(Text, 1))) return false;
	Font->FlushGlyphAtlas();
	UDreamUIFontData_FreeTypeRender::SetAsyncGlyphSyncBudgetOverride(MAX_int32);
	Font->PrepareForLayout(0.f);
	const auto Keeper = Font->GetCharData('Q', 42.f, false);
	TArray<uint8> Before, After;
	if (!TestTrue(TEXT("new atlas has its own first cell"), ReadCell(Font, Keeper, Before))) return false;
	Font->WaitForAsyncGlyphs();
	TestTrue(TEXT("a stale worker result cannot overwrite that cell"), ReadCell(Font, Keeper, After) && After == Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamTextFirstFrameOptOutTest,
	"DreamGUI.Text.FirstFrame.OptOutPreservesDeferredInkAndRelayout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamTextFirstFrameOptOutTest::RunTest(const FString&)
{
	using namespace DreamFirstFrameTest;
	FColdPage Page;
	Page.Rig.BindTest(this);
	if (!TestTrue(TEXT("headless canvas"), Page.Rig.IsUsable())) return false;
	Page.Settings->bImmediateGlyphPreview = false;
	auto* Font = Page.Font(TEXT("Roboto-Regular.ttf"));
	auto* Text = Page.Label(Font, TEXT("B"));
	if (!TestNotNull(TEXT("opt-out label"), Text)) return false;
	TestTrue(TEXT("an opted-out page keeps its pending glyphs"), Text->GetCacheTextGeometryData().GetDisplayList().bHasPendingGlyphs);
	Font->WaitForAsyncGlyphs();
	TestTrue(TEXT("deferred ink appears on notification"), WholeLabel(Text, 1));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamTextFirstFrameEmojiTest,
	"DreamGUI.Text.FirstFrame.QueuedColorEmojiDrawsBesideAnUncachedLetter",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamTextFirstFrameEmojiTest::RunTest(const FString&)
{
	using namespace DreamFirstFrameTest;
	const FString Path = FPaths::Combine(FPaths::EngineContentDir(), TEXT("Editor/Slate/Fonts/NotoColorEmoji.ttf"));
	if (!FPaths::FileExists(Path))
	{
		AddInfo(TEXT("Noto Color Emoji is unavailable on this install."));
		return true;
	}
	FColdPage Page;
	Page.Rig.BindTest(this);
	if (!TestTrue(TEXT("headless canvas"), Page.Rig.IsUsable())) return false;
	auto* Font = Page.Font(TEXT("Roboto-Regular.ttf"));
	Font->SetFallbackFonts({ Page.Font(TEXT("NotoColorEmoji.ttf"), true) });
	const auto Queued = Font->GetFaceCharData(1, 0x1F600, 42.f, false);
	TestTrue(TEXT("colour prefetch queued a strike"), Queued.bColor && Queued.bPending);
	auto* Text = Page.Label(Font, TEXT("A\U0001F600"));
	if (!TestTrue(TEXT("the first draw contains both glyphs"), WholeLabel(Text, 2))) return false;
	const auto& Last = Text->GetCacheTextGeometryData().GetDisplayList().Items.Last().Glyph;
	if (!TestTrue(TEXT("the second glyph uses the colour face"), Last.bColor && Last.FaceIndex == 1)) return false;
	const FVector2f UV = Last.MinUV;
	Font->WaitForAsyncGlyphs();
	TestTrue(TEXT("no second colour allocation"), Font->GetFaceCharData(1, 0x1F600, 42.f, false).MinUV == UV);
	return true;
}

#endif
