// Copyright 2019-Present LexLiu. All Rights Reserved.
// Modified by TypeDreamMoon.

#include "Core/DreamUIManager.h"
#include "Core/DreamUIWorldContext.h"

#include "DreamGUI.h"
#include "Utils/DreamUIUtils.h"
#include "Core/DreamUserWidget.h"
#include "Core/Components/DreamWidget.h"
#include "Engine/GameInstance.h"
#include "Core/Components/DreamCanvas.h"
#include "Event/DreamBaseRaycaster.h"
#include "Engine/World.h"
#include "Core/DreamUISettings.h"
#include "Core/DreamUIFontData_FreeTypeRender.h"
#include "Core/Components/DreamVisual.h"
#include "Engine/Engine.h"
#include "DreamUIRender/DreamUIRenderer.h"
#include "Core/IDreamUICultureChangedInterface.h"
#include "Core/DreamUIBehaviour.h"
#include "Core/Components/DreamLayout.h"
#include "DreamUIRender/DreamUIGizmoMesh.h"
#include "CoreGlobals.h"
#if WITH_EDITOR
#include "Editor.h"
#include "EditorViewportClient.h"
#include "Core/DreamUISpriteData.h"
#endif

#define LOCTEXT_NAMESPACE "DreamUIManager"
#define ENABLED_DreamGUI_DEBUG_DUMP				0
#define ENABLED_DreamGUI_DEBUG_LAYOUT_FRAME		0

void UDreamUIManagerWorldSubsystem::AddRaycaster(UDreamBaseRaycaster* InRaycaster)
{
	if (auto Instance = GetInstance(InRaycaster->GetWorld()))
	{
		auto& AllRaycasterArray = Instance->AllRaycasterArray;
		if (AllRaycasterArray.Contains(InRaycaster))return;
		AllRaycasterArray.Add(InRaycaster);
		Instance->BumpHitTestGeneration();
	}
}
void UDreamUIManagerWorldSubsystem::RemoveRaycaster(UDreamBaseRaycaster* InRaycaster)
{
	if (auto Instance = GetInstance(InRaycaster->GetWorld()))
	{
		int32 index;
		if (Instance->AllRaycasterArray.Find(InRaycaster, index))
		{
			Instance->AllRaycasterArray.RemoveAt(index);
			Instance->BumpHitTestGeneration();
		}
	}
}

void UDreamUIManagerWorldSubsystem::BumpHitTestGenerationFor(const UObject* InWorldContext)
{
	UWorld* World = InWorldContext != nullptr ? InWorldContext->GetWorld() : nullptr;
	if (UDreamUIManagerWorldSubsystem* Instance = World != nullptr ? GetInstance(World) : nullptr)
	{
		Instance->BumpHitTestGeneration();
	}
}

void UDreamUIManagerWorldSubsystem::AddSelectable(UDreamUIBehaviour* InSelectable)
{
	if (auto Instance = GetInstance(InSelectable->GetWorld()))
	{
		bool bAlreadyAdded = false;
		Instance->SelectableKeys.Add(FObjectKey(InSelectable), &bAlreadyAdded);
#if !UE_BUILD_SHIPPING && ENABLED_DreamGUI_DEBUG_DUMP
		if (bAlreadyAdded)
		{
			UE_LOG(DreamGUI, Error, TEXT("[%s].%d break here for debug"), ANSI_TO_TCHAR(__FUNCTION__), __LINE__);
			FDebug::DumpStackTraceToLog(ELogVerbosity::Warning);
		}
#endif
		if (!bAlreadyAdded)
		{
			Instance->AllSelectableArray.Add(InSelectable);
		}
	}
}
void UDreamUIManagerWorldSubsystem::RemoveSelectable(UDreamUIBehaviour* InSelectable)
{
	if (auto Instance = GetInstance(InSelectable->GetWorld()))
	{
		if (Instance->SelectableKeys.Remove(FObjectKey(InSelectable)))
		{
			Instance->AllSelectableArray.RemoveSingle(InSelectable);
		}
	}
}

#undef LOCTEXT_NAMESPACE
