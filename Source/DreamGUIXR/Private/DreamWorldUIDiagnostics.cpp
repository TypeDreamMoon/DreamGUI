// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING

#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamScreenMarkerSubsystem.h"
#include "Core/DreamUIDrawCall.h"
#include "Core/DreamUIManager.h"
#include "Core/DreamWorldWidgetComponent.h"
#include "Core/Text/DreamTextLayout.h"
#include "DreamUIRender/DreamUIRenderStats.h"
#include "DreamXRPointerComponent.h"
#include "DreamXRSurfaceComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Extensions/DreamUIRenderTargetGeometrySource.h"
#include "Extensions/DreamWorldBatch.h"
#include "HAL/IConsoleManager.h"
#include "Misc/OutputDevice.h"
#include "Tickable.h"
#include "UObject/UObjectIterator.h"

namespace DreamWorldUIDiagnostics
{
	// The two output formats use the same keys and values. Nothing resets the renderer's benchmark counters.
	struct FReport
	{
		TArray<FString> Keys;
		TArray<FString> Values;

		void Add(const TCHAR* Key, int64 Value)
		{
			Keys.Emplace(Key);
			Values.Add(LexToString(Value));
		}

		void Print(FOutputDevice& Out, bool bCSV) const
		{
			if (bCSV)
			{
				Out.Log(FString::Join(Keys, TEXT(",")));
				Out.Log(FString::Join(Values, TEXT(",")));
				return;
			}
			for (int32 Index = 0; Index < Keys.Num(); Index += 6)
			{
				FString Line;
				for (int32 I = Index; I < FMath::Min(Index + 6, Keys.Num()); ++I)
				{
					Line += FString::Printf(TEXT(" %s=%s"), *Keys[I], *Values[I]);
				}
				Out.Log(Line);
			}
		}
	};

	template<class T, class F>
	void ForRegistered(UWorld* World, F Visit)
	{
		for (TObjectIterator<T> It; It; ++It)
		{
			if (It->IsRegistered() && It->GetWorld() == World)
			{
				Visit(*It);
			}
		}
	}

