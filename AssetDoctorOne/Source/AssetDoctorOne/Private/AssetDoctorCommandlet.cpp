// Copyright Bullet.S. MIT License.

#include "AssetDoctorCommandlet.h"

#include "AssetDoctorLog.h"
#include "AssetDoctorPlanner.h"
#include "AssetDoctorProfileStore.h"
#include "AssetDoctorScanner.h"
#include "AssetDoctorText.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	FString BaselineKey(const FString& RuleId, const FString& Target)
	{
		return RuleId + TEXT("|") + Target;
	}

	/** Reads the issues of an earlier JSON report. False when the file is missing or not a report. */
	bool LoadBaseline(const FString& Path, TSet<FString>& OutKnown)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			return false;
		}
		const TArray<TSharedPtr<FJsonValue>>* Issues = nullptr;
		if (!Root->TryGetArrayField(TEXT("issues"), Issues) || !Issues)
		{
			return false;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Issues)
		{
			const TSharedPtr<FJsonObject>* Issue = nullptr;
			FString RuleId;
			FString Target;
			if (Value.IsValid() && Value->TryGetObject(Issue) && Issue && (*Issue)->TryGetStringField(TEXT("rule"), RuleId)
				&& ((*Issue)->TryGetStringField(TEXT("asset"), Target) || (*Issue)->TryGetStringField(TEXT("folder"), Target)))
			{
				OutKnown.Add(BaselineKey(RuleId, Target));
			}
		}
		return true;
	}
}

