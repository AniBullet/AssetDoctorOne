// Copyright Bullet.S. MIT License.

#include "AssetDoctorScanner.h"

#include "AssetDoctorLog.h"
#include "AssetDoctorPlanner.h"
#include "AssetDoctorProfileStore.h"
#include "AssetDoctorText.h"
#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "AssetToolsModule.h"
#include "Core/NameSolver.h"
#include "Core/PathRules.h"
#include "Core/Standards.h"
#include "Core/TextureRules.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Dom/JsonValue.h"
#include "Engine/Blueprint.h"
#include "Engine/Texture.h"
#include "FileHelpers.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "IAssetTools.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopedSlowTask.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UObject/ObjectRedirector.h"

using AssetDoctor::FromUtf8;
using AssetDoctor::Tr;

namespace
{
	using FCoreString = std::basic_string<TCHAR>;
	using FCoreRule = AssetDoctor::TRule<TCHAR>;

	const FTopLevelAssetPath Texture2DClass(TEXT("/Script/Engine"), TEXT("Texture2D"));
	const FTopLevelAssetPath WorldClass(TEXT("/Script/Engine"), TEXT("World"));
	const FTopLevelAssetPath StaticMeshClass(TEXT("/Script/Engine"), TEXT("StaticMesh"));
	const FTopLevelAssetPath MapBuildDataClass(TEXT("/Script/Engine"), TEXT("MapBuildDataRegistry"));
	const FName DimensionsTag(TEXT("Dimensions"));
	const FName CompressionTag(TEXT("CompressionSettings"));
	const FName SRGBTag(TEXT("SRGB"));
	const FName TextureGroupTag(TEXT("LODGroup"));
	const FName MaxTextureSizeTag(TEXT("MaxTextureSize"));
	const FName TrianglesTag(TEXT("Triangles"));
	const FName LODsTag(TEXT("LODs"));
	const FName NaniteTag(TEXT("NaniteEnabled"));
	const TCHAR* NormalMapCompression = TEXT("TC_Normalmap");

	FCoreString ToCore(const FString& In)
	{
		return FCoreString(*In, In.Len());
	}

	FString FromCore(const FCoreString& In)
	{
		return FString(In.c_str());
	}

	void AddAffix(std::vector<FCoreString>& Affixes, const FString& Affix)
	{
		if (!Affix.IsEmpty())
		{
			Affixes.push_back(ToCore(Affix));
		}
	}

	IAssetRegistry& GetRegistry()
	{
		return FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
	}

	bool IsInFolder(const FString& PackagePath, const FString& Folder)
	{
		return PackagePath.Equals(Folder, ESearchCase::IgnoreCase) || PackagePath.StartsWith(Folder + TEXT("/"), ESearchCase::IgnoreCase);
	}

	bool IsSkipped(const FAssetData& Asset, const FAssetDoctorPlanner& Planner)
	{
		// IsUAsset is false for external actors/objects and for secondary objects inside a package.
		if (!Asset.IsUAsset() || Asset.IsRedirector() || Planner.IsAssetIgnored(Asset.PackageName))
		{
			return true;
		}
		return Planner.IsExcluded(Asset.PackagePath.ToString());
	}

	/** Drops the findings the profile lists as ignored, then recounts the assets with issues. */
	void DropIgnoredIssues(FAssetDoctorReport& Report, const FAssetDoctorPlanner& Planner)
	{
		if (Planner.GetResolver().GetProfile().IgnoredIssues.empty())
		{
			return;
		}
		Report.Issues.RemoveAll([&Planner](const FAssetDoctorIssue& Issue)
		{
			return Planner.IsIssueIgnored(Issue.RuleId, Issue.IsFolderIssue() ? Issue.FolderPath : Issue.Asset.PackageName.ToString());
		});
		FAssetDoctorScanner::RecountAssetsWithIssues(Report);
	}

	/** The naming rules and body options of one Naming entry. */
	struct FNamingSetup
	{
		std::vector<FCoreRule> Rules;
		std::vector<FCoreString> KnownPrefixes;
		std::vector<FCoreString> KnownSuffixes;
		AssetDoctor::FBodyOptions Body;
		bool bAffix = false;
		/** Class / parent class combination -> the rules that apply. */
		TMap<FString, TSharedRef<std::vector<std::size_t>>> MatchCache;
	};

	FNamingSetup MakeNamingSetup(const AssetDoctor::FStandardPlan& Naming)
	{
		FNamingSetup Setup;
		for (FCoreRule& Rule : FAssetDoctorProfileStore::GetNameRules(Naming))
		{
			if (Rule.AssetClass.empty())
			{
				continue;
			}
			AddAffix(Setup.KnownPrefixes, FString(Rule.Prefix.c_str()));
			AddAffix(Setup.KnownSuffixes, FString(Rule.Suffix.c_str()));
			Setup.Rules.push_back(std::move(Rule));
		}
		for (const std::string& Prefix : Naming.List("legacyPrefixes"))
		{
			AddAffix(Setup.KnownPrefixes, FromUtf8(Prefix));
		}
		Setup.Body.bPascalCase = Naming.IsOn("Naming.Casing");
		Setup.Body.bCleanSeparators = Naming.IsOn("Naming.Separators");
		Setup.bAffix = Naming.IsOn("Naming.Affix");
		return Setup;
	}

	/** The suffix lists of one Texture entry. */
	struct FTextureSetup
	{
		std::vector<FCoreString> UsageSuffixes;
		FString UsageSuffixText;
		std::vector<FCoreString> NormalSuffixes;
		std::vector<FCoreString> LinearSuffixes;
	};

	FTextureSetup MakeTextureSetup(const AssetDoctor::FStandardPlan& Texture)
	{
		FTextureSetup Setup;
		for (const std::string& Suffix : Texture.List("suffixes"))
		{
			AddAffix(Setup.UsageSuffixes, FromUtf8(Suffix));
			Setup.UsageSuffixText += (Setup.UsageSuffixText.IsEmpty() ? TEXT("") : TEXT(" ")) + FromUtf8(Suffix);
		}
		for (const std::string& Suffix : Texture.List("normalSuffixes"))
		{
			AddAffix(Setup.NormalSuffixes, FromUtf8(Suffix));
		}
		for (const std::string& Suffix : Texture.List("linearSuffixes"))
		{
			AddAffix(Setup.LinearSuffixes, FromUtf8(Suffix));
		}
		return Setup;
	}

	FName FolderRuleId(AssetDoctor::EFolderIssue Issue)
	{
		switch (Issue)
		{
		case AssetDoctor::EFolderIssue::IllegalCharacters: return AssetDoctorRules::FolderCharacters;
		case AssetDoctor::EFolderIssue::NotPascalCase: return AssetDoctorRules::FolderCasing;
		default: return AssetDoctorRules::FolderDisallowed;
		}
	}

