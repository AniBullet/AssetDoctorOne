// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "AssetDoctorTypes.h"

/**
 * Scan and fix. Scanning reads Asset Registry data only, so it never loads an asset;
 * assets are loaded when they are actually renamed.
 */
class ASSETDOCTORONE_API FAssetDoctorScanner
{
public:
	/** Every rule, in display order, with texts in the editor's current language. */
	static TArray<FAssetDoctorRuleInfo> GetRules();

	/** Assets under the given content folders (recursive), minus redirectors, external actors, excluded folders and ignored assets. */
	static void GatherAssets(const TArray<FString>& Folders, TArray<FAssetData>& OutAssets);

	/** Runs every enabled rule from UAssetDoctorOneSettings over the assets. */
	static FAssetDoctorReport Scan(const TArray<FAssetData>& Assets);

	/** Empty text when NewName can be used for the asset, otherwise the reason it cannot. Does not look at other pending renames. */
	static FText ValidateNewName(const FAssetData& Asset, const FString& NewName);

	/** Renames in one batch through the editor (source control checkout, reference fix-up). Returns how many assets now carry their new name. */
	static int32 RenameAssets(const TArray<FAssetDoctorRename>& Renames);

	/** Fixes up and deletes the redirectors left in the folders (recursive). Returns how many were found. */
	static int32 FixUpRedirectors(const TArray<FString>& Folders);

	/** Writes the report as a standalone HTML file under Saved/AssetDoctorOne and returns its path, empty on failure. */
	static FString ExportHtml(const FAssetDoctorReport& Report, const FString& ScopeLabel);
};
