// Copyright Bullet.S. MIT License.

#include "AssetDoctorLog.h"
#include "AssetDoctorMcp.h"
#include "AssetDoctorOneSettings.h"
#include "AssetDoctorProfileStore.h"
#include "AssetDoctorScanner.h"
#include "AssetDoctorText.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Containers/Ticker.h"
#include "ContentBrowserMenuContexts.h"
#include "Framework/Docking/TabManager.h"
#include "HAL/IConsoleManager.h"
#include "Interfaces/IPluginManager.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Modules/ModuleManager.h"
#include "SAssetDoctorPanel.h"
#include "Brushes/SlateImageBrush.h"
#include "Styling/SlateStyle.h"
#include "Styling/SlateStyleRegistry.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

using AssetDoctor::Tr;

DEFINE_LOG_CATEGORY(LogAssetDoctor);

namespace
{
	/** "AssetDoctor.Scan /Game/Env deep": the check without the panel, results in the Output Log. Handy when the UI is what is being debugged. */
	void ScanFromConsole(const TArray<FString>& Args)
	{
		TArray<FString> Folders;
		bool bDeep = false;
		for (const FString& Arg : Args)
		{
			if (Arg.StartsWith(TEXT("/")))
			{
				Folders.Add(Arg);
			}
			else if (Arg.Equals(TEXT("deep"), ESearchCase::IgnoreCase))
			{
				bDeep = true;
			}
		}
		if (Folders.Num() == 0)
		{
			Folders.Add(TEXT("/Game"));
		}

		const FAssetDoctorReport Report = FAssetDoctorScanner::ScanFolders(Folders, bDeep);
		for (const FAssetDoctorIssue& Issue : Report.Issues)
		{
			UE_LOG(LogAssetDoctor, Display, TEXT("%s  %s  %s"), *Issue.RuleId.ToString(),
				Issue.IsFolderIssue() ? *Issue.FolderPath : *Issue.Asset.PackageName.ToString(),
				Issue.IsRename() ? *(TEXT("-> ") + Issue.SuggestedName) : *Issue.Detail.ToString());
		}
		UE_LOG(LogAssetDoctor, Display, TEXT("%s: %d assets, %d issues, %d redirectors, %.2f s"),
			*FString::Join(Folders, TEXT(", ")), Report.NumAssets, Report.Issues.Num(), Report.NumRedirectors, Report.Seconds);
	}

	FAutoConsoleCommand ScanCommand(
		TEXT("AssetDoctor.Scan"),
		TEXT("Checks content folders and prints the findings to the log. Usage: AssetDoctor.Scan [/Game/Folder ...] [deep]"),
		FConsoleCommandWithArgsDelegate::CreateStatic(&ScanFromConsole));
}

class FAssetDoctorOneModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		RegisterStyle();
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabId, FOnSpawnTab::CreateStatic(&FAssetDoctorOneModule::SpawnTab))
			.SetDisplayName(INVTEXT("Asset Doctor"))
			.SetIcon(Glyph())
			.SetTooltipText(Tr(TEXT("Check assets against the project's conventions and fix naming in one go."), TEXT("按项目规范给资产体检，命名问题一键修复。")))
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory());

		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FAssetDoctorOneModule::RegisterMenus));

		if (!IsRunningCommandlet())
		{
			FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().OnInMemoryAssetCreated().AddRaw(this, &FAssetDoctorOneModule::OnAssetCreated);
			AssetDoctorMcp::Register();
			// A little later: source control and Slate are up by then, and opening the editor is not held back.
			MigrationTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FAssetDoctorOneModule::MigrateOldSettings), 3.f);
		}
	}

	virtual void ShutdownModule() override
	{
		AssetDoctorMcp::Unregister();
		if (FAssetRegistryModule* Registry = FModuleManager::GetModulePtr<FAssetRegistryModule>("AssetRegistry"))
		{
			Registry->Get().OnInMemoryAssetCreated().RemoveAll(this);
		}
		FTSTicker::GetCoreTicker().RemoveTicker(NewAssetsTicker);
		FTSTicker::GetCoreTicker().RemoveTicker(MigrationTicker);

		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
		FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabId);
		if (Style.IsValid())
		{
			FSlateStyleRegistry::UnRegisterSlateStyle(*Style);
			Style.Reset();
		}
	}