	void DescribeCanvases(UDreamUIManagerWorldSubsystem* Manager, FReport& Report)
	{
		int32 Canvases = 0, Roots = 0, Meshes = 0, Direct = 0, Groups = 0, Effects = 0;
		int32 Disabled = 0, Material = 0, Blend = 0, Mask = 0, Texture = 0, Limit = 0, Other = 0;
		double RectArea = 0.0, CanvasArea = 0.0;
		if (Manager)
		{
			for (const auto& Weak : Manager->GetAllCanvasArray())
			{
				const UDreamCanvas* Canvas = Weak.Get();
				if (!Canvas) continue;
				const EDreamRenderMode Mode = Canvas->GetActualRenderMode();
				if (Mode != EDreamRenderMode::WorldSpace && Mode != EDreamRenderMode::WorldSpace_DreamUI) continue;
				const UDreamWidget* Widget = Canvas->GetWidget();
				if (!IsValid(Widget)) continue;
				++Canvases;
				Roots += Canvas->IsRootCanvas() ? 1 : 0;
				const FVector2D Min = Widget->GetLocalSpaceLeftBottomPoint();
				const FVector2D Max = Widget->GetLocalSpaceRightTopPoint();
				CanvasArea += FMath::Max(0.0, Max.X - Min.X) * FMath::Max(0.0, Max.Y - Min.Y);
				const FDreamUIDrawCall* Previous = nullptr;
				for (const FDreamUIDrawCall& Call : Canvas->GetCurrentDrawCalls())
				{
					if (Call.Type != EDreamUIDrawCallType::BatchMesh)
					{
						Direct += Call.Type == EDreamUIDrawCallType::DirectMesh ? 1 : 0;
						Groups += Call.Type == EDreamUIDrawCallType::GroupBegin ? 1 : 0;
						Effects += Call.Type == EDreamUIDrawCallType::PostProcess ? 1 : 0;
						Previous = nullptr;
						continue;
					}
					++Meshes;
					// Compare the first element with the preceding finished batch. The worker can search
					// further back, so this describes adjacent state differences, not its historical decisions.
					if (Previous && !Call.BatchMeshGeometryArray.IsEmpty() && Call.BatchMeshGeometryArray[0])
					{
						const auto& Geo = *Call.BatchMeshGeometryArray[0];
						const auto& Bound = Geo.bIsFont ? Previous->FontTexture : Previous->Texture;
						if (!Geo.bSupportDrawcallBatching) ++Disabled;
						else if (!Previous->Material.HasSameIndexAndSerialNumber(Geo.Material)) ++Material;
						else if (Previous->BlendMode != Geo.BlendMode) ++Blend;
						else if (!Previous->MaskTextures.CanDraw(Geo.MaskTextures)) ++Mask;
						else if (!Bound.IsExplicitlyNull() && !Bound.HasSameIndexAndSerialNumber(Geo.Texture)) ++Texture;
						else if (!Previous->CanConsumeUIGeometryForBatchMesh(Geo)) ++Limit;
						else ++Other;
					}
					Previous = &Call;
					// Axis-aligned coverage in each canvas's own plane. Layer-relative bounds cannot be summed here.
					for (const auto& Geo : Call.BatchMeshGeometryArray)
					{
						if (!Geo || Geo->IsInRenderLayer()) continue;
						const auto& A = Geo->BoundsMin2DInCanvasSpace;
						const auto& B = Geo->BoundsMax2DInCanvasSpace;
						RectArea += FMath::Max(0.0, FMath::Min(Max.X, B.X) - FMath::Max(Min.X, A.X))
							* FMath::Max(0.0, FMath::Min(Max.Y, B.Y) - FMath::Max(Min.Y, A.Y));
					}
				}
			}
		}
		Report.Add(TEXT("WorldCanvases"), Canvases);
		Report.Add(TEXT("WorldRoots"), Roots);
		Report.Add(TEXT("MeshCalls"), Meshes);
		Report.Add(TEXT("DirectCalls"), Direct);
		Report.Add(TEXT("Groups"), Groups);
		Report.Add(TEXT("PostEffects"), Effects);
		Report.Add(TEXT("AdjacentDisabled"), Disabled);
		Report.Add(TEXT("AdjacentMaterial"), Material);
		Report.Add(TEXT("AdjacentBlend"), Blend);
		Report.Add(TEXT("AdjacentMask"), Mask);
		Report.Add(TEXT("AdjacentTexture"), Texture);
		Report.Add(TEXT("AdjacentVertexLimit"), Limit);
		Report.Add(TEXT("AdjacentOther"), Other);
		Report.Add(TEXT("MeshRectCoveragePct"), CanvasArea > 0 ? FMath::RoundToInt64(RectArea * 100.0 / CanvasArea) : 0);
	}

