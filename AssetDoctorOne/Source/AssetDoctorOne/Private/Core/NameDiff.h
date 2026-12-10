// Copyright Bullet.S. MIT License.

#pragma once

#include <string>
#include <vector>

namespace AssetDoctor
{
	/**
	 * Which characters of After are new compared to Before (not part of their longest common subsequence).
	 * "Rock" -> "SM_Rock" marks "SM_"; "T_wing" -> "T_Wing" marks "W". Used to highlight what a rename changes.
	 * Very long inputs are not compared: everything is reported as unchanged.
	 */
	template <class C>
	std::vector<bool> AddedMask(const std::basic_string<C>& Before, const std::basic_string<C>& After)
	{
		const size_t N = Before.size();
		const size_t M = After.size();
		std::vector<bool> Mask(M, false);
		if (N > 512 || M > 512)
		{
			return Mask;
		}

		// L[i][j] = length of the longest common subsequence of Before[i..] and After[j..]
		std::vector<unsigned short> L((N + 1) * (M + 1), 0);
		const auto At = [&L, M](size_t i, size_t j) -> unsigned short& { return L[i * (M + 1) + j]; };
		for (size_t i = N; i-- > 0;)
		{
			for (size_t j = M; j-- > 0;)
			{
				At(i, j) = Before[i] == After[j]
					? static_cast<unsigned short>(At(i + 1, j + 1) + 1)
					: (At(i + 1, j) >= At(i, j + 1) ? At(i + 1, j) : At(i, j + 1));
			}
		}

		size_t i = 0;
		for (size_t j = 0; j < M; ++j)
		{
			while (i < N && Before[i] != After[j] && At(i + 1, j) >= At(i, j + 1))
			{
				++i;
			}
			if (i < N && Before[i] == After[j])
			{
				++i;
			}
			else
			{
				Mask[j] = true;
			}
		}
		return Mask;
	}
}
