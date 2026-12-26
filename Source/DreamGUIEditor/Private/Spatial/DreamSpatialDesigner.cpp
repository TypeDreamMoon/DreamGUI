// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Spatial/DreamSpatialDesigner.h"

#include "Spatial/DreamSpatialVisualizer.h"
#include "Core/DreamWorldWidgetComponent.h"
#include "Editor.h"
#include "Editor/UnrealEdEngine.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "Kismet2/ComponentEditorUtils.h"
#include "LevelEditor.h"
#include "LevelUtils.h"
#include "Misc/CoreDelegates.h"
#include "UnrealEdGlobals.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "DreamSpatialDesigner"

namespace DreamSpatialDesigner
{
	static const FName TabId(TEXT("DreamSpatialDesigner"));
	static TSharedPtr<FSpatialVisualizer> RegisteredVisualizer;
	static FDelegateHandle InitHandle;

	static void RegisterVisualizers()
	{
		if (!GUnrealEd || RegisteredVisualizer)
		{
			return;
		}

		RegisteredVisualizer = MakeShared<FSpatialVisualizer>();
		GUnrealEd->RegisterComponentVisualizer(UDreamSpatialInteractionComponent::StaticClass()->GetFName(), RegisteredVisualizer);
		GUnrealEd->RegisterComponentVisualizer(UDreamWorldWidgetComponent::StaticClass()->GetFName(), RegisteredVisualizer);
		RegisteredVisualizer->OnRegister();
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabId, FOnSpawnTab::CreateStatic(&SpawnTab, RegisteredVisualizer.ToSharedRef()))
			.SetDisplayName(LOCTEXT("Tab", "DreamGUI 3D Designer"))
			.SetTooltipText(LOCTEXT("Tooltip", "Edit DreamGUI world widgets and interaction zones in the level viewport."))
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetLevelEditorCategory());
	}

	void Register()
	{
		if (!GIsEditor || IsRunningCommandlet())
		{
			return;
		}
		if (GUnrealEd)
		{
			RegisterVisualizers();
		}
		else if (!InitHandle.IsValid())
		{
			InitHandle = FCoreDelegates::GetOnPostEngineInit().AddStatic(&RegisterVisualizers);
		}
	}

	void Unregister()
	{
		FCoreDelegates::GetOnPostEngineInit().Remove(InitHandle);
		InitHandle.Reset();
		if (!RegisteredVisualizer)
		{
			return;
		}
		if (FSlateApplication::IsInitialized())
		{
			if (TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->FindExistingLiveTab(FTabId(TabId)))
			{
				Tab->RequestCloseTab();
			}
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabId);
		}
		if (GUnrealEd)
		{
			if (GUnrealEd->ComponentVisManager.GetActiveComponentVis() == RegisteredVisualizer)
			{
				GUnrealEd->ComponentVisManager.ClearActiveComponentVis();
			}
			GUnrealEd->UnregisterComponentVisualizer(UDreamSpatialInteractionComponent::StaticClass()->GetFName());
			GUnrealEd->UnregisterComponentVisualizer(UDreamWorldWidgetComponent::StaticClass()->GetFName());
		}
		RegisteredVisualizer.Reset();
	}

	static bool LevelEditorAllows(UObject* Object)
	{
		const auto* LevelEditor = FModuleManager::GetModulePtr<FLevelEditorModule>("LevelEditor");
		return LevelEditor && LevelEditor->AreObjectsEditable({ TWeakObjectPtr<UObject>(Object) });
	}

	bool CanEdit(AActor* Actor)
	{
		return GEditor && !GEditor->PlayWorld && IsValid(Actor) && !Actor->IsActorBeingDestroyed()
			&& Actor->GetWorld() && Actor->GetWorld()->WorldType == EWorldType::Editor
			&& Actor->IsEditable() && !Actor->IsLockLocation() && !FLevelUtils::IsLevelLocked(Actor)
			&& LevelEditorAllows(Actor);
	}

	bool CanEditComponent(USceneComponent* Component)
	{
		// Mirror the Level Editor's component-instance and inherited-subobject checks. Native members
		// only need to be exposed to Details, even if the pointer itself is read-only.
		if (!IsValid(Component) || Component->IsTemplate() || Component->IsBeingDestroyed()
			|| !CanEdit(Component->GetOwner()) || !LevelEditorAllows(Component)
			|| !FComponentEditorUtils::CanEditComponentInstance(Component, Component->GetAttachParent(), false))
		{
			return false;
		}
		if (Component->CreationMethod == EComponentCreationMethod::Instance)
		{
			return true;
		}
		const auto* Template = Cast<UActorComponent>(Component->GetArchetype());
		return Component->IsEditableWhenInherited() && (!Template || Template->IsEditableWhenInherited());
	}

	bool CanEditZones(UDreamSpatialInteractionComponent* Component)
	{
		if (!CanEditComponent(Component) || !Component->CanEditChange(ZoneProperty()))
		{
			return false;
		}
		if (Component->CreationMethod == EComponentCreationMethod::SimpleConstructionScript)
		{
			// An otherwise editable Blueprint component can have just its zone array set by the actor's script.
			TSet<const FProperty*> ScriptProperties;
			Component->GetUCSModifiedProperties(ScriptProperties);
			return !ScriptProperties.Contains(ZoneProperty());
		}
		return true;
	}

	FZoneKey FZoneKey::At(const TArray<FDreamSpatialZone>& Zones, int32 Index)
	{
		return Zones.IsValidIndex(Index) ? FZoneKey{ Zones[Index].Id, Index } : FZoneKey{};
	}

	int32 FZoneKey::Find(const TArray<FDreamSpatialZone>& Zones) const
	{
		if (Zones.IsValidIndex(Index) && Zones[Index].Id == Id)
		{
			return Index;
		}
		return Id.IsNone() ? INDEX_NONE : Zones.IndexOfByPredicate([this](const FDreamSpatialZone& Zone) { return Zone.Id == Id; });
	}

	FZoneKey AppendZone(TArray<FDreamSpatialZone>& Zones, int32 CopyIndex)
	{
		const bool bCopy = Zones.IsValidIndex(CopyIndex);
		FDreamSpatialZone Zone = bCopy ? Zones[CopyIndex] : FDreamSpatialZone{};
		TSet<FName> Existing;
		for (const FDreamSpatialZone& Item : Zones)
		{
			Existing.Add(Item.Id);
		}
		int32 Number = 1;
		do
		{
			Zone.Id = FName(*FString::Printf(TEXT("Zone_%d"), Number++));
		}
		while (Existing.Contains(Zone.Id));

		if (bCopy)
		{
			Zone.Anchor.LocalPosition += Zone.Anchor.LocalRotation.RotateVector(
				FVector(0, FMath::Abs(Zone.Size.X * Zone.Anchor.Scale3D.Y) + 10, 0));
		}
		else
		{
			Zone.Label = FText::FromName(Zone.Id);
			Zone.Anchor.LocalPosition.Y = Zones.Num() * (Zone.Size.X + 10);
		}
		const int32 NewIndex = Zones.Add(MoveTemp(Zone));
		return FZoneKey::At(Zones, NewIndex);
	}

	bool FPanelFrame::IsValid() const
	{
		return World.IsValid() && !Size.ContainsNaN() && !Pivot.ContainsNaN() && Size.X > 0 && Size.Y > 0;
	}

	FVector FPanelFrame::Point(double U, double V) const
	{
		return World.TransformPosition(FVector(0, (U - Pivot.X) * Size.X, (V - Pivot.Y) * Size.Y));
	}

	FBox FPanelFrame::Bounds() const
	{
		FBox Box(ForceInit);
		Box += Point(0, 0);
		Box += Point(1, 0);
		Box += Point(1, 1);
		Box += Point(0, 1);
		return Box;
	}

	FTransform SnapTransform(const FTransform& World, const FVector& Location, const FVector& Normal)
	{
		// DreamGUI's front faces -X. Keep text upright on walls and preserve the right axis on floors.
		const FMatrix Rotation = FMath::Abs(Normal.Z) > 0.99
			? FRotationMatrix::MakeFromXY(-Normal, World.GetUnitAxis(EAxis::Y))
			: FRotationMatrix::MakeFromXZ(-Normal, FVector::UpVector);
		return FTransform(Rotation.ToQuat(), Location, World.GetScale3D());
	}

	FTransform TransformByDelta(const FTransform& World, const FVector& Drag, const FRotator& Rotation, const FVector& Scale)
	{
		// Avoid a singular frame without flipping an already mirrored panel to a positive scale.
		FVector Value = World.GetScale3D() + Scale;
		for (int32 Axis = 0; Axis < 3; ++Axis)
		{
			Value[Axis] = World.GetScale3D()[Axis] < 0 ? FMath::Min(-0.001, Value[Axis]) : FMath::Max(0.001, Value[Axis]);
		}
		return FTransform((Rotation.Quaternion() * World.GetRotation()).GetNormalized(), World.GetLocation() + Drag, Value);
	}

	FArrayProperty* ZoneProperty()
	{
		return FindFProperty<FArrayProperty>(UDreamSpatialInteractionComponent::StaticClass(),
			GET_MEMBER_NAME_CHECKED(UDreamSpatialInteractionComponent, Zones));
	}

	void NotifyEdit(UDreamSpatialInteractionComponent* Component, EPropertyChangeType::Type Change)
	{
		FComponentVisualizer::NotifyPropertyModified(Component, ZoneProperty(), Change);
		GEditor->RedrawLevelEditingViewports();
	}
}

#undef LOCTEXT_NAMESPACE
