// Copyright Bullet.S. MIT License.

#include "AssetDoctorLibrary.h"

#include "AssetDoctorOneSettings.h"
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
	if (Renames.Num() == 0)
	{
		return 0;
	}
	const int32 NumRenamed = FAssetDoctorScanner::RenameAssets(Renames);
	if (GetDefault<UAssetDoctorOneSettings>()->bFixRedirectorsAfterRename)
	{
		FAssetDoctorScanner::FixUpRedirectors(Folders);
	}
	return NumRenamed;
}

int32 UAssetDoctorLibrary::FixAll(const TArray<FString>& Folders)
{
	// Settings first: renaming afterwards keeps the issues' asset paths valid while they are applied.
	const FAssetDoctorReport Report = FAssetDoctorScanner::ScanFolders(Folders, false);
	const int32 NumChanged = FAssetDoctorScanner::ApplySettingFixes(Report.Issues) + FAssetDoctorScanner::DeleteEmptyFolders(Report.Issues);
	return NumChanged + FixNaming(Folders);
}

FString UAssetDoctorLibrary::SuggestName(const FString& AssetPath)
{
	// Accepts "/Game/Env/rock" and "/Game/Env/rock.rock".
	const FString PackageName = FPackageName::ObjectPathToPackageName(AssetPath);
	TArray<FAssetData> Assets;
	FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().GetAssetsByPackageName(FName(*PackageName), Assets);

	for (const FAssetDoctorIssue& Issue : FAssetDoctorScanner::Scan(Assets).Issues)
	{
		if (Issue.IsRename())
		{
			return Issue.SuggestedName;
		}
	}
	return FString();
}
