// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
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
	};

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
};
