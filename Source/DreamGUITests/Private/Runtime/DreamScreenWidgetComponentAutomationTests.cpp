// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.
//
// Contributed with the assistance of Tencent Hunyuan Hy (an AI model), 2026-12-21.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"

#include "DreamScreenWidgetTestTypes.h"
#include "DreamViewModelRuntimeTestTypes.h"
#include "DreamScopedGameInstanceWorld.h"
#include "DreamScopedWorld.h"
#include "DreamWidgetBlueprint.h"
#include "Core/DreamScreenUISubsystem.h"
#include "Core/DreamScreenWidgetComponent.h"
#include "Core/DreamTextUserWidget.h"
#include "Core/DreamUserWidget.h"
#include "Core/DreamWidgetGeneratedClass.h"
#include "Core/Components/DreamWidget.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet2/CompilerResultsLog.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Templates/UniquePtr.h"
#include "UObject/Package.h"

/*
 * UDreamScreenWidgetComponent: the screen-space marker presenter.
 *
 * The four things a review of this component has to be able to pin down are the ones a marker
 * cannot get from the hierarchy itself:
 *   - split-screen: the page belongs to the SAME local player that drives the projection;
 *   - layout: the page is hand-placed and survives the screen stack's full-bleed refresh;
 *   - binding timing + signature safety: the viewmodel target is set before any behaviour's Awake,
 *     and a misconfigured setter name cannot corrupt the ProcessEvent parameter frame;
 *   - projection failure: hiding is governed by bHideWhenProjectionFails and touches only the
 *     projection-failed case, never the page's own placement.
 *
 * The widget class is compiled from a real .dui (with a viewmodels block and a native Awake
 * behaviour), so the viewmodel slot and the Awake order are the real ones, not a hand-wired stand-in.
 */
namespace DreamScreenWidgetTestLocal
{
	using DreamTests::FScopedGameWorld;

	struct FScopedDuiFile
	{
		explicit FScopedDuiFile(const FString& InFileName)
		{
			FilePath = FPaths::ConvertRelativePathToFull(
				FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamGUITests"), InFileName));
			FPaths::NormalizeFilename(FilePath);
		}
		~FScopedDuiFile() { IFileManager::Get().Delete(*FilePath, false, true, true); }
		bool Write(const TArray<FString>& InLines) const
		{
			return FFileHelper::SaveStringToFile(FString::Join(InLines, TEXT("\n")), *FilePath);
		}
		FString FilePath;
	};

	struct FScopedBlueprint
	{
		UPackage* Package = nullptr;
		UDreamWidgetBlueprint* Blueprint = nullptr;
		FCompilerResultsLog Results;

		FScopedBlueprint(const TCHAR* InName, UClass* InParentClass)
		{
			const FString PackageName = FString::Printf(TEXT("/Temp/DreamGUITests/%s"), InName);
			Package = CreatePackage(*PackageName);
			Package->AddToRoot();
			Blueprint = Cast<UDreamWidgetBlueprint>(FKismetEditorUtilities::CreateBlueprint(
				InParentClass, Package, FName(InName), BPTYPE_Normal,
				UDreamWidgetBlueprint::StaticClass(), UDreamWidgetGeneratedClass::StaticClass()));
		}
		~FScopedBlueprint()
		{
			if (Package != nullptr)
			{
				Package->RemoveFromRoot();
			}
		}
		void Compile()
		{
			FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipGarbageCollection, &Results);
		}
		UClass* GetClass() const { return Blueprint != nullptr ? Blueprint->GeneratedClass.Get() : nullptr; }
		FString JoinMessages() const
		{
			FString All;
			for (const TSharedRef<FTokenizedMessage>& Message : Results.Messages)
			{
				All += Message->ToText().ToString() + TEXT(" | ");
			}
			return All;
		}
	};

	struct FCompiledDui
	{
		FString Name;
		FScopedDuiFile File;
		TUniquePtr<FScopedBlueprint> Blueprint;

		explicit FCompiledDui(const TCHAR* InName)
			: Name(InName)
			, File(FString::Printf(TEXT("%s.dui"), InName))
		{
		}

