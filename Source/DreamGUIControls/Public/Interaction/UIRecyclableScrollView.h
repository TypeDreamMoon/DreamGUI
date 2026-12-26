// Copyright 2019-Present LexLiu. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "UIScrollViewWithScrollbar.h"
#include "Layout/Margin.h"
#include "UIRecyclableScrollView.generated.h"


UINTERFACE(Blueprintable, MinimalAPI)
class UUIRecyclableScrollViewCell : public UInterface
{
	GENERATED_BODY()
};

class DREAMGUICONTROLS_API IUIRecyclableScrollViewCell
{
	GENERATED_BODY()
};


UINTERFACE(Blueprintable, MinimalAPI)
class UUIRecyclableScrollViewDataSource : public UInterface
{
	GENERATED_BODY()
};

class DREAMGUICONTROLS_API IUIRecyclableScrollViewDataSource
{
	GENERATED_BODY()
public:
	/**
	 * @return data item count
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		int GetItemCount();
	/**
	 * Init cell when it is created. Only called one time when the cell is created.
	 * @param	Component		ActorComponent which implement UIRecyclableScrollViewCell interface. Cast this component to your own type and do the init process.
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void InitOnCreate(UDreamUIBehaviour* Component);

	// Called before calling any "SetCell" function for all children
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void BeforeSetCell();
	/**
	 * @param	Component		ActorComponent which implement UIRecyclableScrollViewCell interface. Cast this component to your own type and set cell UI's data.
	 * @param	Index			Cell's data index.
	 */
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void SetCell(UDreamUIBehaviour* Component, int Index);
	// Called after calling "SetCell" function for all children
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void AfterSetCell();
};

USTRUCT(BlueprintType)
struct FUIRecyclableScrollViewCellContainer
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category = "DreamGUI")
		TObjectPtr<UDreamUIBehaviour> CellComponent = nullptr;
	UPROPERTY(EditAnywhere, Category = "DreamGUI")
		TObjectPtr<UDreamWidget> Widget = nullptr;
};

UENUM(BlueprintType)
enum class EUIRecyclableScrollViewCellTemplateType :uint8
{
	Actor, Prefab,
};

/**
 * RecyclableScrollView can reuse cell's ui element.
 * Assign your own DataSource object (IUIRecyclableScrollViewDataSource) and create recyclable scroll view on that data.
 */
UCLASS(ClassGroup = (DreamGUI), Blueprintable, meta = (BlueprintSpawnableComponent))
class DREAMGUICONTROLS_API UUIRecyclableScrollView : public UUIScrollViewWithScrollbar
{
	GENERATED_BODY()

protected:
	virtual void Awake() override;
	virtual void Start() override;
	virtual void Tick(float DeltaTime) override;
	virtual void OnDestroy() override;
	virtual void OnDimensionsChanged(bool PivotChanged, bool WidthChanged, bool HeightChanged) override;
	/** A callback that cleared or rebuilt the cells invalidates the pass that called it. */
	uint64 GetCellPoolGeneration() const { return CellPoolGeneration; }

#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
	virtual bool CanEditChange(const FProperty* InProperty)const override;
#endif
protected:
	/** Use a Actor which implement UIRecyclableScrollViewDataSource interface. */
	UPROPERTY(EditAnywhere, Category = "DreamGUI-RecyclableScrollView", meta = (AllowedClasses = "/Script/DreamGUIControls.UIRecyclableScrollViewDataSource", DisplayThumbnail = "false"))
		TObjectPtr<UObject> DataSource;
	UPROPERTY(EditAnywhere, Category = "DreamGUI-RecyclableScrollView")
		EUIRecyclableScrollViewCellTemplateType CellTemplateType = EUIRecyclableScrollViewCellTemplateType::Actor;
	/**
	 * CellTemplate must have a ActorComponent which implement UIRecyclableScrollViewCell interface.
	 * Only valid if CellTemplateType is Actor.
	 */
	UPROPERTY(EditAnywhere, Category = "DreamGUI-RecyclableScrollView")
		TObjectPtr<UDreamWidget> CellTemplate;
	/**
	 * CellTemplatePrefab's root actor must have a ActorComponent which implement UIRecyclableScrollViewCell interface.
	 * Only valid if CellTemplateType is Prefab.
	 */
	UPROPERTY(EditAnywhere, Category = "DreamGUI-RecyclableScrollView")
		TSubclassOf<class UDreamUserWidget> CellTemplateClass;
	/** When use horizontal scroll, this can set the row count in every cell. */
	UPROPERTY(EditAnywhere, Category = "DreamGUI-RecyclableScrollView", meta = (ClampMin = "1", EditCondition = "Horizontal"))
		uint16 Rows = 1;
	/** When use vertical scroll, this can set the column count in every cell. */
	UPROPERTY(EditAnywhere, Category = "DreamGUI-RecyclableScrollView", meta = (ClampMin = "1", EditCondition = "Vertical"))
		uint16 Columns = 1;
	/**
	 * Make the scrollview loop infinite.
	 * Only valid if Rows and Columns equals 1.
	 */
	UPROPERTY(EditAnywhere, Category = "DreamGUI-RecyclableScrollView")
		bool bInfiniteLoop = false;
	UPROPERTY(EditAnywhere, Category = "DreamGUI-RecyclableScrollView")
		FMargin Padding = FMargin(0);
	/** Space between cells */
	UPROPERTY(EditAnywhere, Category = "DreamGUI-RecyclableScrollView")
		FVector2D Space = FVector2D::ZeroVector;
public:
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		TScriptInterface<IUIRecyclableScrollViewDataSource> GetDataSource()const { return DataSource; }
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		int GetRows()const { return Rows; }
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		int GetColumns()const { return Columns; }
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		bool GetInfiniteLoop()const { return bInfiniteLoop; }
	/**
	 * Get all created cell object array. Note this just directly return cell list, which is not in user-friendly order (first one may not at the left-top position).
	 * Use "GetUserFriendlyCacheCellList" can get the cell list in good order.
	 */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		const TArray<FUIRecyclableScrollViewCellContainer>& GetCacheCellList()const { return CacheCellList; }
	/** Get all created cell object array, with user-friendly order (left-top is the first one, and right-bottom is last). */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void GetUserFriendlyCacheCellList(TArray<FUIRecyclableScrollViewCellContainer>& OutResult)const;
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		const FMargin& GetPadding()const { return Padding; }
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		const FVector2D& GetSpace()const { return Space; }
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		EUIRecyclableScrollViewCellTemplateType GetCellTemplateType()const { return CellTemplateType; }
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		UDreamWidget* GetCellTemplate()const { return CellTemplate; }
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		TSubclassOf<class UDreamUserWidget> GetCellTemplateClass()const { return CellTemplateClass; }

