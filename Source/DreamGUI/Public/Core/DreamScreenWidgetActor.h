// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.
//
// Contributed with the assistance of Tencent Hunyuan Hy (an AI model), 2026-12-21.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Core/DreamScreenWidgetComponent.h"
#include "DreamScreenWidgetActor.generated.h"

/**
 * An actor that is nothing but a screen-space DreamUI marker: what dragging a marker class into a
 * level produces. The screen-space counterpart of ADreamWorldWidgetActor.
 *
 * The actor's location is the world point the marker tracks -- move the actor and the on-screen
 * marker follows it, kept at a fixed screen size and always facing the camera. Everything the
 * marker needs lives on the root UDreamScreenWidgetComponent, so there is no tick and no logic on
 * the actor itself; hide the usual actor categories to keep the details panel focused on the UI.
 */
UCLASS(ClassGroup = (DreamGUI), DisplayName = "DreamUI Screen Widget Actor",
	HideCategories = (Rendering, Replication, Collision, HLOD, Physics, Networking, Input, Actor, Navigation, LevelInstance, Cooking))
class DREAMGUI_API ADreamScreenWidgetActor : public AActor
{
	GENERATED_BODY()

public:
	ADreamScreenWidgetActor();

	/** The screen widget component that is this actor's root. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Screen")
	UDreamScreenWidgetComponent* GetWidgetComponent() const { return WidgetComponent; }

protected:
	/** The root component: everything this actor is. */
	UPROPERTY(Category = "DreamGUI", VisibleAnywhere, BlueprintReadOnly, meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UDreamScreenWidgetComponent> WidgetComponent;
};
