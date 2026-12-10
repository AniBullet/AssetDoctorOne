// Copyright Bullet.S. MIT License.

#include "AssetDoctorScanner.h"

#include "AssetDoctorLog.h"
#include "AssetDoctorOneSettings.h"
#include "AssetDoctorText.h"
#include "AssetRegistry/ARFilter.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "AssetToolsModule.h"
#include "Core/NameSolver.h"
#include "Core/PathRules.h"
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

using AssetDoctor::Tr;

namespace
{
	using FCoreString = std::basic_string<TCHAR>;
	using FCoreRule = AssetDoctor::TRule<TCHAR>;
	using FClassChain = std::vector<FCoreString>;
	using FChainRef = TSharedRef<const FClassChain>;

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

	/** Class first, then ancestors. Uses the Asset Registry so unloaded Blueprint classes resolve too. */
	FChainRef GetClassChain(IAssetRegistry& Registry, const FTopLevelAssetPath& ClassPath, TMap<FTopLevelAssetPath, FChainRef>& Cache)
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
		return Cache.Add(ClassPath, MakeShared<FClassChain>(MoveTemp(Chain)));
	}

	bool IsInFolder(const FString& PackagePath, const FString& Folder)
	{
		return PackagePath.Equals(Folder, ESearchCase::IgnoreCase) || PackagePath.StartsWith(Folder + TEXT("/"), ESearchCase::IgnoreCase);
	}

	TArray<FString> GetExcludedFolders(const UAssetDoctorOneSettings& Settings)
	{
		TArray<FString> Excluded;
		for (const FDirectoryPath& Folder : Settings.ExcludedFolders)
		{
			FString Path = Folder.Path;
			while (Path.RemoveFromEnd(TEXT("/"))) {}
			if (!Path.IsEmpty())
			{
				Excluded.Add(MoveTemp(Path));
			}
		}
		return Excluded;
	}

	bool IsSkipped(const FAssetData& Asset, const TArray<FString>& ExcludedFolders, const TSet<FString>& IgnoredAssets)
	{
		// IsUAsset is false for external actors/objects and for secondary objects inside a package.
		if (!Asset.IsUAsset() || Asset.IsRedirector() || IgnoredAssets.Contains(Asset.PackageName.ToString()))
		{
			return true;
		}
		const FString PackagePath = Asset.PackagePath.ToString();
		return ExcludedFolders.ContainsByPredicate([&PackagePath](const FString& Folder) { return IsInFolder(PackagePath, Folder); });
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
	bool bDeep = false;
	auto Add = [&Rules, &bDeep](FName Id, EAssetDoctorSeverity Severity, bool bAutoFix, FText Title, FText Why)
	{
		FAssetDoctorRuleInfo& Rule = Rules.AddDefaulted_GetRef();
		Rule.bDeep = bDeep;
		Rule.Id = Id;
		Rule.Severity = Severity;
		Rule.bAutoFix = bAutoFix;
		Rule.Title = MoveTemp(Title);
		Rule.Why = MoveTemp(Why);
	};

	Add(AssetDoctorRules::NameAffix, EAssetDoctorSeverity::Warning, true,
		Tr(TEXT("Naming · Type prefix / suffix"), TEXT("命名 · 类型前缀 / 后缀")),
		Tr(TEXT("Names start with a type prefix so search and filters can be trusted: SM_ meshes, T_ textures, BP_ Blueprints..."),
			TEXT("名字以类型前缀开头，搜索和筛选才靠得住：SM_ 网格、T_ 贴图、BP_ 蓝图…")));
	Add(AssetDoctorRules::NameSeparators, EAssetDoctorSeverity::Warning, true,
		Tr(TEXT("Naming · Separators"), TEXT("命名 · 分隔符")),
		Tr(TEXT("Words are separated by a single underscore. Hyphens, spaces and doubled underscores become one \"_\"."),
			TEXT("只用下划线分隔，连字符、空格、连续下划线统一成一个 _。")));
	Add(AssetDoctorRules::NameCasing, EAssetDoctorSeverity::Warning, true,
		Tr(TEXT("Naming · Capitalized words"), TEXT("命名 · 单词首字母大写")),
		Tr(TEXT("Every word between underscores starts with a capital letter, so the whole team writes names the same way."),
			TEXT("每个下划线分隔的单词以大写开头，全队写法一致。")));
	Add(AssetDoctorRules::NameCharacters, EAssetDoctorSeverity::Error, false,
		Tr(TEXT("Naming · Non-English characters"), TEXT("命名 · 非英文字符")),
		Tr(TEXT("Asset names with non-English characters can break cooking, source control and command line tools on other machines."),
			TEXT("资产名里有中文等非英文字符，换一台机器打包、走版本控制或命令行工具时容易出错。")));
	Add(AssetDoctorRules::FolderCharacters, EAssetDoctorSeverity::Error, false,
		Tr(TEXT("Folder · Illegal characters"), TEXT("文件夹 · 非法字符")),
		Tr(TEXT("Folder names use letters, digits and underscores only. Spaces and non-English characters cause trouble in packaging, source control and command lines."),
			TEXT("文件夹名只用字母、数字、下划线。空格和中文会在打包、版本控制、命令行里出问题。")));
	Add(AssetDoctorRules::FolderCasing, EAssetDoctorSeverity::Warning, false,
		Tr(TEXT("Folder · Capitalized name"), TEXT("文件夹 · 首字母大写")),
		Tr(TEXT("Folder names start with a capital letter or a digit."), TEXT("文件夹名以大写字母或数字开头。")));
	Add(AssetDoctorRules::FolderDisallowed, EAssetDoctorSeverity::Warning, false,
		Tr(TEXT("Folder · Disallowed name"), TEXT("文件夹 · 禁用的名字")),
		Tr(TEXT("This folder name is on the project's disallowed list. Everything is an asset, so a folder called \"Assets\" says nothing."),
			TEXT("这个文件夹名在项目的禁用列表里。所有东西都是资产，叫 Assets 的文件夹等于没分类。")));
	Add(AssetDoctorRules::PathTooLong, EAssetDoctorSeverity::Error, false,
		Tr(TEXT("Location · Path too long"), TEXT("位置 · 路径过长")),
		Tr(TEXT("Long asset paths hit the Windows 260 character limit and make cooking fail."),
			TEXT("资产路径过长，Windows 上容易触发 260 字符限制导致打包失败。")));
	Add(AssetDoctorRules::TopLevelAsset, EAssetDoctorSeverity::Warning, false,
		Tr(TEXT("Location · Asset in the content root"), TEXT("位置 · 资产在内容根目录")),
		Tr(TEXT("Assets belong in a top-level folder. A clean root makes migrating and merging content easier."),
			TEXT("资产应放进顶层文件夹，根目录保持干净，方便迁移和合并。")));
	Add(AssetDoctorRules::MapOutsideMaps, EAssetDoctorSeverity::Warning, false,
		Tr(TEXT("Location · Level outside the maps folder"), TEXT("位置 · 关卡不在关卡文件夹")),
		Tr(TEXT("Levels live under one maps folder so they are easy to find and to list for cooking."),
			TEXT("关卡统一放在关卡文件夹下，好找，也方便配置打包列表。")));
	Add(AssetDoctorRules::TextureNotPowerOfTwo, EAssetDoctorSeverity::Info, false,
		Tr(TEXT("Texture · Size is not a power of two"), TEXT("贴图 · 尺寸不是 2 的幂")),
		Tr(TEXT("Textures that are not a power of two get no mipmaps and cannot stream. UI textures are the usual exception."),
			TEXT("非 2 的幂的贴图不能生成 Mipmap，也不能流送。UI 贴图通常例外。")));
	Add(AssetDoctorRules::TextureTooBig, EAssetDoctorSeverity::Warning, true,
		Tr(TEXT("Texture · Too large"), TEXT("贴图 · 尺寸过大")),
		Tr(TEXT("Oversized textures cost memory and disk space on every platform."), TEXT("超大贴图在所有平台上都占内存和包体。")));
	Add(AssetDoctorRules::TextureSuffix, EAssetDoctorSeverity::Warning, false,
		Tr(TEXT("Texture · Usage suffix"), TEXT("贴图 · 用途后缀")),
		Tr(TEXT("Texture names end with a suffix from the project's list, so everyone can tell what a texture is for: _D, _N, _ORM..."),
			TEXT("贴图名以项目约定的后缀结尾，一眼看出用途：_D、_N、_ORM…")));

	Add(AssetDoctorRules::TextureNormalMap, EAssetDoctorSeverity::Warning, true,
		Tr(TEXT("Texture · Normal map settings"), TEXT("贴图 · 法线贴图设置")),
		Tr(TEXT("A normal map with the wrong compression or with sRGB on shades wrong: lighting looks flat or blotchy."),
			TEXT("法线贴图的压缩设置不对或开着 sRGB，光照会发平、出色块。")));
	Add(AssetDoctorRules::TextureLinear, EAssetDoctorSeverity::Warning, true,
		Tr(TEXT("Texture · Data texture with sRGB on"), TEXT("贴图 · 数据贴图开着 sRGB")),
		Tr(TEXT("Roughness, masks and packed maps store numbers, not colors. With sRGB on the values are bent and materials look wrong."),
			TEXT("粗糙度、遮罩、合并通道贴图存的是数值不是颜色，开着 sRGB 数值会被扭曲，材质效果不对。")));
	Add(AssetDoctorRules::MeshNoLODs, EAssetDoctorSeverity::Warning, false,
		Tr(TEXT("Static Mesh · Dense mesh without LODs"), TEXT("静态网格 · 高面数没有 LOD")),
		Tr(TEXT("A dense mesh without LODs or Nanite is drawn at full detail at any distance."),
			TEXT("高面数网格没有 LOD 也没开 Nanite，再远也按满面数渲染。")));
	Add(AssetDoctorRules::FolderEmpty, EAssetDoctorSeverity::Info, true,
		Tr(TEXT("Folder · Empty"), TEXT("文件夹 · 空文件夹")),
		Tr(TEXT("Empty folders are clutter, and they come back from source control for everyone."),
			TEXT("空文件夹是杂物，还会通过版本控制同步给所有人。")));
	Add(AssetDoctorRules::Unreferenced, EAssetDoctorSeverity::Info, false,
		Tr(TEXT("Usage · Not referenced by any asset"), TEXT("使用 · 没有被任何资产引用")),
		Tr(TEXT("Possibly unused. Assets loaded from C++, config files or by path are not referenced by other assets either, so review before deleting."),
			TEXT("可能没在用。但由 C++、配置文件或路径加载的资产同样查不到引用，删除前要确认。")));
	Add(AssetDoctorRules::BrokenReference, EAssetDoctorSeverity::Error, false,
		Tr(TEXT("Usage · References something that no longer exists"), TEXT("使用 · 引用了已经不存在的资产")),
		Tr(TEXT("The referenced asset was deleted, moved without fixing redirectors, or belongs to a plugin that is not enabled. The slot is empty at runtime and cooking logs errors."),
			TEXT("被引用的资产已删除、移动后没修重定向器，或属于没启用的插件。运行时这个位置是空的，打包时会报错。")));

	bDeep = true;
	Add(AssetDoctorRules::BlueprintCompile, EAssetDoctorSeverity::Error, false,
		Tr(TEXT("Blueprint · Does not compile cleanly"), TEXT("蓝图 · 编译有问题")),
		Tr(TEXT("Blueprints with compile errors break at runtime and can fail the cook. Warnings usually point at real mistakes."),
			TEXT("编译报错的蓝图运行时会出问题，还可能导致打包失败。警告通常也指向真实的错误。")));
	Add(AssetDoctorRules::BlueprintLooseNodes, EAssetDoctorSeverity::Info, false,
		Tr(TEXT("Blueprint · Loose nodes"), TEXT("蓝图 · 游离节点")),
		Tr(TEXT("Nodes connected to nothing do nothing. They are leftovers that confuse the next reader."),
			TEXT("没有任何连线的节点不会执行，是残留物，会误导后来看图的人。")));
	Add(AssetDoctorRules::BlueprintFunctionSize, EAssetDoctorSeverity::Warning, false,
		Tr(TEXT("Blueprint · Function too big"), TEXT("蓝图 · 函数过大")),
		Tr(TEXT("Big functions are hard to read and to debug. Split them into smaller ones."),
			TEXT("函数太大难读也难调试，拆成几个小函数。")));
	Add(AssetDoctorRules::BlueprintFunctionDescription, EAssetDoctorSeverity::Info, false,
		Tr(TEXT("Blueprint · Public function without description"), TEXT("蓝图 · 公开函数没有描述")),
		Tr(TEXT("Other people call public functions. A description tells them what it does without opening the graph."),
			TEXT("公开函数是给别人调用的，有描述别人不用点进去就知道它做什么。")));
	Add(AssetDoctorRules::BlueprintVariableTooltip, EAssetDoctorSeverity::Info, false,
		Tr(TEXT("Blueprint · Editable variable without tooltip"), TEXT("蓝图 · 可编辑变量没有提示")),
		Tr(TEXT("Instance-editable variables show up in the Details panel for designers. A tooltip tells them what the value does."),
			TEXT("可编辑变量会出现在细节面板里给设计师调，有提示他们才知道这个值的作用。")));
	Add(AssetDoctorRules::MeshLightmapUVs, EAssetDoctorSeverity::Warning, false,
		Tr(TEXT("Static Mesh · Lightmap UVs"), TEXT("静态网格 · 光照 UV")),
		Tr(TEXT("Missing, overlapping or wrapping lightmap UVs give broken baked lighting."),
			TEXT("光照 UV 缺失、重叠或越界，烘焙出的光照会出错。")));
	Add(AssetDoctorRules::SoundSampleRate, EAssetDoctorSeverity::Warning, false,
		Tr(TEXT("Sound · Sample rate"), TEXT("音频 · 采样率")),
		Tr(TEXT("Sound waves use one of the project's sample rates, so quality and memory stay predictable."),
			TEXT("音频使用项目约定的采样率，音质和内存才可控。")));

	auto SetFix = [&Rules](FName Id, FText HowToFix)
	{
		if (FAssetDoctorRuleInfo* Rule = Rules.FindByPredicate([Id](const FAssetDoctorRuleInfo& Candidate) { return Candidate.Id == Id; }))
		{
			Rule->HowToFix = MoveTemp(HowToFix);
		}
	};
	const FText RenameFolder = Tr(TEXT("Rename the folder in the Content Browser, then fix up redirectors on its parent folder."),
		TEXT("在内容浏览器里给文件夹改名，再对上级文件夹执行“修复重定向器”。"));
	const FText MoveAsset = Tr(TEXT("Drag the asset to the right folder in the Content Browser and choose Move Here."),
		TEXT("在内容浏览器里把资产拖到合适的文件夹，选“移动到此处”。"));
	SetFix(AssetDoctorRules::NameCharacters, Tr(TEXT("Rename the asset using English letters, digits and underscores."), TEXT("用英文字母、数字、下划线给资产改名。")));
	SetFix(AssetDoctorRules::FolderCharacters, RenameFolder);
	SetFix(AssetDoctorRules::FolderCasing, RenameFolder);
	SetFix(AssetDoctorRules::FolderDisallowed, Tr(TEXT("Move the content into folders named after what it is, then delete this one."), TEXT("把里面的内容按用途移到别的文件夹，再删掉这个文件夹。")));
	SetFix(AssetDoctorRules::PathTooLong, Tr(TEXT("Shorten the asset name or move it to a shallower folder."), TEXT("缩短资产名，或移到层级更浅的文件夹。")));
	SetFix(AssetDoctorRules::TopLevelAsset, MoveAsset);
	SetFix(AssetDoctorRules::MapOutsideMaps, MoveAsset);
	SetFix(AssetDoctorRules::TextureNotPowerOfTwo, Tr(TEXT("Resize the source image to a power of two (256, 512, 1024...) and reimport. For UI textures, set Texture Group to UI and they are no longer reported."),
		TEXT("把源图改成 2 的幂（256、512、1024…）后重新导入。UI 贴图把“纹理组”设成 UI 就不再报。")));
	SetFix(AssetDoctorRules::TextureTooBig, Tr(TEXT("Shrink the source image, or set Maximum Texture Size in the texture editor."), TEXT("缩小源图，或在贴图编辑器里设置“最大纹理尺寸”。")));
	SetFix(AssetDoctorRules::TextureSuffix, Tr(TEXT("Rename the texture so it ends with the suffix for its usage."), TEXT("给贴图改名，以对应用途的后缀结尾。")));
	SetFix(AssetDoctorRules::MeshNoLODs, Tr(TEXT("Open the static mesh and enable Nanite, or pick a LOD Group in LOD Settings."), TEXT("打开静态网格，启用 Nanite，或在“LOD 设置”里选一个 LOD 组。")));
	SetFix(AssetDoctorRules::FolderEmpty, Tr(TEXT("Delete the folder in the Content Browser."), TEXT("在内容浏览器里删掉这个文件夹。")));
	SetFix(AssetDoctorRules::Unreferenced, Tr(TEXT("Right-click the asset > Reference Viewer to double-check, then delete it or ignore it here."), TEXT("右键资产 →“引用查看器”再确认一次，然后删除，或在这里忽略。")));
	SetFix(AssetDoctorRules::BrokenReference, Tr(TEXT("Open the asset, assign the missing reference again or clear it, then save. If the content comes from a plugin, enable that plugin."),
		TEXT("打开资产，把丢失的引用重新指定或清空，然后保存。如果内容来自某个插件，启用该插件。")));
	SetFix(AssetDoctorRules::BlueprintCompile, Tr(TEXT("Open the Blueprint, click Compile and resolve the messages in the Compiler Results."), TEXT("打开蓝图点“编译”，按“编译器结果”里的信息逐条解决。")));
	SetFix(AssetDoctorRules::BlueprintLooseNodes, Tr(TEXT("Open the Blueprint and delete the unconnected nodes, or wire them up."), TEXT("打开蓝图，删掉没连线的节点，或把它们接上。")));
	SetFix(AssetDoctorRules::BlueprintFunctionSize, Tr(TEXT("Select part of the function's nodes, right-click and choose Collapse to Function."), TEXT("选中函数里的一部分节点，右键“折叠到函数”。")));
	SetFix(AssetDoctorRules::BlueprintFunctionDescription, Tr(TEXT("Select the function in My Blueprint and fill in Description in the Details panel."), TEXT("在“我的蓝图”里选中函数，在细节面板填“描述”。")));
	SetFix(AssetDoctorRules::BlueprintVariableTooltip, Tr(TEXT("Select the variable and fill in Tooltip in the Details panel, or turn off Instance Editable."), TEXT("选中变量，在细节面板填“提示文本”，或关掉“可编辑实例”。")));
	SetFix(AssetDoctorRules::MeshLightmapUVs, Tr(TEXT("Turn on Generate Lightmap UVs in the static mesh's build settings, or author a second UV channel without overlaps."), TEXT("在静态网格的构建设置里打开“生成光照贴图 UV”，或自己做一套不重叠的第二 UV。")));
	SetFix(AssetDoctorRules::SoundSampleRate, Tr(TEXT("Resample the source file and reimport."), TEXT("把源文件重采样后重新导入。")));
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

	const UAssetDoctorOneSettings* Settings = GetDefault<UAssetDoctorOneSettings>();
	const TArray<FString> Excluded = GetExcludedFolders(*Settings);
	const TSet<FString> Ignored(Settings->IgnoredAssets);

	for (FAssetData& Asset : Found)
	{
		if (!IsSkipped(Asset, Excluded, Ignored))
		{
			OutAssets.Add(MoveTemp(Asset));
		}
	}
}

