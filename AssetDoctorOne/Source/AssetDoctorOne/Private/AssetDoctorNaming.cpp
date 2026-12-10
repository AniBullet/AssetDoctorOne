// Copyright Bullet.S. MIT License.

#include "AssetDoctorNaming.h"

#include "AssetDoctorOneSettings.h"
#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "AssetToolsModule.h"
#include "Engine/Blueprint.h"
#include "IAssetTools.h"
#include "Misc/PackageName.h"
#include "Misc/ScopedSlowTask.h"
#include "NameSolver.h"

#define LOCTEXT_NAMESPACE "AssetDoctorNaming"

namespace
{
	using FCoreString = std::basic_string<TCHAR>;
	using FCoreRule = AssetDoctor::TRule<TCHAR>;
	using FClassChain = std::vector<FCoreString>;

	FCoreString ToCore(const FString& In)
	{
		return FCoreString(*In, In.Len());
	}

	void AddAffix(std::vector<FCoreString>& Affixes, const FString& Affix)
	{
		if (!Affix.IsEmpty())
		{
			Affixes.push_back(ToCore(Affix));
		}
	}

	/** Class first, then ancestors. Uses the Asset Registry so unloaded Blueprint classes resolve too. */
	using FChainRef = TSharedRef<const FClassChain>;

	FChainRef GetClassChain(IAssetRegistry& AssetRegistry, const FTopLevelAssetPath& ClassPath, TMap<FTopLevelAssetPath, FChainRef>& Cache)
	{
		if (const FChainRef* Cached = Cache.Find(ClassPath))
		{
			return *Cached;
		}

		FClassChain Chain;
		if (!ClassPath.IsNull())
		{
			Chain.push_back(ToCore(ClassPath.ToString()));

			TArray<FTopLevelAssetPath> Ancestors;
			AssetRegistry.GetAncestorClassNames(ClassPath, Ancestors);
			for (const FTopLevelAssetPath& Ancestor : Ancestors)
			{
				Chain.push_back(ToCore(Ancestor.ToString()));
			}

			if (Ancestors.Num() == 0)
			{
				if (const UClass* Class = FindObject<UClass>(nullptr, *ClassPath.ToString()))
				{
					for (Class = Class->GetSuperClass(); Class; Class = Class->GetSuperClass())
					{
						Chain.push_back(ToCore(Class->GetPathName()));
					}
				}
			}
		}
		return Cache.Add(ClassPath, MakeShared<const FClassChain>(MoveTemp(Chain)));
	}

	bool IsInFolder(const FString& PackagePath, const FString& Folder)
	{
		return PackagePath.Equals(Folder, ESearchCase::IgnoreCase) || PackagePath.StartsWith(Folder + TEXT("/"), ESearchCase::IgnoreCase);
	}
}

void FAssetDoctorNaming::GatherAssets(const TArray<FString>& PackagePaths, TArray<FAssetData>& OutAssets)
{
	if (PackagePaths.Num() == 0)
	{
		return;
	}

	FARFilter Filter;
	Filter.bRecursivePaths = true;
	for (const FString& Path : PackagePaths)
	{
		Filter.PackagePaths.Add(FName(*Path));
	}

	TArray<FAssetData> Found;
	FAssetRegistryModule::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get().GetAssets(Filter, Found);

	TArray<FString> Excluded;
	for (const FDirectoryPath& Folder : GetDefault<UAssetDoctorOneSettings>()->ExcludedFolders)
	{
		FString Path = Folder.Path;
		while (Path.RemoveFromEnd(TEXT("/"))) {}
		if (!Path.IsEmpty())
		{
			Excluded.Add(MoveTemp(Path));
		}
	}

	for (FAssetData& Asset : Found)
	{
		// IsUAsset is false for external actors/objects and for secondary objects inside a package.
		if (!Asset.IsUAsset() || Asset.IsRedirector())
		{
			continue;
		}
		const FString PackagePath = Asset.PackagePath.ToString();
		if (Excluded.ContainsByPredicate([&PackagePath](const FString& Folder) { return IsInFolder(PackagePath, Folder); }))
		{
			continue;
		}
		OutAssets.Add(MoveTemp(Asset));
	}
}

