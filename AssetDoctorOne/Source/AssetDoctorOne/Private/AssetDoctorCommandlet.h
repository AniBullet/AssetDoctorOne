// Copyright Bullet.S. MIT License.

#pragma once

#include "Commandlets/Commandlet.h"
#include "AssetDoctorCommandlet.generated.h"

/**
 * Checks assets from the command line, for CI and AI agents:
 *   UnrealEditor-Cmd.exe Project.uproject -run=AssetDoctor /Game/Env -Deep -Json=C:/out/report.json -Html -FailOn=warning
 * Exit code 1 when an issue of the FailOn severity (default: error) or worse is found. Details: docs/AGENT_USAGE.md
 * Also: -ListStandards (the standards catalog as JSON), -ValidateProfile[=file] (check a profile file), -Profile=file (scan with another profile file).
 */
UCLASS()
class UAssetDoctorCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UAssetDoctorCommandlet();

	virtual int32 Main(const FString& Params) override;
};
