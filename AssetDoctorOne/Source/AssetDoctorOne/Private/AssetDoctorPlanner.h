// Copyright Bullet.S. MIT License.

#pragma once

#include "AssetDoctorProfileStore.h"
#include "AssetDoctorTypes.h"
#include "AssetRegistry/AssetData.h"
#include "CoreMinimal.h"
#include "Core/Profile.h"

#include <memory>
#include <string>
#include <vector>

/** A rule level as a report severity. Off has no severity; it maps to Info, callers never ask for it. */
EAssetDoctorSeverity ToReportSeverity(AssetDoctor::ERuleLevel Level);

/**
 * The scan's view of the profile: for an asset or a folder, what each standard runs. One planner holds one profile for a whole scan
 * (gather, scan, deep scan, ignored findings), and answers class chains from the Asset Registry (unloaded Blueprint classes resolve
 * too), cached per class.
 */
class FAssetDoctorPlanner
{
public:
	using FClassChain = std::vector<std::basic_string<TCHAR>>;
	using FChainRef = TSharedRef<const FClassChain>;

	/** The project's profile in force. */
	FAssetDoctorPlanner();
	/** A profile loaded by the caller: another file to try (-Profile=<file>, scan_to_json_with_profile). */
	explicit FAssetDoctorPlanner(FAssetDoctorProfileStore::FLoaded Loaded);

	/**
	 * Finishes a report made with this profile: drops the findings it ignores, recounts the assets with issues, sets every severity to
	 * what the profile says for the asset or folder, and notes the profile file and its problems. Running it again changes nothing.
	 */
	void Apply(FAssetDoctorReport& Report);

	/** The severity the profile gives one finding. */
	EAssetDoctorSeverity SeverityOf(const FAssetDoctorIssue& Issue);

	/** Class first, then ancestors. */
	FChainRef GetClassChain(const FTopLevelAssetPath& ClassPath);

	/** What a standard does for an asset: the entry that rules the asset's folder and class. */
	AssetDoctor::FStandardPlan ForAsset(const char* StandardId, const FAssetData& Asset);

	/** What a standard does for a folder (type selectors never cover a folder). */
	AssetDoctor::FStandardPlan ForFolder(const char* StandardId, const FString& FolderPath) const;

	bool IsExcluded(const FString& PackagePath) const;
	bool IsAssetIgnored(const FName PackageName) const;
	bool IsIssueIgnored(const FName RuleId, const FString& PathOrPackage) const;

private:
	FAssetDoctorProfileStore::FLoaded Loaded; // its Profile has moved into the resolver
	std::unique_ptr<AssetDoctor::FResolver> Resolver;
	TMap<FTopLevelAssetPath, FChainRef> ChainCache;
	TMap<FTopLevelAssetPath, TSharedRef<const std::vector<std::string>>> Utf8ChainCache;
};
