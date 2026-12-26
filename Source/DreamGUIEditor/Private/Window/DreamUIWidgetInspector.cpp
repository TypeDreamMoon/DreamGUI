// Copyright 2019-Present LexLiu. All Rights Reserved.

#include "Window/DreamUIWidgetInspector.h"

#include "DetailLayoutBuilder.h"
#include "Core/DreamUIManager.h"
#include "Core/DreamTextUserWidget.h"
#include "Designer/DreamUITextAuthoringGate.h"
#include "DreamGUIEditorModule.h"
#include "DreamWidgetBlueprint.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Framework/Docking/TabManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "Text/DreamUIBridgeService.h"
#include "Text/DreamUISourceFile.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Designer/SDreamWidgetDesignerDetails.h"
#include "Designer/DreamWidgetEditorHierarchyView.h"
#include "Widgets/Docking/SDockTab.h"

#define LOCTEXT_NAMESPACE "DreamUIWidgetInspector"

namespace DreamInspectorLocal
{
	static const FDreamUINode* FindNode(const FDreamUINode& Node, const FString& Id)
	{
		if (Node.Id.Equals(Id, ESearchCase::CaseSensitive)) return &Node;
		for (const auto& Child : Node.Children)
		{
			if (const auto* Found = FindNode(Child, Id)) return Found;
		}
		return nullptr;
	}

	static UDreamWidgetBlueprint* BlueprintOf(UDreamWidget* Widget)
	{
		// Named slots can put a widget under a different component. Its tree still owns the source.
		for (auto* Owner = Widget->GetTypedOuter<UDreamUserWidget>(); IsValid(Owner); Owner = Owner->GetTypedOuter<UDreamUserWidget>())
		{
			if (auto* Source = Cast<UDreamWidgetBlueprint>(Owner->GetClass()->ClassGeneratedBy)) return Source;
		}
		for (auto* Parent = Widget; IsValid(Parent); Parent = Parent->GetParent())
		{
			if (auto* Source = Cast<UDreamWidgetBlueprint>(Parent->GetClass()->ClassGeneratedBy)) return Source;
		}
		return nullptr;
	}
}

void SDreamUIWidgetInspector::Inspect(UDreamWidget* Widget, int32 User, int32 Pointer)
{
	if (!IsValid(Widget) || !IsValid(Widget->GetWorld()) || !Widget->HasRegistered()) return;
	const TWeakObjectPtr<UDreamWidget> WeakWidget(Widget);
	auto Tab = FGlobalTabmanager::Get()->TryInvokeTab(FDreamGUIEditorModule::DreamUIWidgetInspectorTabName);
	if (!Tab || !WeakWidget.IsValid() || Tab->GetContent()->GetType() != FName(TEXT("SDreamUIWidgetInspector"))) return;
	auto Inspector = StaticCastSharedRef<SDreamUIWidgetInspector>(Tab->GetContent());
	if (Inspector->GetWorld() != Widget->GetWorld()) Inspector->AssignWorld(Widget->GetWorld());
	if (!WeakWidget.IsValid()) return;
	if (auto* Selection = UDreamUISelection::GetInstance(Widget->GetWorld()))
	{
		Selection->SelectNone();
		if (!WeakWidget.IsValid()) return;
		Selection->SelectWidget(Widget);
		if (WeakWidget.IsValid() && Inspector->HierarchyView) Inspector->HierarchyView->SetSelectionByNodeObject(Widget);
	}
}

void SDreamUIWidgetInspector::RefreshSource()
{
	SourceAsset.Reset();
	SourceFile.Reset();
	NodeId.Reset();
	Line = Column = 0;
	SourceLabel = LOCTEXT("SelectOne", "Select a widget to locate its source.");
	auto* Selection = UDreamUISelection::GetInstance(World.Get());
	if (!Selection) return;
	const auto Widgets = Selection->GetSelectedWidgets();
	if (Widgets.Num() != 1 || !Widgets[0].IsValid()) return;
	auto* Widget = Widgets[0].Get();
	SourceAsset = DreamUIInspector::ResolveSource(Widget, SourceFile, Line, Column);
	if (Line > 0)
	{
		NodeId = Widget->GetDisplayName();
		SourceLabel = FText::FromString(FString::Printf(TEXT("%s(%d,%d)"), *SourceFile, Line, Column));
	}
	else if (!SourceFile.IsEmpty()) SourceLabel = FText::FromString(SourceFile);
	else if (SourceAsset.IsValid()) SourceLabel = FText::FromString(SourceAsset->GetPathName());
	else SourceLabel = FText::FromString(Widget->GetClass()->GetPathName());
}

UDreamWidgetBlueprint* DreamUIInspector::ResolveSource(UDreamWidget* Widget, FString& File, int32& Line, int32& Column)
{
	File.Reset();
	Line = Column = 0;
	if (!IsValid(Widget)) return nullptr;
	auto* Asset = DreamInspectorLocal::BlueprintOf(Widget);
	if (!IsValid(Asset) || !DreamUITextAuthoring::IsTextAuthored(Asset)) return Asset;
	const FString Path = UDreamTextUserWidget::ResolveDuiFilePath(DreamUITextAuthoring::GetAuthoredSourcePath(Asset));
	FString Text;
	if (Path.IsEmpty() || !FFileHelper::LoadFileToString(Text, *Path)) return Asset;
	File = Path;
	const FString Id = Widget->GetDisplayName();
	if (Id.IsEmpty()) return Asset;
	FDreamUIAst Ast;
	FDreamUIDiagnosticBag Diagnostics;
	FDreamUISourceFile::Parse(Text, FPaths::GetCleanFilename(File), Ast, Diagnostics, FDreamUISourceFile::MakeFileImportReader());
	if (const auto* Node = Ast.bHasRoot ? DreamInspectorLocal::FindNode(Ast.Root, Id) : nullptr)
	{
		Line = Node->Location.Line;
		Column = Node->Location.Column;
	}
	return Asset;
}

