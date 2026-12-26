// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Studio/DreamComponentStudio.h"

#include "Animation/DreamWidgetAnimation.h"
#include "Animation/DreamUISequence.h"
#include "Controls/DreamUIControl.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/Components/DreamText.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamTextUserWidget.h"
#include "Core/DreamUserWidget.h"
#include "Core/DreamWidgetGeneratedClass.h"
#include "Dom/JsonObject.h"
#include "DreamWidgetBlueprint.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Event/DreamUIInputSubsystem.h"
#include "Event/DreamUIInputUser.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/TextLocalizationResource.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Logging/TokenizedMessage.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "MCP/DreamGUIMCPCompile.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/UnrealType.h"
#include "ViewModel/DreamViewModel.h"

namespace DreamComponentStudio
{
	UDreamWidgetBlueprint* CompileFile(const FString& File, FString& Error)
	{
		Error.Reset();
		const FString Absolute = FPaths::ConvertRelativePathToFull(File);
		const DreamGUIMCP::FCheckOutcome Check = DreamGUIMCP::CheckSource(Absolute);
		if (!Check.bRead || Check.bLibrary)
		{
			Error = Check.bLibrary ? TEXT("Pick a screen or component with a root, not a style library.") : Check.RefusalSummary;
			return nullptr;
		}
		if (!Check.AssetPath.IsEmpty())
		{
			const DreamGUIMCP::FCompileOutcome Result = DreamGUIMCP::CompileSource(Absolute, false, true);
			if (!Result.bFailed && Result.Blueprint)
			{
				return Result.Blueprint;
			}
			Error = Result.RefusalSummary;
			for (const auto& Diagnostic : Result.Diagnostics)
			{
				if (Diagnostic.Severity == TEXT("error"))
				{
					Error = FString::Printf(TEXT("%s(%d) %s %s"), *Diagnostic.File, Diagnostic.Line, *Diagnostic.Code, *Diagnostic.Message);
					break;
				}
			}
			if (Error.IsEmpty()) Error = TEXT("Compilation failed. See Compiler Results.");
			return nullptr;
		}

		// No class line, e.g. a standalone card or the walkthrough. Give it its own transient class.
		const FString Unique = TEXT("Studio_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		UPackage* Package = CreatePackage(*(TEXT("/Temp/DreamGUI/") + Unique));
		Package->SetFlags(RF_Transient);
		UDreamWidgetBlueprint* Draft = Cast<UDreamWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(
			UDreamTextUserWidget::StaticClass(), Package, FName(*Unique), BPTYPE_Normal,
			UDreamWidgetBlueprint::StaticClass(), UDreamWidgetGeneratedClass::StaticClass()));
		UDreamTextUserWidget* Defaults = Draft && Draft->GeneratedClass
			? Cast<UDreamTextUserWidget>(Draft->GeneratedClass->GetDefaultObject()) : nullptr;
		if (!Defaults)
		{
			Error = TEXT("Cannot create a temporary Widget Blueprint.");
			return nullptr;
		}
		Draft->ClearFlags(RF_Standalone);
		Draft->SetFlags(RF_Transient);
		Defaults->SourceFile.FilePath = Absolute;
		FCompilerResultsLog Log;
		FKismetEditorUtilities::CompileBlueprint(Draft, EBlueprintCompileOptions::SkipGarbageCollection, &Log);
		if (Log.NumErrors || Draft->Status == BS_Error)
		{
			Error = Log.Messages.IsEmpty() ? FString(TEXT("Draft compilation failed.")) : Log.Messages[0]->ToText().ToString();
			return nullptr;
		}
		return Draft;
	}

	namespace
	{
		const TCHAR* DataName(EData Data)
		{
			switch (Data)
			{
			case EData::Sample: return TEXT("Sample");
			case EData::Empty: return TEXT("Empty");
			case EData::Loading: return TEXT("Loading");
			case EData::Error: return TEXT("Error");
			default: return TEXT("Authored");
			}
		}