		UClass* Compile(FAutomationTestBase& InTest, const TArray<FString>& InBodyLines)
		{
			TArray<FString> Lines;
			Lines.Add(FString::Printf(TEXT("class /Temp/DreamGUITests/%s"), *Name));
			Lines.Append(InBodyLines);
			if (!InTest.TestTrue(*FString::Printf(TEXT("%s: file written"), *Name), File.Write(Lines)))
			{
				return nullptr;
			}
			// The binding calls a native getter in the editor-only test module.
			Blueprint = MakeUnique<FScopedBlueprint>(*Name, UDreamTestViewModelWidgetBase::StaticClass());
			UDreamTextUserWidget* Defaults = Blueprint->Blueprint != nullptr && Blueprint->Blueprint->GeneratedClass != nullptr
				? Cast<UDreamTextUserWidget>(Blueprint->Blueprint->GeneratedClass->GetDefaultObject()) : nullptr;
			if (!InTest.TestNotNull(*FString::Printf(TEXT("%s: Blueprint made"), *Name), Defaults))
			{
				return nullptr;
			}
			Defaults->SourceFile.FilePath = File.FilePath;
			Blueprint->Compile();
			UClass* Class = Blueprint->GetClass();
			if (!InTest.TestNotNull(*FString::Printf(TEXT("%s: class came out"), *Name), Class)
				|| !InTest.TestEqual(*FString::Printf(TEXT("%s compiles clean, saw [%s]"), *Name, *Blueprint->JoinMessages()),
					Blueprint->Results.NumErrors, 0))
			{
				return nullptr;
			}
			return Class;
		}
	};

