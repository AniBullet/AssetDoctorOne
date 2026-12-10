// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Engine/EngineTypes.h"
#include "AssetDoctorOneSettings.generated.h"

/** One naming rule: assets of AssetClass (and its subclasses) must carry Prefix and Suffix. */
USTRUCT()
struct ASSETDOCTORONE_API FAssetDoctorNamingRule
{
	GENERATED_BODY()

	FAssetDoctorNamingRule() = default;
	FAssetDoctorNamingRule(const TCHAR* InAssetClass, const TCHAR* InPrefix, const TCHAR* InSuffix = TEXT(""), const TCHAR* InParentClass = TEXT(""))
		: AssetClass(FSoftObjectPath(InAssetClass))
		, ParentClass(FSoftObjectPath(InParentClass))
		, Prefix(InPrefix)
		, Suffix(InSuffix)
	{
	}

	/** Asset type the rule applies to. Subclasses inherit it unless they have a rule of their own. */
	UPROPERTY(EditAnywhere, Category = "Rule", meta = (AllowAbstract = "true"))
	TSoftClassPtr<UObject> AssetClass;

	/** Blueprint assets only: apply the rule when the Blueprint derives from this class. Empty = any parent. */
	UPROPERTY(EditAnywhere, Category = "Rule", meta = (AllowAbstract = "true"))
	TSoftClassPtr<UObject> ParentClass;

	UPROPERTY(EditAnywhere, Category = "Rule")
	FString Prefix;

	UPROPERTY(EditAnywhere, Category = "Rule")
	FString Suffix;
};

/**
 * Project Settings > Plugins > Asset Doctor One.
 * Saved to Config/DefaultAssetDoctorOne.ini so the whole team shares one convention through source control.
 */
UCLASS(config = AssetDoctorOne, defaultconfig, meta = (DisplayName = "Asset Doctor One"))
class ASSETDOCTORONE_API UAssetDoctorOneSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UAssetDoctorOneSettings();

	virtual FName GetCategoryName() const override { return FName(TEXT("Plugins")); }

	/**
	 * Naming rules. Several rules for the same class are alternatives: a name passing any of them is fine,
	 * the first one is used for the suggested name. A rule with empty prefix and suffix exempts the class.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Naming", meta = (TitleProperty = "Prefix"))
	TArray<FAssetDoctorNamingRule> NamingRules;

	/** Prefixes from older conventions. They are never required, only swapped out when a name gets fixed (S_Rock -> SM_Rock). */
	UPROPERTY(config, EditAnywhere, Category = "Naming")
	TArray<FString> LegacyPrefixes;

	/** Every "_"-separated word after the prefix must start with a capital letter (SM_rock_mossy -> SM_Rock_Mossy). Never lowercases anything. */
	UPROPERTY(config, EditAnywhere, Category = "Naming")
	bool bEnforcePascalCase = true;

	/** Hyphens, plus signs, spaces and doubled underscores are replaced by a single underscore (SM_Rock--01 -> SM_Rock_01). */
	UPROPERTY(config, EditAnywhere, Category = "Naming")
	bool bCleanSeparators = true;

	/** Content folders that are never checked, e.g. /Game/Developers or third-party packs. */
	UPROPERTY(config, EditAnywhere, Category = "Scan", meta = (ContentDir, LongPackageName))
	TArray<FDirectoryPath> ExcludedFolders;

	/** The built-in table: Epic's recommended conventions first, the Gamemakin (Allar) style guide where Epic is silent. */
	static TArray<FAssetDoctorNamingRule> MakeDefaultRules();
};
