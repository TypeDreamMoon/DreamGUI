// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"
#include "Core/DreamVisualState.h"
#include "DreamWidgetTree.generated.h"

class UDreamWidget;

/**
 * Owns one widget hierarchy: the object every widget in that hierarchy is outered to.
 *
 * DreamUI used to outer widgets flat to the UWorld and keep the hierarchy only inside the prefab
 * blob (FDreamUIPrefabSaveData::MapWidgetToParent), rebuilding it at load. That left no object
 * graph for the engine to serialize, duplicate or instance -- which is why a widget tree could not
 * live on a class template. The tree is that anchor.
 *
 * Widgets stay outered FLAT to the tree rather than nested under their parents, matching UMG, whose
 * UWidgetTree::ConstructWidget outers every widget to the tree and expresses the hierarchy purely
 * through Instanced properties. FObjectInstancingGraph follows those properties, not the outer
 * chain, so a flat outer costs nothing -- and it means reparenting never has to move an outer,
 * which keeps UObject::Rename (unsafe once an object has begun destruction) out of the attach path.
 *
 * UDreamWidget::GetWorld is the world of the level its outers reach -- that level's OwningWorld -- or
 * else the UWorld they reach, so an instance tree must be outered somewhere that reaches a level or a
 * world. A tree held as a class template deliberately is not: it returns no world,
 * never registers (registration is an explicit OnRegister call, never PostInitProperties) and is
 * never ticked.
 */
UCLASS(ClassGroup = (DreamGUI), BlueprintType, DisplayName = "DreamUI Widget Tree")
class DREAMGUI_API UDreamWidgetTree : public UObject
{
	GENERATED_BODY()

public:
	/** Compiled with the tree. Each instance owns a separate player. */
	UPROPERTY()
	FDreamVisualStateSet VisualStates;

	virtual UWorld* GetWorld() const override;
	/** Restores the Parent back-pointers, which serialization does not carry. See RebuildParentLinks. */
	virtual void PostLoad() override;

	/**
	 * Root of the hierarchy. Instanced: this is where FObjectInstancingGraph enters the tree, and
	 * from here UDreamWidget::Children (also Instanced) carries it the rest of the way down.
	 */
	UPROPERTY(Instanced)
	TObjectPtr<UDreamWidget> RootWidget = nullptr;

	/**
	 * Create a widget owned by this tree. Every widget in a tree is outered to the tree itself.
	 *
	 * A valid InWidgetGuid becomes the widget's identity instead of a fresh random one -- the .dui
	 * builder passes a hash of the node id so identity survives the rebuild; leave it invalid
	 * everywhere else.
	 */
	UDreamWidget* ConstructWidget(TSubclassOf<UDreamWidget> InWidgetClass, FName InName = NAME_None, const FGuid& InWidgetGuid = FGuid());

	template<typename WidgetT>
	WidgetT* ConstructWidget(TSubclassOf<UDreamWidget> InWidgetClass = WidgetT::StaticClass(), FName InName = NAME_None, const FGuid& InWidgetGuid = FGuid())
	{
		static_assert(TPointerIsConvertibleFromTo<WidgetT, const UDreamWidget>::Value,
			"'WidgetT' template parameter to ConstructWidget must be derived from UDreamWidget");
		return Cast<WidgetT>(ConstructWidget(InWidgetClass, InName, InWidgetGuid));
	}

	/**
	 * Restore the transient Parent back-pointers from the persistent Children arrays. Required after
	 * any path that produces a tree without going through the attach functions -- package load, class
	 * template instancing, subtree duplication -- and before the tree is registered.
	 */
	void RebuildParentLinks();

	/** Visit every widget in the tree, root first, parents before children. Skips nothing. */
	void ForEachWidget(TFunctionRef<void(UDreamWidget*)> InPredicate) const;

	/**
	 * Every widget in the tree, root first, parents before children -- UMG's
	 * UWidgetTree::GetAllWidgets, and the Blueprint face of ForEachWidget, which takes a C++
	 * predicate no graph can supply.
	 */
	UFUNCTION(BlueprintPure, Category = "DreamGUI|WidgetTree")
	TArray<UDreamWidget*> GetAllWidgets() const;

	/** The tree's root widget, or null for a tree nothing has been authored into. */
	UFUNCTION(BlueprintPure, Category = "DreamGUI|WidgetTree")
	UDreamWidget* GetRootWidget() const { return RootWidget; }

	/** Total widget count, root included. Walks the tree; not cached. */
	UFUNCTION(BlueprintPure, Category = "DreamGUI|WidgetTree")
	int32 CountWidgets() const;

	/**
	 * The first widget whose variable name matches, or null. Used to resolve a binding by name --
	 * UMG's UWidgetTree::GetWidgetFromName, and the same name the compiler declares variables from.
	 */
	UFUNCTION(BlueprintPure, Category = "DreamGUI|WidgetTree")
	UDreamWidget* FindWidgetByVariableName(FName InVariableName) const;

	/** Snapshot of the first match per name, in lookup order. Rebuild after hierarchy or name edits. */
	void BuildVariableNameIndex(TMap<FName, TWeakObjectPtr<UDreamWidget>>& Out) const;

	/**
	 * The member-variable name a widget binds to.
	 *
	 * Widgets are named by DisplayName, not by object name -- object names are generated -- so this is
	 * the display name sanitized to an identifier. It lives here, in the runtime, on purpose: the
	 * compiler declares variables from it and the runtime resolves bindings with it, and the two
	 * agreeing is the whole contract. A second, subtly different copy on the editor side is exactly how
	 * a binding reports success and comes back null.
	 */
	static FName MakeWidgetVariableName(const UDreamWidget* InWidget);
	/** The same shared rule for animations: the compiler declares the property with this name and
	 * the runtime binds the instanced animation to it, so both must derive it the same way. */
	static FName MakeAnimationVariableName(const class UDreamWidgetAnimation* InAnimation);
	/** Alnum/underscore only, non-ASCII kept (CJK display names are common), never leading with a digit. */
	static FString SanitizeIdentifier(const FString& InRaw);
};