private:
	static const FName TabId;
	static const FName StyleName;
	static TSharedPtr<FSlateStyleSet> Style;

	/**
	 * One-colour glyphs made by Tools/make_icon.py, tinted by Slate like the engine's own icons: Glyph.svg is drawn on a 16 px
	 * grid for the tab and menus, Toolbar.svg on the 20 px grid of the engine's toolbar icons, so neither is scaled into a blur.
	 */
	static void RegisterStyle()
	{
		Style = MakeShared<FSlateStyleSet>(StyleName);
		Style->SetContentRoot(IPluginManager::Get().FindPlugin(TEXT("AssetDoctorOne"))->GetBaseDir() / TEXT("Resources"));
		const FString Glyph = Style->RootToContentDir(TEXT("Icons/Glyph"), TEXT(".svg"));
		Style->Set("AssetDoctor.Glyph", new FSlateVectorImageBrush(Glyph, FVector2D(16.f, 16.f)));
		Style->Set("AssetDoctor.Toolbar", new FSlateVectorImageBrush(Style->RootToContentDir(TEXT("Icons/Toolbar"), TEXT(".svg")), FVector2D(20.f, 20.f)));
		FSlateStyleRegistry::RegisterSlateStyle(*Style);
	}

	static FSlateIcon Glyph()
	{
		return FSlateIcon(StyleName, "AssetDoctor.Glyph");
	}

	static TSharedRef<SDockTab> SpawnTab(const FSpawnTabArgs& Args)
	{
		return SNew(SDockTab).TabRole(ETabRole::NomadTab)
		[
			SNew(SAssetDoctorPanel)
		];
	}

	static void ScanInTab(const TArray<FString>& Folders, const TArray<FAssetData>& Assets)
	{
		if (const TSharedPtr<SDockTab> Tab = FGlobalTabmanager::Get()->TryInvokeTab(TabId))
		{
			StaticCastSharedRef<SAssetDoctorPanel>(Tab->GetContent())->Scan(Folders, Assets);
		}
	}

	// ---- A project that still has the old settings file and no profile file ----

	/** Once per project: the old settings become the profile file, and the user is told, with a button to delete the old file. Never deletes by itself. */
	bool MigrateOldSettings(float)
	{
		MigrationTicker.Reset();
		const FAssetDoctorProfileStore::FMigrationResult Result = FAssetDoctorProfileStore::MigrateLegacySettings();
		if (Result.Notice.IsEmpty())
		{
			return false;
		}
		UE_LOG(LogAssetDoctor, Log, TEXT("%s"), *Result.Notice.ToString());

		FNotificationInfo Info(Result.bMigrated
			? Tr(TEXT("Asset Doctor: old settings migrated"), TEXT("Asset Doctor：旧设置已迁移"))
			: Tr(TEXT("Asset Doctor: old settings not migrated"), TEXT("Asset Doctor：旧设置没能迁移")));
		Info.SubText = Result.Notice;
		Info.Image = Style.IsValid() ? Style->GetBrush("AssetDoctor.Glyph") : nullptr;
		if (!Result.bMigrated)
		{
			Info.ExpireDuration = 15.f;
			FSlateNotificationManager::Get().AddNotification(Info);
			return false;
		}

		// The buttons act on the notice they sit in, which does not exist yet when they are made.
		const TSharedRef<TWeakPtr<SNotificationItem>> Item = MakeShared<TWeakPtr<SNotificationItem>>();
		auto Close = [Item](SNotificationItem::ECompletionState State)
		{
			if (const TSharedPtr<SNotificationItem> Pinned = Item->Pin())
			{
				Pinned->SetCompletionState(State);
				Pinned->ExpireAndFadeout();
			}
		};
		Info.bFireAndForget = false;
		Info.bUseLargeFont = false;
		Info.ButtonDetails.Add(FNotificationButtonInfo(
			Tr(TEXT("Delete old settings"), TEXT("删除旧配置")),
			Tr(TEXT("Delete Config/DefaultAssetDoctorOne.ini (marked for delete under source control). Nothing reads it any more."), TEXT("删除 Config/DefaultAssetDoctorOne.ini（版本控制下标记删除）。之后没有任何东西再读它。")),
			FSimpleDelegate::CreateLambda([Close]
			{
				const FAssetDoctorProfileStore::FWriteResult Deleted = FAssetDoctorProfileStore::DeleteLegacySettings();
				if (!Deleted.Notice.IsEmpty())
				{
					UE_LOG(LogAssetDoctor, Warning, TEXT("%s"), *Deleted.Notice.ToString());
				}
				Close(Deleted.bSaved ? SNotificationItem::CS_Success : SNotificationItem::CS_Fail);
			}),
			SNotificationItem::CS_Pending));
		Info.ButtonDetails.Add(FNotificationButtonInfo(
			Tr(TEXT("Keep"), TEXT("保留")),
			Tr(TEXT("Leave the old file where it is. You will not be asked again."), TEXT("旧文件原样留着，不会再问。")),
			FSimpleDelegate::CreateLambda([Close] { Close(SNotificationItem::CS_None); }),
			SNotificationItem::CS_Pending));
		*Item = FSlateNotificationManager::Get().AddNotification(Info);
		if (const TSharedPtr<SNotificationItem> Added = Item->Pin())
		{
			Added->SetCompletionState(SNotificationItem::CS_Pending);
		}
		return false; // one shot
	}

	FTSTicker::FDelegateHandle MigrationTicker;

	// ---- Notice for new assets with a non-conforming name ----

	void OnAssetCreated(UObject* Object)
	{
		if (!Object || !Object->IsAsset() || !GetDefault<UAssetDoctorOneSettings>()->bNotifyOnNewAssets)
		{
			return;
		}
		// Imports and duplications create many assets in a row: collect them and report once.
		NewAssets.Add(Object);
		if (!NewAssetsTicker.IsValid())
		{
			NewAssetsTicker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateRaw(this, &FAssetDoctorOneModule::ReportNewAssets), 1.f);
		}
	}

	bool ReportNewAssets(float)
	{
		NewAssetsTicker.Reset();

		TArray<FAssetData> Assets;
		for (const TWeakObjectPtr<UObject>& Object : NewAssets)
		{
			// Project content only; transient and engine packages are none of our business.
			if (Object.IsValid() && Object->GetPathName().StartsWith(TEXT("/Game/")))
			{
				Assets.Add(FAssetData(Object.Get()));
			}
		}
		NewAssets.Reset();

		// Kept as objects, not asset data: by the time the link is clicked they may have been renamed or deleted.
		TArray<TWeakObjectPtr<UObject>> Misnamed;
		FString Example;
		for (const FAssetDoctorIssue& Issue : FAssetDoctorScanner::Scan(Assets).Issues)
		{
			if (Issue.IsRename())
			{
				if (Misnamed.Num() == 0)
				{
					Example = Issue.Asset.AssetName.ToString() + TEXT(" → ") + Issue.SuggestedName;
				}
				Misnamed.Add(Issue.Asset.GetAsset());
			}
		}
		if (Misnamed.Num() > 0)
		{
			FNotificationInfo Info(Misnamed.Num() == 1
				? FText::Format(Tr(TEXT("Naming: {0}"), TEXT("命名建议：{0}")), FText::FromString(Example))
				: FText::Format(Tr(TEXT("{0} new assets break the naming rules, e.g. {1}"), TEXT("{0} 个新资产命名不规范，如 {1}")), Misnamed.Num(), FText::FromString(Example)));
			Info.ExpireDuration = 8.f;
			Info.Image = Style.IsValid() ? Style->GetBrush("AssetDoctor.Glyph") : nullptr;
			Info.HyperlinkText = Tr(TEXT("Review and fix"), TEXT("查看并修复"));
			Info.Hyperlink = FSimpleDelegate::CreateLambda([Misnamed]
			{
				TArray<FAssetData> Current;
				for (const TWeakObjectPtr<UObject>& Object : Misnamed)
				{
					if (Object.IsValid())
					{
						Current.Add(FAssetData(Object.Get()));
					}
				}
				if (Current.Num() > 0)
				{
					ScanInTab({}, Current);
				}
			});
			FSlateNotificationManager::Get().AddNotification(Info);
		}
		return false; // one shot
	}

	TArray<TWeakObjectPtr<UObject>> NewAssets;
	FTSTicker::FDelegateHandle NewAssetsTicker;

	static FToolUIAction MakeAction(FToolMenuExecuteAction Execute)
	{
		FToolUIAction Action;
		Action.ExecuteAction = MoveTemp(Execute);
		return Action;
	}

	void RegisterMenus()
	{
		FToolMenuOwnerScoped OwnerScoped(this);

		// Next to Play in the level editor's toolbar: one click opens the panel.
		UToolMenu* Toolbar = UToolMenus::Get()->ExtendMenu("LevelEditor.LevelEditorToolBar.PlayToolBar");
		Toolbar->FindOrAddSection("AssetDoctor").AddEntry(FToolMenuEntry::InitToolBarButton(
			"AssetDoctorOpen",
			FUIAction(FExecuteAction::CreateLambda([] { FGlobalTabmanager::Get()->TryInvokeTab(TabId); })),
			INVTEXT("Asset Doctor"),
			Tr(TEXT("Open Asset Doctor: check assets against the project's conventions and fix them."), TEXT("打开 Asset Doctor：按项目规范检查资产并修复。")),
			FSlateIcon(StyleName, "AssetDoctor.Toolbar")));
		const FText Label = Tr(TEXT("Check with Asset Doctor"), TEXT("用 Asset Doctor 检查"));

		UToolMenu* FolderMenu = UToolMenus::Get()->ExtendMenu("ContentBrowser.FolderContextMenu");
		FolderMenu->FindOrAddSection("PathViewFolderOptions").AddMenuEntry(
			"AssetDoctorCheckFolder",
			Label,
			Tr(TEXT("Check every asset in the selected folders, including subfolders."), TEXT("检查选中文件夹（含子文件夹）里的所有资产。")),
			Glyph(),
			MakeAction(FToolMenuExecuteAction::CreateLambda([](const FToolMenuContext& Context)
			{
				if (const UContentBrowserFolderContext* FolderContext = Context.FindContext<UContentBrowserFolderContext>())
				{
					ScanInTab(FolderContext->GetSelectedPackagePaths(), {});
				}
			})));

		UToolMenu* AssetMenu = UToolMenus::Get()->ExtendMenu("ContentBrowser.AssetContextMenu");
		AssetMenu->FindOrAddSection("CommonAssetActions").AddMenuEntry(
			"AssetDoctorCheckAssets",
			Label,
			Tr(TEXT("Check the selected assets."), TEXT("检查选中的资产。")),
			Glyph(),
			MakeAction(FToolMenuExecuteAction::CreateLambda([](const FToolMenuContext& Context)
			{
				if (const UContentBrowserAssetContextMenuContext* AssetContext = Context.FindContext<UContentBrowserAssetContextMenuContext>())
				{
					ScanInTab({}, AssetContext->SelectedAssets);
				}
			})));
	}
};

const FName FAssetDoctorOneModule::TabId("AssetDoctorOne");
const FName FAssetDoctorOneModule::StyleName("AssetDoctorOneStyle");
TSharedPtr<FSlateStyleSet> FAssetDoctorOneModule::Style;

IMPLEMENT_MODULE(FAssetDoctorOneModule, AssetDoctorOne)
