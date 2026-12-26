// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "Core/DreamUIRuntimeObject.h"
#include "Core/DreamUserWidget.h"
#include "Core/DreamWorldWidgetComponent.h"
#include "Core/DreamWorldWidgetActor.h"
#include "Engine/Blueprint.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "LevelEditor.h"
#include "AssetCompilingManager.h"
#include "Components/StaticMeshComponent.h"
#include "DreamUICaptureLibrary.h"
#include "Engine/StaticMesh.h"
#include "UObject/Package.h"
#include "Editor.h"
#include "EditorViewportClient.h"
#include "PreviewScene.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Layout/Children.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "Slate/WidgetRenderer.h"
#include "Styling/AppStyle.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Editor/TransBuffer.h"
#include "Editor/UnrealEdEngine.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "ScopedTransaction.h"
#include "Spatial/DreamSpatialVisualizer.h"
#include "UnrealEdGlobals.h"
#include "Widgets/Docking/SDockTab.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialDesignerRegistrationTest,
	"DreamGUI.SpatialDesigner.LevelEditorRegistersBothVisualizersAndConstructsTheDesignerTab",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialDesignerRegistrationTest::RunTest(const FString&)
{
	if (!TestTrue(TEXT("editor with Slate"), GUnrealEd && FSlateApplication::IsInitialized())) return false;
	const FName Name(TEXT("DreamSpatialDesigner"));
	TestTrue(TEXT("Window menu tab spawner registered"), FGlobalTabmanager::Get()->HasTabSpawner(Name));
	const auto Zones = GUnrealEd->FindComponentVisualizer(UDreamSpatialInteractionComponent::StaticClass());
	const auto Placed = GUnrealEd->FindComponentVisualizer(UDreamWorldWidgetComponent::StaticClass());
	TestTrue(TEXT("world widgets and zones share the selection"), Zones.IsValid() && Zones == Placed);
	// Exercise the actual Slate and reflected details construction without opening a user-facing tab.
	const FSpawnTabArgs Args(nullptr, FTabId(Name));
	const auto Tab = DreamSpatialDesigner::SpawnTab(Args, MakeShared<DreamSpatialDesigner::FSpatialVisualizer>());
	TestTrue(TEXT("dockable designer"), Tab->GetTabRole() == ETabRole::NomadTab);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialDesignerIdentityTest,
	"DreamGUI.SpatialDesigner.SelectedZoneSurvivesReorderAndDuplicateWithoutRetargetingOnDelete",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialDesignerIdentityTest::RunTest(const FString&)
{
	using namespace DreamSpatialDesigner;
	TArray<FDreamSpatialZone> Zones;
	const FZoneKey First = AppendZone(Zones, INDEX_NONE);
	const FZoneKey Second = AppendZone(Zones, INDEX_NONE);
	Zones[1].Action = TEXT("Inspect");
	Zones[1].ContextActions.AddDefaulted();
	Zones[1].Anchor.LocalRotation.Yaw = 90;
	Zones[1].Anchor.Scale3D.Y = 2;
	Zones.RemoveAt(0);
	TestEqual(TEXT("a deleted key cannot address the new occupant"), First.Find(Zones), INDEX_NONE);
	TestEqual(TEXT("a shifted zone remains selected by ID"), Second.Find(Zones), 0);
	const FZoneKey Copy = AppendZone(Zones, Second.Find(Zones));
	TestTrue(TEXT("the duplicate gets a free ID"), Copy.Id != Second.Id && !Copy.Id.IsNone());
	TestEqual(TEXT("copy retains action"), Zones[1].Action, Zones[0].Action);
	TestEqual(TEXT("copy retains context actions"), Zones[1].ContextActions.Num(), 1);
	TestTrue(TEXT("duplicate clears the scaled width along the rotated right axis"),
		(Zones[1].Anchor.LocalPosition - Zones[0].Anchor.LocalPosition).Equals(FVector(-410, 0, 0)));
	Zones.Swap(0, 1);
	TestEqual(TEXT("reordering preserves selection"), Copy.Find(Zones), 0);
	Zones[1].Id = Zones[0].Id;
	TestEqual(TEXT("a repeated ID remains editable at its own index"), FZoneKey::At(Zones, 1).Find(Zones), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialDesignerFrameTest,
	"DreamGUI.SpatialDesigner.PivotScaleFocusAndSurfaceFacingAgreeWithTheWorldWidget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialDesignerFrameTest::RunTest(const FString&)
{
	using namespace DreamSpatialDesigner;
	const FTransform World(FRotator(0, 90, 0), FVector(10, 20, 30), FVector(1, -2, 3));
	const FPanelFrame Frame{ World, FVector2D(80, 40), FVector2D(0.25, 0.75) };
	TestTrue(TEXT("pivot is at host origin"), Frame.Point(0.25, 0.75).Equals(World.GetLocation()));
	TestTrue(TEXT("mirrored rotated panel bounds"), Frame.Bounds().GetSize().Equals(FVector(160, 0, 120)));
	TestTrue(TEXT("off-centre focus"), Frame.Bounds().GetCenter().Equals(FVector(50, 20, 0)));
	for (const FVector& Normal : { FVector::UpVector, -FVector::UpVector, FVector::ForwardVector, FVector(1, 3, 2).GetSafeNormal() })
	{
		const FTransform Snapped = SnapTransform(World, FVector(1, 2, 3), Normal);
		TestTrue(TEXT("local -X follows surface normal"), (-Snapped.GetUnitAxis(EAxis::X)).Equals(Normal));
		TestTrue(TEXT("preserves mirrored scale"), Snapped.GetScale3D().Equals(World.GetScale3D()));
	}
	const FTransform Scaled = TransformByDelta(World, FVector::ZeroVector, FRotator::ZeroRotator, FVector(0, 3, -4));
	TestTrue(TEXT("gizmo avoids crossing through zero"), Scaled.GetScale3D().Y < 0 && Scaled.GetScale3D().Z > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialDesignerDragTest,
	"DreamGUI.SpatialDesigner.GizmoMovesZoneOnlyAndOneUndoReversesTheWholeDrag",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialDesignerDragTest::RunTest(const FString&)
{
	using namespace DreamSpatialDesigner;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("temporary editor world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Actor = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("temporary host"), Actor)) return false;
	auto* Component = NewObject<UDreamSpatialInteractionComponent>(Actor, NAME_None, RF_Transactional);
	Actor->AddInstanceComponent(Component);
	Actor->SetRootComponent(Component);
	Component->RegisterComponent();
	Component->SetWorldTransform(FTransform(FRotator(0, 65, 0), FVector(12, -10, 6)));
	const FTransform Start = Component->GetComponentTransform();
	FSpatialVisualizer Visualizer;
	Visualizer.Select(Component, AppendZone(Component->Zones, INDEX_NONE));
	FVector Location;
	if (!TestTrue(TEXT("selected zone has a widget"), Visualizer.GetWidgetLocation(nullptr, Location))) return false;
	TestTrue(TEXT("widget begins at component"), Location.Equals(Start.GetLocation()));
	{
		FPreviewScene Preview(FPreviewScene::ConstructionValues().SetCreatePhysicsScene(false).ShouldSimulatePhysics(false));
		FEditorViewportClient AssetClient(nullptr, &Preview);
		FVector Delta(15, 0, 0), Scale = FVector::ZeroVector;
		FRotator Rotation(0, 15, 0);
		FMatrix CoordinateSystem = FMatrix::Identity;
		TestFalse(TEXT("asset viewport keeps its own widget"), Visualizer.GetWidgetLocation(&AssetClient, Location));
		TestFalse(TEXT("asset viewport keeps its own coordinates"), Visualizer.GetCustomInputCoordinateSystem(&AssetClient, CoordinateSystem));
		TestFalse(TEXT("asset drag passes through"), Visualizer.HandleInputDelta(&AssetClient, nullptr, Delta, Rotation, Scale));
		TestTrue(TEXT("asset drag leaves zone untouched"), Visualizer.GetWidgetLocation(nullptr, Location) && Location.Equals(Start.GetLocation()));
	}
	const int32 Before = GEditor->Trans->GetQueueLength() - GEditor->Trans->GetUndoCount();
	{
		const FScopedTransaction Transaction(NSLOCTEXT("DreamSpatialDesignerTest", "Drag", "Move test zone"));
		FVector Drag(42, 15, 0);
		FRotator Rotation(0, 10, 0);
		FVector Scale(0, 0.25, 0);
		for (int32 Step = 0; Step < 2; ++Step)
		{
			TestTrue(TEXT("visualizer consumes the delta"), Visualizer.HandleInputDelta(nullptr, nullptr, Drag, Rotation, Scale));
		}
		Visualizer.TrackingStopped(nullptr, true);
	}
	FTransform End;
	if (!TestTrue(TEXT("edited frame resolves"), Component->GetZoneWorldTransform(0, End))) return false;
	TestTrue(TEXT("component unchanged"), Start.Equals(Component->GetComponentTransform()));
	TestTrue(TEXT("world space drag"), End.GetLocation().Equals(Start.GetLocation() + FVector(84, 30, 0)));
	TestTrue(TEXT("rotation accumulated"), End.Rotator().Equals(FRotator(0, 85, 0), 1.e-4));
	TestTrue(TEXT("scale accumulated"), End.GetScale3D().Equals(FVector(1, 1.5, 1)));
	FBox Bounds;
	TestTrue(TEXT("focus follows edited zone"), Visualizer.HasFocusOnSelectionBoundingBox(Bounds) && Bounds.GetCenter().Equals(End.GetLocation()));
	if (!TestEqual(TEXT("one transaction"), GEditor->Trans->GetQueueLength() - GEditor->Trans->GetUndoCount(), Before + 1)) return false;
	if (!TestTrue(TEXT("undo"), GEditor->UndoTransaction())) return false;
	FTransform Restored;
	TestTrue(TEXT("restored original frame"), Component->GetZoneWorldTransform(0, Restored) && Restored.Equals(Start));
	if (!TestTrue(TEXT("redo"), GEditor->RedoTransaction())) return false;
	TestTrue(TEXT("restored edited frame"), Component->GetZoneWorldTransform(0, Restored) && Restored.Equals(End));
	Visualizer.RemoveZone();
	TestTrue(TEXT("removed last zone"), Component->Zones.IsEmpty());
	TestFalse(TEXT("removed zone has no gizmo"), Visualizer.GetWidgetLocation(nullptr, Location));
	Visualizer.EndEditing();
	TestNull(TEXT("visualizer releases component"), Visualizer.GetEditedComponent());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialDesignerPreviewTest,
	"DreamGUI.SpatialDesigner.TransientZonePreviewLoadsWithoutAddingAnActor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialDesignerPreviewTest::RunTest(const FString&)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("temporary editor world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	auto* Panel = NewObject<UDreamWorldWidgetComponent>(World, NAME_None, DreamUI::RuntimeObjectFlags);
	Panel->RegisterComponentWithWorld(World);
	FDreamSpatialZone Zone;
	Zone.Id = TEXT("Sample");
	Zone.Size = FVector2D(114, 38);
	Panel->SetDrawSize(Zone.Size);
	Panel->SetWidgetClass(UDreamUserWidget::StaticClass());
	UDreamSpatialInteractionComponent::StyleZonePreview(Panel, Zone);
	TestNull(TEXT("preview has no level actor"), Panel->GetOwner());
	if (TestNotNull(TEXT("loaded widget"), Panel->GetLoadedWidget()))
	{
		TestTrue(TEXT("widget follows zone size"), Panel->GetLoadedWidget()->GetSize().Equals(Zone.Size));
	}
	Panel->DestroyComponent();
	TestFalse(TEXT("teardown unregisters the host"), Panel->IsRegistered());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialDesignerSurfaceTest,
	"DreamGUI.SpatialDesigner.SurfaceGestureSnapsToCollisionAndBindsToTheRenderTriangle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialDesignerSurfaceTest::RunTest(const FString&)
{
	using namespace DreamSpatialDesigner;
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("engine cube"), Cube)) return false;
	UObject* Assets[] = { Cube };
	FAssetCompilingManager::Get().FinishCompilationForObjects(Assets);
	Cube->WaitForPendingInitOrStreaming();

	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("temporary editor world"), World)) return false;
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Actor = World->SpawnActor<AActor>();
	if (!TestNotNull(TEXT("temporary host"), Actor)) return false;
	auto* Mesh = NewObject<UStaticMeshComponent>(Actor);
	Actor->SetRootComponent(Mesh);
	Mesh->SetStaticMesh(Cube);
	Mesh->SetCollisionProfileName(TEXT("BlockAll"));
	Mesh->RegisterComponent();
	auto* Component = NewObject<UDreamSpatialInteractionComponent>(Actor, NAME_None, RF_Transactional);
	Actor->AddInstanceComponent(Component);
	Component->SetupAttachment(Mesh);
	Component->RegisterComponent();
	FSpatialVisualizer Visualizer;
	Visualizer.Select(Component, AppendZone(Component->Zones, INDEX_NONE));
	const FVector Origin(-200, 2, 7);
	const FVector Ray(1, 0, 0);
	FTransform Result;
	Visualizer.SnapToSurface(Origin, Ray, false);
	TestTrue(TEXT("Visibility collision snap with one centimetre clearance"), Component->GetZoneWorldTransform(0, Result)
		&& Result.GetLocation().Equals(FVector(-51, 2, 7), 0.1));
	TestTrue(TEXT("simple placement keeps the attachment"), Component->Zones[0].Anchor.Mode == EDreamSpatialAnchorMode::Component);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Visualizer.SnapToSurface(Origin + FVector(0, 9, 0), Ray, true);
	TestTrue(TEXT("render triangle anchor without collision"), Component->Zones[0].Anchor.Mode == EDreamSpatialAnchorMode::Triangle
		&& Component->Zones[0].Anchor.TriangleIndex != INDEX_NONE);
	TestTrue(TEXT("front faces the ray origin"), Component->GetZoneWorldTransform(0, Result)
		&& Result.GetLocation().Equals(FVector(-51, 11, 7), 0.1) && Result.GetUnitAxis(EAxis::X).Equals(Ray));
	Visualizer.SnapToSurface(Origin, -Ray, true);
	FTransform AfterMiss;
	TestTrue(TEXT("a miss leaves the anchor unchanged"), !Visualizer.Status.IsEmpty()
		&& Component->GetZoneWorldTransform(0, AfterMiss) && AfterMiss.Equals(Result));
	return true;
}

namespace DreamSpatialDesignerTests
{
	static TSharedPtr<SWidget> FindControl(const TSharedRef<SWidget>& Widget, FName Tag)
	{
		if (Widget->GetTag() == Tag) return Widget;
		if (FChildren* Children = Widget->GetChildren())
		{
			for (int32 Index = 0; Index < Children->Num(); ++Index)
			{
				if (TSharedPtr<SWidget> Found = FindControl(Children->GetChildAt(Index), Tag)) return Found;
			}
		}
		return nullptr;
	}

	struct FPanelFixture
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
		AActor* Actor = nullptr;
		UDreamSpatialInteractionComponent* Component = nullptr;
		TSharedRef<DreamSpatialDesigner::FSpatialVisualizer> Visualizer = MakeShared<DreamSpatialDesigner::FSpatialVisualizer>();
		TSharedPtr<SWidget> Body;

		bool Setup()
		{
			if (!World) return false;
			FActorSpawnParameters Params;
			Params.ObjectFlags = RF_Transient;
			Actor = World->SpawnActor<AActor>(Params);
			if (!Actor) return false;
			Actor->SetActorLabel(TEXT("Orbital station control console"), false);
			Component = NewObject<UDreamSpatialInteractionComponent>(Actor, TEXT("ConsoleActions"), RF_Transactional);
			Actor->AddInstanceComponent(Component);
			Actor->SetRootComponent(Component);
			Component->RegisterComponent();
			for (const TCHAR* Label : { TEXT("Power"), TEXT("Cooling"), TEXT("Telemetry"), TEXT("Radio"), TEXT("Cargo"), TEXT("Dock") })
			{
				DreamSpatialDesigner::AppendZone(Component->Zones, INDEX_NONE);
				auto& Zone = Component->Zones.Last();
				Zone.Id = FName(Label);
				Zone.Label = FText::FromName(Zone.Id);
			}
			return Bind();
		}

		bool Bind()
		{
			Visualizer->Select(Component, DreamSpatialDesigner::FZoneKey::At(Component->Zones, 1));
			const TWeakObjectPtr<AActor> PreviewActor = Actor;
			Body = DreamSpatialDesigner::CreatePanel(Visualizer, [PreviewActor] { return PreviewActor.Get(); });
			Body->Tick(FGeometry::MakeRoot(FVector2f(520, 1000), FSlateLayoutTransform()), FPlatformTime::Seconds(), 0.016f);
			const auto Arrange = StaticCastSharedPtr<SExpandableArea>(FindControl(Body.ToSharedRef(), TEXT("Spatial.Arrange")));
			if (!Arrange) return false;
			Arrange->SetExpanded(true);
			return true;
		}

		bool Click(FName Tag)
		{
			const auto Button = StaticCastSharedPtr<SButton>(FindControl(Body.ToSharedRef(), Tag));
			if (!Button) return false;
			Button->SimulateClick();
			return true;
		}

		~FPanelFixture()
		{
			Body.Reset();
			Visualizer->EndEditing();
			if (World) World->DestroyWorld(false);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialDesignerPanelTest,
	"DreamGUI.SpatialDesigner.LayoutButtonsPreviewWithoutEditingAndRejectALockedActor",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialDesignerPanelTest::RunTest(const FString&)
{
	const int32 SelectedCount = GEditor->GetSelectedActorCount();
	const int32 History = GEditor->Trans->GetQueueLength();
	DreamSpatialDesignerTests::FPanelFixture Fixture;
	if (!TestTrue(TEXT("isolated editor panel"), Fixture.Setup())) return false;
	const TArray<FDreamSpatialZone> Before = Fixture.Component->Zones;
	const bool bWasDirty = Fixture.Component->GetOutermost()->IsDirty();
	if (!TestTrue(TEXT("press Preview"), Fixture.Click(TEXT("Spatial.Preview")))) return false;
	TestEqual(TEXT("preview covers every zone"), Fixture.Visualizer->LayoutPreview.Num(), Before.Num());
	TestTrue(TEXT("preview target is the same component"), Fixture.Visualizer->LayoutTarget.Get() == Fixture.Component);
	TestTrue(TEXT("clear via panel"), Fixture.Click(TEXT("Spatial.Clear")));
	TestTrue(TEXT("clear removes overlay"), Fixture.Visualizer->LayoutPreview.IsEmpty());
	Fixture.Actor->SetLockLocation(true);
	TestTrue(TEXT("deliver apply immediately after locking"), Fixture.Click(TEXT("Spatial.Apply")));
	if (!TestEqual(TEXT("no zones added or removed"), Fixture.Component->Zones.Num(), Before.Num())) return false;
	for (int32 Index = 0; Index < Before.Num(); ++Index)
	{
		TestTrue(TEXT("unchanged zone"), FDreamSpatialZone::StaticStruct()->CompareScriptStruct(
			&Before[Index], &Fixture.Component->Zones[Index], 0));
	}
	TestEqual(TEXT("no package change"), Fixture.Component->GetOutermost()->IsDirty(), bWasDirty);
	TestEqual(TEXT("no undo step"), GEditor->Trans->GetQueueLength(), History);
	TestEqual(TEXT("level selection unchanged"), GEditor->GetSelectedActorCount(), SelectedCount);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialDesignerInheritedTest,
	"DreamGUI.SpatialDesigner.ChildBlueprintCannotOverrideALockedInheritedZone",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialDesignerInheritedTest::RunTest(const FString&)
{
	using namespace DreamSpatialDesigner;
	auto CreateActorBlueprint = [](UClass* ParentClass)
	{
		const FString Name = TEXT("BP_Spatial_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		auto* Package = CreatePackage(*(TEXT("/Temp/DreamGUITests/") + Name));
		return FKismetEditorUtilities::CreateBlueprint(ParentClass, Package, FName(*Name), BPTYPE_Normal);
	};
	TStrongObjectPtr<UBlueprint> Parent(CreateActorBlueprint(AActor::StaticClass()));
	if (!TestTrue(TEXT("temporary parent Blueprint"), Parent && Parent->SimpleConstructionScript)) return false;
	ON_SCOPE_EXIT { Parent->GetOutermost()->SetDirtyFlag(false); };
	auto* Node = Parent->SimpleConstructionScript->CreateNode(UDreamSpatialInteractionComponent::StaticClass(), TEXT("LockedPanel"));
	if (!TestNotNull(TEXT("spatial SCS node"), Node)) return false;
	auto* Template = Cast<UDreamSpatialInteractionComponent>(Node->ComponentTemplate);
	if (!TestNotNull(TEXT("component template"), Template)) return false;
	Template->bEditableWhenInherited = false;
	AppendZone(Template->Zones, INDEX_NONE);
	AppendZone(Template->Zones, INDEX_NONE);
	Parent->SimpleConstructionScript->AddNode(Node);
	FKismetEditorUtilities::CompileBlueprint(Parent.Get(), EBlueprintCompileOptions::SkipGarbageCollection);
	if (!TestNotNull(TEXT("compiled parent"), Parent->GeneratedClass.Get())) return false;
	TStrongObjectPtr<UBlueprint> Child(CreateActorBlueprint(Parent->GeneratedClass));
	if (!TestTrue(TEXT("temporary child Blueprint"), Child && Child->GeneratedClass)) return false;
	ON_SCOPE_EXIT { Child->GetOutermost()->SetDirtyFlag(false); };

	DreamSpatialDesignerTests::FPanelFixture Fixture;
	if (!TestNotNull(TEXT("temporary editor world"), Fixture.World)) return false;
	Fixture.Actor = Fixture.World->SpawnActor<AActor>(Child->GeneratedClass);
	if (!TestNotNull(TEXT("child instance"), Fixture.Actor)) return false;
	auto* Component = Fixture.Actor->FindComponentByClass<UDreamSpatialInteractionComponent>();
	if (!TestTrue(TEXT("inherited spatial component"), Component && Component->Zones.Num() == 2)) return false;
	Fixture.Component = Component;
	if (!TestTrue(TEXT("bind the actual designer"), Fixture.Bind())) return false;
	TestTrue(TEXT("actor itself remains editable"), CanEdit(Fixture.Actor));
	TestFalse(TEXT("Details editing denied"), CanEditComponent(Component));
	TestFalse(TEXT("zone operations denied"), CanEditZones(Component));
	const auto Before = Component->Zones;
	const int32 History = GEditor->Trans->GetQueueLength();
	TestTrue(TEXT("deliver a stale Apply callback"), Fixture.Click(TEXT("Spatial.Apply")));
	FVector Drag(70, 0, 0);
	FRotator Rotation(0, 30, 0);
	FVector Scale(0, 0.1, 0);
	TestTrue(TEXT("consume locked drag without moving the actor"), Fixture.Visualizer->HandleInputDelta(nullptr, nullptr, Drag, Rotation, Scale));
	Fixture.Visualizer->TrackingStopped(nullptr, true);
	TestFalse(TEXT("no snap"), Fixture.Visualizer->SnapToSurface(FVector::ZeroVector, FVector::ForwardVector, true));
	Fixture.Visualizer->AddZone(Component, true);
	Fixture.Visualizer->RemoveZone();
	if (!TestEqual(TEXT("array length unchanged"), Component->Zones.Num(), Before.Num())) return false;
	for (int32 Index = 0; Index < Before.Num(); ++Index)
	{
		TestTrue(TEXT("no inherited changes"), FDreamSpatialZone::StaticStruct()->CompareScriptStruct(
			&Before[Index], &Component->Zones[Index], 0));
	}
	TestEqual(TEXT("no empty undo records"), GEditor->Trans->GetQueueLength(), History);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialDesignerPermissionTest,
	"DreamGUI.SpatialDesigner.NativeInstanceScriptAndEditorPermissionsMatchDetails",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialDesignerPermissionTest::RunTest(const FString&)
{
	using namespace DreamSpatialDesigner;
	DreamSpatialDesignerTests::FPanelFixture Fixture;
	if (!TestTrue(TEXT("isolated editor panel"), Fixture.Setup())) return false;
	auto* NativeActor = Fixture.World->SpawnActor<ADreamWorldWidgetActor>();
	if (!TestNotNull(TEXT("native world widget"), NativeActor)) return false;
	TestTrue(TEXT("VisibleAnywhere BlueprintReadOnly exposes editable native component"), CanEditComponent(NativeActor->GetWidgetComponent()));
	auto* Component = Fixture.Component;
	if (!TestTrue(TEXT("instance-added component editable"), CanEditZones(Component))) return false;
	{
		auto& LevelEditor = FModuleManager::GetModuleChecked<FLevelEditorModule>("LevelEditor");
		const auto DenyComponent = FAreObjectsEditable::CreateLambda([Component](const TArray<TWeakObjectPtr<UObject>>& Objects)
		{
			return !Objects.ContainsByPredicate([Component](const TWeakObjectPtr<UObject>& Object) { return Object.Get() == Component; });
		});
		LevelEditor.AddEditableObjectPredicate(DenyComponent);
		ON_SCOPE_EXIT { LevelEditor.RemoveEditableObjectPredicate(DenyComponent.GetHandle()); };
		TestTrue(TEXT("filter permits the actor"), CanEdit(Fixture.Actor));
		TestFalse(TEXT("Level Editor predicate vetoes the component"), CanEditZones(Component));
	}
	TestTrue(TEXT("permission restored after editor veto removed"), CanEditZones(Component));

	// Only the isolated fixture is modified. Emulate the two creation paths independently of a user map.
	const EComponentCreationMethod Method = Component->CreationMethod;
	ON_SCOPE_EXIT { Component->ClearUCSModifiedProperties(); Component->CreationMethod = Method; };
	Component->CreationMethod = EComponentCreationMethod::UserConstructionScript;
	TestFalse(TEXT("construction-script-created component cannot retain instance edits"), CanEditComponent(Component));
	Component->CreationMethod = EComponentCreationMethod::SimpleConstructionScript;
	TestTrue(TEXT("SCS allows edits by default"), CanEditZones(Component));
	Component->DetermineUCSModifiedProperties();
	TestTrue(TEXT("UCS overrides do not lock unrelated component fields"), CanEditComponent(Component));
	TestFalse(TEXT("script-assigned Zones cannot be changed by custom tools"), CanEditZones(Component));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamSpatialDesignerRenderTest,
	"DreamGUI.SpatialDesigner.RHI.RenderDesignerWithSelectedZoneAndPreviewGuides",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::NonNullRHI | EAutomationTestFlags::EngineFilter)

bool FDreamSpatialDesignerRenderTest::RunTest(const FString&)
{
	DreamSpatialDesignerTests::FPanelFixture Fixture;
	if (!TestTrue(TEXT("isolated editor panel"), Fixture.Setup())) return false;
	if (!TestTrue(TEXT("preview layout"), Fixture.Click(TEXT("Spatial.Preview")))) return false;

	const TSharedRef<SWidget> Root = SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
		.BorderBackgroundColor(FLinearColor::FromSRGBColor(FColor(26, 28, 33)))
		.Padding(6)
		[ Fixture.Body.ToSharedRef() ];
	const FIntPoint Size(520, 1000);
	TStrongObjectPtr<UTextureRenderTarget2D> Target(NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient));
	Target->ClearColor = FLinearColor::Transparent;
	Target->InitCustomFormat(Size.X, Size.Y, PF_B8G8R8A8, true);
	Target->UpdateResourceImmediate(true);
	auto* Renderer = new FWidgetRenderer(true, true);
	ON_SCOPE_EXIT { BeginCleanup(Renderer); };
	for (int32 Pass = 0; Pass < 4; ++Pass)
	{
		Renderer->DrawWidget(Target.Get(), Root, 1.f, FVector2D(Size), 0.016f);
		FSlateApplication::Get().Tick();
		FlushRenderingCommands();
	}

	FIntPoint Actual;
	TArray<FColor> Pixels;
	if (!TestTrue(TEXT("read the full designer"), UDreamUICaptureLibrary::ReadRenderTargetPixels(Target.Get(), Pixels, Actual)
		&& Actual == Size && Pixels.Num() == Size.X * Size.Y)) return false;
	const FString Path = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(),
		TEXT("DreamGUITests/Captures/SpatialDesigner.png")));
	TestTrue(TEXT("save capture"), UDreamUICaptureLibrary::SavePixelsToPng(Pixels, Actual, Path));
	AddInfo(Path);
	int32 Green = 0, Gold = 0, DetailsText = 0;
	for (int32 Index = 0; Index < Pixels.Num(); ++Index)
	{
		const FColor Pixel = Pixels[Index];
		Green += Pixel.G > 120 && Pixel.G > Pixel.R + 40 && Pixel.G > Pixel.B + 15;
		Gold += Pixel.R > 140 && Pixel.R > Pixel.G + 15 && Pixel.G > Pixel.B + 30;
		DetailsText += Index > Pixels.Num() * 2 / 3 && Pixel.R > 125 && Pixel.G > 125 && Pixel.B > 125;
	}
	TestTrue(TEXT("green proposed frames"), Green > 100);
	TestTrue(TEXT("gold selected frame"), Gold > 30);
	TestTrue(TEXT("reflected details below layout"), DetailsText > 100);
	return true;
}

#endif
