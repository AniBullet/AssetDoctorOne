// Copyright Bullet.S. MIT License.
//
// The profile in memory and the entry resolution: given a profile and an asset (or folder), which entry rules each
// standard, which rules run at what level, and with which parameters. The scanner and the deep scan ask only this
// module what to run; they never read a setting themselves.
// Pure C++, no Unreal headers: compiled by the host tests and by the editor module.
//
// Resolution, per asset and per standard: among the entries that cover the asset the most specific one wins and
// replaces the others (no merging). A deeper folder selector is more specific; at equal depth an entry that names asset
// types is; at equal specificity the later entry is. A standard no entry covers uses its built-in default entry.

#pragma once

#include "Standards.h"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace AssetDoctor
{
	/** The project's conventions. Paths are package paths ("/Game/UI"), compared ignoring letter case. */
	struct FProfile
	{
		int Version = 1;
		std::vector<FEntry> Entries;
		std::vector<std::string> ExcludedFolders; // never checked, with everything below
		std::vector<std::string> IgnoredAssets;   // package names ("/Game/Env/Rock")
		std::vector<std::string> IgnoredIssues;   // "RuleId|/Game/Env/Rock" (a folder issue: the folder path)
	};

	/** What a project that never edited anything gets: every standard's default entry, and the folders that are nobody's business. */
	inline FProfile DefaultProfile()
	{
		FProfile Profile;
		for (const FStandard& Standard : GetStandards())
		{
			Profile.Entries.push_back(DefaultEntry(Standard));
		}
		Profile.ExcludedFolders = { "/Game/Developers", "/Game/L10N" };
		return Profile;
	}

	// ---- Building entries ----

	inline ERuleLevel LevelOf(ESeverity Severity)
	{
		return Severity == ESeverity::Error ? ERuleLevel::Error : Severity == ESeverity::Warning ? ERuleLevel::Warning : ERuleLevel::Info;
	}

	/** The level a rule has when an entry says nothing about it. */
	inline ERuleLevel DefaultLevel(const FRule& Rule)
	{
		return Rule.bDefaultOn ? LevelOf(Rule.Severity) : ERuleLevel::Off;
	}

	/** Sets a parameter to an option value or a custom number / text. */
	inline void SetParam(FEntry& Entry, const std::string& ParamId, const std::string& Value)
	{
		Entry.Lists.erase(std::remove_if(Entry.Lists.begin(), Entry.Lists.end(), [&](const auto& Pair) { return Pair.first == ParamId; }), Entry.Lists.end());
		for (auto& Pair : Entry.Params)
		{
			if (Pair.first == ParamId)
			{
				Pair.second = Value;
				return;
			}
		}
		Entry.Params.emplace_back(ParamId, Value);
	}

	/** Sets a list parameter: the option that stands for exactly these items if there is one, otherwise a custom list. */
	inline void SetList(FEntry& Entry, const std::string& ParamId, const std::vector<std::string>& Items)
	{
		if (const FStandard* Standard = FindStandard(Entry.Standard))
		{
			for (const FParam& Param : Standard->Params)
			{
				if (ParamId != Param.Id)
				{
					continue;
				}
				for (const FParamOption& Option : Param.Options)
				{
					if (Option.Items == Items)
					{
						SetParam(Entry, ParamId, Option.Value);
						return;
					}
				}
			}
		}
		SetParam(Entry, ParamId, "custom");
		Entry.Lists.emplace_back(ParamId, Items);
	}

	/** Selects the "custom" naming scheme with the project's own table. */
	inline void SetNameTable(FEntry& Entry, std::vector<FNameRow> Rows)
	{
		SetParam(Entry, "scheme", "custom");
		Entry.NameTable = std::move(Rows);
	}

	/** Sets a rule's level. The default level removes the override: an entry only holds differences. */
	inline void SetRule(FEntry& Entry, const std::string& RuleId, ERuleLevel Level)
	{
		Entry.Rules.erase(std::remove_if(Entry.Rules.begin(), Entry.Rules.end(), [&](const auto& Pair) { return Pair.first == RuleId; }), Entry.Rules.end());
		if (const FStandard* Standard = FindStandard(StandardIdOfRule(RuleId)))
		{
			for (const FRule& Rule : Standard->Rules)
			{
				if (RuleId == Rule.Id && DefaultLevel(Rule) == Level)
				{
					return;
				}
			}
		}
		Entry.Rules.emplace_back(RuleId, Level);
	}

	namespace ProfileDetail
	{
		inline std::string Lower(std::string Text)
		{
			for (char& Ch : Text)
			{
				Ch = Ch >= 'A' && Ch <= 'Z' ? char(Ch - 'A' + 'a') : Ch;
			}
			return Text;
		}

		inline std::string TrimTrailingSlashes(std::string Path)
		{
			while (!Path.empty() && Path.back() == '/')
			{
				Path.pop_back();
			}
			return Path;
		}

		/** Folder segments: "/Game/UI" is 2. */
		inline int Depth(const std::string& Folder)
		{
			int Depth = 0;
			bool bInSegment = false;
			for (char Ch : Folder)
			{
				if (Ch == '/')
				{
					bInSegment = false;
				}
				else if (!bInSegment)
				{
					bInSegment = true;
					++Depth;
				}
			}
			return Depth;
		}

		/** Both lower case, Folder without a trailing slash. */
		inline bool InFolder(const std::string& Path, const std::string& Folder)
		{
			return Path.size() >= Folder.size() && Path.compare(0, Folder.size(), Folder) == 0 && (Path.size() == Folder.size() || Path[Folder.size()] == '/');
		}

		inline bool ParseNumber(const std::string& Text, long long& Out)
		{
			if (Text.empty())
			{
				return false;
			}
			char* End = nullptr;
			const long long Value = std::strtoll(Text.c_str(), &End, 10);
			if (End == Text.c_str() || *End != '\0')
			{
				return false;
			}
			Out = Value;
			return true;
		}
	}

	using FUnknownIdHook = void (*)(const std::string& StandardId, const std::string& Id);

	/**
	 * Called when the scan asks for a standard, or asks a standard's plan for a rule or parameter, that does not exist: a typo in the
	 * code that asks (the id then reads as off, 0 or empty). Id is empty for an unknown standard. Null: nothing is called. The editor
	 * module makes it an ensure; the host tests record the calls.
	 */
	inline FUnknownIdHook& UnknownIdHook()
	{
		static FUnknownIdHook Hook = nullptr;
		return Hook;
	}

	namespace ProfileDetail
	{
		inline void ReportUnknownId(const std::string& StandardId, const std::string& Id)
		{
			if (UnknownIdHook())
			{
				UnknownIdHook()(StandardId, Id);
			}
		}
	}

	/** What one standard does for one asset or folder: the winning entry, read through the standard's defaults. */
	class FStandardPlan
	{
	public:
		const FStandard* Standard = nullptr; // null: no such standard, nothing runs
		const FEntry* Entry = nullptr;
		int EntryIndex = -1; // index into FProfile::Entries, -1 = the built-in default entry

		bool IsEnabled() const { return Standard && Entry && Entry->bEnabled; }

		/** Off, or the severity the rule is reported at: the entry's override, else the rule's default. A disabled standard runs nothing. */
		ERuleLevel Level(const std::string& RuleId) const
		{
			const FRule* Rule = FindOwnRule(RuleId);
			if (!Rule || !IsEnabled())
			{
				return ERuleLevel::Off;
			}
			for (const auto& Pair : Entry->Rules)
			{
				if (Pair.first == RuleId)
				{
					return Pair.second;
				}
			}
			return DefaultLevel(*Rule);
		}

		bool IsOn(const std::string& RuleId) const { return Level(RuleId) != ERuleLevel::Off; }

		/** The parameter's value as the profile writes it: an option value or a custom number / text. Unmentioned: the default. */
		std::string Text(const std::string& ParamId) const
		{
			const FParam* Param = FindParam(ParamId);
			return Param ? TextOf(*Param) : "";
		}

		/** A number parameter. A value that is not a number reads as the default; an unknown parameter as 0. */
		long long Number(const std::string& ParamId) const
		{
			const FParam* Param = FindParam(ParamId);
			long long Value = 0;
			if (Param && !ProfileDetail::ParseNumber(TextOf(*Param), Value))
			{
				ProfileDetail::ParseNumber(Param->Default, Value);
			}
			return Value;
		}

		/** A list parameter: the custom list, or the items of the chosen option. */
		std::vector<std::string> List(const std::string& ParamId) const
		{
			const FParam* Param = FindParam(ParamId);
			if (!Param)
			{
				return {};
			}
			if (const std::vector<std::string>* Custom = FindCustomList(ParamId))
			{
				return *Custom;
			}
			const std::string Value = TextOf(*Param);
			for (const FParamOption& Option : Param->Options)
			{
				if (Value == Option.Value)
				{
					return Option.Items;
				}
			}
			for (const FParamOption& Option : Param->Options)
			{
				if (Param->Default == std::string(Option.Value))
				{
					return Option.Items;
				}
			}
			return {};
		}

		/** The value is not one of the parameter's options: the user's own number, text, list or table. */
		bool IsCustom(const std::string& ParamId) const
		{
			const FParam* Param = FindParam(ParamId);
			if (!Param)
			{
				return false;
			}
			if (FindCustomList(ParamId))
			{
				return true;
			}
			const std::string Value = TextOf(*Param);
			for (const FParamOption& Option : Param->Options)
			{
				if (Value == Option.Value)
				{
					return false;
				}
			}
			return true;
		}

		/** The project's own naming table; only meaningful when IsCustom("scheme"). */
		const std::vector<FNameRow>& NameTable() const
		{
			static const std::vector<FNameRow> None;
			return Entry ? Entry->NameTable : None;
		}

	private:
		/** The standard's rule with this id. Null without a standard (Resolve reported that), or for an id it does not have (reported here). */
		const FRule* FindOwnRule(const std::string& RuleId) const
		{
			if (!Standard)
			{
				return nullptr;
			}
			for (const FRule& Rule : Standard->Rules)
			{
				if (RuleId == Rule.Id)
				{
					return &Rule;
				}
			}
			ProfileDetail::ReportUnknownId(Standard->Id, RuleId);
			return nullptr;
		}

		/** The standard's parameter with this id, like FindOwnRule. */
		const FParam* FindParam(const std::string& ParamId) const
		{
			if (!Standard)
			{
				return nullptr;
			}
			for (const FParam& Param : Standard->Params)
			{
				if (ParamId == Param.Id)
				{
					return &Param;
				}
			}
			ProfileDetail::ReportUnknownId(Standard->Id, ParamId);
			return nullptr;
		}

		std::string TextOf(const FParam& Param) const
		{
			if (Entry)
			{
				for (const auto& Pair : Entry->Params)
				{
					if (Pair.first == Param.Id)
					{
						return Pair.second;
					}
				}
			}
			return Param.Default;
		}

		const std::vector<std::string>* FindCustomList(const std::string& ParamId) const
		{
			if (Entry)
			{
				for (const auto& Pair : Entry->Lists)
				{
					if (Pair.first == ParamId)
					{
						return &Pair.second;
					}
				}
			}
			return nullptr;
		}
	};

	/**
	 * A profile prepared for lookups. Plans point into the resolver, so it must outlive them.
	 * Asset classes are given as a chain: the asset's own class first, then its ancestors, as class paths
	 * ("/Script/Engine.Texture2D"). A type selector matches any class of the chain, by class path or by short name.
	 */
	class FResolver
	{
	public:
		explicit FResolver(FProfile InProfile)
			: Profile(std::move(InProfile))
		{
			for (const FStandard& Standard : GetStandards())
			{
				Defaults.push_back(DefaultEntry(Standard));
			}
			for (const FEntry& Entry : Profile.Entries)
			{
				FCompiled Compiled;
				Compiled.StandardIndex = IndexOfStandard(Entry.Standard);
				for (const std::string& Folder : Entry.Folders)
				{
					std::string Trimmed = ProfileDetail::Lower(ProfileDetail::TrimTrailingSlashes(Folder));
					if (!Trimmed.empty())
					{
						Compiled.Folders.push_back(std::move(Trimmed));
					}
				}
				for (const std::string& Class : Entry.AssetClasses)
				{
					if (!Class.empty())
					{
						Compiled.Classes.push_back(ProfileDetail::Lower(Class));
					}
				}
				Entries.push_back(std::move(Compiled));
			}
			for (const std::string& Folder : Profile.ExcludedFolders)
			{
				std::string Trimmed = ProfileDetail::Lower(ProfileDetail::TrimTrailingSlashes(Folder));
				if (!Trimmed.empty())
				{
					Excluded.push_back(std::move(Trimmed));
				}
			}
			for (const std::string& Asset : Profile.IgnoredAssets)
			{
				IgnoredAssets.insert(ProfileDetail::Lower(Asset));
			}
			for (const std::string& Key : Profile.IgnoredIssues)
			{
				IgnoredIssues.insert(ProfileDetail::Lower(Key));
			}
		}

		FResolver(const FResolver&) = delete;
		FResolver& operator=(const FResolver&) = delete;

		const FProfile& GetProfile() const { return Profile; }

		/**
		 * The entry that rules this standard for an asset: PackagePath is the folder the asset sits in, ClassChain its class
		 * and ancestors. For a folder pass the folder's own path and an empty chain (type selectors never cover a folder).
		 */
		FStandardPlan Resolve(const std::string& StandardId, const std::string& PackagePath, const std::vector<std::string>& ClassChain) const
		{
			FStandardPlan Plan;
			const int StandardIndex = IndexOfStandard(StandardId);
			if (StandardIndex < 0)
			{
				ProfileDetail::ReportUnknownId(StandardId, std::string());
				return Plan;
			}
			Plan.Standard = &GetStandards()[std::size_t(StandardIndex)];

			const std::string Path = ProfileDetail::Lower(PackagePath);
			std::vector<std::string> Chain; // lower case, filled when an entry needs it
			bool bChainReady = false;

			int BestIndex = -1;
			int BestDepth = 0;
			bool bBestHasTypes = false;
			for (std::size_t Index = 0; Index < Entries.size(); ++Index)
			{
				const FCompiled& Entry = Entries[Index];
				if (Entry.StandardIndex != StandardIndex)
				{
					continue;
				}
				int Depth = 0;
				if (!Entry.Folders.empty())
				{
					bool bCovered = false;
					for (const std::string& Folder : Entry.Folders)
					{
						if (ProfileDetail::InFolder(Path, Folder))
						{
							bCovered = true;
							Depth = std::max(Depth, ProfileDetail::Depth(Folder));
						}
					}
					if (!bCovered)
					{
						continue;
					}
				}
				const bool bHasTypes = !Entry.Classes.empty();
				if (bHasTypes)
				{
					if (!bChainReady)
					{
						for (const std::string& Class : ClassChain)
						{
							Chain.push_back(ProfileDetail::Lower(Class));
						}
						bChainReady = true;
					}
					if (!AnyClassMatches(Entry.Classes, Chain))
					{
						continue;
					}
				}
				// Later entries win ties, so only a strictly less specific entry loses.
				const bool bBetter = BestIndex < 0 || Depth > BestDepth || (Depth == BestDepth && (bHasTypes || !bBestHasTypes));
				if (bBetter)
				{
					BestIndex = int(Index);
					BestDepth = Depth;
					bBestHasTypes = bHasTypes;
				}
			}

			if (BestIndex >= 0)
			{
				Plan.Entry = &Profile.Entries[std::size_t(BestIndex)];
				Plan.EntryIndex = BestIndex;
			}
			else
			{
				Plan.Entry = &Defaults[std::size_t(StandardIndex)];
				Plan.EntryIndex = -1;
			}
			return Plan;
		}

		/** Some entry names asset types. Without any, the class chain of an asset does not matter and need not be looked up. */
		bool HasTypeSelectors() const
		{
			for (const FCompiled& Entry : Entries)
			{
				if (!Entry.Classes.empty())
				{
					return true;
				}
			}
			return false;
		}

		/** Never checked: the folder is, or is inside, an excluded folder. */
		bool IsExcluded(const std::string& PackagePath) const
		{
			if (Excluded.empty())
			{
				return false;
			}
			const std::string Path = ProfileDetail::Lower(PackagePath);
			for (const std::string& Folder : Excluded)
			{
				if (ProfileDetail::InFolder(Path, Folder))
				{
					return true;
				}
			}
			return false;
		}

		bool IsAssetIgnored(const std::string& PackageName) const { return !IgnoredAssets.empty() && IgnoredAssets.count(ProfileDetail::Lower(PackageName)) > 0; }

		/** Path: the asset's package name, or for a folder issue the folder path. */
		bool IsIssueIgnored(const std::string& RuleId, const std::string& Path) const { return !IgnoredIssues.empty() && IgnoredIssues.count(ProfileDetail::Lower(RuleId + "|" + Path)) > 0; }

	private:
		struct FCompiled
		{
			int StandardIndex = -1;
			std::vector<std::string> Folders; // lower case, no trailing slash
			std::vector<std::string> Classes; // lower case
		};

		static int IndexOfStandard(const std::string& Id)
		{
			const std::vector<FStandard>& All = GetStandards();
			for (std::size_t Index = 0; Index < All.size(); ++Index)
			{
				if (Id == All[Index].Id)
				{
					return int(Index);
				}
			}
			return -1;
		}

		static bool AnyClassMatches(const std::vector<std::string>& Selectors, const std::vector<std::string>& Chain)
		{
			for (const std::string& Class : Chain)
			{
				const std::size_t Dot = Class.rfind('.');
				const std::string ShortName = Dot == std::string::npos ? Class : Class.substr(Dot + 1);
				for (const std::string& Selector : Selectors)
				{
					if (Selector == Class || Selector == ShortName)
					{
						return true;
					}
				}
			}
			return false;
		}

		FProfile Profile;
		std::vector<FEntry> Defaults; // one per standard, in GetStandards() order
		std::vector<FCompiled> Entries; // parallel to Profile.Entries
		std::vector<std::string> Excluded;
		std::set<std::string> IgnoredAssets;
		std::set<std::string> IgnoredIssues;
	};
}
