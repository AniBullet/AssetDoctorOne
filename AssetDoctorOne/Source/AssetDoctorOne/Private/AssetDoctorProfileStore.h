// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "Core/Catalog.h"
#include "Core/LegacySettings.h"
#include "Core/NameSolver.h"
#include "Core/Profile.h"
#include "Core/ProfileReader.h"

class UAssetDoctorOneSettings;

/**
 * Where the profile in force comes from. The profile file in the project's Config folder when there is one; otherwise
 * the project settings, turned into the equivalent profile in memory. The scan only ever sees the profile.
 */
class FAssetDoctorProfileStore
{
public:
	/** What a load found. */
	struct FLoaded
	{
		AssetDoctor::FProfile Profile;
		/** Full path of the profile file when it exists, empty when there is none and the project settings apply. */
		FString File;
		/** The file exists but is not JSON, or not a JSON object: the project settings applied instead. */
		bool bUnreadable = false;
		/** What in the file could not be understood, one text each in the editor's language ("entries[0].params.maxSize: ..."). */
		TArray<FString> Problems;
		/** The same problems with both languages and the place in the file, for the check result. A file that is not JSON has one, without a place. */
		std::vector<AssetDoctor::FProfileProblem> Details;
	};

	/** While one of these lives, scans and loads use this profile file instead of the project's (-Profile=<file>). Not nestable across threads. */
	class FScopedFile
	{
	public:
		explicit FScopedFile(const FString& File);
		~FScopedFile();
		FScopedFile(const FScopedFile&) = delete;
		FScopedFile& operator=(const FScopedFile&) = delete;

	private:
		FString Previous;
	};

	/** A path given by the user as a full path: relative paths are taken from the project folder, like the baseline's. Empty stays empty. */
	static FString ResolveFile(const FString& Path);

	/** Reads one profile file on its own: no project settings mixed in. A missing file or one that is not JSON is bUnreadable with the reason in Problems. */
	static FLoaded LoadFile(const FString& File);

	/** The file scans run on: the one a FScopedFile names, otherwise the project's (which may not exist). */
	static FString GetActiveFile();

	/** The standards catalog (docs/AGENT_USAGE.md) as JSON text, built from the standard descriptions. */
	static FString StandardsJson();

	/** The check result of a loaded file as JSON (Core/Catalog.h ProfileCheckToNode). */
	static AssetDoctor::FJsonNode CheckNode(const FLoaded& Loaded);
	static bool IsClean(const FLoaded& Loaded);

	/** Config/AssetDoctorOne/Profile.json of the project. The file may not exist. */
	static FString GetProfilePath();

	/** The profile every scan runs against, with what is known about where it came from. */
	static FLoaded LoadWithInfo();

	/** The profile every scan runs against. */
	static AssetDoctor::FProfile Load();

	/**
	 * Reads the text of a profile file into Out.Profile and Out.Problems. Text that is not JSON sets Out.bUnreadable
	 * and adds the parse error to Out.Problems; Out.Profile is then left as it was.
	 */
	static void ParseText(const FString& Text, FLoaded& Out);

	/** The old project settings as plain values. The only place that reads them. */
	static AssetDoctor::FLegacySettings ReadSettings(const UAssetDoctorOneSettings& Settings);

	/** The naming table the Naming plan stands for: the project's own table, or the built-in one. */
	static std::vector<AssetDoctor::TRule<TCHAR>> GetNameRules(const AssetDoctor::FStandardPlan& Naming);

private:
	/** The file a FScopedFile asked for; empty = the project's. */
	static FString OverrideFile;
};
