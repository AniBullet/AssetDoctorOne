// Copyright Bullet.S. MIT License.

#include "AssetDoctorOneSettings.h"
#include "AssetDoctorScanner.h"
#include "AssetDoctorText.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Containers/Ticker.h"
#include "ContentBrowserMenuContexts.h"
#include "Framework/Docking/TabManager.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Modules/ModuleManager.h"
#include "SAssetDoctorPanel.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Notifications/SNotificationList.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

using AssetDoctor::Tr;

class FAssetDoctorOneModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabId, FOnSpawnTab::CreateStatic(&FAssetDoctorOneModule::SpawnTab))
			.SetDisplayName(INVTEXT("Asset Doctor"))
			.SetTooltipText(Tr(TEXT("Check assets against the project's conventions and fix naming in one go."), TEXT("按项目规范给资产体检，命名问题一键修复。")))
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory());

		UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FAssetDoctorOneModule::RegisterMenus));

		if (!IsRunningCommandlet())
		{
			FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().OnInMemoryAssetCreated().AddRaw(this, &FAssetDoctorOneModule::OnAssetCreated);
		}
	}

	virtual void ShutdownModule() override
	{
		if (FAssetRegistryModule* Registry = FModuleManager::GetModulePtr<FAssetRegistryModule>("AssetRegistry"))
		{
			Registry->Get().OnInMemoryAssetCreated().RemoveAll(this);
		}
		FTSTicker::GetCoreTicker().RemoveTicker(NewAssetsTicker);

		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
		FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabId);
	}

private:
	static const FName TabId;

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

		TArray<FAssetData> Misnamed;
		FString Example;
		for (const FAssetDoctorIssue& Issue : FAssetDoctorScanner::Scan(Assets).Issues)
		{
			if (Issue.CanAutoFix())
			{
				if (Misnamed.Num() == 0)
				{
					Example = Issue.Asset.AssetName.ToString() + TEXT(" → ") + Issue.SuggestedName;
				}
				Misnamed.Add(Issue.Asset);
			}
		}
		if (Misnamed.Num() > 0)
		{
			FNotificationInfo Info(Misnamed.Num() == 1
				? FText::Format(Tr(TEXT("Naming: {0}"), TEXT("命名建议：{0}")), FText::FromString(Example))
				: FText::Format(Tr(TEXT("{0} new assets break the naming rules, e.g. {1}"), TEXT("{0} 个新资产命名不规范，如 {1}")), Misnamed.Num(), FText::FromString(Example)));
			Info.ExpireDuration = 8.f;
			Info.HyperlinkText = Tr(TEXT("Review and fix"), TEXT("查看并修复"));
			Info.Hyperlink = FSimpleDelegate::CreateLambda([Misnamed] { ScanInTab({}, Misnamed); });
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
		const FText Label = Tr(TEXT("Check with Asset Doctor"), TEXT("用 Asset Doctor 检查"));

		UToolMenu* FolderMenu = UToolMenus::Get()->ExtendMenu("ContentBrowser.FolderContextMenu");
		FolderMenu->FindOrAddSection("PathViewFolderOptions").AddMenuEntry(
			"AssetDoctorCheckFolder",
			Label,
			Tr(TEXT("Check every asset in the selected folders, including subfolders."), TEXT("检查选中文件夹（含子文件夹）里的所有资产。")),
			FSlateIcon(),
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
			FSlateIcon(),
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

IMPLEMENT_MODULE(FAssetDoctorOneModule, AssetDoctorOne)
