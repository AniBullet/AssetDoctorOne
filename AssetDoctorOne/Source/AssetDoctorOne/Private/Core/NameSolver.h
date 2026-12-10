// Copyright Bullet.S. MIT License.
//
// Pure C++ naming core. No Unreal headers on purpose: the same file is compiled by the
// host tests in /Tests (plain g++) and by the editor module (CharT = TCHAR).

#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace AssetDoctor
{
	template <class C>
	struct TRule
	{
		std::basic_string<C> AssetClass;  // "/Script/Engine.StaticMesh"
		std::basic_string<C> ParentClass; // Blueprint parent class, empty = any
		std::basic_string<C> Prefix;
		std::basic_string<C> Suffix;
	};

	/** Checks on the part of the name between prefix and suffix. */
	struct FBodyOptions
	{
		bool bPascalCase = false;      // every "_"-separated word starts with a capital: SM_rock_mossy -> SM_Rock_Mossy
		bool bCleanSeparators = false; // "-", "+", spaces and doubled "_" become one "_": SM_Rock--01 -> SM_Rock_01
	};

	/** What a suggested name changes, as bit flags. Lets the UI say why a name is flagged. */
	enum ENameChange : unsigned
	{
		NameChange_Affix = 1,      // prefix or suffix added, replaced or re-cased
		NameChange_Casing = 2,     // a word did not start with a capital
		NameChange_Separators = 4, // "-", "+", spaces or doubled "_"
	};

	template <class C>
	struct TNameCheck
	{
		bool bCompliant = true;
		unsigned Changes = 0;
		std::basic_string<C> Suggested;
	};

	namespace Detail
	{
		template <class C> bool IsUpper(C Ch) { return Ch >= C('A') && Ch <= C('Z'); }
		template <class C> bool IsLowerOrDigit(C Ch) { return (Ch >= C('a') && Ch <= C('z')) || (Ch >= C('0') && Ch <= C('9')); }
		template <class C> C ToLower(C Ch) { return IsUpper(Ch) ? C(Ch - C('A') + C('a')) : Ch; }

		template <class C>
		bool EqualsAt(const std::basic_string<C>& Text, std::size_t Pos, const std::basic_string<C>& Part, bool bIgnoreCase)
		{
			if (Pos + Part.size() > Text.size())
			{
				return false;
			}
			for (std::size_t i = 0; i < Part.size(); ++i)
			{
				const C A = Text[Pos + i];
				const C B = Part[i];
				if (bIgnoreCase ? ToLower(A) != ToLower(B) : A != B)
				{
					return false;
				}
			}
			return true;
		}

		template <class C>
		bool StartsWith(const std::basic_string<C>& Text, const std::basic_string<C>& Part, bool bIgnoreCase = false)
		{
			return EqualsAt(Text, 0, Part, bIgnoreCase);
		}

		template <class C>
		bool EndsWith(const std::basic_string<C>& Text, const std::basic_string<C>& Part, bool bIgnoreCase = false)
		{
			return Part.size() <= Text.size() && EqualsAt(Text, Text.size() - Part.size(), Part, bIgnoreCase);
		}

		template <class C>
		bool SameClass(const std::basic_string<C>& A, const std::basic_string<C>& B)
		{
			return A.size() == B.size() && EqualsAt(A, 0, B, true);
		}

		template <class C>
		std::basic_string<C> FixPrefix(const std::basic_string<C>& Name, const std::basic_string<C>& Prefix, const std::vector<std::basic_string<C>>& KnownPrefixes)
		{
			if (Prefix.empty() || StartsWith(Name, Prefix))
			{
				return Name;
			}
			// sm_Rock -> SM_Rock
			if (StartsWith(Name, Prefix, true))
			{
				return Prefix + Name.substr(Prefix.size());
			}
			// T_Rock -> SM_Rock, m_Wall -> MI_Wall : swap out another convention's prefix (longest wins, any letter case)
			std::size_t Strip = 0;
			for (const std::basic_string<C>& Known : KnownPrefixes)
			{
				if (Known.size() > Strip && Known.size() < Name.size() && StartsWith(Name, Known, true))
				{
					Strip = Known.size();
				}
			}
			if (Strip > 0)
			{
				return Prefix + Name.substr(Strip);
			}
			// SMRock -> SM_Rock, EWeaponType -> E_WeaponType : prefix glued on without the underscore
			if (Prefix.size() > 1 && Prefix.back() == C('_'))
			{
				const std::basic_string<C> Stem = Prefix.substr(0, Prefix.size() - 1);
				const std::size_t N = Stem.size();
				if (StartsWith(Name, Stem) && Name.size() > N + 1 && IsUpper(Name[N]) && IsLowerOrDigit(Name[N + 1]))
				{
					return Prefix + Name.substr(N);
				}
				// SM-Rock, "sm rock" -> SM_Rock : the right prefix with the wrong separator
				if (Name.size() > N + 1 && StartsWith(Name, Stem, true)
					&& (Name[N] == C('-') || Name[N] == C(' ') || Name[N] == C('.') || Name[N] == C('+')))
				{
					return Prefix + Name.substr(N + 1);
				}
				// Rock_SM -> SM_Rock : the prefix was written at the end
				const std::basic_string<C> Tail = std::basic_string<C>(1, C('_')) + Stem;
				if (Name.size() > Tail.size() && EndsWith(Name, Tail, true))
				{
					return Prefix + Name.substr(0, Name.size() - Tail.size());
				}
			}
			return Prefix + Name;
		}

		template <class C>
		std::basic_string<C> FixSuffix(const std::basic_string<C>& Name, const std::basic_string<C>& Suffix, const std::vector<std::basic_string<C>>& KnownSuffixes)
		{
			if (Suffix.empty() || EndsWith(Name, Suffix))
			{
				return Name;
			}
			if (EndsWith(Name, Suffix, true))
			{
				return Name.substr(0, Name.size() - Suffix.size()) + Suffix;
			}
			std::size_t Strip = 0;
			for (const std::basic_string<C>& Known : KnownSuffixes)
			{
				if (Known.size() > Strip && Known.size() < Name.size() && EndsWith(Name, Known))
				{
					Strip = Known.size();
				}
			}
			return Name.substr(0, Name.size() - Strip) + Suffix;
		}

		/** Non-ASCII characters (e.g. Chinese) are left untouched: there is no safe automatic fix for them. */
		template <class C>
		std::basic_string<C> CleanBody(const std::basic_string<C>& Body, const FBodyOptions& Options)
		{
			std::basic_string<C> Out;
			bool bWordStart = true;
			for (C Ch : Body)
			{
				const bool bAscii = static_cast<unsigned long>(Ch) < 128;
				const bool bSeparator = Ch == C('_') || (Options.bCleanSeparators && bAscii && !IsUpper(Ch) && !IsLowerOrDigit(Ch));
				if (bSeparator)
				{
					const bool bDoubled = !Out.empty() && Out.back() == C('_');
					if (Options.bCleanSeparators ? (!Out.empty() && !bDoubled) : true)
					{
						Out.push_back(Options.bCleanSeparators ? C('_') : Ch);
					}
					bWordStart = true;
					continue;
				}
				const bool bLower = Ch >= C('a') && Ch <= C('z');
				Out.push_back(Options.bPascalCase && bWordStart && bLower ? C(Ch - C('a') + C('A')) : Ch);
				bWordStart = false;
			}
			if (Options.bCleanSeparators)
			{
				while (!Out.empty() && Out.back() == C('_'))
				{
					Out.pop_back();
				}
			}
			// Nothing left (the body was only separators): better an odd name than an empty one.
			return Out.empty() ? Body : Out;
		}
	}

	/**
	 * Picks the rules that apply to an asset.
	 * AssetClassChain: the asset's class first, then its ancestors.
	 * ParentClassChain: for Blueprint-like assets, the Blueprint's parent class first, then its ancestors. Empty otherwise.
	 *
	 * The most derived asset class that has a usable rule wins. Inside that class, rules bound to the
	 * nearest Blueprint parent beat rules without a parent. Several results = alternatives, first one is preferred.
	 */
	template <class C>
	std::vector<std::size_t> MatchRules(
		const std::vector<std::basic_string<C>>& AssetClassChain,
		const std::vector<std::basic_string<C>>& ParentClassChain,
		const std::vector<TRule<C>>& Rules)
	{
		for (const std::basic_string<C>& AssetClass : AssetClassChain)
		{
			std::vector<std::size_t> Generic;
			std::vector<std::size_t> Specific;
			std::size_t BestDistance = ParentClassChain.size();

			for (std::size_t i = 0; i < Rules.size(); ++i)
			{
				if (!Detail::SameClass(Rules[i].AssetClass, AssetClass))
				{
					continue;
				}
				if (Rules[i].ParentClass.empty())
				{
					Generic.push_back(i);
					continue;
				}
				for (std::size_t Distance = 0; Distance <= BestDistance && Distance < ParentClassChain.size(); ++Distance)
				{
					if (Detail::SameClass(Rules[i].ParentClass, ParentClassChain[Distance]))
					{
						if (Distance < BestDistance)
						{
							BestDistance = Distance;
							Specific.clear();
						}
						Specific.push_back(i);
						break;
					}
				}
			}

			if (!Specific.empty())
			{
				return Specific;
			}
			if (!Generic.empty())
			{
				return Generic;
			}
		}
		return {};
	}

	/**
	 * Checks a name against the matched rules (alternatives) and builds a suggested name.
	 * Affixes: any alternative may pass, the first one drives the fix. No matched rule = no affix required.
	 * Body: the part between prefix and suffix is checked per BodyOptions, with or without a rule.
	 * KnownPrefixes / KnownSuffixes: affixes of other conventions that may be swapped out when fixing.
	 */
	template <class C>
	TNameCheck<C> CheckName(
		const std::basic_string<C>& Name,
		const std::vector<TRule<C>>& Rules,
		const std::vector<std::size_t>& Matched,
		const std::vector<std::basic_string<C>>& KnownPrefixes,
		const std::vector<std::basic_string<C>>& KnownSuffixes,
		const FBodyOptions& BodyOptions = FBodyOptions())
	{
		std::basic_string<C> Prefix;
		std::basic_string<C> Suffix;
		std::basic_string<C> Fixed = Name;
		if (!Matched.empty())
		{
			std::size_t Chosen = Matched[0];
			bool bAffixesOk = false;
			for (std::size_t Index : Matched)
			{
				if (Name.size() >= Rules[Index].Prefix.size() + Rules[Index].Suffix.size()
					&& Detail::StartsWith(Name, Rules[Index].Prefix) && Detail::EndsWith(Name, Rules[Index].Suffix))
				{
					Chosen = Index;
					bAffixesOk = true;
					break;
				}
			}
			Prefix = Rules[Chosen].Prefix;
			Suffix = Rules[Chosen].Suffix;
			if (!bAffixesOk)
			{
				Fixed = Detail::FixSuffix(Detail::FixPrefix(Name, Prefix, KnownPrefixes), Suffix, KnownSuffixes);
			}
		}

		unsigned Changes = Fixed != Name ? unsigned(NameChange_Affix) : 0u;

		if ((BodyOptions.bPascalCase || BodyOptions.bCleanSeparators) && Fixed.size() > Prefix.size() + Suffix.size())
		{
			const std::basic_string<C> Body = Fixed.substr(Prefix.size(), Fixed.size() - Prefix.size() - Suffix.size());
			FBodyOptions SeparatorsOnly;
			SeparatorsOnly.bCleanSeparators = BodyOptions.bCleanSeparators;
			const std::basic_string<C> Separated = Detail::CleanBody(Body, SeparatorsOnly);
			const std::basic_string<C> Cleaned = Detail::CleanBody(Body, BodyOptions);
			Changes |= Separated != Body ? unsigned(NameChange_Separators) : 0u;
			Changes |= Cleaned != Separated ? unsigned(NameChange_Casing) : 0u;
			Fixed = Prefix + Cleaned + Suffix;
		}

		TNameCheck<C> Result;
		Result.Changes = Changes;
		Result.bCompliant = Fixed == Name;
		Result.Suggested = Fixed;
		return Result;
	}
}