FAssetDoctorReport FAssetDoctorScanner::Scan(const TArray<FAssetData>& Assets, const TArray<FString>& Folders)
{
	const double StartTime = FPlatformTime::Seconds();
	const UAssetDoctorOneSettings* Settings = GetDefault<UAssetDoctorOneSettings>();
	IAssetRegistry& Registry = GetRegistry();

	// Naming setup
	std::vector<FCoreRule> NameRules;
	std::vector<FCoreString> KnownPrefixes;
	std::vector<FCoreString> KnownSuffixes;
	for (const FAssetDoctorNamingRule& Rule : Settings->NamingRules)
	{
		if (Rule.AssetClass.IsNull())
		{
			continue;
		}
		NameRules.push_back({ ToCore(Rule.AssetClass.ToString()), ToCore(Rule.ParentClass.ToString()), ToCore(Rule.Prefix), ToCore(Rule.Suffix) });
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

	// Path setup
	AssetDoctor::FPathOptions PathOptions;
	PathOptions.bFolderCharacters = Settings->bCheckFolderCharacters;
	PathOptions.bFolderPascalCase = Settings->bCheckFolderPascalCase;
	PathOptions.bNoTopLevelAssets = Settings->bNoTopLevelAssets;
	PathOptions.bMapsInMapsFolder = !Settings->MapsFolderName.IsEmpty();
	PathOptions.MaxPathLength = Settings->MaxPathLength > 0 ? std::size_t(Settings->MaxPathLength) : 0;
	const FCoreString MapsFolder = ToCore(Settings->MapsFolderName);
	std::vector<FCoreString> DisallowedFolders;
	for (const FString& Name : Settings->DisallowedFolderNames)
	{
		if (!Name.IsEmpty())
		{
			DisallowedFolders.push_back(ToCore(Name));
		}
	}

	std::vector<FCoreString> TextureSuffixes;
	for (const FString& Suffix : Settings->AllowedTextureSuffixes)
	{
		AddAffix(TextureSuffixes, Suffix);
	}

	std::vector<FCoreString> NormalSuffixes;
	for (const FString& Suffix : Settings->NormalMapSuffixes)
	{
		AddAffix(NormalSuffixes, Suffix);
	}
	std::vector<FCoreString> LinearSuffixes;
	for (const FString& Suffix : Settings->LinearTextureSuffixes)
	{
		AddAffix(LinearSuffixes, Suffix);
	}

	const TArray<FString> Excluded = GetExcludedFolders(*Settings);
	const TSet<FString> Ignored(Settings->IgnoredAssets);

	// Most assets share a handful of class / parent combinations: match the rules once per combination.
	TMap<FString, TSharedRef<std::vector<std::size_t>>> MatchCache;

	// Only worth a progress dialog when the scope is huge.
	TUniquePtr<FScopedSlowTask> SlowTask;
	if (Assets.Num() > 20000)
	{
		SlowTask = MakeUnique<FScopedSlowTask>(float(Assets.Num()), Tr(TEXT("Checking assets..."), TEXT("正在检查资产…")));
		SlowTask->MakeDialog();
	}
	int32 NumVisited = 0;

	FAssetDoctorReport Report;
	TMap<FTopLevelAssetPath, FChainRef> ChainCache;
	const FChainRef NoParent = MakeShared<FClassChain>();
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
		if (IsSkipped(Asset, Excluded, Ignored))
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
		// The engine names a level's built data after the level ("Map_BuiltData") and finds it by that name.
		if (Asset.AssetClassPath != MapBuildDataClass)
		{
			const FChainRef AssetChain = GetClassChain(Registry, Asset.AssetClassPath, ChainCache);

			// Blueprint-like assets carry their parent class as a registry tag.
			FChainRef ParentChain = NoParent;
			FString ParentExportPath;
			if (Asset.GetTagValue(FBlueprintTags::ParentClassPath, ParentExportPath) && !ParentExportPath.IsEmpty())
			{
				const FString ParentPath = FPackageName::ExportTextPathToObjectPath(ParentExportPath);
				ParentChain = GetClassChain(Registry, FTopLevelAssetPath(FStringView(ParentPath)), ChainCache);
			}

			const FString MatchKey = Asset.AssetClassPath.ToString() + TEXT("|") + ParentExportPath;
			const TSharedRef<std::vector<std::size_t>>* Matched = MatchCache.Find(MatchKey);
			if (!Matched)
			{
				Matched = &MatchCache.Add(MatchKey, MakeShared<std::vector<std::size_t>>(AssetDoctor::MatchRules<TCHAR>(*AssetChain, *ParentChain, NameRules)));
			}

			const AssetDoctor::TNameCheck<TCHAR> Check = AssetDoctor::CheckName<TCHAR>(
				ToCore(Name), NameRules, **Matched, KnownPrefixes, KnownSuffixes, BodyOptions);
			if (!Check.bCompliant)
			{
				// One issue per asset, filed under the most important reason; the suggested name fixes all of them at once.
				const FName RuleId = (Check.Changes & AssetDoctor::NameChange_Affix) ? AssetDoctorRules::NameAffix
					: (Check.Changes & AssetDoctor::NameChange_Separators) ? AssetDoctorRules::NameSeparators
					: AssetDoctorRules::NameCasing;
				AddAssetIssue(RuleId).SuggestedName = FromCore(Check.Suggested);
			}
		}

		if (Settings->bCheckAssetNameCharacters)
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
		const FCoreString CorePath = ToCore(PackagePath);
		const bool bIsMap = Asset.AssetClassPath == WorldClass;
		for (AssetDoctor::ELocationIssue Location : AssetDoctor::CheckLocation<TCHAR>(CorePath, ToCore(Name), bIsMap, PathOptions, MapsFolder))
		{
			switch (Location)
			{
			case AssetDoctor::ELocationIssue::PathTooLong:
			{
				const int32 Length = PackagePath.Len() + 1 + Name.Len();
				AddAssetIssue(AssetDoctorRules::PathTooLong, FText::Format(
					Tr(TEXT("{0} characters, {1} over the limit"), TEXT("路径 {0} 字符，超出 {1}")), Length, Length - Settings->MaxPathLength));
				break;
			}
			case AssetDoctor::ELocationIssue::TopLevelAsset:
				AddAssetIssue(AssetDoctorRules::TopLevelAsset, Tr(TEXT("Move it into a top-level folder"), TEXT("移到一个顶层文件夹里")));
				break;
			case AssetDoctor::ELocationIssue::MapOutsideMaps:
				AddAssetIssue(AssetDoctorRules::MapOutsideMaps, FText::Format(
					Tr(TEXT("Move it under a folder named {0}"), TEXT("移到名为 {0} 的文件夹下")), FText::FromString(Settings->MapsFolderName)));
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
			for (AssetDoctor::EFolderIssue FolderIssue : AssetDoctor::CheckFolderName<TCHAR>(Folder.Name, PathOptions, DisallowedFolders))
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
			if (!AssetDoctor::HasAllowedSuffix<TCHAR>(ToCore(Name), TextureSuffixes))
			{
				AddAssetIssue(AssetDoctorRules::TextureSuffix, FText::Format(
					Tr(TEXT("Should end with one of: {0}"), TEXT("应以这些后缀之一结尾：{0}")), FText::FromString(FString::Join(Settings->AllowedTextureSuffixes, TEXT(" ")))));
			}

			// Settings that must agree with what the name says the texture is. Only judged when the registry knows the setting.
			FString Compression;
			FString SRGBValue;
			const bool bHasCompression = Asset.GetTagValue(CompressionTag, Compression);
			const bool bSRGBOn = Asset.GetTagValue(SRGBTag, SRGBValue) && SRGBValue.Equals(TEXT("True"), ESearchCase::IgnoreCase);
			const FCoreString CoreName = ToCore(Name);
			if (AssetDoctor::EndsWithAny<TCHAR>(CoreName, NormalSuffixes))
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
			else if (bSRGBOn && AssetDoctor::EndsWithAny<TCHAR>(CoreName, LinearSuffixes))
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
				if (Settings->bCheckTexturePowerOfTwo && !bUITexture && (!AssetDoctor::IsPowerOfTwo(Width) || !AssetDoctor::IsPowerOfTwo(Height)))
				{
					AddAssetIssue(AssetDoctorRules::TextureNotPowerOfTwo, Size);
				}
				// The source may be larger as long as "Maximum Texture Size" caps what gets built. That cap is also the fix:
				// nothing is lost, the source image stays as it is.
				FString CapValue;
				Asset.GetTagValue(MaxTextureSizeTag, CapValue);
				const int32 Cap = FCString::Atoi(*CapValue);
				const bool bCapped = Cap > 0 && Cap <= Settings->MaxTextureSize;
				if (Settings->MaxTextureSize > 0 && !bCapped && (Width > Settings->MaxTextureSize || Height > Settings->MaxTextureSize))
				{
					FAssetDoctorIssue& TooBig = AddAssetIssue(AssetDoctorRules::TextureTooBig, FText::Format(
						Tr(TEXT("{0}, the limit is {1}"), TEXT("{0}，上限 {1}")), Size, Settings->MaxTextureSize));
					TooBig.FixLabel = FText::Format(Tr(TEXT("Set Maximum Texture Size to {0}"), TEXT("把“最大纹理尺寸”设为 {0}")), Settings->MaxTextureSize);
				}
			}
		}

		// ---- Static meshes ----
		if (Settings->MaxTrianglesWithoutLODs > 0 && Asset.AssetClassPath == StaticMeshClass)
		{
			FString Triangles;
			FString LODs;
			FString NaniteValue;
			if (Asset.GetTagValue(TrianglesTag, Triangles) && Asset.GetTagValue(LODsTag, LODs))
			{
				const int32 NumTriangles = FCString::Atoi(*Triangles);
				const bool bNanite = Asset.GetTagValue(NaniteTag, NaniteValue) && NaniteValue.Equals(TEXT("True"), ESearchCase::IgnoreCase);
				if (NumTriangles > Settings->MaxTrianglesWithoutLODs && FCString::Atoi(*LODs) <= 1 && !bNanite)
				{
					AddAssetIssue(AssetDoctorRules::MeshNoLODs, FText::Format(
						Tr(TEXT("{0} triangles, a single LOD, Nanite off"), TEXT("{0} 个三角面，只有 1 级 LOD，未开 Nanite")), NumTriangles));
				}
			}
		}

		// ---- Usage ----
		if (Settings->bCheckUnreferenced && !bIsMap)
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

		if (Settings->bCheckBrokenReferences)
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
	if (Settings->bCheckEmptyFolders && !Registry.IsLoadingAssets())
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
					|| Excluded.ContainsByPredicate([&SubFolder](const FString& ExcludedFolder) { return IsInFolder(SubFolder, ExcludedFolder); })
					|| EmptyRoots.ContainsByPredicate([&SubFolder](const FString& Root) { return IsInFolder(SubFolder, Root); })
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

	RemoveIgnoredIssues(Report);

	Report.Seconds = FPlatformTime::Seconds() - StartTime;
	UE_LOG(LogAssetDoctor, Log, TEXT("Scan: %d assets, %d issues, %d rule combinations, %.3f s"), Report.NumAssets, Report.Issues.Num(), MatchCache.Num(), Report.Seconds);
	return Report;
}

FString FAssetDoctorScanner::MakeIgnoreKey(const FAssetDoctorIssue& Issue)
{
	return Issue.RuleId.ToString() + TEXT("|") + (Issue.IsFolderIssue() ? Issue.FolderPath : Issue.Asset.PackageName.ToString());
}

void FAssetDoctorScanner::RemoveIgnoredIssues(FAssetDoctorReport& Report)
{
	const TArray<FString>& IgnoredList = GetDefault<UAssetDoctorOneSettings>()->IgnoredIssues;
	if (IgnoredList.Num() == 0)
	{
		return;
	}
	const TSet<FString> IgnoredKeys(IgnoredList);
	Report.Issues.RemoveAll([&IgnoredKeys](const FAssetDoctorIssue& Issue) { return IgnoredKeys.Contains(MakeIgnoreKey(Issue)); });

	RecountAssetsWithIssues(Report);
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
				Texture->MaxTextureSize = GetDefault<UAssetDoctorOneSettings>()->MaxTextureSize;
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
	for (const FAssetDoctorRuleInfo& Rule : Rules)
	{
		Counts[int32(Rule.Severity)] += CountByRule.FindRef(Rule.Id);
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
				RuleIndex, SeverityClass[int32(Rule.Severity)], *EscapeHtml(Rule.Title.ToString()), Count);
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
			RuleIndex, SeverityClass[int32(Rule.Severity)], *EscapeHtml(Rule.Title.ToString()), Issues.Num(),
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
		++Counts[int32(Rule.Severity)];
		++CountByRule.FindOrAdd(Issue.RuleId);
		NumAutoFixable += Issue.CanAutoFix() ? 1 : 0;

		const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("rule"), Issue.RuleId.ToString());
		Object->SetStringField(TEXT("severity"), SeverityName(Rule.Severity));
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

	FString Json;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
	FJsonSerializer::Serialize(Root, Writer);
	return Json;
}
