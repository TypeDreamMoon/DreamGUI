// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"
#include "UObject/WeakObjectPtrTemplates.h"

class UDreamWidget;
class UWorld;

/** Indices refer to arrays in this snapshot only. INDEX_NONE means absent or outside the capture limit. */
struct FDreamUIProfileWidget
{
	FString Name;
	FString Path;
	TWeakObjectPtr<UDreamWidget> Widget;
	int32 CanvasIndex = INDEX_NONE;
	/** Axis-aligned widget rect in canvas units, relative to its top left, positive Y down. */
	FVector2D Min = FVector2D::ZeroVector;
	FVector2D Max = FVector2D::ZeroVector;
	/** Inclusive game-thread time in layout updates and the canvas's per-widget clip/visual update. */
	double CpuMs = 0;
	double LayoutMs = 0;
	double VisualMs = 0;
	FString DirtyReasons;
	FString DirtySources;
	int32 PollCount = 0;
	FString PollSources;
	double PollMs = 0;
	int32 DirtyCount = 0;
	int32 HitCount = 0;
	int32 Vertices = 0;
	int32 Triangles = 0;
	bool bVisible = false;
};

struct FDreamUIProfileCanvas
{
	FString Name;
	FString Path;
	/** Identity for filtering when several canvases have the same display path. */
	FString ObjectPath;
	FString Mode;
	FString Target;
	FIntPoint TargetSize = FIntPoint::ZeroValue;
	FVector2D Size = FVector2D::ZeroVector;
	/** Game-thread UpdateCanvasDrawCall, excluding child canvas updates. */
	double UpdateMs = 0;
	int32 WidgetCount = 0;
	int32 BatchCount = 0;
	int32 Vertices = 0;
	int32 Triangles = 0;
	bool bTargetRequested = false;
};

/** One retained canvas draw-list entry. Includes structural markers, even those without mesh sections. */
struct FDreamUIProfileBatch
{
	int32 CanvasIndex = INDEX_NONE;
	int32 DrawIndex = INDEX_NONE;
	int32 Vertices = 0;
	int32 Triangles = 0;
	FString Type;
	FString Material;
	FString Texture;
	FString FontTexture;
	FString Blend;
	FString Masks;
	/** Observable incompatibilities with the preceding entry, not a replay of the batcher's search. */
	FString BreakReason;
	/** Why the worker opened this retained batch, when recorded at construction. */
	FString SearchStop;
	/** Font lifetime totals. Several batches can reference the same asset. */
	FString FontAsset;
	int64 FieldHits = 0;
	int64 FieldMisses = 0;
	int64 BakedGlyphs = 0;
	int32 PendingGlyphs = 0;
	TArray<int32> WidgetIndices;
	bool bHasSection = false;
};

/** Chronological routing steps. Identity only, no input payloads. */
struct FDreamUIProfileEvent
{
	int32 UserIndex = INDEX_NONE;
	int32 PointerId = INDEX_NONE;
	int32 WidgetIndex = INDEX_NONE;
	int32 CanvasIndex = INDEX_NONE;
	FString Stage;
	FString Event;
	FString Target;
	FString Handler;
	FString Raycaster;
};

/** Accepted UI ray intersections, before input routing. Location is in world units. */
struct FDreamUIProfileHit
{
	int32 CanvasIndex = INDEX_NONE;
	int32 WidgetIndex = INDEX_NONE;
	FString WidgetPath;
	double Distance = 0;
	FVector Location = FVector::ZeroVector;
};

/**
 * Process-wide context between samples. Includes other worlds and asynchronously recorded work.
 * UploadedBytes counts mesh and data rows on the game thread. Texture region bytes can overlap it.
 */
struct FDreamUIProfileProcess
{
	int64 UploadedBytes = 0;
	int64 SectionUploads = 0;
	int64 DataTextureRegions = 0;
	int64 DataTextureRegionBytes = 0;
	int64 RectInstanceUploadBytes = 0;
	int64 RectInstanceDraws = 0;
	int64 RectInstances = 0;
	int64 BatchesRecorded = 0;
	int64 VerticesRecorded = 0;
	/** An external reset invalidated this interval. Ignore all nine counter deltas in that case. */
	bool bCountersReset = false;
	/** Latest whole-application GPU frame from the RHI. Unset when unavailable. Independent of counter resets. */
	TOptional<double> AppGpuMs;
};

struct FDreamUIProfileFrame
{
	uint64 FrameNumber = 0;
	FString WorldName;
	/** Longest manager delta since the last submission. */
	double DeltaMs = 0;
	double TickMs = 0;
	double LayoutMs = 0;
	double CanvasMs = 0;
	double SubmitMs = 0;
	/** Snapshot collection and retention on the game thread, separate from SubmitMs. */
	double CaptureMs = 0;
	/** Snapshot payload and allocated array/string storage, including container slack. */
	uint64 StorageBytes = 0;
	int32 LayoutPasses = 0;
	bool bTruncated = false;
	FDreamUIProfileProcess Process;
	TArray<FDreamUIProfileWidget> Widgets;
	TArray<FDreamUIProfileCanvas> Canvases;
	TArray<FDreamUIProfileBatch> Batches;
	TArray<FDreamUIProfileHit> Hits;
	TArray<FDreamUIProfileEvent> Events;
};

/**
 * Opt-in game-thread diagnostics for one world. Start replaces the session. Stop detaches and keeps history.
 * The frame is published after canvas submission. World timings are CPU elapsed times. Process is separate.
 * Shipping builds cannot start capture.
 */
class DREAMGUI_API FDreamUIProfiler
{
public:
	static bool Start(UWorld* World, int32 MaxFrames = 120, double FreezeMs = 0.0);
	static void Stop();
	static void Pause();
	static void Resume();
	static void Clear();
	/** True only while actively collecting. IsPaused includes automatic freezes. */
	static bool IsRecording();
	/** Handler and raycaster supply identity only. The target may be an actor or null. */
	static uint64 TraceInput(UWorld* World, int32 User, int32 Pointer, const TCHAR* Stage, const TCHAR* Event,
		UObject* Target, const UObject* Handler = nullptr, const UObject* Raycaster = nullptr);
	/** Resolve a handler's result even if its callback dispatched nested events or replaced the session. */
	static void MarkConsumed(uint64 Ticket);
	static bool IsPaused();
	static bool IsFrozen();
	static UWorld* GetWorld();
	/** Changes on each successful Start, including reattachment to the same world. */
	static uint64 GetSessionId();

	/** Freeze after recording a frame whose manager delta meets the threshold. Zero disables auto-freeze. */
	static void SetFreezeMs(double FreezeMs);
	static double GetFreezeMs();

	/** Oldest first. Copy a shared pointer to pin one frame across history changes. */
	static const TArray<TSharedPtr<const FDreamUIProfileFrame>>& GetHistory();
	/** Writes a unique UTF-8 JSON file under Saved/DreamGUI/Profiler. Returns its full path on success. */
	static bool ExportJson(FString& OutPath);
	static bool ExportFrameJson(const FDreamUIProfileFrame& Frame, FString& OutPath);
};
