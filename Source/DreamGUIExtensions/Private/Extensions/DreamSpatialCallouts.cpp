// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Extensions/DreamSpatialCallouts.h"

namespace DreamCalloutLocal
{
	bool UsableBox(const FBox2D& Box)
	{
		return Box.bIsValid && FMath::IsFinite(Box.Min.SizeSquared()) && FMath::IsFinite(Box.Max.SizeSquared())
			&& Box.Min.X < Box.Max.X && Box.Min.Y < Box.Max.Y;
	}

	FIntPoint Cell(FVector2D Point, FVector2D Span)
	{
		// Leave room for neighbour offsets and differences even for very small cluster radii.
		return FIntPoint(FMath::FloorToInt32(FMath::Clamp(Point.X / Span.X, -1.e9, 1.e9)),
			FMath::FloorToInt32(FMath::Clamp(Point.Y / Span.Y, -1.e9, 1.e9)));
	}

	// Each label covers a bounded number of cells. Large reserved panels stay in a separate list
	// so that a single full-screen exclusion cannot allocate a grid the size of the viewport.
	struct FOccupancy
	{
		FVector2D Span;
		TArray<FBox2D> Boxes;
		TMultiMap<FIntPoint, int32> Cells;
		TArray<int32> Large;
		int64 Tests = 0;

		void Add(const FBox2D& Box)
		{
			const int32 Index = Boxes.Add(Box);
			const FIntPoint A = Cell(Box.Min, Span);
			const FIntPoint B = Cell(Box.Max, Span);
			if (B.X - A.X > 16 || B.Y - A.Y > 16)
			{
				Large.Add(Index);
				return;
			}
			for (int32 Y = A.Y; Y <= B.Y; ++Y)
				for (int32 X = A.X; X <= B.X; ++X)
					Cells.Add(FIntPoint(X, Y), Index);
		}

		bool Free(const FBox2D& Box)
		{
			auto Overlaps = [&](int32 Index)
			{
				++Tests;
				const FBox2D& Other = Boxes[Index];
				return Box.Min.X < Other.Max.X && Box.Max.X > Other.Min.X
					&& Box.Min.Y < Other.Max.Y && Box.Max.Y > Other.Min.Y;
			};
			for (int32 Index : Large)
				if (Overlaps(Index)) return false;

			const FIntPoint A = Cell(Box.Min, Span);
			const FIntPoint B = Cell(Box.Max, Span);
			for (int32 Y = A.Y; Y <= B.Y; ++Y)
			{
				for (int32 X = A.X; X <= B.X; ++X)
				{
					const FIntPoint Key(X, Y);
					for (auto It = Cells.CreateConstKeyIterator(Key); It; ++It)
						if (Overlaps(It.Value())) return false;
				}
			}
			return true;
		}
	};

	struct FClusters
	{
		using FClusterKey = TPair<FName, FIntPoint>;
		TMultiMap<FClusterKey, int32> Winners;

		// Join the highest priority representative in range. Never depend on hash iteration order.
		bool Join(FName Group, FVector2D Anchor, double Radius, TArray<FDreamSpatialPlacement>& Results) const
		{
			const FIntPoint Base = Cell(Anchor, FVector2D(Radius, Radius));
			int32 Best = INDEX_NONE;
			for (int32 Y = -1; Y <= 1; ++Y)
			{
				for (int32 X = -1; X <= 1; ++X)
				{
					const FClusterKey Key(Group, Base + FIntPoint(X, Y));
					for (auto It = Winners.CreateConstKeyIterator(Key); It; ++It)
					{
						const int32 Index = It.Value();
						if ((Best == INDEX_NONE || Index < Best)
							&& (Results[Index].Anchor - Anchor).SizeSquared() <= Radius * Radius)
							Best = Index;
					}
				}
			}
			if (Best == INDEX_NONE) return false;
			++Results[Best].Count;
			return true;
		}
	};