		// Only plain sample values can be assigned. No ImportText on arbitrary objects, class references or delegates.
		bool WriteField(FProperty* Field, UObject* Sample, const FJsonValue& Value)
		{
			if (Value.Type == EJson::String)
			{
				const FString String = Value.AsString();
				if (auto* Text = CastField<FTextProperty>(Field))
				{
					Text->SetPropertyValue_InContainer(Sample, FText::AsCultureInvariant(String));
					return true;
				}
				if (auto* Str = CastField<FStrProperty>(Field))
				{
					Str->SetPropertyValue_InContainer(Sample, String);
					return true;
				}
				if (auto* Name = CastField<FNameProperty>(Field); Name && String.Len() < NAME_SIZE)
				{
					Name->SetPropertyValue_InContainer(Sample, FName(*String));
					return true;
				}
			}
			if (auto* Bool = CastField<FBoolProperty>(Field); Bool && Value.Type == EJson::Boolean)
			{
				Bool->SetPropertyValue_InContainer(Sample, Value.AsBool());
				return true;
			}
			if (Value.Type == EJson::Number && FMath::IsFinite(Value.AsNumber()))
			{
				const double Number = Value.AsNumber();
				if (auto* Int = CastField<FIntProperty>(Field); Int && Number >= MIN_int32 && Number <= MAX_int32 && Number == FMath::TruncToDouble(Number))
				{
					Int->SetPropertyValue_InContainer(Sample, static_cast<int32>(Number));
					return true;
				}
				if (auto* Float = CastField<FFloatProperty>(Field); Float && FMath::Abs(Number) <= MAX_flt)
				{
					Float->SetPropertyValue_InContainer(Sample, static_cast<float>(Number));
					return true;
				}
				if (auto* Double = CastField<FDoubleProperty>(Field))
				{
					Double->SetPropertyValue_InContainer(Sample, Number);
					return true;
				}
			}
			return false;
		}

		void SeedField(FProperty* Field, UObject* Sample, EData Data)
		{
			if (Data == EData::Authored) return;
			const FString Name = Field->GetName();
			const bool bSample = Data == EData::Sample;
			if (Field->IsA<FBoolProperty>())
			{
				const bool bOn = (Data == EData::Loading && Name.Contains(TEXT("Loading")))
					|| (Data == EData::Error && Name.Contains(TEXT("Error")))
					|| (Data == EData::Empty && Name.Contains(TEXT("Empty")))
					|| (bSample && (Name.Contains(TEXT("Ready")) || Name.Contains(TEXT("HasData"))));
				WriteField(Field, Sample, FJsonValueBoolean(bOn));
			}
			else if (Field->IsA<FTextProperty>() || Field->IsA<FStrProperty>() || Field->IsA<FNameProperty>())
			{
				FString Value;
				if (Name == TEXT("State") || Name == TEXT("Status")) Value = DataName(Data);
				else if (Name.Contains(TEXT("Error"))) Value = Data == EData::Error ? TEXT("Connection lost") : TEXT("");
				else if (bSample) Value = TEXT("Avery");
				else if (Data == EData::Loading) Value = TEXT("Loading...");
				else if (Data == EData::Error) Value = TEXT("Connection lost");
				WriteField(Field, Sample, FJsonValueString(Value));
			}
			else if (FArrayProperty* Array = CastField<FArrayProperty>(Field))
			{
				if (!bSample) FScriptArrayHelper(Array, Array->ContainerPtrToValuePtr<void>(Sample)).EmptyValues();
			}
			else
			{
				WriteField(Field, Sample, FJsonValueNumber(bSample ? (Field->IsA<FIntProperty>() ? 42.0 : 0.75) : 0.0));
			}
		}