FReply SDreamUIWidgetInspector::RevealSource()
{
	// A file may have changed since the pick.
	RefreshSource();
	if (!SourceFile.IsEmpty() && !FDreamUIBridgeService::WriteRevealToEditor(SourceFile, FMath::Max(1, Line), FMath::Max(1, Column), NodeId))
	{
		SourceLabel = LOCTEXT("BridgeFailed", "Could not write the VS Code reveal request.");
	}
	return FReply::Handled();
}


void SDreamUIWidgetInspector::Construct(const FArguments& Args, TSharedPtr<SDockTab> InOwnerTab)
{
	OwnerTab = InOwnerTab;
	InOwnerTab->SetOnTabClosed(SDockTab::FOnTabClosedCallback::CreateSP(this, &SDreamUIWidgetInspector::CloseTabCallback));
	// No subscriptions here: World is still null at construction, so the manager lookup never found
	// anything and the handlers this used to install were never installed. AssignWorld is where the
	// tab learns which world it is showing, and that is where it subscribes.
	ChildSlot
	[
		SAssignNew(ContentBox, SBox)
	];
}

void SDreamUIWidgetInspector::AssignWorld(UWorld* InWorld)
{
	// The tab is reused across worlds, so the previous world's subscriptions have to come OFF before
	// the next ones go on. Without this the widget accumulated one handler per world it was ever
	// pointed at, and the first EndPlay from any of them blanked the world actually on screen.
	if (UDreamUIManagerWorldSubsystem* PreviousManager = UDreamUIManagerWorldSubsystem::GetInstance(World.Get()))
	{
		PreviousManager->OnEndPlay.Remove(EndPlayHandle);
		PreviousManager->OnDreamUIWidgetOutlinerChanged.Remove(OutlinerChangedHandle);
	}
	if (auto* Selection = UDreamUISelection::GetInstance(World.Get()))
	{
		Selection->OnSelectionChanged.Remove(SelectionHandle);
	}
	SelectionHandle.Reset();
	EndPlayHandle.Reset();
	OutlinerChangedHandle.Reset();

	World = InWorld;
	if (UDreamUIManagerWorldSubsystem* DreamUIManager = UDreamUIManagerWorldSubsystem::GetInstance(World.Get()))
	{
		const TWeakObjectPtr<UWorld> SubscribedWorld = World;
		if (auto* Selection = UDreamUISelection::GetInstance(World.Get()))
		{
			SelectionHandle = Selection->OnSelectionChanged.AddSP(this, &SDreamUIWidgetInspector::RefreshSource);
		}
		EndPlayHandle = DreamUIManager->OnEndPlay.AddSPLambda(this, [this, SubscribedWorld]()
		{
			// A handler that outlived the world it was made for must not clear the current one.
			if (World != SubscribedWorld)
			{
				return;
			}
			World = nullptr;
			RefreshContent();
		});
		OutlinerChangedHandle = DreamUIManager->OnDreamUIWidgetOutlinerChanged.AddSPLambda(this, [this]()
		{
			if (HierarchyView.IsValid())
			{
				HierarchyView->RequestRefresh();
			}
		});
	}
	RefreshContent();
}

void SDreamUIWidgetInspector::CloseTabCallback(TSharedRef<SDockTab> TabClosed)
{
	if (auto Selection = UDreamUISelection::GetInstance(World.Get()))
	{
		Selection->SelectNone();
	}
}
void SDreamUIWidgetInspector::RefreshContent()
{
	if (World.IsValid())
	{
		RefreshSource();
		ContentBox->SetContent(
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(4)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text_Lambda([this] { return SourceLabel; })
					.ToolTipText_Lambda([this] { return SourceLabel; })
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton).Text(LOCTEXT("Source", "Reveal .dui"))
					.ToolTipText(LOCTEXT("RevealHint", "Send the current location to the DreamGUI extension in VS Code."))
					.IsEnabled_Lambda([this] { return !SourceFile.IsEmpty(); })
					.OnClicked(this, &SDreamUIWidgetInspector::RevealSource)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
				[
					SNew(SButton).Text(LOCTEXT("Blueprint", "Open Blueprint"))
					.IsEnabled_Lambda([this] { return SourceAsset.IsValid(); })
					.OnClicked_Lambda([this]
					{
						if (GEditor && SourceAsset.IsValid())
						{
							GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(SourceAsset.Get());
						}
						return FReply::Handled();
					})
				]
			]
			+ SVerticalBox::Slot().FillHeight(1)
			[
				SNew(SSplitter)
				.Orientation(EOrientation::Orient_Horizontal)
				+ SSplitter::Slot()
				[
					SAssignNew(HierarchyView, SDreamWidgetEditorHierarchyView, World.Get())
				]
				+ SSplitter::Slot()
				[
					SNew(SDreamWidgetDesignerDetails, World.Get())
				]
			]);
	}
	else
	{
		ContentBox->SetContent(
			SNew(SBox)
			.VAlign(VAlign_Center)
			.HAlign(HAlign_Center)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text(LOCTEXT("NoValidWorld", "Not valid world!"))
				.Font(IDetailLayoutBuilder::GetDetailFont())
			]
			);
		if (const TSharedPtr<SDockTab> Tab = OwnerTab.Pin())
		{
			Tab->RequestCloseTab();
		}
	}
}
#undef LOCTEXT_NAMESPACE