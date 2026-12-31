// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MaterialShared.h"
#include "PixelFormat.h"
#include "RenderingThread.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

#include "Extensions/Effects/DreamBackgroundBlur.h"
#include "Extensions/DreamPostProcessRenderElement.h"
#include "Extensions/DreamPostProcessRenderElement_Text.h"
#include "Animation/DreamUIMaterialSlots.h"
#include "Core/DreamUIGeometry.h"
#include "Extensions/Effects/DreamBackgroundPixelate.h"
#include "Core/Components/DreamCanvas.h"
#include "Core/DreamGUISettings.h"
#include "Core/DreamUIDataTexture.h"
#include "Core/DreamUIManager.h"
#include "Core/Components/DreamRectBlock.h"
#include "Core/DreamUISettings.h"
#include "DreamUIRender/DreamUIMaterialProxy.h"
#include "DreamUIRender/DreamUIRenderStats.h"
#include "Engine/Texture2D.h"
#include "TextureResource.h"
#include "Extensions/Effects/DreamPixelSort.h"
#include "Core/Components/DreamTexture.h"
#include "Core/Components/DreamWidget.h"
#include "Extensions/DreamStaticMesh.h"
#include "Utils/DreamUIUtils.h"

#include "DreamPixelProbe.h"
#include "Lifecycle/DreamLifecycleFixtures.h"
#include "DreamGUIEngineCompat.h"

/*
 * What the render thread keeps drawing after the game thread has changed its mind, looked at in pixels.
 *
 * Each test builds a RenderTarget canvas in the editor's world -- the one world a level viewport renders,
 * so the canvas's view extension is asked to draw (see DreamRenderTargetPixelAutomationTests.cpp, which
 * this file follows) -- changes something, lets frames pass and reads the target back.
 *
 * The post-process samples at the end are the pictures the three effects make today, held as a handful
 * of pixels, so that moving their render proxies somewhere else can be checked against them.
 */
namespace DreamRenderStabilityTestLocal
{
	static constexpr int32 TargetExtent = 256;
	static constexpr uint8 ColorTolerance = 8;
	/** See DreamRenderTargetPixelAutomationTests.cpp: the canvas's worker thread and the scene render each trail the tick by a frame. */
	static constexpr int32 FramesToSettle = 3;

	static const FColor ClearColour = FColor(0, 0, 0, 255);
	static const FColor Red = FColor(255, 0, 0, 255);
	static const FColor Blue = FColor(0, 0, 255, 255);
	static const FColor Green = FColor(0, 255, 0, 255);

	/** A root canvas rendering to a TargetExtent-square target in the editor's world, and whatever a test puts under it. */
	class FStage
	{
	public:
		explicit FStage(FAutomationTestBase& InTest)
			: Test(InTest)
		{
			if (GEditor == nullptr || GEditor->GetEditorWorldContext().World() == nullptr)
			{
				Failure = TEXT("there is no editor world to render");
				return;
			}
			if (GEditor->GetAllViewportClients().Num() == 0)
			{
				Failure = TEXT("the editor has no viewport, so nothing ever renders its world");
				return;
			}
			World = GEditor->GetEditorWorldContext().World();

			UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient);
			Target->AddressX = TextureAddress::TA_Clamp;
			Target->AddressY = TextureAddress::TA_Clamp;
			Target->ClearColor = FLinearColor::Black;
			Target->InitCustomFormat(static_cast<uint32>(TargetExtent), static_cast<uint32>(TargetExtent), EPixelFormat::PF_B8G8R8A8, false);
			Target->UpdateResourceImmediate(true);
			TargetTexture.Reset(Target);

			UDreamWidget* Root = NewObject<UDreamWidget>(World, NAME_None, RF_Transient);
			Root->SetDisplayName(TEXT("DreamRenderStabilityRoot"));
			Root->SetWidth(static_cast<float>(TargetExtent));
			Root->SetHeight(static_cast<float>(TargetExtent));
			Root->OnRegister();
			RootWidget.Reset(Root);

			UDreamCanvas* Canvas = Root->AddComponent<UDreamCanvas>();
			if (Canvas == nullptr)
			{
				Failure = TEXT("the root widget would not take a canvas");
				return;
			}
			CanvasComponent.Reset(Canvas);
			Canvas->SetRenderMode(EDreamRenderMode::RenderTarget);
			Canvas->SetRenderTargetClearColor(ClearColour);
			Canvas->SetRenderTargetResolutionScale(1.0f);
			Canvas->SetRenderTargetSizeMode(EDreamCanvasRenderTargetSizeMode::CanvasFitToRenderTarget);
			Canvas->SetRenderTargetUpdateMode(EDreamCanvasRenderTargetUpdateMode::Always);
			Canvas->SetRenderTarget(Target);
		}

		~FStage()
		{
			TearDown();
		}

		FStage(const FStage&) = delete;
		FStage& operator=(const FStage&) = delete;

		bool IsUsable() const
		{
			return Failure.IsEmpty() && World != nullptr && IsValid(TargetTexture.Get()) && IsValid(RootWidget.Get()) && IsValid(CanvasComponent.Get());
		}
		const FString& GetFailure() const { return Failure; }
		FAutomationTestBase& GetTest() const { return Test; }
		UDreamCanvas* GetCanvas() const { return CanvasComponent.Get(); }
		UDreamWidget* GetRoot() const { return RootWidget.Get(); }

		/**
		 * A registered widget of InSize under InParent (the root by default), its centre at InPosition from
		 * the parent's centre, +Y up. Held by its parent and the manager, like any widget, and by nothing
		 * of the stage's: a test that destroys one must be able to see it collected.
		 */
		UDreamWidget* AddWidget(const TCHAR* InName, FVector2D InSize, FVector2D InPosition, UDreamWidget* InParent = nullptr)
		{
			UDreamWidget* Widget = NewObject<UDreamWidget>(World, NAME_None, RF_Transient);
			Widget->SetDisplayName(InName);
			Widget->SetWidth(static_cast<float>(InSize.X));
			Widget->SetHeight(static_cast<float>(InSize.Y));
			Widget->OnRegister();
			Widget->TrySetParent(InParent != nullptr ? InParent : RootWidget.Get(), false);
			Widget->SetAnchoredPosition(InPosition);
			return Widget;
		}

		/** A solid block: the default white texture, tinted. */
		UDreamWidget* AddBlock(const TCHAR* InName, FVector2D InSize, FVector2D InPosition, FColor InColour, UDreamWidget* InParent = nullptr)
		{
			UDreamWidget* Widget = AddWidget(InName, InSize, InPosition, InParent);
			if (UDreamTexture* Visual = Widget->CreateNewVisual<UDreamTexture>())
			{
				Visual->SetTexture(FDreamUIUtils::GetDefaultWhiteTexture());
				Visual->SetColor(InColour);
			}
			return Widget;
		}

		/** The pixel (0,0 at the top left) that shows InLocal, a point in InWidget's own plane: +Y right, +Z up from its pivot. */
		FIntPoint PixelOf(const UDreamWidget* InWidget, FVector2D InLocal) const
		{
			UDreamCanvas* Canvas = CanvasComponent.Get();
			if (!IsValid(Canvas) || !IsValid(InWidget))
			{
				return FIntPoint(-1, -1);
			}
			const FVector World3D = InWidget->GetWorldTransform().TransformPosition(FVector(0.0, InLocal.X, InLocal.Y));
			FVector2D CanvasPoint = FVector2D::ZeroVector;
			FVector2D ViewportPoint = FVector2D::ZeroVector;
			if (!Canvas->Project3DToScreen(World3D, CanvasPoint) || !Canvas->ConvertPositionFromCanvasToViewport(CanvasPoint, ViewportPoint))
			{
				return FIntPoint(-1, -1);
			}
			return ViewportPoint.IntPoint();
		}

		void RequestRedraw() const
		{
			if (GEditor != nullptr)
			{
				GEditor->RedrawAllViewports(false);
			}
		}

		bool ReadBack(TArray<FColor>& OutPixels, FIntPoint& OutSize) const
		{
			return FDreamPixelProbe::ReadBack(TargetTexture.Get(), OutPixels, OutSize);
		}

		UTextureRenderTarget2D* GetTarget() const { return TargetTexture.Get(); }

		/** A new target of the same size for the canvas; the stage lets go of the old one, which nothing else holds. */
		UTextureRenderTarget2D* ReplaceTarget()
		{
			UTextureRenderTarget2D* Target = NewObject<UTextureRenderTarget2D>(GetTransientPackage(), NAME_None, RF_Transient);
			Target->AddressX = TextureAddress::TA_Clamp;
			Target->AddressY = TextureAddress::TA_Clamp;
			Target->ClearColor = FLinearColor::Black;
			Target->InitCustomFormat(static_cast<uint32>(TargetExtent), static_cast<uint32>(TargetExtent), EPixelFormat::PF_B8G8R8A8, false);
			Target->UpdateResourceImmediate(true);
			if (UDreamCanvas* Canvas = CanvasComponent.Get())
			{
				Canvas->SetRenderTarget(Target);
			}
			TargetTexture.Reset(Target);
			return Target;
		}

		/** Idempotent; the destructor calls it too. */
		void TearDown()
		{
			if (bTornDown)
			{
				return;
			}
			bTornDown = true;
			if (UDreamWidget* Root = RootWidget.Get(); IsValid(Root))
			{
				Root->DestroyWidget();
			}
			CanvasComponent.Reset();
			RootWidget.Reset();
			TargetTexture.Reset();
			World = nullptr;
		}