		bool ApplyData(UDreamUserWidget* Screen, const FProfile& Profile, TMap<FString, TSharedPtr<FJsonValue>>& Values,
			int32& Count, FString& Error)
		{
			TArray<FDreamWidgetViewModelSlot> Slots;
			UDreamWidgetGeneratedClass::CollectViewModelSlots(Screen->GetClass(), Slots);
			for (const auto& Slot : Slots)
			{
				const FString Prefix = Slot.VariableName.ToString() + TEXT(".");
				bool bRequested = false;
				for (const auto& Pair : Values) bRequested |= Pair.Key.StartsWith(Prefix);
				if (Profile.Data == EData::Authored && !bRequested)
				{
					continue;
				}
				UClass* Class = Slot.Class;
				// Do not instantiate arbitrary UObject types (e.g. an actor), or write through a global/parent object.
				if (!Class || !Class->IsChildOf(UDreamViewModel::StaticClass()) || !Screen->IsA(Class->ClassWithin)
					|| Class->HasAnyClassFlags(CLASS_Abstract | CLASS_Deprecated | CLASS_NewerVersionExists))
				{
					continue;
				}
				UDreamViewModel* Sample = NewObject<UDreamViewModel>(Screen, Class, NAME_None, RF_Transient);
				Sample->SetDesignTimeInstance(true);
				for (TFieldIterator<FProperty> It(Class); It; ++It)
				{
					FProperty* Field = *It;
					if (!Field->HasAnyPropertyFlags(CPF_BlueprintVisible) || Field->HasAnyPropertyFlags(CPF_BlueprintReadOnly)
						|| Field->ArrayDim != 1) continue;
					const FString Key = Prefix + Field->GetName();
					if (const auto* Value = Values.Find(Key))
					{
						if (!WriteField(Field, Sample, **Value))
						{
							Error = TEXT("Wrong or unsupported sample type for ") + Key;
							return false;
						}
						Values.Remove(Key);
					}
					else
					{
						SeedField(Field, Sample, Profile.Data);
					}
				}
				if (Screen->SetViewModel(Slot.VariableName, Sample)) ++Count;
			}
			if (Count > 0)
			{
				Screen->EvaluatePropertyBindings();
				Screen->RefreshEachBindings();
			}
			return true;
		}

		// Consult the project's compiled resources without switching the editor's global culture.
		void ApplyLanguage(UDreamText* Text, const FString& Language, const FTextLocalizationResource& Resources)
		{
			if (Language.IsEmpty()) return;
			Text->SetLanguage(Language);
			const FText& Original = Text->GetText();
			const auto* Entry = Resources.Entries.Find(FTextInspector::GetTextId(Original));
			const FString* Source = FTextInspector::GetSourceString(Original);
			if (Entry && Entry->LocalizedString.IsValid() && Source && Entry->SourceStringHash == FTextLocalizationResource::HashString(*Source))
			{
				Text->SetText(FText::AsCultureInvariant(*Entry->LocalizedString));
			}
		}
	}

	FPreview::FPreview()
	{
		if (auto* Editor = UDreamGUIEditorSubsystem::Get()) Editor->RegisterPreview(this);
	}

	FPreview::~FPreview()
	{
		if (auto* Editor = UDreamGUIEditorSubsystem::Get()) Editor->UnregisterPreview(this);
		Stage.Close();
	}

	bool FPreview::UsesClass(const UClass* InClass) const
	{
		if (!InClass || !IsValid(Screen())) return false;
		TArray<UDreamWidget*> Widgets;
		UDreamWidget::CollectChildrenWidgets(Screen(), Widgets, true);
		return Screen()->IsA(InClass) || Widgets.ContainsByPredicate([InClass](UDreamWidget* Item)
		{
			return IsValid(Item) && Item->IsA(InClass);
		});
	}

	void FPreview::ReleaseForRecompile()
	{
		Stage.Close();
		++Generation;
	}

	void FPreview::RebuildAfterRecompile()
	{
		if (Stage.IsOpen() || !IsValid(Blueprint.Get())) return;
		FString Error;
		const FProfile Copy = Applied;
		if (!Open(Blueprint.Get(), Copy, Error)) Summary = Error;
	}

