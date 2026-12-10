// Copyright Bullet.S. MIT License.
//
// Pure C++ texture size rules. No Unreal headers: compiled by the host tests and by the editor module.

#pragma once

#include <string>
#include <vector>

namespace AssetDoctor
{
	/** Parses the Asset Registry "Dimensions" tag: "1024x512", also "1024x512x6" for arrays and volumes. */
	template <class C>
	bool ParseDimensions(const std::basic_string<C>& Text, long& OutWidth, long& OutHeight)
	{
		long Values[2] = { 0, 0 };
		int Count = 0;
		bool bInNumber = false;
		for (C Ch : Text)
		{
			if (Ch >= C('0') && Ch <= C('9'))
			{
				if (Count < 2)
				{
					if (Values[Count] > 100000000)
					{
						return false;
					}
					Values[Count] = Values[Count] * 10 + long(Ch - C('0'));
				}
				bInNumber = true;
			}
			else if ((Ch == C('x') || Ch == C('X')) && bInNumber)
			{
				++Count;
				bInNumber = false;
			}
			else
			{
				return false;
			}
		}
		if (bInNumber)
		{
			++Count;
		}
		OutWidth = Values[0];
		OutHeight = Values[1];
		return Count >= 2 && OutWidth > 0 && OutHeight > 0;
	}

	inline bool IsPowerOfTwo(long Value)
	{
		return Value > 0 && (Value & (Value - 1)) == 0;
	}

	/**
	 * The name without a trailing variant token: "T_Rock_N_01" -> "T_Rock_N", "T_Rock_N_4K" -> "T_Rock_N".
	 * A variant is "_" followed by digits, optionally with a k / K behind them. Names without one come back unchanged.
	 */
	template <class C>
	std::basic_string<C> StripVariant(const std::basic_string<C>& Name)
	{
		std::size_t End = Name.size();
		if (End > 0 && (Name[End - 1] == C('k') || Name[End - 1] == C('K')))
		{
			--End;
		}
		std::size_t Digits = End;
		while (Digits > 0 && Name[Digits - 1] >= C('0') && Name[Digits - 1] <= C('9'))
		{
			--Digits;
		}
		if (Digits == End || Digits < 2 || Name[Digits - 1] != C('_'))
		{
			return Name;
		}
		return Name.substr(0, Digits - 1);
	}

	/**
	 * True when the name ends with one of the suffixes, in any letter case: "T_Rock_n" ends with "_N".
	 * A variant number after the suffix does not hide it: "T_Rock_N_01" and "T_Rock_N_4K" also end with "_N".
	 */
	template <class C>
	bool EndsWithAny(const std::basic_string<C>& Name, const std::vector<std::basic_string<C>>& Suffixes)
	{
		auto Lower = [](C Ch) { return Ch >= C('A') && Ch <= C('Z') ? C(Ch - C('A') + C('a')) : Ch; };
		auto Ends = [&Lower, &Suffixes](const std::basic_string<C>& Text)
		{
			for (const std::basic_string<C>& Suffix : Suffixes)
			{
				if (Suffix.empty() || Text.size() <= Suffix.size())
				{
					continue;
				}
				bool bMatch = true;
				for (std::size_t Index = 0; Index < Suffix.size() && bMatch; ++Index)
				{
					bMatch = Lower(Text[Text.size() - Suffix.size() + Index]) == Lower(Suffix[Index]);
				}
				if (bMatch)
				{
					return true;
				}
			}
			return false;
		};
		if (Ends(Name))
		{
			return true;
		}
		const std::basic_string<C> Base = StripVariant(Name);
		return Base.size() != Name.size() && Ends(Base);
	}

	/**
	 * True when the name ends with one of the suffixes (case-sensitive) and has something before it.
	 * A variant number after the suffix is fine: "T_Rock_D_01". An empty list allows everything.
	 */
	template <class C>
	bool HasAllowedSuffix(const std::basic_string<C>& Name, const std::vector<std::basic_string<C>>& Suffixes)
	{
		if (Suffixes.empty())
		{
			return true;
		}
		auto Ends = [&Suffixes](const std::basic_string<C>& Text)
		{
			for (const std::basic_string<C>& Suffix : Suffixes)
			{
				if (!Suffix.empty() && Text.size() > Suffix.size() && Text.compare(Text.size() - Suffix.size(), Suffix.size(), Suffix) == 0)
				{
					return true;
				}
			}
			return false;
		};
		return Ends(Name) || Ends(StripVariant(Name));
	}
}