	private:
		FAutomationTestBase& Test;
		FString Failure;
		UWorld* World = nullptr;
		TStrongObjectPtr<UTextureRenderTarget2D> TargetTexture;
		TStrongObjectPtr<UDreamWidget> RootWidget;
		TStrongObjectPtr<UDreamCanvas> CanvasComponent;
		bool bTornDown = false;
	};

	using FStageRef = TSharedRef<FStage>;

	FStageRef BeginStage(FAutomationTestBase& InTest)
	{
		FStageRef Stage = MakeShared<FStage>(InTest);
		if (!Stage->IsUsable())
		{
			InTest.AddError(FString::Printf(TEXT("The render-target stage did not come up: %s."), *Stage->GetFailure()));
		}
		return Stage;
	}

	/** Through a named local: a lambda's capture list carries commas, and the macro would cut its argument at the first. */
	void EnqueueStep(TFunction<bool()> InStep)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(InStep));
	}

	void EnqueueDo(TFunction<void()> InAction)
	{
		EnqueueStep([InAction]() { InAction(); return true; });
	}

	/** FramesToSettle frames, a redraw asked for on each; the last one yields so the next step sees it painted. */
	void EnqueueSettledFrames(const FStageRef& InStage, int32 InFrames = FramesToSettle)
	{
		TSharedRef<int32> Remaining = MakeShared<int32>(InFrames);
		EnqueueStep([InStage, Remaining]()
		{
			if (*Remaining <= 0)
			{
				return true;
			}
			InStage->RequestRedraw();
			--(*Remaining);
			return false;
		});
	}

	void EnqueueTearDown(const FStageRef& InStage)
	{
		EnqueueDo([InStage]() { InStage->TearDown(); });
	}

	/** The colour at InPixel, or none when the target cannot be read or the pixel is off it. */
	TOptional<FColor> ColourAt(const FStageRef& InStage, FIntPoint InPixel)
	{
		TArray<FColor> Pixels;
		FIntPoint Size = FIntPoint::ZeroValue;
		if (!InStage->ReadBack(Pixels, Size) || InPixel.X < 0 || InPixel.Y < 0 || InPixel.X >= Size.X || InPixel.Y >= Size.Y)
		{
			return {};
		}
		return Pixels[InPixel.Y * Size.X + InPixel.X];
	}

	void CheckPixel(const FStageRef& InStage, FIntPoint InPixel, FColor InExpected, const TCHAR* InWhat)
	{
		TArray<FColor> Pixels;
		FIntPoint Size = FIntPoint::ZeroValue;
		if (!InStage->ReadBack(Pixels, Size))
		{
			InStage->GetTest().AddError(FString::Printf(TEXT("%s: the render target could not be read back at all."), InWhat));
			return;
		}
		FDreamPixelProbe::ExpectColorAt(InStage->GetTest(), Pixels, Size, InPixel, InExpected, ColorTolerance, InWhat);
	}

	/**
	 * Frames, a redraw asked for on each, until InPixel no longer shows InColour or InTimeoutSeconds have
	 * passed since the first of them: for a draw that waits on shaders the engine compiles only once
	 * something asks to draw with them. The check after it says which of the two it was.
	 */
	void EnqueueFramesUntilPixelChanges(const FStageRef& InStage, FIntPoint InPixel, FColor InColour, double InTimeoutSeconds)
	{
		TSharedRef<double> Deadline = MakeShared<double>(0.0);
		EnqueueStep([InStage, InPixel, InColour, InTimeoutSeconds, Deadline]()
		{
			if (*Deadline == 0.0)
			{
				*Deadline = FPlatformTime::Seconds() + InTimeoutSeconds;
			}
			const TOptional<FColor> Now = ColourAt(InStage, InPixel);
			if ((Now.IsSet() && !FDreamPixelProbe::IsNear(Now.GetValue(), InColour, ColorTolerance)) || FPlatformTime::Seconds() > *Deadline)
			{
				return true;
			}
			InStage->RequestRedraw();
			return false;
		});
	}

	/**
	 * A static-mesh cache holding a 100x100 square in the widget plane, drawn from both sides, filled in
	 * directly: the mesh a cache is normally built from is an editor-only asset reference, and what the
	 * visual draws is only ever these arrays.
	 */
	UDreamUIStaticMeshCacheData* MakeSquareMesh()
	{
		UDreamUIStaticMeshCacheData* Cache = NewObject<UDreamUIStaticMeshCacheData>(GetTransientPackage(), NAME_None, RF_Transient);
		const UClass* Class = UDreamUIStaticMeshCacheData::StaticClass();
		FArrayProperty* VertexProperty = FindFProperty<FArrayProperty>(Class, TEXT("VertexData"));
		FArrayProperty* IndexProperty = FindFProperty<FArrayProperty>(Class, TEXT("IndexData"));
		FStructProperty* BoundsProperty = FindFProperty<FStructProperty>(Class, TEXT("MeshBounds"));
		if (VertexProperty == nullptr || IndexProperty == nullptr)
		{
			return nullptr;
		}
		const FColor White = FColor::White;
		TArray<FDreamUIStaticMeshVertex>& Vertices = *VertexProperty->ContainerPtrToValuePtr<TArray<FDreamUIStaticMeshVertex>>(Cache);
		Vertices = {
			FDreamUIStaticMeshVertex(FVector(0.0, -50.0, -50.0), FVector::RightVector, FVector::ForwardVector, White, FVector2D(0.0, 1.0), FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector),
			FDreamUIStaticMeshVertex(FVector(0.0, 50.0, -50.0), FVector::RightVector, FVector::ForwardVector, White, FVector2D(1.0, 1.0), FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector),
			FDreamUIStaticMeshVertex(FVector(0.0, -50.0, 50.0), FVector::RightVector, FVector::ForwardVector, White, FVector2D(0.0, 0.0), FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector),
			FDreamUIStaticMeshVertex(FVector(0.0, 50.0, 50.0), FVector::RightVector, FVector::ForwardVector, White, FVector2D(1.0, 0.0), FVector2D::ZeroVector, FVector2D::ZeroVector, FVector2D::ZeroVector),
		};
		TArray<uint32>& Indices = *IndexProperty->ContainerPtrToValuePtr<TArray<uint32>>(Cache);
		Indices = { 0, 1, 2, 1, 3, 2, 0, 2, 1, 1, 2, 3 };
		if (BoundsProperty != nullptr)
		{
			*BoundsProperty->ContainerPtrToValuePtr<FBox>(Cache) = FBox(FVector(0.0, -50.0, -50.0), FVector(0.0, 50.0, 50.0));
		}
		return Cache;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiStaticMeshCacheMaterialTest,
	"DreamGUI.RHI.AStaticMeshDrawsWithItsCacheMaterialBeforeAndAfterAnOverride",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiStaticMeshCacheMaterialTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	Stage->GetCanvas()->SetRenderTargetClearColor(Green);
	UDreamWidget* Widget = Stage->AddWidget(TEXT("CachedMesh"), FVector2D(100.0, 100.0), FVector2D::ZeroVector);
	UDreamStaticMesh* Mesh = Widget->CreateNewVisual<UDreamStaticMesh>();
	UDreamUIStaticMeshCacheData* Cache = MakeSquareMesh();
	FObjectProperty* Material = FindFProperty<FObjectProperty>(UDreamUIStaticMeshCacheData::StaticClass(), TEXT("Material"));
	UMaterialInterface* VertexColour = GEngine ? GEngine->VertexColorViewModeMaterial_ColorOnly : nullptr;
	if (!TestNotNull(TEXT("mesh"), Mesh) || !TestNotNull(TEXT("cache"), Cache)
		|| !TestNotNull(TEXT("cache material property"), Material) || !TestNotNull(TEXT("vertex colour material"), VertexColour)
		|| !TestNotNull(TEXT("vertex alpha material"), GEngine->VertexColorViewModeMaterial_AlphaAsColor.Get()))
	{
		Stage->TearDown();
		return false;
	}
	Material->SetObjectPropertyValue_InContainer(Cache, VertexColour);
	Mesh->SetMesh(Cache);
	Mesh->SetVertexColorType(EDreamStaticMeshVertexColorType::ReplaceByUIColor);
	Mesh->SetColor(Red);
	const FIntPoint Centre = Stage->PixelOf(Widget, FVector2D::ZeroVector);
	EnqueueSettledFrames(Stage);
	EnqueueFramesUntilPixelChanges(Stage, Centre, Green, 120.0);
	EnqueueSettledFrames(Stage);
	// Leave the vertex data untouched. The same opaque red vertices draw white with the alpha-only material.
	EnqueueDo([Stage, Centre, Mesh]()
	{
		CheckPixel(Stage, Centre, Red, TEXT("the cache material draws without a replacement"));
		Mesh->SetReplaceMaterial(GEngine->VertexColorViewModeMaterial_AlphaAsColor);
	});
	EnqueueSettledFrames(Stage);
	EnqueueFramesUntilPixelChanges(Stage, Centre, Green, 120.0);
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre, Mesh]()
	{
		CheckPixel(Stage, Centre, FColor::White, TEXT("the replacement draws the vertex alpha"));
		Mesh->SetReplaceMaterial(nullptr);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre]()
	{
		CheckPixel(Stage, Centre, Red, TEXT("clearing the replacement draws the cache material again"));
	});
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiStaticMeshColourRefreshTest,
	"DreamGUI.RHI.AStaticMeshRefreshesItsColourWithoutAnotherMeshOrMaterial",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiStaticMeshColourRefreshTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	Stage->GetCanvas()->SetRenderTargetClearColor(Green);
	UDreamWidget* Widget = Stage->AddWidget(TEXT("TintedMesh"), FVector2D(100.0, 100.0), FVector2D::ZeroVector);
	UDreamStaticMesh* Mesh = Widget->CreateNewVisual<UDreamStaticMesh>();
	UDreamUIStaticMeshCacheData* Cache = MakeSquareMesh();
	UMaterialInterface* Material = GEngine ? GEngine->VertexColorViewModeMaterial_ColorOnly : nullptr;
	if (!TestNotNull(TEXT("mesh"), Mesh) || !TestNotNull(TEXT("cache"), Cache) || !TestNotNull(TEXT("vertex colour material"), Material))
	{
		Stage->TearDown();
		return false;
	}
	Mesh->SetMesh(Cache);
	Mesh->SetReplaceMaterial(Material);
	Mesh->SetVertexColorType(EDreamStaticMeshVertexColorType::ReplaceByUIColor);
	Mesh->SetColor(Red);
	const FIntPoint Centre = Stage->PixelOf(Widget, FVector2D::ZeroVector);
	EnqueueSettledFrames(Stage);
	EnqueueFramesUntilPixelChanges(Stage, Centre, Green, 120.0);
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre, Mesh]()
	{
		CheckPixel(Stage, Centre, Red, TEXT("initial tint"));
		DreamUIRenderStats::TakeSnapshot(/*bInReset*/ true);
		Mesh->SetColor(Blue);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage, Centre, Mesh]()
	{
		using DreamUIRenderStats::ECounter;
		const auto Counted = DreamUIRenderStats::TakeSnapshot(/*bInReset*/ true);
		TestEqual(TEXT("one vertex update"), Counted.Counters[static_cast<int32>(ECounter::SectionPatches)], int64(1));
		TestEqual(TEXT("no whole section upload"), Counted.Counters[static_cast<int32>(ECounter::SectionUploads)], int64(0));
		TestEqual(TEXT("no canvas rebatch"), Counted.Counters[static_cast<int32>(ECounter::DrawCallRebuilds)], int64(0));
		CheckPixel(Stage, Centre, Blue, TEXT("a colour change alone reaches the GPU"));
		Mesh->SetVertexColorType(EDreamStaticMeshVertexColorType::NotAffectByUIColor);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre, Mesh]()
	{
		CheckPixel(Stage, Centre, FColor::White, TEXT("the source vertex colour is restored"));
		Mesh->SetVertexColorType(EDreamStaticMeshVertexColorType::MultiplyWithUIColor);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre, Mesh]()
	{
		CheckPixel(Stage, Centre, Blue, TEXT("the mesh multiplies its original colour by the current tint"));
		Mesh->SetVertexColorType(EDreamStaticMeshVertexColorType::NotAffectByUIColor);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre, Mesh]()
	{
		CheckPixel(Stage, Centre, FColor::White, TEXT("the mesh returns to the cache colour"));
		DreamUIRenderStats::TakeSnapshot(/*bInReset*/ true);
		Mesh->SetColor(Red);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage, Centre, Mesh]()
	{
		using DreamUIRenderStats::ECounter;
		const auto Counted = DreamUIRenderStats::TakeSnapshot(/*bInReset*/ true);
		TestEqual(TEXT("an ignored tint sends no vertices"), Counted.Counters[static_cast<int32>(ECounter::SectionPatches)], int64(0));
		CheckPixel(Stage, Centre, FColor::White, TEXT("the cache colour ignores the new tint"));
		Stage->GetCanvas()->SetRenderTargetUpdateMode(EDreamCanvasRenderTargetUpdateMode::Automatic);
		Mesh->SetVertexColorType(EDreamStaticMeshVertexColorType::ReplaceByUIColor);
	});
	// Let both frames of the mode change drain before waking the target with just a tint.
	EnqueueSettledFrames(Stage, 5);
	EnqueueDo([Stage, Centre, Mesh]()
	{
		CheckPixel(Stage, Centre, Red, TEXT("switching back applies the current tint"));
		Mesh->SetColor(Blue);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre]()
	{
		CheckPixel(Stage, Centre, Blue, TEXT("a tint wakes an idle automatic target"));
	});
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiHiddenStaticMeshStopsDrawingTest,
	"DreamGUI.RHI.AStaticMeshThatIsHiddenStopsDrawingAndStaysGoneOnceDestroyed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiHiddenStaticMeshStopsDrawingTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	// A static mesh draws through a section of its own, which the canvas pools with the others when it
	// stops being drawn. The pooled section's proxy used to stay enabled on the render thread -- with the
	// visual's material -- so a hidden mesh went on drawing, and a destroyed one drew through a material
	// that had been collected.
	//
	// A mesh section takes its material as it is, without the textures and parameters a canvas gives its
	// own draw calls, so the UI materials draw nothing useful there. The material here is the engine's
	// unlit vertex-colour one, made into an instance the visual owns: it is collected with the visual,
	// which is what a destroyed mesh's section used to go on drawing through. It is drawn by its own
	// shaders, not the built-in ones every other visual here uses. The renderer skips a section whose
	// shaders are not ready, and the engine compiles these only once something asks to draw with them, so
	// the test waits -- a bounded while -- for the mesh to show before looking.
	//
	// Cleared to green, which nothing here draws, so that "drawn" is simply "covers the clear colour".
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	Stage->GetCanvas()->SetRenderTargetClearColor(Green);
	UDreamWidget* MeshWidget = Stage->AddWidget(TEXT("Mesh"), FVector2D(100.0, 100.0), FVector2D::ZeroVector);
	UDreamStaticMesh* Mesh = MeshWidget->CreateNewVisual<UDreamStaticMesh>();
	UDreamUIStaticMeshCacheData* Cache = MakeSquareMesh();
	if (!TestNotNull(TEXT("a static mesh visual"), Mesh) || !TestNotNull(TEXT("with a square to draw"), Cache))
	{
		Stage->TearDown();
		return false;
	}
	const TStrongObjectPtr<UDreamUIStaticMeshCacheData> KeepCache(Cache);
	Mesh->SetMesh(Cache);
	Mesh->SetVertexColorType(EDreamStaticMeshVertexColorType::ReplaceByUIColor);
	Mesh->SetColor(Red);
	Mesh->SetReplaceMaterial(GEngine != nullptr ? GEngine->VertexColorViewModeMaterial_ColorOnly : nullptr);
	if (!TestNotNull(TEXT("an instance of the engine's unlit vertex-colour material"), Mesh->GetOrCreateDynamicMaterialInstance()))
	{
		Stage->TearDown();
		return false;
	}
	const FIntPoint Centre = Stage->PixelOf(MeshWidget, FVector2D::ZeroVector);

	EnqueueSettledFrames(Stage);
	EnqueueFramesUntilPixelChanges(Stage, Centre, Green, 120.0);
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage, Centre]()
	{
		const TOptional<FColor> Shown = ColourAt(Stage, Centre);
		if (TestTrue(TEXT("the target reads back where the static mesh is"), Shown.IsSet()))
		{
			TestFalse(FString::Printf(TEXT("the static mesh, while it is shown, covers the clear colour (it drew %s)"), *FDreamPixelProbe::Describe(Shown.GetValue())),
				FDreamPixelProbe::IsNear(Shown.GetValue(), Green, ColorTolerance));
		}
	});
	EnqueueDo([MeshWidget]() { MeshWidget->SetWidgetActive(false); });
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre]()
	{
		CheckPixel(Stage, Centre, Green, TEXT("where the static mesh was, once it is hidden"));
	});
	const TWeakObjectPtr<UDreamWidget> WeakMeshWidget(MeshWidget);
	EnqueueDo([WeakMeshWidget]()
	{
		if (UDreamWidget* Widget = WeakMeshWidget.Get())
		{
			Widget->DestroyWidget();
		}
		FlushRenderingCommands();
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, /*bPerformFullPurge*/ true);
		FlushRenderingCommands();
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre]()
	{
		CheckPixel(Stage, Centre, Green, TEXT("where the static mesh was, once it is destroyed and collected"));
	});
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiChildCanvasSwitchedWithParentTest,
	"DreamGUI.RHI.AChildCanvasSwitchedBackAndForthInTheFrameItsParentRebuildsKeepsDrawing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiChildCanvasSwitchedWithParentTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	// A parent canvas and a child canvas rebuilding their render state in the same frame: the child's
	// mesh hands its sections to the parent's proxy through a render command, and when those updates ran
	// on worker threads the command could reach a parent proxy that had been deleted. Switched back and
	// forth several times, each switch in the frame the parent rebuilds; the picture has to come out
	// whole at the end.
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	UDreamWidget* Left = Stage->AddBlock(TEXT("Left"), FVector2D(60.0, 60.0), FVector2D(-60.0, 0.0), Blue);
	UDreamWidget* Panel = Stage->AddWidget(TEXT("ChildCanvasPanel"), FVector2D(100.0, 100.0), FVector2D(60.0, 0.0));
	UDreamCanvas* ChildCanvas = Panel->AddComponent<UDreamCanvas>();
	UDreamWidget* Right = Stage->AddBlock(TEXT("Right"), FVector2D(60.0, 60.0), FVector2D::ZeroVector, Red, Panel);
	if (!TestNotNull(TEXT("a child canvas"), ChildCanvas))
	{
		Stage->TearDown();
		return false;
	}
	const FIntPoint LeftCentre = Stage->PixelOf(Left, FVector2D::ZeroVector);
	const FIntPoint RightCentre = Stage->PixelOf(Right, FVector2D::ZeroVector);

	EnqueueSettledFrames(Stage);
	for (int32 Switch = 0; Switch < 6; ++Switch)
	{
		EnqueueDo([Stage, ChildCanvas, Switch]()
		{
			ChildCanvas->SetOverrideSorting(Switch % 2 == 0);
			ChildCanvas->SetSortOrder(Switch);
			Stage->GetCanvas()->MarkCanvasUpdate(true);
		});
		EnqueueSettledFrames(Stage, 1);
	}
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, LeftCentre, RightCentre]()
	{
		CheckPixel(Stage, LeftCentre, Blue, TEXT("the block drawn by the parent canvas"));
		CheckPixel(Stage, RightCentre, Red, TEXT("the block drawn by the child canvas"));
	});
	EnqueueTearDown(Stage);
	return true;
}

