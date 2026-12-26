// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Spatial/DreamSpatialVisualizer.h"

#include "Core/DreamUIRuntimeObject.h"
#include "Core/DreamUIFontData_BaseObject.h"
#include "Core/DreamUserWidget.h"
#include "Core/DreamWorldWidgetComponent.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Extensions/DreamSpatialLayout.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "IDetailsView.h"
#include "IStructureDetailsView.h"
#include "Kismet2/ComponentEditorUtils.h"
#include "PropertyEditorModule.h"
#include "PropertyPath.h"
#include "Rendering/DrawElements.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Widgets/SLeafWidget.h"
#include "Selection.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SDreamSpatialDesigner"

namespace DreamSpatialDesigner
{
	static AActor* LevelSelection()
	{
		if (!GEditor || GEditor->PlayWorld || GEditor->GetSelectedActorCount() != 1)
		{
			return nullptr;
		}
		return GEditor->GetSelectedActors()->GetTop<AActor>();
	}

	static bool IsPanel(const USceneComponent* Component)
	{
		return IsValid(Component) && !Component->HasAnyFlags(RF_Transient)
			&& (Component->IsA<UDreamSpatialInteractionComponent>() || Component->IsA<UDreamWorldWidgetComponent>());
	}

	/** A fitted oblique view of the candidate panels, including the direction of each front face. */
	class SDreamLayoutGuide final : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(SDreamLayoutGuide) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, TSharedRef<FSpatialVisualizer> InVisualizer)
		{
			Controller = InVisualizer;
		}

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(240, 122); }

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&, FSlateWindowElementList& Elements,
			int32 Layer, const FWidgetStyle&, bool) const override
		{
			const auto* Component = Controller->LayoutTarget.Get();
			const auto* Target = Component ? Component->ResolveTarget() : nullptr;
			const FVector2D Size = Geometry.GetLocalSize();
			if (!Target || Component->Zones.Num() != Controller->LayoutPreview.Num() || Size.X < 24 || Size.Y < 24)
			{
				return Layer;
			}

			const FTransform Origin = Target->GetComponentTransform();
			auto Project = [&Origin](const FVector& Position)
			{
				const FVector Local = Origin.InverseTransformPositionNoScale(Position);
				return FVector2D(Local.Y + Local.X * 0.42, -Local.Z - Local.X * 0.32);
			};
			FBox2D Bounds(ForceInit);
			TArray<FVector2D> Points;
			for (int32 Index = 0; Index < Component->Zones.Num(); ++Index)
			{
				const FPanelFrame Frame{ Controller->LayoutPreview[Index], Component->Zones[Index].Size };
				if (!Frame.IsValid())
				{
					return Layer;
				}
				for (const FVector& P : { Frame.Point(0, 0), Frame.Point(1, 0), Frame.Point(1, 1), Frame.Point(0, 1),
					Frame.World.GetLocation(), Frame.World.GetLocation() - Frame.World.GetUnitAxis(EAxis::X) * 40. })
				{
					Bounds += Points.Add_GetRef(Project(P));
				}
			}
			if (Points.IsEmpty()) return Layer;
			const double Scale = FMath::Min((Size.X - 22.) / FMath::Max(1., Bounds.GetSize().X),
				(Size.Y - 22.) / FMath::Max(1., Bounds.GetSize().Y));
			auto Pixel = [&](int32 Index)
			{
				return FVector2f(Size * 0.5 + (Points[Index] - Bounds.GetCenter()) * Scale);
			};
			FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(), FAppStyle::GetBrush("WhiteBrush"),
				ESlateDrawEffect::None, FLinearColor(0.008f, 0.014f, 0.022f));
			const int32 Selected = Controller->Spatial() == Component ? Controller->SelectedIndex() : INDEX_NONE;
			for (int32 I = 0; I < Points.Num(); I += 6)
			{
				const FLinearColor Color = I / 6 == Selected ? FLinearColor(1.f, 0.62f, 0.08f) : FLinearColor(0.16f, 0.94f, 0.5f);
				FSlateDrawElement::MakeLines(Elements, Layer + 1, Geometry.ToPaintGeometry(),
					TArray<FVector2f>{ Pixel(I), Pixel(I + 1), Pixel(I + 2), Pixel(I + 3), Pixel(I) }, ESlateDrawEffect::None, Color, true, 2.f);
				FSlateDrawElement::MakeLines(Elements, Layer + 1, Geometry.ToPaintGeometry(),
					TArray<FVector2f>{ Pixel(I + 4), Pixel(I + 5) }, ESlateDrawEffect::None, Color, true, 2.f);
			}
			return Layer + 1;
		}

	private:
		TSharedPtr<FSpatialVisualizer> Controller;
	};

	class SDreamSpatialDesigner final : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SDreamSpatialDesigner) {}
		SLATE_END_ARGS()

		void Construct(const FArguments&, TSharedRef<FSpatialVisualizer> InVisualizer, TFunction<AActor*()> InSelection);
		virtual ~SDreamSpatialDesigner() override
		{
			ReleasePreview();
			Visualizer->ClearPreview();
		}

		virtual void Tick(const FGeometry&, double, float) override
		{
			AActor* Actor = SelectedActor();
			USceneComponent* Chosen = nullptr;
			if (Actor)
			{
				auto* Selected = GEditor->GetSelectedComponents()->GetTop<USceneComponent>();
				auto* Active = Cast<USceneComponent>(Visualizer->GetEditedComponent());
				if (IsPanel(Selected) && Selected->GetOwner() == Actor)
				{
					Chosen = Selected;
				}
				else if (IsPanel(Active) && Active->GetOwner() == Actor)
				{
					Chosen = Active;
				}
				else
				{
					Chosen = Actor->FindComponentByClass<UDreamSpatialInteractionComponent>();
					if (!Chosen)
					{
						Chosen = Actor->FindComponentByClass<UDreamWorldWidgetComponent>();
					}
				}
			}
			if (Target.IsStale() || Target.Get() != Chosen)
			{
				Target = Chosen;
				Details->SetObject(Chosen);
				LastIndex = INDEX_NONE;
				Visualizer->ClearPreview();
			}
			const int32 Index = CurrentIndex();
			if (Index != LastIndex && Index != INDEX_NONE)
			{
				FPropertyPath Path;
				Path.AddProperty(FPropertyInfo(ZoneProperty()));
				Path.AddProperty(FPropertyInfo(ZoneProperty()->Inner, Index));
				Details->ScrollPropertyIntoView(Path, true);
				Details->HighlightProperty(Path);
			}
			LastIndex = Index;
			UpdatePreview();
		}

	private:
		AActor* SelectedActor() const
		{
			AActor* Actor = Selection();
			return CanEdit(Actor) ? Actor : nullptr;
		}

		bool CanEditTarget() const
		{
			return Target.IsValid() && Target->GetOwner() == Selection() && CanEditComponent(Target.Get());
		}

		bool CanEditZoneTarget() const
		{
			auto* Component = Spatial();
			return Component && Component->GetOwner() == Selection() && CanEditZones(Component);
		}

		bool IsPropertyReadOnly(const FPropertyAndParent& Row) const
		{
			auto* Component = Target.Get();
			if (const auto* Zones = Spatial(); Zones && (&Row.Property == ZoneProperty() || Row.ParentProperties.Contains(ZoneProperty())))
			{
				return !CanEditZoneTarget();
			}
			if (!Component || Component->CreationMethod != EComponentCreationMethod::SimpleConstructionScript)
			{
				return false;
			}
			TSet<const FProperty*> ScriptProperties;
			Component->GetUCSModifiedProperties(ScriptProperties);
			return ScriptProperties.Contains(&Row.Property) || Row.ParentProperties.ContainsByPredicate(
				[&ScriptProperties](const FProperty* Parent) { return ScriptProperties.Contains(Parent); });
		}

		UDreamSpatialInteractionComponent* Spatial() const { return Cast<UDreamSpatialInteractionComponent>(Target.Get()); }
		int32 CurrentIndex() const { return Spatial() && Visualizer->Spatial() == Spatial() ? Visualizer->SelectedIndex() : INDEX_NONE; }

		UClass* WidgetClass() const
		{
			if (const auto* Host = Cast<UDreamWorldWidgetComponent>(Target.Get()))
			{
				return Host->GetWidgetClass().Get();
			}
			const int32 Index = CurrentIndex();
			return Index != INDEX_NONE ? Spatial()->Zones[Index].WidgetClass.Get() : nullptr;
		}

		FReply OpenWidget()
		{
			if (UClass* Class = WidgetClass(); Class && Class->ClassGeneratedBy)
			{
				GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Class->ClassGeneratedBy);
			}
			return FReply::Handled();
		}

		FReply AddComponent()
		{
			AActor* Actor = SelectedActor();
			if (Actor && CanEditComponent(Actor->GetRootComponent()))
			{
				const FScopedTransaction Transaction(LOCTEXT("Attach", "Add DreamGUI spatial interaction"));
				Actor->Modify();
				Actor->GetRootComponent()->Modify();
				const FString Name = FComponentEditorUtils::GenerateValidVariableName(UDreamSpatialInteractionComponent::StaticClass(), Actor);
				auto* NewComponent = NewObject<UDreamSpatialInteractionComponent>(Actor, FName(*Name), RF_Transactional);
				Actor->AddInstanceComponent(NewComponent);
				NewComponent->SetupAttachment(Actor->GetRootComponent());
				const FZoneKey Key = AppendZone(NewComponent->Zones, INDEX_NONE);
				NewComponent->OnComponentCreated();
				NewComponent->RegisterComponent();
				Visualizer->Activate(NewComponent, Key);
			}
			return FReply::Handled();
		}

		void Choose(TWeakObjectPtr<USceneComponent> Component, FZoneKey Key)
		{
			if (Component.IsValid() && Component->GetOwner() == SelectedActor())
			{
				Visualizer->Activate(Component.Get(), Key);
			}
		}

		TSharedRef<SWidget> PanelMenu()
		{
			FMenuBuilder Menu(true, nullptr);
			if (AActor* Actor = SelectedActor())
			{
				TInlineComponentArray<USceneComponent*> Components(Actor);
				for (USceneComponent* Component : Components)
				{
					if (!IsPanel(Component))
					{
						continue;
					}
					const TWeakObjectPtr<USceneComponent> Weak = Component;
					Menu.BeginSection(NAME_None, FText::FromString(Component->GetName()));
					Menu.AddMenuEntry(LOCTEXT("Select", "Edit component"), FText::GetEmpty(), FSlateIcon(),
						FUIAction(FExecuteAction::CreateSP(this, &SDreamSpatialDesigner::Choose, Weak, FZoneKey{})));
					if (const auto* Zones = Cast<UDreamSpatialInteractionComponent>(Component))
					{
						for (int32 Index = 0; Index < Zones->Zones.Num(); ++Index)
						{
							const FDreamSpatialZone& Zone = Zones->Zones[Index];
							const FText Name = FText::Format(LOCTEXT("Zone", "[{0}]  {1}"), FText::AsNumber(Index), FText::FromName(Zone.Id));
							Menu.AddMenuEntry(Name, Zone.Label, FSlateIcon(),
								FUIAction(FExecuteAction::CreateSP(this, &SDreamSpatialDesigner::Choose, Weak, FZoneKey::At(Zones->Zones, Index))));
						}
					}
					Menu.EndSection();
				}
			}
			return Menu.MakeWidget();
		}

		FReply Layout(bool bApply)
		{
			auto* Component = Spatial();
			if (!CanEditZoneTarget())
			{
				return FReply::Handled();
			}

			const auto& Settings = *reinterpret_cast<const FDreamSpatialLayoutSettings*>(LayoutData->GetStructMemory());
			Visualizer->ClearPreview();
			FString Error;
			if (bApply)
			{
				FScopedTransaction Transaction(LOCTEXT("LayoutUndo", "Arrange DreamGUI zones"));
				Component->Modify(false);
				if (UDreamSpatialLayoutLibrary::ApplySpatialLayout(Component, Settings, Error))
				{
					Component->MarkPackageDirty();
					NotifyEdit(Component, EPropertyChangeType::ValueSet);
				}
				else
				{
					Transaction.Cancel();
				}
			}
			else if (UDreamSpatialLayoutLibrary::ComputeSpatialLayout(Component, Settings, Visualizer->LayoutPreview, Error))
			{
				Visualizer->LayoutTarget = Component;
			}
			Visualizer->Status = FText::FromString(Error);
			GEditor->RedrawLevelEditingViewports();
			return FReply::Handled();
		}

		void ReleasePreview()
		{
			if (IsValid(Preview.Get()) && !IsEngineExitRequested())
			{
				Preview->DestroyComponent();
			}
			Preview.Reset();
			PreviewStyle.Reset();
			PreviewFont.Reset();
		}

		void WorldCleanup(UWorld* World, bool, bool)
		{
			if (Preview && Preview->GetWorld() == World)
			{
				ReleasePreview();
			}
		}

		void UpdatePreview()
		{
			auto* Component = Spatial();
			const int32 Index = CurrentIndex();
			const bool bBuiltIn = WidgetClass() == nullptr;
			UClass* Class = bBuiltIn ? UDreamUserWidget::StaticClass() : WidgetClass();
			FTransform World;
			if (!bPreview || Index == INDEX_NONE || !IsValid(Class) || Class->HasAnyClassFlags(CLASS_Abstract)
				|| !Component->GetZoneWorldTransform(Index, World))
			{
				ReleasePreview();
				return;
			}
			const FDreamSpatialZone& Zone = Component->Zones[Index];
			const FVector2D Size = Zone.Size;
			if (Size.ContainsNaN() || Size.X <= 0 || Size.Y <= 0)
			{
				ReleasePreview();
				return;
			}
			// This host is never an instance component on the level actor. Destroy it before PIE/map teardown.
			if (!Preview || Preview->GetWorld() != Component->GetWorld() || bBuiltIn != bPreviewBuiltIn)
			{
				ReleasePreview();
				Preview.Reset(NewObject<UDreamWorldWidgetComponent>(Component->GetWorld(), NAME_None, DreamUI::RuntimeObjectFlags));
				Preview->RegisterComponentWithWorld(Component->GetWorld());
				bPreviewBuiltIn = bBuiltIn;
				PreviewStyle.Reset();
			}
			if (!Preview->GetComponentTransform().Equals(World))
			{
				Preview->SetWorldTransform(World);
			}
			if (Preview->GetUseDesignSize() || !Preview->GetDrawSize().Equals(Size))
			{
				Preview->SetDrawSize(Size);
			}
			if (Preview->GetWidgetClass().Get() != Class)
			{
				Preview->SetWidgetClass(Class);
			}
			if (bBuiltIn && (!PreviewStyle.IsSet() || PreviewStyle->Id != Zone.Id || !PreviewStyle->Label.EqualTo(Zone.Label)
				|| PreviewStyle->Size != Size || PreviewStyle->Color != Zone.Color || PreviewFont.Get() != Component->LabelFont.Get()))
			{
				UDreamSpatialInteractionComponent::StyleZonePreview(Preview.Get(), Zone, Component->LabelFont.Get());
				PreviewFont = Component->LabelFont.Get();
				PreviewStyle = Zone;
			}
		}

		TSharedPtr<FSpatialVisualizer> Visualizer;
		TFunction<AActor*()> Selection;
		TWeakObjectPtr<USceneComponent> Target;
		TStrongObjectPtr<UDreamWorldWidgetComponent> Preview;
		TSharedPtr<IDetailsView> Details;
		TSharedPtr<IStructureDetailsView> LayoutDetails;
		TSharedPtr<FStructOnScope> LayoutData;
		int32 LastIndex = INDEX_NONE;
		bool bPreview = false;
		bool bPreviewBuiltIn = false;
		TOptional<FDreamSpatialZone> PreviewStyle;
		TWeakObjectPtr<UDreamUIFontData_BaseObject> PreviewFont;
	};

	void SDreamSpatialDesigner::Construct(const FArguments&, TSharedRef<FSpatialVisualizer> InVisualizer, TFunction<AActor*()> InSelection)
	{
		Visualizer = InVisualizer;
		Selection = MoveTemp(InSelection);
		auto& PropertyEditor = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
		FDetailsViewArgs Args;
		Args.NameAreaSettings = FDetailsViewArgs::HideNameArea;
		Args.bHideSelectionTip = true;
		Details = PropertyEditor.CreateDetailView(Args);
		Details->SetIsPropertyEditingEnabledDelegate(FIsPropertyEditingEnabled::CreateSP(this, &SDreamSpatialDesigner::CanEditTarget));
		Details->SetIsPropertyReadOnlyDelegate(FIsPropertyReadOnly::CreateSP(this, &SDreamSpatialDesigner::IsPropertyReadOnly));
		Args.bAllowSearch = false;
		Args.bShowOptions = false;
		LayoutData = MakeShared<FStructOnScope>(FDreamSpatialLayoutSettings::StaticStruct());
		LayoutDetails = PropertyEditor.CreateStructureDetailView(Args, FStructureDetailsViewArgs(), LayoutData);
		auto ClearLayout = [this](const FPropertyChangedEvent&)
		{
			Visualizer->ClearPreview();
			Visualizer->Status = FText::GetEmpty();
			GEditor->RedrawLevelEditingViewports();
		};
		LayoutDetails->GetOnFinishedChangingPropertiesDelegate().AddSPLambda(this, ClearLayout);
		Details->OnFinishedChangingProperties().AddSPLambda(this, [this, ClearLayout](const FPropertyChangedEvent& Event)
		{
			ClearLayout(Event);
			// A rename changes the key itself. Keep the current zone active only for that explicit edit.
			if (auto* Component = Spatial(); Component && Component == Visualizer->Spatial()
				&& Event.GetPropertyName() == GET_MEMBER_NAME_CHECKED(FDreamSpatialZone, Id)
				&& Component->Zones.IsValidIndex(LastIndex) && CurrentIndex() == INDEX_NONE)
			{
				Visualizer->Select(Component, FZoneKey::At(Component->Zones, LastIndex));
			}
		});
		FWorldDelegates::OnWorldCleanup.AddSP(this, &SDreamSpatialDesigner::WorldCleanup);
		FEditorDelegates::PreBeginPIE.AddSPLambda(this, [this](bool) { ReleasePreview(); });

		auto Toggle = [this](const FText& Name, bool& Flag)
		{
			return SNew(SCheckBox)
				.IsChecked_Lambda([&Flag] { return Flag ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this, &Flag](ECheckBoxState State)
				{
					Flag = State == ECheckBoxState::Checked;
					if (!bPreview)
					{
						ReleasePreview();
					}
					GEditor->RedrawLevelEditingViewports();
				})
				[ SNew(STextBlock).Text(Name) ];
		};
		const auto HasZone = [this] { return CanEditZoneTarget() && CurrentIndex() != INDEX_NONE; };
		const auto HasSpatial = [this] { return CanEditZoneTarget(); };
		ChildSlot.Padding(8)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
			[
				SNew(STextBlock).AutoWrapText(true)
				.Text_Lambda([this]
				{
					if (AActor* Actor = SelectedActor())
					{
						return FText::FromString(Actor->GetActorLabel());
					}
					return LOCTEXT("SelectActor", "Select one unlocked actor in the Level Editor outside play mode.");
				})
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)
				[
					SNew(SComboButton)
					.IsEnabled_Lambda([this] { return Target.IsValid(); })
					.OnGetMenuContent(this, &SDreamSpatialDesigner::PanelMenu)
					.ButtonContent()
					[
						SNew(STextBlock)
						.Text_Lambda([this]
						{
							if (!Target.IsValid())
							{
								return LOCTEXT("Empty", "No world UI");
							}
							const int32 Index = CurrentIndex();
							return Index == INDEX_NONE ? FText::FromString(Target->GetName()) :
								FText::Format(LOCTEXT("Active", "{0} / {1}"), FText::FromString(Target->GetName()), FText::FromName(Spatial()->Zones[Index].Id));
						})
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
				[
					SNew(SButton).Text(LOCTEXT("NewComponent", "+ Interaction"))
					.ToolTipText(LOCTEXT("NewHelp", "Attach a spatial interaction component with one zone to this actor."))
					.IsEnabled_Lambda([this] { AActor* Actor = SelectedActor(); return Actor && CanEditComponent(Actor->GetRootComponent()); })
					.OnClicked(this, &SDreamSpatialDesigner::AddComponent)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton).Text(LOCTEXT("Add", "+ Zone")).IsEnabled_Lambda(HasSpatial)
					.OnClicked_Lambda([this] { Visualizer->AddZone(Spatial(), false); return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)
				[
					SNew(SButton).Text(LOCTEXT("Copy", "Duplicate")).IsEnabled_Lambda(HasZone)
					.OnClicked_Lambda([this] { Visualizer->AddZone(Spatial(), true); return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton).Text(LOCTEXT("Remove", "Remove")).IsEnabled_Lambda(HasZone)
					.OnClicked_Lambda([this] { Visualizer->RemoveZone(); return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right)
				[
					SNew(SButton).Text(LOCTEXT("Open", "Open Widget"))
					.IsEnabled_Lambda([this] { return WidgetClass() && WidgetClass()->ClassGeneratedBy != nullptr; })
					.OnClicked(this, &SDreamSpatialDesigner::OpenWidget)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()[ Toggle(LOCTEXT("Labels", "Labels"), Visualizer->bLabels) ]
				+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0)[ Toggle(LOCTEXT("Depth", "X-ray"), Visualizer->bThroughWalls) ]
				+ SHorizontalBox::Slot().AutoWidth()[ Toggle(LOCTEXT("Preview", "Zone preview"), bPreview) ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
			[
				SNew(STextBlock).AutoWrapText(true)
				.Text_Lambda([this]
				{
					if (Target.IsValid() && !CanEditTarget())
					{
						return LOCTEXT("Locked", "Read-only component. Check Level Editor permissions, inheritance and construction scripts.");
					}
					if (Spatial() && !CanEditZoneTarget())
					{
						return LOCTEXT("ZonesLocked", "Zones are read-only. Check the owning Blueprint and its construction script.");
					}
					if (!Visualizer->Status.IsEmpty())
					{
						return Visualizer->Status;
					}
					const int32 Index = CurrentIndex();
					if (Index == INDEX_NONE)
					{
						return LOCTEXT("Pick", "Click a panel in the viewport or choose it above. Press F to frame the selection.");
					}
					const auto* Component = Spatial();
					const FName Id = Component->Zones[Index].Id;
					if (Id.IsNone() || Component->Zones.IndexOfByPredicate([Id](const FDreamSpatialZone& Zone) { return Zone.Id == Id; }) != Index)
					{
						return LOCTEXT("Id", "Choose a unique, non-empty zone ID for runtime input.");
					}
					FTransform World;
					if (!Component->GetZoneWorldTransform(Index, World))
					{
						return LOCTEXT("Anchor", "Anchor unavailable. Check the target, socket, spline or triangle.");
					}
					return LOCTEXT("Gestures", "W / E / R transform the zone. Ctrl-click snaps to a surface. Ctrl-Shift-click binds to a target mesh triangle.");
				})
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 3)
			[
				SNew(SExpandableArea).Tag("Spatial.Arrange").InitiallyCollapsed(true)
				.Visibility_Lambda([this] { return Spatial() ? EVisibility::Visible : EVisibility::Collapsed; })
				.AreaTitle(LOCTEXT("Title", "Arrange all zones"))
				.BodyContent()
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).HeightOverride(220)[ LayoutDetails->GetWidget().ToSharedRef() ]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SDreamLayoutGuide, Visualizer.ToSharedRef())
						.ToolTipText(LOCTEXT("GuideHelp", "Fitted view of the proposed layout. Gold marks the selected zone. Centre lines point out of each front face."))
						.Visibility_Lambda([this] { return Visualizer->LayoutTarget.IsValid() ? EVisibility::Visible : EVisibility::Collapsed; })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SButton).Tag("Spatial.Preview").Text(LOCTEXT("Guides", "Preview")).IsEnabled_Lambda(HasSpatial).OnClicked(this, &SDreamSpatialDesigner::Layout, false)
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
						[
							SNew(SButton).Tag("Spatial.Apply").Text(LOCTEXT("Apply", "Apply to all")).IsEnabled_Lambda(HasSpatial).OnClicked(this, &SDreamSpatialDesigner::Layout, true)
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SButton).Tag("Spatial.Clear").Text(LOCTEXT("Clear", "Clear preview"))
							.OnClicked_Lambda([this]
							{
								Visualizer->ClearPreview();
								GEditor->RedrawLevelEditingViewports();
								return FReply::Handled();
							})
						]
					]
				]
			]
			+ SVerticalBox::Slot().FillHeight(1)[ Details.ToSharedRef() ]
		];
	}

	TSharedRef<SWidget> CreatePanel(TSharedRef<FSpatialVisualizer> Visualizer, TFunction<AActor*()> Selection)
	{
		return SNew(SDreamSpatialDesigner, Visualizer, MoveTemp(Selection));
	}

	TSharedRef<SDockTab> SpawnTab(const FSpawnTabArgs&, TSharedRef<FSpatialVisualizer> Visualizer)
	{
		return SNew(SDockTab).TabRole(ETabRole::NomadTab)
		[
			CreatePanel(Visualizer, &LevelSelection)
		];
	}
}

#undef LOCTEXT_NAMESPACE
