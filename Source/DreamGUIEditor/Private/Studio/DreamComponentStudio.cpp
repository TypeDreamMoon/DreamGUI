// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "Studio/DreamComponentStudio.h"

#include "Core/DreamUserWidget.h"
#include "DesktopPlatformModule.h"
#include "Designer/DreamUITextAuthoringGate.h"
#include "DreamWidgetBlueprint.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "HAL/PlatformProcess.h"
#include "IDesktopPlatform.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "PropertyCustomizationHelpers.h"
#include "Styling/AppStyle.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "DreamComponentStudio"

namespace DreamComponentStudio
{
	static const FName TabId(TEXT("DreamGUIComponentStudio"));

	class SStudio : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SStudio) {}
		SLATE_END_ARGS()

		struct FColumn
		{
			TSharedPtr<FPreview> Preview = MakeShared<FPreview>();
			FProfile Settings;
			FSlateBrush Brush;
			TSharedPtr<SVerticalBox> States;
			TSharedPtr<SImage> Picture;
			int32 Revision = -1;
			FString Error;
		};
		FColumn Columns[2];

		void Construct(const FArguments&)
		{
			Columns[1].Settings.Pixels = FIntPoint(1080, 1920);
			Columns[1].Settings.Dpi = 2.f;
			Columns[1].Settings.Device = EDreamUIInputDevice::Touch;
			Columns[1].Settings.Data = EData::Sample;
			ChildSlot
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(8, 6)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
					[ SNew(STextBlock).Text(LOCTEXT("Component", "Component")) ]
					+ SHorizontalBox::Slot().FillWidth(1)
					[
						SNew(SObjectPropertyEntryBox)
						.AllowedClass(UDreamWidgetBlueprint::StaticClass()).AllowClear(false)
						.ObjectPath_Lambda([this] { return Source.IsEmpty() && Asset.IsValid() ? Asset->GetPathName() : FString(); })
						.OnObjectChanged_Lambda([this](const FAssetData& Selection)
						{
							if (auto* Next = Cast<UDreamWidgetBlueprint>(Selection.GetAsset())) Load(Next, {});
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
					[
						SNew(SButton).Text(LOCTEXT("Dui", "Compile .dui..."))
						.ToolTipText(LOCTEXT("CompileHint", "Compile into the named Blueprint and dependencies in memory. A file without a class opens as a temporary draft."))
						.OnClicked_Lambda([this] { Browse(); return FReply::Handled(); })
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[ Button(LOCTEXT("Demo", "Demo"), [this]
						{
							if (const auto Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamGUI")))
								LoadFile(Plugin->GetBaseDir() / TEXT("DreamSource/UI/Examples/ComponentStudio.dui"));
						}) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
					[ Button(LOCTEXT("Reload", "Reload"), [this]
						{
							if (!Source.IsEmpty()) LoadFile(Source);
							else RefreshBoth();
						}) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(8, 0, 8, 6)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth()
					[ Button(LOCTEXT("Play", "Play"), [this] { Rate = 1.f; }) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)
					[ Button(LOCTEXT("Slow", "0.25x"), [this] { Rate = .25f; }) ]
					+ SHorizontalBox::Slot().AutoWidth()
					[ Button(LOCTEXT("Pause", "Pause"), [this] { Rate = 0.f; }) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(3, 0)
					[ Button(LOCTEXT("Step", "Step 1/60 s"), [this]
						{
							Rate = 0.f;
							for (auto& Col : Columns) Col.Preview->Advance(1.f / 60.f);
						}) ]
					+ SHorizontalBox::Slot().AutoWidth()
					[ Button(LOCTEXT("Reset", "Rewind"), [this] { Rate = 0.f; RefreshBoth(); }) ]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)
					[ SNew(STextBlock).Text_Lambda([this] { return FText::FromString(FString::Printf(TEXT("%.2fx"), Rate)); }) ]
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
					[ SNew(STextBlock).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						.ToolTipText_Lambda([this] { return FText::FromString(Source); })
						.Text_Lambda([this]
						{
							if (!Source.IsEmpty()) return FText::FromString(FPaths::GetCleanFilename(Source));
							if (Asset.IsValid()) return FText::FromString(Asset->GetName());
							return LOCTEXT("Intro", "Pick a Widget Blueprint, compile a file or try Demo.");
						}) ]
				]
				+ SVerticalBox::Slot().FillHeight(1)
				[
					SNew(SSplitter)
					+ SSplitter::Slot()[ Column(0) ]
					+ SSplitter::Slot()[ Column(1) ]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(8, 6)
				[
					SNew(STextBlock).AutoWrapText(true)
					.ColorAndOpacity_Lambda([this] { return bFailure ? FSlateColor(FLinearColor(1.f, .31f, .2f)) : FSlateColor::UseForeground(); })
					.Text_Lambda([this] { return FText::FromString(Status); })
				]
			];
		}

		void Load(UDreamWidgetBlueprint* Next, const FString& File)
		{
			if (Asset.Get() != Next && (File.IsEmpty() || Source != File))
			{
				for (auto& Col : Columns)
				{
					Col.Settings.States.Reset();
					Col.Settings.Overrides.Reset();
					Col.Settings.Timeline.Reset();
				}
			}
			// A classless draft may also be handed to the panel directly. Its /Temp class name
			// is random and must never become its label or its Content Browser asset path.
			Source = File.IsEmpty() && Next && Next->HasAnyFlags(RF_Transient)
				? DreamUITextAuthoring::GetAuthoredSourcePath(Next) : File;
			Asset.Reset(Next);
			RefreshBoth();
		}

		virtual void Tick(const FGeometry& Geometry, double Now, float Delta) override
		{
			SCompoundWidget::Tick(Geometry, Now, Delta);
			for (int32 Index = 0; Index < 2; ++Index)
			{
				auto& Col = Columns[Index];
				if (Col.Revision != Col.Preview->Revision()) Sync(Index);
				if (Rate > 0.f && Col.Preview->Screen()) Col.Preview->Advance(FMath::Min(.1f, Delta) * Rate);
			}
		}

	private:
		TStrongObjectPtr<UDreamWidgetBlueprint> Asset;
		FString Source;
		FString Status;
		bool bFailure = false;
		float Rate = 1.f;

		static TSharedRef<SWidget> Button(FText Label, TFunction<void()> Action)
		{
			return SNew(SButton).Text(Label).OnClicked_Lambda([Action = MoveTemp(Action)]
			{
				Action();
				return FReply::Handled();
			});
		}

		void Browse()
		{
			IDesktopPlatform* Desktop = FDesktopPlatformModule::Get();
			if (!Desktop) return;
			TArray<FString> Files;
			if (Desktop->OpenFileDialog(FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr),
				LOCTEXT("Browse", "Compile a DreamUI component in memory").ToString(),
				Source.IsEmpty() ? FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()) : FPaths::GetPath(Source),
				FString(), TEXT("DreamUI (*.dui)|*.dui"), EFileDialogFlags::None, Files) && !Files.IsEmpty())
			{
				LoadFile(Files[0]);
			}
		}

		void LoadFile(const FString& File)
		{
			if (UDreamWidgetBlueprint* Next = CompileFile(File, Status))
			{
				Load(Next, File);
			}
			else bFailure = true;
		}

		void RefreshBoth()
		{
			Status.Reset();
			bFailure = false;
			Refresh(0);
			Refresh(1);
		}

		void Refresh(int32 Index)
		{
			if (!Asset.IsValid()) return;
			auto& Col = Columns[Index];
			if (Col.Preview->Open(Asset.Get(), Col.Settings, Col.Error))
				Col.Settings = Col.Preview->Profile();
			Sync(Index);
		}

		void Sync(int32 Index)
		{
			auto& Col = Columns[Index];
			Col.Revision = Col.Preview->Revision();
			Col.Brush.DrawAs = ESlateBrushDrawType::Image;
			Col.Brush.SetResourceObject(Col.Preview->Texture());
			Col.Brush.SetImageSize(FVector2D(Col.Preview->Profile().Pixels));
			Col.Picture->Invalidate(EInvalidateWidgetReason::Layout | EInvalidateWidgetReason::Paint);
			Col.States->ClearChildren();
			if (!Col.Preview->Screen()) return;
			const auto Names = Col.Preview->Timelines();
			if (!Names.IsEmpty())
			{
				auto Bar = SNew(SWrapBox).UseAllottedSize(true);
				Bar->AddSlot().Padding(0, 2, 6, 2)[ SNew(STextBlock).Text(LOCTEXT("Timeline", "Timeline")) ];
				TArray<FString> Options = Names;
				Options.Insert(FString(), 0);
				for (const auto& Name : Options)
				{
					Bar->AddSlot().Padding(2)
					[ Button(Name.IsEmpty() ? LOCTEXT("Off", "Off") : FText::FromString(Name), [this, Index, Name]
						{
							Columns[Index].Settings.Timeline = Name;
							Refresh(Index);
						}) ];
				}
				Col.States->AddSlot().AutoHeight()[ Bar ];
			}
			for (const FName Group : Col.Preview->Screen()->GetVisualStateGroups())
			{
				auto Bar = SNew(SWrapBox).UseAllottedSize(true);
				Bar->AddSlot().Padding(0, 2, 6, 2)[ SNew(STextBlock).Text(FText::FromName(Group)) ];
				for (const FName Value : Col.Preview->Screen()->GetVisualStates(Group))
				{
					Bar->AddSlot().Padding(2)
					[
						SNew(SButton).Text(FText::FromName(Value))
						.ButtonColorAndOpacity_Lambda([this, Index, Group, Value]
						{
							const auto* Screen = Columns[Index].Preview->Screen();
							return Screen && Screen->GetVisualState(Group) == Value ? FLinearColor(.16f, .57f, .96f) : FLinearColor::White;
						})
						.OnClicked_Lambda([this, Index, Group, Value]
						{
							auto& Current = Columns[Index];
							if (Current.Preview->SelectState(Group, Value, true)) Current.Settings.States.Add(Group, Value);
							return FReply::Handled();
						})
					];
				}
				Col.States->AddSlot().AutoHeight()[ Bar ];
			}
		}

		TSharedRef<SWidget> Field(int32 Index, FString FProfile::*Member, FText Hint)
		{
			return SNew(SEditableTextBox).HintText(Hint).ToolTipText(Hint)
				.Text_Lambda([this, Index, Member] { return FText::FromString(Columns[Index].Settings.*Member); })
				.OnTextCommitted_Lambda([this, Index, Member](const FText& Text, ETextCommit::Type)
				{
					FString& FieldValue = Columns[Index].Settings.*Member;
					if (FieldValue != Text.ToString())
					{
						FieldValue = Text.ToString();
						Refresh(Index);
					}
				});
		}

		TSharedRef<SWidget> SizeBox(int32 Index, bool bWidth)
		{
			return SNew(SSpinBox<int32>).MinDesiredWidth(56).MinValue(64).MaxValue(4096)
				.Value_Lambda([this, Index, bWidth] { return Columns[Index].Settings.Pixels[bWidth ? 0 : 1]; })
				.OnValueCommitted_Lambda([this, Index, bWidth](int32 Value, ETextCommit::Type)
				{
					Columns[Index].Settings.Pixels[bWidth ? 0 : 1] = Value;
					Refresh(Index);
				});
		}

		TSharedRef<SWidget> Column(int32 Index)
		{
			auto& Col = Columns[Index];
			auto Samples = SNew(SSegmentedControl<EData>)
				.Value_Lambda([this, Index] { return Columns[Index].Settings.Data; })
				.OnValueChanged_Lambda([this, Index](EData Data)
				{
					auto& Settings = Columns[Index].Settings;
					Settings.States.Remove(TEXT("Data"));
					Settings.Data = Data;
					Refresh(Index);
				});
			Samples->AddSlot(EData::Authored).Text(LOCTEXT("Authored", "Authored"));
			Samples->AddSlot(EData::Sample).Text(LOCTEXT("Sample", "Sample"));
			Samples->AddSlot(EData::Empty).Text(LOCTEXT("Empty", "Empty"));
			Samples->AddSlot(EData::Loading).Text(LOCTEXT("Loading", "Loading"));
			Samples->AddSlot(EData::Error).Text(LOCTEXT("Error", "Error"));

			auto Theme = SNew(SSegmentedControl<ETheme>)
				.Value_Lambda([this, Index] { return Columns[Index].Settings.Theme; })
				.OnValueChanged_Lambda([this, Index](ETheme Value)
				{
					auto& Settings = Columns[Index].Settings;
					Settings.States.Remove(TEXT("Theme"));
					Settings.Theme = Value;
					Refresh(Index);
				});
			Theme->AddSlot(ETheme::Authored).Text(LOCTEXT("Original", "Original"));
			Theme->AddSlot(ETheme::Dark).Text(LOCTEXT("Dark", "Dark"));
			Theme->AddSlot(ETheme::Light).Text(LOCTEXT("Light", "Light"));

			auto Devices = SNew(SSegmentedControl<EDreamUIInputDevice>)
				.Value_Lambda([this, Index] { return Columns[Index].Settings.Device; })
				.OnValueChanged_Lambda([this, Index](EDreamUIInputDevice Device)
				{
					auto& Settings = Columns[Index].Settings;
					Settings.States.Remove(TEXT("Input"));
					Settings.Device = Device;
					Refresh(Index);
				});
			Devices->AddSlot(EDreamUIInputDevice::MouseAndKeyboard).Text(LOCTEXT("Keyboard", "Keyboard"));
			Devices->AddSlot(EDreamUIInputDevice::Gamepad).Text(LOCTEXT("Gamepad", "Gamepad"));
			Devices->AddSlot(EDreamUIInputDevice::Touch).Text(LOCTEXT("Touch", "Touch"));

			return SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder")).Padding(8)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 5)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)
					[ SNew(STextBlock).Text(Index == 0 ? LOCTEXT("A", "A") : LOCTEXT("B", "B")).Font(FAppStyle::GetFontStyle("BoldFont")) ]
					+ SHorizontalBox::Slot().AutoWidth()[ SizeBox(Index, true) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0).VAlign(VAlign_Center)[ SNew(STextBlock).Text(LOCTEXT("By", "×")) ]
					+ SHorizontalBox::Slot().AutoWidth()[ SizeBox(Index, false) ]
					+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0).VAlign(VAlign_Center)[ SNew(STextBlock).Text(LOCTEXT("Dpi", "DPI")) ]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SSpinBox<float>).MinDesiredWidth(52).MinValue(.25f).MaxValue(4.f).Delta(.25f)
						.Value_Lambda([this, Index] { return Columns[Index].Settings.Dpi; })
						.OnValueCommitted_Lambda([this, Index](float Value, ETextCommit::Type)
						{
							Columns[Index].Settings.Dpi = Value;
							Refresh(Index);
						})
					]
					+ SHorizontalBox::Slot().FillWidth(1).Padding(6, 0)
					[ Field(Index, &FProfile::Language, LOCTEXT("Culture", "Language (en, ja...)")) ]
					+ SHorizontalBox::Slot().AutoWidth()
					[ Button(LOCTEXT("Copy", "Copy across"), [this, Index]
						{
							Columns[1 - Index].Settings = Columns[Index].Settings;
							Refresh(1 - Index);
						}) ]
				]
				+ SVerticalBox::Slot().FillHeight(1)
				[
					SNew(SSplitter).Orientation(Orient_Vertical)
					+ SSplitter::Slot().Value(.62f)
					[
						SNew(SBorder).BorderBackgroundColor(FLinearColor(.038f, .045f, .059f))
						[
							SNew(SScaleBox).Stretch(EStretch::ScaleToFit)
							[
								SAssignNew(Col.Picture, SImage).Image(&Col.Brush)
								.Visibility_Lambda([this, Index] { return Columns[Index].Preview->Texture() ? EVisibility::Visible : EVisibility::Collapsed; })
							]
						]
					]
					+ SSplitter::Slot().Value(.38f)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot().Padding(2, 4)
						[
							SNew(STextBlock).AutoWrapText(true).Text_Lambda([this, Index]
							{
								const auto& Current = Columns[Index];
								if (!Current.Error.IsEmpty()) return FText::FromString(Current.Error);
								return FText::FromString(FString::Printf(TEXT("%.3f s   /   %s   %s"),
									Current.Preview->Time(), *Current.Preview->Info(), *Current.Preview->Profile().Timeline));
							})
						]
						+ SScrollBox::Slot().Padding(2)[ Samples ]
						+ SScrollBox::Slot().Padding(2)
						[ Field(Index, &FProfile::Overrides, LOCTEXT("Json", "Sample JSON   {\"Player.Name\":\"Sam\",\"Text.Title\":\"Demo\"}")) ]
						+ SScrollBox::Slot().Padding(2)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth()[ Theme ]
							+ SHorizontalBox::Slot().FillWidth(1).Padding(6, 0)[ Field(Index, &FProfile::Variant, LOCTEXT("Variant", "Style variant")) ]
						]
						+ SScrollBox::Slot().Padding(2)[ Devices ]
						+ SScrollBox::Slot().Padding(2)[ SAssignNew(Col.States, SVerticalBox) ]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
				[
					SNew(SWrapBox).UseAllottedSize(true)
					+ SWrapBox::Slot().Padding(2)[ Shot(Index, EShot::Capture, LOCTEXT("Capture", "Capture PNG")) ]
					+ SWrapBox::Slot().Padding(2)[ Shot(Index, EShot::Baseline, LOCTEXT("Baseline", "Set baseline")) ]
					+ SWrapBox::Slot().Padding(2)[ Shot(Index, EShot::Compare, LOCTEXT("Compare", "Compare")) ]
					+ SWrapBox::Slot().Padding(2)[ Button(LOCTEXT("Folder", "Show files"), [this, Index]
						{
							const FString Folder = Columns[Index].Preview->Directory();
							if (FPaths::DirectoryExists(Folder)) FPlatformProcess::ExploreFolder(*Folder);
							else Status = TEXT("Capture this configuration first.");
						}) ]
				]
			];
		}

		TSharedRef<SWidget> Shot(int32 Index, EShot Action, FText Label)
		{
			return SNew(SButton).Text(Label)
				.IsEnabled_Lambda([this, Index] { return Columns[Index].Preview->Texture() && Columns[Index].Error.IsEmpty(); })
				.OnClicked_Lambda([this, Index, Action]
				{
					Rate = 0.f;
					FReport Report;
					Columns[Index].Preview->Advance(0.f);
					bFailure = !Columns[Index].Preview->Snapshot(Action, Report);
					Status = Report.Message;
					return FReply::Handled();
				});
		}
	};

	static TSharedRef<SDockTab> Spawn(const FSpawnTabArgs&)
	{
		return SNew(SDockTab).TabRole(ETabRole::NomadTab)[ SNew(SStudio) ];
	}

	void Start()
	{
		if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabId, FOnSpawnTab::CreateStatic(&Spawn))
				.SetDisplayName(LOCTEXT("Tab", "DreamGUI Component Studio"))
				.SetTooltipText(LOCTEXT("Hint", "Compare Widget Blueprints across devices, sample data and visual states."))
				.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.WidgetBlueprint"))
				.SetGroup(WorkspaceMenu::GetMenuStructure().GetLevelEditorCategory());
		}
	}

	void Stop()
	{
		if (!IsRunningCommandlet() && FSlateApplication::IsInitialized())
		{
			if (const auto Tab = FGlobalTabmanager::Get()->FindExistingLiveTab(TabId)) Tab->RequestCloseTab();
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabId);
		}
	}

#if WITH_DEV_AUTOMATION_TESTS
	TSharedRef<SWidget> MakePanel(UDreamWidgetBlueprint* Asset, TSharedPtr<FPreview>& Left, TSharedPtr<FPreview>& Right)
	{
		const auto Panel = SNew(SStudio);
		Panel->Load(Asset, {});
		Left = Panel->Columns[0].Preview;
		Right = Panel->Columns[1].Preview;
		return Panel;
	}
#endif
}

#undef LOCTEXT_NAMESPACE
