// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Components/SplineComponent.h"
#include "Extensions/DreamSpatialInteractionComponent.h"
#include "Extensions/DreamSpatialLayout.h"

namespace DreamSpatialLayoutTests
{
	static UDreamSpatialInteractionComponent* MakeZones(int32 Count)
	{
		auto* Component = NewObject<UDreamSpatialInteractionComponent>();
		Component->Zones.SetNum(Count);
		for (int32 I = 0; I < Count; ++I) Component->Zones[I].Id = FName(*FString::Printf(TEXT("Zone%d"), I));
		return Component;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialLayoutGridTest,
	"DreamGUI.Spatial.Layout.GridPreviewMatchesAppliedZonesUnderNonUniformScale",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialLayoutGridTest::RunTest(const FString& Parameters)
{
	auto* Component = DreamSpatialLayoutTests::MakeZones(5);
	const FTransform Frame(FRotator(0., 90., 0.), FVector(100., 200., 300.), FVector(2., 3., 4.));
	Component->SetWorldTransform(Frame);
	Component->Zones[0].Anchor.Scale3D = FVector(.5, 2., .5);
	Component->Zones[0].Action = TEXT("Interact");
	Component->Zones[4].bEnabled = false;
	FDreamSpatialLayoutSettings S;
	S.Columns = 3;
	S.Spacing = FVector2D(20., 10.);
	S.Center = FVector(10., 0., 0.);
	FString Error;
	TArray<FTransform> Preview;
	if (!TestTrue(TEXT("preview"), UDreamSpatialLayoutLibrary::ComputeSpatialLayout(Component, S, Preview, Error)) ||
		!TestEqual(TEXT("all zones"), Preview.Num(), 5)) return false;
	TestTrue(TEXT("no mutation"), Component->Zones[0].Anchor.LocalPosition.IsZero());
	TestTrue(TEXT("target axes in centimetres"), Preview[0].GetLocation().Equals(FVector(120., 210., 305.), 1.e-5));
	TestTrue(TEXT("partial row centred"), Preview[4].GetLocation().Equals(FVector(90., 210., 295.), 1.e-5));
	TestTrue(TEXT("pre-existing world scale"), Preview[0].GetScale3D().Equals(FVector(1., 6., 2.)));
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		if (!TestTrue(TEXT("apply"), UDreamSpatialLayoutLibrary::ApplySpatialLayout(Component, S, Error))) return false;
		for (int32 I = 0; I < Preview.Num(); ++I)
		{
			FTransform Actual;
			TestTrue(TEXT("same placement on each apply"),
				Component->GetZoneWorldTransform(I, Actual) && Actual.Equals(Preview[I], 1.e-5));
		}
	}
	TestEqual(TEXT("command unchanged"), Component->Zones[0].Action, FName(TEXT("Interact")));
	TestFalse(TEXT("disabled stays disabled"), Component->Zones[4].bEnabled);
	S.Columns = -1;
	TestFalse(TEXT("negative columns"), UDreamSpatialLayoutLibrary::ComputeSpatialLayout(Component, S, Preview, Error));
	TestTrue(TEXT("explanation"), !Error.IsEmpty());
	TestEqual(TEXT("kept preview"), Preview.Num(), 5);
	TestFalse(TEXT("missing component"), UDreamSpatialLayoutLibrary::ApplySpatialLayout(nullptr, S, Error));
	S.Columns = 3;
	S.Spacing.X = TNumericLimits<double>::Max();
	TestFalse(TEXT("unrepresentable grid"), UDreamSpatialLayoutLibrary::ApplySpatialLayout(Component, S, Error));
	Component->Zones.Reset();
	TestFalse(TEXT("empty array"), UDreamSpatialLayoutLibrary::ApplySpatialLayout(Component, S, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialLayoutCurvesTest,
	"DreamGUI.Spatial.Layout.SignedArcsSeamsLatitudeAndHelixHeight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialLayoutCurvesTest::RunTest(const FString& Parameters)
{
	auto* Component = DreamSpatialLayoutTests::MakeZones(4);
	FDreamSpatialLayoutSettings S;
	S.Radius = 100.;
	S.StartAngle = 0.;
	S.SweepAngle = -360.;
	S.Spacing.Y = 20.;
	FString Error;
	TArray<FTransform> P;
	auto Preview = [&](EDreamSpatialLayout Layout)
	{
		S.Layout = Layout;
		return TestTrue(TEXT("valid curve"), UDreamSpatialLayoutLibrary::ComputeSpatialLayout(Component, S, P, Error)) &&
			TestEqual(TEXT("curve count"), P.Num(), Component->Zones.Num());
	};

	if (!Preview(EDreamSpatialLayout::Radial)) return false;
	TestTrue(TEXT("clockwise from right"), P[1].GetLocation().Equals(FVector(0., 0., -100.), 1.e-5));
	TestTrue(TEXT("closed arc has no seam duplicate"), P[3].GetLocation().Equals(FVector(0., 0., 100.), 1.e-5));

	S.SweepAngle = 90.;
	S.Columns = 2;
	if (!Preview(EDreamSpatialLayout::Cylinder)) return false;
	TestTrue(TEXT("open arc ends"), P[0].GetLocation().Equals(FVector(100., 0., 10.), 1.e-5) &&
		P[3].GetLocation().Equals(FVector(0., 100., -10.), 1.e-5));
	TestTrue(TEXT("front faces axis"), P[3].GetRotation().GetAxisX().Equals(FVector::RightVector, 1.e-5));

	S.LatitudeSpan = 60.;
	S.bFlipFacing = true;
	if (!Preview(EDreamSpatialLayout::Sphere)) return false;
	TestTrue(TEXT("latitudes"), FMath::IsNearlyEqual(P[0].GetLocation().Z, 50., 1.e-5) &&
		FMath::IsNearlyEqual(P[3].GetLocation().Z, -50., 1.e-5));
	for (const FTransform& Pose : P)
		TestTrue(TEXT("front faces out"), Pose.GetLocation().Equals(-Pose.GetRotation().GetAxisX() * S.Radius, 1.e-5));
	S.LatitudeSpan = 180.;
	TestFalse(TEXT("avoid stacked poles"), UDreamSpatialLayoutLibrary::ApplySpatialLayout(Component, S, Error));

	S.SweepAngle = 720.;
	if (!Preview(EDreamSpatialLayout::Helix)) return false;
	TestTrue(TEXT("two full turns with distinct heights"), P[0].GetLocation().Equals(FVector(100., 0., -30.), 1.e-5) &&
		P[3].GetLocation().Equals(FVector(100., 0., 30.), 1.e-5));
	Component->Zones.SetNum(1);
	S.StartAngle = -45.;
	S.SweepAngle = 90.;
	if (!Preview(EDreamSpatialLayout::Cylinder)) return false;
	TestTrue(TEXT("singleton uses arc midpoint"), P[0].GetLocation().Equals(FVector(100., 0., 0.), 1.e-5));
	S.Radius = 0.;
	TestFalse(TEXT("invalid radius"), UDreamSpatialLayoutLibrary::ApplySpatialLayout(Component, S, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialLayoutSplineTest,
	"DreamGUI.Spatial.Layout.SplineUsesArcDistanceAndRetainsItsBinding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialLayoutSplineTest::RunTest(const FString& Parameters)
{
	auto* Component = DreamSpatialLayoutTests::MakeZones(3);
	FDreamSpatialLayoutSettings S;
	S.Layout = EDreamSpatialLayout::Spline;
	FString Error;
	TestFalse(TEXT("missing spline"), UDreamSpatialLayoutLibrary::ApplySpatialLayout(Component, S, Error));
	auto* Spline = NewObject<USplineComponent>();
	Spline->SetWorldScale3D(FVector(1., 3., 2.));
	S.Center.Z = 8.;
	Spline->SetSplinePoints({ FVector::ZeroVector, FVector(200., 0., 0.) }, ESplineCoordinateSpace::Local);
	Component->TargetComponent = Spline;
	if (!TestTrue(TEXT("implicit target spline"), UDreamSpatialLayoutLibrary::ApplySpatialLayout(Component, S, Error)))
		return false;
	TestTrue(TEXT("cleared previous error"), Error.IsEmpty());
	const FDreamSpatialAnchor& Middle = Component->Zones[1].Anchor;
	TestTrue(TEXT("live attachment"), Middle.Mode == EDreamSpatialAnchorMode::Spline);
	TestTrue(TEXT("middle at half distance"), FMath::IsNearlyEqual(Middle.SplineDistance, 100., .01));
	FTransform Pose;
	TestTrue(TEXT("panel right follows tangent"), Component->GetZoneWorldTransform(1, Pose) &&
		Pose.GetRotation().GetAxisY().Equals(FVector::ForwardVector, 1.e-5));
	TestTrue(TEXT("open end included, offset in world centimetres"), Component->GetZoneWorldTransform(2, Pose) &&
		Pose.GetLocation().Equals(FVector(200., 0., 8.), .01));

	Spline->SetSplinePoints({ FVector::ZeroVector, FVector(200., 0., 0.), FVector(200., 150., 0.) },
		ESplineCoordinateSpace::Local);
	Spline->SetClosedLoop(true);
	if (!TestTrue(TEXT("closed loop"), UDreamSpatialLayoutLibrary::ApplySpatialLayout(Component, S, Error))) return false;
	TestTrue(TEXT("closed end excluded"), FMath::IsNearlyEqual(Component->Zones[2].Anchor.SplineDistance,
		double(Spline->GetSplineLength()) * 2. / 3., .01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialLayoutProjectionTest,
	"DreamGUI.Spatial.Layout.MeshProjectionIsAtomicAndKeepsTheHitTriangle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialLayoutProjectionTest::RunTest(const FString& Parameters)
{
	auto* Component = DreamSpatialLayoutTests::MakeZones(2);
	FDreamSpatialLayoutSettings S;
	S.Layout = EDreamSpatialLayout::MeshSurface;
	S.SurfaceSnapshot = NewObject<UDreamSpatialSurfaceSnapshot>();
	S.Spacing.X = 20.;
	S.SurfaceOffset = 2.;
	const TArray<FVector> Points = { FVector(5., -20., -20.), FVector(5., 20., -20.),
		FVector(5., 20., 20.), FVector(5., -20., 20.) };
	if (!TestTrue(TEXT("rigid quad"), S.SurfaceSnapshot->BuildTriangles(Points, { 0, 1, 2, 0, 2, 3 }, {}))) return false;
	FString Error;
	if (!TestTrue(TEXT("project"), UDreamSpatialLayoutLibrary::ApplySpatialLayout(Component, S, Error))) return false;
	TestTrue(TEXT("triangle binding"), Component->Zones[0].Anchor.Mode == EDreamSpatialAnchorMode::Triangle);
	FTransform Before;
	TestTrue(TEXT("normal clearance toward eye"), Component->GetZoneWorldTransform(0, Before) &&
		Before.GetLocation().Equals(FVector(3., -10., 0.), 1.e-5) &&
		Before.GetRotation().GetAxisX().Equals(FVector::ForwardVector, 1.e-5) &&
		Before.GetRotation().GetAxisZ().Equals(FVector::UpVector, 1.e-5));
	S.Center.Y = 15.;
	TestFalse(TEXT("first ray hits, last ray misses"), UDreamSpatialLayoutLibrary::ApplySpatialLayout(Component, S, Error));
	TestTrue(TEXT("identifies last zone"), Error.Contains(TEXT("[1]")));
	FTransform After;
	TestTrue(TEXT("no partial write"), Component->GetZoneWorldTransform(0, After) && After.Equals(Before, 1.e-5));
	S.Center.Y = 0.;
	S.ProjectionRange = 0.;
	TestFalse(TEXT("invalid projection range"), UDreamSpatialLayoutLibrary::ApplySpatialLayout(Component, S, Error));
	return true;
}

#endif