UAssetDoctorCommandlet::UAssetDoctorCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UAssetDoctorCommandlet::Main(const FString& Params)
{
	TArray<FString> Folders;
	TArray<FString> Switches;
	TMap<FString, FString> Values;
	ParseCommandLine(*Params, Folders, Switches, Values);

	// Only content folders count as scope; other loose tokens on the command line are not ours.
	Folders.RemoveAll([](const FString& Token) { return !Token.StartsWith(TEXT("/")) || Token.EndsWith(TEXT(".uproject")); });
	for (FString& Folder : Folders)
	{
		while (Folder.Len() > 1 && Folder.RemoveFromEnd(TEXT("/"))) {}
	}
	if (Folders.Num() == 0)
	{
		Folders.Add(TEXT("/Game"));
	}
	auto HasSwitch = [&Switches, &Values](const TCHAR* Name) { return Switches.Contains(Name) || Values.Contains(Name); };
	const bool bDeep = HasSwitch(TEXT("Deep"));
	const FString Scope = FString::Join(Folders, TEXT(", "));

	// -Json[=file] says where a JSON result goes; the reports and the two commands below share it.
	auto JsonPathOr = [&Values](const TCHAR* DefaultName)
	{
		FString Path = Values.FindRef(TEXT("Json"));
		if (Path.IsEmpty())
		{
			Path = FPaths::ProjectSavedDir() / TEXT("AssetDoctorOne") / DefaultName;
		}
		return FPaths::ConvertRelativePathToFull(Path);
	};

	// -ListStandards: the standards catalog (rules, parameters, options, defaults, texts in both languages) as JSON. Nothing is scanned.
	if (HasSwitch(TEXT("ListStandards")))
	{
		const FString Path = JsonPathOr(TEXT("Standards.json"));
		if (!FFileHelper::SaveStringToFile(FAssetDoctorProfileStore::StandardsJson(), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			UE_LOG(LogAssetDoctor, Error, TEXT("Asset Doctor: could not write %s"), *Path);
			return 2;
		}
		UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: standards catalog: %s"), *Path);
		return 0;
	}

	// -ValidateProfile[=file]: checks a profile file (the project's when no file is given) and lists every problem in it. Nothing is scanned.
	// Exit code 0 = valid, 1 = the file has problems, 2 = the file is missing or is not JSON.
	if (HasSwitch(TEXT("ValidateProfile")))
	{
		const TOptional<FAssetDoctorProfileStore::FLoaded> Found = FAssetDoctorProfileStore::LoadForCheck(Values.FindRef(TEXT("ValidateProfile")));
		if (!Found.IsSet())
		{
			UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: the project has no profile file (%s); nothing to check."), *FAssetDoctorProfileStore::GetProfilePath());
			return 0;
		}
		const FAssetDoctorProfileStore::FLoaded& Checked = Found.GetValue();
		const FString& File = Checked.File;
		UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: checking profile file %s"), *File);
		for (const FString& Problem : Checked.Problems)
		{
			UE_LOG(LogAssetDoctor, Error, TEXT("Asset Doctor: profile: %s"), *Problem);
		}
		if (HasSwitch(TEXT("Json")))
		{
			const FString Path = JsonPathOr(TEXT("ProfileCheck.json"));
			if (FFileHelper::SaveStringToFile(AssetDoctor::FromUtf8(AssetDoctor::ToJsonText(FAssetDoctorProfileStore::CheckNode(Checked))), *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
			{
				UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: check result: %s"), *Path);
			}
			else
			{
				UE_LOG(LogAssetDoctor, Error, TEXT("Asset Doctor: could not write %s"), *Path);
				return 2;
			}
		}
		if (FAssetDoctorProfileStore::IsClean(Checked))
		{
			UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: the profile file is valid (%d entries)."), int32(Checked.Profile.Entries.size()));
			return 0;
		}
		UE_LOG(LogAssetDoctor, Error, TEXT("Asset Doctor: the profile file has %d problem(s): %s"), Checked.Problems.Num(), *File);
		return Checked.bUnreadable ? 2 : 1;
	}

	// -Profile=<file>: scan with this profile file instead of the project's, to try a new convention before it goes live.
	FString ProfileFile;
	if (HasSwitch(TEXT("Profile")))
	{
		const FString Given = Values.FindRef(TEXT("Profile"));
		if (Given.IsEmpty())
		{
			UE_LOG(LogAssetDoctor, Error, TEXT("Asset Doctor: -Profile needs a file: -Profile=<file>."));
			return 2;
		}
		const FString File = FAssetDoctorProfileStore::ResolveFile(Given);
		if (!IFileManager::Get().FileExists(*File))
		{
			UE_LOG(LogAssetDoctor, Error, TEXT("Asset Doctor: the profile file given with -Profile does not exist: %s"), *File);
			return 2;
		}
		ProfileFile = File;
		UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: using the profile file given with -Profile instead of the project's."));
	}

	// The profile file in force, if there is one: what is wrong in it is said before the scan, so it cannot be missed in a CI log.
	FAssetDoctorProfileStore::FLoaded Profile = ProfileFile.IsEmpty() ? FAssetDoctorProfileStore::LoadWithInfo() : FAssetDoctorProfileStore::LoadFile(ProfileFile);
	if (!Profile.File.IsEmpty())
	{
		UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: profile file %s"), *Profile.File);
		for (const FString& Problem : Profile.Problems)
		{
			UE_LOG(LogAssetDoctor, Warning, TEXT("Asset Doctor: profile: %s"), *Problem);
		}
		if (Profile.bUnreadable)
		{
			UE_LOG(LogAssetDoctor, Error, TEXT("Asset Doctor: the profile file is not valid JSON, so nothing was checked. Fix or delete it: %s"), *Profile.File);
			return 2;
		}
		if (Profile.Problems.Num() > 0)
		{
			UE_LOG(LogAssetDoctor, Warning, TEXT("Asset Doctor: %d problem(s) in the profile file; everything else in it applies."), Profile.Problems.Num());
		}
	}

	if (!Profile.LegacyIni.IsEmpty())
	{
		UE_LOG(LogAssetDoctor, Warning, TEXT("Asset Doctor: the project has no profile file, so the old project settings in %s were used. Open the project in the editor once to turn them into Config/AssetDoctorOne/Profile.json."), *Profile.LegacyIni);
	}

	UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: reading the asset registry..."));
	FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().SearchAllAssets(true);

	UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: checking %s%s"), *Scope, bDeep ? TEXT(" (deep)") : TEXT(""));
	FAssetDoctorPlanner Planner(MoveTemp(Profile));
	const FAssetDoctorReport Report = FAssetDoctorScanner::ScanFolders(Planner, Folders, bDeep);

	// -Baseline=file: issues already in that earlier report are accepted as known, only new ones are listed and counted.
	// -UpdateBaseline rewrites the file from this run. This is how a project with old content starts gating new content.
	FString BaselinePath = Values.FindRef(TEXT("Baseline"));
	const bool bUpdateBaseline = HasSwitch(TEXT("UpdateBaseline"));
	TSet<FString> Known;
	if (!BaselinePath.IsEmpty())
	{
		// Relative paths are taken from the project folder: a baseline is a file that gets committed with the project.
		if (FPaths::IsRelative(BaselinePath))
		{
			BaselinePath = FPaths::ProjectDir() / BaselinePath;
		}
		BaselinePath = FPaths::ConvertRelativePathToFull(BaselinePath);
		if (!bUpdateBaseline && !LoadBaseline(BaselinePath, Known))
		{
			UE_LOG(LogAssetDoctor, Error, TEXT("Asset Doctor: could not read the baseline %s. Create it with -Baseline=<file> -UpdateBaseline."), *BaselinePath);
			return 2;
		}
	}
	else if (bUpdateBaseline)
	{
		UE_LOG(LogAssetDoctor, Error, TEXT("Asset Doctor: -UpdateBaseline needs -Baseline=<file>."));
		return 2;
	}

	static const TCHAR* SeverityNames[] = { TEXT("error"), TEXT("warning"), TEXT("info") };
	int32 Counts[3] = { 0, 0, 0 };
	int32 NumKnown = 0;
	for (const FAssetDoctorIssue& Issue : Report.Issues)
	{
		const int32 Severity = int32(Issue.Severity);
		const FString Target = Issue.IsFolderIssue() ? Issue.FolderPath : Issue.Asset.PackageName.ToString();
		if (Known.Contains(BaselineKey(Issue.RuleId.ToString(), Target)))
		{
			++NumKnown;
			continue;
		}
		++Counts[Severity];
		const FString Extra = Issue.IsRename() ? TEXT("-> ") + Issue.SuggestedName : Issue.Detail.ToString();
		UE_LOG(LogAssetDoctor, Display, TEXT("[%s] %s  %s  %s"), SeverityNames[Severity], *Issue.RuleId.ToString(), *Target, *Extra);
	}
	UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: %d assets checked, %d errors, %d warnings, %d infos."), Report.NumAssets, Counts[0], Counts[1], Counts[2]);
	if (NumKnown > 0)
	{
		UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: %d known issues from the baseline are not listed or counted."), NumKnown);
	}
	if (bUpdateBaseline)
	{
		if (!FFileHelper::SaveStringToFile(FAssetDoctorScanner::ToJson(Report, Scope), *BaselinePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			UE_LOG(LogAssetDoctor, Error, TEXT("Asset Doctor: could not write %s"), *BaselinePath);
			return 2;
		}
		UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: baseline written with %d issues: %s"), Report.Issues.Num(), *BaselinePath);
		return 0;
	}

	// With a baseline, the exported reports hold what the log and the exit code are about: the new issues only.
	FAssetDoctorReport NewOnly = Report;
	if (NumKnown > 0)
	{
		NewOnly.Issues.RemoveAll([&Known](const FAssetDoctorIssue& Issue)
		{
			return Known.Contains(BaselineKey(Issue.RuleId.ToString(), Issue.IsFolderIssue() ? Issue.FolderPath : Issue.Asset.PackageName.ToString()));
		});
		FAssetDoctorScanner::RecountAssetsWithIssues(NewOnly);
	}

	if (HasSwitch(TEXT("Json")))
	{
		FString JsonPath = Values.FindRef(TEXT("Json"));
		if (JsonPath.IsEmpty())
		{
			JsonPath = FPaths::ProjectSavedDir() / TEXT("AssetDoctorOne") / TEXT("Report.json");
		}
		JsonPath = FPaths::ConvertRelativePathToFull(JsonPath);
		if (FFileHelper::SaveStringToFile(FAssetDoctorScanner::ToJson(NewOnly, Scope), *JsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: JSON report: %s"), *JsonPath);
		}
		else
		{
			UE_LOG(LogAssetDoctor, Error, TEXT("Asset Doctor: could not write %s"), *JsonPath);
			return 2;
		}
	}
	if (HasSwitch(TEXT("Html")))
	{
		// -Html=file writes there (relative paths from the project folder); a bare -Html, a new file under Saved/AssetDoctorOne.
		const FString HtmlPath = FAssetDoctorScanner::ExportHtml(NewOnly, Scope, Values.FindRef(TEXT("Html")));
		if (HtmlPath.IsEmpty())
		{
			UE_LOG(LogAssetDoctor, Error, TEXT("Asset Doctor: could not write the HTML report %s"), *Values.FindRef(TEXT("Html")));
			return 2;
		}
		UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: HTML report: %s"), *HtmlPath);
	}

	const FString FailOn = Values.Contains(TEXT("FailOn")) ? Values[TEXT("FailOn")].ToLower() : FString(TEXT("error"));
	const int32 NumFailing = FailOn == TEXT("none") ? 0
		: FailOn == TEXT("info") ? Counts[0] + Counts[1] + Counts[2]
		: FailOn == TEXT("warning") ? Counts[0] + Counts[1]
		: Counts[0];
	return NumFailing > 0 ? 1 : 0;
}
