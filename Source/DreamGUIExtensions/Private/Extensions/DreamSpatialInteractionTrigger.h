// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "Event/Interface/DreamPointerLongPressInterface.h"
#include "Interaction/UIEventTrigger.h"
#include "DreamSpatialInteractionTrigger.generated.h"

/** Uses the input user's hold threshold, drag cancellation and per-pointer clock. */
UCLASS(Transient, NotBlueprintable, HideDropdown)
class UDreamSpatialInteractionTrigger : public UUIEventTrigger, public IDreamPointerLongPressInterface
{
	GENERATED_BODY()

public:
	FDreamUIMulticastDelegatePointerEventData OnHeld;

	virtual bool OnPointerLongPress_Implementation(UDreamPointerEventData* EventData) override
	{
		OnHeld.Broadcast(EventData);
		return GetAllowEventBubbleUp();
	}
};
