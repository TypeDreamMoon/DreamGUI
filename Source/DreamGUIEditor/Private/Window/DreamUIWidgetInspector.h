// Copyright 2019-Present LexLiu. All Rights Reserved.

#include "Widgets/SCompoundWidget.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Views/STableViewBase.h"
#pragma once

class UDreamWidget;
class UDreamWidgetBlueprint;
class SDreamWidgetEditorHierarchyView;

namespace DreamUIInspector
{
	/** A missing node leaves the file available with zero coordinates. An absent file leaves the Blueprint. */
	DREAMGUIEDITOR_API UDreamWidgetBlueprint* ResolveSource(UDreamWidget* Widget, FString& File, int32& Line, int32& Column);
}

/**
 * 
 */
class SDreamUIWidgetInspector : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDreamUIWidgetInspector) {}
	
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs, TSharedPtr<SDockTab> InOwnerTab);

	UWorld* GetWorld()const { return World.Get(); }
	void AssignWorld(UWorld* InWorld);
	static void Inspect(UDreamWidget* Widget, int32 User, int32 Pointer);
private:
	TWeakObjectPtr<UWorld> World;
	TSharedPtr<SBox> ContentBox;
	TWeakPtr<SDockTab> OwnerTab;
	/** Subscriptions on the world currently assigned, so AssignWorld can take them off again. */
	FDelegateHandle EndPlayHandle;
	FDelegateHandle OutlinerChangedHandle;
	FDelegateHandle SelectionHandle;
	TWeakObjectPtr<UDreamWidgetBlueprint> SourceAsset;
	FString SourceFile;
	FString NodeId;
	int32 Line = 0;
	int32 Column = 0;
	FText SourceLabel;
	void RefreshSource();
	FReply RevealSource();
	void CloseTabCallback(TSharedRef<SDockTab> TabClosed);
	TSharedPtr<SDreamWidgetEditorHierarchyView> HierarchyView;
	void RefreshContent();
};
