// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "AssetDoctorLibrary.generated.h"

/**
 * Script entry points: Editor Utility Blueprints and Python (unreal.AssetDoctorLibrary).
 * Made for automation and AI agents. On UE 5.8+ with the MCP plugin enabled the same calls are also MCP tools (AssetDoctorMcp.h).
 */
UCLASS()
class ASSETDOCTORONE_API UAssetDoctorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Checks every asset under the content folders (recursive) and returns the report as JSON text.
	 * @param Folders   Content folders such as "/Game" or "/Game/Env".
	 * @param bDeep     Also run the rules that load assets (Blueprint compile state, lightmap UVs, sample rates...). Slow on big folders.
	 */
	UFUNCTION(BlueprintCallable, Category = "Asset Doctor")
	static FString ScanToJson(const TArray<FString>& Folders, bool bDeep = false);

	/**
	 * The same as ScanToJson, run against another profile file instead of the project's (to try a new convention before it goes live).
	 * @param ProfileFile   Path of a profile file; a relative path is taken from the project folder. Empty = the project's own profile.
	 * When the file is missing or not JSON nothing is scanned and the result is {"error": ..., "profile": {the check result}}.
	 */
	UFUNCTION(BlueprintCallable, Category = "Asset Doctor")
	static FString ScanToJsonWithProfile(const TArray<FString>& Folders, bool bDeep, const FString& ProfileFile);

	/**
	 * Checks the folders like ScanToJson and writes the result as a standalone HTML report for people (summary, then the issues by rule
	 * with why and how to fix). Returns the full path of the file, empty when nothing was written (unusable profile file, or the file
	 * could not be written; see LogAssetDoctor).
	 * @param OutputFile    Where to write; a relative path is taken from the project folder. Empty = a new file under Saved/AssetDoctorOne.
	 * @param ProfileFile   As in ScanToJsonWithProfile. Empty = the project's own profile.
	 */
	UFUNCTION(BlueprintCallable, Category = "Asset Doctor")
	static FString ScanToHtml(const TArray<FString>& Folders, bool bDeep, const FString& OutputFile, const FString& ProfileFile);

	/**
	 * One scan, both reports: the JSON text (as ScanToJsonWithProfile, the error object included) and, when bWriteHtml, the HTML file
	 * (OutHtmlFile = its path, empty when it could not be written). C++ only; the MCP scan tool uses it so an HTML report costs no second scan.
	 */
	static FString ScanToJsonAndHtml(const TArray<FString>& Folders, bool bDeep, const FString& ProfileFile, bool bWriteHtml, const FString& HtmlFile, FString& OutHtmlFile);

	/**
	 * The standards catalog as JSON text: every standard with its rules (default level, texts in both languages), its parameters
	 * (options, default, shape of a custom value) and its default entry, and what a profile file is made of.
	 * Everything a valid profile file can say is in it, so read this instead of guessing.
	 */
	UFUNCTION(BlueprintCallable, Category = "Asset Doctor")
	static FString ListStandards();

	/**
	 * Checks a profile file and returns the result as JSON: {"valid": bool, "unreadable": bool, "file": ..., "entries": n, "problems": [{"kind", "path", "message": {"en", "zh"}}]}.
	 * @param ProfileFile   Path of the file; a relative path is taken from the project folder. Empty = the project's own profile (valid when there is none).
	 */
	UFUNCTION(BlueprintCallable, Category = "Asset Doctor")
	static FString ValidateProfile(const FString& ProfileFile);

	/**
	 * Renames every asset under the folders whose name breaks the naming rules to its suggested name.
	 * Redirectors are fixed up afterwards unless that is turned off in the settings. Returns how many were renamed.
	 */
	UFUNCTION(BlueprintCallable, Category = "Asset Doctor")
	static int32 FixNaming(const TArray<FString>& Folders);

	/**
	 * Everything that has a one-click fix: FixNaming plus the setting fixes (normal map compression, sRGB on data textures,
	 * Maximum Texture Size) and deleting empty folders. Assets whose settings change are saved.
	 * Returns how many assets were renamed or changed, plus the folders deleted.
	 */
	UFUNCTION(BlueprintCallable, Category = "Asset Doctor")
	static int32 FixAll(const TArray<FString>& Folders);

	/** The name the naming rules want for one asset ("/Game/Env/rock"). Empty when the name is fine or the asset does not exist. */
	UFUNCTION(BlueprintCallable, Category = "Asset Doctor")
	static FString SuggestName(const FString& AssetPath);

	// The calls below change the project's profile file, Config/AssetDoctorOne/Profile.json: the same as "Ignore" in the panel.
	// The first change in a project without the file writes the whole default profile plus the change. A file under source control
	// is checked out first, a new one is marked for add. They return true when the change is in the file, and false when it
	// holds for this editor session only (read-only file, a file that is not valid JSON): the reason is in the Output Log.

	/** Stops reporting one finding; the asset is still checked against every other rule. RuleId: "Naming.Affix". Path: the asset ("/Game/Env/rock") or, for a folder finding, the folder. */
	UFUNCTION(BlueprintCallable, Category = "Asset Doctor")
	static bool IgnoreIssue(const FString& RuleId, const FString& Path);

	/** Stops checking one asset ("/Game/Env/rock"), whatever the rule. */
	UFUNCTION(BlueprintCallable, Category = "Asset Doctor")
	static bool IgnoreAsset(const FString& AssetPath);

	/** Stops checking everything in a content folder ("/Game/ThirdParty"), subfolders included. */
	UFUNCTION(BlueprintCallable, Category = "Asset Doctor")
	static bool ExcludeFolder(const FString& Folder);

	/** Back to the built-in profile: deletes the profile file (marks it for delete under source control) and drops this session's own changes. Returns false when the file could not be deleted. */
	UFUNCTION(BlueprintCallable, Category = "Asset Doctor")
	static bool RestoreDefaultProfile();

	/**
	 * The editor does this once when it opens a project that still has the old settings file (Config/DefaultAssetDoctorOne.ini) and no profile file:
	 * the values that differ from the defaults are written to the profile file. Does nothing when there is a profile file, no old file, or nothing different in it.
	 * Returns JSON: {"migrated": bool, "failed": bool, "legacyFile": ..., "profileFile": ..., "notice": ...}. "failed" means the file could not be written.
	 */
	UFUNCTION(BlueprintCallable, Category = "Asset Doctor")
	static FString MigrateLegacySettings();

	/** Deletes the old settings file, Config/DefaultAssetDoctorOne.ini (marks it for delete under source control). Returns false when it could not be deleted. */
	UFUNCTION(BlueprintCallable, Category = "Asset Doctor")
	static bool DeleteLegacySettings();
};
