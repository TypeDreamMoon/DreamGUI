// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Studio/DreamComponentStudio.h"

#include "Core/DreamUserWidget.h"
#include "Designer/DreamUITextAuthoringGate.h"
#include "DreamWidgetBlueprint.h"
#include "HAL/FileManager.h"
#include "IImageWrapper.h"
#include "IImageWrapperModule.h"
#include "ImageUtils.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "ShaderCompiler.h"

namespace DreamComponentStudio
{
	FString FPreview::Directory() const
	{
		if (!Blueprint.IsValid()) return {};
		// Draft classes get a fresh /Temp name every compile. Identify their source, never that name.
		FString Source = DreamUITextAuthoring::GetAuthoredSourcePath(Blueprint.Get());
		if (Source.IsEmpty()) Source = Blueprint->GetPathName();
		FString Key = FString::Printf(TEXT("%s|%d|%d|%f|%d|%d|%d|%s|%s|%s|%s"), *Source,
			Applied.Pixels.X, Applied.Pixels.Y, Applied.Dpi, int32(Applied.Data), int32(Applied.Theme),
			int32(Applied.Device), *Applied.Language, *Applied.Variant, *Applied.Overrides, *Applied.Timeline);
		if (Screen())
		{
			for (const FName Group : Screen()->GetVisualStateGroups())
				Key += TEXT("|") + Group.ToString() + TEXT("=") + Screen()->GetVisualState(Group).ToString();
		}
		const FString Folder = FString::Printf(TEXT("%s_%dx%d_%08X"), *FPaths::MakeValidFileName(FPaths::GetBaseFilename(Source)).Left(50),
			Applied.Pixels.X, Applied.Pixels.Y, FCrc::StrCrc32(*Key));
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamGUI/ComponentStudio") / Folder);
	}

	bool FPreview::Snapshot(EShot Action, FReport& Report, uint8 Tolerance) const
	{
		Report = {};
		if ((GShaderCompilingManager && GShaderCompilingManager->IsCompiling()) || Stage.CountPendingGlyphs(false))
		{
			Report.Message = TEXT("Shaders or glyphs are still compiling. Capture again when ready.");
			return false;
		}
		TArray<FColor> Pixels;
		FIntPoint Size;
		if (!Read(Pixels, Size))
		{
			Report.Message = TEXT("No picture. Open a component with a rendering RHI.");
			return false;
		}
		return ProcessPixels(Action, Directory(), Size, Pixels, Tolerance, Report);
	}

	bool ProcessPixels(EShot Action, const FString& Folder, FIntPoint Size,
		const TArray<FColor>& Pixels, uint8 Tolerance, FReport& Report)
	{
		Report = {};
		if (Folder.IsEmpty() || Size.GetMin() <= 0 || int64(Size.X) * Size.Y != Pixels.Num())
		{
			Report.Message = TEXT("Invalid picture dimensions or output folder.");
			return false;
		}
		IFileManager::Get().MakeDirectory(*Folder, true);
		const auto Write = [&](const FString& File, const TArray<FColor>& Image)
		{
			TArray64<uint8> Png;
			FImageUtils::PNGCompressImageArray(Size.X, Size.Y, TArrayView64<const FColor>(Image.GetData(), Image.Num()), Png);
			Report.Path = Folder / File;
			if (Png.IsEmpty() || !FFileHelper::SaveArrayToFile(Png, *Report.Path))
			{
				Report.Message = TEXT("Could not write ") + Report.Path;
				return false;
			}
			Report.Message = TEXT("Saved ") + Report.Path;
			return true;
		};
		const FString Baseline = TEXT("baseline.png");
		if (Action == EShot::Baseline) return Write(Baseline, Pixels);
		if (Action == EShot::Capture)
			return Write(TEXT("capture_") + FDateTime::UtcNow().ToString(TEXT("%Y%m%d_%H%M%S_%s")) + TEXT(".png"), Pixels);
		if (!Write(TEXT("actual.png"), Pixels)) return false;

		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *(Folder / Baseline)))
		{
			Report.Message = TEXT("This configuration has no readable baseline. Set one first.");
			return false;
		}
		auto& Module = FModuleManager::LoadModuleChecked<IImageWrapperModule>(TEXT("ImageWrapper"));
		const auto Wrapper = Module.CreateImageWrapper(EImageFormat::PNG);
		TArray64<uint8> Raw;
		if (!Wrapper.IsValid() || !Wrapper->SetCompressed(Bytes.GetData(), Bytes.Num())
			|| Wrapper->GetWidth() != Size.X || Wrapper->GetHeight() != Size.Y
			|| !Wrapper->GetRaw(ERGBFormat::BGRA, 8, Raw) || Raw.Num() != int64(Pixels.Num()) * 4)
		{
			Report.Message = TEXT("Invalid PNG or different baseline size.");
			return false;
		}
		TArray<FColor> Diff;
		Diff.SetNumUninitialized(Pixels.Num());
		for (int32 I = 0; I < Pixels.Num(); ++I)
		{
			const FColor& Pixel = Pixels[I];
			const uint8* Base = Raw.GetData() + I * 4;
			const int32 Delta = FMath::Max(FMath::Max3(FMath::Abs(Pixel.B - Base[0]), FMath::Abs(Pixel.G - Base[1]),
				FMath::Abs(Pixel.R - Base[2])), FMath::Abs(Pixel.A - Base[3]));
			Report.Peak = FMath::Max(Report.Peak, Delta);
			if (Delta > Tolerance)
			{
				++Report.Changed;
				Diff[I] = FColor(255, 32, 96);
			}
			else
			{
				const uint8 Gray = (int32(Pixel.R) + Pixel.G + Pixel.B) / 9;
				Diff[I] = FColor(Gray, Gray, Gray);
			}
		}
		if (!Write(TEXT("diff.png"), Diff)) return false;
		Report.Message = FString::Printf(TEXT("%s   %d / %d pixels over %d   ·   peak %d   ·   %s"),
			Report.Changed ? TEXT("FAIL") : TEXT("PASS"), Report.Changed, Pixels.Num(), Tolerance, Report.Peak, *Report.Path);
		return Report.Changed == 0;
	}
}