	struct FCandidate
	{
		int32 Index;
		FDreamSpatialPlacement Label;
	};

	bool Prepare(const FDreamSpatialCallout& Input, const FDreamSpatialCalloutSettings& Settings,
		FDreamSpatialPlacement& Label)
	{
		if (!FMath::IsFinite(Input.Anchor.SizeSquared()) || !FMath::IsFinite(Input.PreferredOffset.SizeSquared())
			|| !FMath::IsFinite(Input.Distance) || Input.Distance < 0.f) return false;

		Label.Id = Input.Id;
		Label.Opacity = Input.bOccluded ? FMath::Clamp(Settings.OccludedOpacity, 0.f, 1.f) : 1.f;
		if (Settings.MaxDistance > 0.f)
		{
			if (Input.Distance >= Settings.MaxDistance) return false;
			if (Settings.FadeDistance > 0.f)
				Label.Opacity *= FMath::Min(1.f, (Settings.MaxDistance - Input.Distance)
					/ FMath::Min(Settings.FadeDistance, Settings.MaxDistance));
		}
		if (Label.Opacity <= 0.f) return false;

		Label.bDashed = Input.bOccluded && Settings.bDashOccluded;
		Label.bCompact = Settings.CompactDistance > 0.f && Input.Distance >= Settings.CompactDistance;
		Label.Size = Label.bCompact ? Settings.CompactSize : Input.Size;
		const FBox2D& Safe = Settings.SafeRect;
		if (Label.Size.ContainsNaN() || Label.Size.GetMin() <= 0.
			|| Label.Size.X > Safe.GetSize().X || Label.Size.Y > Safe.GetSize().Y) return false;

		Label.Anchor = Input.Anchor;
		Label.bOffscreen = !Safe.IsInsideOrOn(Input.Anchor);
		if (Label.bOffscreen)
		{
			if (!Settings.bClampOffscreen) return false;
			const FVector2D Ray = Input.Anchor - Safe.GetCenter();
			const FVector2D Half = Safe.GetExtent();
			const double Scale = FMath::Max(FMath::Abs(Ray.X) / Half.X, FMath::Abs(Ray.Y) / Half.Y);
			Label.Anchor = Safe.GetClosestPointTo(Safe.GetCenter() + Ray / Scale);
		}
		return true;
	}

	void Connect(FDreamSpatialPlacement& Label)
	{
		const FVector2D ToAnchor = Label.Anchor - Label.Center;
		const FVector2D Half = Label.Size * .5;
		const FVector2D Gap = ToAnchor.GetAbs() - Half;
		const FVector2D Normal = Gap.X >= Gap.Y ? FVector2D(FMath::Sign(ToAnchor.X), 0.)
			: FVector2D(0., FMath::Sign(ToAnchor.Y));
		Label.Port = Label.Center + Half * Normal;
		Label.Elbow = Label.Port + Normal * FMath::Min(32., Gap.GetMax() * .5);
	}

