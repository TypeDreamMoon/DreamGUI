// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Extensions/DreamSpatialCallouts.h"

namespace DreamCalloutTests
{
	FDreamSpatialCallout Point(int32 Id, int32 Priority = 0, double X = 0.)
	{
		FDreamSpatialCallout Input;
		Input.Id = Id;
		Input.Priority = Priority;
		Input.Anchor.X = X;
		return Input;
	}

	FBox2D Bounds(const FDreamSpatialPlacement& P)
	{
		return FBox2D(P.Center - P.Size * .5, P.Center + P.Size * .5);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCalloutPackingTest,
	"DreamGUI.Spatial.Callouts.PriorityPaddingAndStickySlots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCalloutPackingTest::RunTest(const FString& Parameters)
{
	using namespace DreamCalloutTests;
	auto* Solver = NewObject<UDreamSpatialCalloutSolver>();
	FDreamSpatialCalloutSettings Settings;
	Settings.SafeRect = FBox2D({-340.,-200.}, {340.,200.});
	Settings.Reserved.Add(FBox2D({190.,-80.}, {230.,-30.}));
	Settings.Response = 0.f;
	const auto A = Point(20);
	const auto B = Point(10);
	const auto C = Point(30, 1);
	const auto First = Solver->Solve({A, B, C}, Settings, .016f);
	if (!TestEqual(TEXT("Three labels share an anchor"), First.Num(), 3)) return false;
	TestEqual(TEXT("Priority wins"), First[0].Id, 30);
	TestEqual(TEXT("Lower ID breaks ties"), First[1].Id, 10);
	TestTrue(TEXT("Two units of clearance does not meet padding"), First[0].Center.X < 0.);
	for (int32 I = 0; I < First.Num(); ++I)
	{
		const FBox2D Box = Bounds(First[I]);
		TestTrue(TEXT("Fits in safe rect"), Settings.SafeRect.IsInsideOrOn(Box.Min)
			&& Settings.SafeRect.IsInsideOrOn(Box.Max));
		TestFalse(TEXT("Avoids panel"), Settings.Reserved[0].Intersect(Box));
		for (int32 J = 0; J < I; ++J)
			TestFalse(TEXT("Avoids previous labels"), Bounds(First[J]).Intersect(Box));
	}

	Settings.Reserved.Reset();
	const auto Again = Solver->Solve({C, A, B}, Settings, .016f);
	if (!TestEqual(TEXT("Same representatives"), Again.Num(), First.Num())) return false;
	for (int32 I = 0; I < Again.Num(); ++I)
		TestTrue(TEXT("Valid slots survive input reorder and panel removal"), Again[I].Center.Equals(First[I].Center));
	Solver->Reset();
	const auto Cut = Solver->Solve({C}, Settings, 0.f);
	TestTrue(TEXT("Camera cut forgets the side"), Cut.Num() == 1 && Cut[0].Center.Equals(C.PreferredOffset));
	Settings.Reserved.Add(FBox2D({-10000.,-10000.}, {10000.,10000.}));
	TestTrue(TEXT("No room"), Solver->Solve({C}, Settings, .016f).IsEmpty());
	Settings.Reserved.Reset();
	auto Invalid = Point(7, 500);
	Invalid.Size.X = 0.;
	auto Oversized = Point(6, 400);
	Oversized.Size.Y = 500.;
	TestEqual(TEXT("Invalid sizes claim no space"), Solver->Solve({Invalid, Oversized, C}, Settings, .016f).Num(), 1);
	Settings.SafeRect = FBox2D(ForceInit);
	TestTrue(TEXT("No viewport"), Solver->Solve({C}, Settings, .016f).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCalloutClusterTest,
	"DreamGUI.Spatial.Callouts.ClusterAcrossCellsByGroupAndPriority",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCalloutClusterTest::RunTest(const FString& Parameters)
{
	using namespace DreamCalloutTests;
	auto* Solver = NewObject<UDreamSpatialCalloutSolver>();
	FDreamSpatialCalloutSettings Settings;
	Settings.ClusterRadius = 20.f;
	Settings.OccludedOpacity = 0.f;
	auto A = Point(9, 100, -15.);
	auto B = Point(3, 70, 15.);
	auto Bridge = Point(1);
	auto Behind = Point(6, 200, -16.);
	Behind.bOccluded = true;
	A.Group = B.Group = Bridge.Group = Behind.Group = TEXT("Fasteners");
	auto Other = Point(2);
	Other.Group = TEXT("Wheels");
	const auto Results = Solver->Solve({Bridge, Other, A, Behind, B, Bridge}, Settings, .016f);
	if (!TestEqual(TEXT("Two representatives and a separate group"), Results.Num(), 3)) return false;
	TestEqual(TEXT("Hidden target cannot represent its group"), Results[0].Id, 9);
	TestEqual(TEXT("Bridge joins highest priority across X=0 exactly once"), Results[0].Count, 2);
	TestEqual(TEXT("No transitive merge"), Results[1].Count, 1);
	TestEqual(TEXT("Other group survives"), Results[2].Id, 2);
	Settings.ClusterRadius = 0.f;
	TestEqual(TEXT("Clustering is optional"), Solver->Solve({A, Bridge}, Settings, .016f).Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCalloutDampingTest,
	"DreamGUI.Spatial.Callouts.DampingRechecksReservations",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCalloutDampingTest::RunTest(const FString& Parameters)
{
	auto* Solver = NewObject<UDreamSpatialCalloutSolver>();
	FDreamSpatialCalloutSettings Settings;
	Settings.Response = 7.f;
	FDreamSpatialCallout Target;
	Target.PreferredOffset = {100., 0.};
	Target.Size = {60., 20.};
	Solver->Solve({Target}, Settings, .1f);
	Target.Anchor.X = 20.;
	Target.bOccluded = true;
	const auto Moved = Solver->Solve({Target}, Settings, .1f);
	if (!TestEqual(TEXT("Moving label"), Moved.Num(), 1)) return false;
	TestTrue(TEXT("Centre approaches target"), Moved[0].Center.X > 100. && Moved[0].Center.X < 120.);
	TestTrue(TEXT("Opacity approaches occluded value"), Moved[0].Opacity > Settings.OccludedOpacity && Moved[0].Opacity < 1.f);
	Target.Anchor.X = 300.;
	Settings.Reserved.Add(FBox2D({240., -20.}, {270., 20.}));
	const auto Jump = Solver->Solve({Target}, Settings, .1f);
	TestTrue(TEXT("Blocked interpolated point snaps to clear destination"), Jump.Num() == 1 && Jump[0].Center.X == 400.);
	Solver->Solve({}, Settings, .1f);
	Target.Anchor.X = 0.;
	const auto Reused = Solver->Solve({Target}, Settings, .1f);
	TestTrue(TEXT("Removed IDs have no stale history"), Reused.Num() == 1 && Reused[0].Center.X == 100.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCalloutLeaderTest,
	"DreamGUI.Spatial.Callouts.EdgeClampDistanceAndLeaderGeometry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCalloutLeaderTest::RunTest(const FString& Parameters)
{
	auto* Solver = NewObject<UDreamSpatialCalloutSolver>();
	FDreamSpatialCalloutSettings Settings;
	Settings.SafeRect = FBox2D({100., 100.}, {500., 300.});
	Settings.CompactDistance = 600.f;
	Settings.MaxDistance = 1000.f;
	Settings.FadeDistance = 200.f;
	Settings.OccludedOpacity = .4f;
	FDreamSpatialCallout Input;
	Input.Anchor = {700., 300.};
	Input.Distance = 900.f;
	Input.bOccluded = true;
	const auto Results = Solver->Solve({Input}, Settings, 0.f);
	if (!TestEqual(TEXT("One edge marker"), Results.Num(), 1)) return false;
	const auto& Label = Results[0];
	TestTrue(TEXT("Preserves direction from safe centre"), Label.bOffscreen && Label.Anchor.Equals({500., 250.}));
	TestTrue(TEXT("Compact size"), Label.bCompact && Label.Size.Equals(Settings.CompactSize));
	TestTrue(TEXT("Halfway through fade, behind surface"), Label.bDashed && FMath::IsNearlyEqual(Label.Opacity, .2f));
	const auto Box = DreamCalloutTests::Bounds(Label);
	TestTrue(TEXT("Port sits on the edge"), Box.IsInsideOrOn(Label.Port) && !Box.IsInside(Label.Port));
	TestFalse(TEXT("Elbow stays outside"), Box.IsInsideOrOn(Label.Elbow));

	const FVector2D Origin(300., 200.);
	const FColor Tint(255, 170, 90, 200);
	const auto Items = Solver->MakeLeaderItems(Results, 2., Tint, Origin, true);
	if (!TestTrue(TEXT("Dashed polyline"), Items.Num() > 2)) return false;
	const auto& First = Items[0];
	TestEqual(TEXT("Modulated leader alpha"), int32(First.Color.A), 40);
	TestTrue(TEXT("Canvas to batch coordinates"), First.LocalTransform.TransformPosition(
		FVector(0., -First.Size.X * .5, 0.)).Equals({0., 200., -50.}, 1.e-6));
	FDreamSpatialPlacement Long = Label;
	Long.Anchor = {-50000., 0.};
	Long.Elbow = {0., 0.};
	Long.Port = {0., 50000.};
	FDreamWorldGuide LongGuide;
	Long.AppendLeader(LongGuide, 2., Tint);
	TestTrue(TEXT("Long dashes have a fixed budget"), LongGuide.GetItems().Num() > 0 && LongGuide.GetItems().Num() <= 130);
	Settings.bDashOccluded = false;
	const auto Solid = Solver->Solve({Input}, Settings, 0.f);
	FDreamWorldGuide Guide(70);
	if (Solid.Num() == 1) Solid[0].AppendLeader(Guide, 2., Tint);
	TestTrue(TEXT("Two strokes join an existing guide"), Guide.GetItems().Num() == 2 && Guide.GetItems()[1].Id == 71);
	Settings.bClampOffscreen = false;
	TestTrue(TEXT("Off-screen culling"), Solver->Solve({Input}, Settings, 0.f).IsEmpty());
	Input.Anchor = Origin;
	Input.Distance = Settings.MaxDistance;
	TestTrue(TEXT("Far culling"), Solver->Solve({Input}, Settings, 0.f).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCalloutSparseTest,
	"DreamGUI.Spatial.Callouts.SparseTargetsSkipDistantRectangles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCalloutSparseTest::RunTest(const FString& Parameters)
{
	auto* Solver = NewObject<UDreamSpatialCalloutSolver>();
	FDreamSpatialCalloutSettings Settings;
	Settings.SafeRect = FBox2D({0., 0.}, {32768., 32768.});
	Settings.ClusterRadius = 50.f;
	TArray<FDreamSpatialCallout> Inputs;
	for (int32 I = 0; I < 4096; ++I)
	{
		auto& Input = Inputs.AddDefaulted_GetRef();
		Input.Id = I;
		Input.Group = TEXT("Survey");
		Input.Anchor = FVector2D(256. + 512. * (I % 64), 256. + 512. * (I / 64));
	}
	const auto Results = Solver->Solve(Inputs, Settings, .016f);
	TestEqual(TEXT("Every isolated label fits"), Results.Num(), Inputs.Num());
	TestTrue(TEXT("Only local rectangle checks"), Solver->GetLastOverlapTests() < Inputs.Num() * 4);
	return true;
}

#endif
