// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.
//
// Contributed with the assistance of Tencent Hunyuan Hy (an AI model), 2026-12-21.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamScreenWidgetComponent.generated.h"

class UDreamUserWidget;
class UDreamWidget;
class UDreamCanvas;
class APlayerController;
class UDreamScreenWidgetComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FDreamMarkerPresentation, UDreamWidget*, Page, int32, GroupSize);

/**
 * Screen-space marker presenter: hosts a DreamUI hierarchy on the screen that tracks a world
 * position every frame -- the "marker over a target" / nameplate pattern (showcase video 00:36).
 *
 * Where the sibling UDreamWorldWidgetComponent draws INTO the world (a panel measured in
 * centimetres, drawn by a world renderer, hit by a trace channel), this component draws ON the
 * screen. It creates its hierarchy on the owning player's screen root, then each frame projects
 * GetComponentLocation() through that player's canvas with ProjectWorldToAnchoredPosition and
 * writes the result with SetPositionInViewport. The widget keeps a fixed screen size and always
 * faces the camera regardless of distance -- exactly what a marker, a nameplate or a waypoint
 * indicator needs.
 *
 * Split-screen: the page is created on the screen root of the player named by PlayerIndex (via
 * UDreamScreenUISubsystem::GetOrCreateScreenRoot and AddToPlayerScreen), and the same player
 * controller drives the projection. The page is explicitly hand-placed -- point anchors at the
 * centre, centred pivot, an explicit MarkerSize, and custom placement enabled -- so the screen
 * stack's full-bleed refresh never resets the marker's geometry.
 *
 * Lifecycle is owned by the screen subsystem: BeginPlay creates the page, EndPlay removes it via
 * RemoveFromViewport. No IDreamWidgetTreeHost / tree-outer bookkeeping is involved, because the
 * tree belongs to the screen root, not to this component.
 *
 * ViewModel binding: the marker's own world position is the natural "target" for any data binding
 * the hierarchy declares (e.g. a distance readout). If WidgetClass declares a viewmodel entry
 * named ViewModelName with a SetTarget(SceneComponent) function -- as the ScreenSpaceIndicator
 * example's VM_IndicatorTarget does -- this component hands itself to it in the creation callback,
 * after resolving the page's view models and before evaluating the page's property bindings.
 * The binding is best-effort, reflection-based, and verifies the setter's full parameter signature
 * before calling it, so a hierarchy with no such viewmodel (or a mismatched function) simply skips
 * it and keeps working as a plain marker. ViewModelName defaults to None: opt in by naming the
 * entry you want bound, so ordinary widgets never emit a spurious warning.
 */
UCLASS(ClassGroup = (DreamGUI), Blueprintable, meta = (BlueprintSpawnableComponent), DisplayName = "DreamUI Screen Widget")
class DREAMGUI_API UDreamScreenWidgetComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDreamScreenWidgetComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// --- Hierarchy ---------------------------------------------------------------

	/** The DreamUI hierarchy class to present on the screen. Changing it only takes effect on a rebuild. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen")
	TSubclassOf<UDreamUserWidget> WidgetClass;

	/** Draw order among screen pages; mirrors AddToPlayerScreen's SortOrder. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen")
	int32 SortOrder = 0;

	/** The marker's screen size in canvas units, applied with SetDesiredSizeInViewport as hand-placed geometry. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen")
	FVector2D MarkerSize = FVector2D(256.0, 256.0);

	// --- Tracking ----------------------------------------------------------------

	/** When true (default) the anchored position is refreshed every frame from the component's world location. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen|Tracking")
	bool bFollowTarget = true;

	/** Collapse the widget when the target is behind the camera or world-to-screen projection fails. Does not cull targets that project outside the viewport rectangle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen|Tracking")
	bool bHideWhenProjectionFails = true;

	/** Which local player owns the page and defines the projection camera (0 = first local player). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen|Tracking")
	int32 PlayerIndex = 0;

	/** Opt in to per-player projection, distance culling and a creation budget. For passive labels only.
	 * A managed page can be absent until visible. Leave off to retain the immediate BeginPlay contract. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen|Scheduling")
	bool bManagedMarker = false;

	/** Zero means unlimited. The unit is a world unit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|Screen|Scheduling", meta = (ClampMin = "0"))
	float MaxDisplayDistance = 0;

	/** Higher priority wins a collision or the last available creation slot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|Screen|Scheduling")
	int32 DisplayPriority = 0;

	/** Labels in the same named group compete for space. None leaves overlaps alone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "DreamGUI|Screen|Scheduling")
	FName ClusterGroup;

	/** Pool only stateless pages. Pages with a named ViewModel always keep their own instance. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen|Scheduling")
	bool bPoolPresentation = false;

	/** Reapply this target's text and appearance on assignment, and whenever the count changes. */
	UPROPERTY(BlueprintAssignable, Category = "DreamGUI|Screen|Scheduling")
	FDreamMarkerPresentation OnMarkerPresented;

	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI|Screen|Scheduling")
	int32 ClusterSize = 0;

	// --- Data binding ------------------------------------------------------------

	/**
	 * Name of the viewmodel entry on WidgetClass that should receive this component as its target,
	 * bound before the page's first binding evaluation. Leave as None (default) to skip the
	 * binding for ordinary widgets; set to e.g. "TargetVM" for the ScreenSpaceIndicator example.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen|Data Binding")
	FName ViewModelName = NAME_None;

	/**
	 * Name of the function called on that viewmodel to hand it this component. The function is
	 * verified to take one compatible scene component object by value and return nothing
	 * before it is called; defaults to "SetTarget", matching VM_IndicatorTarget.SetTarget.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "DreamGUI|Screen|Data Binding")
	FName TargetSetterFunctionName = TEXT("SetTarget");

	// --- Runtime -----------------------------------------------------------------

	/** The created screen page, valid between BeginPlay and EndPlay. */
	UPROPERTY(BlueprintReadOnly, Category = "DreamGUI|Screen|Runtime")
	TObjectPtr<UDreamWidget> LoadedWidget;

	// --- API ---------------------------------------------------------------------

	/** Recompute the anchored position once. Tick calls this; exposed for manual refreshes. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI|Screen")
	void RefreshScreenPosition();

	/** Convenience accessor for the live page. */
	UFUNCTION(BlueprintPure, Category = "DreamGUI|Screen")
	UDreamWidget* GetLoadedWidget() const { return LoadedWidget.Get(); }

private:
	friend class UDreamScreenMarkerSubsystem;
	void CreatePage(APlayerController* OwningPlayer);
	void ConfigureMarkerGeometry();
	/**
	 * Best-effort: hand this component to the hierarchy's viewmodel before its first binding
	 * evaluation when the entry exists and the setter accepts this component. Reflection keeps this
	 * decoupled from any concrete VM class, and the setter's signature is checked before calling.
	 */
	void BindTargetToViewModel(UDreamUserWidget* UserWidget);
};
