// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Event/DreamPointerEventData.h"
#include "DreamSpatialInteractionTestTypes.generated.h"

/** Capture the command delivered through the Blueprint activation delegate. */
UCLASS()
class UDreamSpatialInteractionProbe : public UObject
{
	GENERATED_BODY()

public:
	FName LastAction;
	int32 Calls = 0;

	UFUNCTION()
	void Activated(FName ZoneId, FName Action, UDreamPointerEventData* Pointer)
	{
		LastAction = Action;
		++Calls;
	}
};