	void WorldStats(const TArray<FString>& Args, UWorld* World, FOutputDevice& Out)
	{
		const bool bCSV = Args.Num() == 1 && Args[0].Equals(TEXT("csv"), ESearchCase::IgnoreCase);
		if (!IsValid(World) || (!Args.IsEmpty() && !bCSV))
		{
			Out.Log(TEXT("Use DreamUI.WorldStats [csv] in a world."));
			return;
		}
		if (!bCSV) Out.Logf(TEXT("DreamUI.WorldStats world=%s"), *World->GetName());
		FReport Report;
		auto* Manager = World->GetSubsystem<UDreamUIManagerWorldSubsystem>();
		Report.Add(TEXT("Frame"), GFrameCounter);
		Report.Add(TEXT("LayoutPasses"), Manager ? Manager->GetLastLayoutPassCount() : 0);
		int32 Panels = 0, Loaded = 0, Surfaces = 0, Layers = 0;
		ForRegistered<UDreamWorldWidgetComponent>(World, [&](const UDreamWorldWidgetComponent* Panel)
		{
			++Panels;
			Loaded += IsValid(Panel->GetLoadedWidget()) ? 1 : 0;
		});
		ForRegistered<UDreamXRSurfaceComponent>(World, [&](const UDreamXRSurfaceComponent* Surface)
		{
			++Surfaces;
			Layers += Surface->IsUsingStereoLayer() ? 1 : 0;
		});
		Report.Add(TEXT("Panels"), Panels);
		Report.Add(TEXT("Loaded"), Loaded);
		Report.Add(TEXT("XRSurfaces"), Surfaces);
		Report.Add(TEXT("StereoLayers"), Layers);
		const auto* Scheduler = World->GetSubsystem<UDreamWorldLODSubsystem>();
		const auto LOD = Scheduler ? Scheduler->GetLastFrameStats() : FDreamWorldLODStats();
		Report.Add(TEXT("LODViews"), LOD.Views);
		Report.Add(TEXT("LODFull"), LOD.Full);
		Report.Add(TEXT("LODReduced"), LOD.Reduced);
		Report.Add(TEXT("LODSleeping"), LOD.Sleeping);
		Report.Add(TEXT("LODPriority"), LOD.InteractionPriority);
		Report.Add(TEXT("LODTransitions"), LOD.Transitions);
		Report.Add(TEXT("ContentRefreshes"), LOD.ContentRefreshes);
		Report.Add(TEXT("SkippedPolls"), LOD.SkippedPolls);
		const auto* Markers = World->GetSubsystem<UDreamScreenMarkerSubsystem>();
		const auto M = Markers ? Markers->GetMarkerStats() : FDreamScreenMarkerStats();
		Report.Add(TEXT("Markers"), M.Tracked);
		Report.Add(TEXT("MarkerViews"), M.PlayerViews);
		Report.Add(TEXT("MarkerProjected"), M.Projected);
		Report.Add(TEXT("MarkerVisible"), M.Visible);
		Report.Add(TEXT("MarkerClustered"), M.Clustered);
		Report.Add(TEXT("MarkerCreated"), M.Created);
		Report.Add(TEXT("MarkerReused"), M.Reused);
		Report.Add(TEXT("MarkerWaiting"), M.Waiting);
		Report.Add(TEXT("MarkerPooled"), M.Pooled);

		int32 Batches = 0;
		FDreamWorldBatchStats B;
		for (TObjectIterator<UDreamWorldBatch> It; It; ++It)
		{
			if (!It->IsRegistered() || !IsValid(It->GetWidget()) || It->GetWidget()->GetWorld() != World) continue;
			const auto Stats = It->GetBatchStats();
			++Batches;
			B.ItemCount += Stats.ItemCount;
			B.StaticItemCount += Stats.StaticItemCount;
			B.SegmentCount += Stats.SegmentCount;
			B.RebuiltItems += Stats.RebuiltItems;
			B.FullSectionWrites += Stats.FullSectionWrites;
			B.SectionPatches += Stats.SectionPatches;
			B.SubmittedVertices += Stats.SubmittedVertices;
			B.SubmittedIndices += Stats.SubmittedIndices;
		}
		Report.Add(TEXT("WorldBatches"), Batches);
		Report.Add(TEXT("BatchItems"), B.ItemCount);
		Report.Add(TEXT("StaticItems"), B.StaticItemCount);
		Report.Add(TEXT("Segments"), B.SegmentCount);
		Report.Add(TEXT("TotalRebuiltItems"), B.RebuiltItems);
		Report.Add(TEXT("TotalFullWrites"), B.FullSectionWrites);
		Report.Add(TEXT("TotalPatches"), B.SectionPatches);
		Report.Add(TEXT("TotalVertices"), B.SubmittedVertices);
		Report.Add(TEXT("TotalIndices"), B.SubmittedIndices);

		int32 Tracked = 0, Raycasters = 0;
		FDreamWorldRaycastStats R;
		if (Manager)
		{
			for (const auto& Weak : Manager->GetAllRaycasterArray())
			{
				const auto* Ray = Cast<UDreamWorldSpaceRaycaster>(Weak.Get());
				if (!Ray) continue;
				++Raycasters;
				if (const auto* XR = Cast<UDreamXRPointerComponent>(Ray))
				{
					if (!XR->IsPointerTracked()) continue;
					++Tracked;
				}
				const auto& Query = Ray->GetLastRaycastStats();
				R.RaysGenerated += Query.RaysGenerated;
				R.BoundsTested += Query.BoundsTested;
				R.CandidateRoots += Query.CandidateRoots;
				R.CandidateVisuals += Query.CandidateVisuals;
				R.WorldTraces += Query.WorldTraces;
				R.IndexBuilds += Query.IndexBuilds;
				R.IndexRefits += Query.IndexRefits;
				R.RootsRefit += Query.RootsRefit;
				R.IndexReuses += Query.IndexReuses;
			}
		}
		Report.Add(TEXT("WorldRaycasters"), Raycasters);
		Report.Add(TEXT("TrackedXR"), Tracked);
		Report.Add(TEXT("LastRays"), R.RaysGenerated);
		Report.Add(TEXT("BoundsTested"), R.BoundsTested);
		Report.Add(TEXT("CandidateRoots"), R.CandidateRoots);
		Report.Add(TEXT("CandidateVisuals"), R.CandidateVisuals);
		Report.Add(TEXT("WorldTraces"), R.WorldTraces);
		Report.Add(TEXT("IndexBuilds"), R.IndexBuilds);
		Report.Add(TEXT("IndexRefits"), R.IndexRefits);
		Report.Add(TEXT("RootsRefit"), R.RootsRefit);
		Report.Add(TEXT("IndexReuses"), R.IndexReuses);
		DescribeCanvases(Manager, Report);

		const auto TextStats = FDreamTextLayoutEngine::GetStats();
		const auto Render = DreamUIRenderStats::TakeSnapshot(false);
		Report.Add(TEXT("ProcessTextLayouts"), TextStats.Layouts);
		Report.Add(TEXT("ProcessIncrementalTextLayouts"), TextStats.IncrementalLayouts);
		Report.Add(TEXT("ProcessRenderFrames"), Render.Frames);
		for (const auto Counter : { DreamUIRenderStats::ECounter::GeometryCopies, DreamUIRenderStats::ECounter::DrawCallRebuilds,
			DreamUIRenderStats::ECounter::InPlaceRefreshes, DreamUIRenderStats::ECounter::UploadedBytes })
		{
			const FString Key = FString(TEXT("Process")) + DreamUIRenderStats::GetCounterName(Counter);
			Report.Add(*Key, Render.Counters[static_cast<int32>(Counter)]);
		}
		Report.Print(Out, bCSV);
		if (!bCSV)
		{
			Out.Log(TEXT("LOD covers managed panels. Ray counts sum the latest query per caster. Batch writes are lifetime totals for live batches."));
			Out.Log(TEXT("Adjacent compares finished mesh batches. MeshRectCoveragePct estimates canvas-local rectangle area, excluding render layers. GPU overdraw is not measured."));
			Out.Log(TEXT("Process counters span all worlds since their respective resets. DreamUI.Stats prints stage timings and resets render counters."));
		}
	}

#if ENABLE_DRAW_DEBUG
	class FOverlay final : public FTickableGameObject
	{
	public:
		FOverlay(UWorld* InWorld, bool bInRays) : Target(InWorld), bRays(bInRays) {}
		virtual UWorld* GetTickableGameObjectWorld() const override { return Target.Get(); }
		virtual bool IsTickable() const override { return Target.IsValid(); }
		virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(FDreamWorldUIOverlay, STATGROUP_Tickables); }