	int32 Place(FDreamSpatialPlacement& Label, const FBox2D& Safe, FOccupancy& Grid,
		FVector2D Preferred, FVector2D OldCenter, int32 OldSlot, double Alpha)
	{
		const FVector2D Half = Label.Size * .5;
		const FBox2D Centers(Safe.Min + Half, Safe.Max - Half);
		const double X = Preferred.X;
		const double Y = Preferred.Y;
		const double W = Half.X + 24.;
		const double H = Half.Y + 24.;
		const FVector2D Slots[] = {
			{X, Y}, {-X, Y}, {X, -Y}, {-X, -Y},
			{W, 0.}, {-W, 0.}, {0., H}, {0., -H},
			{W, H}, {-W, H}, {W, -H}, {-W, -H},
			{W, 3.*H}, {-W, 3.*H}, {W, -3.*H}, {-W, -3.*H}
		};
		auto Available = [&](FVector2D Center)
		{
			const FBox2D Box(Center - Half, Center + Half);
			return !Box.IsInsideOrOn(Label.Anchor) && Grid.Free(Box);
		};
		// First try last frame's slot relative to the new anchor. An interpolated point must
		// pass the same tests as its destination, including after a change of label size.
		const int32 FirstAttempt = OldSlot == INDEX_NONE ? 0 : -1;
		for (int32 Attempt = FirstAttempt; Attempt < int32(UE_ARRAY_COUNT(Slots)); ++Attempt)
		{
			if (Attempt == OldSlot) continue;
			const int32 Slot = Attempt < 0 ? OldSlot : Attempt;
			const FVector2D Target = Centers.GetClosestPointTo(Label.Anchor + Slots[Slot]);
			if (!Available(Target)) continue;
			Label.Center = Target;
			if (OldSlot != INDEX_NONE && Alpha < 1.)
			{
				const FVector2D Damped = Centers.GetClosestPointTo(FMath::Lerp(OldCenter, Target, Alpha));
				if (Available(Damped)) Label.Center = Damped;
			}
			Connect(Label);
			return Slot;
		}
		return INDEX_NONE;
	}
}

TArray<FDreamSpatialPlacement> UDreamSpatialCalloutSolver::Solve(const TArray<FDreamSpatialCallout>& Inputs,
	const FDreamSpatialCalloutSettings& Settings, float DeltaSeconds)
{
	using namespace DreamCalloutLocal;
	if (!UsableBox(Settings.SafeRect) || !FMath::IsFinite(Settings.Padding)
		|| !FMath::IsFinite(Settings.ClusterRadius) || !FMath::IsFinite(Settings.CompactDistance)
		|| !FMath::IsFinite(Settings.MaxDistance) || !FMath::IsFinite(Settings.FadeDistance)
		|| !FMath::IsFinite(Settings.OccludedOpacity) || !FMath::IsFinite(Settings.Response)
		|| !FMath::IsFinite(DeltaSeconds))
	{
		Reset();
		return {};
	}

	TArray<FCandidate> Candidates;
	Candidates.Reserve(Inputs.Num());
	FVector2D Largest = FVector2D::ZeroVector;
	for (int32 I = 0; I < Inputs.Num(); ++I)
	{
		FCandidate Candidate;
		Candidate.Index = I;
		if (!Prepare(Inputs[I], Settings, Candidate.Label)) continue;
		Largest = Largest.ComponentMax(Candidate.Label.Size);
		Candidates.Add(Candidate);
	}
	Candidates.Sort([&](const FCandidate& A, const FCandidate& B)
	{
		const auto& First = Inputs[A.Index];
		const auto& Second = Inputs[B.Index];
		if (First.Priority != Second.Priority) return First.Priority > Second.Priority;
		return First.Id == Second.Id ? A.Index < B.Index : First.Id < Second.Id;
	});

	const double Padding = FMath::Max(0.f, Settings.Padding);
	FOccupancy Grid;
	Grid.Span = (Largest * .25 + FVector2D(Padding, Padding)).ComponentMax(FVector2D(128., 64.));
	for (const FBox2D& Box : Settings.Reserved)
		if (UsableBox(Box)) Grid.Add(Box.ExpandBy(Padding));

	const double Radius = Settings.ClusterRadius;
	const double Alpha = Settings.Response <= 0.f ? 1.
		: 1. - FMath::Exp(-double(Settings.Response) * FMath::Max(DeltaSeconds, 0.f));
	FClusters Clusters;
	TArray<FDreamSpatialPlacement> Results;
	TMap<int32, FHistory> Next;
	TSet<int32> Seen;
	Seen.Reserve(Candidates.Num());
	for (FCandidate& Candidate : Candidates)
	{
		const auto& Input = Inputs[Candidate.Index];
		FDreamSpatialPlacement& Label = Candidate.Label;
		bool bDuplicate;
		Seen.Add(Label.Id, &bDuplicate);
		if (bDuplicate) continue;

		const bool bCluster = Radius > 0. && !Input.Group.IsNone();
		if (bCluster && Clusters.Join(Input.Group, Label.Anchor, Radius, Results)) continue;

		const FHistory* Old = Previous.Find(Label.Id);
		const int32 Slot = Place(Label, Settings.SafeRect, Grid, Input.PreferredOffset,
			Old ? Old->Center : FVector2D::ZeroVector, Old ? Old->Slot : INDEX_NONE, Alpha);
		if (Slot == INDEX_NONE) continue;

		if (Old) Label.Opacity = FMath::Lerp(Old->Opacity, Label.Opacity, float(Alpha));
		const FVector2D Extent = Label.Size * .5 + FVector2D(Padding, Padding);
		Grid.Add(FBox2D(Label.Center - Extent, Label.Center + Extent));
		Next.Add(Label.Id, FHistory{Label.Center, Label.Opacity, Slot});
		const int32 Index = Results.Add(Label);
		if (bCluster)
			Clusters.Winners.Add(FClusters::FClusterKey(Input.Group, Cell(Label.Anchor, FVector2D(Radius, Radius))), Index);
	}
	LastOverlapTests = Grid.Tests;
	Previous = MoveTemp(Next);
	return Results;
}