	void FindRedirectors(const TArray<FString>& Folders, TArray<FAssetData>& OutRedirectors)
	{
		if (Folders.Num() == 0)
		{
			return;
		}
		FARFilter Filter;
		Filter.bRecursivePaths = true;
		Filter.ClassPaths.Add(UObjectRedirector::StaticClass()->GetClassPathName());
		for (const FString& Folder : Folders)
		{
			Filter.PackagePaths.Add(FName(*Folder));
		}
		GetRegistry().GetAssets(Filter, OutRedirectors);
	}

	FString EscapeHtml(const FString& In)
	{
		return In.Replace(TEXT("&"), TEXT("&amp;")).Replace(TEXT("<"), TEXT("&lt;")).Replace(TEXT(">"), TEXT("&gt;")).Replace(TEXT("\""), TEXT("&quot;"));
	}
}

TArray<FAssetDoctorRuleInfo> FAssetDoctorScanner::GetRules()
{
	TArray<FAssetDoctorRuleInfo> Rules;
	for (const AssetDoctor::FRule* Rule : AssetDoctor::RulesInListOrder())
	{
		FAssetDoctorRuleInfo& Info = Rules.AddDefaulted_GetRef();
		Info.Id = FName(UTF8_TO_TCHAR(Rule->Id));
		Info.Title = Tr(Rule->Title);
		Info.Why = Tr(Rule->Why);
		if (Rule->HowToFix.En[0] != '\0')
		{
			Info.HowToFix = Tr(Rule->HowToFix);
		}
		Info.Severity = Rule->Severity == AssetDoctor::ESeverity::Error ? EAssetDoctorSeverity::Error
			: Rule->Severity == AssetDoctor::ESeverity::Warning ? EAssetDoctorSeverity::Warning : EAssetDoctorSeverity::Info;
		Info.bAutoFix = Rule->bAutoFix;
		Info.bDeep = Rule->bDeep;
	}
	return Rules;
}

void FAssetDoctorScanner::GatherAssets(const TArray<FString>& Folders, TArray<FAssetData>& OutAssets)
{
	if (Folders.Num() == 0)
	{
		return;
	}

	FARFilter Filter;
	Filter.bRecursivePaths = true;
	for (const FString& Folder : Folders)
	{
		Filter.PackagePaths.Add(FName(*Folder));
	}

	TArray<FAssetData> Found;
	GetRegistry().GetAssets(Filter, Found);

	const FAssetDoctorPlanner Planner;
	for (FAssetData& Asset : Found)
	{
		if (!IsSkipped(Asset, Planner))
		{
			OutAssets.Add(MoveTemp(Asset));
		}
	}
}