namespace DreamRenderStabilityTestLocal
{
	/** The target split down the middle: red on the left, blue on the right. */
	void AddSplitBackground(const FStageRef& InStage)
	{
		InStage->AddBlock(TEXT("LeftHalf"), FVector2D(TargetExtent / 2.0, TargetExtent), FVector2D(-TargetExtent / 4.0, 0.0), Red);
		InStage->AddBlock(TEXT("RightHalf"), FVector2D(TargetExtent / 2.0, TargetExtent), FVector2D(TargetExtent / 4.0, 0.0), Blue);
	}

	/** Neither pure red nor pure blue: some of each, the way a pixel that averages across the split is. */
	bool IsAMixOfBoth(const FColor& InColour)
	{
		return InColour.R > 24 && InColour.B > 24;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiPixelateSampleTest,
	"DreamGUI.RHI.PixelateAtFullStrengthTurnsItsWholeRectOneColourAndLeavesTheRestAlone",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiPixelateSampleTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	// At full strength a pixelate cell is as wide as its rect, so the rect straddling the split becomes one
	// colour -- the cell's average, half red and half blue, taken in linear space (so each channel reads
	// about 187, not 128) -- and nothing outside the rect changes.
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	AddSplitBackground(Stage);
	UDreamWidget* Effect = Stage->AddWidget(TEXT("Pixelate"), FVector2D(128.0, 128.0), FVector2D::ZeroVector);
	UDreamBackgroundPixelate* Pixelate = Effect->CreateNewVisual<UDreamBackgroundPixelate>();
	if (!TestNotNull(TEXT("a pixelate visual"), Pixelate))
	{
		Stage->TearDown();
		return false;
	}
	Pixelate->SetPixelateStrength(100.0f);
	const FIntPoint InsideLeft = Stage->PixelOf(Effect, FVector2D(-40.0, 0.0));
	const FIntPoint InsideRight = Stage->PixelOf(Effect, FVector2D(40.0, 0.0));
	const FIntPoint OutsideLeft = Stage->PixelOf(Effect, FVector2D(-100.0, 0.0));
	const FIntPoint OutsideRight = Stage->PixelOf(Effect, FVector2D(100.0, 0.0));

	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage, InsideLeft, InsideRight, OutsideLeft, OutsideRight]()
	{
		const TOptional<FColor> Left = ColourAt(Stage, InsideLeft);
		const TOptional<FColor> Right = ColourAt(Stage, InsideRight);
		if (TestTrue(TEXT("the target reads back inside the rect"), Left.IsSet() && Right.IsSet()))
		{
			TestTrue(FString::Printf(TEXT("the rect is one cell of one colour across the split (left %s, right %s)"),
				*FDreamPixelProbe::Describe(Left.GetValue()), *FDreamPixelProbe::Describe(Right.GetValue())),
				FDreamPixelProbe::IsNear(Left.GetValue(), Right.GetValue(), ColorTolerance));
			TestTrue(FString::Printf(TEXT("and that colour is the two it covers in equal parts (%s)"), *FDreamPixelProbe::Describe(Left.GetValue())),
				IsAMixOfBoth(Left.GetValue()) && FMath::Abs(static_cast<int32>(Left.GetValue().R) - static_cast<int32>(Left.GetValue().B)) <= ColorTolerance);
		}
		CheckPixel(Stage, OutsideLeft, Red, TEXT("the red half, outside the pixelated rect"));
		CheckPixel(Stage, OutsideRight, Blue, TEXT("the blue half, outside the pixelated rect"));
	});
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiSwitchPostProcessOutputTest,
	"DreamGUI.RHI.SwitchPostProcessOutputWithoutMovingTheSource",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiSwitchPostProcessOutputTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	UDreamWidget* Left = Stage->AddBlock(TEXT("Backdrop"), FVector2D(128, 256), FVector2D(-64, 0), Red);
	Stage->AddBlock(TEXT("RightHalf"), FVector2D(128, 256), FVector2D(64, 0), Blue);
	const FVector2D Size(64, 64);
	UDreamWidget* Source = Stage->AddWidget(TEXT("SourceBlur"), Size, FVector2D(-64, 0));
	UDreamWidget* Preview = Stage->AddWidget(TEXT("CopyPreview"), Size, FVector2D(64, 0));
	UDreamBackgroundBlur* Blur = Source->CreateNewVisual<UDreamBackgroundBlur>();
	UDreamPostProcessRenderElement* Copy = Preview->CreateNewVisual<UDreamPostProcessRenderElement>();
	FWeakObjectProperty* Link = FindFProperty<FWeakObjectProperty>(UDreamPostProcessRenderElement::StaticClass(), TEXT("PostProcess"));
	if (!TestNotNull(TEXT("a source blur"), Blur) || !TestNotNull(TEXT("a preview"), Copy) || !TestNotNull(TEXT("the source property"), Link))
	{
		Stage->TearDown();
		return false;
	}
	Link->SetObjectPropertyValue_InContainer(Copy, Blur);
	Blur->SetBlurStrength(5.0f);
	const FIntPoint Centre = Stage->PixelOf(Preview, FVector2D::ZeroVector);

	// Let both visuals settle before switching. No size, transform or material changes to wake them up.
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage, Centre, Blur]()
	{
		CheckPixel(Stage, Centre, Blue, TEXT("the screen effect has no copy"));
		TestNull(TEXT("screen mode has no target"), Blur->GetOutputRenderTarget());
		Blur->SetRenderType(EDreamBackgroundBlurRenderType::RenderTarget);
		TestNotNull(TEXT("the switch publishes its target immediately"), Blur->GetOutputRenderTarget());
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre, Blur]()
	{
		CheckPixel(Stage, Centre, Red, TEXT("the preview displays the captured left half"));
		Blur->SetUseFullSize(true);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Copy, Blur, Left]()
	{
		TestNull(TEXT("full size stops capturing"), Blur->GetOutputRenderTarget());
		TestTrue(TEXT("full size removes the old preview quad"), Copy->GetGeometry()->Vertices.IsEmpty());
		// A stale texture would still show red even if the preview quad came back.
		Left->GetVisual()->SetColor(Green);
		Blur->SetUseFullSize(false);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre, Blur]()
	{
		CheckPixel(Stage, Centre, Green, TEXT("returning to the widget rect captures the new colour"));
		Blur->SetRenderType(EDreamBackgroundBlurRenderType::Screen);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre, Blur]()
	{
		CheckPixel(Stage, Centre, Blue, TEXT("switching to screen drops the old copy"));
		Blur->SetRenderType(EDreamBackgroundBlurRenderType::RenderTarget);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre]() { CheckPixel(Stage, Centre, Green, TEXT("the same preview works again")); });
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiPostProcessTextOutputTest,
	"DreamGUI.RHI.PostProcessTextReleasesTheCaptureWhenTheSourceReturnsToScreen",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiPostProcessTextOutputTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	UDreamWidget* Source = Stage->AddWidget(TEXT("Blur"), FVector2D(64, 64), FVector2D(-64, 0));
	UDreamWidget* Label = Stage->AddWidget(TEXT("Label"), FVector2D(100, 64), FVector2D(64, 0));
	auto* Blur = Source->CreateNewVisual<UDreamBackgroundBlur>();
	auto* Text = Label->CreateNewVisual<UDreamPostProcessRenderElement_Text>();
	auto* Link = FindFProperty<FWeakObjectProperty>(UDreamPostProcessRenderElement_Text::StaticClass(), TEXT("PostProcess"));
	UMaterialInterface* Material = Stage->GetCanvas()->GetDefaultMaterial();
	if (!TestNotNull(TEXT("the blur"), Blur) || !TestNotNull(TEXT("the text"), Text)
		|| !TestNotNull(TEXT("the source property"), Link) || !TestNotNull(TEXT("the material"), Material))
	{
		Stage->TearDown();
		return false;
	}
	Link->SetObjectPropertyValue_InContainer(Text, Blur);
	Text->SetText(FText::FromString(TEXT("UI")));
	Text->SetOverrideMaterial(Material);
	Blur->SetRenderType(EDreamBackgroundBlurRenderType::RenderTarget);
	auto* Animated = Cast<UMaterialInstanceDynamic>(FDreamUIMaterialSlots::GetMaterial(Text, TEXT("OverrideMaterial")));
	if (!TestNotNull(TEXT("the slot exposes the text's private MID"), Animated))
	{
		Stage->TearDown();
		return false;
	}
	Animated->SetScalarParameterValue(TEXT("SlotGlow"), 0.75f);
	const auto CheckBinding = [this, Text, Animated](UTexture* Expected)
	{
		auto* Instance = Cast<UMaterialInstanceDynamic>(Text->GetGeometry()->Material.Get());
		if (TestNotNull(TEXT("the text's private material"), Instance))
		{
			TestEqual(TEXT("the slot and renderer use the same instance"), Instance, Animated);
			TestEqual(TEXT("refresh preserves the animated parameter"), Instance->K2_GetScalarParameterValue(TEXT("SlotGlow")), 0.75f);
			TestEqual(TEXT("the material samples only the active capture"),
				Instance->K2_GetTextureParameterValue(TEXT("DreamUI_PostProcessTexture")), Expected);
		}
	};
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Blur, CheckBinding]()
	{
		TestNotNull(TEXT("an initial output"), Blur->GetOutputRenderTarget());
		CheckBinding(Blur->GetOutputRenderTarget());
		Blur->SetRenderType(EDreamBackgroundBlurRenderType::Screen);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([Blur, CheckBinding]()
	{
		CheckBinding(nullptr);
		Blur->SetRenderType(EDreamBackgroundBlurRenderType::RenderTarget);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Blur, CheckBinding]()
	{
		TestNotNull(TEXT("the output is available again"), Blur->GetOutputRenderTarget());
		CheckBinding(Blur->GetOutputRenderTarget());
	});
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiBlurSampleTest,
	"DreamGUI.RHI.BlurMixesTheColoursAcrossAnEdgeInsideItsRectAndLeavesTheRestAlone",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiBlurSampleTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	AddSplitBackground(Stage);
	UDreamWidget* Effect = Stage->AddWidget(TEXT("Blur"), FVector2D(128.0, 128.0), FVector2D::ZeroVector);
	UDreamBackgroundBlur* Blur = Effect->CreateNewVisual<UDreamBackgroundBlur>();
	if (!TestNotNull(TEXT("a blur visual"), Blur))
	{
		Stage->TearDown();
		return false;
	}
	Blur->SetBlurStrength(100.0f);
	const FIntPoint OnTheEdge = Stage->PixelOf(Effect, FVector2D::ZeroVector);
	const FIntPoint OutsideLeft = Stage->PixelOf(Effect, FVector2D(-100.0, 0.0));
	const FIntPoint OutsideRight = Stage->PixelOf(Effect, FVector2D(100.0, 0.0));

	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage, OnTheEdge, OutsideLeft, OutsideRight]()
	{
		const TOptional<FColor> Edge = ColourAt(Stage, OnTheEdge);
		if (TestTrue(TEXT("the target reads back on the edge"), Edge.IsSet()))
		{
			TestTrue(FString::Printf(TEXT("on the edge, inside the rect, the blur mixes red and blue (%s)"), *FDreamPixelProbe::Describe(Edge.GetValue())),
				IsAMixOfBoth(Edge.GetValue()));
		}
		CheckPixel(Stage, OutsideLeft, Red, TEXT("the red half, outside the blurred rect"));
		CheckPixel(Stage, OutsideRight, Blue, TEXT("the blue half, outside the blurred rect"));
	});
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiPixelSortSampleTest,
	"DreamGUI.RHI.PixelSortAlongTheSplitKeepsItsColoursInsideItsRectAndLeavesTheRestAlone",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiPixelSortSampleTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	// Sorting only reorders pixels along a run: every pixel inside the rect is still one of the colours
	// the rect covered, and every pixel outside it is untouched. Sorted vertically, down columns that are
	// each one colour, the picture does not change at all.
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	AddSplitBackground(Stage);
	UDreamWidget* Effect = Stage->AddWidget(TEXT("PixelSort"), FVector2D(128.0, 128.0), FVector2D::ZeroVector);
	UDreamPixelSort* Sort = Effect->CreateNewVisual<UDreamPixelSort>();
	if (!TestNotNull(TEXT("a pixel sort visual"), Sort))
	{
		Stage->TearDown();
		return false;
	}
	Sort->SetSortAxis(EDreamPixelSortAxis::Vertical);
	Sort->SetThresholdMin(0.0f);
	Sort->SetThresholdMax(1.0f);
	Sort->SetSortStrength(1.0f);
	const FIntPoint InsideLeft = Stage->PixelOf(Effect, FVector2D(-40.0, 30.0));
	const FIntPoint InsideRight = Stage->PixelOf(Effect, FVector2D(40.0, -30.0));
	const FIntPoint OutsideLeft = Stage->PixelOf(Effect, FVector2D(-100.0, 0.0));
	const FIntPoint OutsideRight = Stage->PixelOf(Effect, FVector2D(100.0, 0.0));

	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, InsideLeft, InsideRight, OutsideLeft, OutsideRight]()
	{
		CheckPixel(Stage, InsideLeft, Red, TEXT("a red column, sorted, inside the rect"));
		CheckPixel(Stage, InsideRight, Blue, TEXT("a blue column, sorted, inside the rect"));
		CheckPixel(Stage, OutsideLeft, Red, TEXT("the red half, outside the sorted rect"));
		CheckPixel(Stage, OutsideRight, Blue, TEXT("the blue half, outside the sorted rect"));
	});
	EnqueueTearDown(Stage);
	return true;
}

