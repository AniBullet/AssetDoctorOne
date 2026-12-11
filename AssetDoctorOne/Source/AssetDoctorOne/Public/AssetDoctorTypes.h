// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "AssetRegistry/AssetData.h"

enum class EAssetDoctorSeverity : uint8
{
	Error,   // breaks packaging or store submission
	Warning, // breaks the project's convention
	Info,    // worth a look
};

/** Rule ids. A rule is one kind of finding; the panel groups issues by it. */
namespace AssetDoctorRules
{
	inline const FName NameAffix("Naming.Affix");
	inline const FName NameCasing("Naming.Casing");
	inline const FName NameSeparators("Naming.Separators");
	inline const FName NameCharacters("Naming.Characters");
	inline const FName FolderCharacters("Folder.Characters");
	inline const FName FolderCasing("Folder.Casing");
	inline const FName FolderDisallowed("Folder.Disallowed");
	inline const FName PathTooLong("Location.PathTooLong");
	inline const FName TopLevelAsset("Location.TopLevel");
	inline const FName MapOutsideMaps("Location.Maps");
	inline const FName TextureNotPowerOfTwo("Texture.PowerOfTwo");
	inline const FName TextureTooBig("Texture.TooBig");
	inline const FName TextureSuffix("Texture.Suffix");
	inline const FName TextureNormalMap("Texture.NormalMap");
	inline const FName TextureLinear("Texture.Linear");
	inline const FName MeshNoLODs("StaticMesh.NoLODs");
	inline const FName FolderEmpty("Folder.Empty");
	inline const FName Unreferenced("Usage.Unreferenced");
	inline const FName BrokenReference("Usage.BrokenReference");

	// Deep rules: they need the asset loaded, so they only run in a deep scan.
	inline const FName BlueprintCompile("Blueprint.Compile");
	inline const FName BlueprintLooseNodes("Blueprint.LooseNodes");
	inline const FName BlueprintFunctionSize("Blueprint.FunctionSize");
	inline const FName BlueprintFunctionDescription("Blueprint.FunctionDescription");
	inline const FName BlueprintVariableTooltip("Blueprint.VariableTooltip");
	inline const FName MeshLightmapUVs("StaticMesh.LightmapUVs");
	inline const FName SoundSampleRate("Sound.SampleRate");
}

/** What a rule is and why it matters, in the editor's language. */
struct ASSETDOCTORONE_API FAssetDoctorRuleInfo
{
	FName Id;
	FText Title;
	FText Why;
	/** Rules without auto fix: what the user should do, in one sentence. */
	FText HowToFix;
	EAssetDoctorSeverity Severity = EAssetDoctorSeverity::Warning;
	/** Issues of this rule carry a suggested name and can be fixed by renaming. */
	bool bAutoFix = false;
	/** The rule needs the asset loaded and only runs in a deep scan. */
	bool bDeep = false;
};

/** One finding: an asset or a folder that breaks one rule. */
struct ASSETDOCTORONE_API FAssetDoctorIssue
{
	FName RuleId;
	/** How serious the profile says this finding is where it was found: the rule's default level unless an entry overrides it. Set by Scan and DeepScan. */
	EAssetDoctorSeverity Severity = EAssetDoctorSeverity::Warning;
	/** The asset. Invalid when the issue is about a folder. */
	FAssetData Asset;
	/** The folder the issue is about, or the folder the asset is in: "/Game/Env/Rocks". */
	FString FolderPath;
	/** Extra facts for the row: "1000 x 600", "12 assets affected". */
	FText Detail;
	/** Naming issues only: the name the asset should have. */
	FString SuggestedName;

	bool IsFolderIssue() const { return !Asset.IsValid(); }
	/** Setting issues only: what the one-click fix will do, e.g. "Turn off sRGB". */
	FText FixLabel;

	/** Fixed by renaming the asset to SuggestedName. */
	bool IsRename() const { return !SuggestedName.IsEmpty(); }
	/** Fixed by changing a setting on the asset. */
	bool IsSettingFix() const { return !FixLabel.IsEmpty(); }
	bool CanAutoFix() const { return IsRename() || IsSettingFix(); }
};

struct ASSETDOCTORONE_API FAssetDoctorReport
{
	TArray<FAssetDoctorIssue> Issues;
	int32 NumAssets = 0;
	int32 NumAssetsWithIssues = 0;
	double Seconds = 0.0;
	/** Redirectors found in the scanned folders, left over from earlier renames and moves. */
	int32 NumRedirectors = 0;
	/** The deep rules ran as well. */
	bool bDeep = false;
	/** The profile file the scan ran with (Config/AssetDoctorOne/Profile.json). Empty when there is none and the built-in defaults applied. */
	FString ProfileFile;
	/** What in the profile file could not be understood, one text each in the editor's language. The rest of the file applied. */
	TArray<FString> ProfileProblems;
	/** The profile file is not valid JSON, so it did not apply: the old project settings (or the defaults) were used. */
	bool bProfileUnreadable = false;
	/** The old project settings file (Config/DefaultAssetDoctorOne.ini) the scan ran on, because the project has no profile file yet. Empty otherwise. */
	FString LegacyIniFile;

	/** Share of checked assets without any issue, 0..1. */
	float GetHealth() const { return NumAssets > 0 ? float(NumAssets - NumAssetsWithIssues) / float(NumAssets) : 1.f; }
};

/** One rename the user confirmed. */
struct ASSETDOCTORONE_API FAssetDoctorRename
{
	FAssetData Asset;
	FString NewName;
};
