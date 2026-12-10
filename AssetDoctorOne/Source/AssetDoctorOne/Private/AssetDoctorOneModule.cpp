// Copyright Bullet.S. MIT License.

#include "ContentBrowserMenuContexts.h"
#include "Framework/Docking/TabManager.h"
#include "Modules/ModuleManager.h"
#include "SAssetDoctorPanel.h"
#include "ToolMenus.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "AssetDoctorOne"

class FAssetDoctorOneModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabId, FOnSpawnTab::CreateStatic(&FAssetDoctorOneModule::SpawnTab))
			.SetDisplayName(LOCTEXT("TabTitle", "Asset Doctor"))
			.SetTooltipText(LOCTEXT("TabTooltip", "Check asset names against the project's naming convention and fix them in one go."))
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
		const FText Label = LOCTEXT("CheckNaming", "Check Naming (Asset Doctor)");

		UToolMenu* FolderMenu = UToolMenus::Get()->ExtendMenu("ContentBrowser.FolderContextMenu");
		FolderMenu->FindOrAddSection("PathViewFolderOptions").AddMenuEntry(
			"AssetDoctorCheckFolder",
			Label,
			LOCTEXT("CheckFolderTip", "Check the names of all assets in the selected folders, including subfolders."),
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
			LOCTEXT("CheckAssetsTip", "Check the names of the selected assets."),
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

#undef LOCTEXT_NAMESPACE

IMPLEMENT_MODULE(FAssetDoctorOneModule, AssetDoctorOne)
