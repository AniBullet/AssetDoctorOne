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

/**
 * The scan's view of the profile: for an asset or a folder, what each standard runs. It holds one profile for the whole
 * scan, and answers class chains from the Asset Registry (unloaded Blueprint classes resolve too), cached per class.
 */
class FAssetDoctorPlanner
{
public:
	using FClassChain = std::vector<std::basic_string<TCHAR>>;
	using FChainRef = TSharedRef<const FClassChain>;

	/** The profile in force. */
	FAssetDoctorPlanner();
	explicit FAssetDoctorPlanner(AssetDoctor::FProfile Profile);
	explicit FAssetDoctorPlanner(FAssetDoctorProfileStore::FLoaded Loaded);

	/** Where the profile came from and what in it was not understood. */
	const FAssetDoctorProfileStore::FLoaded& GetLoaded() const { return Loaded; }

	/** Sets the severity of every issue to what the profile says for the asset or folder it is about, and notes the profile file and its problems on the report. */
	void Apply(FAssetDoctorReport& Report);

	/** The severity the profile gives one finding. */
	EAssetDoctorSeverity SeverityOf(const FAssetDoctorIssue& Issue);

	const AssetDoctor::FResolver& GetResolver() const { return *Resolver; }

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
