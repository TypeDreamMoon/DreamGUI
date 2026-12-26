// Copyright 2026-Present TypeDreamMoon. All Rights Reserved.

#include "AssetRegistry/AssetData.h"
#include "ContentBrowserMenuContexts.h"
#include "DesktopPlatformModule.h"
#include "DreamWidgetBlueprint.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Commands/UIAction.h"
#include "Framework/Notifications/NotificationManager.h"
#include "IDesktopPlatform.h"
#include "Import/DreamPsdImporter.h"
#include "Misc/Paths.h"
#include "Misc/MessageDialog.h"
#include "Modules/ModuleManager.h"
#include "Textures/SlateIcon.h"
#include "ToolMenus.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "DreamGUIPsd"

DEFINE_LOG_CATEGORY_STATIC(LogDreamGUIPsd, Log, All);

namespace DreamGUIPsdModuleLocal
{
	void Notify(const FDreamPsdImportReport& InReport)
	{
		const FString Text = InReport.ToString();
		UE_LOG(LogDreamGUIPsd, Log, TEXT("%s"), *Text);
		FNotificationInfo Info(InReport.bSucceeded
			? FText::Format(LOCTEXT("Imported", "Imported {0}"), FText::FromString(FPaths::GetCleanFilename(InReport.DuiFile)))
			: LOCTEXT("NotImported", "The layered document was not imported"));
		Info.SubText = FText::FromString(InReport.Map.Summarize() + (InReport.Merge.Conflicts.Num() > 0
			? FString::Printf(TEXT("\n%d conflicts: see the Output Log."), InReport.Merge.Conflicts.Num()) : FString()));
		Info.ExpireDuration = 8.0f;
		Info.bUseSuccessFailIcons = true;
		const TSharedPtr<SNotificationItem> Item = FSlateNotificationManager::Get().AddNotification(Info);
		if (Item.IsValid())
		{
			Item->SetCompletionState(InReport.bSucceeded ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
		}
	}

	// Both folder import and reimport preview the complete merge before writing packages or source.
	void Preview(TFunctionRef<bool(bool, EDreamDesignMergePolicy, FDreamPsdImportReport&)> Run)
	{
		FDreamPsdImportReport Report;
		if (!Run(true, EDreamDesignMergePolicy::KeepLocal, Report))
		{
			Notify(Report);
			return;
		}
		UE_LOG(LogDreamGUIPsd, Display, TEXT("Design import preview\n%s"), *Report.ToString());
		EDreamDesignMergePolicy Policy = EDreamDesignMergePolicy::KeepLocal;
		const FString Rows = FString::Join(Report.Merge.Conflicts, TEXT("\n")) + TEXT("\n") + FString::Join(Report.Merge.Changes, TEXT("\n"));
		const FText Summary = FText::Format(LOCTEXT("DesignPreview",
			"{0}\n{1}\n{2} changes, {3} conflicts. Full details in the Output Log.\n{4}"),
			FText::FromString(Report.DuiFile), FText::FromString(Report.Map.Summarize() + TEXT("\n") + Report.Messages.ToString().Left(500)),
			FText::AsNumber(Report.Merge.Changes.Num()), FText::AsNumber(Report.Merge.Conflicts.Num()), FText::FromString(Rows.Left(900)));
		if (Report.Merge.Conflicts.IsEmpty())
		{
			if (FMessageDialog::Open(EAppMsgType::OkCancel, Summary) != EAppReturnType::Ok) { return; }
		}
		else
		{
			const EAppReturnType::Type Answer = FMessageDialog::Open(EAppMsgType::YesNoCancel,
				FText::Format(LOCTEXT("ResolveDesignConflicts",
					"{0}\n\nKeep local edits? Yes keeps them. No takes the incoming design. Both preserve bindings. Cancel writes nothing."), Summary));
			if (Answer == EAppReturnType::Cancel) { return; }
			if (Answer == EAppReturnType::No) { Policy = EDreamDesignMergePolicy::TakeDesign; }
		}
		Run(false, Policy, Report);
		Notify(Report);
	}

	void ImportInto(const FString& InFolder, bool bStyleSheet = false)
	{
		IDesktopPlatform* Desktop = FDesktopPlatformModule::Get();
		if (Desktop == nullptr)
		{
			return;
		}
		TArray<FString> Files;
		const void* Parent = FSlateApplication::Get().FindBestParentWindowHandleForDialogs(nullptr);
		if (!Desktop->OpenFileDialog(Parent, LOCTEXT("PickDocument", "Import a layered document as a DreamUI widget").ToString(), FPaths::ProjectDir(),
			TEXT(""), bStyleSheet ? TEXT("Figma selection (*.figma.json)|*.figma.json") : TEXT("Design documents (*.psd;*.psb;*.figma.json)|*.psd;*.psb;*.figma.json"), EFileDialogFlags::Multiple, Files))
		{
			return;
		}
		for (const FString& File : Files)
		{
			FDreamPsdImportRequest Request;
			Request.SourceFile = FPaths::ConvertRelativePathToFull(File);
			Request.AssetFolder = InFolder;
			Request.bExportStyleSheet = bStyleSheet;
			Preview([&Request](bool bDryRun, EDreamDesignMergePolicy Policy, FDreamPsdImportReport& Report)
			{
				Request.bDryRun = bDryRun;
				Request.MergePolicy = Policy;
				return DreamPsdImporter::Import(Request, Report);
			});
		}
	}
}

class FDreamGUIPsdModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FDreamGUIPsdModule::RegisterMenus));
	}

	virtual void ShutdownModule() override
	{
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
	}

