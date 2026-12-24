// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamXRSmoke.generated.h"

class ACameraActor;
class APlayerController;
class UDreamRectBlock;
class UDreamText;
class UDreamWidget;
class UDreamXRPointerComponent;
class UDreamPointerEventData;

/** Opt-in development scene. Shipping never instantiates this subsystem. */
UCLASS(Transient)
class UDreamXRSmoke : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UDreamWidget> Panel;

	struct FProbe
	{
		TWeakObjectPtr<UDreamXRPointerComponent> Pointer;
		TWeakObjectPtr<UDreamWidget> Marker;
		TWeakObjectPtr<UDreamRectBlock> Tile;
		TWeakObjectPtr<UDreamText> Counter;
		int32 Count = 0;
		int32 Clicks = 0;
		int32 HitFrames = 0;
		bool bTrigger = false;
	};
	FProbe Probes[3];
	TWeakObjectPtr<ACameraActor> Camera;
	TWeakObjectPtr<AActor> Board;
	TWeakObjectPtr<UDreamText> Status;
	TWeakObjectPtr<UDreamWidget> Progress;
	double LastReport = 0.0;
	int32 FrameCount = 0;
	int32 Warmup = 0;
	bool bFailed = false;
	bool bWasStereo = false;
	bool bAnchoredToHead = false;
	bool bDesktop = false;
	int32 PreviewReports = 0;

	bool Start(APlayerController* Player);
	void PlaceBoard(APlayerController* Player);
	void Click(UDreamPointerEventData* Data, int32 TileIndex);
	void UpdatePointers(APlayerController* Player, float DeltaTime);
};
