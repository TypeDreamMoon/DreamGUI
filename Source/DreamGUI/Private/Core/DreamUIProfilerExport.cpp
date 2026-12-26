// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Core/DreamUIProfiler.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonWriter.h"

#if !UE_BUILD_SHIPPING
namespace DreamUIProfile
{
	using FWriter = TJsonWriter<UTF8CHAR, TCondensedJsonPrintPolicy<UTF8CHAR>>;

	static void Number(FWriter& Json, const TCHAR* Key, double Value)
	{
		if (FMath::IsFinite(Value)) Json.WriteValue(Key, Value);
		else Json.WriteNull(Key);
	}

	static void WriteFrame(FWriter& Json, const FDreamUIProfileFrame& Frame)
	{
		Json.WriteObjectStart();
		Json.WriteValue(TEXT("frameNumber"), Frame.FrameNumber);
		Json.WriteValue(TEXT("world"), Frame.WorldName);
		Number(Json, TEXT("deltaMs"), Frame.DeltaMs);
		Number(Json, TEXT("tickMs"), Frame.TickMs);
		Number(Json, TEXT("layoutMs"), Frame.LayoutMs);
		Number(Json, TEXT("canvasMs"), Frame.CanvasMs);
		Number(Json, TEXT("submitMs"), Frame.SubmitMs);
		Number(Json, TEXT("captureMs"), Frame.CaptureMs);
		Json.WriteValue(TEXT("storageBytes"), Frame.StorageBytes);
		Json.WriteValue(TEXT("layoutPasses"), Frame.LayoutPasses);
		Json.WriteValue(TEXT("truncated"), Frame.bTruncated);
		const auto& Context = Frame.Process;
		Json.WriteObjectStart(TEXT("process"));
		Json.WriteValue(TEXT("countersReset"), Context.bCountersReset);
		if (Context.AppGpuMs.IsSet()) Number(Json, TEXT("appGpuMs"), Context.AppGpuMs.GetValue());
		else Json.WriteNull(TEXT("appGpuMs"));
		const auto Counter = [&](const TCHAR* Key, int64 Value)
		{
			if (Context.bCountersReset) Json.WriteNull(Key);
			else Json.WriteValue(Key, Value);
		};
		Counter(TEXT("uploadedBytes"), Context.UploadedBytes);
		Counter(TEXT("sectionUploads"), Context.SectionUploads);
		Counter(TEXT("dataTextureRegions"), Context.DataTextureRegions);
		Counter(TEXT("dataTextureRegionBytes"), Context.DataTextureRegionBytes);
		Counter(TEXT("rectInstanceUploadBytes"), Context.RectInstanceUploadBytes);
		Counter(TEXT("rectInstanceDraws"), Context.RectInstanceDraws);
		Counter(TEXT("rectInstances"), Context.RectInstances);
		Counter(TEXT("batchesRecorded"), Context.BatchesRecorded);
		Counter(TEXT("verticesRecorded"), Context.VerticesRecorded);
		Json.WriteObjectEnd();
		Json.WriteArrayStart(TEXT("canvases"));
		for (const auto& Row : Frame.Canvases)
		{
			Json.WriteObjectStart();
			Json.WriteValue(TEXT("name"), Row.Name);
			Json.WriteValue(TEXT("path"), Row.Path);
			Json.WriteValue(TEXT("objectPath"), Row.ObjectPath);
			Json.WriteValue(TEXT("mode"), Row.Mode);
			Json.WriteValue(TEXT("target"), Row.Target);
			Json.WriteValue(TEXT("targetWidth"), Row.TargetSize.X);
			Json.WriteValue(TEXT("targetHeight"), Row.TargetSize.Y);
			Json.WriteValue(TEXT("targetRequested"), Row.bTargetRequested);
			Number(Json, TEXT("width"), Row.Size.X);
			Number(Json, TEXT("height"), Row.Size.Y);
			Number(Json, TEXT("updateMs"), Row.UpdateMs);
			Json.WriteValue(TEXT("widgets"), Row.WidgetCount);
			Json.WriteValue(TEXT("batches"), Row.BatchCount);
			Json.WriteValue(TEXT("vertices"), Row.Vertices);
			Json.WriteValue(TEXT("triangles"), Row.Triangles);
			Json.WriteObjectEnd();
		}
		Json.WriteArrayEnd();
		Json.WriteArrayStart(TEXT("widgets"));
		for (const auto& Row : Frame.Widgets)
		{
			Json.WriteObjectStart();
			Json.WriteValue(TEXT("name"), Row.Name);
			Json.WriteValue(TEXT("path"), Row.Path);
			Json.WriteValue(TEXT("canvasIndex"), Row.CanvasIndex);
			Json.WriteValue(TEXT("visible"), Row.bVisible);
			Number(Json, TEXT("minX"), Row.Min.X);
			Number(Json, TEXT("minY"), Row.Min.Y);
			Number(Json, TEXT("maxX"), Row.Max.X);
			Number(Json, TEXT("maxY"), Row.Max.Y);
			Number(Json, TEXT("cpuMs"), Row.CpuMs);
			Number(Json, TEXT("layoutMs"), Row.LayoutMs);
			Number(Json, TEXT("visualMs"), Row.VisualMs);
			Json.WriteValue(TEXT("dirtyReasons"), Row.DirtyReasons);
			Json.WriteValue(TEXT("dirtySources"), Row.DirtySources);
			Json.WriteValue(TEXT("pollCount"), Row.PollCount);
			Json.WriteValue(TEXT("pollSources"), Row.PollSources);
			Number(Json, TEXT("pollMs"), Row.PollMs);
			Json.WriteValue(TEXT("dirtyCount"), Row.DirtyCount);
			Json.WriteValue(TEXT("hitCount"), Row.HitCount);
			Json.WriteValue(TEXT("vertices"), Row.Vertices);
			Json.WriteValue(TEXT("triangles"), Row.Triangles);
			Json.WriteObjectEnd();
		}
		Json.WriteArrayEnd();
		Json.WriteArrayStart(TEXT("batches"));
		for (const auto& Row : Frame.Batches)
		{
			Json.WriteObjectStart();
			Json.WriteValue(TEXT("canvasIndex"), Row.CanvasIndex);
			Json.WriteValue(TEXT("drawIndex"), Row.DrawIndex);
			Json.WriteValue(TEXT("type"), Row.Type);
			Json.WriteValue(TEXT("hasSection"), Row.bHasSection);
			Json.WriteValue(TEXT("vertices"), Row.Vertices);
			Json.WriteValue(TEXT("triangles"), Row.Triangles);
			Json.WriteValue(TEXT("material"), Row.Material);
			Json.WriteValue(TEXT("texture"), Row.Texture);
			Json.WriteValue(TEXT("fontTexture"), Row.FontTexture);
			Json.WriteValue(TEXT("blend"), Row.Blend);
			Json.WriteValue(TEXT("masks"), Row.Masks);
			Json.WriteValue(TEXT("breakReason"), Row.BreakReason);
			Json.WriteValue(TEXT("searchStop"), Row.SearchStop);
			Json.WriteValue(TEXT("fontAsset"), Row.FontAsset);
			Json.WriteValue(TEXT("fieldHits"), Row.FieldHits);
			Json.WriteValue(TEXT("fieldMisses"), Row.FieldMisses);
			Json.WriteValue(TEXT("bakedGlyphs"), Row.BakedGlyphs);
			Json.WriteValue(TEXT("pendingGlyphs"), Row.PendingGlyphs);
			Json.WriteValue(TEXT("widgetIndices"), Row.WidgetIndices);
			Json.WriteObjectEnd();
		}
		Json.WriteArrayEnd();
		Json.WriteArrayStart(TEXT("events"));
		for (const auto& Row : Frame.Events)
		{
			Json.WriteObjectStart();
			Json.WriteValue(TEXT("userIndex"), Row.UserIndex);
			Json.WriteValue(TEXT("pointerId"), Row.PointerId);
			Json.WriteValue(TEXT("widgetIndex"), Row.WidgetIndex);
			Json.WriteValue(TEXT("canvasIndex"), Row.CanvasIndex);
			Json.WriteValue(TEXT("stage"), Row.Stage);
			Json.WriteValue(TEXT("event"), Row.Event);
			Json.WriteValue(TEXT("target"), Row.Target);
			Json.WriteValue(TEXT("handler"), Row.Handler);
			Json.WriteValue(TEXT("raycaster"), Row.Raycaster);
			Json.WriteObjectEnd();
		}
		Json.WriteArrayEnd();
		Json.WriteArrayStart(TEXT("hits"));
		for (const auto& Row : Frame.Hits)
		{
			Json.WriteObjectStart();
			Json.WriteValue(TEXT("canvasIndex"), Row.CanvasIndex);
			Json.WriteValue(TEXT("widgetIndex"), Row.WidgetIndex);
			Json.WriteValue(TEXT("widgetPath"), Row.WidgetPath);
			Number(Json, TEXT("distance"), Row.Distance);
			Number(Json, TEXT("worldX"), Row.Location.X);
			Number(Json, TEXT("worldY"), Row.Location.Y);
			Number(Json, TEXT("worldZ"), Row.Location.Z);
			Json.WriteObjectEnd();
		}
		Json.WriteArrayEnd();
		Json.WriteObjectEnd();
	}

