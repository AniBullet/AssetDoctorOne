// Copyright Bullet.S. MIT License.

#pragma once

#include "CoreMinimal.h"
#include "Core/Catalog.h"
#include "Core/NameSolver.h"
#include "Core/Profile.h"
#include "Core/ProfileReader.h"

/**
 * Where the profile in force comes from. The profile file in the project's Config folder when there is one; otherwise
 * the old project settings file (Config/DefaultAssetDoctorOne.ini) read as a profile in memory until it is migrated;
 * otherwise the built-in default. The scan only ever sees the profile.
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
		/** The file exists but is not JSON, or not a JSON object: it was not used. */
		bool bUnreadable = false;
		/** What in the file could not be understood, one text each in the editor's language ("entries[0].params.maxSize: ..."). */
		TArray<FString> Problems;
		/** The same problems with both languages and the place in the file, for the check result. A file that is not JSON has one, without a place. */
		std::vector<AssetDoctor::FProfileProblem> Details;
		/** Full path of the old project settings file when the profile is made from it (no profile file, an ini that differs from the defaults). Empty otherwise. */
		FString LegacyIni;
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

	/** What became of a change to the profile file. */
	struct FWriteResult
	{
		/** The change is in the file. False: it holds for this editor session only (see Notice). */
		bool bSaved = false;
		/** The file did not exist before this change. */
		bool bCreated = false;
		/** Full path of the profile file. */
		FString File;
		/** What the user must be told, in the editor's language; empty when there is nothing to say. */
		FText Notice;
	};

	// "Ignore" in the results. The first write of a project without a profile file writes the whole profile in force
	// (every standard's entry, the excluded folders) plus the change, so what the file says is what is checked.
	// Later writes add one line to the file as it is: what the plugin does not know stays. Before writing, a file under
	// source control is checked out, and a new file is marked for add. A change that cannot be written holds for this editor
	// session only, and the result says so.

	/** Stops reporting one finding. Key: "RuleId|/Game/Env/Rock" (FAssetDoctorScanner::MakeIgnoreKey). */
	static FWriteResult IgnoreIssue(const FString& Key);

	/** Stops checking one asset. PackageName: "/Game/Env/Rock". */
	static FWriteResult IgnoreAsset(const FString& PackageName);

	/** Stops checking everything in one folder. Folder: "/Game/ThirdParty". */
	static FWriteResult ExcludeFolder(const FString& Folder);

	/** Back to the built-in profile: the profile file is deleted (marked for delete under source control) and the session's own changes are dropped. */
	static FWriteResult RestoreDefault();

	/**
	 * Writes a whole profile: the rules page's save. A project without a profile file gets a new one with this content; with one, the
	 * entries, excluded folders and ignore lists in it are replaced and every member the plugin does not know stays. Before writing,
	 * a file under source control is checked out and a new file is marked for add. Nothing is held back for the session: when this
	 * cannot write (read-only, not valid JSON), bSaved is false and Notice says why, and the caller shows what is really in force.
	 */
	static FWriteResult SaveProfile(const AssetDoctor::FProfile& Profile);

	/** The table of the built-in naming scheme: where a custom scheme starts from. */
	static const std::vector<AssetDoctor::FNameRow>& BuiltInNameRows();

	// Migration of the old project settings file. A project that has Config/DefaultAssetDoctorOne.ini and no profile file gets
	// the profile written from it once, and is told once. The old file stays until the user deletes it; nothing reads it after that.

	/** Config/DefaultAssetDoctorOne.ini of the project. The file may not exist. */
	static FString GetLegacyIniPath();

	/** What a migration did. */
	struct FMigrationResult
	{
		/** The profile file was written from the old settings just now. */
		bool bMigrated = false;
		/** There was something to migrate and it could not be written: the old values keep applying. */
		bool bFailed = false;
		/** The old settings file, when there is something to migrate or something was migrated. */
		FString LegacyFile;
		FString ProfileFile;
		/** What the user must be told, in the editor's language; empty when nothing happened. */
		FText Notice;
	};

	/**
	 * Writes the profile file from the old project settings when there is no profile file and the old values differ from the defaults.
	 * Writes (and checks out or adds) the file, and moves the two personal preferences in the old file to this user's editor settings.
	 * Does nothing when the profile file exists, when there is no old file, or when it only holds the defaults.
	 */
	static FMigrationResult MigrateLegacySettings();

	/** Deletes the old project settings file (marked for delete under source control). */
	static FWriteResult DeleteLegacySettings();

	/** The naming table the Naming plan stands for: the project's own table, or the built-in one. */
	static std::vector<AssetDoctor::TRule<TCHAR>> GetNameRules(const AssetDoctor::FStandardPlan& Naming);

private:
	/** The file a FScopedFile asked for; empty = the project's. */
	static FString OverrideFile;
};
