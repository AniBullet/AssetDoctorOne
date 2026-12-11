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
};
