// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Designer/SDreamVisualStates.h"

#include "Core/DreamUserWidget.h"
#include "Core/DreamWidgetTree.h"
#include "Designer/DreamUITextAuthoringGate.h"
#include "Designer/DreamWidgetBlueprintEditor.h"
#include "Designer/DreamWidgetDesignerViewportClient.h"
#include "Designer/DreamWidgetPreviewHost.h"
#include "Designer/SDreamWidgetDesignerViewport.h"
#include "DreamWidgetBlueprint.h"
#include "IStructureDetailsView.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "PropertyEditorModule.h"
#include "ScopedTransaction.h"
#include "Text/DreamUITextWriteBack.h"
#include "Text/DreamUIVisualStateWriteBack.h"
#include "UObject/StructOnScope.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "SDreamVisualStates"

void SDreamVisualStates::Construct(const FArguments&, TSharedRef<FDreamWidgetBlueprintEditor> InEditor)
{
	Editor = InEditor;
	auto& Properties = FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor");
	FDetailsViewArgs Args;
	Args.NameAreaSettings = FDetailsViewArgs::HideNameArea;
	Args.bHideSelectionTip = true;
	Args.bShowOptions = false;
	Data = MakeShared<FStructOnScope>(FDreamVisualStateSet::StaticStruct());
	Details = Properties.CreateStructureDetailView(Args, FStructureDetailsViewArgs(), Data);
	Details->GetOnFinishedChangingPropertiesDelegate().AddSPLambda(this, [this](const FPropertyChangedEvent&) { Edited(); });

	TSharedRef<SWrapBox> CaptureRow = SNew(SWrapBox).UseAllottedSize(true);
	for (int32 Index = 0; Index <= static_cast<int32>(EDreamVisualStateProperty::Shown); ++Index)
	{
		const auto Property = static_cast<EDreamVisualStateProperty>(Index);
		CaptureRow->AddSlot().Padding(1.f)
		[
			SNew(SButton)
			.Text(StaticEnum<EDreamVisualStateProperty>()->GetDisplayNameTextByValue(Index))
			.ToolTipText(LOCTEXT("Pick", "Capture the selected widgets into the last state you previewed."))
			.OnClicked(this, &SDreamVisualStates::Capture, Property)
		];
	}

	ChildSlot
	[
		SNew(SSplitter)
		+ SSplitter::Slot().Value(0.48f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(4)
			[
				SNew(SWrapBox).UseAllottedSize(true)
				+ SWrapBox::Slot().Padding(2)[ SNew(SButton).Text(LOCTEXT("NewGroup", "+ Group")).OnClicked(this, &SDreamVisualStates::AddGroup) ]
				+ SWrapBox::Slot().Padding(2)[ SNew(SButton).Text(LOCTEXT("Reload", "Reload")).OnClicked(this, &SDreamVisualStates::Reload)
					.ToolTipText(LOCTEXT("ReloadHint", "Discard unapplied edits and load the current widget tree.")) ]
				+ SWrapBox::Slot().Padding(2)[ SNew(SButton).Text(LOCTEXT("Apply", "Apply")).OnClicked(this, &SDreamVisualStates::Apply) ]
				+ SWrapBox::Slot().Padding(2)[ SNew(SButton).Text(LOCTEXT("Stop", "Stop preview"))
					.OnClicked_Lambda([this]() { Stop(); return FReply::Handled(); }) ]
				+ SWrapBox::Slot().Padding(3)[ SNew(SCheckBox)
					.IsChecked_Lambda([this]() { return bAnimate ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this](ECheckBoxState Check) { bAnimate = Check == ECheckBoxState::Checked; })
					[ SNew(STextBlock).Text(LOCTEXT("Animate", "Animate")) ] ]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(6, 0)
			[
				SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]() { return Status; })
			]
			+ SVerticalBox::Slot().FillHeight(1).Padding(5)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()[ SAssignNew(Buttons, SVerticalBox) ]
				+ SScrollBox::Slot().Padding(1, 8, 1, 2)
				[ SNew(STextBlock).Text(LOCTEXT("Selection", "Capture selection into the previewed state")) ]
				+ SScrollBox::Slot()[ CaptureRow ]
			]
		]
		+ SSplitter::Slot().Value(0.52f)
		[
			Details->GetWidget().ToSharedRef()
		]
	];
	Reload();
}

SDreamVisualStates::~SDreamVisualStates()
{
	Stop();
}

FDreamVisualStateSet& SDreamVisualStates::Working() const
{
	return *reinterpret_cast<FDreamVisualStateSet*>(Data->GetStructMemory());
}