		virtual void Tick(float DeltaTime) override
		{
			UWorld* World = Target.Get();
			if (!World) return;
			// Discover presenters once per second while enabled. Weak references cannot extend a PIE session.
			RefreshIn -= DeltaTime;
			if (RefreshIn <= 0.f)
			{
				RefreshIn = 1.f;
				Panels.Reset();
				Surfaces.Reset();
				ForRegistered<UDreamWorldWidgetComponent>(World, [this](UDreamWorldWidgetComponent* Panel)
				{
					if (Panels.Num() < 256) Panels.Add(Panel);
				});
				ForRegistered<UDreamXRSurfaceComponent>(World, [this](UDreamXRSurfaceComponent* Surface)
				{
					if (Surfaces.Num() < 256) Surfaces.Add(Surface);
				});
			}
			for (const auto& Weak : Panels)
			{
				auto* Panel = Weak.Get();
				auto* Root = Panel && Panel->IsRegistered() ? Panel->GetLoadedWidget() : nullptr;
				if (!IsValid(Root)) continue;
				const auto LOD = Panel->GetWorldLOD();
				const FColor Color = LOD == EDreamWorldLOD::Full ? FColor::Green :
					LOD == EDreamWorldLOD::Reduced ? FColor::Yellow : FColor::Red;
				const FTransform& Transform = Root->GetWorldTransform();
				const auto Local = Root->GetLocalSpaceCenter();
				const FVector Center = Transform.TransformPosition(FVector(0, Local.X, Local.Y));
				const FVector Extent = FVector(0, Root->GetWidth(), Root->GetHeight()) * Transform.GetScale3D().GetAbs() * 0.5;
				if (!Center.ContainsNaN() && !Extent.ContainsNaN())
				{
					DrawDebugBox(World, Center, FVector(0.25, Extent.Y, Extent.Z), Transform.GetRotation(), Color);
				}
			}
			for (const auto& Weak : Surfaces)
			{
				auto* Surface = Weak.Get();
				auto* Mesh = Surface && Surface->IsRegistered() ? Surface->GetGeometry() : nullptr;
				if (IsValid(Mesh))
				{
					DrawDebugBox(World, Mesh->Bounds.Origin, Mesh->Bounds.BoxExtent, FColor::Cyan);
				}
			}
			auto* Manager = bRays ? World->GetSubsystem<UDreamUIManagerWorldSubsystem>() : nullptr;
			if (!Manager) return;
			for (const auto& Weak : Manager->GetAllRaycasterArray())
			{
				const auto* Ray = Cast<UDreamWorldSpaceRaycaster>(Weak.Get());
				if (!Ray || !Ray->GetLastRaycastStats().RaysGenerated) continue;
				const auto* XR = Cast<UDreamXRPointerComponent>(Ray);
				if (XR && !XR->IsPointerTracked()) continue;
				// Never trace or sample tracking twice. Nested UI events may carry UV-space hits.
				const FVector Start = Ray->GetRayOrigin();
				const FVector Direction = Ray->GetRayDirection();
				FVector End = Start + Direction * Ray->GetRayLength();
				FVector Normal = FVector::ZeroVector;
				UDreamWidget* Widget = nullptr;
				FVector Hit = FVector::ZeroVector;
				const bool bHit = XR && XR->GetPointerHit(Widget, Hit, Normal);
				if (bHit) End = Hit;
				if (Start.ContainsNaN() || End.ContainsNaN()) continue;
				const FColor Color = !bHit ? FColor::Yellow : Widget ? FColor::Green : FColor::Red;
				DrawDebugLine(World, Start, End, Color);
				if (bHit)
				{
					DrawDebugPoint(World, End, 9.f, Color);
					DrawDebugLine(World, End, End + Normal * 5.0, FColor::Cyan);
				}
				const auto& S = Ray->GetLastRaycastStats();
				const FVector Label = bHit ? End : Start + Direction * FMath::Min(Ray->GetRayLength(), 100.f);
				DrawDebugString(World, Label, FString::Printf(TEXT("P%d ID%d  candidates %d roots / %d visuals"),
					Ray->GetUserIndex(), XR ? XR->GetXRPointerID() : Ray->GetPointerID(), S.CandidateRoots, S.CandidateVisuals),
					nullptr, Color, 0.f, true);
			}
		}