	bool FPreview::Open(UDreamWidgetBlueprint* Asset, const FProfile& Settings, FString& Error)
	{
		Error.Reset();
		if (!IsValid(Asset) || Asset->Status == BS_Error)
		{
			Error = TEXT("Choose a compiled DreamGUI Widget Blueprint.");
			return false;
		}
		if (Settings.Pixels.GetMin() < 64 || Settings.Pixels.GetMax() > 4096 || !FMath::IsFinite(Settings.Dpi)
			|| Settings.Dpi < 0.25f || Settings.Dpi > 4.f || Settings.Variant.Len() >= NAME_SIZE)
		{
			Error = TEXT("Use 64-4096 px on either side, DPI 0.25-4 and a short style variant.");
			return false;
		}
		if (!Settings.Language.IsEmpty() && !FInternationalization::Get().GetCulture(Settings.Language).IsValid())
		{
			Error = TEXT("Unknown language. Use a culture such as en or ja.");
			return false;
		}
		TSharedPtr<FJsonObject> Json = MakeShared<FJsonObject>();
		if (!Settings.Overrides.TrimStartAndEnd().IsEmpty() && (!FJsonSerializer::Deserialize(
			TJsonReaderFactory<>::Create(Settings.Overrides), Json) || !Json.IsValid()))
		{
			Error = TEXT("Expected a JSON object such as {\"Player.Name\":\"Sam\"}.");
			return false;
		}

		++Generation;
		Blueprint.Reset(Asset);
		Applied = Settings;
		Summary.Reset();
		DreamGUIMCP::FStageOptions Options;
		Options.Viewport = Applied.Pixels;
		Options.bDraw = FApp::CanEverRender() && !GUsingNullRHI;
		Options.Backdrop = Applied.Theme == ETheme::Light ? FColor(235, 239, 244) : FColor(23, 26, 33);
		if (!Stage.Open(Asset, Options, Error)) return false;
		Stage.GetCanvas()->SetReferenceResolution(FVector2D(Applied.Pixels) / Applied.Dpi);

		if (auto* Input = UDreamUIInputSubsystem::Get(Stage.GetWorld()))
		{
			if (auto* User = Input->GetOrCreateUser(0)) User->ReportInputDevice(Applied.Device);
		}
		TMap<FString, TSharedPtr<FJsonValue>> Overrides;
		for (const auto& Pair : Json->Values) Overrides.Emplace(FString(*Pair.Key), Pair.Value);
		int32 Count = 0;
		if (!ApplyData(Screen(), Applied, Overrides, Count, Error))
		{
			Stage.Close();
			return false;
		}

		const FName Device = Applied.Device == EDreamUIInputDevice::Touch ? TEXT("Touch")
			: Applied.Device == EDreamUIInputDevice::Gamepad ? TEXT("Gamepad") : TEXT("Keyboard");
		auto DefaultState = [this](FName Group, FName State)
		{
			if (!Applied.States.Contains(Group) && Screen()->GetVisualStates(Group).Contains(State))
				Screen()->SetVisualState(Group, State, false);
		};
		if (Applied.Data != EData::Authored) DefaultState(TEXT("Data"), DataName(Applied.Data));
		if (Applied.Theme != ETheme::Authored) DefaultState(TEXT("Theme"), Applied.Theme == ETheme::Light ? TEXT("Light") : TEXT("Dark"));
		DefaultState(TEXT("Input"), Device);

		FTextLocalizationResource Resources;
		if (!Applied.Language.IsEmpty())
		{
			int32 Priority = 0;
			for (const FString& Culture : FInternationalization::Get().GetPrioritizedCultureNames(Applied.Language))
			{
				for (const FString& Path : FPaths::GetGameLocalizationPaths())
					Resources.LoadFromDirectory(Path / Culture, Priority);
				++Priority;
			}
		}
		TArray<UDreamWidget*> Widgets;
		UDreamWidget::CollectChildrenWidgets(Screen(), Widgets, true);
		const FName Variant = Applied.Variant.IsEmpty()
			? (Applied.Theme == ETheme::Authored ? NAME_None : FName(Applied.Theme == ETheme::Light ? TEXT("Light") : TEXT("Dark")))
			: FName(*Applied.Variant);
		for (UDreamWidget* Item : Widgets)
		{
			if (auto* Control = Cast<UDreamUIControl>(Item); Control && !Variant.IsNone()
				&& Control->GetStyleSource() == EDreamUIStyleSource::ProjectStyleSheet)
			{
				Control->SetStyleVariant(Variant);
			}
			if (UDreamText* Text = Item->GetVisual<UDreamText>())
			{
				ApplyLanguage(Text, Applied.Language, Resources);
				const FString Key = TEXT("Text.") + Item->GetDisplayName();
				if (const auto* Override = Overrides.Find(Key); Override && (*Override)->Type == EJson::String)
				{
					Text->SetText(FText::AsCultureInvariant((*Override)->AsString()));
					Overrides.Remove(Key);
				}
			}
		}
		if (!Overrides.IsEmpty())
		{
			Error = TEXT("No writable sample field or text for ") + Overrides.CreateConstIterator().Key();
			Stage.Close();
			return false;
		}
		for (auto It = Applied.States.CreateIterator(); It; ++It)
		{
			if (!Screen()->GetVisualStates(It.Key()).Contains(It.Value())) It.RemoveCurrent();
			else Screen()->SetVisualState(It.Key(), It.Value(), false);
		}
		if (!Applied.Timeline.IsEmpty() && (!Screen()->GetAnimationByName(Applied.Timeline)
			|| !Screen()->PlayAnimationByName(Applied.Timeline, 0.f, 0).IsValid()))
		{
			Error = TEXT("Cannot play timeline ") + Applied.Timeline;
			Stage.Close();
			return false;
		}
		Stage.Pass(0.f);
		Stage.CountPendingGlyphs(true);
		Pass(0.f, false);
		Summary = FString::Printf(TEXT("%d widgets   /   %d sample VMs   /   %s"), Widgets.Num(), Count,
			Options.bDraw ? TEXT("Live") : TEXT("Layout only"));
		return true;
	}

