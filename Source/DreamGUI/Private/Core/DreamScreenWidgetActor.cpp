// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.
//
// Contributed with the assistance of Tencent Hunyuan Hy (an AI model), 2026-12-21.

#include "Core/DreamScreenWidgetActor.h"

#include "Core/DreamScreenWidgetComponent.h"

ADreamScreenWidgetActor::ADreamScreenWidgetActor()
{
	// No actor tick: the component ticks itself to project the world location onto the screen.
	PrimaryActorTick.bCanEverTick = false;
	PrimaryActorTick.bStartWithTickEnabled = false;

	WidgetComponent = CreateDefaultSubobject<UDreamScreenWidgetComponent>(TEXT("WidgetComponent"));
	RootComponent = WidgetComponent;
}
