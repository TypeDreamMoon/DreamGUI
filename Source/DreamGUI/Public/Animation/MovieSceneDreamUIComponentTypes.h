// Copyright 2019-Present LexLiu. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "EntitySystem/MovieSceneEntityIDs.h"

class UObject;

/**
 * Identifies one material slot on a bound object. Stores the owner and slot id rather than a raw
 * address into a property container, so Get/Set resolve through the slot registry and never read
 * stale pointers after a widget rebuild.
 */
class DREAMGUI_API FDreamUIMaterialHandle
{
public:
	FDreamUIMaterialHandle()
		: Owner(nullptr)
		, SlotId(NAME_None)
	{}

	FDreamUIMaterialHandle(UObject* InOwner, FName InSlotId)
		: Owner(InOwner)
		, SlotId(InSlotId)
	{}

	friend uint32 GetTypeHash(const FDreamUIMaterialHandle& In)
	{
		return HashCombine(GetTypeHash(In.Owner), GetTypeHash(In.SlotId));
	}
	friend bool operator==(const FDreamUIMaterialHandle& A, const FDreamUIMaterialHandle& B)
	{
		return A.Owner == B.Owner && A.SlotId == B.SlotId;
	}
	friend bool operator!=(const FDreamUIMaterialHandle& A, const FDreamUIMaterialHandle& B)
	{
		return !(A == B);
	}

	/** @return true if this handle names an owner object and a slot */
	bool IsValid() const { return Owner != nullptr && SlotId != NAME_None; }

	UObject* GetOwner() const { return Owner; }
	FName GetSlotId() const { return SlotId; }

private:
	UObject* Owner;
	FName SlotId;
};

namespace UE
{
namespace MovieScene
{

struct FDreamUIMaterialPath
{
	FDreamUIMaterialPath() = default;
	FDreamUIMaterialPath(FName InSlotId)
		: SlotId(InSlotId)
	{}

	FName SlotId = NAME_None;
};

struct DREAMGUI_API FMovieSceneDreamUIComponentTypes
{
	~FMovieSceneDreamUIComponentTypes();

	TComponentTypeID<FDreamUIMaterialPath> DreamUIMaterialPath;
	TComponentTypeID<FDreamUIMaterialHandle> DreamUIMaterialHandle;

	static void Destroy();

	static FMovieSceneDreamUIComponentTypes* Get();

private:
	FMovieSceneDreamUIComponentTypes();
};


} // namespace MovieScene
} // namespace UE
