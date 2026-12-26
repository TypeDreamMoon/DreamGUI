// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UDreamWidget;
class UWorld;

/** Development-only inspection of the most recent result processed by one real pointer. */
namespace DreamUIInspector
{
	DECLARE_MULTICAST_DELEGATE_ThreeParams(FPicked, UDreamWidget*, int32, int32);
	DREAMGUIINPUT_API FPicked& OnPicked();
	DREAMGUIINPUT_API UDreamWidget* FindHit(UWorld* World, int32 User, int32 Pointer);
	DREAMGUIINPUT_API bool Pick(UWorld* World, int32 User, int32 Pointer, FOutputDevice& Output);

	void Startup();
	void Shutdown();
}
