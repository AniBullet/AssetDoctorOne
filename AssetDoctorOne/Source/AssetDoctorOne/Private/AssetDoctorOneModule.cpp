// Copyright Bullet.S. MIT License.

#include "AssetDoctorText.h"
#include "ContentBrowserMenuContexts.h"
#include "Framework/Docking/TabManager.h"
#include "Modules/ModuleManager.h"
#include "SAssetDoctorPanel.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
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
	}

	virtual void ShutdownModule() override
	{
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