	private:
		TWeakObjectPtr<UWorld> Target;
		bool bRays;
		float RefreshIn = 0.f;
		TArray<TWeakObjectPtr<UDreamWorldWidgetComponent>> Panels;
		TArray<TWeakObjectPtr<UDreamXRSurfaceComponent>> Surfaces;
	};
	static TUniquePtr<FOverlay> Overlay;
#endif

	void WorldDebug(const TArray<FString>& Args, UWorld* World, FOutputDevice& Out)
	{
#if ENABLE_DRAW_DEBUG
		if (Args.Num() == 1 && Args[0] == TEXT("0"))
		{
			Overlay.Reset();
			Out.Log(TEXT("DreamUI.WorldDebug off"));
			return;
		}
		if (IsValid(World) && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer
			&& Args.Num() == 1 && (Args[0] == TEXT("1") || Args[0] == TEXT("2")))
		{
			Overlay = MakeUnique<FOverlay>(World, Args[0] == TEXT("2"));
			Out.Logf(TEXT("DreamUI.WorldDebug %s in %s. Full green, reduced yellow, sleeping red, surface cyan. Up to 256 of each presenter type."), *Args[0], *World->GetName());
			return;
		}
		Out.Log(TEXT("Use DreamUI.WorldDebug 0|1|2 in a local game or PIE world."));
#else
		Out.Log(TEXT("This build has debug drawing disabled."));
#endif
	}

	static FAutoConsoleCommandWithWorldArgsAndOutputDevice StatsCommand(
		TEXT("DreamUI.WorldStats"), TEXT("Print a world UI snapshot. Add csv for a header and one row in the console."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&WorldStats));
	static FAutoConsoleCommandWithWorldArgsAndOutputDevice DebugCommand(
		TEXT("DreamUI.WorldDebug"), TEXT("0 off, 1 panel LOD and XR surfaces, 2 also draw latest rays, candidate counts and XR hits."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&WorldDebug));
}

#endif
