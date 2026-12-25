// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Controls/DreamRingReveal.h"
#include "Extensions/DreamSurfacePicker.h"
#include "Extensions/DreamWorldGuide.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSurfacePickTest,
	"DreamGUI.World.Inspection.PickTheNearestRigidSurfaceInWorldUnits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSurfacePickTest::RunTest(const FString& Parameters)
{
	FDreamSurfacePicker Picker;
	TArray<FVector> Mesh;
	TArray<uint32> Indices;
	TArray<int32> Tags;
	for (int32 I = 0; I < 48; ++I)
	{
		const double X = (47-I)*2.;
		const uint32 J = Mesh.Num();
		Mesh.Append({ FVector(X,-3,-4), FVector(X,3,-4), FVector(X,0,4) });
		Indices.Append({ J,J+1,J+2 });
		Tags.Add(I+1);
	}
	TestTrue(TEXT("snapshot of 48 overlapping layers"), Picker.Build(Mesh, Indices, Tags));
	Mesh.Reset();
	const FTransform Pose(FRotator(18.,53.,2.), FVector(350.,-70.,21.), FVector(3.,-2.,.4));
	const FVector Eye = Pose.TransformPosition({-10.,0.,0.});
	const FVector Ray = Pose.GetUnitAxis(EAxis::X);
	FDreamSurfaceHit Hit;
	TestTrue(TEXT("transformed non-unit ray"), Picker.Trace(Eye, Ray*6., Pose, 31., Hit));
	TestEqual(TEXT("frontmost triangle"), Hit.Triangle, 47);
	TestEqual(TEXT("tag follows the sorted face"), Hit.Tag, 48);
	TestTrue(TEXT("world distance"), FMath::IsNearlyEqual(Hit.Distance,30.,1.e-6));
	TestTrue(TEXT("local hit"), Hit.LocalPoint.IsNearlyZero(1.e-6));
	TestTrue(TEXT("world hit"), Hit.WorldPoint.Equals(Pose.GetLocation(),1.e-6));
	TestTrue(TEXT("normal faces the eye"), Hit.WorldNormal.Equals(-Ray,1.e-6));
	TestFalse(TEXT("short ray"), Picker.Trace(Eye, Ray, Pose, 29., Hit));
	TestFalse(TEXT("points away"), Picker.Trace(Eye, -Ray, Pose, 600., Hit));
	TestFalse(TEXT("zero ray"), Picker.Trace(Eye, FVector::ZeroVector, Pose, 600., Hit));
	TestFalse(TEXT("invalid replacement"), Picker.Build(Mesh,Indices,Tags));
	TestEqual(TEXT("miss kept the hit"), Hit.Tag, 48);
	TestEqual(TEXT("old snapshot survived"), Picker.Num(), 48);
	TestTrue(TEXT("opposite side"), Picker.Trace(Pose.TransformPosition({100,0,0}), -Ray, Pose, 100., Hit));
	TestEqual(TEXT("opposite side selects a different face"), Hit.Tag, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamInspectionGuideTest,
	"DreamGUI.World.Inspection.CameraFacingLabelsAndDimensionGuides",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamInspectionGuideTest::RunTest(const FString& Parameters)
{
	const FQuat Q = FRotator(23,65,0).Quaternion();
	const FVector Eye(8,2,13);
	const FVector Point = Eye+Q.RotateVector({200.,50.,25.});
	FTransform Result;
	TestTrue(TEXT("ahead"), FDreamWorldGuide::FacePoint(Eye,Q,Point,1000.,32.,Result));
	const FVector V = Q.UnrotateVector(Result.GetLocation()-Eye);
	TestTrue(TEXT("projected centre fixed"), FMath::IsNearlyEqual(V.Y/V.X,.25,1.e-6));
	TestTrue(TEXT("design size"), FMath::IsNearlyEqual(V.X/Result.GetScale3D().X,1000.,1.e-6));
	TestTrue(TEXT("front clearance"), FMath::IsNearlyEqual(FVector::Distance(Point,Result.GetLocation()),32.,1.e-6));
	TestFalse(TEXT("behind"), FDreamWorldGuide::FacePoint(Eye,Q,2.*Eye-Point,1000.,0.,Result));
	FDreamWorldGuide Lines(310);
	Lines.Stroke({1.,1.},{1.,1.},1.,FColor::White);
	Lines.Arc({0.,0.},20.,0.,-90.,1.,FColor::White,8);
	Lines.Ticks({0.,0.},22.,3.,0.,360.,1.,FColor::White,12,3);
	TestEqual(TEXT("No closing duplicate or empty strokes"), Lines.GetItems().Num(),20);
	if (Lines.GetItems().Num()==20)
	{
		const auto& First=Lines.GetItems()[0];
		TestEqual(TEXT("stable slot"), First.Id,310);
		TestTrue(TEXT("clockwise first chord"), First.LocalTransform.GetLocation().Z<0.);
		TestTrue(TEXT("starts on +Y"), First.LocalTransform.TransformPosition(FVector(0.,-First.Size.X*.5,0.)).Equals({0.,20.,0.},1.e-6));
		TestTrue(TEXT("major tick"), FMath::IsNearlyEqual(Lines.GetItems()[8].Size.X,3.,1.e-6));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamInspectionRevealTest,
	"DreamGUI.World.Inspection.RingOpensAndReversesAroundTheChosenItem",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamInspectionRevealTest::RunTest(const FString& Parameters)
{
	for (int32 I=0; I<8; ++I)
	{
		TestEqual(TEXT("closed"), FDreamRingReveal::Sample(I,8,0.f,5),0.f);
		TestEqual(TEXT("open"), FDreamRingReveal::Sample(I,8,1.f,5),1.f);
	}
	TestTrue(TEXT("chosen item remains visible"), FDreamRingReveal::Sample(5,8,.2f,5) > .2f);
	TestEqual(TEXT("item before it has gone"), FDreamRingReveal::Sample(4,8,.2f,5),0.f);
	TestEqual(TEXT("empty wheel"), FDreamRingReveal::Sample(0,0,1.f),0.f);
	TestEqual(TEXT("one item has no delay"), FDreamRingReveal::Sample(0,1,.5f),.5f);
	return true;
}

#endif
