// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Internationalization/Text.h"
#include "UObject/NameTypes.h"

class UMaterialInterface;
class UClass;

/** One material slot an object exposes to Sequencer material tracks. */
struct FDreamUIMaterialSlotInfo
{
	/** Stable identifier of the slot (for example Brush.ResourceObject or OverrideMaterial). */
	FName SlotId = NAME_None;

	/** Label shown in the Sequencer Add Track menu. */
	FText DisplayName;
};

/**
 * Material slots Sequencer material tracks can read and assign on DreamGUI objects.
 *
 * Each slot belongs to the module that owns its component class: core Visual slots are registered
 * on first use, and extension modules register theirs in StartupModule and remove them in
 * ShutdownModule. Getters and setters call the component's own accessors so assigning a material
 * dirties geometry and refreshes mesh sections. The core module therefore never has to name
 * extension classes, and effects' transient MaterialOverride is left alone.
 *
 * Game thread only.
 */
class FDreamUIMaterialSlots
{
public:
	using FGetMaterialFn = TFunction<UMaterialInterface*(UObject*)>;
	using FSetMaterialFn = TFunction<void(UObject*, UMaterialInterface*)>;
	using FIsInheritedFn = TFunction<bool(UObject*)>;

	/** Register a slot. Supply InIsInherited when clearing the override restores a fallback material. */
	static DREAMGUI_API void Register(UClass* InClass, FName InSlotId, const FText& InDisplayName,
		FGetMaterialFn InGetter, FSetMaterialFn InSetter, FIsInheritedFn InIsInherited = {});

	/** Removes every slot registered on exactly InClass; registrations on subclasses are kept. */
	static DREAMGUI_API void Unregister(UClass* InClass);

	/** Whether InObject has a registered material slot called InSlotId. */
	static DREAMGUI_API bool HasSlot(UObject* InObject, FName InSlotId);

	/** Whether the slot inherits a material instead of storing an explicit override. */
	static DREAMGUI_API bool IsInherited(UObject* InObject, FName InSlotId);

	/** Material currently in the slot, or null when the slot is unknown or holds no material. */
	static DREAMGUI_API UMaterialInterface* GetMaterial(UObject* InObject, FName InSlotId);

	/** Writes a material into the slot through its setter. Unknown slots are ignored. */
	static DREAMGUI_API void SetMaterial(UObject* InObject, FName InSlotId, UMaterialInterface* InMaterial);

	/** Slots available on InObject's class, most-derived registration winning per SlotId. */
	static DREAMGUI_API void GetSlots(UObject* InObject, TArray<FDreamUIMaterialSlotInfo>& OutSlots);
};