FAssetDoctorReport FAssetDoctorScanner::Scan(const TArray<FAssetData>& Assets, const TArray<FString>& Folders)
{
	const double StartTime = FPlatformTime::Seconds();
	FAssetDoctorPlanner Planner;
	IAssetRegistry& Registry = GetRegistry();

	// What each entry stands for is worked out once per entry, not once per asset.
	TMap<int32, FNamingSetup> NamingSetups;
	TMap<int32, FTextureSetup> TextureSetups;
	const std::vector<std::size_t> NoMatches;

	// Only worth a progress dialog when the scope is huge.
	TUniquePtr<FScopedSlowTask> SlowTask;
	if (Assets.Num() > 20000)
	{
		SlowTask = MakeUnique<FScopedSlowTask>(float(Assets.Num()), Tr(TEXT("Checking assets..."), TEXT("正在检查资产…")));
		SlowTask->MakeDialog();
	}
	int32 NumVisited = 0;
	int32 NumRuleCombinations = 0;

	FAssetDoctorReport Report;
	const FAssetDoctorPlanner::FChainRef NoParent = MakeShared<FAssetDoctorPlanner::FClassChain>();
	TMap<FString, int32> AssetsPerFolder; // folder path -> assets underneath, for "N assets affected"
	TSet<FString> CheckedFolders;
	TArray<int32> FolderIssueIndices;
	TMap<FName, bool> PackageExists; // referenced package -> still there, asked once per package

	for (const FAssetData& Asset : Assets)
	{
		if (SlowTask.IsValid() && (++NumVisited % 1000) == 0)
		{
			SlowTask->EnterProgressFrame(1000.f);
		}
		if (IsSkipped(Asset, Planner))
		{
			continue;
		}
		++Report.NumAssets;
		const int32 IssuesBefore = Report.Issues.Num();
		const FString Name = Asset.AssetName.ToString();
		const FString PackagePath = Asset.PackagePath.ToString();

		auto AddAssetIssue = [&Report, &Asset, &PackagePath](FName RuleId, FText Detail = FText::GetEmpty()) -> FAssetDoctorIssue&
		{
			FAssetDoctorIssue& Issue = Report.Issues.AddDefaulted_GetRef();
			Issue.RuleId = RuleId;
			Issue.Asset = Asset;
			Issue.FolderPath = PackagePath;
			Issue.Detail = MoveTemp(Detail);
			return Issue;
		};

		// ---- Naming ----
		const AssetDoctor::FStandardPlan Naming = Planner.ForAsset("Naming", Asset);
		// The engine names a level's built data after the level ("Map_BuiltData") and finds it by that name.
		if (Asset.AssetClassPath != MapBuildDataClass
			&& (Naming.IsOn("Naming.Affix") || Naming.IsOn("Naming.Separators") || Naming.IsOn("Naming.Casing")))
		{
			FNamingSetup* Setup = NamingSetups.Find(Naming.EntryIndex);
			if (!Setup)
			{
				Setup = &NamingSetups.Add(Naming.EntryIndex, MakeNamingSetup(Naming));
			}

			// With the affix rule off no type prefix is required: nothing matches.
			const std::vector<std::size_t>* Matches = &NoMatches;
			if (Setup->bAffix)
			{
				const FAssetDoctorPlanner::FChainRef AssetChain = Planner.GetClassChain(Asset.AssetClassPath);

				// Blueprint-like assets carry their parent class as a registry tag.
				FAssetDoctorPlanner::FChainRef ParentChain = NoParent;
				FString ParentExportPath;
				if (Asset.GetTagValue(FBlueprintTags::ParentClassPath, ParentExportPath) && !ParentExportPath.IsEmpty())
				{
					const FString ParentPath = FPackageName::ExportTextPathToObjectPath(ParentExportPath);
					ParentChain = Planner.GetClassChain(FTopLevelAssetPath(FStringView(ParentPath)));
				}

				// Most assets share a handful of class / parent combinations: match the rules once per combination.
				const FString MatchKey = Asset.AssetClassPath.ToString() + TEXT("|") + ParentExportPath;
				const TSharedRef<std::vector<std::size_t>>* Matched = Setup->MatchCache.Find(MatchKey);
				if (!Matched)
				{
					Matched = &Setup->MatchCache.Add(MatchKey, MakeShared<std::vector<std::size_t>>(AssetDoctor::MatchRules<TCHAR>(*AssetChain, *ParentChain, Setup->Rules)));
					++NumRuleCombinations;
				}
				Matches = &**Matched;
			}

			const AssetDoctor::TNameCheck<TCHAR> Check = AssetDoctor::CheckName<TCHAR>(
				ToCore(Name), Setup->Rules, *Matches, Setup->KnownPrefixes, Setup->KnownSuffixes, Setup->Body);
			if (!Check.bCompliant)
			{
				// One issue per asset, filed under the most important reason; the suggested name fixes all of them at once.
				const FName RuleId = (Check.Changes & AssetDoctor::NameChange_Affix) ? AssetDoctorRules::NameAffix
					: (Check.Changes & AssetDoctor::NameChange_Separators) ? AssetDoctorRules::NameSeparators
					: AssetDoctorRules::NameCasing;
				AddAssetIssue(RuleId).SuggestedName = FromCore(Check.Suggested);
			}
		}

		if (Naming.IsOn("Naming.Characters"))
		{
			for (const TCHAR Ch : Name)
			{
				if (uint32(Ch) > 127)
				{
					AddAssetIssue(AssetDoctorRules::NameCharacters, Tr(TEXT("Contains non-English characters"), TEXT("含非英文字符")));
					break;
				}
			}
		}

		// ---- Location ----
		const AssetDoctor::FStandardPlan Location = Planner.ForAsset("Location", Asset);
		AssetDoctor::FPathOptions LocationOptions;
		const int32 MaxPathLength = int32(Location.Number("maxPathLength"));
		LocationOptions.MaxPathLength = Location.IsOn("Location.PathTooLong") && MaxPathLength > 0 ? std::size_t(MaxPathLength) : 0;
		LocationOptions.bNoTopLevelAssets = Location.IsOn("Location.TopLevel");
		const FString MapsFolderName = FromUtf8(Location.Text("mapsFolder"));
		LocationOptions.bMapsInMapsFolder = Location.IsOn("Location.Maps") && !MapsFolderName.IsEmpty();
		const FCoreString CorePath = ToCore(PackagePath);
		const bool bIsMap = Asset.AssetClassPath == WorldClass;
		for (AssetDoctor::ELocationIssue LocationIssue : AssetDoctor::CheckLocation<TCHAR>(CorePath, ToCore(Name), bIsMap, LocationOptions, ToCore(MapsFolderName)))
		{
			switch (LocationIssue)
			{
			case AssetDoctor::ELocationIssue::PathTooLong:
			{
				const int32 Length = PackagePath.Len() + 1 + Name.Len();
				AddAssetIssue(AssetDoctorRules::PathTooLong, FText::Format(
					Tr(TEXT("{0} characters, {1} over the limit"), TEXT("路径 {0} 字符，超出 {1}")), Length, Length - MaxPathLength));
				break;
			}
			case AssetDoctor::ELocationIssue::TopLevelAsset:
				AddAssetIssue(AssetDoctorRules::TopLevelAsset, Tr(TEXT("Move it into a top-level folder"), TEXT("移到一个顶层文件夹里")));
				break;
			case AssetDoctor::ELocationIssue::MapOutsideMaps:
				AddAssetIssue(AssetDoctorRules::MapOutsideMaps, FText::Format(
					Tr(TEXT("Move it under a folder named {0}"), TEXT("移到名为 {0} 的文件夹下")), FText::FromString(MapsFolderName)));
				break;
			}
		}

		// ---- Folders: reported once per folder, not once per asset ----
		for (const AssetDoctor::TFolder<TCHAR>& Folder : AssetDoctor::SplitFolders<TCHAR>(CorePath))
		{
			const FString FolderPath = FromCore(Folder.Path);
			AssetsPerFolder.FindOrAdd(FolderPath)++;

			bool bAlreadyChecked = false;
			CheckedFolders.Add(FolderPath, &bAlreadyChecked);
			if (bAlreadyChecked)
			{
				continue;
			}
			const AssetDoctor::FStandardPlan FolderPlan = Planner.ForFolder("Folder", FolderPath);
			AssetDoctor::FPathOptions FolderOptions;
			FolderOptions.bFolderCharacters = FolderPlan.IsOn("Folder.Characters");
			FolderOptions.bFolderPascalCase = FolderPlan.IsOn("Folder.Casing");
			std::vector<FCoreString> DisallowedFolders;
			if (FolderPlan.IsOn("Folder.Disallowed"))
			{
				for (const std::string& DisallowedName : FolderPlan.List("disallowedNames"))
				{
					if (!DisallowedName.empty())
					{
						DisallowedFolders.push_back(ToCore(FromUtf8(DisallowedName)));
					}
				}
			}
			for (AssetDoctor::EFolderIssue FolderIssue : AssetDoctor::CheckFolderName<TCHAR>(Folder.Name, FolderOptions, DisallowedFolders))
			{
				FolderIssueIndices.Add(Report.Issues.Num());
				FAssetDoctorIssue& Issue = Report.Issues.AddDefaulted_GetRef();
				Issue.RuleId = FolderRuleId(FolderIssue);
				Issue.FolderPath = FolderPath;
			}
		}

		// ---- Textures ----
		if (Asset.AssetClassPath == Texture2DClass)
		{
			const AssetDoctor::FStandardPlan Texture = Planner.ForAsset("Texture", Asset);
			FTextureSetup* Setup = TextureSetups.Find(Texture.EntryIndex);
			if (!Setup)
			{
				Setup = &TextureSetups.Add(Texture.EntryIndex, MakeTextureSetup(Texture));
			}
			const FCoreString CoreName = ToCore(Name);

			if (Texture.IsOn("Texture.Suffix") && !AssetDoctor::HasAllowedSuffix<TCHAR>(CoreName, Setup->UsageSuffixes))
			{
				AddAssetIssue(AssetDoctorRules::TextureSuffix, FText::Format(
					Tr(TEXT("Should end with one of: {0}"), TEXT("应以这些后缀之一结尾：{0}")), FText::FromString(Setup->UsageSuffixText)));
			}

			// Settings that must agree with what the name says the texture is. Only judged when the registry knows the setting.
			FString Compression;
			FString SRGBValue;
			const bool bHasCompression = Asset.GetTagValue(CompressionTag, Compression);
			const bool bSRGBOn = Asset.GetTagValue(SRGBTag, SRGBValue) && SRGBValue.Equals(TEXT("True"), ESearchCase::IgnoreCase);
			if (Texture.IsOn("Texture.NormalMap") && AssetDoctor::EndsWithAny<TCHAR>(CoreName, Setup->NormalSuffixes))
			{
				const bool bWrongCompression = bHasCompression && !Compression.Equals(NormalMapCompression, ESearchCase::IgnoreCase);
				if (bWrongCompression || bSRGBOn)
				{
					FAssetDoctorIssue& Issue = AddAssetIssue(AssetDoctorRules::TextureNormalMap,
						bWrongCompression && bSRGBOn ? Tr(TEXT("Compression is not Normalmap and sRGB is on"), TEXT("压缩设置不是 Normalmap，且开着 sRGB"))
						: bWrongCompression ? Tr(TEXT("Compression is not Normalmap"), TEXT("压缩设置不是 Normalmap"))
						: Tr(TEXT("sRGB is on"), TEXT("开着 sRGB")));
					Issue.FixLabel = Tr(TEXT("Set Normalmap compression, sRGB off"), TEXT("改成 Normalmap 压缩并关闭 sRGB"));
				}
			}
			else if (bSRGBOn && Texture.IsOn("Texture.Linear") && AssetDoctor::EndsWithAny<TCHAR>(CoreName, Setup->LinearSuffixes))
			{
				AddAssetIssue(AssetDoctorRules::TextureLinear, Tr(TEXT("sRGB is on"), TEXT("开着 sRGB"))).FixLabel = Tr(TEXT("Turn off sRGB"), TEXT("关闭 sRGB"));
			}

			FString Dimensions;
			long Width = 0;
			long Height = 0;
			if (Asset.GetTagValue(DimensionsTag, Dimensions) && AssetDoctor::ParseDimensions<TCHAR>(ToCore(Dimensions), Width, Height))
			{
				const FText Size = FText::FromString(FString::Printf(TEXT("%d x %d"), int32(Width), int32(Height)));
				// UI textures have no mips and are not streamed, so their size is free.
				FString TextureGroupValue;
				const bool bUITexture = Asset.GetTagValue(TextureGroupTag, TextureGroupValue) && TextureGroupValue.EndsWith(TEXT("_UI"), ESearchCase::IgnoreCase);
				if (Texture.IsOn("Texture.PowerOfTwo") && !bUITexture && (!AssetDoctor::IsPowerOfTwo(Width) || !AssetDoctor::IsPowerOfTwo(Height)))
				{
					AddAssetIssue(AssetDoctorRules::TextureNotPowerOfTwo, Size);
				}
				// The source may be larger as long as "Maximum Texture Size" caps what gets built. That cap is also the fix:
				// nothing is lost, the source image stays as it is.
				const int32 MaxTextureSize = Texture.IsOn("Texture.TooBig") ? int32(Texture.Number("maxSize")) : 0;
				FString CapValue;
				Asset.GetTagValue(MaxTextureSizeTag, CapValue);
				const int32 Cap = FCString::Atoi(*CapValue);
				const bool bCapped = Cap > 0 && Cap <= MaxTextureSize;
				if (MaxTextureSize > 0 && !bCapped && (Width > MaxTextureSize || Height > MaxTextureSize))
				{
					FAssetDoctorIssue& TooBig = AddAssetIssue(AssetDoctorRules::TextureTooBig, FText::Format(
						Tr(TEXT("{0}, the limit is {1}"), TEXT("{0}，上限 {1}")), Size, MaxTextureSize));
					TooBig.FixLabel = FText::Format(Tr(TEXT("Set Maximum Texture Size to {0}"), TEXT("把“最大纹理尺寸”设为 {0}")), MaxTextureSize);
				}
			}
		}

		// ---- Static meshes ----
		if (Asset.AssetClassPath == StaticMeshClass)
		{
			const AssetDoctor::FStandardPlan Mesh = Planner.ForAsset("StaticMesh", Asset);
			const int32 MaxTriangles = Mesh.IsOn("StaticMesh.NoLODs") ? int32(Mesh.Number("maxTrianglesWithoutLODs")) : 0;
			FString Triangles;
			FString LODs;
			FString NaniteValue;
			if (MaxTriangles > 0 && Asset.GetTagValue(TrianglesTag, Triangles) && Asset.GetTagValue(LODsTag, LODs))
			{
				const int32 NumTriangles = FCString::Atoi(*Triangles);
				const bool bNanite = Asset.GetTagValue(NaniteTag, NaniteValue) && NaniteValue.Equals(TEXT("True"), ESearchCase::IgnoreCase);
				if (NumTriangles > MaxTriangles && FCString::Atoi(*LODs) <= 1 && !bNanite)
				{
					AddAssetIssue(AssetDoctorRules::MeshNoLODs, FText::Format(
						Tr(TEXT("{0} triangles, a single LOD, Nanite off"), TEXT("{0} 个三角面，只有 1 级 LOD，未开 Nanite")), NumTriangles));
				}
			}
		}

		// ---- Usage ----
		const AssetDoctor::FStandardPlan Usage = Planner.ForAsset("Usage", Asset);
		if (Usage.IsOn("Usage.Unreferenced") && !bIsMap)
		{
			TArray<FName> Referencers;
			Registry.GetReferencers(Asset.PackageName, Referencers);
			// A package can list itself, e.g. a Blueprint referencing its own class.
			Referencers.Remove(Asset.PackageName);
			if (Referencers.Num() == 0)
			{
				AddAssetIssue(AssetDoctorRules::Unreferenced);
			}
		}

		if (Usage.IsOn("Usage.BrokenReference"))
		{
			TArray<FName> Dependencies;
			Registry.GetDependencies(Asset.PackageName, Dependencies);
			FString MissingNames;
			int32 NumMissing = 0;
			for (const FName Dependency : Dependencies)
			{
				bool* bExists = PackageExists.Find(Dependency);
				if (!bExists)
				{
					// Native code (/Script) and in-memory packages have no file. Everything else is on disk or it is gone.
					const FString DependencyName = Dependency.ToString();
					TArray<FAssetData> InPackage;
					bExists = &PackageExists.Add(Dependency, DependencyName.StartsWith(TEXT("/Script/")) || DependencyName.StartsWith(TEXT("/Temp/"))
						|| DependencyName.StartsWith(TEXT("/Memory/")) || DependencyName.StartsWith(TEXT("/Engine/Transient"))
						|| (Registry.GetAssetsByPackageName(Dependency, InPackage) && InPackage.Num() > 0)
						|| FPackageName::DoesPackageExist(DependencyName));
				}
				if (!*bExists && ++NumMissing <= 3)
				{
					MissingNames += (NumMissing > 1 ? TEXT(", ") : TEXT("")) + Dependency.ToString();
				}
			}
			if (NumMissing > 3)
			{
				AddAssetIssue(AssetDoctorRules::BrokenReference, FText::Format(Tr(TEXT("{0} and {1} more"), TEXT("{0}，另有 {1} 个")), FText::FromString(MissingNames), NumMissing - 3));
			}
			else if (NumMissing > 0)
			{
				AddAssetIssue(AssetDoctorRules::BrokenReference, FText::FromString(MissingNames));
			}
		}

		// Folder issues are not counted against the asset that happened to reveal them.
		for (int32 Index = IssuesBefore; Index < Report.Issues.Num(); ++Index)
		{
			if (!Report.Issues[Index].IsFolderIssue())
			{
				++Report.NumAssetsWithIssues;
				break;
			}
		}
	}

	for (int32 Index : FolderIssueIndices)
	{
		FAssetDoctorIssue& Issue = Report.Issues[Index];
		Issue.Detail = FText::Format(Tr(TEXT("{0} assets affected"), TEXT("影响 {0} 个资产")), AssetsPerFolder.FindRef(Issue.FolderPath));
	}

	// ---- Scope-wide checks ----
	// While the registry is still discovering assets, "no assets in here" is not a fact yet.
	if (!Registry.IsLoadingAssets())
	{
		for (const FString& Folder : Folders)
		{
			TArray<FString> SubFolders;
			Registry.GetSubPaths(Folder, SubFolders, true);
			SubFolders.Sort(); // parents before children
			TArray<FString> EmptyRoots;
			for (const FString& SubFolder : SubFolders)
			{
				// External actor / object folders are engine bookkeeping. A folder inside an empty folder is covered by its parent's row.
				if (SubFolder.Contains(TEXT("/__External"))
					|| Planner.IsExcluded(SubFolder)
					|| EmptyRoots.ContainsByPredicate([&SubFolder](const FString& Root) { return IsInFolder(SubFolder, Root); })
					|| !Planner.ForFolder("Folder", SubFolder).IsOn("Folder.Empty")
					|| Registry.HasAssets(FName(*SubFolder), true))
				{
					continue;
				}
				EmptyRoots.Add(SubFolder);
				FAssetDoctorIssue& Issue = Report.Issues.AddDefaulted_GetRef();
				Issue.RuleId = AssetDoctorRules::FolderEmpty;
				Issue.FolderPath = SubFolder;
				Issue.FixLabel = Tr(TEXT("Delete the folder"), TEXT("删除这个文件夹"));
			}
		}
	}
	{
		TArray<FAssetData> Redirectors;
		FindRedirectors(Folders, Redirectors);
		Report.NumRedirectors = Redirectors.Num();
	}

	DropIgnoredIssues(Report, Planner);
	Planner.Apply(Report);

	Report.Seconds = FPlatformTime::Seconds() - StartTime;
	UE_LOG(LogAssetDoctor, Log, TEXT("Scan: %d assets, %d issues, %d rule combinations, %.3f s"), Report.NumAssets, Report.Issues.Num(), NumRuleCombinations, Report.Seconds);
	return Report;
}