	bool FPreview::SelectState(FName Group, FName State, bool bAnimate)
	{
		if (!Screen() || !Screen()->SetVisualState(Group, State, bAnimate)) return false;
		Applied.States.Add(Group, State);
		Pass(0.f, true);
		return true;
	}

	void FPreview::Advance(float Seconds)
	{
		if (!Screen() || !FMath::IsFinite(Seconds) || Seconds < 0.f) return;
		// Editor preview worlds have no runtime state driver.
		if (Seconds > 0.f) Screen()->AdvanceVisualStates(Seconds);
		Pass(Seconds, false);
	}

	void FPreview::Pass(float Seconds, bool bStateChanged)
	{
		// A retained batch can only take vertex-only changes in a later engine frame
		// (UDreamCanvas::TakeDrawCallBatchData). Two studio samples can share a frame.
		// Reprepare only after such an edit or time step, never for a read or a normal tick.
		if (Stage.GetOptions().bDraw && LastPassFrame == GFrameCounter && (bStateChanged || Seconds > 0.f))
		{
			TArray<UDreamCanvas*> Canvases;
			UDreamCanvas::CollectChildrenCanvas(Stage.GetCanvas(), Canvases);
			for (UDreamCanvas* Canvas : Canvases) Canvas->MarkCanvasUpdate(true);
		}
		Stage.Pass(Seconds);
		LastPassFrame = GFrameCounter;
	}

	UTextureRenderTarget2D* FPreview::Texture() const
	{
		return Stage.IsOpen() && Stage.GetOptions().bDraw ? Stage.GetCanvas()->GetRenderTarget() : nullptr;
	}

	TArray<FString> FPreview::Timelines() const
	{
		TArray<FString> Names;
		if (Screen())
		{
			TArray<UDreamWidgetAnimationComponent*> Components;
			Screen()->CollectAnimationComponents(Components);
			for (const auto* Component : Components)
			{
				for (const UDreamWidgetAnimation* Sequence : Component->GetSequenceArray())
					if (Sequence) Names.AddUnique(Sequence->GetDisplayNameString());
				for (const UDreamUISequence* Sequence : Component->GetSequenceAssets())
					if (Sequence) Names.AddUnique(Sequence->GetName());
			}
		}
		return Names;
	}

	bool FPreview::Read(TArray<FColor>& Pixels, FIntPoint& Size) const
	{
		return Stage.IsOpen() && Stage.ReadPixels(Pixels, Size);
	}
}
