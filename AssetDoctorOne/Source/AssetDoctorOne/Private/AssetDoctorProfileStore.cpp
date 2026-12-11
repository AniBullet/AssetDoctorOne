// Copyright Bullet.S. MIT License.

#include "AssetDoctorProfileStore.h"

#include "AssetDoctorOneSettings.h"
#include "AssetDoctorText.h"

namespace
{
	using AssetDoctor::FromUtf8;
	using AssetDoctor::ToUtf8;

	std::vector<std::string> ToUtf8List(const TArray<FString>& In)
	{
		std::vector<std::string> Out;
		for (const FString& Item : In)
		{
			Out.push_back(ToUtf8(Item));
		}
		return Out;
	}

	/** Rules without an asset class cannot match anything and are left out. */
	std::vector<AssetDoctor::FNameRow> ToRows(const TArray<FAssetDoctorNamingRule>& Rules)
	{
		std::vector<AssetDoctor::FNameRow> Rows;
		for (const FAssetDoctorNamingRule& Rule : Rules)
		{
			if (!Rule.AssetClass.IsNull())
			{
				Rows.push_back({ ToUtf8(Rule.AssetClass.ToString()), ToUtf8(Rule.ParentClass.ToString()), ToUtf8(Rule.Prefix), ToUtf8(Rule.Suffix) });
			}
		}
		return Rows;
	}

	const std::vector<AssetDoctor::FNameRow>& BuiltInRows()
	{
		static const std::vector<AssetDoctor::FNameRow> Rows = ToRows(UAssetDoctorOneSettings::MakeDefaultRules());
		return Rows;
	}

	bool SameRows(const std::vector<AssetDoctor::FNameRow>& A, const std::vector<AssetDoctor::FNameRow>& B)
	{
		if (A.size() != B.size())
		{
			return false;
		}
		for (std::size_t Index = 0; Index < A.size(); ++Index)
		{
			if (A[Index].AssetClass != B[Index].AssetClass || A[Index].ParentClass != B[Index].ParentClass
				|| A[Index].Prefix != B[Index].Prefix || A[Index].Suffix != B[Index].Suffix)
			{
				return false;
			}
		}
		return true;
	}
}

AssetDoctor::FLegacySettings FAssetDoctorProfileStore::ReadSettings(const UAssetDoctorOneSettings& Settings)
{
	AssetDoctor::FLegacySettings Out;

	std::vector<AssetDoctor::FNameRow> Table = ToRows(Settings.NamingRules);
	Out.bCustomNamingTable = !SameRows(Table, BuiltInRows());
	if (Out.bCustomNamingTable)
	{
		Out.NamingTable = MoveTemp(Table);
	}
	Out.LegacyPrefixes = ToUtf8List(Settings.LegacyPrefixes);
	Out.bEnforcePascalCase = Settings.bEnforcePascalCase;
	Out.bCleanSeparators = Settings.bCleanSeparators;
	Out.bCheckAssetNameCharacters = Settings.bCheckAssetNameCharacters;

	Out.bCheckFolderCharacters = Settings.bCheckFolderCharacters;
	Out.bCheckFolderPascalCase = Settings.bCheckFolderPascalCase;
	Out.DisallowedFolderNames = ToUtf8List(Settings.DisallowedFolderNames);
	Out.MaxPathLength = Settings.MaxPathLength;
	Out.bNoTopLevelAssets = Settings.bNoTopLevelAssets;
	Out.MapsFolderName = ToUtf8(Settings.MapsFolderName);
	Out.bCheckEmptyFolders = Settings.bCheckEmptyFolders;

	Out.bCheckTexturePowerOfTwo = Settings.bCheckTexturePowerOfTwo;
	Out.MaxTextureSize = Settings.MaxTextureSize;
	Out.AllowedTextureSuffixes = ToUtf8List(Settings.AllowedTextureSuffixes);
	Out.NormalMapSuffixes = ToUtf8List(Settings.NormalMapSuffixes);
	Out.LinearTextureSuffixes = ToUtf8List(Settings.LinearTextureSuffixes);

	Out.MaxTrianglesWithoutLODs = Settings.MaxTrianglesWithoutLODs;
	Out.bCheckUnreferenced = Settings.bCheckUnreferenced;
	Out.bCheckBrokenReferences = Settings.bCheckBrokenReferences;

	Out.bCheckBlueprintCompile = Settings.bCheckBlueprintCompile;
	Out.bCheckBlueprintLooseNodes = Settings.bCheckBlueprintLooseNodes;
	Out.MaxFunctionNodes = Settings.MaxFunctionNodes;
	Out.bCheckFunctionDescriptions = Settings.bCheckFunctionDescriptions;
	Out.bCheckVariableTooltips = Settings.bCheckVariableTooltips;
	Out.bCheckLightmapUVs = Settings.bCheckLightmapUVs;
	Out.AllowedSampleRates.clear();
	for (const int32 Rate : Settings.AllowedSampleRates)
	{
		Out.AllowedSampleRates.push_back(Rate);
	}

	Out.ExcludedFolders.clear();
	for (const FDirectoryPath& Folder : Settings.ExcludedFolders)
	{
		Out.ExcludedFolders.push_back(ToUtf8(Folder.Path));
	}
	Out.IgnoredAssets = ToUtf8List(Settings.IgnoredAssets);
	Out.IgnoredIssues = ToUtf8List(Settings.IgnoredIssues);
	return Out;
}

AssetDoctor::FProfile FAssetDoctorProfileStore::Load()
{
	return AssetDoctor::ProfileFromLegacySettings(ReadSettings(*GetDefault<UAssetDoctorOneSettings>()));
}

std::vector<AssetDoctor::TRule<TCHAR>> FAssetDoctorProfileStore::GetNameRules(const AssetDoctor::FStandardPlan& Naming)
{
	// "Epic official" is not built yet: it falls back to the built-in Epic + Allar table, like the scheme it is a variant of.
	const std::vector<AssetDoctor::FNameRow>& Rows = Naming.IsCustom("scheme") ? Naming.NameTable() : BuiltInRows();

	std::vector<AssetDoctor::TRule<TCHAR>> Rules;
	for (const AssetDoctor::FNameRow& Row : Rows)
	{
		auto ToCore = [](const std::string& In) { const FString Text = FromUtf8(In); return std::basic_string<TCHAR>(*Text, Text.Len()); };
		Rules.push_back({ ToCore(Row.AssetClass), ToCore(Row.ParentClass), ToCore(Row.Prefix), ToCore(Row.Suffix) });
	}
	return Rules;
}
