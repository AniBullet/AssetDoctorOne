// Copyright Bullet.S. MIT License.
//
// The rule switches and thresholds of the old project settings (the removed UAssetDoctorOneSettings fields), as plain values,
// and the profile that is equal to them. LegacyIni.h fills it from the old Config/DefaultAssetDoctorOne.ini: that is the
// migration of a project that has the old file and no profile file, and what the command line scans on until it is migrated.
// Pure C++, no Unreal headers: compiled by the host tests and by the editor module.
//
// The old settings meant "check off" in several ways: a threshold of 0, an empty list. Each becomes a rule that is off.
// A default of this struct equals the default the old setting had.

#pragma once

#include "Profile.h"

#include <string>
#include <vector>

namespace AssetDoctor
{
	struct FLegacySettings
	{
		// Naming
		bool bCustomNamingTable = false;      // the NamingRules table differs from the built-in one
		std::vector<FNameRow> NamingTable;    // only read when bCustomNamingTable
		std::vector<std::string> LegacyPrefixes = { "S_", "SKM_", "BPI_", "TBP_", "NS_", "NE_", "SW_", "TEX_", "MAT_" };
		bool bEnforcePascalCase = true;
		bool bCleanSeparators = true;
		bool bCheckAssetNameCharacters = true;

		// Folders and location
		bool bCheckFolderCharacters = true;
		bool bCheckFolderPascalCase = true;
		std::vector<std::string> DisallowedFolderNames = { "Assets", "Asset" };
		long long MaxPathLength = 140; // 0 = off
		bool bNoTopLevelAssets = true;
		std::string MapsFolderName = "Maps"; // empty = off
		bool bCheckEmptyFolders = true;

		// Textures
		bool bCheckTexturePowerOfTwo = true;
		long long MaxTextureSize = 8192; // 0 = off
		std::vector<std::string> AllowedTextureSuffixes;                                   // empty = off
		std::vector<std::string> NormalMapSuffixes = { "_N", "_Normal" };                  // empty = off
		std::vector<std::string> LinearTextureSuffixes = { "_ORM", "_ARM", "_MRA", "_RMA", "_R", "_AO", "_Mask", "_Roughness", "_Metallic", "_Height" }; // empty = off

		// Meshes and usage
		long long MaxTrianglesWithoutLODs = 50000; // 0 = off
		bool bCheckUnreferenced = false;
		bool bCheckBrokenReferences = true;

		// Deep scan
		bool bCheckBlueprintCompile = true;
		bool bCheckBlueprintLooseNodes = true;
		long long MaxFunctionNodes = 50; // 0 = off
		bool bCheckFunctionDescriptions = true;
		bool bCheckVariableTooltips = true;
		bool bCheckLightmapUVs = true;
		std::vector<long long> AllowedSampleRates = { 22050, 44100, 48000 }; // empty = off

		// Scan scope
		std::vector<std::string> ExcludedFolders = { "/Game/Developers", "/Game/L10N" };
		std::vector<std::string> IgnoredAssets;
		std::vector<std::string> IgnoredIssues;
	};

