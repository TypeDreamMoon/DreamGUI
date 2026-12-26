// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "AssetCompilingManager.h"
#include "Components/BoxComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Extensions/DreamSpatialAnchor.h"
#include "Extensions/DreamSpatialInteractionComponent.h"
#include "Extensions/DreamSpatialLayout.h"
#include "GameFramework/Actor.h"
#include "Misc/ScopeExit.h"
#include "UObject/UObjectIterator.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialAnchorRoundTripTest,
	"DreamGUI.Spatial.Anchors.ComponentOffsetsRoundTripAndInvalidTargetsDoNotMoveThePanel",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialAnchorRoundTripTest::RunTest(const FString& Parameters)
{
	auto* Target = NewObject<UBoxComponent>();
	Target->SetWorldTransform(FTransform(FRotator(23, 48, 4), FVector(9, 81, 7), FVector(2, -3, .5)));
	const FTransform Desired(FRotator(5, 70, 2), FVector(-12, 30, 46), FVector(.3, .5, 4));
	FDreamSpatialAnchor Anchor;
	FTransform Resolved;
	TestTrue(TEXT("world to offset"), Anchor.SetFromWorld(Target, Desired));
	TestTrue(TEXT("offset to world"), UDreamSpatialAnchorLibrary::ResolveAnchor(Anchor, Target, Resolved));
	TestTrue(TEXT("mirrored parent"), Resolved.Equals(Desired, 1.e-5));
	Anchor.SocketName = TEXT("MissingSocket");
	const FVector Saved = Anchor.LocalPosition;
	TestFalse(TEXT("missing socket"), Anchor.Resolve(Target, Resolved));
	TestFalse(TEXT("cannot reset through missing socket"), Anchor.SetFromWorld(Target, FTransform::Identity));
	TestTrue(TEXT("offset unchanged"), Anchor.LocalPosition.Equals(Saved));
	TestFalse(TEXT("null target"), Anchor.Resolve(nullptr, Resolved));
	TestTrue(TEXT("last pose unchanged"), Resolved.Equals(Desired, 1.e-5));

	FHitResult Hit;
	Hit.Component = Target;
	Hit.ImpactPoint = FVector(24, -2, 38);
	Hit.ImpactNormal = FVector(0, 1, 0);
	Hit.FaceIndex = 123;
	TestFalse(TEXT("ignore non-blocking hit"), UDreamSpatialAnchorLibrary::AnchorFromHit(Hit, Anchor));
	Hit.bBlockingHit = true;
	TestTrue(TEXT("physics hit"), UDreamSpatialAnchorLibrary::AnchorFromHit(Hit, Anchor));
	TestEqual(TEXT("collision face is not a render face"), Anchor.TriangleIndex, INDEX_NONE);
	TestTrue(TEXT("resolve hit"), Anchor.Resolve(Target, Resolved));
	TestTrue(TEXT("impact location"), Resolved.GetLocation().Equals(Hit.ImpactPoint, 1.e-5));
	TestTrue(TEXT("panel front points away from surface"), (-Resolved.GetUnitAxis(EAxis::X)).Equals(Hit.ImpactNormal, 1.e-5));
	Target->SetWorldScale3D(FVector(1, 1, 0));
	TestFalse(TEXT("singular target"), Anchor.Resolve(Target, Resolved));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialAnchorSplineTest,
	"DreamGUI.Spatial.Anchors.SplineOffsetsFollowTheTangentAndClampAtTheEnd",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialAnchorSplineTest::RunTest(const FString& Parameters)
{
	auto* Spline = NewObject<USplineComponent>();
	Spline->SetSplinePoints({FVector(0, 0, 0), FVector(0, 100, 0)}, ESplineCoordinateSpace::Local);
	Spline->SetWorldLocation(FVector(2, 3, 4));
	FDreamSpatialAnchor Anchor;
	Anchor.Mode = EDreamSpatialAnchorMode::Spline;
	Anchor.SplineDistance = 25.;
	Anchor.LocalPosition = FVector(7, 0, 0);
	FTransform World;
	TestTrue(TEXT("along spline"), Anchor.Resolve(Spline, World));
	TestTrue(TEXT("distance plus tangent offset"), World.GetLocation().Equals(FVector(2, 35, 4), .001));
	Anchor.SplineDistance = 200.;
	TestTrue(TEXT("past end"), Anchor.Resolve(Spline, World));
	TestTrue(TEXT("end plus tangent offset"), World.GetLocation().Equals(FVector(2, 110, 4), .001));
	Spline->ClearSplinePoints();
	TestFalse(TEXT("empty spline"), Anchor.Resolve(Spline, World));
	TestFalse(TEXT("wrong target"), Anchor.Resolve(NewObject<USceneComponent>(), World));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialAnchorSnapshotTest,
	"DreamGUI.Spatial.Anchors.AimAndPointerRaysKeepThePickedFaceAcrossTargetMotion",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialAnchorSnapshotTest::RunTest(const FString& Parameters)
{
	auto* Snapshot = NewObject<UDreamSpatialSurfaceSnapshot>();
	TArray<FVector> Points { FVector(0,0,0), FVector(0,8,0), FVector(0,0,4) };
	TestTrue(TEXT("skip degenerate first face"), Snapshot->BuildTriangles(Points, {0,0,0, 0,1,2}, {10,20}));
	TestFalse(TEXT("reject invalid index"), Snapshot->BuildTriangles(Points, {0,1,-1}, {}));
	TestFalse(TEXT("reject wrong tag count"), Snapshot->BuildTriangles(Points, {0,1,2}, {1,2}));
	Points.Reset();
	auto* Target = NewObject<USceneComponent>();
	const FTransform Pose(FRotator(16,29,8), FVector(100,3,2), FVector(2,-3,.5));
	Target->SetWorldTransform(Pose);
	const FVector Local(0,2,2);
	const FVector Ray = Pose.GetUnitAxis(EAxis::X);
	const FVector Point = Pose.TransformPosition(Local);
	FDreamSpatialAnchor Anchor;
	FDreamSpatialHit Hit;
	FTransform Frame;
	TestTrue(TEXT("non-unit aim"), Snapshot->Trace(Target, Point-Ray*40., Ray*8., 41., Anchor, Hit));
	TestEqual(TEXT("original triangle index"), Hit.TriangleIndex, 1);
	TestEqual(TEXT("tag survives failed rebuilds"), Hit.Tag, 20);
	TestTrue(TEXT("world range"), FMath::IsNearlyEqual(Hit.Distance, 40., 1.e-6));
	TestTrue(TEXT("weighted position"), Hit.Barycentric.Equals(FVector(.25,.25,.5), 1.e-6));
	TestTrue(TEXT("mirrored pose"), Anchor.Resolve(Target, Frame));
	TestTrue(TEXT("origin at pick"), Frame.GetLocation().Equals(Point, 1.e-5));
	TestTrue(TEXT("front faces camera"), Frame.GetUnitAxis(EAxis::X).Equals(Ray, 1.e-6));
	TestTrue(TEXT("reversed ray"), Snapshot->Trace(Target, Point+Ray*40., -Ray, 41., Anchor, Hit));
	TestTrue(TEXT("opposite normal"), Hit.WorldNormal.Equals(Ray, 1.e-6));
	TestFalse(TEXT("short pointer"), Snapshot->Trace(Target, Point-Ray*40., Ray, 39., Anchor, Hit));
	TestFalse(TEXT("zero direction"), Snapshot->Trace(Target, Point, FVector::ZeroVector, 41., Anchor, Hit));
	TestTrue(TEXT("miss preserves hit"), Hit.WorldNormal.Equals(Ray, 1.e-6));
	Target->SetWorldTransform(FTransform::Identity);
	TestTrue(TEXT("follows rigid movement"), Anchor.Resolve(Target, Frame));
	TestTrue(TEXT("local attachment retained"), Frame.GetLocation().Equals(Local, 1.e-6));
	const FTransform Edited(FRotator(14,51,2), FVector(5,7,-2), FVector(.3,.2,.9));
	TestTrue(TEXT("edit offset"), Anchor.SetFromWorld(Target, Edited));
	TestTrue(TEXT("resolve offset"), Anchor.Resolve(Target, Frame));
	TestTrue(TEXT("offset round trip"), Frame.Equals(Edited, 1.e-5));
	Anchor.Barycentric = FVector(-.5, 1., .5);
	TestFalse(TEXT("outside face"), Anchor.Resolve(Target, Frame));
	Anchor.Barycentric = FVector(1., 1., 1.);
	TestFalse(TEXT("wrong sum"), Anchor.Resolve(Target, Frame));
	Anchor.Barycentric = FVector(1., 0., 0.);
	Anchor.LocalB = Anchor.LocalA;
	TestFalse(TEXT("collapsed surface"), Anchor.Resolve(Target, Frame));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialAnchorStaticMeshTest,
	"DreamGUI.Spatial.Anchors.StaticRenderTrianglesMatchTheRigidSnapshot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialAnchorStaticMeshTest::RunTest(const FString& Parameters)
{
	auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("engine cube"), Mesh)) return false;
	UObject* Assets[] = {Mesh};
	FAssetCompilingManager::Get().FinishCompilationForObjects(Assets);
	Mesh->WaitForPendingInitOrStreaming();
	auto* Target = NewObject<UStaticMeshComponent>();
	Target->SetStaticMesh(Mesh);
	FDreamSpatialAnchor Anchor;
	FDreamSpatialHit Hit;
	const FVector Origin(-200., 2., 7.);
	const FVector Ray(1., 0., 0.);
	TestFalse(TEXT("no such LOD"), UDreamSpatialAnchorLibrary::TraceStaticMesh(Target, MAX_int32, Origin, Ray, 400., Anchor, Hit));
	if (!TestTrue(TEXT("static snapshot"), UDreamSpatialAnchorLibrary::TraceStaticMesh(Target, 0, Origin, Ray, 400., Anchor, Hit)))
		return false;
	Anchor.Mode = EDreamSpatialAnchorMode::StaticMeshTriangle;
	FTransform World;
	TestTrue(TEXT("live static triangle"), Anchor.Resolve(Target, World));
	TestTrue(TEXT("same world point"), World.GetLocation().Equals(Hit.WorldPoint, 1.e-5));
	TestTrue(TEXT("same normal"), (-World.GetUnitAxis(EAxis::X)).Equals(Hit.WorldNormal, 1.e-5));
	Anchor.TriangleIndex = MAX_int32;
	TestFalse(TEXT("reject overflow before multiplying"), Anchor.Resolve(Target, World));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialAnchorQueryLifetimeTest,
	"DreamGUI.Spatial.Anchors.OneShotPicksAndLayoutsLeaveOnlyTheBorrowedSnapshot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialAnchorQueryLifetimeTest::RunTest(const FString& Parameters)
{
	auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("engine cube"), Mesh)) return false;
	UObject* Assets[] = {Mesh};
	FAssetCompilingManager::Get().FinishCompilationForObjects(Assets);
	Mesh->WaitForPendingInitOrStreaming();
	auto* Target = NewObject<UStaticMeshComponent>();
	Target->SetStaticMesh(Mesh);
	auto* Interaction = NewObject<UDreamSpatialInteractionComponent>();
	Interaction->TargetComponent = Target;
	Interaction->Zones.AddDefaulted_GetRef().Id = TEXT("Label");
	auto* Borrowed = NewObject<UDreamSpatialSurfaceSnapshot>();
	const TArray<FVector> Points{ FVector(15,-30,-30), FVector(15,30,-30), FVector(15,0,30) };
	if (!TestTrue(TEXT("caller-owned geometry"), Borrowed->BuildTriangles(Points, {0,1,2}, {17}))) return false;

	// No GC between queries. A temporary UObject would keep its mesh arrays alive until collection.
	auto CountSnapshots = []()
	{
		int32 Count = 0;
		for (TObjectIterator<UDreamSpatialSurfaceSnapshot> It; It; ++It) ++Count;
		return Count;
	};
	const int32 Before = CountSnapshots();
	FDreamSpatialLayoutSettings Settings;
	Settings.Layout = EDreamSpatialLayout::MeshSurface;
	FString Error;
	TArray<FTransform> Preview;
	FDreamSpatialAnchor Anchor;
	FDreamSpatialHit Hit;
	const FVector Eye(-200, 0, 0);
	const FVector Ray = FVector::ForwardVector;
	for (const bool bMiss : {false, true})
	{
		Settings.Center = FVector(0, bMiss ? 500. : 0., 0);
		TestEqual(TEXT("one-off pick"), UDreamSpatialAnchorLibrary::TraceStaticMesh(
			Target, 0, Eye + Settings.Center, Ray, 400., Anchor, Hit), !bMiss);
		Settings.SurfaceSnapshot = nullptr;
		TestEqual(TEXT("temporary projection"), UDreamSpatialLayoutLibrary::ComputeSpatialLayout(
			Interaction, Settings, Preview, Error), !bMiss);
		Settings.SurfaceSnapshot = Borrowed;
		TestEqual(TEXT("borrowed projection"), UDreamSpatialLayoutLibrary::ComputeSpatialLayout(
			Interaction, Settings, Preview, Error), !bMiss);
		TestTrue(TEXT("projection uses the supplied surface and failed projection preserves it"),
			Preview.Num() == 1 && FMath::IsNearlyEqual(Preview[0].GetLocation().X, 14., 1.e-5));
		TestTrue(TEXT("caller can still pick"), Borrowed->Trace(Target, Eye, Ray, 400., Anchor, Hit));
		TestEqual(TEXT("caller tag unchanged"), Hit.Tag, 17);
		TestEqual(TEXT("no temporary snapshot awaiting collection"), CountSnapshots(), Before);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialAnchorSkinnedMeshTest,
	"DreamGUI.Spatial.Anchors.BoneAndWeightedTriangleFollowAPoseChange",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialAnchorSkinnedMeshTest::RunTest(const FString& Parameters)
{
	auto* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Engine/EngineMeshes/SkeletalCube.SkeletalCube"));
	if (!TestNotNull(TEXT("engine skeletal cube"), Mesh)) return false;
	UObject* Assets[] = {Mesh};
	FAssetCompilingManager::Get().FinishCompilationForObjects(Assets);
	Mesh->WaitForPendingInitOrStreaming();
	UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false);
	if (!TestNotNull(TEXT("preview world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Owner = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("actor"), Owner)) return false;
	auto* Skin = NewObject<UPoseableMeshComponent>(Owner);
	Owner->SetRootComponent(Skin);
	FDreamSpatialAnchor Face;
	Face.Mode = EDreamSpatialAnchorMode::SkinnedTriangle;
	Face.TriangleIndex = 0;
	Face.Barycentric = FVector(.25,.25,.5);
	FTransform Before, After;
	TestFalse(TEXT("missing mesh"), Face.Resolve(Skin, Before));
	Skin->SetSkinnedAssetAndUpdate(Mesh);
	Skin->RegisterComponent();
	FDreamSpatialAnchor Bone;
	Bone.SocketName = Skin->GetBoneName(0);
	FTransform BoneBefore, BoneAfter;
	if (!TestTrue(TEXT("root bone exists"), !Bone.SocketName.IsNone()) ||
		!TestTrue(TEXT("actor root resolves bone"), UDreamSpatialAnchorLibrary::ResolveActorAnchor(Bone, Owner, BoneBefore)) ||
		!TestTrue(TEXT("CPU skinning"), Face.Resolve(Skin, Before))) return false;
	const FVector Shift(7, 11, -3);
	Skin->SetBoneLocationByName(Bone.SocketName, BoneBefore.GetLocation() + Shift, EBoneSpaces::WorldSpace);
	Skin->RefreshBoneTransforms();
	TestTrue(TEXT("moved bone"), Bone.Resolve(Skin, BoneAfter));
	TestTrue(TEXT("root offset"), BoneAfter.GetLocation().Equals(BoneBefore.GetLocation() + Shift, .001));
	TestTrue(TEXT("moved triangle"), Face.Resolve(Skin, After));
	TestTrue(TEXT("skin offset"), After.GetLocation().Equals(Before.GetLocation() + Shift, .001));
	Face.LODIndex = MAX_int32;
	TestFalse(TEXT("missing skinned LOD"), Face.Resolve(Skin, After));
	Face.LODIndex = 0;
	Face.TriangleIndex = MAX_int32;
	TestFalse(TEXT("missing skinned triangle"), Face.Resolve(Skin, After));
	return true;
}

#endif
