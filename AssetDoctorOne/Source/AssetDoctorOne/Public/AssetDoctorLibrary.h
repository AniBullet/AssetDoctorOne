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
