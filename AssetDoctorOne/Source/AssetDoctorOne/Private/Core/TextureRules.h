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

	/** True when the name ends with one of the suffixes, in any letter case: "T_Rock_n" ends with "_N". */
	template <class C>
	bool EndsWithAny(const std::basic_string<C>& Name, const std::vector<std::basic_string<C>>& Suffixes)
	{
		auto Lower = [](C Ch) { return Ch >= C('A') && Ch <= C('Z') ? C(Ch - C('A') + C('a')) : Ch; };
		for (const std::basic_string<C>& Suffix : Suffixes)
		{
			if (Suffix.empty() || Name.size() <= Suffix.size())
			{
				continue;
			}
			bool bMatch = true;
			for (std::size_t Index = 0; Index < Suffix.size() && bMatch; ++Index)
			{
				bMatch = Lower(Name[Name.size() - Suffix.size() + Index]) == Lower(Suffix[Index]);
			}
			if (bMatch)
			{
				return true;
			}
		}
		return false;
	}

	/** True when the name ends with one of the suffixes (case-sensitive) and has something before it. An empty list allows everything. */
	template <class C>
	bool HasAllowedSuffix(const std::basic_string<C>& Name, const std::vector<std::basic_string<C>>& Suffixes)
	{
		if (Suffixes.empty())
		{
			return true;
		}
		for (const std::basic_string<C>& Suffix : Suffixes)
		{
			if (!Suffix.empty() && Name.size() > Suffix.size() && Name.compare(Name.size() - Suffix.size(), Suffix.size(), Suffix) == 0)
			{
				return true;
			}
		}
		return false;
	}
}