namespace DreamRenderStabilityTestLocal
{
	/** A 4x4 texture of one colour, filtered nearest. */
	UTexture2D* MakeSolidTexture(FColor InColour)
	{
		UTexture2D* Texture = UTexture2D::CreateTransient(4, 4, PF_B8G8R8A8);
		if (Texture == nullptr || Texture->GetPlatformData() == nullptr || Texture->GetPlatformData()->Mips.Num() == 0)
		{
			return nullptr;
		}
		Texture->Filter = TF_Nearest;
		Texture->SRGB = true;
		FTexture2DMipMap& Mip = Texture->GetPlatformData()->Mips[0];
		FColor* Pixels = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
		for (int32 Index = 0; Index < 16; ++Index)
		{
			Pixels[Index] = InColour;
		}
		Mip.BulkData.Unlock();
		Texture->UpdateResource();
		return Texture;
	}

	/** Every pixel of InTexture made InColour, and its resource rebuilt -- the old one is deleted on the render thread. */
	void RepaintAndRebuild(UTexture2D* InTexture, FColor InColour)
	{
		FTexture2DMipMap& Mip = InTexture->GetPlatformData()->Mips[0];
		FColor* Pixels = static_cast<FColor*>(Mip.BulkData.Lock(LOCK_READ_WRITE));
		for (int32 Index = 0; Index < 16; ++Index)
		{
			Pixels[Index] = InColour;
		}
		Mip.BulkData.Unlock();
		InTexture->UpdateResource();
	}

