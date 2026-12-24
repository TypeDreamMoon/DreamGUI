// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Core/DreamTextUserWidget.h"
#include "Core/DreamWorldLOD.h"
#include "DreamWorldWidgetUserWidget.generated.h"

/** Optional .dui parent. Bind Shown <- ShowWorldDetails or Shown <- ShowWorldSummary on child groups. */
UCLASS(BlueprintType, Blueprintable, DisplayName = "DreamUI World Widget Content")
class DREAMGUI_API UDreamWorldWidgetUserWidget : public UDreamTextUserWidget
{
	GENERATED_BODY()

public:
	UPROPERTY(Transient, BlueprintReadOnly, FieldNotify, Category = "DreamGUI|World")
	EDreamWorldLOD WorldLOD = EDreamWorldLOD::Full;

	UPROPERTY(Transient, BlueprintReadOnly, FieldNotify, Category = "DreamGUI|World")
	bool ShowWorldDetails = true;

	UPROPERTY(Transient, BlueprintReadOnly, FieldNotify, Category = "DreamGUI|World")
	bool ShowWorldSummary = false;

private:
	friend class UDreamWorldWidgetComponent;
	void ApplyWorldLOD(EDreamWorldLOD NewLOD);
};