void UDreamSpatialCalloutSolver::Reset()
{
	Previous.Reset();
	LastOverlapTests = 0;
}

void FDreamSpatialPlacement::AppendLeader(FDreamWorldGuide& Guide, double Thickness, FColor Tint,
	FVector2D Origin, bool bFlipY) const
{
	if (!FMath::IsFinite(Opacity) || Opacity <= 0.f || Origin.ContainsNaN()) return;
	Tint.A = uint8(FMath::RoundToInt(Tint.A * FMath::Min(Opacity, 1.f)));
	if (!Tint.A) return;
	const FVector2D Scale(1., bFlipY ? -1. : 1.);
	const FVector2D Points[] = { (Anchor - Origin) * Scale, (Elbow - Origin) * Scale, (Port - Origin) * Scale };
	const double Total = (Points[1] - Points[0]).Size() + (Points[2] - Points[1]).Size();
	if (!FMath::IsFinite(Total)) return;
	// Carry the dash phase across the bend. Stretch long patterns to cap the number of strokes.
	constexpr int32 MaxPeriods = 128;
	const double Period = FMath::Max(10., Total / MaxPeriods);
	double Travel = 0.;
	for (int32 I = 0; I < 2; ++I)
	{
		const FVector2D Start = Points[I];
		const FVector2D End = Points[I + 1];
		if (!bDashed)
		{
			Guide.Stroke(Start, End, Thickness, Tint);
			continue;
		}
		const double Length = (End - Start).Size();
		if (Length <= UE_DOUBLE_SMALL_NUMBER) continue;
		const FVector2D Direction = (End - Start) / Length;
		const double Phase = FMath::Fmod(Travel, Period);
		for (int32 Dash = 0; Dash <= MaxPeriods; ++Dash)
		{
			const double D = Dash * Period - Phase;
			if (D >= Length) break;
			const double From = FMath::Max(D, 0.);
			const double To = FMath::Min(D + Period * .6, Length);
			if (To > From) Guide.Stroke(Start + Direction * From, Start + Direction * To, Thickness, Tint);
		}
		Travel += Length;
	}
}

TArray<FDreamWorldBatchItem> UDreamSpatialCalloutSolver::MakeLeaderItems(
	const TArray<FDreamSpatialPlacement>& Placements, double Thickness, FColor Tint, FVector2D Origin, bool bFlipY) const
{
	FDreamWorldGuide Guide;
	for (const FDreamSpatialPlacement& Label : Placements)
		Label.AppendLeader(Guide, Thickness, Tint, Origin, bFlipY);
	return Guide.GetItems();
}