	/** The built-in shader for plain widgets, whatever the project says, put back when this goes. */
	struct FBuiltInShaderScope
	{
		bool bSaved = true;
		FBuiltInShaderScope()
		{
			bSaved = GetMutableDefault<UDreamUISettings>()->bUseBuiltInUIShader;
			GetMutableDefault<UDreamUISettings>()->bUseBuiltInUIShader = true;
		}
		~FBuiltInShaderScope()
		{
			GetMutableDefault<UDreamUISettings>()->bUseBuiltInUIShader = bSaved;
		}
	};

	void CollectEverything()
	{
		FlushRenderingCommands();
		CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS, /*bPerformFullPurge*/ true);
		FlushRenderingCommands();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiTextureRebuiltUnderASuspendedCanvasTest,
	"DreamGUI.RHI.ATextureRebuiltUnderACanvasThatRebuildsNothingDrawsItsNewPixels",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiTextureRebuiltUnderASuspendedCanvasTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	// A texture drawn by the built-in shader has its resource rebuilt -- repainted and UpdateResource'd, as an atlas
	// repack or a reimport does -- under a canvas that rebuilds none of its draw calls, the way one inside an
	// invalidation box does. The draw used to keep the texture's old resource and read it from freed memory; it binds
	// the texture's reference now, which the rebuild points at the new pixels.
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	const TSharedRef<FBuiltInShaderScope> BuiltIn = MakeShared<FBuiltInShaderScope>();
	UTexture2D* Texture = MakeSolidTexture(Red);
	if (!TestNotNull(TEXT("a texture to draw"), Texture))
	{
		Stage->TearDown();
		return false;
	}
	const TSharedRef<TStrongObjectPtr<UTexture2D>> KeepTexture = MakeShared<TStrongObjectPtr<UTexture2D>>(Texture);
	UDreamWidget* Block = Stage->AddWidget(TEXT("Textured"), FVector2D(100.0, 100.0), FVector2D::ZeroVector);
	if (UDreamTexture* Visual = Block->CreateNewVisual<UDreamTexture>())
	{
		Visual->SetTexture(Texture);
		Visual->SetColor(FColor::White);
	}
	const FIntPoint Centre = Stage->PixelOf(Block, FVector2D::ZeroVector);

	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre]()
	{
		CheckPixel(Stage, Centre, Red, TEXT("the block, drawn with its texture"));
	});
	EnqueueDo([Stage, KeepTexture]()
	{
		Stage->GetCanvas()->SetDrawCallRebuildSuspended(true);
		RepaintAndRebuild(KeepTexture->Get(), Green);
		CollectEverything();
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre]()
	{
		CheckPixel(Stage, Centre, Green, TEXT("the block, once its texture was rebuilt under a canvas that rebuilt nothing"));
		Stage->GetCanvas()->SetDrawCallRebuildSuspended(false);
	});
	EnqueueDo([BuiltIn, KeepTexture]() { KeepTexture->Reset(); });
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiPaintRowsGrowUnderARetainedBatchTest,
	"DreamGUI.RHI.ARetainedBatchReadsGradientRowsBeyondTheOldPaintTexture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiPaintRowsGrowUnderARetainedBatchTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	const TSharedRef<FBuiltInShaderScope> BuiltIn = MakeShared<FBuiltInShaderScope>();
	UDreamWidget* Panel = Stage->AddWidget(TEXT("Paint"), FVector2D(100, 100), FVector2D::ZeroVector);
	UDreamRectBlock* Block = Panel->CreateNewVisual<UDreamRectBlock>();
	UDreamUIManagerWorldSubsystem* Manager = UDreamUIManagerWorldSubsystem::GetInstance(Panel->GetWorld());
	UDreamUIDataTexture* Texture = Manager ? Cast<UDreamUIDataTexture>(Manager->GetPaintRowsTexture()) : nullptr;
	FDreamGradient Before, After;
	if (!TestNotNull(TEXT("a rectangle"), Block) || !TestNotNull(TEXT("the world's paint rows"), Texture)
		|| !TestTrue(TEXT("the first gradient"), FDreamGradient::ParseCss(TEXT("linear-gradient(to bottom, #FF0000, #FF0000)"), Before))
		|| !TestTrue(TEXT("the replacement gradient"), FDreamGradient::ParseCss(TEXT("linear-gradient(to bottom, #00FF00, #00FF00)"), After)))
	{
		Stage->TearDown();
		return false;
	}
	Block->SetBodyColor(Blue);
	Block->SetBodyGradient(Before);
	Block->SetEnableBodyGradient(true);
	const FIntPoint Centre = Stage->PixelOf(Panel, FVector2D::ZeroVector);
	const TSharedRef<TArray<int32>> Reserved = MakeShared<TArray<int32>>();
	const int32 OldHeight = Texture->GetHeight();
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage, Centre, Manager, Texture, OldHeight, Reserved, Block, After]()
	{
		CheckPixel(Stage, Centre, Red, TEXT("before the paint rows grow"));
		Stage->GetCanvas()->SetDrawCallRebuildSuspended(true);
		// Hold the old rows so the new colour cannot be sampled from the old allocation, even by accident.
		while (Texture->GetHeight() == OldHeight && Reserved->Num() < OldHeight)
		{
			const int32 Row = Manager->AcquirePaintTextRow();
			if (Row == INDEX_NONE)
			{
				break;
			}
			Reserved->Add(Row);
		}
		TestTrue(TEXT("the paint allocation grew"), Texture->GetHeight() > OldHeight);
		Block->SetBodyGradient(After);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage, BuiltIn, Centre, Manager, Reserved, Block, OldHeight]()
	{
		TestTrue(TEXT("the replacement uses a row absent from the old texture"), Block->GetBodyGradientRow() >= OldHeight);
		CheckPixel(Stage, Centre, Green, TEXT("the retained batch binds the taller paint texture"));
		for (int32 Row : *Reserved)
		{
			Manager->ReleasePaintTextRow(Row);
		}
		Stage->GetCanvas()->SetDrawCallRebuildSuspended(false);
	});
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiFirstClipUnderARetainedBatchTest,
	"DreamGUI.RHI.ARetainedBatchBindsItsFirstPrivateClipTexture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiFirstClipUnderARetainedBatchTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	const auto Compact = MakeShared<DreamTests::Lifecycle::FScopedConsoleVariable>(TEXT("r.DreamUI.CompactCanvasTextures"), 1);
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	const TSharedRef<FBuiltInShaderScope> BuiltIn = MakeShared<FBuiltInShaderScope>();
	UDreamWidget* Clip = Stage->AddWidget(TEXT("Clip"), FVector2D(80, 80), FVector2D::ZeroVector);
	UDreamWidget* Block = Stage->AddBlock(TEXT("Block"), FVector2D(180, 180), FVector2D::ZeroVector, Green, Clip);
	const FIntPoint Centre = Stage->PixelOf(Block, FVector2D::ZeroVector);
	const FIntPoint Edge = Stage->PixelOf(Block, FVector2D(72, 0));
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage, Clip, Edge]()
	{
		CheckPixel(Stage, Edge, Green, TEXT("the unclipped block extends past its parent"));
		const UDreamUIDataTexture* Empty = Cast<UDreamUIDataTexture>(Stage->GetCanvas()->GetClipDataTexture());
		TestTrue(TEXT("the original batch binds the shared row"), Empty != nullptr && Empty->IsReadOnly());
		Stage->GetCanvas()->SetDrawCallRebuildSuspended(true);
		Clip->SetClipping(EDreamWidgetClipping::ClipToBounds);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Clip, Centre, Edge]()
	{
		CollectEverything();
		CheckPixel(Stage, Centre, Green, TEXT("the retained batch still draws inside the clip"));
		CheckPixel(Stage, Edge, ClearColour, TEXT("the same batch reads the new clip outside its parent"));
		Clip->SetClipping(EDreamWidgetClipping::Inherit);
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, BuiltIn, Compact, Edge]()
	{
		CheckPixel(Stage, Edge, Green, TEXT("removing the clip restores the outer part of the block"));
		Stage->GetCanvas()->SetDrawCallRebuildSuspended(false);
	});
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiClipOutgrowsItsTextureUnderAnEffectTest,
	"DreamGUI.RHI.AnEffectInsideAClipKeepsItsClipWhenTheClipDataOutgrowsItsTexture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiClipOutgrowsItsTextureUnderAnEffectTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	// A full-strength pixelate twice the size of the clip it is in: inside the clip it is one colour, the average of
	// the split it covers; outside, the clip leaves the background as it was. Then more clips than the clip data
	// texture has rows, so that it grows, and a collection. An effect used to keep the clip texture's resource, which
	// the growth replaced and the collection freed; it keeps the texture's reference now, and the texture grows in
	// place besides.
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	AddSplitBackground(Stage);
	UDreamWidget* Clip = Stage->AddWidget(TEXT("Clip"), FVector2D(100.0, 100.0), FVector2D::ZeroVector);
	Clip->SetClipping(EDreamWidgetClipping::ClipToBounds);
	UDreamWidget* Effect = Stage->AddWidget(TEXT("Pixelate"), FVector2D(200.0, 200.0), FVector2D::ZeroVector, Clip);
	UDreamBackgroundPixelate* Pixelate = Effect->CreateNewVisual<UDreamBackgroundPixelate>();
	if (!TestNotNull(TEXT("a pixelate visual"), Pixelate))
	{
		Stage->TearDown();
		return false;
	}
	Pixelate->SetPixelateStrength(100.0f);
	const FIntPoint InsideClip = Stage->PixelOf(Clip, FVector2D(-30.0, 0.0));
	const FIntPoint OutsideClip = Stage->PixelOf(Effect, FVector2D(-80.0, 0.0));
	auto CheckClipped = [this, Stage, InsideClip, OutsideClip](const TCHAR* InWhen)
	{
		const TOptional<FColor> Inside = ColourAt(Stage, InsideClip);
		if (TestTrue(FString::Printf(TEXT("the target reads back inside the clip %s"), InWhen), Inside.IsSet()))
		{
			TestTrue(FString::Printf(TEXT("inside the clip %s, the effect has mixed the split (%s)"), InWhen, *FDreamPixelProbe::Describe(Inside.GetValue())),
				IsAMixOfBoth(Inside.GetValue()));
		}
		CheckPixel(Stage, OutsideClip, Red, *FString::Printf(TEXT("outside the clip %s, where the effect's rect is but the clip is not"), InWhen));
	};

	EnqueueSettledFrames(Stage);
	EnqueueDo([CheckClipped]() { CheckClipped(TEXT("before the clip data grew")); });
	EnqueueDo([this, Stage]()
	{
		UTexture* ClipTexture = Stage->GetCanvas()->GetClipDataTexture();
		const int32 RowsBefore = Cast<UDreamUIDataTexture>(ClipTexture) != nullptr ? Cast<UDreamUIDataTexture>(ClipTexture)->GetHeight() : 0;
		// Keep crossing the old 128-row boundary even when the first allocation is smaller.
		const int32 ExtraCount = FMath::Max(RowsBefore, 128) + 12;
		for (int32 Index = 0; Index < ExtraCount; ++Index)
		{
			UDreamWidget* Extra = Stage->AddWidget(*FString::Printf(TEXT("ExtraClip%d"), Index), FVector2D(2.0, 2.0), FVector2D(-120.0, -120.0));
			Extra->SetClipping(EDreamWidgetClipping::ClipToBounds);
		}
		AddInfo(FString::Printf(TEXT("the clip data texture had %d rows; %d more clips were added"), RowsBefore, ExtraCount));
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage]()
	{
		CollectEverything();
		const UDreamUIDataTexture* ClipTexture = Cast<UDreamUIDataTexture>(Stage->GetCanvas()->GetClipDataTexture());
		if (TestNotNull(TEXT("the canvas's clip data lives in a data texture"), ClipTexture))
		{
			TestTrue(FString::Printf(TEXT("which grew (%d rows now)"), ClipTexture->GetHeight()), ClipTexture->GetHeight() > 128);
		}
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([CheckClipped]() { CheckClipped(TEXT("after the clip data grew and was collected around")); });
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiRebuildUploadsOnlyWhatChangedTest,
	"DreamGUI.RHI.ACanvasRebuiltForOneMovedWidgetRewritesOnlyThatWidgetsVertices",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiRebuildUploadsOnlyWhatChangedTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	// A canvas rebuilt while one of its widgets moved used to send every one of its draw calls up to the GPU again. An
	// element that did not change hands the batching the same copy of its geometry as before, and a draw call built from
	// exactly the copies a section was built from takes that section back, its vertices still on the GPU. Two blocks with
	// textures of their own make two draw calls. One moves: its draw call is laid out as before -- one quad -- and takes
	// its section back with the moved block's vertices written in place, so nothing goes up whole; the other block's
	// section is taken back as it was, and draws as before.
	//
	// A move this canvas's batching cannot depend on is refreshed in place without a rebuild at all
	// (r.DreamUI.RefreshMovesInPlace; DreamCanvasMoveRefreshAutomationTests). The rebuild is what is under test here, so
	// the move is made with that off, as a move that could change the batching would be.
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	const TSharedRef<FBuiltInShaderScope> BuiltIn = MakeShared<FBuiltInShaderScope>();
	UTexture2D* RedTexture = MakeSolidTexture(Red);
	UTexture2D* GreenTexture = MakeSolidTexture(Green);
	if (!TestNotNull(TEXT("a red texture"), RedTexture) || !TestNotNull(TEXT("a green texture"), GreenTexture))
	{
		Stage->TearDown();
		return false;
	}
	const TSharedRef<TArray<TStrongObjectPtr<UTexture2D>>> KeepTextures = MakeShared<TArray<TStrongObjectPtr<UTexture2D>>>();
	KeepTextures->Emplace(RedTexture);
	KeepTextures->Emplace(GreenTexture);
	auto AddTextured = [&Stage](const TCHAR* InName, UTexture2D* InTexture, FVector2D InPosition)
	{
		UDreamWidget* Widget = Stage->AddWidget(InName, FVector2D(60.0, 60.0), InPosition);
		if (UDreamTexture* Visual = Widget->CreateNewVisual<UDreamTexture>())
		{
			Visual->SetTexture(InTexture);
			Visual->SetColor(FColor::White);
		}
		return Widget;
	};
	const TWeakObjectPtr<UDreamWidget> Mover = AddTextured(TEXT("Moves"), RedTexture, FVector2D(-60.0, 0.0));
	UDreamWidget* Stayer = AddTextured(TEXT("Stays"), GreenTexture, FVector2D(60.0, 0.0));
	const FIntPoint StayerCentre = Stage->PixelOf(Stayer, FVector2D::ZeroVector);

	const TSharedRef<int32> InPlaceBefore = MakeShared<int32>(1);
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, StayerCentre, Mover, InPlaceBefore]()
	{
		CheckPixel(Stage, StayerCentre, Green, TEXT("the block that stays, before the other moves"));
		if (IConsoleVariable* InPlace = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DreamUI.RefreshMovesInPlace")))
		{
			*InPlaceBefore = InPlace->GetInt();
			InPlace->Set(0, ECVF_SetByCode);
		}
		DreamUIRenderStats::TakeSnapshot(/*bInReset*/ true);
		if (UDreamWidget* Widget = Mover.Get())
		{
			Widget->SetAnchoredPosition(FVector2D(-60.0, 50.0));
		}
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage, StayerCentre, Mover]()
	{
		using DreamUIRenderStats::ECounter;
		const DreamUIRenderStats::FSnapshot Counted = DreamUIRenderStats::TakeSnapshot(/*bInReset*/ true);
		const int64 Uploads = Counted.Counters[static_cast<int32>(ECounter::SectionUploads)];
		const int64 Reuses = Counted.Counters[static_cast<int32>(ECounter::SectionReuses)];
		const int64 Copies = Counted.Counters[static_cast<int32>(ECounter::GeometryCopies)];
		const int64 Patches = Counted.Counters[static_cast<int32>(ECounter::SectionPatches)];
		TestEqual(TEXT("No section went up whole"), Uploads, static_cast<int64>(0));
		TestEqual(TEXT("One took new vertices in place: the moved block's"), Patches, static_cast<int64>(1));
		TestEqual(TEXT("One was taken back as it was: the other block's"), Reuses, static_cast<int64>(1));
		TestEqual(TEXT("One geometry was copied for the batching: the moved block's"), Copies, static_cast<int64>(1));
		CheckPixel(Stage, StayerCentre, Green, TEXT("the block that stays, after the rebuild"));
		if (UDreamWidget* Widget = Mover.Get())
		{
			CheckPixel(Stage, Stage->PixelOf(Widget, FVector2D::ZeroVector), Red, TEXT("the moved block, where it moved to"));
		}
	});
	EnqueueDo([InPlaceBefore]()
	{
		if (IConsoleVariable* InPlace = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DreamUI.RefreshMovesInPlace")))
		{
			InPlace->Set(*InPlaceBefore, ECVF_SetByCode);
		}
	});
	EnqueueDo([KeepTextures]() { KeepTextures->Reset(); });
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiOneBlockOfManyRewritesItsOwnVerticesTest,
	"DreamGUI.RHI.OneBlockOfABigDrawCallMovedOrRecolouredRewritesItsOwnVerticesAlone",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiOneBlockOfManyRewritesItsOwnVerticesTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	// Eight blocks on one texture make one draw call. One moves: the canvas is rebuilt, the draw call is laid out as
	// before -- eight quads -- and takes its section back with the moved block's vertices written in place. Another
	// changes colour: nothing is rebuilt, and again only that block's vertices are written. After each, every block is
	// where it should be and the colour it should be.
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	const TSharedRef<FBuiltInShaderScope> BuiltIn = MakeShared<FBuiltInShaderScope>();
	TArray<TWeakObjectPtr<UDreamWidget>> Blocks;
	for (int32 Index = 0; Index < 8; ++Index)
	{
		Blocks.Add(Stage->AddBlock(*FString::Printf(TEXT("Block%d"), Index), FVector2D(20.0, 20.0), FVector2D(-87.5 + Index * 25.0, 0.0), Green));
	}
	const TWeakObjectPtr<UDreamWidget> Mover = Blocks[2];
	const TWeakObjectPtr<UDreamWidget> Painted = Blocks[6];
	const FIntPoint MoverWasAt = Stage->PixelOf(Mover.Get(), FVector2D::ZeroVector);
	const FIntPoint Neighbour = Stage->PixelOf(Blocks[3].Get(), FVector2D::ZeroVector);

	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, MoverWasAt, Neighbour, Mover]()
	{
		CheckPixel(Stage, MoverWasAt, Green, TEXT("the block that moves, before it moves"));
		CheckPixel(Stage, Neighbour, Green, TEXT("its neighbour"));
		DreamUIRenderStats::TakeSnapshot(/*bInReset*/ true);
		if (UDreamWidget* Widget = Mover.Get())
		{
			Widget->SetAnchoredPosition(FVector2D(-37.5, 60.0));
		}
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage, MoverWasAt, Neighbour, Mover, Painted]()
	{
		using DreamUIRenderStats::ECounter;
		const DreamUIRenderStats::FSnapshot Counted = DreamUIRenderStats::TakeSnapshot(/*bInReset*/ true);
		TestEqual(TEXT("Moved: no section went up whole"), Counted.Counters[static_cast<int32>(ECounter::SectionUploads)], static_cast<int64>(0));
		TestEqual(TEXT("...the draw call's took the moved block's vertices in place"), Counted.Counters[static_cast<int32>(ECounter::SectionPatches)], static_cast<int64>(1));
		CheckPixel(Stage, MoverWasAt, ClearColour, TEXT("where the moved block was"));
		CheckPixel(Stage, Neighbour, Green, TEXT("its neighbour, after the move"));
		if (UDreamWidget* Widget = Mover.Get())
		{
			CheckPixel(Stage, Stage->PixelOf(Widget, FVector2D::ZeroVector), Green, TEXT("the moved block, where it moved to"));
		}
		if (UDreamWidget* Widget = Painted.Get())
		{
			if (UDreamTexture* Visual = Cast<UDreamTexture>(Widget->GetVisual()))
			{
				Visual->SetColor(Red);
			}
		}
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage, Neighbour, Painted]()
	{
		using DreamUIRenderStats::ECounter;
		const DreamUIRenderStats::FSnapshot Counted = DreamUIRenderStats::TakeSnapshot(/*bInReset*/ true);
		TestEqual(TEXT("Recoloured: no section went up whole"), Counted.Counters[static_cast<int32>(ECounter::SectionUploads)], static_cast<int64>(0));
		TestEqual(TEXT("...the draw call's took the recoloured block's vertices in place"), Counted.Counters[static_cast<int32>(ECounter::SectionPatches)], static_cast<int64>(1));
		CheckPixel(Stage, Neighbour, Green, TEXT("a block that kept its colour"));
		if (UDreamWidget* Widget = Painted.Get())
		{
			CheckPixel(Stage, Stage->PixelOf(Widget, FVector2D::ZeroVector), Red, TEXT("the recoloured block"));
		}
	});
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiMaterialInstanceGivenIsAnsweredForTest,
	"DreamGUI.RHI.AnImageThroughAMaterialInstanceItWasGivenDrawsItsTexture",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiMaterialInstanceGivenIsAnsweredForTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	// A material instance given to an image is drawn through a proxy that answers the canvas's parameters -- the image's
	// texture among them -- in the instance's place: the image shows its texture, and the instance is not written to.
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	UMaterialInterface* Material = UDreamGUISettings::LoadSetting(UDreamGUISettings::Get()->DefaultUIMaterial, TEXT("DefaultUIMaterial"));
	UTexture2D* RedTexture = MakeSolidTexture(Red);
	UMaterialInstanceDynamic* Given = Material != nullptr ? UMaterialInstanceDynamic::Create(Material, GetTransientPackage()) : nullptr;
	if (!TestNotNull(TEXT("a material instance of the default UI material"), Given) || !TestNotNull(TEXT("a red texture"), RedTexture))
	{
		Stage->TearDown();
		return false;
	}
	const TSharedRef<TArray<TStrongObjectPtr<UObject>>> Keep = MakeShared<TArray<TStrongObjectPtr<UObject>>>();
	Keep->Emplace(RedTexture);
	Keep->Emplace(Given);
	UDreamWidget* Image = Stage->AddWidget(TEXT("Image"), FVector2D(60.0, 60.0), FVector2D::ZeroVector);
	if (UDreamTexture* Visual = Image->CreateNewVisual<UDreamTexture>())
	{
		Visual->SetTexture(RedTexture);
		Visual->SetColor(FColor::White);
		Visual->SetOverrideMaterial(Given);
	}
	const FIntPoint Centre = Stage->PixelOf(Image, FVector2D::ZeroVector);

	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage, Centre, Given]()
	{
		CheckPixel(Stage, Centre, Red, TEXT("the image through the instance it was given"));
		TestEqual(TEXT("...and the instance was given no texture by the canvas"), Given->TextureParameterValues.Num(), 0);
	});
	EnqueueDo([Keep]() { Keep->Reset(); });
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiBuiltInAfterMaterialTest,
	"DreamGUI.RHI.ABlockTheBuiltInShaderDrawsAfterAnImageThroughAMaterialDrawsItsOwnColour",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiBuiltInAfterMaterialTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	// A draw through a material binds that material's pipeline, so the built-in draw after it in the same pass sets its
	// own again. The pass's cache of the built-in pipeline, set by the block drawn before the image, once still said it
	// was bound: the block after the image went through the material's shaders, and the RHI ensured on parameters set for
	// a vertex shader that was not bound.
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	UMaterialInterface* Material = UDreamGUISettings::LoadSetting(UDreamGUISettings::Get()->DefaultUIMaterial, TEXT("DefaultUIMaterial"));
	UTexture2D* RedTexture = MakeSolidTexture(Red);
	if (!TestNotNull(TEXT("the default UI material, used here as a custom one"), Material) || !TestNotNull(TEXT("a red texture"), RedTexture))
	{
		Stage->TearDown();
		return false;
	}
	// Its shaders ready before the first frame: a material still compiling is not drawn at all, which would read as this
	// test's failure when it runs before anything else has drawn the material in this editor.
	if (FMaterialResource* Resource = DreamGUICompat::GetMaterialResource(Material, GMaxRHIShaderPlatform))
	{
		Resource->FinishCompilation();
	}
	const TSharedRef<TArray<TStrongObjectPtr<UObject>>> Keep = MakeShared<TArray<TStrongObjectPtr<UObject>>>();
	Keep->Emplace(RedTexture);
	UDreamWidget* Before = Stage->AddBlock(TEXT("BuiltInBeforeIt"), FVector2D(50.0, 50.0), FVector2D(-90.0, 70.0), Blue);
	UDreamWidget* Image = Stage->AddWidget(TEXT("ThroughTheMaterial"), FVector2D(60.0, 60.0), FVector2D(-60.0, 0.0));
	if (UDreamTexture* Visual = Image->CreateNewVisual<UDreamTexture>())
	{
		Visual->SetTexture(RedTexture);
		Visual->SetColor(FColor::White);
		Visual->SetOverrideMaterial(Material);
	}
	// Over the image's edge, so the canvas cannot batch it with the block before the image: it is drawn after the image.
	UDreamWidget* Block = Stage->AddBlock(TEXT("BuiltInAfterIt"), FVector2D(60.0, 60.0), FVector2D(-20.0, 0.0), Green);
	const FIntPoint BeforeCentre = Stage->PixelOf(Before, FVector2D::ZeroVector);
	// The image's left half: the block covers its right one.
	const FIntPoint ImageCentre = Stage->PixelOf(Image, FVector2D(-15.0, 0.0));
	const FIntPoint BlockCentre = Stage->PixelOf(Block, FVector2D::ZeroVector);

	EnqueueSettledFrames(Stage);
	// The first material draw of an editor session can take a few more frames to start (seen when this test ran before
	// any other RHI test): wait for the image to show, so that what is judged is the block drawn after it.
	TSharedRef<int32> Waited = MakeShared<int32>(0);
	EnqueueStep([Stage, ImageCentre, Waited]()
	{
		const TOptional<FColor> Colour = ColourAt(Stage, ImageCentre);
		if ((Colour.IsSet() && Colour->R > 200 && Colour->G < 60 && Colour->B < 60) || *Waited >= 120)
		{
			return true;
		}
		Stage->RequestRedraw();
		++(*Waited);
		return false;
	});
	EnqueueDo([Stage, BeforeCentre, ImageCentre, BlockCentre]()
	{
		CheckPixel(Stage, BeforeCentre, Blue, TEXT("the block the built-in shader draws before the image"));
		CheckPixel(Stage, ImageCentre, Red, TEXT("the image through the material"));
		CheckPixel(Stage, BlockCentre, Green, TEXT("the block the built-in shader draws after it"));
	});
	EnqueueDo([Keep]() { Keep->Reset(); });
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiMaterialProxyFollowsItsSourceTest,
	"DreamGUI.RHI.ACanvasMaterialProxyMakesItsCacheAgainWhenTheInstanceItAnswersForChanges",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiMaterialProxyFollowsItsSourceTest::RunTest(const FString& Parameters)
{
	// A material instance given to an image is drawn through the canvas's proxy of it, which caches its own uniform
	// expressions. A parameter the instance's owner sets re-caches the instance's own render proxy only, so the canvas's
	// proxy has to notice and make its cache again when the draw is gathered -- or the image goes on drawing the instance
	// as it first was: a hologram whose reveal was animated stayed at nothing. And it makes nothing while nothing changed.
	UMaterialInterface* Material = UDreamGUISettings::LoadSetting(UDreamGUISettings::Get()->DefaultUIMaterial, TEXT("DefaultUIMaterial"));
	UMaterialInstanceDynamic* Given = Material != nullptr ? UMaterialInstanceDynamic::Create(Material, GetTransientPackage()) : nullptr;
	if (!TestNotNull(TEXT("a material instance of the default UI material"), Given))
	{
		return false;
	}
	const TStrongObjectPtr<UMaterialInstanceDynamic> Keep(Given);
	const TSharedRef<FDreamUIMaterialProxy, ESPMode::ThreadSafe> Proxy = FDreamUIMaterialProxy::Create(Given);
	Proxy->SetParameters_GameThread(FDreamUIMaterialParameters());
	FlushRenderingCommands();
	// What the gathering of a draw does, and the cache's serial number after it.
	auto Gather = [Proxy]()
	{
		TSharedRef<int32> Serial = MakeShared<int32>(0);
		ENQUEUE_RENDER_COMMAND(FDreamTestFollowSource)([Proxy, Serial](FRHICommandListImmediate& RHICmdList)
		{
			// What a frame starts with: every cache asked for since is made, so none is left to move the serial later.
			if (FMaterialRenderProxy::HasDeferredUniformExpressionCacheRequests())
			{
				FMaterialRenderProxy::UpdateDeferredCachedUniformExpressions(RHICmdList);
			}
			Proxy->FollowSource_RenderThread(RHICmdList, GMaxRHIFeatureLevel);
			*Serial = Proxy->GetExpressionCacheSerialNumber();
		});
		FlushRenderingCommands();
		return *Serial;
	};
	const int32 Settled = Gather();
	TestEqual(TEXT("Gathered again with nothing changed, it makes nothing"), Gather(), Settled);
	Given->SetVectorParameterValue(TEXT("DreamUI_FontAtlasInfo"), FLinearColor(2.0f, 2.0f, 0.0f, 0.0f));
	FlushRenderingCommands();
	TestNotEqual(TEXT("Gathered after the instance's owner set a parameter, it made its cache again"), Gather(), Settled);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiMaterialInstanceCollectedTest,
	"DreamGUI.RHI.AMaterialInstanceCollectedUnderADrawingImageLeavesTheImageDrawing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiMaterialInstanceCollectedTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	// A material instance marked as garbage while an image draws through it is taken by the next collection, whatever
	// holds it. The canvas's proxy of it reads it from the render thread as a plain pointer, so it lets go of it first,
	// and the image draws on: without the instance once its canvas rebuilds.
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	UMaterialInterface* Material = UDreamGUISettings::LoadSetting(UDreamGUISettings::Get()->DefaultUIMaterial, TEXT("DefaultUIMaterial"));
	UTexture2D* RedTexture = MakeSolidTexture(Red);
	UMaterialInstanceDynamic* Given = Material != nullptr ? UMaterialInstanceDynamic::Create(Material, GetTransientPackage()) : nullptr;
	if (!TestNotNull(TEXT("a material instance of the default UI material"), Given) || !TestNotNull(TEXT("a red texture"), RedTexture))
	{
		Stage->TearDown();
		return false;
	}
	const TSharedRef<TArray<TStrongObjectPtr<UObject>>> Keep = MakeShared<TArray<TStrongObjectPtr<UObject>>>();
	Keep->Emplace(RedTexture);
	UDreamWidget* Image = Stage->AddWidget(TEXT("Image"), FVector2D(60.0, 60.0), FVector2D::ZeroVector);
	if (UDreamTexture* Visual = Image->CreateNewVisual<UDreamTexture>())
	{
		Visual->SetTexture(RedTexture);
		Visual->SetColor(FColor::White);
		Visual->SetOverrideMaterial(Given);
	}
	const FIntPoint Centre = Stage->PixelOf(Image, FVector2D::ZeroVector);
	const TWeakObjectPtr<UMaterialInstanceDynamic> WeakGiven = Given;

	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre, WeakGiven]()
	{
		CheckPixel(Stage, Centre, Red, TEXT("the image through the instance, before it is collected"));
		if (UMaterialInstanceDynamic* Instance = WeakGiven.Get())
		{
			Instance->MarkAsGarbage();
		}
		CollectEverything();
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage, WeakGiven]()
	{
		TestFalse(TEXT("The instance is gone"), WeakGiven.IsValid());
		if (UDreamCanvas* Canvas = Stage->GetCanvas())
		{
			Canvas->MarkCanvasUpdate(true);
		}
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre]()
	{
		CheckPixel(Stage, Centre, Red, TEXT("the image, drawn without the instance once its canvas rebuilt"));
	});
	EnqueueDo([Keep]() { Keep->Reset(); });
	EnqueueTearDown(Stage);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FDreamRhiCanvasGivenANewTargetTest,
	"DreamGUI.RHI.ACanvasGivenANewTargetDrawsIntoItAndItsOldOneIsCollected",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FDreamRhiCanvasGivenANewTargetTest::RunTest(const FString& Parameters)
{
	using namespace DreamRenderStabilityTestLocal;

	// The renderer takes a render-target canvas's target on the render thread and keeps its texture, not the
	// target's resource, which a target collected between the update and the draw used to leave it holding.
	FStageRef Stage = BeginStage(*this);
	if (!Stage->IsUsable())
	{
		Stage->TearDown();
		return false;
	}
	UDreamWidget* Block = Stage->AddBlock(TEXT("Block"), FVector2D(100.0, 100.0), FVector2D::ZeroVector, Red);
	const FIntPoint Centre = Stage->PixelOf(Block, FVector2D::ZeroVector);
	const TSharedRef<TWeakObjectPtr<UTextureRenderTarget2D>> OldTarget = MakeShared<TWeakObjectPtr<UTextureRenderTarget2D>>();

	EnqueueSettledFrames(Stage);
	EnqueueDo([Stage, Centre]()
	{
		CheckPixel(Stage, Centre, Red, TEXT("the block, in the first target"));
	});
	EnqueueDo([Stage, OldTarget]()
	{
		*OldTarget = Stage->GetTarget();
		Stage->ReplaceTarget();
		CollectEverything();
	});
	EnqueueSettledFrames(Stage);
	EnqueueDo([this, Stage, Centre, OldTarget]()
	{
		CheckPixel(Stage, Centre, Red, TEXT("the block, in the target that replaced it"));
		TestFalse(TEXT("the first target was collected: nothing kept it"), OldTarget->IsValid());
	});
	EnqueueTearDown(Stage);
	return true;
}

#endif