	static bool Export(const FDreamUIProfileFrame* Selected, FString& OutPath)
	{
		check(IsInGameThread());
		OutPath.Reset();
		const auto& History = FDreamUIProfiler::GetHistory();
		if (!Selected && History.IsEmpty()) return false;
		const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamGUI/Profiler"));
		auto& Files = IFileManager::Get();
		if (!Files.MakeDirectory(*Folder, true)) return false;
		const FString Path = Folder / FString::Printf(TEXT("%s-%s.json"), *FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S")),
			*FGuid::NewGuid().ToString(EGuidFormats::Digits));
		TUniquePtr<FArchive> File(Files.CreateFileWriter(*Path, FILEWRITE_NoReplaceExisting));
		if (!File) return false;
		// Stream the archive directly so a large history does not need another in-memory copy.
		auto Json = FWriter::Create(File.Get());
		Json->WriteObjectStart();
		Json->WriteValue(TEXT("schemaVersion"), 1);
		Json->WriteArrayStart(TEXT("frames"));
		if (Selected) WriteFrame(*Json, *Selected);
		else for (const auto& Frame : History) WriteFrame(*Json, *Frame);
		Json->WriteArrayEnd();
		Json->WriteObjectEnd();
		const bool bValid = Json->Close();
		if (!File->Close() || File->IsError() || !bValid) return false;
		OutPath = Path;
		return true;
	}
}

#endif

bool FDreamUIProfiler::ExportJson(FString& OutPath)
{
#if UE_BUILD_SHIPPING
	OutPath.Reset();
	return false;
#else
	return DreamUIProfile::Export(nullptr, OutPath);
#endif
}

bool FDreamUIProfiler::ExportFrameJson(const FDreamUIProfileFrame& Frame, FString& OutPath)
{
#if UE_BUILD_SHIPPING
	OutPath.Reset();
	return false;
#else
	return DreamUIProfile::Export(&Frame, OutPath);
#endif
}