	/** A controller that UGameplayStatics::GetPlayerController can actually find in a bare world. */
	APlayerController* SpawnController(UWorld* InWorld)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		APlayerController* Controller = InWorld->SpawnActor<APlayerController>(Params);
		if (Controller != nullptr)
		{
			// UWorld::CreateWorld never runs InitializeActorsForPlay, so PostInitializeComponents
			// never added the controller to the world's list; do that one step here.
			InWorld->AddController(Controller);
		}
		return Controller;
	}

	/**
	 * A real local player + controller on a game instance, so GetLocalPlayerIndexOf (and thus
	 * split-screen player routing) resolves to InPlayerIndex rather than falling back to 0.
	 * Mirrors DreamDriverGameHost::Build's local-player construction.
	 */
	APlayerController* SpawnLocalPlayer(UGameInstance* InGameInstance, UWorld* InWorld, int32 InPlayerIndex)
	{
		if (GEngine == nullptr || InGameInstance == nullptr || InWorld == nullptr)
		{
			return nullptr;
		}
		UClass* LocalPlayerClass = GEngine->LocalPlayerClass != nullptr
			? GEngine->LocalPlayerClass.Get() : ULocalPlayer::StaticClass();
		ULocalPlayer* LocalPlayer = NewObject<ULocalPlayer>(GEngine, LocalPlayerClass);
		const FPlatformUserId PlatformUser = InPlayerIndex == 0
			? IPlatformInputDeviceMapper::Get().GetPrimaryPlatformUser()
			: FGenericPlatformMisc::GetPlatformUserForUserIndex(InPlayerIndex);
		if (InGameInstance->AddLocalPlayer(LocalPlayer, PlatformUser) == INDEX_NONE)
		{
			return nullptr;
		}
		APlayerController* Controller = SpawnController(InWorld);
		if (Controller != nullptr)
		{
			Controller->SetPlayer(LocalPlayer);
		}
		return Controller;
	}

	/** A bare host actor carrying a screen widget component, with BeginPlay run by hand. */
	UDreamScreenWidgetComponent* MakeComponent(UWorld* InWorld, UClass* InWidgetClass, int32 InPlayerIndex,
		FName InViewModelName = NAME_None)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		AActor* Host = InWorld->SpawnActor<AActor>(Params);
		if (Host == nullptr)
		{
			return nullptr;
		}
		UDreamScreenWidgetComponent* Component = NewObject<UDreamScreenWidgetComponent>(
			Host, TEXT("ScreenWidget"), RF_Transient);
		Component->WidgetClass = InWidgetClass;
		Component->PlayerIndex = InPlayerIndex;
		Component->ViewModelName = InViewModelName;
		Component->RegisterComponent();
		Host->AddInstanceComponent(Component);
		Component->BeginPlay();
		return Component;
	}

	TArray<FString> MarkerBody()
	{
		return {
			TEXT("viewmodels {"),
			TEXT("    DreamScreenWidgetTestTargetVM TargetVM = new"),
			TEXT("}"),
			TEXT("Widget Root {"),
			TEXT("    Widget Probe { Shown <- TargetVM.HasMarkerTarget() }"),
			FString::Printf(TEXT("    + %s { }"), *UDreamScreenWidgetTestRegisterBehaviour::StaticClass()->GetPathName()),
			TEXT("}"),
		};
	}

	UDreamScreenWidgetTestTargetVM* GetTestVM(UDreamWidget* InWidget)
	{
		UDreamUserWidget* UserWidget = Cast<UDreamUserWidget>(InWidget);
		return UserWidget != nullptr
			? Cast<UDreamScreenWidgetTestTargetVM>(UserWidget->GetViewModel(TEXT("TargetVM"))) : nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamScreenWidgetSplitScreenAndPlacementTest,
	"DreamGUI.ScreenWidget.SplitScreenOwnershipAndHandPlacedGeometry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamScreenWidgetSplitScreenAndPlacementTest::RunTest(const FString& Parameters)
{
	using namespace DreamScreenWidgetTestLocal;
	DreamTests::FScopedGameInstanceWorld TestWorld;
	UDreamScreenUISubsystem* Screen = TestWorld.World->GetSubsystem<UDreamScreenUISubsystem>();
	if (!TestNotNull(TEXT("screen subsystem"), Screen)) return false;

	APlayerController* First = SpawnLocalPlayer(TestWorld.GameInstance, TestWorld.World, 0);
	APlayerController* Second = SpawnLocalPlayer(TestWorld.GameInstance, TestWorld.World, 1);
	if (!TestNotNull(TEXT("first player controller"), First)
		|| !TestNotNull(TEXT("second player controller"), Second)) return false;
	TestEqual(TEXT("UGameplayStatics finds player 0"), (const APlayerController*)UGameplayStatics::GetPlayerController(TestWorld.World, 0), (const APlayerController*)First);
	TestEqual(TEXT("UGameplayStatics finds player 1"), (const APlayerController*)UGameplayStatics::GetPlayerController(TestWorld.World, 1), (const APlayerController*)Second);

	FCompiledDui Dui(TEXT("BP_ScreenWidgetMarker"));
	UClass* Class = Dui.Compile(*this, MarkerBody());
	if (Class == nullptr) return false;

	UDreamScreenWidgetComponent* Component = MakeComponent(TestWorld.World, Class, /*PlayerIndex*/1, TEXT("TargetVM"));
	if (!TestNotNull(TEXT("the component began play"), Component)) return false;
	UDreamWidget* Page = Component->GetLoadedWidget();
	if (!TestNotNull(TEXT("the page was created"), Page)) return false;

	// The page belongs to the same player that drives the projection, not player 0's root.
	UDreamUserWidget* UserWidget = Cast<UDreamUserWidget>(Page);
	if (!TestNotNull(TEXT("the page is a UDreamUserWidget"), UserWidget)) return false;
	TestEqual(TEXT("the page's owning player is player 1"),
		(const APlayerController*)UserWidget->GetOwningPlayer(), (const APlayerController*)Second);
	TestEqual(TEXT("the page sits on player 1's screen root"),
		(const UDreamWidget*)Screen->GetOrCreateScreenRootForWidget(Page),
		(const UDreamWidget*)Screen->GetOrCreateScreenRootForUserIndex(1));

	// Hand-placed geometry opts out of the stack's full-bleed refresh.
	Component->MarkerSize = FVector2D(180.0, 120.0);
	// Re-apply through the same path BeginPlay uses (properties are set before BeginPlay in a level).
	Component->EndPlay(EEndPlayReason::Destroyed);
	Component->MarkerSize = FVector2D(180.0, 120.0);
	Component->BeginPlay();
	Page = Component->GetLoadedWidget();
	if (!TestNotNull(TEXT("the rebuilt page"), Page)) return false;
	TestTrue(TEXT("the page is marked custom placement"), Screen->GetPageHasCustomPlacement(Page));
	TestTrue(TEXT("point anchors at the canvas centre"),
		Page->GetAnchorMin().Equals(FVector2D(0.5, 0.5), 0.0001) && Page->GetAnchorMax().Equals(FVector2D(0.5, 0.5), 0.0001));
	TestTrue(TEXT("centred pivot"), Page->GetPivot().Equals(FVector2D(0.5, 0.5), 0.0001));
	TestTrue(TEXT("explicit marker size"), Page->GetSizeDelta().Equals(FVector2D(180.0, 120.0), 0.0001));

	// A stack refresh is the moment the old full-bleed page got dragged back to the screen edges.
	UDreamWidget* Other = Screen->PushWidgetOfClass(TEXT("Other"), UDreamUserWidget::StaticClass(),
		EDreamUIScreenPageCachePolicy::KeepAlive, /*bHidePrevious*/false);
	TestNotNull(TEXT("a second page was pushed"), Other);
	Screen->PopUI();
	TestTrue(TEXT("custom placement survived the refresh"), Screen->GetPageHasCustomPlacement(Page));
	TestTrue(TEXT("...and so did the size"), Page->GetSizeDelta().Equals(FVector2D(180.0, 120.0), 0.0001));
	TestTrue(TEXT("...and so did the anchors"), Page->GetAnchorMin().Equals(FVector2D(0.5, 0.5), 0.0001));

	// The target was bound before hierarchy registration (and thus before Awake),
	// to the component, exactly once.
	TestTrue(TEXT("the registration behaviour ran"), UDreamScreenWidgetTestRegisterBehaviour::RegisterCount > 0);
	TestTrue(TEXT("the VM target was already bound at hierarchy registration"),
		UDreamScreenWidgetTestRegisterBehaviour::bTargetBoundAtRegister);
	TestEqual(TEXT("...to this component"),
		(const USceneComponent*)UDreamScreenWidgetTestRegisterBehaviour::LastTargetAtRegister.Get(),
		(const USceneComponent*)Component);
	UDreamScreenWidgetTestTargetVM* VM = GetTestVM(Page);
	if (!TestNotNull(TEXT("the viewmodel exists"), VM)) return false;
	TestTrue(TEXT("the marker binding evaluated"), VM->ReadCount > 0);
	TestTrue(TEXT("the very first getter saw its target"), VM->bBoundOnFirstRead);
	TestEqual(TEXT("SetTarget was called once"), VM->SetTargetCallCount, 1);
	TestEqual(TEXT("the viewmodel holds this component"), (const USceneComponent*)VM->Target, (const USceneComponent*)Component);

	// EndPlay removes the page (RemoveFromViewport also destroys the tree).
	const TWeakObjectPtr<UDreamWidget> PageWatch = Page;
	Component->EndPlay(EEndPlayReason::Destroyed);
	TestNull(TEXT("EndPlay forgets the page"), Component->GetLoadedWidget());
	TestFalse(TEXT("and the page is gone"), PageWatch.IsValid());

	Screen->RemoveAllUI();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamScreenWidgetSetterSignatureGuardTest,
	"DreamGUI.ScreenWidget.SetterSignatureIsCheckedAndDefaultSkipsBinding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamScreenWidgetSetterSignatureGuardTest::RunTest(const FString& Parameters)
{
	using namespace DreamScreenWidgetTestLocal;
	FScopedGameWorld TestWorld;
	SpawnController(TestWorld.World);
	UDreamScreenUISubsystem* Screen = TestWorld.World->GetSubsystem<UDreamScreenUISubsystem>();
	if (!TestNotNull(TEXT("screen subsystem"), Screen)) return false;

	FCompiledDui Dui(TEXT("BP_ScreenWidgetSetterGuard"));
	UClass* Class = Dui.Compile(*this, MarkerBody());
	if (Class == nullptr) return false;

	// Default ViewModelName is None: an ordinary widget emits no warning and no binding happens.
	UDreamScreenWidgetComponent* Default = MakeComponent(TestWorld.World, Class, 0);
	if (!TestNotNull(TEXT("default component"), Default)) return false;
	UDreamScreenWidgetTestTargetVM* DefaultVM = GetTestVM(Default->GetLoadedWidget());
	if (!TestNotNull(TEXT("default viewmodel"), DefaultVM)) return false;
	TestEqual(TEXT("ViewModelName defaults to None"), Default->ViewModelName, NAME_None);
	TestEqual(TEXT("no SetTarget call with the default name"), DefaultVM->SetTargetCallCount, 0);
	Default->EndPlay(EEndPlayReason::Destroyed);

	// Each mismatched signature must be rejected WITHOUT calling it (no bad ProcessEvent frame).
	const TArray<FName> BadSetters = {
		TEXT("WrongArity"), TEXT("WrongReturn"), TEXT("WrongType"), TEXT("WrongComponent"), TEXT("NoSuchFunction")
	};
	// A named but incompatible setter leaves the marker usable without a target.
	for (const FName& BadSetter : BadSetters)
	{
		UDreamScreenWidgetComponent* Component = MakeComponent(TestWorld.World, Class, 0);
		if (!TestNotNull(*FString::Printf(TEXT("component for %s"), *BadSetter.ToString()), Component)) return false;
		Component->EndPlay(EEndPlayReason::Destroyed);
		Component->ViewModelName = TEXT("TargetVM");
		Component->TargetSetterFunctionName = BadSetter;
		Component->BeginPlay();
		UDreamScreenWidgetTestTargetVM* VM = GetTestVM(Component->GetLoadedWidget());
		if (!TestNotNull(*FString::Printf(TEXT("viewmodel for %s"), *BadSetter.ToString()), VM)) return false;
		TestEqual(*FString::Printf(TEXT("%s did not invoke the setter"), *BadSetter.ToString()), VM->SetTargetCallCount, 0);
		TestNull(*FString::Printf(TEXT("%s left the target unset"), *BadSetter.ToString()), (const USceneComponent*)VM->Target);
		Component->EndPlay(EEndPlayReason::Destroyed);
	}

	// With the matching signature, the target is bound.
	UDreamScreenWidgetComponent* Good = MakeComponent(TestWorld.World, Class, 0);
	if (!TestNotNull(TEXT("good component"), Good)) return false;
	Good->EndPlay(EEndPlayReason::Destroyed);
	Good->ViewModelName = TEXT("TargetVM");
	Good->TargetSetterFunctionName = TEXT("SetTarget");
	Good->BeginPlay();
	UDreamScreenWidgetTestTargetVM* GoodVM = GetTestVM(Good->GetLoadedWidget());
	if (!TestNotNull(TEXT("good viewmodel"), GoodVM)) return false;
	TestEqual(TEXT("matching SetTarget was called once"), GoodVM->SetTargetCallCount, 1);
	Good->EndPlay(EEndPlayReason::Destroyed);

	Screen->RemoveAllUI();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamScreenWidgetProjectionFailureTest,
	"DreamGUI.ScreenWidget.ProjectionFailureRespectsHideFlagOnly",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamScreenWidgetProjectionFailureTest::RunTest(const FString& Parameters)
{
	using namespace DreamScreenWidgetTestLocal;
	FScopedGameWorld TestWorld;
	SpawnController(TestWorld.World);
	UDreamScreenUISubsystem* Screen = TestWorld.World->GetSubsystem<UDreamScreenUISubsystem>();
	if (!TestNotNull(TEXT("screen subsystem"), Screen)) return false;

	FCompiledDui Dui(TEXT("BP_ScreenWidgetProjection"));
	UClass* Class = Dui.Compile(*this, MarkerBody());
	if (Class == nullptr) return false;

	// A bare world has no viewport / player camera, so ProjectWorldLocationToScreen fails: this is
	// the projection-failure branch, deterministically, with no rendering dependency.
	UDreamScreenWidgetComponent* HideOnFail = MakeComponent(TestWorld.World, Class, 0);
	if (!TestNotNull(TEXT("hide-on-fail component"), HideOnFail)) return false;
	UDreamWidget* Page = HideOnFail->GetLoadedWidget();
	if (!TestNotNull(TEXT("page"), Page)) return false;
	TestTrue(TEXT("bHideWhenProjectionFails defaults on"), HideOnFail->bHideWhenProjectionFails);
	TestFalse(TEXT("a failed projection collapses the page"), Page->GetShown());
	HideOnFail->RefreshScreenPosition();
	TestFalse(TEXT("still collapsed after an explicit refresh"), Page->GetShown());
	HideOnFail->EndPlay(EEndPlayReason::Destroyed);

	UDreamScreenWidgetComponent* KeepOnFail = MakeComponent(TestWorld.World, Class, 0);
	if (!TestNotNull(TEXT("keep-on-fail component"), KeepOnFail)) return false;
	KeepOnFail->EndPlay(EEndPlayReason::Destroyed);
	KeepOnFail->bHideWhenProjectionFails = false;
	KeepOnFail->BeginPlay();
	UDreamWidget* KeptPage = KeepOnFail->GetLoadedWidget();
	if (!TestNotNull(TEXT("kept page"), KeptPage)) return false;
	TestTrue(TEXT("with the flag off, a failed projection leaves the page shown"), KeptPage->GetShown());
	KeepOnFail->EndPlay(EEndPlayReason::Destroyed);

	Screen->RemoveAllUI();
	return true;
}

#endif
