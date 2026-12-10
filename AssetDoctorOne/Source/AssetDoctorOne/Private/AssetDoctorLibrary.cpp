// Copyright Bullet.S. MIT License.

#include "AssetDoctorLibrary.h"

#include "AssetDoctorScanner.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"

FString UAssetDoctorLibrary::ScanToJson(const TArray<FString>& Folders, bool bDeep)
{
	return FAssetDoctorScanner::ToJson(FAssetDoctorScanner::ScanFolders(Folders, bDeep), FString::Join(Folders, TEXT(", ")));
}

int32 UAssetDoctorLibrary::FixNaming(const TArray<FString>& Folders)
{
	const TArray<FAssetDoctorRename> Renames = FAssetDoctorScanner::MakeRenames(FAssetDoctorScanner::ScanFolders(Folders, false));
	return Renames.Num() > 0 ? FAssetDoctorScanner::RenameAssets(Renames) : 0;
}

FString UAssetDoctorLibrary::SuggestName(const FString& AssetPath)
{
	// Accepts "/Game/Env/rock" and "/Game/Env/rock.rock".
	const FString PackageName = FPackageName::ObjectPathToPackageName(AssetPath);
	TArray<FAssetData> Assets;
	FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().GetAssetsByPackageName(FName(*PackageName), Assets);

	for (const FAssetDoctorIssue& Issue : FAssetDoctorScanner::Scan(Assets).Issues)
	{
		if (Issue.CanAutoFix())
		{
			return Issue.SuggestedName;
		}
	}
	return FString();
}
