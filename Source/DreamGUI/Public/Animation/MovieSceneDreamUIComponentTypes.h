// Copyright 2019-Present LexLiu. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "EntitySystem/MovieSceneEntityIDs.h"

/** The binding owns the object identity. Only the slot survives in the handle when Sequencer replaces a widget. */
class DREAMGUI_API FDreamUIMaterialHandle
{
public:
	FDreamUIMaterialHandle() = default;
	explicit FDreamUIMaterialHandle(FName InSlotId) : SlotId(InSlotId) {}

	friend uint32 GetTypeHash(const FDreamUIMaterialHandle& In)
	{
		return GetTypeHash(In.SlotId);
	}
	friend bool operator==(const FDreamUIMaterialHandle& A, const FDreamUIMaterialHandle& B)
	{
		return A.SlotId == B.SlotId;
	}
	friend bool operator!=(const FDreamUIMaterialHandle& A, const FDreamUIMaterialHandle& B)
	{
		return !(A == B);
	}

	bool IsValid() const { return SlotId != NAME_None; }
	FName GetSlotId() const { return SlotId; }

private:
	FName SlotId = NAME_None;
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
