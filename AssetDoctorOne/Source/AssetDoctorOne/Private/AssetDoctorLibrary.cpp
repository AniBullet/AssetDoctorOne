// Copyright Bullet.S. MIT License.

#include "AssetDoctorLibrary.h"

#include "AssetDoctorLog.h"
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

namespace
{
	bool Finish(const FAssetDoctorProfileStore::FWriteResult& Result)
	{
		if (!Result.Notice.IsEmpty())
		{
			if (Result.bSaved)
			{
				UE_LOG(LogAssetDoctor, Log, TEXT("%s"), *Result.Notice.ToString());
			}
			else
			{
				UE_LOG(LogAssetDoctor, Warning, TEXT("%s"), *Result.Notice.ToString());
			}
		}
		return Result.bSaved;
	}

	bool IsContentPath(const FString& Path)
	{
		return Path.StartsWith(TEXT("/")) && Path.Len() > 1;
	}
}

bool UAssetDoctorLibrary::IgnoreIssue(const FString& RuleId, const FString& Path)
{
	FString KnownRule;
	for (const AssetDoctor::FRule* Rule : AssetDoctor::RulesInListOrder())
	{
		if (RuleId.Equals(FString(UTF8_TO_TCHAR(Rule->Id)), ESearchCase::IgnoreCase))
		{
			KnownRule = UTF8_TO_TCHAR(Rule->Id);
		}
	}
	if (KnownRule.IsEmpty() || !IsContentPath(Path))
	{
		UE_LOG(LogAssetDoctor, Warning, TEXT("IgnoreIssue needs a rule id such as \"Naming.Affix\" and a content path such as \"/Game/Env/rock\"; got \"%s\" and \"%s\"."), *RuleId, *Path);
		return false;
	}
	return Finish(FAssetDoctorProfileStore::IgnoreIssue(KnownRule + TEXT("|") + FPackageName::ObjectPathToPackageName(Path)));
}

bool UAssetDoctorLibrary::IgnoreAsset(const FString& AssetPath)
{
	if (!IsContentPath(AssetPath))
	{
		UE_LOG(LogAssetDoctor, Warning, TEXT("IgnoreAsset needs a content path such as \"/Game/Env/rock\"; got \"%s\"."), *AssetPath);
		return false;
	}
	return Finish(FAssetDoctorProfileStore::IgnoreAsset(FPackageName::ObjectPathToPackageName(AssetPath)));
}

bool UAssetDoctorLibrary::ExcludeFolder(const FString& Folder)
{
	if (!IsContentPath(Folder))
	{
		UE_LOG(LogAssetDoctor, Warning, TEXT("ExcludeFolder needs a content folder such as \"/Game/ThirdParty\"; got \"%s\"."), *Folder);
		return false;
	}
	return Finish(FAssetDoctorProfileStore::ExcludeFolder(Folder));
}

bool UAssetDoctorLibrary::RestoreDefaultProfile()
{
	return Finish(FAssetDoctorProfileStore::RestoreDefault());
}

FString UAssetDoctorLibrary::MigrateLegacySettings()
{
	const FAssetDoctorProfileStore::FMigrationResult Result = FAssetDoctorProfileStore::MigrateLegacySettings();
	if (!Result.Notice.IsEmpty())
	{
		UE_LOG(LogAssetDoctor, Log, TEXT("%s"), *Result.Notice.ToString());
	}
	using AssetDoctor::FJsonNode;
	return AssetDoctor::FromUtf8(AssetDoctor::ToJsonText(FJsonNode::Object({
		{ "migrated", FJsonNode::Bool(Result.bMigrated) },
		{ "failed", FJsonNode::Bool(Result.bFailed) },
		{ "legacyFile", FJsonNode::String(AssetDoctor::ToUtf8(Result.LegacyFile)) },
		{ "profileFile", FJsonNode::String(AssetDoctor::ToUtf8(Result.ProfileFile)) },
		{ "notice", FJsonNode::String(AssetDoctor::ToUtf8(Result.Notice.ToString())) },
	})));
}

bool UAssetDoctorLibrary::DeleteLegacySettings()
{
	return Finish(FAssetDoctorProfileStore::DeleteLegacySettings());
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
