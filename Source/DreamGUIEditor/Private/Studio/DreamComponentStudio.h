// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamGUIEditorSubsystem.h"
#include "Event/DreamUIInputTypes.h"
#include "MCP/DreamGUIMCPStage.h"
#include "UObject/StrongObjectPtr.h"

class SWidget;
class UDreamWidgetBlueprint;
class UDreamUserWidget;
class UTextureRenderTarget2D;

namespace DreamComponentStudio
{
	void Start();
	void Stop();

	enum class EData : uint8 { Authored, Sample, Empty, Loading, Error };
	enum class ETheme : uint8 { Authored, Dark, Light };
	enum class EShot : uint8 { Capture, Baseline, Compare };

	struct FProfile
	{
		FIntPoint Pixels = FIntPoint(1280, 720);
		float Dpi = 1.f;
		EData Data = EData::Authored;
		ETheme Theme = ETheme::Authored;
		EDreamUIInputDevice Device = EDreamUIInputDevice::MouseAndKeyboard;
		FString Language;
		FString Variant;
		FString Overrides;
		TMap<FName, FName> States;
		FString Timeline;
	};

	struct FReport
	{
		FString Path;
		FString Message;
		int32 Changed = 0;
		int32 Peak = 0;
	};

	/** One column owns one world. Never borrow the active endpoint's singleton stage. */
	class DREAMGUIEDITOR_API FPreview final : public IDreamRecompilePreview
	{
	public:
		FPreview();
		virtual ~FPreview() override;
		bool Open(UDreamWidgetBlueprint* Asset, const FProfile& Profile, FString& Error);
		bool SelectState(FName Group, FName State, bool bAnimate);
		void Advance(float Seconds);
		UDreamUserWidget* Screen() const { return Stage.GetScreen(); }
		UTextureRenderTarget2D* Texture() const;
		const FProfile& Profile() const { return Applied; }
		double Time() const { return Stage.GetScreenTime(); }
		const FString& Info() const { return Summary; }
		int32 Revision() const { return Generation; }
		TArray<FString> Timelines() const;
		bool Read(TArray<FColor>& Pixels, FIntPoint& Size) const;
		bool Snapshot(EShot Action, FReport& Report, uint8 Tolerance = 2) const;
		FString Directory() const;

		virtual bool UsesClass(const UClass* InClass) const override;
		virtual void ReleaseForRecompile() override;
		virtual void RebuildAfterRecompile() override;

	private:
		void Pass(float Seconds, bool bStateChanged);
		uint64 LastPassFrame = MAX_uint64;
		DreamGUIMCP::FScreenStage Stage;
		TStrongObjectPtr<UDreamWidgetBlueprint> Blueprint;
		FProfile Applied;
		FString Summary;
		int32 Generation = 0;
	};

	/** Separate from readback so the same PNG comparison is exercised with a null renderer. */
	DREAMGUIEDITOR_API bool ProcessPixels(EShot Action, const FString& Folder, FIntPoint Size,
		const TArray<FColor>& Pixels, uint8 Tolerance, FReport& Report);

	/** Compile a classless draft in /Temp. A source naming a Blueprint follows the normal in-memory compile path. */
	DREAMGUIEDITOR_API UDreamWidgetBlueprint* CompileFile(const FString& File, FString& Error);

#if WITH_DEV_AUTOMATION_TESTS
	DREAMGUIEDITOR_API TSharedRef<SWidget> MakePanel(UDreamWidgetBlueprint* Asset, TSharedPtr<FPreview>& Left, TSharedPtr<FPreview>& Right);
#endif
}
