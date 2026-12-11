// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "Core/LegacySettings.h"
#include "Core/NameSolver.h"
#include "Core/Profile.h"

class UAssetDoctorOneSettings;

/**
 * Where the profile in force comes from. Today that is the project settings, turned into the equivalent profile in
 * memory; the scan only ever sees the profile. The profile file in Config reads and writes through here too (later).
 */
class FAssetDoctorProfileStore
{
public:
	/** The profile every scan runs against. */
	static AssetDoctor::FProfile Load();

	/** The old project settings as plain values. The only place that reads them. */
	static AssetDoctor::FLegacySettings ReadSettings(const UAssetDoctorOneSettings& Settings);

	/** The naming table the Naming plan stands for: the project's own table, or the built-in one. */
	static std::vector<AssetDoctor::TRule<TCHAR>> GetNameRules(const AssetDoctor::FStandardPlan& Naming);
};
