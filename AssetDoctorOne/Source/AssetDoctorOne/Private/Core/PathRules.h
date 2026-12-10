// Copyright Bullet.S. MIT License.
//
// Pure C++ folder and location rules. No Unreal headers: compiled by the host tests and by the editor module.

#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace AssetDoctor
{
	enum class EFolderIssue
	{
		IllegalCharacters, // anything outside A-Z a-z 0-9 _
		NotPascalCase,     // starts with a lowercase letter
		DisallowedName,    // on the project's list of banned folder names
	};

	enum class ELocationIssue
	{
		PathTooLong,       // "/Game/Folder/Asset" longer than the limit
		TopLevelAsset,     // sits directly in the content root
		MapOutsideMaps,    // a level that is not under the maps folder
	};

	struct FPathOptions
	{
		bool bFolderCharacters = true;
		bool bFolderPascalCase = true;
		bool bNoTopLevelAssets = true;
		bool bMapsInMapsFolder = true;
		std::size_t MaxPathLength = 140; // 0 = no limit
	};

	template <class C>
	struct TFolder
	{
		std::basic_string<C> Name; // "Rocks"
		std::basic_string<C> Path; // "/Game/Env/Rocks"
	};

	namespace PathDetail
	{
		template <class C> C ToLower(C Ch) { return Ch >= C('A') && Ch <= C('Z') ? C(Ch - C('A') + C('a')) : Ch; }

		template <class C>
		bool EqualsIgnoreCase(const std::basic_string<C>& A, const std::basic_string<C>& B)
		{
			if (A.size() != B.size())
			{
				return false;
			}
			for (std::size_t i = 0; i < A.size(); ++i)
			{
				if (ToLower(A[i]) != ToLower(B[i]))
				{
					return false;
				}
			}
			return true;
		}
	}

	/**
	 * Folders of a package path below the mount root: "/Game/Env/Rocks" -> Env, Rocks.
	 * The root itself ("Game", a plugin name) is not the project's to rename, so it is left out.
	 */
	template <class C>
	std::vector<TFolder<C>> SplitFolders(const std::basic_string<C>& PackagePath)
	{
		std::vector<TFolder<C>> Folders;
		std::size_t Start = 0;
		int Index = 0;
		while (Start < PackagePath.size())
		{
			if (PackagePath[Start] == C('/'))
			{
				++Start;
				continue;
			}
			std::size_t End = PackagePath.find(C('/'), Start);
			if (End == std::basic_string<C>::npos)
			{
				End = PackagePath.size();
			}
			if (Index++ > 0)
			{
				Folders.push_back({ PackagePath.substr(Start, End - Start), PackagePath.substr(0, End) });
			}
			Start = End;
		}
		return Folders;
	}

	template <class C>
	std::vector<EFolderIssue> CheckFolderName(const std::basic_string<C>& Name, const FPathOptions& Options, const std::vector<std::basic_string<C>>& DisallowedNames)
	{
		std::vector<EFolderIssue> Issues;
		bool bIllegal = false;
		for (C Ch : Name)
		{
			const bool bOk = (Ch >= C('A') && Ch <= C('Z')) || (Ch >= C('a') && Ch <= C('z')) || (Ch >= C('0') && Ch <= C('9')) || Ch == C('_');
			bIllegal = bIllegal || !bOk;
		}
		if (Options.bFolderCharacters && bIllegal)
		{
			Issues.push_back(EFolderIssue::IllegalCharacters);
		}
		if (Options.bFolderPascalCase && !Name.empty() && Name[0] >= C('a') && Name[0] <= C('z'))
		{
			Issues.push_back(EFolderIssue::NotPascalCase);
		}
		for (const std::basic_string<C>& Disallowed : DisallowedNames)
		{
			if (PathDetail::EqualsIgnoreCase(Name, Disallowed))
			{
				Issues.push_back(EFolderIssue::DisallowedName);
				break;
			}
		}
		return Issues;
	}

	/** Checks where one asset sits. MapsFolder empty = any folder is fine for levels. */
	template <class C>
	std::vector<ELocationIssue> CheckLocation(
		const std::basic_string<C>& PackagePath,
		const std::basic_string<C>& AssetName,
		bool bIsMap,
		const FPathOptions& Options,
		const std::basic_string<C>& MapsFolder)
	{
		std::vector<ELocationIssue> Issues;
		const std::vector<TFolder<C>> Folders = SplitFolders(PackagePath);

		if (Options.MaxPathLength > 0 && PackagePath.size() + 1 + AssetName.size() > Options.MaxPathLength)
		{
			Issues.push_back(ELocationIssue::PathTooLong);
		}
		// Levels are judged by the maps rule instead, so a top-level map is reported once.
		if (Options.bNoTopLevelAssets && Folders.empty() && !(bIsMap && Options.bMapsInMapsFolder && !MapsFolder.empty()))
		{
			Issues.push_back(ELocationIssue::TopLevelAsset);
		}
		if (Options.bMapsInMapsFolder && bIsMap && !MapsFolder.empty())
		{
			bool bInMaps = false;
			for (const TFolder<C>& Folder : Folders)
			{
				bInMaps = bInMaps || PathDetail::EqualsIgnoreCase(Folder.Name, MapsFolder);
			}
			if (!bInMaps)
			{
				Issues.push_back(ELocationIssue::MapOutsideMaps);
			}
		}
		return Issues;
	}
}
