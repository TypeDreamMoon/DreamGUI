// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/DreamVisualState.h"
#include "Core/DreamWidgetPropertyBinding.h"

struct DREAMGUIEDITOR_API FDreamUIVisualStateWriteBack
{
	/** Preserve unaffected token spans and verify the new text builds the requested set before writing anything. */
	static bool Plan(const FString& Source, const FString& Filename, const UDreamWidgetTree& Tree,
		TConstArrayView<FDreamWidgetPropertyBinding> Bindings, const FDreamVisualStateSet& Desired,
		FString& Updated, FString& Error);

	/** Canonical comparison ignores inactive editor fields and line numbers. */
	static FString Describe(const FDreamVisualStateSet& Set);
};