FString FAssetDoctorScanner::MakeIgnoreKey(const FAssetDoctorIssue& Issue)
{
	return Issue.RuleId.ToString() + TEXT("|") + (Issue.IsFolderIssue() ? Issue.FolderPath : Issue.Asset.PackageName.ToString());
}

void FAssetDoctorScanner::RemoveIgnoredIssues(FAssetDoctorReport& Report)
{
	DropIgnoredIssues(Report, FAssetDoctorPlanner());
}

void FAssetDoctorScanner::RecountAssetsWithIssues(FAssetDoctorReport& Report)
{
	TSet<FName> PackagesWithIssues;
	for (const FAssetDoctorIssue& Issue : Report.Issues)
	{
		if (!Issue.IsFolderIssue())
		{
			PackagesWithIssues.Add(Issue.Asset.PackageName);
		}
	}
	Report.NumAssetsWithIssues = PackagesWithIssues.Num();
}

FAssetDoctorReport FAssetDoctorScanner::ScanFolders(const TArray<FString>& Folders, bool bDeep)
{
	TArray<FAssetData> Assets;
	GatherAssets(Folders, Assets);
	FAssetDoctorReport Report = Scan(Assets, Folders);
	if (bDeep)
	{
		DeepScan(Assets, Report);
	}
	return Report;
}