UDreamWidgetBlueprint* SDreamVisualStates::Blueprint() const
{
	const auto Pinned = Editor.Pin();
	return Pinned ? Pinned->GetWidgetBlueprint() : nullptr;
}

void SDreamVisualStates::RefreshSurface()
{
	const auto Pinned = Editor.Pin();
	const auto View = Pinned ? Pinned->GetViewportWidget() : nullptr;
	if (View && View->GetViewportClient())
	{
		View->GetViewportClient()->Invalidate();
	}
}

void SDreamVisualStates::Stop()
{
	if (Player.IsValid())
	{
		Player->Restore();
		Player.Reset();
		RefreshSurface();
	}
	Preview.Reset();
}

void SDreamVisualStates::Tick(const FGeometry& Geometry, double Time, float DeltaTime)
{
	SCompoundWidget::Tick(Geometry, Time, DeltaTime);
	if (bRebuildButtons)
	{
		RebuildButtons();
	}
	if (!Player.IsValid())
	{
		return;
	}
	const auto Pinned = Editor.Pin();
	const auto Host = Pinned ? Pinned->GetPreviewHost() : nullptr;
	if (!Host || !Preview.IsValid() || Host->GetPreviewWidget() != Preview.Get())
	{
		Stop();
		return;
	}
	if (Player->NeedsTick())
	{
		Player->Advance(DeltaTime);
		RefreshSurface();
	}
}

void SDreamVisualStates::RebuildButtons()
{
	bRebuildButtons = false;
	Buttons->ClearChildren();
	for (const FDreamVisualStateGroup& Group : Working().Groups)
	{
		TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true);
		Row->AddSlot().Padding(3.f)[ SNew(STextBlock).Text(FText::FromName(Group.Name)) ];
		for (const FDreamVisualState& State : Group.States)
		{
			Row->AddSlot().Padding(2.f)
			[
				SNew(SButton).Text(FText::FromName(State.Name))
				.ButtonColorAndOpacity_Lambda([this, Name = Group.Name, Target = State.Name]()
				{
					const bool bActive = Player.IsValid() && Player->Current(Name) == Target;
					return bActive ? FSlateColor(FLinearColor(0.08f, 0.55f, 0.83f)) : FSlateColor(FLinearColor::White);
				})
				.OnClicked(this, &SDreamVisualStates::Play, Group.Name, State.Name)
			];
		}
		Buttons->AddSlot().AutoHeight()[ Row ];
	}
}

bool SDreamVisualStates::Validate()
{
	const auto* BP = Blueprint();
	if (!BP || !BP->WidgetTree)
	{
		Status = LOCTEXT("NoTree", "Compile the widget before editing states.");
		return false;
	}
	if (Loaded != FDreamUIVisualStateWriteBack::Describe(BP->WidgetTree->VisualStates))
	{
		Status = LOCTEXT("Conflict", "The widget states changed outside this panel. Reload to use the current version.");
		return false;
	}
	FString Error;
	int32 BadGroup;
	if (!Working().Validate(*BP->WidgetTree, BP->GeneratedClass, Error, BadGroup))
	{
		Status = FText::FromString(Error);
		return false;
	}
	return true;
}

void SDreamVisualStates::Edited()
{
	Stop();
	bRebuildButtons = true;
	bDirty = true;
	if (Validate())
	{
		Status = LOCTEXT("Staged", "Unapplied edits. Click a state to preview, then Apply to save the change.");
	}
}

FReply SDreamVisualStates::Reload()
{
	Stop();
	SelectedGroup = SelectedState = NAME_None;
	const auto* BP = Blueprint();
	Details->SetStructureData(nullptr);
	Working() = BP && BP->WidgetTree ? BP->WidgetTree->VisualStates : FDreamVisualStateSet();
	Loaded = FDreamUIVisualStateWriteBack::Describe(Working());
	Details->SetStructureData(Data);
	bDirty = false;
	bRebuildButtons = true;
	Status = LOCTEXT("Ready", "Pick a state to preview. Edit groups, states, overrides and transitions on the right.");
	return FReply::Handled();
}

FReply SDreamVisualStates::AddGroup()
{
	Details->SetStructureData(nullptr);
	auto& Groups = Working().Groups;
	FName Name;
	int32 Number = 1;
	do
	{
		Name = FName(*FString::Printf(TEXT("Group%d"), Number++));
	} while (Groups.ContainsByPredicate([Name](const auto& Entry) { return Entry.Name == Name; }));
	auto& Group = Groups.AddDefaulted_GetRef();
	Group.Name = Name;
	Group.States.AddDefaulted_GetRef().Name = TEXT("Normal");
	Group.States.AddDefaulted_GetRef().Name = TEXT("Active");
	Group.Transitions.AddDefaulted();
	Details->SetStructureData(Data);
	Edited();
	return FReply::Handled();
}

