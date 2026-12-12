// Copyright Bullet.S. MIT License.
//
// The old project settings file (Config/DefaultAssetDoctorOne.ini, section [/Script/AssetDoctorOne.AssetDoctorOneSettings])
// read as text, and the profile it stands for. This is the migration: a project that has the file and no profile file gets
// the profile written from it; the command line scans on it in memory.
// Pure C++, no Unreal headers: compiled by the host tests and by the editor module.
//
// What the editor writes there (checked against a real save): every property, arrays as "+Key=" lines, strings unquoted,
// structs as "(Field="value",...)", a null class as "None", and no line at all for an empty array. The editor reads a
// missing array back as the class default, so a key that is not in the file keeps the default here too. Hand-written
// files may also use the other ini operators ("!Key=ClearArray", "-Key=", ".Key=").

#pragma once

#include "LegacySettings.h"
#include "NamingTable.h"
#include "ProfileWriter.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace AssetDoctor
{
	namespace LegacyIniDetail
	{
		inline std::string Trim(const std::string& In)
		{
			std::size_t Begin = 0;
			std::size_t End = In.size();
			while (Begin < End && std::isspace(static_cast<unsigned char>(In[Begin])))
			{
				++Begin;
			}
			while (End > Begin && std::isspace(static_cast<unsigned char>(In[End - 1])))
			{
				--End;
			}
			return In.substr(Begin, End - Begin);
		}

		inline std::string Lower(std::string In)
		{
			for (char& Ch : In)
			{
				Ch = static_cast<char>(std::tolower(static_cast<unsigned char>(Ch)));
			}
			return In;
		}

		/** "abc" -> abc, with \" and \\ undone; anything else is returned as it is. */
		inline std::string Unquote(const std::string& In)
		{
			if (In.size() < 2 || In.front() != '"' || In.back() != '"')
			{
				return In;
			}
			std::string Out;
			for (std::size_t At = 1; At + 1 < In.size(); ++At)
			{
				if (In[At] == '\\' && At + 2 < In.size() && (In[At + 1] == '"' || In[At + 1] == '\\'))
				{
					++At;
				}
				Out += In[At];
			}
			return Out;
		}

		/** The fields of "(A=1,B="x,y",C=(D=2))", values left as written except that a quoted one loses its quotes. */
		inline std::vector<std::pair<std::string, std::string>> StructFields(const std::string& Text)
		{
			std::vector<std::pair<std::string, std::string>> Fields;
			std::string Body = Trim(Text);
			if (Body.size() >= 2 && Body.front() == '(' && Body.back() == ')')
			{
				Body = Body.substr(1, Body.size() - 2);
			}
			std::size_t At = 0;
			while (At < Body.size())
			{
				const std::size_t Equals = Body.find('=', At);
				if (Equals == std::string::npos)
				{
					break;
				}
				const std::string Key = Trim(Body.substr(At, Equals - At));
				At = Equals + 1;
				while (At < Body.size() && Body[At] == ' ')
				{
					++At;
				}
				std::string Value;
				if (At < Body.size() && Body[At] == '"')
				{
					const std::size_t Begin = At++;
					while (At < Body.size() && Body[At] != '"')
					{
						At += (Body[At] == '\\' && At + 1 < Body.size()) ? 2 : 1;
					}
					At = (At < Body.size()) ? At + 1 : At;
					Value = Unquote(Body.substr(Begin, At - Begin));
				}
				else
				{
					int Depth = 0;
					const std::size_t Begin = At;
					for (; At < Body.size() && !(Body[At] == ',' && Depth == 0); ++At)
					{
						Depth += (Body[At] == '(') - (Body[At] == ')');
					}
					Value = Trim(Body.substr(Begin, At - Begin));
				}
				Fields.emplace_back(Key, Value);
				while (At < Body.size() && (Body[At] == ',' || Body[At] == ' '))
				{
					++At;
				}
			}
			return Fields;
		}

		inline std::string FieldOf(const std::vector<std::pair<std::string, std::string>>& Fields, const char* Key)
		{
			for (const auto& Field : Fields)
			{
				if (Lower(Field.first) == Lower(Key))
				{
					return Field.second;
				}
			}
			return std::string();
		}

		/** A null class is written "None". */
		inline std::string ClassOf(const std::vector<std::pair<std::string, std::string>>& Fields, const char* Key)
		{
			const std::string Value = FieldOf(Fields, Key);
			return Lower(Value) == "none" ? std::string() : Value;
		}

		/** What one key of the section ended up as, after every line that mentions it. */
		struct FIniKey
		{
			bool bMentioned = false;
			std::string Last;                // a single value: the last line
			std::vector<std::string> Items;  // an array: what the operators left
		};

		inline void ApplyLine(FIniKey& Key, char Op, const std::string& Value)
		{
			Key.bMentioned = true;
			switch (Op)
			{
			case '!':
				Key.Items.clear();
				return;
			case '-':
				Key.Items.erase(std::remove(Key.Items.begin(), Key.Items.end(), Value), Key.Items.end());
				return;
			case '+':
				if (std::find(Key.Items.begin(), Key.Items.end(), Value) == Key.Items.end())
				{
					Key.Items.push_back(Value);
				}
				break;
			default: // '.' and a plain line
				Key.Items.push_back(Value);
				break;
			}
			Key.Last = Value;
		}

		inline bool ParseWhole(const std::string& Text, long long& Out)
		{
			const std::string Clean = Trim(Text);
			if (Clean.empty())
			{
				return false;
			}
			char* End = nullptr;
			const long long Value = std::strtoll(Clean.c_str(), &End, 10);
			if (End == Clean.c_str() || *End != '\0')
			{
				return false;
			}
			Out = Value;
			return true;
		}

		/** The class of a table row, so the one class that moved between engine modules reads the same everywhere. */
		inline std::string CanonicalClass(const std::string& Class)
		{
			return Class == "/Script/Engine.UserDefinedStruct" ? "/Script/CoreUObject.UserDefinedStruct" : Class;
		}

		/** Rows as they are compared: the moved class under one path, and a row that is there twice only once (the editor reads "+" lines as a set). */
		inline std::vector<std::string> Normalized(const std::vector<FNameRow>& Rows)
		{
			std::vector<std::string> Out;
			for (const FNameRow& Row : Rows)
			{
				const std::string Text = CanonicalClass(Row.AssetClass) + "|" + CanonicalClass(Row.ParentClass) + "|" + Row.Prefix + "|" + Row.Suffix;
				if (std::find(Out.begin(), Out.end(), Text) == Out.end())
				{
					Out.push_back(Text);
				}
			}
			return Out;
		}

		inline bool SameTable(const std::vector<FNameRow>& A, const std::vector<FNameRow>& B)
		{
			return Normalized(A) == Normalized(B);
		}
	}

	/** The old settings as found in the file. */
	struct FLegacyIni
	{
		bool bFound = false; // the file has the settings section
		FLegacySettings Settings;
		// The two settings that are personal preferences now: they never go into a profile.
		bool bNotifyOnNewAssets = true;
		bool bFixRedirectorsAfterRename = true;
		/** The file carries the marker MarkLegacyIniMigrated writes: its settings were turned into a profile file once already. */
		bool bMigrated = false;
	};

	/** The key that marks the old file as migrated, in its own section. */
	inline const char* LegacyIniMigratedKey() { return "MigratedToProfile"; }

	inline FLegacyIni ParseLegacyIni(const std::string& Text)
	{
		using namespace LegacyIniDetail;
		static const char* const Section = "[/script/assetdoctorone.assetdoctoronesettings]";

		std::vector<std::pair<std::string, FIniKey>> Keys;
		auto KeyOf = [&Keys](const std::string& Name) -> FIniKey&
		{
			for (auto& Pair : Keys)
			{
				if (Pair.first == Name)
				{
					return Pair.second;
				}
			}
			Keys.emplace_back(Name, FIniKey());
			return Keys.back().second;
		};

		FLegacyIni Out;
		bool bInSection = false;
		std::size_t At = 0;
		while (At <= Text.size())
		{
			std::size_t End = Text.find('\n', At);
			End = (End == std::string::npos) ? Text.size() : End;
			std::string Line = Trim(Text.substr(At, End - At));
			At = End + 1;
			if (Line.compare(0, 3, "\xEF\xBB\xBF") == 0)
			{
				Line = Trim(Line.substr(3));
			}
			if (Line.empty() || Line[0] == ';')
			{
				continue;
			}
			if (Line[0] == '[')
			{
				bInSection = Lower(Line) == Section;
				Out.bFound = Out.bFound || bInSection;
				continue;
			}
			if (!bInSection)
			{
				continue;
			}
			char Op = 0;
			if (Line[0] == '+' || Line[0] == '-' || Line[0] == '.' || Line[0] == '!')
			{
				Op = Line[0];
				Line = Line.substr(1);
			}
			const std::size_t Equals = Line.find('=');
			if (Equals == std::string::npos)
			{
				continue;
			}
			ApplyLine(KeyOf(Lower(Trim(Line.substr(0, Equals)))), Op, Unquote(Trim(Line.substr(Equals + 1))));
		}

		auto Find = [&Keys](const char* Name) -> const FIniKey*
		{
			for (const auto& Pair : Keys)
			{
				if (Pair.first == Lower(Name) && Pair.second.bMentioned)
				{
					return &Pair.second;
				}
			}
			return nullptr;
		};
		auto Bool = [&Find](const char* Name, bool& Value)
		{
			if (const FIniKey* Key = Find(Name))
			{
				const std::string Word = Lower(Key->Last);
				if (Word == "true" || Word == "1" || Word == "yes" || Word == "on")
				{
					Value = true;
				}
				else if (Word == "false" || Word == "0" || Word == "no" || Word == "off")
				{
					Value = false;
				}
			}
		};
		auto Number = [&Find](const char* Name, long long& Value)
		{
			if (const FIniKey* Key = Find(Name))
			{
				ParseWhole(Key->Last, Value);
			}
		};
		auto Word = [&Find](const char* Name, std::string& Value)
		{
			if (const FIniKey* Key = Find(Name))
			{
				Value = Key->Last;
			}
		};
		auto List = [&Find](const char* Name, std::vector<std::string>& Value)
		{
			if (const FIniKey* Key = Find(Name))
			{
				Value = Key->Items;
			}
		};

		Bool(LegacyIniMigratedKey(), Out.bMigrated);
		FLegacySettings& S = Out.Settings;
		Bool("bEnforcePascalCase", S.bEnforcePascalCase);
		Bool("bCleanSeparators", S.bCleanSeparators);
		Bool("bCheckAssetNameCharacters", S.bCheckAssetNameCharacters);
		Bool("bFixRedirectorsAfterRename", Out.bFixRedirectorsAfterRename);
		Bool("bCheckFolderCharacters", S.bCheckFolderCharacters);
		Bool("bCheckFolderPascalCase", S.bCheckFolderPascalCase);
		Bool("bNoTopLevelAssets", S.bNoTopLevelAssets);
		Bool("bCheckTexturePowerOfTwo", S.bCheckTexturePowerOfTwo);
		Bool("bCheckEmptyFolders", S.bCheckEmptyFolders);
		Bool("bCheckUnreferenced", S.bCheckUnreferenced);
		Bool("bCheckBrokenReferences", S.bCheckBrokenReferences);
		Bool("bCheckBlueprintCompile", S.bCheckBlueprintCompile);
		Bool("bCheckBlueprintLooseNodes", S.bCheckBlueprintLooseNodes);
		Bool("bCheckFunctionDescriptions", S.bCheckFunctionDescriptions);
		Bool("bCheckVariableTooltips", S.bCheckVariableTooltips);
		Bool("bCheckLightmapUVs", S.bCheckLightmapUVs);
		Bool("bNotifyOnNewAssets", Out.bNotifyOnNewAssets);

		Number("MaxPathLength", S.MaxPathLength);
		Number("MaxTextureSize", S.MaxTextureSize);
		Number("MaxTrianglesWithoutLODs", S.MaxTrianglesWithoutLODs);
		Number("MaxFunctionNodes", S.MaxFunctionNodes);
		Word("MapsFolderName", S.MapsFolderName);

		List("LegacyPrefixes", S.LegacyPrefixes);
		List("DisallowedFolderNames", S.DisallowedFolderNames);
		List("AllowedTextureSuffixes", S.AllowedTextureSuffixes);
		List("NormalMapSuffixes", S.NormalMapSuffixes);
		List("LinearTextureSuffixes", S.LinearTextureSuffixes);
		List("IgnoredAssets", S.IgnoredAssets);
		List("IgnoredIssues", S.IgnoredIssues);
		if (const FIniKey* Rates = Find("AllowedSampleRates"))
		{
			S.AllowedSampleRates.clear();
			for (const std::string& Item : Rates->Items)
			{
				long long Rate = 0;
				if (ParseWhole(Item, Rate))
				{
					S.AllowedSampleRates.push_back(Rate);
				}
			}
		}
		if (const FIniKey* Folders = Find("ExcludedFolders"))
		{
			S.ExcludedFolders.clear();
			for (const std::string& Item : Folders->Items)
			{
				// "(Path="/Game/Foo")"; a bare path is taken as it is.
				const std::string Path = Item.empty() || Item[0] != '(' ? Item : FieldOf(StructFields(Item), "Path");
				if (!Path.empty())
				{
					S.ExcludedFolders.push_back(Path);
				}
			}
		}
		if (const FIniKey* Rules = Find("NamingRules"))
		{
			std::vector<FNameRow> Table;
			for (const std::string& Item : Rules->Items)
			{
				const auto Fields = StructFields(Item);
				FNameRow Row{ ClassOf(Fields, "AssetClass"), ClassOf(Fields, "ParentClass"), FieldOf(Fields, "Prefix"), FieldOf(Fields, "Suffix") };
				if (!Row.AssetClass.empty()) // a rule without a class cannot match anything
				{
					Table.push_back(std::move(Row));
				}
			}
			S.bCustomNamingTable = !SameTable(Table, EpicAllarNameRows());
			if (S.bCustomNamingTable)
			{
				S.NamingTable = std::move(Table);
			}
		}
		return Out;
	}

	/** What a project with this old settings file should get. */
	struct FMigration
	{
		bool bFound = false;   // the file has the settings section
		FProfile Profile;      // the profile the old values stand for
		bool bDiffers = false; // it is not the built-in default: only then is a profile file worth writing
		bool bNotifyOnNewAssets = true;
		bool bFixRedirectorsAfterRename = true;
		/** Migrated once already (MarkLegacyIniMigrated): nothing reads the file or migrates it again, whether or not a profile file exists. */
		bool bAlreadyMigrated = false;
	};

	inline FMigration MigrateLegacyIni(const std::string& Text)
	{
		const FLegacyIni Ini = ParseLegacyIni(Text);
		FMigration Out;
		Out.bFound = Ini.bFound;
		Out.bNotifyOnNewAssets = Ini.bNotifyOnNewAssets;
		Out.bFixRedirectorsAfterRename = Ini.bFixRedirectorsAfterRename;
		Out.bAlreadyMigrated = Ini.bMigrated;
		Out.Profile = ProfileFromLegacySettings(Ini.Settings);
		Out.bDiffers = Out.bFound && ToProfileText(WriteProfile(Out.Profile)) != ToProfileText(WriteProfile(DefaultProfile()));
		return Out;
	}

	/**
	 * The old file's text with the migrated marker in its section, right below the section header (a section is added when there
	 * is none). Every other line stays as it is, line ends included. A file that has the marker already comes back unchanged.
	 */
	inline std::string MarkLegacyIniMigrated(const std::string& Text)
	{
		using namespace LegacyIniDetail;
		if (ParseLegacyIni(Text).bMigrated)
		{
			return Text;
		}
		const std::string Eol = Text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
		const std::string Marker = "; Turned into Config/AssetDoctorOne/Profile.json. Asset Doctor One no longer reads this file." + Eol
			+ LegacyIniMigratedKey() + "=True" + Eol;
		for (std::size_t At = 0; At < Text.size();)
		{
			const std::size_t Found = Text.find('\n', At);
			const std::size_t End = Found == std::string::npos ? Text.size() : Found;
			std::string Line = Trim(Text.substr(At, End - At));
			if (Line.compare(0, 3, "\xEF\xBB\xBF") == 0)
			{
				Line = Trim(Line.substr(3));
			}
			const std::size_t Next = Found == std::string::npos ? Text.size() : Found + 1;
			if (Lower(Line) == "[/script/assetdoctorone.assetdoctoronesettings]")
			{
				return Text.substr(0, Next) + (Found == std::string::npos ? Eol : std::string()) + Marker + Text.substr(Next);
			}
			At = Next;
		}
		const std::string Separator = Text.empty() || Text.back() == '\n' ? std::string() : Eol;
		return Text + Separator + "[/Script/AssetDoctorOne.AssetDoctorOneSettings]" + Eol + Marker;
	}
}
