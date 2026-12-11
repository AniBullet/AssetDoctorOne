// Copyright Bullet.S. MIT License.
//
// What the rules page does to a profile: tick a rule, pick a severity, pick an option of a parameter or type its own
// value, change where a row applies, add and remove rows. Everything is driven by the standard descriptions
// (Standards.h), so a new standard or parameter needs no code here and none in the page.
//
// The page holds a profile in memory, calls these functions on it and writes it out. A value the user types that does not
// fit a parameter is refused and the entry stays as it was; the page shows the box in red and saves nothing.
//
// Pure C++, no Unreal headers: compiled by the host tests and by the editor module.

#pragma once

#include "Catalog.h"
#include "Profile.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace AssetDoctor
{
	namespace ProfileEditDetail
	{
		inline std::string Trim(const std::string& Text)
		{
			std::size_t Begin = 0;
			std::size_t End = Text.size();
			while (Begin < End && (Text[Begin] == ' ' || Text[Begin] == '\t' || Text[Begin] == '\r' || Text[Begin] == '\n'))
			{
				++Begin;
			}
			while (End > Begin && (Text[End - 1] == ' ' || Text[End - 1] == '\t' || Text[End - 1] == '\r' || Text[End - 1] == '\n'))
			{
				--End;
			}
			return Text.substr(Begin, End - Begin);
		}

		/** The items of a typed list: separated by commas (also the full-width one) or line breaks, trimmed, empty ones dropped. */
		inline std::vector<std::string> SplitItems(const std::string& Text)
		{
			static const std::string FullWidthComma = "\xEF\xBC\x8C";
			std::vector<std::string> Items;
			std::string Current;
			for (std::size_t Index = 0; Index < Text.size();)
			{
				if (Text.compare(Index, FullWidthComma.size(), FullWidthComma) == 0)
				{
					Index += FullWidthComma.size();
				}
				else if (Text[Index] == ',' || Text[Index] == '\n' || Text[Index] == '\r')
				{
					++Index;
				}
				else
				{
					Current += Text[Index++];
					continue;
				}
				const std::string Item = Trim(Current);
				if (!Item.empty())
				{
					Items.push_back(Item);
				}
				Current.clear();
			}
			const std::string Item = Trim(Current);
			if (!Item.empty())
			{
				Items.push_back(Item);
			}
			return Items;
		}

		/** A whole number of 1 or more, as the profile reader takes it. Out is the number without leading zeros or spaces. */
		inline bool PositiveNumber(const std::string& Text, std::string& Out)
		{
			const std::string Trimmed = Trim(Text);
			if (!CatalogDetail::IsWhole(Trimmed))
			{
				return false;
			}
			const long long Value = std::stoll(Trimmed);
			if (Value < 1)
			{
				return false;
			}
			Out = std::to_string(Value);
			return true;
		}

		inline const FStandard* StandardOf(const FEntry& Entry) { return FindStandard(Entry.Standard); }

		inline FStandardPlan PlanOf(const FEntry& Entry)
		{
			FStandardPlan Plan;
			Plan.Standard = StandardOf(Entry);
			Plan.Entry = &Entry;
			return Plan;
		}
	}

	// ---- Rules ----

	/** Off, or the level the rule runs at in this entry: the entry's override, else the rule's default. Whether the whole entry is on is another matter. */
	inline ERuleLevel RuleLevelOf(const FEntry& Entry, const FRule& Rule)
	{
		for (const auto& Pair : Entry.Rules)
		{
			if (Pair.first == Rule.Id)
			{
				return Pair.second;
			}
		}
		return DefaultLevel(Rule);
	}

	/** How many of the standard's rules run in this entry. */
	inline int CountRulesOn(const FEntry& Entry)
	{
		int Count = 0;
		if (const FStandard* Standard = ProfileEditDetail::StandardOf(Entry))
		{
			for (const FRule& Rule : Standard->Rules)
			{
				Count += RuleLevelOf(Entry, Rule) != ERuleLevel::Off ? 1 : 0;
			}
		}
		return Count;
	}

	/** The tick box: on runs the rule at its default severity (or the one the entry already gave it), off stops it. */
	inline void SetRuleOn(FEntry& Entry, const FRule& Rule, bool bOn)
	{
		if (!bOn)
		{
			SetRule(Entry, Rule.Id, ERuleLevel::Off);
		}
		else if (RuleLevelOf(Entry, Rule) == ERuleLevel::Off)
		{
			// A rule that is off by default runs at the severity of the rule once it is ticked.
			SetRule(Entry, Rule.Id, LevelOf(Rule.Severity));
		}
	}

	/** The severity dropdown: a level other than Off, and the rule runs at it. */
	inline void SetRuleSeverity(FEntry& Entry, const FRule& Rule, ERuleLevel Level)
	{
		if (Level == ERuleLevel::Off)
		{
			return;
		}
		SetRule(Entry, Rule.Id, Level);
	}

	// ---- Parameters ----

	/** What "Custom..." stands for in a parameter, from the description alone. */
	enum class ECustomKind
	{
		None,       // the parameter has only its options
		Number,     // a whole number of 1 or more
		Text,       // a text
		List,       // a list of texts
		NumberList, // a list of whole numbers (sample rates)
		Table,      // the naming table
	};

	inline ECustomKind CustomKindOf(const FParam& Param)
	{
		if (!Param.bAllowCustom)
		{
			return ECustomKind::None;
		}
		switch (Param.Kind)
		{
		case EParamKind::Number: return ECustomKind::Number;
		case EParamKind::Text: return ECustomKind::Text;
		case EParamKind::List: return CatalogDetail::ListHoldsNumbers(Param) ? ECustomKind::NumberList : ECustomKind::List;
		default: return ECustomKind::Table;
		}
	}

	/** The index of the option the entry has chosen for the parameter, or -1 when the value is the user's own. */
	inline int SelectedOption(const FEntry& Entry, const FParam& Param)
	{
		const FStandardPlan Plan = ProfileEditDetail::PlanOf(Entry);
		if (Plan.IsCustom(Param.Id))
		{
			return -1;
		}
		const std::string Value = Plan.Text(Param.Id);
		for (std::size_t Index = 0; Index < Param.Options.size(); ++Index)
		{
			if (Value == Param.Options[Index].Value)
			{
				return int(Index);
			}
		}
		// An unmentioned parameter is at its default; a value that is no option and not custom cannot be told apart from it.
		for (std::size_t Index = 0; Index < Param.Options.size(); ++Index)
		{
			if (std::string(Param.Default) == Param.Options[Index].Value)
			{
				return int(Index);
			}
		}
		return -1;
	}

	/** The value box of "Custom...": the number or text, the items of a list separated by ", ". Empty for the table. */
	inline std::string CustomText(const FEntry& Entry, const FParam& Param)
	{
		const FStandardPlan Plan = ProfileEditDetail::PlanOf(Entry);
		switch (CustomKindOf(Param))
		{
		case ECustomKind::Number:
		case ECustomKind::Text:
			return Plan.Text(Param.Id);
		case ECustomKind::List:
		case ECustomKind::NumberList:
		{
			std::string Out;
			for (const std::string& Item : Plan.List(Param.Id))
			{
				Out += (Out.empty() ? "" : ", ") + Item;
			}
			return Out;
		}
		default:
			return std::string();
		}
	}

	/** Picks one of the parameter's ready-made options. Drops the user's own list or table. */
	inline void ChooseOption(FEntry& Entry, const FParam& Param, int OptionIndex)
	{
		if (OptionIndex < 0 || OptionIndex >= int(Param.Options.size()))
		{
			return;
		}
		SetParam(Entry, Param.Id, Param.Options[std::size_t(OptionIndex)].Value);
		if (CustomKindOf(Param) == ECustomKind::Table)
		{
			Entry.NameTable.clear();
		}
	}

	/**
	 * Switches to the user's own value, starting from what the entry has now (the number, the text, the items of the option),
	 * so the box is never empty. The table starts from SeedRows. The value stays "own" even while it equals an option.
	 */
	inline void ChooseCustom(FEntry& Entry, const FParam& Param, const std::vector<FNameRow>& SeedRows)
	{
		const ECustomKind Kind = CustomKindOf(Param);
		if (Kind == ECustomKind::None)
		{
			return;
		}
		if (Kind == ECustomKind::Table)
		{
			SetNameTable(Entry, SeedRows);
			return;
		}
		if (Kind == ECustomKind::Number || Kind == ECustomKind::Text)
		{
			SetParam(Entry, Param.Id, CustomText(Entry, Param));
			return;
		}
		const std::vector<std::string> Items = ProfileEditDetail::PlanOf(Entry).List(Param.Id);
		SetParam(Entry, Param.Id, "custom");
		Entry.Lists.emplace_back(Param.Id, Items);
	}

	/** Whether the typed text can be the parameter's own value. */
	inline bool IsValidCustomText(const FParam& Param, const std::string& Text)
	{
		std::string Number;
		switch (CustomKindOf(Param))
		{
		case ECustomKind::Number:
			return ProfileEditDetail::PositiveNumber(Text, Number);
		case ECustomKind::Text:
			return !ProfileEditDetail::Trim(Text).empty();
		case ECustomKind::List:
			return !ProfileEditDetail::SplitItems(Text).empty();
		case ECustomKind::NumberList:
		{
			const std::vector<std::string> Items = ProfileEditDetail::SplitItems(Text);
			for (const std::string& Item : Items)
			{
				if (!ProfileEditDetail::PositiveNumber(Item, Number))
				{
					return false;
				}
			}
			return !Items.empty();
		}
		default:
			return false;
		}
	}

	/** Applies typed text as the parameter's own value. False and nothing changed when it does not fit. */
	inline bool SetCustomText(FEntry& Entry, const FParam& Param, const std::string& Text)
	{
		if (!IsValidCustomText(Param, Text))
		{
			return false;
		}
		std::string Number;
		switch (CustomKindOf(Param))
		{
		case ECustomKind::Number:
			ProfileEditDetail::PositiveNumber(Text, Number);
			SetParam(Entry, Param.Id, Number);
			return true;
		case ECustomKind::Text:
			SetParam(Entry, Param.Id, ProfileEditDetail::Trim(Text));
			return true;
		default:
		{
			std::vector<std::string> Items = ProfileEditDetail::SplitItems(Text);
			if (CustomKindOf(Param) == ECustomKind::NumberList)
			{
				for (std::string& Item : Items)
				{
					ProfileEditDetail::PositiveNumber(Item, Item);
				}
			}
			SetParam(Entry, Param.Id, "custom");
			Entry.Lists.emplace_back(Param.Id, std::move(Items));
			return true;
		}
		}
	}

	/** How the parameter's value reads in the overview: the option's title, the user's number / text / list, or "N prefixes". */
	inline std::string ParamLabel(const FEntry& Entry, const FParam& Param, bool bChinese)
	{
		const int Selected = SelectedOption(Entry, Param);
		if (Selected >= 0)
		{
			const FLabel& Title = Param.Options[std::size_t(Selected)].Title;
			return bChinese ? Title.Zh : Title.En;
		}
		if (CustomKindOf(Param) == ECustomKind::Table)
		{
			const std::size_t Count = Entry.NameTable.size();
			return std::to_string(Count) + (bChinese ? " \xE6\x9D\xA1\xE5\x89\x8D\xE7\xBC\x80" : Count == 1 ? " prefix" : " prefixes");
		}
		return CustomText(Entry, Param);
	}

	// ---- The user's own naming table ----

	/** Adds the row for a class, or replaces the prefix and suffix of the class's row that has no parent class. False: a row needs a class and a prefix or a suffix. */
	inline bool AddNameRow(FEntry& Entry, const std::string& AssetClass, const std::string& Prefix, const std::string& Suffix)
	{
		if (AssetClass.empty() || (Prefix.empty() && Suffix.empty()))
		{
			return false;
		}
		for (FNameRow& Row : Entry.NameTable)
		{
			if (Row.AssetClass == AssetClass && Row.ParentClass.empty())
			{
				Row.Prefix = Prefix;
				Row.Suffix = Suffix;
				return true;
			}
		}
		Entry.NameTable.push_back({ AssetClass, std::string(), Prefix, Suffix });
		return true;
	}

	/** Changes the prefix and suffix of one row. False when there is no such row or both would be empty. */
	inline bool SetNameRow(FEntry& Entry, std::size_t Index, const std::string& Prefix, const std::string& Suffix)
	{
		if (Index >= Entry.NameTable.size() || (Prefix.empty() && Suffix.empty()))
		{
			return false;
		}
		Entry.NameTable[Index].Prefix = Prefix;
		Entry.NameTable[Index].Suffix = Suffix;
		return true;
	}

	inline void RemoveNameRow(FEntry& Entry, std::size_t Index)
	{
		if (Index < Entry.NameTable.size())
		{
			Entry.NameTable.erase(Entry.NameTable.begin() + std::ptrdiff_t(Index));
		}
	}

	// ---- Rows ----

	/** A new row goes last, so at equal specificity it wins. It starts from the standard's defaults. Returns its index, or -1 for a standard that does not exist. */
	inline std::size_t AddEntry(FProfile& Profile, const std::string& StandardId, std::vector<std::string> Folders, std::vector<std::string> AssetClasses)
	{
		const FStandard* Standard = FindStandard(StandardId);
		if (!Standard)
		{
			return std::size_t(-1);
		}
		FEntry Entry = DefaultEntry(*Standard);
		Entry.Folders = std::move(Folders);
		Entry.AssetClasses = std::move(AssetClasses);
		Profile.Entries.push_back(std::move(Entry));
		return Profile.Entries.size() - 1;
	}

	inline void RemoveEntry(FProfile& Profile, std::size_t Index)
	{
		if (Index < Profile.Entries.size())
		{
			Profile.Entries.erase(Profile.Entries.begin() + std::ptrdiff_t(Index));
		}
	}

	/** The row now follows another standard: where it applies and whether it is on stay, the parameters and rules start from the new standard's defaults. */
	inline void ChangeStandard(FEntry& Entry, const std::string& StandardId)
	{
		const FStandard* Standard = FindStandard(StandardId);
		if (!Standard)
		{
			return;
		}
		FEntry Fresh = DefaultEntry(*Standard);
		Fresh.Folders = std::move(Entry.Folders);
		Fresh.AssetClasses = std::move(Entry.AssetClasses);
		Fresh.bEnabled = Entry.bEnabled;
		Entry = std::move(Fresh);
	}

	// ---- Selectors ----

	/** What a selector item looks like on a chip: a class by its short name ("StaticMesh"), a folder as it is. */
	inline std::string SelectorLabel(const std::string& Item)
	{
		if (!Item.empty() && Item[0] == '/')
		{
			const std::size_t Dot = Item.rfind('.');
			if (Dot != std::string::npos && Item.find('/', Dot) == std::string::npos)
			{
				return Item.substr(Dot + 1);
			}
		}
		return Item;
	}

	/** Adds a folder (must start with "/", a trailing slash is dropped) or a class to a selector list. False: not added (empty, malformed or already there, ignoring letter case). */
	inline bool AddSelectorItem(std::vector<std::string>& List, std::string Item, bool bFolder)
	{
		Item = ProfileEditDetail::Trim(Item);
		if (bFolder)
		{
			Item = ProfileDetail::TrimTrailingSlashes(Item);
		}
		if (Item.empty() || (bFolder && Item[0] != '/'))
		{
			return false;
		}
		const std::string Key = ProfileDetail::Lower(Item);
		for (const std::string& Existing : List)
		{
			if (ProfileDetail::Lower(bFolder ? ProfileDetail::TrimTrailingSlashes(Existing) : Existing) == Key)
			{
				return false;
			}
		}
		List.push_back(Item);
		return true;
	}

	inline void RemoveSelectorItem(std::vector<std::string>& List, const std::string& Item)
	{
		const std::string Key = ProfileDetail::Lower(ProfileDetail::TrimTrailingSlashes(Item));
		List.erase(std::remove_if(List.begin(), List.end(), [&](const std::string& Existing) { return ProfileDetail::Lower(ProfileDetail::TrimTrailingSlashes(Existing)) == Key; }), List.end());
	}
}
