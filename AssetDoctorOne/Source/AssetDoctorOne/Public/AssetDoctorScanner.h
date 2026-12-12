// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "AssetDoctorTypes.h"

class FAssetDoctorPlanner;

/**
 * Scan and fix. Scanning reads Asset Registry data only, so it never loads an asset;
 * assets are loaded when they are actually renamed.
 *
 * The scan functions without a planner load the project's profile themselves. A caller that runs several of them for one result
 * (gather, scan, deep scan) passes one FAssetDoctorPlanner to all, so the profile is read once and every step sees the same one.
 */
class ASSETDOCTORONE_API FAssetDoctorScanner
{
public:
	/** Every rule, in display order, with texts in the editor's current language. */
	static TArray<FAssetDoctorRuleInfo> GetRules();

	/** Assets under the given content folders (recursive), minus redirectors, external actors, excluded folders and ignored assets. */
	static void GatherAssets(const TArray<FString>& Folders, TArray<FAssetData>& OutAssets);
	static void GatherAssets(const FAssetDoctorPlanner& Planner, const TArray<FString>& Folders, TArray<FAssetData>& OutAssets);

	/**
	 * Runs the rules the profile switches on over the assets: for each asset, the profile entry that rules it decides which rules run, at what level and with which parameters.
	 * Folders is the scanned scope, if any: it adds the checks that are about folders rather than assets (empty folders, leftover redirectors).
	 */
	static FAssetDoctorReport Scan(const TArray<FAssetData>& Assets, const TArray<FString>& Folders = TArray<FString>());
	static FAssetDoctorReport Scan(FAssetDoctorPlanner& Planner, const TArray<FAssetData>& Assets, const TArray<FString>& Folders = TArray<FString>());

	/**
	 * Adds the findings of the deep rules to a report made by Scan. Loads every Blueprint, static mesh and sound wave
	 * in Assets, so it is slow on big folders; the user can cancel, which keeps what was found so far.
	 */
	static void DeepScan(const TArray<FAssetData>& Assets, FAssetDoctorReport& Report);
	static void DeepScan(FAssetDoctorPlanner& Planner, const TArray<FAssetData>& Assets, FAssetDoctorReport& Report);

	/** The entry that the profile's ignored issues hold for one finding: "RuleId|/Game/Path". */
	static FString MakeIgnoreKey(const FAssetDoctorIssue& Issue);

	/** Recomputes NumAssetsWithIssues after issues were removed from a report. */
	static void RecountAssetsWithIssues(FAssetDoctorReport& Report);

	/** GatherAssets + Scan (+ DeepScan) in one call, for scripts and the commandlet. */
	static FAssetDoctorReport ScanFolders(const TArray<FString>& Folders, bool bDeep);
	static FAssetDoctorReport ScanFolders(FAssetDoctorPlanner& Planner, const TArray<FString>& Folders, bool bDeep);

	/** Auto-fixable issues of the report as renames, minus the ones whose new name is invalid or taken. */
	static TArray<FAssetDoctorRename> MakeRenames(const FAssetDoctorReport& Report);

	/** Empty text when NewName can be used for the asset, otherwise the reason it cannot. Does not look at other pending renames. */
	static FText ValidateNewName(const FAssetData& Asset, const FString& NewName);

	/** Renames in one batch through the editor (source control checkout, reference fix-up). Returns how many assets now carry their new name. */
	static int32 RenameAssets(const TArray<FAssetDoctorRename>& Renames);

	/** Applies the one-click setting fixes (issues with a FixLabel) and saves the changed assets, checking them out first under source control.
	 *  Returns how many were changed and saved; OutNumUnsaved gets the ones changed in memory that could not be saved (checkout refused or failed). */
	static int32 ApplySettingFixes(const TArray<FAssetDoctorIssue>& Issues, int32* OutNumUnsaved = nullptr);

	/** Deletes the folders of the "Folder.Empty" issues, but only those with no file at all on disk. Returns how many were deleted. */
	static int32 DeleteEmptyFolders(const TArray<FAssetDoctorIssue>& Issues);

	/** Fixes up and deletes the redirectors left in the folders (recursive). Returns how many were found. */
	static int32 FixUpRedirectors(const TArray<FString>& Folders);

	/**
	 * Writes the report as a standalone HTML file and returns its full path, empty on failure.
	 * OutputFile: where to write it (relative paths from the project folder); empty = a new timestamped file under Saved/AssetDoctorOne.
	 */
	static FString ExportHtml(const FAssetDoctorReport& Report, const FString& ScopeLabel, const FString& OutputFile = FString());

	/** The report as JSON text. Rule ids and field names are stable; see docs/AGENT_USAGE.md. */
	static FString ToJson(const FAssetDoctorReport& Report, const FString& ScopeLabel);
};
