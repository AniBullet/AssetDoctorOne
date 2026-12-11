// Copyright Bullet.S. MIT License.

#include "AssetDoctorLibrary.h"

#include "AssetDoctorOneSettings.h"
#include "AssetDoctorProfileStore.h"
#include "AssetDoctorScanner.h"
#include "AssetDoctorText.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"

FString UAssetDoctorLibrary::ScanToJson(const TArray<FString>& Folders, bool bDeep)
{
	return FAssetDoctorScanner::ToJson(FAssetDoctorScanner::ScanFolders(Folders, bDeep), FString::Join(Folders, TEXT(", ")));
}

FString UAssetDoctorLibrary::ScanToJsonWithProfile(const TArray<FString>& Folders, bool bDeep, const FString& ProfileFile)
{
	if (ProfileFile.IsEmpty())
	{
		return ScanToJson(Folders, bDeep);
	}
	const FString File = FAssetDoctorProfileStore::ResolveFile(ProfileFile);
	const FAssetDoctorProfileStore::FLoaded Check = FAssetDoctorProfileStore::LoadFile(File);
	if (Check.bUnreadable)
	{
		using namespace AssetDoctor;
		return FromUtf8(ToJsonText(FJsonNode::Object({
			{ "tool", FJsonNode::String("AssetDoctorOne") },
			{ "schema", FJsonNode::Number(1) },
			{ "error", FJsonNode::String("The profile file cannot be used, nothing was scanned: " + ToUtf8(File)) },
			{ "profile", FAssetDoctorProfileStore::CheckNode(Check) },
		})));
	}
	const FAssetDoctorProfileStore::FScopedFile UseFile(File);
	return ScanToJson(Folders, bDeep);
}

FString UAssetDoctorLibrary::ListStandards()
{
	return FAssetDoctorProfileStore::StandardsJson();
}

FString UAssetDoctorLibrary::ValidateProfile(const FString& ProfileFile)
{
	using namespace AssetDoctor;
	const FString File = ProfileFile.IsEmpty() ? FAssetDoctorProfileStore::GetProfilePath() : FAssetDoctorProfileStore::ResolveFile(ProfileFile);
	if (ProfileFile.IsEmpty() && !IFileManager::Get().FileExists(*File))
	{
		// No profile file in the project: nothing to be wrong in.
		return FromUtf8(ToJsonText(ProfileCheckToNode(std::string(), false, {}, 0)));
	}
	return FromUtf8(ToJsonText(FAssetDoctorProfileStore::CheckNode(FAssetDoctorProfileStore::LoadFile(File))));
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