TArray<FAssetDoctorRename> FAssetDoctorScanner::MakeRenames(const FAssetDoctorReport& Report)
{
	TArray<FAssetDoctorRename> Renames;
	TSet<FString> Targets; // two assets must not be renamed to the same name in one folder
	for (const FAssetDoctorIssue& Issue : Report.Issues)
	{
		if (!Issue.IsRename() || !ValidateNewName(Issue.Asset, Issue.SuggestedName).IsEmpty())
		{
			continue;
		}
		bool bTaken = false;
		Targets.Add((Issue.FolderPath / Issue.SuggestedName).ToLower(), &bTaken);
		if (!bTaken)
		{
			Renames.Add({ Issue.Asset, Issue.SuggestedName });
		}
	}
	return Renames;
}

FText FAssetDoctorScanner::ValidateNewName(const FAssetData& Asset, const FString& NewName)
{
	if (NewName.IsEmpty())
	{
		return Tr(TEXT("The name is empty"), TEXT("名字为空"));
	}
	const FString OldName = Asset.AssetName.ToString();
	if (NewName.Equals(OldName, ESearchCase::CaseSensitive))
	{
		return Tr(TEXT("Same as the current name"), TEXT("和现在的名字一样"));
	}
	FText Reason;
	if (!FName::IsValidXName(NewName, INVALID_OBJECTNAME_CHARACTERS INVALID_LONGPACKAGE_CHARACTERS, &Reason))
	{
		return Reason.IsEmpty() ? Tr(TEXT("The name contains characters that are not allowed"), TEXT("名字里有不允许的字符")) : Reason;
	}
	if (GEditor)
	{
		const UWorld* EditorWorld = GEditor->GetEditorWorldContext().World();
		if (EditorWorld && EditorWorld->GetOutermost()->GetFName() == Asset.PackageName)
		{
			return Tr(TEXT("This level is open. Switch to another level first."), TEXT("这个关卡正开着，先切换到别的关卡。"));
		}
	}
	// A change of letter case only (sm_Rock -> SM_Rock) finds the asset itself, which is not a clash.
	if (!NewName.Equals(OldName, ESearchCase::IgnoreCase))
	{
		const FString Target = Asset.PackagePath.ToString() / NewName + TEXT(".") + NewName;
		if (GetRegistry().GetAssetByObjectPath(FSoftObjectPath(Target)).IsValid())
		{
			return Tr(TEXT("Another asset in this folder already has this name"), TEXT("这个文件夹里已经有同名资产"));
		}
	}
	return FText::GetEmpty();
}

int32 FAssetDoctorScanner::RenameAssets(const TArray<FAssetDoctorRename>& Renames)
{
	TArray<FAssetRenameData> RenameData;
	{
		FScopedSlowTask SlowTask(Renames.Num(), Tr(TEXT("Loading assets to rename..."), TEXT("正在加载要重命名的资产…")));
		SlowTask.MakeDialog();
		for (const FAssetDoctorRename& Rename : Renames)
		{
			SlowTask.EnterProgressFrame();
			if (UObject* Object = Rename.Asset.GetAsset())
			{
				RenameData.Emplace(Object, Rename.Asset.PackagePath.ToString(), Rename.NewName);
			}
		}
	}
	if (RenameData.Num() == 0)
	{
		return 0;
	}

	// One batch: the editor handles source control checkout, redirectors and reference fix-up, and reports failures itself.
	UE_LOG(LogAssetDoctor, Log, TEXT("Renaming %d assets"), RenameData.Num());
	FAssetToolsModule::GetModule().Get().RenameAssets(RenameData);

	int32 NumRenamed = 0;
	IAssetRegistry& Registry = GetRegistry();
	for (const FAssetDoctorRename& Rename : Renames)
	{
		const FString Target = Rename.Asset.PackagePath.ToString() / Rename.NewName + TEXT(".") + Rename.NewName;
		const FAssetData Renamed = Registry.GetAssetByObjectPath(FSoftObjectPath(Target));
		// Compare case-sensitively: for a case-only rename the old entry answers to the new path as well.
		NumRenamed += Renamed.IsValid() && !Renamed.IsRedirector() && Renamed.AssetName.ToString().Equals(Rename.NewName, ESearchCase::CaseSensitive) ? 1 : 0;
	}
	return NumRenamed;
}

