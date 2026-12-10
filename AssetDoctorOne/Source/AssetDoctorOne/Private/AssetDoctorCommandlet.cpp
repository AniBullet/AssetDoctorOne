// Copyright Bullet.S. MIT License.

#include "AssetDoctorCommandlet.h"

#include "AssetDoctorScanner.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogAssetDoctor, Log, All);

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

	UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: reading the asset registry..."));
	FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().SearchAllAssets(true);

	UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: checking %s%s"), *Scope, bDeep ? TEXT(" (deep)") : TEXT(""));
	const FAssetDoctorReport Report = FAssetDoctorScanner::ScanFolders(Folders, bDeep);

	TMap<FName, EAssetDoctorSeverity> Severities;
	for (const FAssetDoctorRuleInfo& Rule : FAssetDoctorScanner::GetRules())
	{
		Severities.Add(Rule.Id, Rule.Severity);
	}
	static const TCHAR* SeverityNames[] = { TEXT("error"), TEXT("warning"), TEXT("info") };
	int32 Counts[3] = { 0, 0, 0 };
	for (const FAssetDoctorIssue& Issue : Report.Issues)
	{
		const int32 Severity = int32(Severities.FindRef(Issue.RuleId));
		++Counts[Severity];
		const FString Target = Issue.IsFolderIssue() ? Issue.FolderPath : Issue.Asset.PackageName.ToString();
		const FString Extra = Issue.CanAutoFix() ? TEXT("-> ") + Issue.SuggestedName : Issue.Detail.ToString();
		UE_LOG(LogAssetDoctor, Display, TEXT("[%s] %s  %s  %s"), SeverityNames[Severity], *Issue.RuleId.ToString(), *Target, *Extra);
	}
	UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: %d assets checked, %d errors, %d warnings, %d infos."), Report.NumAssets, Counts[0], Counts[1], Counts[2]);

	if (HasSwitch(TEXT("Json")))
	{
		FString JsonPath = Values.FindRef(TEXT("Json"));
		if (JsonPath.IsEmpty())
		{
			JsonPath = FPaths::ProjectSavedDir() / TEXT("AssetDoctorOne") / TEXT("Report.json");
		}
		JsonPath = FPaths::ConvertRelativePathToFull(JsonPath);
		if (FFileHelper::SaveStringToFile(FAssetDoctorScanner::ToJson(Report, Scope), *JsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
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
		UE_LOG(LogAssetDoctor, Display, TEXT("Asset Doctor: HTML report: %s"), *FAssetDoctorScanner::ExportHtml(Report, Scope));
	}

	const FString FailOn = Values.Contains(TEXT("FailOn")) ? Values[TEXT("FailOn")].ToLower() : FString(TEXT("error"));
	const int32 NumFailing = FailOn == TEXT("none") ? 0
		: FailOn == TEXT("info") ? Counts[0] + Counts[1] + Counts[2]
		: FailOn == TEXT("warning") ? Counts[0] + Counts[1]
		: Counts[0];
	return NumFailing > 0 ? 1 : 0;
}
