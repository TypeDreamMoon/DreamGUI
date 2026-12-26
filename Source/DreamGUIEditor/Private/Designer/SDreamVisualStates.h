// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/DreamVisualState.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"

class FDreamWidgetBlueprintEditor;
class FStructOnScope;
class IStructureDetailsView;
class SVerticalBox;
class UDreamWidgetBlueprint;

/** Edit a staged state set, audition it on the preview, then apply it to the text or Blueprint in one transaction. */
class SDreamVisualStates final : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDreamVisualStates) {}
	SLATE_END_ARGS()
	void Construct(const FArguments&, TSharedRef<FDreamWidgetBlueprintEditor> InEditor);
	virtual ~SDreamVisualStates() override;
	virtual void Tick(const FGeometry& Geometry, double Time, float DeltaTime) override;

private:
	TWeakPtr<FDreamWidgetBlueprintEditor> Editor;
	TSharedPtr<FStructOnScope> Data;
	TSharedPtr<IStructureDetailsView> Details;
	TSharedPtr<SVerticalBox> Buttons;
	TStrongObjectPtr<UDreamVisualStatePlayer> Player;
	TWeakObjectPtr<UDreamUserWidget> Preview;
	FString Loaded;
	FText Status;
	bool bRebuildButtons = false;
	bool bAnimate = true;
	bool bDirty = false;
	FName SelectedGroup;
	FName SelectedState;

	FDreamVisualStateSet& Working() const;
	UDreamWidgetBlueprint* Blueprint() const;
	void RebuildButtons();
	void RefreshSurface();
	void Stop();
	void Edited();
	bool Validate();
	FReply Reload();
	FReply AddGroup();
	FReply Capture(EDreamVisualStateProperty Property);
	FReply Play(FName Group, FName State);
	FReply Apply();
};