int32 FAssetDoctorScanner::ApplySettingFixes(const TArray<FAssetDoctorIssue>& Issues, int32* OutNumUnsaved)
{
	TArray<UPackage*> Packages;
	FAssetDoctorPlanner Planner;
	FScopedSlowTask SlowTask(float(Issues.Num()), Tr(TEXT("Fixing asset settings..."), TEXT("正在修改资产设置…")));
	SlowTask.MakeDialog();
	for (const FAssetDoctorIssue& Issue : Issues)
	{
		SlowTask.EnterProgressFrame();
		if (!Issue.IsSettingFix())
		{
			continue;
		}
		if (UTexture* Texture = Cast<UTexture>(Issue.Asset.GetAsset()))
		{
			const bool bNormalMap = Issue.RuleId == AssetDoctorRules::TextureNormalMap;
			const bool bTooBig = Issue.RuleId == AssetDoctorRules::TextureTooBig;
			if (!bNormalMap && !bTooBig && Issue.RuleId != AssetDoctorRules::TextureLinear)
			{
				continue;
			}
			Texture->Modify();
			Texture->PreEditChange(nullptr);
			if (bTooBig)
			{
				Texture->MaxTextureSize = int32(Planner.ForAsset("Texture", Issue.Asset).Number("maxSize"));
			}
			else
			{
				if (bNormalMap)
				{
					Texture->CompressionSettings = TC_Normalmap;
				}
				Texture->SRGB = false;
			}
			Texture->PostEditChange();
			Texture->MarkPackageDirty();
			Packages.AddUnique(Texture->GetOutermost());
		}
	}
	if (Packages.Num() > 0)
	{
		// Saved right away so the Asset Registry, and with it the next scan, sees the new settings.
		// Under source control this checks the packages out first; one that cannot be checked out stays unsaved.
		UEditorLoadingAndSavingUtils::SavePackages(Packages, true);
	}
	int32 NumSaved = 0;
	for (const UPackage* Package : Packages)
	{
		if (Package->IsDirty())
		{
			UE_LOG(LogAssetDoctor, Warning, TEXT("Changed but not saved (not checked out?): %s"), *Package->GetName());
		}
		else
		{
			++NumSaved;
		}
	}
	if (OutNumUnsaved)
	{
		*OutNumUnsaved = Packages.Num() - NumSaved;
	}
	return NumSaved;
}

int32 FAssetDoctorScanner::DeleteEmptyFolders(const TArray<FAssetDoctorIssue>& Issues)
{
	IAssetRegistry& Registry = GetRegistry();
	int32 NumDeleted = 0;
	for (const FAssetDoctorIssue& Issue : Issues)
	{
		if (Issue.RuleId != AssetDoctorRules::FolderEmpty || !Issue.IsFolderIssue())
		{
			continue;
		}
		FString Directory;
		if (!FPackageName::TryConvertLongPackageNameToFilename(Issue.FolderPath + TEXT("/"), Directory))
		{
			continue;
		}
		Directory = FPaths::ConvertRelativePathToFull(Directory);

		// Checked again right before deleting, on disk and in the registry: anything in there, even a stray non-asset file, keeps the folder.
		TArray<FString> Files;
		IFileManager::Get().FindFilesRecursive(Files, *Directory, TEXT("*"), true, false);
		if (Files.Num() > 0 || Registry.HasAssets(FName(*Issue.FolderPath), true))
		{
			UE_LOG(LogAssetDoctor, Display, TEXT("Not deleting %s: it is not empty on disk."), *Issue.FolderPath);
			continue;
		}
		TArray<FString> SubFolders;
		Registry.GetSubPaths(Issue.FolderPath, SubFolders, true);

		// Never a recursive delete: each directory is removed on its own, deepest first, so the OS itself refuses any that still holds a file.
		TArray<FString> DiskFolders;
		IFileManager::Get().FindFilesRecursive(DiskFolders, *Directory, TEXT("*"), false, true);
		DiskFolders.Sort([](const FString& A, const FString& B) { return A.Len() > B.Len(); });
		for (const FString& DiskFolder : DiskFolders)
		{
			IFileManager::Get().DeleteDirectory(*DiskFolder, false, false);
		}
		if (IFileManager::Get().DeleteDirectory(*Directory, false, false) && !IFileManager::Get().DirectoryExists(*Directory))
		{
			// Deepest first, so the registry never holds a child of a path that is already gone.
			SubFolders.Sort([](const FString& A, const FString& B) { return A.Len() > B.Len(); });
			for (const FString& SubFolder : SubFolders)
			{
				Registry.RemovePath(SubFolder);
			}
			Registry.RemovePath(Issue.FolderPath);
			++NumDeleted;
		}
	}
	return NumDeleted;
}

int32 FAssetDoctorScanner::FixUpRedirectors(const TArray<FString>& Folders)
{
	TArray<FAssetData> Found;
	FindRedirectors(Folders, Found);

	TArray<UObjectRedirector*> Redirectors;
	for (const FAssetData& Asset : Found)
	{
		if (UObjectRedirector* Redirector = Cast<UObjectRedirector>(Asset.GetAsset()))
		{
			Redirectors.Add(Redirector);
		}
	}
	if (Redirectors.Num() > 0)
	{
		FAssetToolsModule::GetModule().Get().FixupReferencers(Redirectors);
	}
	return Redirectors.Num();
}