	/** The profile that scans like the old settings did: one unscoped entry per standard, the old values written into it. */
	inline FProfile ProfileFromLegacySettings(const FLegacySettings& S)
	{
		FProfile Profile;
		auto Add = [&Profile](const char* StandardId) -> FEntry&
		{
			Profile.Entries.push_back(DefaultEntry(*FindStandard(StandardId)));
			return Profile.Entries.back();
		};
		// A switch that is off, or a rule that is on in the old settings only when its list is not empty.
		auto OffIf = [](FEntry& Entry, const char* RuleId, bool bOff)
		{
			if (bOff)
			{
				SetRule(Entry, RuleId, ERuleLevel::Off);
			}
		};
		auto NumberOrOff = [&OffIf](FEntry& Entry, const char* RuleId, const char* ParamId, long long Value)
		{
			OffIf(Entry, RuleId, Value <= 0);
			if (Value > 0)
			{
				SetParam(Entry, ParamId, std::to_string(Value));
			}
		};
		auto ListOrOff = [&OffIf](FEntry& Entry, const char* RuleId, const char* ParamId, const std::vector<std::string>& Items)
		{
			OffIf(Entry, RuleId, Items.empty());
			if (!Items.empty())
			{
				SetList(Entry, ParamId, Items);
			}
		};
		// A rule that is off by default and that the old settings switch on: it gets its default severity.
		auto TurnOn = [](FEntry& Entry, const char* RuleId)
		{
			for (const FRule& Rule : FindStandard(StandardIdOfRule(RuleId))->Rules)
			{
				if (std::string(RuleId) == Rule.Id)
				{
					SetRule(Entry, RuleId, LevelOf(Rule.Severity));
				}
			}
		};

		{
			FEntry& Naming = Add("Naming");
			if (S.bCustomNamingTable)
			{
				SetNameTable(Naming, S.NamingTable);
			}
			SetList(Naming, "legacyPrefixes", S.LegacyPrefixes);
			OffIf(Naming, "Naming.Casing", !S.bEnforcePascalCase);
			OffIf(Naming, "Naming.Separators", !S.bCleanSeparators);
			OffIf(Naming, "Naming.Characters", !S.bCheckAssetNameCharacters);
		}
		{
			FEntry& Folder = Add("Folder");
			OffIf(Folder, "Folder.Characters", !S.bCheckFolderCharacters);
			OffIf(Folder, "Folder.Casing", !S.bCheckFolderPascalCase);
			OffIf(Folder, "Folder.Empty", !S.bCheckEmptyFolders);
			SetList(Folder, "disallowedNames", S.DisallowedFolderNames);
		}
		{
			FEntry& Location = Add("Location");
			NumberOrOff(Location, "Location.PathTooLong", "maxPathLength", S.MaxPathLength);
			OffIf(Location, "Location.TopLevel", !S.bNoTopLevelAssets);
			OffIf(Location, "Location.Maps", S.MapsFolderName.empty());
			if (!S.MapsFolderName.empty())
			{
				SetParam(Location, "mapsFolder", S.MapsFolderName);
			}
		}
		{
			FEntry& Texture = Add("Texture");
			OffIf(Texture, "Texture.PowerOfTwo", !S.bCheckTexturePowerOfTwo);
			NumberOrOff(Texture, "Texture.TooBig", "maxSize", S.MaxTextureSize);
			if (!S.AllowedTextureSuffixes.empty())
			{
				SetList(Texture, "suffixes", S.AllowedTextureSuffixes);
				TurnOn(Texture, "Texture.Suffix");
			}
			ListOrOff(Texture, "Texture.NormalMap", "normalSuffixes", S.NormalMapSuffixes);
			ListOrOff(Texture, "Texture.Linear", "linearSuffixes", S.LinearTextureSuffixes);
		}
		{
			FEntry& Mesh = Add("StaticMesh");
			NumberOrOff(Mesh, "StaticMesh.NoLODs", "maxTrianglesWithoutLODs", S.MaxTrianglesWithoutLODs);
			OffIf(Mesh, "StaticMesh.LightmapUVs", !S.bCheckLightmapUVs);
		}
		{
			FEntry& Usage = Add("Usage");
			if (S.bCheckUnreferenced)
			{
				TurnOn(Usage, "Usage.Unreferenced");
			}
			OffIf(Usage, "Usage.BrokenReference", !S.bCheckBrokenReferences);
		}
		{
			FEntry& Blueprint = Add("Blueprint");
			OffIf(Blueprint, "Blueprint.Compile", !S.bCheckBlueprintCompile);
			OffIf(Blueprint, "Blueprint.LooseNodes", !S.bCheckBlueprintLooseNodes);
			NumberOrOff(Blueprint, "Blueprint.FunctionSize", "maxFunctionNodes", S.MaxFunctionNodes);
			OffIf(Blueprint, "Blueprint.FunctionDescription", !S.bCheckFunctionDescriptions);
			OffIf(Blueprint, "Blueprint.VariableTooltip", !S.bCheckVariableTooltips);
		}
		{
			FEntry& Sound = Add("Sound");
			std::vector<std::string> Rates;
			for (long long Rate : S.AllowedSampleRates)
			{
				Rates.push_back(std::to_string(Rate));
			}
			ListOrOff(Sound, "Sound.SampleRate", "sampleRates", Rates);
		}

		Profile.ExcludedFolders = S.ExcludedFolders;
		Profile.IgnoredAssets = S.IgnoredAssets;
		Profile.IgnoredIssues = S.IgnoredIssues;
		return Profile;
	}
}
