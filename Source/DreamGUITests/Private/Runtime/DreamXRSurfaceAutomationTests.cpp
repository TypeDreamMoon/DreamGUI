// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "Components/StaticMeshComponent.h"
#include "Core/Components/DreamVisualEmpty.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUIManager.h"
#include "DreamUIBPLibrary.h"
#include "DreamUserWidgetTestTypes.h"
#include "DreamXRSurfaceComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Event/DreamPointerEventData.h"
#include "Extensions/DreamUIRenderTargetGeometrySource.h"
#include "Extensions/DreamUIRenderTargetInteraction.h"
#include "GameFramework/Actor.h"
#include "Lifecycle/DreamLifecycleFixtures.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace DreamXRSurfaceTestLocal
{
	struct FStage
	{
		DreamTests::Lifecycle::FScopedWorld World{ EWorldType::Game };
		AActor* Owner = World.World->SpawnActor<AActor>();

		UDreamXRSurfaceComponent* MakePanel(FAutomationTestBase& Test, EDreamXRSurfaceMode Mode)
		{
			if (!Test.TestNotNull(TEXT("A presenter owner"), Owner))
			{
				return nullptr;
			}
			auto* Host = NewObject<UDreamXRSurfaceComponent>(Owner, NAME_None, RF_Transient);
			Owner->AddInstanceComponent(Host);
			if (Owner->GetRootComponent())
			{
				Host->SetupAttachment(Owner->GetRootComponent());
			}
			else
			{
				Owner->SetRootComponent(Host);
			}
			Host->RegisterComponent();
			FDreamXRSurfaceSettings Settings;
			Settings.Resolution = FIntPoint(256, 128);
			Settings.Width = 64.0f;
			Settings.Mode = Mode;
			Settings.UpdateMode = EDreamCanvasRenderTargetUpdateMode::WhenRequest;
			Host->SetSurfaceSettings(Settings);
			Host->SetWidgetClass(UDreamUserWidgetBindFixture::StaticClass());
			if (!Test.TestNotNull(TEXT("A hosted tree"), Host->GetLoadedWidget())
				|| !Test.TestNotNull(TEXT("A canvas"), Host->GetLoadedCanvas())
				|| !Test.TestNotNull(TEXT("A texture"), Host->GetRenderTarget())
				|| !Test.TestNotNull(TEXT("A mesh source"), Host->GetGeometry())
				|| !Test.TestNotNull(TEXT("An input route"), Host->GetInteraction()))
			{
				return nullptr;
			}
			return Host;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamXRSurfaceLifetimeTest,
	"DreamGUI.XR.Surface.SwappingGeometryPreservesTheTreeAndRetiresTheOldInteraction",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamXRSurfaceLifetimeTest::RunTest(const FString& Parameters)
{
	DreamXRSurfaceTestLocal::FStage Stage;
	auto* Host = Stage.MakePanel(*this, EDreamXRSurfaceMode::Plane);
	if (!Host)
	{
		return false;
	}
	auto* Root = Host->GetLoadedWidget();
	auto* Canvas = Host->GetLoadedCanvas();
	auto* Target = Host->GetRenderTarget();
	auto* Plane = Host->GetGeometry();
	auto* OldInput = Host->GetInteraction();
	TestFalse(TEXT("The tree is active"), UDreamUIBPLibrary::IsWidgetParked(Root));
	TestTrue(TEXT("Only the target is drawn"), Canvas->GetRenderMode() == EDreamRenderMode::RenderTarget);
	TestTrue(TEXT("A static target waits for redraw"), Canvas->GetRenderTargetUpdateMode() == EDreamCanvasRenderTargetUpdateMode::WhenRequest);
	TestTrue(TEXT("All consumers share one target of the requested resolution"),
		Canvas->GetRenderTarget() == Target && Plane->GetRenderTarget() == Target && Plane->GetRenderTargetSize() == FIntPoint(256, 128));
	TestTrue(TEXT("One quad at four pixels per local unit"),
		Plane->GetMeshVertices().Num() == 4 && Plane->GetRelativeScale3D().Equals(FVector(0.25)));
	TestTrue(TEXT("Visibility is the only blocking channel tested"),
		Plane->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Block && Plane->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Ignore);
	Host->RequestRedraw();

	FDreamXRSurfaceSettings Settings;
	Settings.Mode = EDreamXRSurfaceMode::Cylinder;
	Settings.CylinderArcAngle = -75.0f;
	Settings.Resolution = FIntPoint(256, 128);
	Settings.Width = 64.0f;
	if (!TestTrue(TEXT("Replaced the plane with a cylinder"), Host->SetSurfaceSettings(Settings) && Host->GetGeometry()))
	{
		return false;
	}
	TestTrue(TEXT("The old collision and input components have left the world"), !Plane->IsRegistered() && !OldInput->IsRegistered());
	TestTrue(TEXT("The widget and texture were kept"), Host->GetLoadedWidget() == Root && Host->GetRenderTarget() == Target);
	auto* Cylinder = Host->GetGeometry();
	TestTrue(TEXT("The signed arc reached the curved mesh"), Cylinder->GetCylinderArcAngle() == -75.0f
		&& Cylinder->GetGeometryMode() == EDreamUIRenderTargetGeometryMode::Cylinder && Cylinder->GetMeshVertices().Num() > 4);
	Settings.Resolution.X = 0;
	TestFalse(TEXT("Invalid resolution rejected"), Host->SetSurfaceSettings(Settings));
	TestTrue(TEXT("Validation leaves the visible surface intact"), Host->GetGeometry() == Cylinder);
	Host->SetWidgetClass(nullptr);
	TestTrue(TEXT("Clearing the class releases every presentation object"),
		!Host->GetLoadedWidget() && !Host->GetGeometry() && !Host->GetRenderTarget() && !Host->GetInteraction() && !Host->GetStereoLayer());
	TestFalse(TEXT("No old surface remains registered"), Cylinder->IsRegistered());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamXRSurfaceInputTest,
	"DreamGUI.XR.Surface.MultipleScreensOnOnePawnResolveTheHitIntoTheirOwnWidget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamXRSurfaceInputTest::RunTest(const FString& Parameters)
{
	DreamXRSurfaceTestLocal::FStage Stage;
	auto* Plane = Stage.MakePanel(*this, EDreamXRSurfaceMode::Plane);
	auto* Curved = Stage.MakePanel(*this, EDreamXRSurfaceMode::Cylinder);
	if (!Plane || !Curved)
	{
		return false;
	}
	TestTrue(TEXT("One source per hit actor"), Plane->GetGeometry()->GetOwner() != Curved->GetGeometry()->GetOwner());
	Curved->SetRelativeLocation(FVector(0, 150, 0));
	for (auto* Host : { Plane, Curved })
	{
		Host->GetLoadedWidget()->CreateNewVisual<UDreamVisualEmpty>();
	}
	auto* Manager = UDreamUIManagerWorldSubsystem::GetInstance(Stage.World.World);
	if (!TestNotNull(TEXT("A world manager"), Manager))
	{
		return false;
	}
	Manager->Tick(1.0f / 30.0f);
	Manager->SubmitCanvasDrawCall();
	auto* Pointer = NewObject<UDreamPointerEventData>(GetTransientPackage());
	for (auto* Host : { Plane, Curved })
	{
		UDreamUIRenderTargetGeometrySource* Source = Host->GetGeometry();
		// A point away from a segment seam. The world raycaster supplies no triangle index.
		const FVector Centre = Source->GetComponentLocation() + FVector(0, 2.7, 0);
		FDreamUIHitResultContainer Outer;
		Outer.RayOrigin = Centre - FVector(100, 0, 0);
		Outer.RayDirection = FVector::ForwardVector;
		Outer.RayEnd = Centre + FVector(100, 0, 0);
		Outer.HitResult.Location = Centre;
		Outer.HitResult.FaceIndex = INDEX_NONE;
		FDreamUIHitResultContainer Inner;
		TestTrue(TEXT("A world hit maps to target coordinates"), Host->GetInteraction()->ResolveNestedHit(Outer, Pointer, Inner));
		TestTrue(TEXT("The target's own widget answered the ray"), Inner.HitResult.Widget.Get() == Host->GetLoadedWidget());
		TestTrue(TEXT("The hit was resolved by this surface"), Inner.Raycaster == Host->GetInteraction()
			&& Host->GetInteraction()->GetSurfaceCanvas() == Host->GetLoadedCanvas());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamXRSurfaceFallbackTest,
	"DreamGUI.XR.Surface.StereoFallbackAndStaticMeshShareOneInputSpace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamXRSurfaceFallbackTest::RunTest(const FString& Parameters)
{
	DreamXRSurfaceTestLocal::FStage Stage;
	auto* Host = Stage.MakePanel(*this, EDreamXRSurfaceMode::StereoLayer);
	if (!Host)
	{
		return false;
	}
	TestTrue(TEXT("Until a runtime accepts the layer the hit plane displays the image"),
		Host->GetGeometry()->IsVisible() && !Host->IsUsingStereoLayer());
	const auto* DefaultLayer = GetDefault<UDreamXRQuadLayer>();
	TestTrue(TEXT("Layer pose uses the world transform of the hit plane"), DefaultLayer->GetStereoLayerType() == SLT_WorldLocked);

	FDreamXRSurfaceSettings Settings;
	Settings.Mode = EDreamXRSurfaceMode::StaticMesh;
	Settings.bInteractive = false;
	TestFalse(TEXT("A custom mesh surface needs an asset"), Host->SetSurfaceSettings(Settings));
	Settings.StaticMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestTrue(TEXT("Built a private mesh surface"), Settings.StaticMesh != nullptr && Host->SetSurfaceSettings(Settings) && Host->GetGeometry()))
	{
		return false;
	}
	auto* Source = Host->GetGeometry();
	auto* Mesh = Cast<UStaticMeshComponent>(Source->GetAttachParent());
	if (!TestNotNull(TEXT("A private mesh holds the texture"), Mesh))
	{
		return false;
	}
	TestTrue(TEXT("Slot zero uses the render target material"),
		Source->GetMaterialInstance() != nullptr && Mesh->GetMaterial(0) == Source->GetMaterialInstance());
	TestTrue(TEXT("A display-only mesh neither intercepts rays nor submits a stereo layer"),
		Host->GetInteraction() == nullptr && Host->GetStereoLayer() == nullptr && !Mesh->GetOwner()->GetActorEnableCollision());
	Host->DestroyComponent();
	TestFalse(TEXT("The private mesh leaves with the presenter"), Mesh->IsRegistered());
	return true;
}

#endif