private:
	void RegisterMenus()
	{
		FToolMenuOwnerScoped Owner(this);
		if (UToolMenu* Folder = UToolMenus::Get()->ExtendMenu(TEXT("ContentBrowser.FolderContextMenu")))
		{
			FToolMenuSection& Section = Folder->FindOrAddSection(TEXT("DreamGUI"), LOCTEXT("DreamGUISection", "DreamGUI"));
			Section.AddDynamicEntry(TEXT("DreamGUIPsdImport"), FNewToolMenuSectionDelegate::CreateLambda([](FToolMenuSection& InSection)
			{
				const UContentBrowserFolderContext* Context = InSection.FindContext<UContentBrowserFolderContext>();
				if (Context == nullptr || Context->GetSelectedPackagePaths().Num() != 1)
				{
					return;
				}
				const FString Folder = Context->GetSelectedPackagePaths()[0];
				InSection.AddMenuEntry(TEXT("ImportLayeredDocument"),
					LOCTEXT("ImportLayeredDocument", "Import Figma or PSD as DreamUI Widget..."),
					LOCTEXT("ImportLayeredDocumentTip", "Preview a Figma JSON export, PSD or PSB and create a DreamUI widget Blueprint, source and textures."),
					FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([Folder]() { DreamGUIPsdModuleLocal::ImportInto(Folder); })));
				InSection.AddMenuEntry(TEXT("ImportFigmaWithStyleSheet"),
					LOCTEXT("ImportFigmaWithStyleSheet", "Import Figma Widget and Style Sheet..."),
					LOCTEXT("ImportFigmaWithStyleSheetTip", "Also create a separate SS_ asset with reusable control variants. Leaves project settings and existing sheets untouched."),
					FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([Folder]() { DreamGUIPsdModuleLocal::ImportInto(Folder, true); })));
			}));
		}
		if (UToolMenu* Asset = UToolMenus::Get()->ExtendMenu(TEXT("ContentBrowser.AssetContextMenu.DreamWidgetBlueprint")))
		{
			FToolMenuSection& Section = Asset->FindOrAddSection(TEXT("GetAssetActions"));
			Section.AddDynamicEntry(TEXT("DreamGUIPsdReimport"), FNewToolMenuSectionDelegate::CreateLambda([](FToolMenuSection& InSection)
			{
				const UContentBrowserAssetContextMenuContext* Context = InSection.FindContext<UContentBrowserAssetContextMenuContext>();
				if (Context == nullptr)
				{
					return;
				}
				// The menu is built without loading anything; the Blueprints are loaded when the entry is chosen, and the
				// ones no import made say so then.
				const TArray<FAssetData> Selected = Context->SelectedAssets;
				InSection.AddMenuEntry(TEXT("ReimportLayeredDocument"),
					LOCTEXT("ReimportLayeredDocument", "Reimport Figma or PSD"),
					LOCTEXT("ReimportLayeredDocumentTip", "Preview changes and choose how to resolve conflicts before reimporting the design."),
					FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([Selected]()
					{
						for (const FAssetData& Asset : Selected)
						{
							UDreamWidgetBlueprint* Blueprint = Cast<UDreamWidgetBlueprint>(Asset.GetAsset());
							DreamGUIPsdModuleLocal::Preview([Blueprint](bool bDryRun, EDreamDesignMergePolicy Policy, FDreamPsdImportReport& Report)
							{
								return DreamPsdImporter::Reimport(Blueprint, Report, bDryRun, Policy);
							});
						}
					})));
			}));
		}
	}
};

IMPLEMENT_MODULE(FDreamGUIPsdModule, DreamGUIPsd)

#undef LOCTEXT_NAMESPACE
