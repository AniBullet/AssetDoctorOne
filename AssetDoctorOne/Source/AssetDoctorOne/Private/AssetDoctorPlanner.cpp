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
	: FAssetDoctorPlanner(FAssetDoctorProfileStore::Load())
{
}

FAssetDoctorPlanner::FAssetDoctorPlanner(AssetDoctor::FProfile Profile)
	: Resolver(new AssetDoctor::FResolver(MoveTemp(Profile)))
{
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
