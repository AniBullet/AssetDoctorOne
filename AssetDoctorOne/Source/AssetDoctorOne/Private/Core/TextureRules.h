// Copyright Bullet.S. MIT License.
//
// Pure C++ texture size rules. No Unreal headers: compiled by the host tests and by the editor module.

#pragma once

#include <string>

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
}
