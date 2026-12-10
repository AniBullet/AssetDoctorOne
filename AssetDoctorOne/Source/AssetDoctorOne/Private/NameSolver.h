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

	template <class C>
	struct TNameCheck
	{
		bool bCompliant = true;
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
	 * Checks a name against the matched rules (alternatives) and builds a suggested name from the first one.
	 * KnownPrefixes / KnownSuffixes: affixes of other conventions that may be swapped out when fixing.
	 */
	template <class C>
	TNameCheck<C> CheckName(
		const std::basic_string<C>& Name,
		const std::vector<TRule<C>>& Rules,
		const std::vector<std::size_t>& Matched,
		const std::vector<std::basic_string<C>>& KnownPrefixes,
		const std::vector<std::basic_string<C>>& KnownSuffixes)
	{
		TNameCheck<C> Result;
		Result.Suggested = Name;
		if (Matched.empty())
		{
			return Result;
		}
		for (std::size_t Index : Matched)
		{
			if (Detail::StartsWith(Name, Rules[Index].Prefix) && Detail::EndsWith(Name, Rules[Index].Suffix))
			{
				return Result;
			}
		}
		const TRule<C>& Preferred = Rules[Matched[0]];
		Result.bCompliant = false;
		Result.Suggested = Detail::FixSuffix(Detail::FixPrefix(Name, Preferred.Prefix, KnownPrefixes), Preferred.Suffix, KnownSuffixes);
		return Result;
	}
}