FReply SDreamVisualStates::Capture(EDreamVisualStateProperty Property)
{
	const auto Pinned = Editor.Pin();
	auto* Group = Working().Groups.FindByPredicate([this](const auto& Entry) { return Entry.Name == SelectedGroup; });
	auto* State = Group ? Group->States.FindByPredicate([this](const auto& Entry) { return Entry.Name == SelectedState; }) : nullptr;
	if (!State || !Pinned || Pinned->GetSelectedWidgets().IsEmpty())
	{
		Status = LOCTEXT("NeedSelection", "Click a state and select one or more widgets in the hierarchy first.");
		return FReply::Handled();
	}
	Details->SetStructureData(nullptr);
	for (const auto& Selection : Pinned->GetSelectedWidgets())
	{
		if (const UDreamWidget* Widget = Selection.Get())
		{
			const FName Name = UDreamWidgetTree::MakeWidgetVariableName(Widget);
			auto* Item = State->Overrides.FindByPredicate([&](const FDreamVisualOverride& Value)
			{
				return Value.Target == Name && Value.Property == Property;
			});
			if (!Item)
			{
				Item = &State->Overrides.AddDefaulted_GetRef();
			}
			Item->Property = Property;
			Item->Capture(*Widget);
		}
	}
	Details->SetStructureData(Data);
	Edited();
	return FReply::Handled();
}

FReply SDreamVisualStates::Play(FName Group, FName State)
{
	const auto Pinned = Editor.Pin();
	const auto Host = Pinned ? Pinned->GetPreviewHost() : nullptr;
	if (!Host || !Validate())
	{
		return FReply::Handled();
	}
	auto* Widget = Host->GetPreviewWidget();
	if (!Widget || !Widget->GetWidgetTree())
	{
		Status = LOCTEXT("NoPreview", "Open a compiled widget in the Designer viewport to preview states.");
		return FReply::Handled();
	}
	if (!Player.IsValid() || Preview.Get() != Widget)
	{
		Stop();
		Preview = Widget;
		Player.Reset(NewObject<UDreamVisualStatePlayer>());
		Player->Initialize(*Widget, Working(), true);
	}
	Player->Set(Group, State, bAnimate);
	SelectedGroup = Group;
	SelectedState = State;
	Status = FText::Format(LOCTEXT("Playing", "Previewing {0} / {1}. {2}"), FText::FromName(Group), FText::FromName(State),
		bDirty ? LOCTEXT("Unsaved", "Edits are staged.") : FText::GetEmpty());
	RefreshSurface();
	return FReply::Handled();
}

FReply SDreamVisualStates::Apply()
{
	Stop();
	const auto Pinned = Editor.Pin();
	const auto Host = Pinned ? Pinned->GetPreviewHost() : nullptr;
	auto* BP = Blueprint();
	if (!Host || !BP || !Validate())
	{
		return FReply::Handled();
	}
	auto* Tree = BP->WidgetTree.Get();
	if (FDreamUIVisualStateWriteBack::Describe(Working()) == Loaded)
	{
		Status = LOCTEXT("NoChanges", "No state changes to apply.");
		return FReply::Handled();
	}
	FScopedTransaction Transaction(LOCTEXT("ApplyTransaction", "Edit Visual States"));
	if (DreamUITextAuthoring::IsTextAuthored(BP))
	{
		const auto WriteBack = Pinned->GetTextWriteBack();
		FString Error, Updated;
		if (!WriteBack || !FDreamUIVisualStateWriteBack::Plan(WriteBack->GetDocumentText(), WriteBack->GetFilePath(),
			*Tree, BP->PropertyBindings, Working(), Updated, Error) || !WriteBack->ApplyTextChange(Updated, Error))
		{
			Status = Error.IsEmpty() ? LOCTEXT("NoDoc", "The source document is unavailable.") : FText::FromString(Error);
			return FReply::Handled();
		}
	}
	Tree->Modify();
	Tree->VisualStates = Working();
	FBlueprintEditorUtils::MarkBlueprintAsModified(BP);
	Host->CompileBlueprint();
	if (BP->Status == BS_Error)
	{
		Status = LOCTEXT("Failed", "Changes applied. See Compiler Results for errors.");
	}
	else
	{
		Reload();
		Status = LOCTEXT("Applied", "Applied and compiled. Save the widget Blueprint to keep the asset changes.");
	}
	return FReply::Handled();
}

#undef LOCTEXT_NAMESPACE
