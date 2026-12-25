// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/DreamWorldWidgetUserWidget.h"
#include "DreamWorldWorkloadWidget.generated.h"

/** One observable, unannounced binding alongside the two FieldNotify presentation switches. */
UCLASS(NotBlueprintType, HideDropdown)
class UDreamWorldWorkloadWidget : public UDreamWorldWidgetUserWidget
{
	GENERATED_BODY()

public:
	float SampleOpacity = 1.0f;
	mutable int32 GetterCalls = 0;

	UFUNCTION(BlueprintPure, Category = "Test")
	float ReadPanelOpacity() const
	{
		++GetterCalls;
		return SampleOpacity;
	}
};