FString FAssetDoctorScanner::ExportHtml(const FAssetDoctorReport& Report, const FString& ScopeLabel)
{
	const TArray<FAssetDoctorRuleInfo> Rules = GetRules();

	TMap<FName, int32> CountByRule;
	int32 Counts[3] = { 0, 0, 0 };
	int32 NumAutoFixable = 0;
	for (const FAssetDoctorIssue& Issue : Report.Issues)
	{
		++CountByRule.FindOrAdd(Issue.RuleId);
		NumAutoFixable += Issue.CanAutoFix() ? 1 : 0;
	}
	// A rule can be reported at different levels in different folders: its heading carries the most serious one.
	TMap<FName, EAssetDoctorSeverity> WorstByRule;
	for (const FAssetDoctorIssue& Issue : Report.Issues)
	{
		++Counts[int32(Issue.Severity)];
		EAssetDoctorSeverity& Worst = WorstByRule.FindOrAdd(Issue.RuleId, Issue.Severity);
		Worst = Issue.Severity < Worst ? Issue.Severity : Worst;
	}
	static const TCHAR* SeverityClass[] = { TEXT("e"), TEXT("w"), TEXT("i") };

	// Plain literals, not Printf formats: the style sheet is full of percent signs.
	FString Html;
	Html += TEXT("<!DOCTYPE html><html><head><meta charset=\"utf-8\"><title>Asset Doctor Report</title><style>")
		TEXT(":root{color-scheme:light dark;--bg:#fff;--fg:#222;--dim:#777;--line:#e2e2e2;--head:#f5f5f5;--good:#0a7a2f;--e:#d93025;--w:#d97706;--i:#1a73e8}")
		TEXT("@media(prefers-color-scheme:dark){:root{--bg:#1b1b1b;--fg:#ddd;--dim:#999;--line:#333;--head:#262626;--good:#5fd97a;--e:#ff6b6b;--w:#ff9a4d;--i:#6fb3ff}}")
		TEXT("body{font:14px/1.5 Segoe UI,PingFang SC,Microsoft YaHei,Arial,sans-serif;margin:32px auto;max-width:1100px;padding:0 20px;background:var(--bg);color:var(--fg)}")
		TEXT("h1{font-size:22px;margin:0}h2{font-size:16px;margin:32px 0 4px}p{color:var(--dim);margin:4px 0 8px}")
		TEXT(".cards{display:flex;flex-wrap:wrap;gap:10px;margin:16px 0}.cards div{border:1px solid var(--line);border-radius:6px;padding:8px 16px;min-width:110px;color:var(--dim)}")
		TEXT(".cards b{display:block;font-size:22px;color:var(--fg)}.cards .e b{color:var(--e)}.cards .w b{color:var(--w)}.cards .i b{color:var(--i)}.cards .g b{color:var(--good)}")
		TEXT(".dot{display:inline-block;width:9px;height:9px;border-radius:50%;margin-right:8px}.dot.e{background:var(--e)}.dot.w{background:var(--w)}.dot.i{background:var(--i)}")
		TEXT(".n{color:var(--dim);font-weight:400;margin-left:6px}.tag{font-size:11px;font-weight:400;border:1px solid var(--line);border-radius:3px;padding:1px 6px;margin-left:8px;color:var(--w)}.tag.fix{color:var(--good)}")
		TEXT(".how b{color:var(--fg)}table{border-collapse:collapse;width:100%;table-layout:fixed}td,th{border-bottom:1px solid var(--line);padding:4px 8px;text-align:left;font-size:13px;vertical-align:top;overflow-wrap:anywhere}")
		TEXT("th{background:var(--head)}.fix{color:var(--good)}.dim{color:var(--dim)}.toc a{color:inherit;text-decoration:none;margin-right:14px;white-space:nowrap}.toc a:hover{text-decoration:underline}")
		TEXT("th:nth-child(1){width:28%}th:nth-child(2){width:34%}th:nth-child(3){width:14%}")
		TEXT("</style></head><body>");
	Html += FString::Printf(TEXT("<h1>Asset Doctor Report</h1><p>%s &middot; %s</p>"),
		*EscapeHtml(ScopeLabel), *FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M")));

	auto AddCard = [&Html](const TCHAR* Class, int32 Number, const FText& Label)
	{
		Html += FString::Printf(TEXT("<div class=\"%s\"><b>%d</b>%s</div>"), Class, Number, *EscapeHtml(Label.ToString()));
	};
	Html += TEXT("<div class=\"cards\">");
	AddCard(TEXT(""), Report.NumAssets, Tr(TEXT("assets checked"), TEXT("已检查资产")));
	AddCard(TEXT("e"), Counts[0], Tr(TEXT("errors"), TEXT("错误")));
	AddCard(TEXT("w"), Counts[1], Tr(TEXT("warnings"), TEXT("警告")));
	AddCard(TEXT("i"), Counts[2], Tr(TEXT("infos"), TEXT("提示")));
	AddCard(TEXT("g"), NumAutoFixable, Tr(TEXT("fixable in one click"), TEXT("可一键修复")));
	Html += TEXT("</div>");

	if (Report.Issues.Num() == 0)
	{
		Html += FString::Printf(TEXT("<p>%s</p>"), *EscapeHtml(Tr(TEXT("No issues found."), TEXT("没有发现问题。")).ToString()));
	}

	// Table of contents: one link per rule that has issues.
	Html += TEXT("<p class=\"toc\">");
	for (int32 RuleIndex = 0; RuleIndex < Rules.Num(); ++RuleIndex)
	{
		const FAssetDoctorRuleInfo& Rule = Rules[RuleIndex];
		if (const int32 Count = CountByRule.FindRef(Rule.Id))
		{
			Html += FString::Printf(TEXT("<a href=\"#r%d\"><span class=\"dot %s\"></span>%s (%d)</a>"),
				RuleIndex, SeverityClass[int32(WorstByRule.FindRef(Rule.Id))], *EscapeHtml(Rule.Title.ToString()), Count);
		}
	}
	Html += TEXT("</p>");

	for (int32 RuleIndex = 0; RuleIndex < Rules.Num(); ++RuleIndex)
	{
		const FAssetDoctorRuleInfo& Rule = Rules[RuleIndex];
		const TArray<FAssetDoctorIssue> Issues = Report.Issues.FilterByPredicate([&Rule](const FAssetDoctorIssue& Issue) { return Issue.RuleId == Rule.Id; });
		if (Issues.Num() == 0)
		{
			continue;
		}
		const bool bAnyFixable = Issues.ContainsByPredicate([](const FAssetDoctorIssue& Issue) { return Issue.CanAutoFix(); });
		Html += FString::Printf(TEXT("<h2 id=\"r%d\"><span class=\"dot %s\"></span>%s<span class=\"n\">%d</span><span class=\"tag%s\">%s</span></h2><p>%s</p>"),
			RuleIndex, SeverityClass[int32(WorstByRule.FindRef(Rule.Id))], *EscapeHtml(Rule.Title.ToString()), Issues.Num(),
			bAnyFixable ? TEXT(" fix") : TEXT(""),
			*EscapeHtml((bAnyFixable ? Tr(TEXT("Auto fix"), TEXT("可自动修复")) : Tr(TEXT("Manual"), TEXT("需手动"))).ToString()),
			*EscapeHtml(Rule.Why.ToString()));
		if (!bAnyFixable && !Rule.HowToFix.IsEmpty())
		{
			Html += FString::Printf(TEXT("<p class=\"how\"><b>%s</b> %s</p>"),
				*EscapeHtml(Tr(TEXT("How to fix"), TEXT("怎么修")).ToString()), *EscapeHtml(Rule.HowToFix.ToString()));
		}
		Html += FString::Printf(TEXT("<table><tr><th>%s</th><th>%s</th><th>%s</th><th>%s</th></tr>"),
			*Tr(TEXT("Name"), TEXT("名字")).ToString(), *Tr(TEXT("Suggestion / detail"), TEXT("建议 / 详情")).ToString(),
			*Tr(TEXT("Type"), TEXT("类型")).ToString(), *Tr(TEXT("Folder"), TEXT("文件夹")).ToString());
		for (const FAssetDoctorIssue& Issue : Issues)
		{
			const FString Name = Issue.IsFolderIssue() ? FPaths::GetCleanFilename(Issue.FolderPath) : Issue.Asset.AssetName.ToString();
			const FString Type = Issue.IsFolderIssue() ? Tr(TEXT("Folder"), TEXT("文件夹")).ToString() : Issue.Asset.AssetClassPath.GetAssetName().ToString();
			const FString Suggestion = Issue.IsRename()
				? FString::Printf(TEXT("<span class=\"fix\">%s</span>"), *EscapeHtml(Issue.SuggestedName))
				: Issue.IsSettingFix()
				? FString::Printf(TEXT("%s &rarr; <span class=\"fix\">%s</span>"), *EscapeHtml(Issue.Detail.ToString()), *EscapeHtml(Issue.FixLabel.ToString()))
				: EscapeHtml(Issue.Detail.ToString());
			Html += FString::Printf(TEXT("<tr><td>%s</td><td>%s</td><td>%s</td><td class=\"dim\">%s</td></tr>"),
				*EscapeHtml(Name), *Suggestion, *EscapeHtml(Type), *EscapeHtml(Issue.FolderPath));
		}
		Html += TEXT("</table>");
	}
	Html += TEXT("</body></html>");

	const FString Directory = FPaths::ProjectSavedDir() / TEXT("AssetDoctorOne");
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString FilePath = FPaths::ConvertRelativePathToFull(Directory / FString::Printf(TEXT("Report_%s.html"), *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"))));
	return FFileHelper::SaveStringToFile(Html, *FilePath, FFileHelper::EEncodingOptions::ForceUTF8) ? FilePath : FString();
}

FString FAssetDoctorScanner::ToJson(const FAssetDoctorReport& Report, const FString& ScopeLabel)
{
	TMap<FName, FAssetDoctorRuleInfo> RulesById;
	for (const FAssetDoctorRuleInfo& Rule : GetRules())
	{
		RulesById.Add(Rule.Id, Rule);
	}
	auto SeverityName = [](EAssetDoctorSeverity Severity)
	{
		return Severity == EAssetDoctorSeverity::Error ? TEXT("error") : Severity == EAssetDoctorSeverity::Warning ? TEXT("warning") : TEXT("info");
	};

	int32 Counts[3] = { 0, 0, 0 };
	int32 NumAutoFixable = 0;
	TMap<FName, int32> CountByRule;
	TArray<TSharedPtr<FJsonValue>> Issues;
	for (const FAssetDoctorIssue& Issue : Report.Issues)
	{
		const FAssetDoctorRuleInfo Rule = RulesById.FindRef(Issue.RuleId);
		++Counts[int32(Issue.Severity)];
		++CountByRule.FindOrAdd(Issue.RuleId);
		NumAutoFixable += Issue.CanAutoFix() ? 1 : 0;

		const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("rule"), Issue.RuleId.ToString());
		Object->SetStringField(TEXT("severity"), SeverityName(Issue.Severity));
		Object->SetStringField(TEXT("title"), Rule.Title.ToString());
		Object->SetStringField(TEXT("folder"), Issue.FolderPath);
		if (!Issue.IsFolderIssue())
		{
			Object->SetStringField(TEXT("asset"), Issue.Asset.PackageName.ToString());
			Object->SetStringField(TEXT("name"), Issue.Asset.AssetName.ToString());
			Object->SetStringField(TEXT("class"), Issue.Asset.AssetClassPath.ToString());
		}
		if (Issue.IsRename())
		{
			Object->SetStringField(TEXT("suggestedName"), Issue.SuggestedName);
		}
		if (Issue.IsSettingFix())
		{
			Object->SetStringField(TEXT("fix"), Issue.FixLabel.ToString());
		}
		if (!Issue.Detail.IsEmpty())
		{
			Object->SetStringField(TEXT("detail"), Issue.Detail.ToString());
		}
		if (!Issue.CanAutoFix() && !Rule.HowToFix.IsEmpty())
		{
			Object->SetStringField(TEXT("howToFix"), Rule.HowToFix.ToString());
		}
		Issues.Add(MakeShared<FJsonValueObject>(Object));
	}

	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("tool"), TEXT("AssetDoctorOne"));
	Root->SetNumberField(TEXT("schema"), 1);
	Root->SetStringField(TEXT("scope"), ScopeLabel);
	Root->SetBoolField(TEXT("deep"), Report.bDeep);
	Root->SetNumberField(TEXT("assets"), Report.NumAssets);
	Root->SetNumberField(TEXT("assetsWithIssues"), Report.NumAssetsWithIssues);
	Root->SetNumberField(TEXT("errors"), Counts[0]);
	Root->SetNumberField(TEXT("warnings"), Counts[1]);
	Root->SetNumberField(TEXT("infos"), Counts[2]);
	Root->SetNumberField(TEXT("redirectors"), Report.NumRedirectors);
	// A summary first, so a script or an agent can decide what to do without walking every issue.
	Root->SetNumberField(TEXT("autoFixable"), NumAutoFixable);
	const TSharedRef<FJsonObject> ByRule = MakeShared<FJsonObject>();
	for (const TPair<FName, int32>& Pair : CountByRule)
	{
		ByRule->SetNumberField(Pair.Key.ToString(), Pair.Value);
	}
	Root->SetObjectField(TEXT("byRule"), ByRule);
	Root->SetArrayField(TEXT("issues"), Issues);
	if (!Report.LegacyIniFile.IsEmpty())
	{
		// The project still has only the old settings file: this scan ran on its values. Open the project in the editor to migrate it.
		Root->SetStringField(TEXT("legacyIni"), Report.LegacyIniFile);
	}
	if (!Report.ProfileFile.IsEmpty())
	{
		// Only when the project has a profile file: without one the report stays as it always was.
		const TSharedRef<FJsonObject> Profile = MakeShared<FJsonObject>();
		Profile->SetStringField(TEXT("file"), Report.ProfileFile);
		Profile->SetBoolField(TEXT("unreadable"), Report.bProfileUnreadable);
		TArray<TSharedPtr<FJsonValue>> Problems;
		for (const FString& Problem : Report.ProfileProblems)
		{
			Problems.Add(MakeShared<FJsonValueString>(Problem));
		}
		Profile->SetArrayField(TEXT("problems"), Problems);
		Root->SetObjectField(TEXT("profile"), Profile);
	}

	FString Json;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
	FJsonSerializer::Serialize(Root, Writer);
	return Json;
}
