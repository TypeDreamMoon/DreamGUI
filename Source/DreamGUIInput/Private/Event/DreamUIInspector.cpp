// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Event/DreamUIInspector.h"
#include "Core/Components/DreamWidget.h"
#include "Core/DreamUserWidget.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Event/DreamPointerEventData.h"
#include "Event/DreamUIInputSubsystem.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/IConsoleManager.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "DreamGUIEngineCompat.h"
#include "Misc/StringOutputDevice.h"
#include "Widgets/SViewport.h"

namespace DreamUIInspector
{
	FPicked& OnPicked()
	{
		static FPicked Picked;
		return Picked;
	}

	UDreamWidget* FindHit(UWorld* World, int32 User, int32 Pointer)
	{
#if !UE_BUILD_SHIPPING
		if (!IsInGameThread() || !IsValid(World) || World->bIsTearingDown) return nullptr;
		const auto* Input = UDreamUIInputSubsystem::Get(World);
		const auto* Data = Input ? Input->FindPointer(User, Pointer) : nullptr;
		if (IsValid(Data))
		{
			UDreamWidget* Widget = Data->HitWidgetIgnoringEnabled.Get();
			if (IsValid(Widget) && Widget->HasRegistered() && Widget->GetWorld() == World) return Widget;
		}
#endif
		return nullptr;
	}

	bool Pick(UWorld* World, int32 User, int32 Pointer, FOutputDevice& Output)
	{
#if UE_BUILD_SHIPPING
		return false;
#else
		UDreamWidget* Widget = FindHit(World, User, Pointer);
		if (!Widget)
		{
			Output.Logf(TEXT("DreamGUI.Inspect U%d P%d: no live hit"), User, Pointer);
			return false;
		}
		UDreamWidget* Owner = Widget;
		while (IsValid(Owner) && !Owner->IsA<UDreamUserWidget>()) Owner = Owner->GetParent();
		Output.Logf(TEXT("DreamGUI.Inspect U%d P%d: %s   %.1f x %.1f   %s"), User, Pointer,
			*Widget->GetPathDisplayName(), Widget->GetWidth(), Widget->GetHeight(),
			*GetPathNameSafe(IsValid(Owner) ? Owner->GetClass() : Widget->GetClass()));
		OnPicked().Broadcast(Widget, User, Pointer);
		return true;
#endif
	}

#if !UE_BUILD_SHIPPING
	static TAutoConsoleVariable<int32> Hotkey(TEXT("DreamGUI.Inspect.Hotkey"), 0,
		TEXT("Enable Ctrl+Shift+I in a focused game viewport to inspect this player's pointer. Default off."));
	static TAutoConsoleVariable<int32> HotkeyPointer(TEXT("DreamGUI.Inspect.Pointer"), 0,
		TEXT("Pointer inspected by Ctrl+Shift+I. 0 = mouse. Use a dedicated ray ID to inspect XR."));

	static void Inspect(const TArray<FString>& Args, UWorld* World, FOutputDevice& Output)
	{
		int32 User = 0;
		int32 Pointer = 0;
		auto ReadId = [](const FString& Text, int32& Result)
		{
			return Text.IsNumeric() && !Text.Contains(TEXT(".")) && LexTryParseString(Result, *Text);
		};
		if (Args.Num() > 2 || (Args.Num() > 0 && !ReadId(Args[0], User)) || (Args.Num() > 1 && !ReadId(Args[1], Pointer)))
		{
			Output.Log(TEXT("DreamGUI.Inspect [user index] [pointer id]"));
			return;
		}
		Pick(World, User, Pointer, Output);
	}

	static FAutoConsoleCommandWithWorldArgsAndOutputDevice Command(TEXT("DreamGUI.Inspect"),
		TEXT("Inspect the latest UI hit. DreamGUI.Inspect [user index] [pointer id]"),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&Inspect));

	class FPicker final : public IInputProcessor
	{
	public:
		virtual const TCHAR* GetDebugName() const override { return TEXT("DreamGUIInspector"); }

		virtual bool HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent& Key) override
		{
			if (Key.GetKey() != EKeys::I || !Key.IsControlDown() || !Key.IsShiftDown() || Key.IsAltDown()
				|| Key.IsRepeat() || !GEngine || !Hotkey.GetValueOnGameThread()) return false;
			const auto Focus = App.GetUserFocusedWidget(Key.GetUserIndex());
			if (!Focus) return false;
			for (const auto& Context : GEngine->GetWorldContexts())
			{
				auto* World = Context.World();
				if (!IsValid(World) || !World->IsGameWorld() || World->bIsTearingDown) continue;
				auto* Client = World->GetGameViewport();
				if (!Client || Client->GetGameViewportWidget().Get() != Focus.Get()) continue;
				auto* Input = UDreamUIInputSubsystem::Get(World);
				const int32 User = Input ? Input->FindUserIndexForSlateUser(Key.GetUserIndex()) : INDEX_NONE;
				if (User == INDEX_NONE) return false;
				// Let Slate finish routing before focusing a new window. Keep the exact world and player.
				Pending = World;
				PendingUser = User;
				PendingPointer = HotkeyPointer.GetValueOnGameThread();
				return true;
			}
			return false;
		}

		virtual void Tick(const float DeltaTime, FSlateApplication& App, TSharedRef<ICursor> Cursor) override
		{
			if (UWorld* World = Pending.Get())
			{
				Pending.Reset();
				if (!Hotkey.GetValueOnGameThread()) return;
				FStringOutputDevice Message;
				Pick(World, PendingUser, PendingPointer, Message);
				if (GEngine) GEngine->AddOnScreenDebugMessage(INDEX_NONE, 5.f, FColor::Cyan, Message);
			}
		}

	private:
		TWeakObjectPtr<UWorld> Pending;
		int32 PendingUser = 0;
		int32 PendingPointer = 0;
	};

	static TSharedPtr<FPicker> Picker;
	static FDelegateHandle InitializedHandle;
	static FConsoleVariableSinkHandle HotkeySink;

	static void RefreshPicker()
	{
		if (!FSlateApplication::IsInitialized() || IsRunningCommandlet()) return;
		if (Hotkey.GetValueOnGameThread() && !Picker)
		{
			Picker = MakeShared<FPicker>();
			FSlateApplication::Get().RegisterInputPreProcessor(Picker, 0);
		}
		else if (!Hotkey.GetValueOnGameThread() && Picker)
		{
			FSlateApplication::Get().UnregisterInputPreProcessor(Picker);
			Picker.Reset();
		}
	}
#endif

	void Startup()
	{
#if !UE_BUILD_SHIPPING
		InitializedHandle = DreamGUICompat::OnPostEngineInit().AddStatic(&RefreshPicker);
		HotkeySink = IConsoleManager::Get().RegisterConsoleVariableSink_Handle(FConsoleCommandDelegate::CreateStatic(&RefreshPicker));
		RefreshPicker();
#endif
	}

	void Shutdown()
	{
#if !UE_BUILD_SHIPPING
		IConsoleManager::Get().UnregisterConsoleVariableSink_Handle(HotkeySink);
		DreamGUICompat::OnPostEngineInit().Remove(InitializedHandle);
		if (Picker && FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(Picker);
		Picker.Reset();
#endif
	}
}
