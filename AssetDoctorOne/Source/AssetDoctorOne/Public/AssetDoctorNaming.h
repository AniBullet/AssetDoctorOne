// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "AssetRegistry/AssetData.h"

/** An asset whose name breaks the convention, with the name it should have. */
struct ASSETDOCTORONE_API FAssetDoctorNameIssue
{
	FAssetData Asset;
	FString SuggestedName;
	/** The suggested name is already taken in that folder, or by another fix in the same batch. Needs a manual rename. */
	bool bConflict = false;
};

/**
 * Naming check and fix. Works on Asset Registry data only, so checking never loads an asset;
 * assets are loaded when they are actually renamed.
 */
class ASSETDOCTORONE_API FAssetDoctorNaming
{
public:
	/** Assets under the given content folders (recursive), minus redirectors, external actors and excluded folders. */
	static void GatherAssets(const TArray<FString>& PackagePaths, TArray<FAssetData>& OutAssets);

	/** Checks the assets against the rules in UAssetDoctorOneSettings. */
	static void CheckAssets(const TArray<FAssetData>& Assets, TArray<FAssetDoctorNameIssue>& OutIssues);

	/** Renames every issue without a conflict. Returns how many renames were handed to the editor. */
	static int32 FixIssues(const TArray<FAssetDoctorNameIssue>& Issues);
};