void FAssetDoctorNaming::CheckAssets(const TArray<FAssetData>& Assets, TArray<FAssetDoctorNameIssue>& OutIssues)
{
	const UAssetDoctorOneSettings* Settings = GetDefault<UAssetDoctorOneSettings>();
	IAssetRegistry& AssetRegistry = FAssetRegistryModule::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();

	std::vector<FCoreRule> Rules;
	std::vector<FCoreString> KnownPrefixes;
	std::vector<FCoreString> KnownSuffixes;
	for (const FAssetDoctorNamingRule& Rule : Settings->NamingRules)
	{
		if (Rule.AssetClass.IsNull())
		{
			continue;
		}
		Rules.push_back({ ToCore(Rule.AssetClass.ToString()), ToCore(Rule.ParentClass.ToString()), ToCore(Rule.Prefix), ToCore(Rule.Suffix) });
		AddAffix(KnownPrefixes, Rule.Prefix);
		AddAffix(KnownSuffixes, Rule.Suffix);
	}
	for (const FString& Prefix : Settings->LegacyPrefixes)
	{
		AddAffix(KnownPrefixes, Prefix);
	}

	AssetDoctor::FBodyOptions BodyOptions;
	BodyOptions.bPascalCase = Settings->bEnforcePascalCase;
	BodyOptions.bCleanSeparators = Settings->bCleanSeparators;

	TMap<FTopLevelAssetPath, FChainRef> ChainCache;
	TSet<FString> TakenTargets;
	const FChainRef NoParent = MakeShared<const FClassChain>();

	for (const FAssetData& Asset : Assets)
	{
		const FChainRef AssetChain = GetClassChain(AssetRegistry, Asset.AssetClassPath, ChainCache);

		// Blueprint-like assets carry their parent class as a registry tag.
		FChainRef ParentChain = NoParent;
		FString ParentExportPath;
		if (Asset.GetTagValue(FBlueprintTags::ParentClassPath, ParentExportPath) && !ParentExportPath.IsEmpty())
		{
			const FString ParentPath = FPackageName::ExportTextPathToObjectPath(ParentExportPath);
			ParentChain = GetClassChain(AssetRegistry, FTopLevelAssetPath(FStringView(ParentPath)), ChainCache);
		}

		const FString Name = Asset.AssetName.ToString();
		const AssetDoctor::TNameCheck<TCHAR> Check = AssetDoctor::CheckName<TCHAR>(
			ToCore(Name), Rules, AssetDoctor::MatchRules<TCHAR>(*AssetChain, *ParentChain, Rules), KnownPrefixes, KnownSuffixes, BodyOptions);
		if (Check.bCompliant)
		{
			continue;
		}

		FAssetDoctorNameIssue Issue;
		Issue.Asset = Asset;
		Issue.SuggestedName = FString(Check.Suggested.c_str());

		const FString Folder = Asset.PackagePath.ToString();
		const FString TargetPackage = Folder / Issue.SuggestedName;
		// A change of letter case only (sm_Rock -> SM_Rock) finds the asset itself, which is not a conflict.
		const bool bCaseOnly = Issue.SuggestedName.Equals(Name, ESearchCase::IgnoreCase);
		const bool bExists = !bCaseOnly && AssetRegistry.GetAssetByObjectPath(FSoftObjectPath(TargetPackage + TEXT(".") + Issue.SuggestedName)).IsValid();

		bool bTakenInBatch = false;
		TakenTargets.Add(TargetPackage, &bTakenInBatch);
		Issue.bConflict = bExists || bTakenInBatch;

		OutIssues.Add(MoveTemp(Issue));
	}
}

int32 FAssetDoctorNaming::FixIssues(const TArray<FAssetDoctorNameIssue>& Issues)
{
	TArray<FAssetRenameData> Renames;
	{
		FScopedSlowTask SlowTask(Issues.Num(), LOCTEXT("LoadingAssets", "Loading assets to rename..."));
		SlowTask.MakeDialog();
		for (const FAssetDoctorNameIssue& Issue : Issues)
		{
			SlowTask.EnterProgressFrame();
			if (Issue.bConflict)
			{
				continue;
			}
			if (UObject* Object = Issue.Asset.GetAsset())
			{
				Renames.Emplace(Object, Issue.Asset.PackagePath.ToString(), Issue.SuggestedName);
			}
		}
	}

	if (Renames.Num() > 0)
	{
		// One batch: the editor handles source control checkout, redirectors and reference fix-up, and reports failures itself.
		FAssetToolsModule::GetModule().Get().RenameAssets(Renames);
	}
	return Renames.Num();
}

#undef LOCTEXT_NAMESPACE
