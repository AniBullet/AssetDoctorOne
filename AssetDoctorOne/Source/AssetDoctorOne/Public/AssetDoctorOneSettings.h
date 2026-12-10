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

	// ---------- Naming ----------

	/**
	 * Several rules for the same class are alternatives: a name passing any of them is fine,
	 * the first one is used for the suggested name. A rule with empty prefix and suffix requires no affix.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Naming", meta = (DisplayName = "命名规则 | Naming Rules", TitleProperty = "Prefix"))
	TArray<FAssetDoctorNamingRule> NamingRules;

	/** Prefixes from older conventions. Never required, only swapped out when a name gets fixed (S_Rock -> SM_Rock). */
	UPROPERTY(config, EditAnywhere, Category = "Naming", meta = (DisplayName = "旧前缀 | Legacy Prefixes"))
	TArray<FString> LegacyPrefixes;

	/** Every "_"-separated word after the prefix must start with a capital letter (SM_rock_mossy -> SM_Rock_Mossy). Never lowercases anything. */
	UPROPERTY(config, EditAnywhere, Category = "Naming", meta = (DisplayName = "单词首字母大写 | Enforce Pascal Case"))
	bool bEnforcePascalCase = true;

	/** Hyphens, plus signs, spaces and doubled underscores are replaced by a single underscore (SM_Rock--01 -> SM_Rock_01). */
	UPROPERTY(config, EditAnywhere, Category = "Naming", meta = (DisplayName = "统一分隔符 | Clean Separators"))
	bool bCleanSeparators = true;

	/** Asset names may only use English characters. Names with other characters are reported; pick the new name yourself. */
	UPROPERTY(config, EditAnywhere, Category = "Naming", meta = (DisplayName = "检查资产名非英文字符 | Check Asset Name Characters"))
	bool bCheckAssetNameCharacters = true;

	/** After renaming, fix up the redirectors left at the old names right away, so nothing is left to clean by hand. */
	UPROPERTY(config, EditAnywhere, Category = "Naming", meta = (DisplayName = "改名后自动清理重定向器 | Fix Redirectors After Rename"))
	bool bFixRedirectorsAfterRename = true;

	// ---------- Folders and location ----------

	/** Folder names may only use A-Z, a-z, 0-9 and "_". Spaces and non-English characters cause trouble in packaging and source control. */
	UPROPERTY(config, EditAnywhere, Category = "Folders", meta = (DisplayName = "检查文件夹非法字符 | Check Folder Characters"))
	bool bCheckFolderCharacters = true;

	/** Folder names must not start with a lowercase letter. */
	UPROPERTY(config, EditAnywhere, Category = "Folders", meta = (DisplayName = "文件夹首字母大写 | Folder Pascal Case"))
	bool bCheckFolderPascalCase = true;

	/** Folder names the project does not want, matched as whole names in any letter case. */
	UPROPERTY(config, EditAnywhere, Category = "Folders", meta = (DisplayName = "禁用的文件夹名 | Disallowed Folder Names"))
	TArray<FString> DisallowedFolderNames;

	/** Longest allowed asset path ("/Game/Folder/Asset"). 0 turns the check off. Long paths hit the Windows 260 character limit when cooking. */
	UPROPERTY(config, EditAnywhere, Category = "Folders", meta = (DisplayName = "路径最大长度 | Max Path Length", ClampMin = "0"))
	int32 MaxPathLength = 140;

	/** Assets must sit inside a folder, not directly in the content root. */
	UPROPERTY(config, EditAnywhere, Category = "Folders", meta = (DisplayName = "禁止资产放在根目录 | No Top Level Assets"))
	bool bNoTopLevelAssets = true;

	/** Levels must sit under a folder with this name. Empty turns the check off. */
	UPROPERTY(config, EditAnywhere, Category = "Folders", meta = (DisplayName = "关卡文件夹名 | Maps Folder Name"))
	FString MapsFolderName = TEXT("Maps");

	// ---------- Textures ----------

	/** Texture sizes must be powers of two, otherwise they get no mipmaps and cannot stream. */
	UPROPERTY(config, EditAnywhere, Category = "Textures", meta = (DisplayName = "检查 2 的幂 | Check Power Of Two"))
	bool bCheckTexturePowerOfTwo = true;

	/** Largest allowed texture width or height. 0 turns the check off. */
	UPROPERTY(config, EditAnywhere, Category = "Textures", meta = (DisplayName = "贴图最大尺寸 | Max Texture Size", ClampMin = "0"))
	int32 MaxTextureSize = 8192;

	/**
	 * Texture names must end with one of these suffixes, e.g. _D, _N, _ORM. Empty turns the check off.
	 * Off by default because suffix sets differ from project to project.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Textures", meta = (DisplayName = "允许的贴图后缀 | Allowed Texture Suffixes"))
	TArray<FString> AllowedTextureSuffixes;

	/**
	 * Textures whose name ends with one of these are normal maps: they must use the Normalmap compression setting and have sRGB off.
	 * Matched in any letter case; a variant number after the suffix (_N_01, _N_4K) still counts. Empty turns the check off.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Textures", meta = (DisplayName = "法线贴图后缀 | Normal Map Suffixes"))
	TArray<FString> NormalMapSuffixes;

	/**
	 * Textures whose name ends with one of these hold data, not color (roughness, masks, packed maps): sRGB must be off.
	 * Matched in any letter case. Empty turns the check off.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Textures", meta = (DisplayName = "数据贴图后缀（应关 sRGB） | Linear Texture Suffixes"))
	TArray<FString> LinearTextureSuffixes;

	// ---------- Meshes and usage ----------

	/** Static meshes with more triangles than this need LODs or Nanite. 0 turns the check off. */
	UPROPERTY(config, EditAnywhere, Category = "Meshes", meta = (DisplayName = "无 LOD 的面数上限 | Max Triangles Without LODs", ClampMin = "0"))
	int32 MaxTrianglesWithoutLODs = 50000;

	/** Report folders that contain no assets at all. */
	UPROPERTY(config, EditAnywhere, Category = "Folders", meta = (DisplayName = "检查空文件夹 | Check Empty Folders"))
	bool bCheckEmptyFolders = true;

	/**
	 * Report assets that no other asset references. Off by default: assets loaded from C++, config files or by path
	 * look unused too, so treat the result as a list to review, not to delete.
	 */
	UPROPERTY(config, EditAnywhere, Category = "Scan", meta = (DisplayName = "检查未被引用的资产 | Check Unreferenced Assets"))
	bool bCheckUnreferenced = false;

	/** Report assets that reference a package which no longer exists: a deleted or moved asset, or content from a plugin that is not enabled. */
	UPROPERTY(config, EditAnywhere, Category = "Scan", meta = (DisplayName = "检查失效的引用 | Check Broken References"))
	bool bCheckBrokenReferences = true;

	// ---------- Deep scan: these load the assets ----------

	/** Blueprints must compile without errors and warnings. */
	UPROPERTY(config, EditAnywhere, Category = "Deep Scan", meta = (DisplayName = "蓝图编译状态 | Blueprint Compiles"))
	bool bCheckBlueprintCompile = true;

	/** Nodes that are connected to nothing are leftovers. */
	UPROPERTY(config, EditAnywhere, Category = "Deep Scan", meta = (DisplayName = "蓝图游离节点 | Blueprint Loose Nodes"))
	bool bCheckBlueprintLooseNodes = true;

	/** Most nodes a Blueprint function may have, not counting trivial ones (getters, casts, reroutes, make/break). 0 turns the check off. */
	UPROPERTY(config, EditAnywhere, Category = "Deep Scan", meta = (DisplayName = "函数节点数上限 | Max Function Nodes", ClampMin = "0"))
	int32 MaxFunctionNodes = 50;

	/** Public Blueprint functions need a description. */
	UPROPERTY(config, EditAnywhere, Category = "Deep Scan", meta = (DisplayName = "公开函数要有描述 | Public Functions Need Description"))
	bool bCheckFunctionDescriptions = true;

	/** Instance-editable Blueprint variables need a tooltip. */
	UPROPERTY(config, EditAnywhere, Category = "Deep Scan", meta = (DisplayName = "可编辑变量要有提示 | Editable Variables Need Tooltip"))
	bool bCheckVariableTooltips = true;

	/** Static meshes need lightmap UVs without overlaps or wrapping. */
	UPROPERTY(config, EditAnywhere, Category = "Deep Scan", meta = (DisplayName = "静态网格光照 UV | Static Mesh Lightmap UVs"))
	bool bCheckLightmapUVs = true;

	/** Sample rates a sound wave may have. Empty turns the check off. */
	UPROPERTY(config, EditAnywhere, Category = "Deep Scan", meta = (DisplayName = "允许的音频采样率 | Allowed Sample Rates"))
	TArray<int32> AllowedSampleRates;

	// ---------- Scan ----------

	/** Show a notice when newly created or imported assets break the naming rules, with a link to fix them. */
	UPROPERTY(config, EditAnywhere, Category = "Scan", meta = (DisplayName = "新资产命名提示 | Notify On New Assets"))
	bool bNotifyOnNewAssets = true;

	/** Content folders that are never checked, e.g. /Game/Developers or third-party packs. */
	UPROPERTY(config, EditAnywhere, Category = "Scan", meta = (DisplayName = "排除的文件夹 | Excluded Folders", ContentDir, LongPackageName))
	TArray<FDirectoryPath> ExcludedFolders;

	/** Assets that are never checked, as package names ("/Game/Env/Rock"). Filled by "Ignore" in the Asset Doctor panel. */
	UPROPERTY(config, EditAnywhere, Category = "Scan", meta = (DisplayName = "忽略的资产 | Ignored Assets"))
	TArray<FString> IgnoredAssets;

	/** Single findings that are accepted as they are: "RuleId|/Game/Path". Filled by "Ignore Just This Issue" in the panel. The asset is still checked against every other rule. */
	UPROPERTY(config, EditAnywhere, Category = "Scan", meta = (DisplayName = "忽略的单条问题 | Ignored Issues"))
	TArray<FString> IgnoredIssues;

	/** The built-in table: Epic's recommended conventions first, the Gamemakin (Allar) style guide where Epic is silent. */
	static TArray<FAssetDoctorNamingRule> MakeDefaultRules();
};