	/**
	 * Delete all created cell objects.
	 * Call "UpdateWithDataSource" to recreate cells.
	 */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void ClearAllCells();

	/** Set DataSource object, will automatically recreate cells. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void SetDataSource(TScriptInterface<IUIRecyclableScrollViewDataSource> InDataSource);
	/** Set horizontal row count, will automatically recreate cells if current is horizontal scroll. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void SetRows(int value);
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void SetInfiniteLoop(bool value);
	/** Set vertical column count, will automatically recreate cells if current is vertical scroll. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void SetColumns(int value);
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void SetPadding(const FMargin& value);
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void SetSpace(const FVector2D& value);
	/**
	 * CellTemplate must have a ActorComponent which implement UIRecyclableScrollViewCell interface.
	 * This function only set the parameter. If you want to refresh the display UI list, just call UpdateWithDataSource.
	 */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void SetCellTemplate(UDreamWidget* value);
	/**
	 * CellTemplatePrefab's root actor must have a ActorComponent which implement UIRecyclableScrollViewCell interface.
	 * This function only set the parameter. If you want to refresh the display UI list, just call UpdateWithDataSource.
	 */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void SetCellTemplateClass(TSubclassOf<class UDreamUserWidget> value);

	/** Recreate cell list. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void RecreateList() { InitializeOnDataSource(); }
	/** Update list cell's data, this will not change current layout, only set data. */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		void UpdateCellData();
	/**
	 * RecyclableScrollView will create a cache list to store cell object, use data-index to get the cell that represent the data.
	 * @param Index		data index
	 * @param OutResult			The cell object which represent the data. could be null if there is no cell represent the data (not in render range)
	 * @return true if have valid result, false otherwise
	 */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-RecyclableScrollView")
		bool GetCellItemByDataIndex(int Index, FUIRecyclableScrollViewCellContainer& OutResult)const;

	/**
	 * Try to scroll the scrollview so the cell item with InDataIndex can sit at center. Will clamp it in valid range.
	 * @param InDataIndex Cell data index.
	 * @param InEaseAnimation true-use tween animation to make smooth scroll, false-immediate set.
	 * @param InAnimationDuration Animation duration if InEaseAnimation = true.
	 */
	UFUNCTION(BlueprintCallable, Category = "DreamGUI-ScrollViewWithScrollbar")
		void ScrollToByDataIndex(int InDataIndex, bool InEaseAnimation = true, float InAnimationDuration = 0.5f);
private:
	UPROPERTY(VisibleAnywhere, Transient, Category = "DreamGUI-RecyclableScrollView", AdvancedDisplay)
		TArray<FUIRecyclableScrollViewCellContainer> CacheCellList;

	void InitializeOnDataSource();
	uint64 CellPoolGeneration = 0;
	bool IsCellPassCurrent(uint64 InGeneration);
	/** A callback destroyed an individual cell; rebuild the invalidated layout on the next update. */
	bool bCellPoolNeedsRebuild = false;
	EUIRecyclableScrollViewCellTemplateType WorkingCellTemplateType = EUIRecyclableScrollViewCellTemplateType::Actor;
	TWeakObjectPtr<UDreamWidget> WorkingCellTemplate = nullptr;//current using cell template, could be CellTemplate or CellTemplatePrefab's instance, tell by 'WorkingCellTemplateType'
	FVector2D WorkingCellTemplateSize = FVector2D::ZeroVector;
	FVector2D RangeArea = FVector2D::ZeroVector;//min max range point in parent location
	FDelegateHandle OnScrollEventDelegateHandle;
	void OnScrollCallback(FVector2D value);
	void SkipUnseenLines(const FVector2D& ContentPosition);
	virtual void ApplyContentPositionWithProgress()override;
	FVector2D PrevContentPosition = FVector2D::ZeroVector;
	int DataItemCount = 0;
	int MinCellIndexInCacheCellList = 0;
	int MaxCellIndexInCacheCellList = 0;
	double MinCellPosition = 0;//horizontal left cell position.y, or vertical top cell position.z
	int MinCellDataIndex = 0;//horizontal left-top cell data index, or vertical left-top cell data index.
	/**
	 * Set while InitializeOnDataSource puts the content back at its start. The cells have just been laid
	 * out from data index 0 and the recycling cursors say so, so there is nothing to recycle on the way
	 * there -- and recycling against that move would read the cell positions it is replacing.
	 */
	bool bResettingCells = false;
	/** Whether data indices wrap round: an infinite loop, which only a single row or column can be. */
	bool IsLooping()const;
	int GetValidCellDataIndex(int InMinCellDataIndex)const;
	void IncreaseMinMaxCellIndexInCacheCellList(int Count);
	void DecreaseMinMaxCellIndexInCacheCellList(int Count);
};
