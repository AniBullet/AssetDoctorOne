// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "AssetDoctorOneSettings.generated.h"

/**
 * Editor Preferences > Plugins > Asset Doctor One: what only one person decides.
 * Saved per user and project (Saved/Config/.../EditorPerProjectUserSettings.ini), never to a file the team shares.
 * What the project checks lives in the profile file (Config/AssetDoctorOne/Profile.json), not here.
 */
UCLASS(config = EditorPerProjectUserSettings, meta = (DisplayName = "Asset Doctor One"))
class ASSETDOCTORONE_API UAssetDoctorOneSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetContainerName() const override { return FName(TEXT("Editor")); }
	virtual FName GetCategoryName() const override { return FName(TEXT("Plugins")); }

	/** Show a notice when newly created or imported assets break the naming rules, with a link to fix them. */
	UPROPERTY(config, EditAnywhere, Category = "Scan", meta = (DisplayName = "新资产命名提示 | Notify On New Assets"))
	bool bNotifyOnNewAssets = true;

	/** After renaming, fix up the redirectors left at the old names right away, so nothing is left to clean by hand. */
	UPROPERTY(config, EditAnywhere, Category = "Naming", meta = (DisplayName = "改名后自动清理重定向器 | Fix Redirectors After Rename"))
	bool bFixRedirectorsAfterRename = true;
};
