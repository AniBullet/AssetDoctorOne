// Copyright Bullet.S. MIT License.

#include "AssetDoctorPlanner.h"

#include "AssetDoctorProfileStore.h"
#include "AssetDoctorText.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Modules/ModuleManager.h"
#include "UObject/Class.h"

using AssetDoctor::ToUtf8;

FAssetDoctorPlanner::FAssetDoctorPlanner()
	: FAssetDoctorPlanner(FAssetDoctorProfileStore::LoadWithInfo())
{
}

FAssetDoctorPlanner::FAssetDoctorPlanner(AssetDoctor::FProfile Profile)
	: FAssetDoctorPlanner(FAssetDoctorProfileStore::FLoaded{ MoveTemp(Profile), FString(), false, TArray<FString>() })
{
}

FAssetDoctorPlanner::FAssetDoctorPlanner(FAssetDoctorProfileStore::FLoaded InLoaded)
	: Loaded(MoveTemp(InLoaded))
	, Resolver(new AssetDoctor::FResolver(MoveTemp(Loaded.Profile)))
{
}

EAssetDoctorSeverity FAssetDoctorPlanner::SeverityOf(const FAssetDoctorIssue& Issue)
{
	const std::string RuleId = ToUtf8(Issue.RuleId.ToString());
	const std::string StandardId = AssetDoctor::StandardIdOfRule(RuleId);
	const AssetDoctor::FStandardPlan Plan = Issue.IsFolderIssue()
		? Resolver->Resolve(StandardId, ToUtf8(Issue.FolderPath), {})
		: ForAsset(StandardId.c_str(), Issue.Asset);
	AssetDoctor::ERuleLevel Level = Plan.Level(RuleId);
	if (Level == AssetDoctor::ERuleLevel::Off)
	{
		// Not expected for a finding that was made, but a report must never say less than it knows: fall back to the rule's own level.
		for (const AssetDoctor::FRule* Rule : AssetDoctor::RulesInListOrder())
		{
			if (RuleId == Rule->Id)
			{
				Level = AssetDoctor::LevelOf(Rule->Severity);
			}
		}
	}
	return Level == AssetDoctor::ERuleLevel::Error ? EAssetDoctorSeverity::Error
		: Level == AssetDoctor::ERuleLevel::Warning ? EAssetDoctorSeverity::Warning : EAssetDoctorSeverity::Info;
}

void FAssetDoctorPlanner::Apply(FAssetDoctorReport& Report)
{
	for (FAssetDoctorIssue& Issue : Report.Issues)
	{
		Issue.Severity = SeverityOf(Issue);
	}
	Report.ProfileFile = Loaded.File;
	Report.ProfileProblems = Loaded.Problems;
	Report.bProfileUnreadable = Loaded.bUnreadable;
	Report.LegacyIniFile = Loaded.LegacyIni;
}

FAssetDoctorPlanner::FChainRef FAssetDoctorPlanner::GetClassChain(const FTopLevelAssetPath& ClassPath)
{
	if (const FChainRef* Cached = ChainCache.Find(ClassPath))
	{
		return *Cached;
	}

	auto ToCore = [](const FString& In) { return std::basic_string<TCHAR>(*In, In.Len()); };
	FClassChain Chain;
	if (!ClassPath.IsNull())
	{
		Chain.push_back(ToCore(ClassPath.ToString()));

		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
		TArray<FTopLevelAssetPath> Ancestors;
		Registry.GetAncestorClassNames(ClassPath, Ancestors);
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
	return ChainCache.Add(ClassPath, MakeShared<FClassChain>(MoveTemp(Chain)));
}

AssetDoctor::FStandardPlan FAssetDoctorPlanner::ForAsset(const char* StandardId, const FAssetData& Asset)
{
	static const std::vector<std::string> NoClasses;
	const std::vector<std::string>* Classes = &NoClasses;
	if (Resolver->HasTypeSelectors())
	{
		const TSharedRef<const std::vector<std::string>>* Cached = Utf8ChainCache.Find(Asset.AssetClassPath);
		if (!Cached)
		{
			std::vector<std::string> Utf8;
			for (const std::basic_string<TCHAR>& Class : *GetClassChain(Asset.AssetClassPath))
			{
				Utf8.push_back(ToUtf8(FString(Class.c_str())));
			}
			Cached = &Utf8ChainCache.Add(Asset.AssetClassPath, MakeShared<const std::vector<std::string>>(MoveTemp(Utf8)));
		}
		Classes = &**Cached;
	}
	return Resolver->Resolve(StandardId, ToUtf8(Asset.PackagePath.ToString()), *Classes);
}

AssetDoctor::FStandardPlan FAssetDoctorPlanner::ForFolder(const char* StandardId, const FString& FolderPath) const
{
	return Resolver->Resolve(StandardId, ToUtf8(FolderPath), {});
}

bool FAssetDoctorPlanner::IsExcluded(const FString& PackagePath) const
{
	return Resolver->IsExcluded(ToUtf8(PackagePath));
}

bool FAssetDoctorPlanner::IsAssetIgnored(const FName PackageName) const
{
	return Resolver->IsAssetIgnored(ToUtf8(PackageName.ToString()));
}

bool FAssetDoctorPlanner::IsIssueIgnored(const FName RuleId, const FString& PathOrPackage) const
{
	return Resolver->IsIssueIgnored(ToUtf8(RuleId.ToString()), ToUtf8(PathOrPackage));
}
