// Copyright Bullet.S. MIT License.
//
// The built-in standards: one description per standard, and the single source of the rule list, the default
// settings of each standard and (later) the profile editor and the standards catalog.
// Pure C++, no Unreal headers: compiled by the host tests and by the editor module.
//
// Texts are UTF-8 literals with an English and a Chinese version. Rule ids never change: baselines, ignore lists and
// JSON reports refer to them. A standard's id is the prefix of its rule ids ("Texture" for "Texture.TooBig").

#pragma once

#include <algorithm>
#include <cctype>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace AssetDoctor
{
	/** A text in both languages. UTF-8. */
	struct FLabel
	{
		const char* En;
		const char* Zh;
	};

	enum class ESeverity
	{
		Error,   // breaks packaging or store submission
		Warning, // breaks the project's convention
		Info,    // worth a look
	};

	struct FRule
	{
		const char* Id; // "Texture.TooBig"
		/** Position in the rule list (panel groups, report order). Standards group rules, they do not decide the order. */
		int Order;
		ESeverity Severity; // default
		bool bAutoFix;      // issues carry a suggested name or a one-click setting fix
		bool bDeep;         // needs the asset loaded, only runs in a deep scan
		bool bDefaultOn;    // on in the built-in default entry
		FLabel Title;
		FLabel Why;
		/** What the user should do. Empty for rules whose issues the one-click fix handles. */
		FLabel HowToFix;
	};

	enum class EParamKind
	{
		Choice, // one of the options
		Number, // a number: the options are the usual values
		Text,   // a text: the options are the usual values
		List,   // a list of texts: each option is a ready-made list
	};

	struct FParamOption
	{
		const char* Value; // what goes into the profile: "4096", "Epic", "common"
		FLabel Title;
		/** List parameters: what this option stands for. */
		std::vector<std::string> Items;
	};

	struct FParam
	{
		const char* Id; // "maxSize"
		FLabel Title;
		EParamKind Kind;
		std::vector<FParamOption> Options;
		const char* Default; // the Value of one of the options
		/** "Custom" is offered: any number, text or list for Number, Text and List; for Choice a table of the standard's own shape. */
		bool bAllowCustom;
	};

	struct FStandard
	{
		const char* Id; // "Texture"
		FLabel Title;
		std::vector<FRule> Rules;
		std::vector<FParam> Params;
	};

	enum class ERuleLevel
	{
		Off,
		Error,
		Warning,
		Info,
	};

	/** One row of a project's own naming table: assets of AssetClass (and subclasses) carry Prefix and Suffix. */
	struct FNameRow
	{
		std::string AssetClass;  // "/Script/Engine.StaticMesh"
		std::string ParentClass; // Blueprint parent class, empty = any
		std::string Prefix;
		std::string Suffix;
	};

	/** One line of a profile. The default entry of a standard is what a profile gets for a standard it does not mention. */
	struct FEntry
	{
		std::string Standard;
		std::vector<std::string> Folders;      // selector: empty = everywhere
		std::vector<std::string> AssetClasses; // selector: empty = every type
		bool bEnabled = true;
		/** Parameter id -> option value, or the custom number / text. A custom list or table has the value "custom" here and its content below. */
		std::vector<std::pair<std::string, std::string>> Params;
		std::vector<std::pair<std::string, std::vector<std::string>>> Lists; // parameter id -> custom list
		std::vector<FNameRow> NameTable;                         // Naming "scheme" = "custom": the project's own table
		std::vector<std::pair<std::string, ERuleLevel>> Rules;   // rule id -> override; absent = the rule's default
		/** Position in the file's "entries" this entry was read from; -1 = not read from a file (a default or a new row). Saving uses it to keep what the plugin cannot read. */
		int FileIndex = -1;
	};

	inline const std::vector<FStandard>& GetStandards()
	{
		static const std::vector<FStandard> All = {
			{ "Naming", { "Naming", "命名" }, {
				{ "Naming.Affix", 1, ESeverity::Warning, true, false, true,
					{ "Naming · Type prefix / suffix", "命名 · 类型前缀 / 后缀" },
					{ "Names start with a type prefix so search and filters can be trusted: SM_ meshes, T_ textures, BP_ Blueprints...", "名字以类型前缀开头，搜索和筛选才靠得住：SM_ 网格、T_ 贴图、BP_ 蓝图…" },
					{ "", "" } },
				{ "Naming.Separators", 2, ESeverity::Warning, true, false, true,
					{ "Naming · Separators", "命名 · 分隔符" },
					{ "Words are separated by a single underscore. Hyphens, spaces and doubled underscores become one \"_\".", "只用下划线分隔，连字符、空格、连续下划线统一成一个 _。" },
					{ "", "" } },
				{ "Naming.Casing", 3, ESeverity::Warning, true, false, true,
					{ "Naming · Capitalized words", "命名 · 单词首字母大写" },
					{ "Every word between underscores starts with a capital letter, so the whole team writes names the same way.", "每个下划线分隔的单词以大写开头，全队写法一致。" },
					{ "", "" } },
				{ "Naming.Characters", 4, ESeverity::Error, false, false, true,
					{ "Naming · Non-English characters", "命名 · 非英文字符" },
					{ "Asset names with non-English characters can break cooking, source control and command line tools on other machines.", "资产名里有中文等非英文字符，换一台机器打包、走版本控制或命令行工具时容易出错。" },
					{ "Rename the asset using English letters, digits and underscores.", "用英文字母、数字、下划线给资产改名。" } },
			}, {
				{ "scheme", { "Scheme", "方案" }, EParamKind::Choice, {
					{ "Epic", { "Epic official", "Epic 官方" }, {} },
					{ "EpicAllar", { "Epic + community (Allar)", "Epic + 社区（Allar）" }, {} },
				}, "Epic", true },
				{ "legacyPrefixes", { "Old prefixes", "旧前缀" }, EParamKind::List, {
					{ "common", { "Common old prefixes", "常见旧前缀" }, { "S_", "SKM_", "BPI_", "TBP_", "NS_", "NE_", "SW_", "TEX_", "MAT_" } },
					{ "none", { "None", "无" }, {  } },
				}, "common", true },
			} },
			{ "Folder", { "Folders", "文件夹" }, {
				{ "Folder.Characters", 5, ESeverity::Error, false, false, true,
					{ "Folder · Illegal characters", "文件夹 · 非法字符" },
					{ "Folder names use letters, digits and underscores only. Spaces and non-English characters cause trouble in packaging, source control and command lines.", "文件夹名只用字母、数字、下划线。空格和中文会在打包、版本控制、命令行里出问题。" },
					{ "Rename the folder in the Content Browser, then fix up redirectors on its parent folder.", "在内容浏览器里给文件夹改名，再对上级文件夹执行“修复重定向器”。" } },
				{ "Folder.Casing", 6, ESeverity::Warning, false, false, true,
					{ "Folder · Capitalized name", "文件夹 · 首字母大写" },
					{ "Folder names start with a capital letter or a digit.", "文件夹名以大写字母或数字开头。" },
					{ "Rename the folder in the Content Browser, then fix up redirectors on its parent folder.", "在内容浏览器里给文件夹改名，再对上级文件夹执行“修复重定向器”。" } },
				{ "Folder.Disallowed", 7, ESeverity::Warning, false, false, true,
					{ "Folder · Disallowed name", "文件夹 · 禁用的名字" },
					{ "This folder name is on the project's disallowed list. Everything is an asset, so a folder called \"Assets\" says nothing.", "这个文件夹名在项目的禁用列表里。所有东西都是资产，叫 Assets 的文件夹等于没分类。" },
					{ "Move the content into folders named after what it is, then delete this one.", "把里面的内容按用途移到别的文件夹，再删掉这个文件夹。" } },
				{ "Folder.Empty", 17, ESeverity::Info, true, false, true,
					{ "Folder · Empty", "文件夹 · 空文件夹" },
					{ "Empty folders are clutter, and they come back from source control for everyone.", "空文件夹是杂物，还会通过版本控制同步给所有人。" },
					{ "Delete the folder in the Content Browser.", "在内容浏览器里删掉这个文件夹。" } },
			}, {
				{ "disallowedNames", { "Disallowed names", "禁用名" }, EParamKind::List, {
					{ "common", { "Common (Assets, Asset)", "常用（Assets、Asset）" }, { "Assets", "Asset" } },
					{ "none", { "None", "无" }, {  } },
				}, "common", true },
			} },
			{ "Location", { "Location", "位置" }, {
				{ "Location.PathTooLong", 8, ESeverity::Error, false, false, true,
					{ "Location · Path too long", "位置 · 路径过长" },
					{ "Long asset paths hit the Windows 260 character limit and make cooking fail.", "资产路径过长，Windows 上容易触发 260 字符限制导致打包失败。" },
					{ "Shorten the asset name or move it to a shallower folder.", "缩短资产名，或移到层级更浅的文件夹。" } },
				{ "Location.TopLevel", 9, ESeverity::Warning, false, false, true,
					{ "Location · Asset in the content root", "位置 · 资产在内容根目录" },
					{ "Assets belong in a top-level folder. A clean root makes migrating and merging content easier.", "资产应放进顶层文件夹，根目录保持干净，方便迁移和合并。" },
					{ "Drag the asset to the right folder in the Content Browser and choose Move Here.", "在内容浏览器里把资产拖到合适的文件夹，选“移动到此处”。" } },
				{ "Location.Maps", 10, ESeverity::Warning, false, false, true,
					{ "Location · Level outside the maps folder", "位置 · 关卡不在关卡文件夹" },
					{ "Levels live under one maps folder so they are easy to find and to list for cooking.", "关卡统一放在关卡文件夹下，好找，也方便配置打包列表。" },
					{ "Drag the asset to the right folder in the Content Browser and choose Move Here.", "在内容浏览器里把资产拖到合适的文件夹，选“移动到此处”。" } },
			}, {
				{ "maxPathLength", { "Path length limit", "路径上限" }, EParamKind::Number, {
					{ "100", { "100", "100" }, {} },
					{ "140", { "140", "140" }, {} },
					{ "180", { "180", "180" }, {} },
				}, "140", true },
				{ "mapsFolder", { "Maps folder", "关卡文件夹" }, EParamKind::Text, {
					{ "Maps", { "Maps", "Maps" }, {} },
				}, "Maps", true },
			} },
			{ "Texture", { "Textures", "贴图" }, {
				{ "Texture.PowerOfTwo", 11, ESeverity::Info, false, false, true,
					{ "Texture · Size is not a power of two", "贴图 · 尺寸不是 2 的幂" },
					{ "Textures that are not a power of two get no mipmaps and cannot stream. UI textures are the usual exception.", "非 2 的幂的贴图不能生成 Mipmap，也不能流送。UI 贴图通常例外。" },
					{ "Resize the source image to a power of two (256, 512, 1024...) and reimport. For UI textures, set Texture Group to UI and they are no longer reported.", "把源图改成 2 的幂（256、512、1024…）后重新导入。UI 贴图把“纹理组”设成 UI 就不再报。" } },
				{ "Texture.TooBig", 12, ESeverity::Warning, true, false, true,
					{ "Texture · Too large", "贴图 · 尺寸过大" },
					{ "Oversized textures cost memory and disk space on every platform.", "超大贴图在所有平台上都占内存和包体。" },
					{ "Shrink the source image, or set Maximum Texture Size in the texture editor.", "缩小源图，或在贴图编辑器里设置“最大纹理尺寸”。" } },
				{ "Texture.Suffix", 13, ESeverity::Warning, false, false, false,
					{ "Texture · Usage suffix", "贴图 · 用途后缀" },
					{ "Texture names end with a suffix from the project's list, so everyone can tell what a texture is for: _D, _N, _ORM...", "贴图名以项目约定的后缀结尾，一眼看出用途：_D、_N、_ORM…" },
					{ "Rename the texture so it ends with the suffix for its usage.", "给贴图改名，以对应用途的后缀结尾。" } },
				{ "Texture.NormalMap", 14, ESeverity::Warning, true, false, true,
					{ "Texture · Normal map settings", "贴图 · 法线贴图设置" },
					{ "A normal map with the wrong compression or with sRGB on shades wrong: lighting looks flat or blotchy.", "法线贴图的压缩设置不对或开着 sRGB，光照会发平、出色块。" },
					{ "", "" } },
				{ "Texture.Linear", 15, ESeverity::Warning, true, false, true,
					{ "Texture · Data texture with sRGB on", "贴图 · 数据贴图开着 sRGB" },
					{ "Roughness, masks and packed maps store numbers, not colors. With sRGB on the values are bent and materials look wrong.", "粗糙度、遮罩、合并通道贴图存的是数值不是颜色，开着 sRGB 数值会被扭曲，材质效果不对。" },
					{ "", "" } },
			}, {
				{ "maxSize", { "Largest size", "最大尺寸" }, EParamKind::Number, {
					{ "2048", { "2048", "2048" }, {} },
					{ "4096", { "4096", "4096" }, {} },
					{ "8192", { "8192", "8192" }, {} },
				}, "8192", true },
				{ "suffixes", { "Usage suffixes", "用途后缀表" }, EParamKind::List, {
					{ "common", { "Common suffixes", "常用后缀" }, { "_D", "_N", "_ORM", "_R", "_M", "_AO", "_E", "_H", "_Mask" } },
				}, "common", true },
				{ "normalSuffixes", { "Normal map suffixes", "法线贴图后缀" }, EParamKind::List, {
					{ "common", { "_N, _Normal", "_N、_Normal" }, { "_N", "_Normal" } },
					{ "none", { "None", "无" }, {  } },
				}, "common", true },
				{ "linearSuffixes", { "Data texture suffixes", "数据贴图后缀" }, EParamKind::List, {
					{ "common", { "Common data suffixes", "常用数据后缀" }, { "_ORM", "_ARM", "_MRA", "_RMA", "_R", "_AO", "_Mask", "_Roughness", "_Metallic", "_Height" } },
					{ "none", { "None", "无" }, {  } },
				}, "common", true },
			} },
			{ "StaticMesh", { "Static Mesh", "静态网格" }, {
				{ "StaticMesh.NoLODs", 16, ESeverity::Warning, false, false, true,
					{ "Static Mesh · Dense mesh without LODs", "静态网格 · 高面数没有 LOD" },
					{ "A dense mesh without LODs or Nanite is drawn at full detail at any distance.", "高面数网格没有 LOD 也没开 Nanite，再远也按满面数渲染。" },
					{ "Open the static mesh and enable Nanite, or pick a LOD Group in LOD Settings.", "打开静态网格，启用 Nanite，或在“LOD 设置”里选一个 LOD 组。" } },
				{ "StaticMesh.LightmapUVs", 25, ESeverity::Warning, false, true, true,
					{ "Static Mesh · Lightmap UVs", "静态网格 · 光照 UV" },
					{ "Missing, overlapping or wrapping lightmap UVs give broken baked lighting.", "光照 UV 缺失、重叠或越界，烘焙出的光照会出错。" },
					{ "Turn on Generate Lightmap UVs in the static mesh's build settings, or author a second UV channel without overlaps.", "在静态网格的构建设置里打开“生成光照贴图 UV”，或自己做一套不重叠的第二 UV。" } },
			}, {
				{ "maxTrianglesWithoutLODs", { "Triangle limit without LODs", "无 LOD 面数上限" }, EParamKind::Number, {
					{ "20000", { "20,000", "2 万" }, {} },
					{ "50000", { "50,000", "5 万" }, {} },
					{ "100000", { "100,000", "10 万" }, {} },
				}, "50000", true },
			} },
			{ "Usage", { "Usage", "引用" }, {
				{ "Usage.Unreferenced", 18, ESeverity::Info, false, false, false,
					{ "Usage · Not referenced by any asset", "使用 · 没有被任何资产引用" },
					{ "Possibly unused. Assets loaded from C++, config files or by path are not referenced by other assets either, so review before deleting.", "可能没在用。但由 C++、配置文件或路径加载的资产同样查不到引用，删除前要确认。" },
					{ "Right-click the asset > Reference Viewer to double-check, then delete it or ignore it here.", "右键资产 →“引用查看器”再确认一次，然后删除，或在这里忽略。" } },
				{ "Usage.BrokenReference", 19, ESeverity::Error, false, false, true,
					{ "Usage · References something that no longer exists", "使用 · 引用了已经不存在的资产" },
					{ "The referenced asset was deleted, moved without fixing redirectors, or belongs to a plugin that is not enabled. The slot is empty at runtime and cooking logs errors.", "被引用的资产已删除、移动后没修重定向器，或属于没启用的插件。运行时这个位置是空的，打包时会报错。" },
					{ "Open the asset, assign the missing reference again or clear it, then save. If the content comes from a plugin, enable that plugin.", "打开资产，把丢失的引用重新指定或清空，然后保存。如果内容来自某个插件，启用该插件。" } },
			}, {
			} },
			{ "Blueprint", { "Blueprint", "蓝图" }, {
				{ "Blueprint.Compile", 20, ESeverity::Error, false, true, true,
					{ "Blueprint · Does not compile cleanly", "蓝图 · 编译有问题" },
					{ "Blueprints with compile errors break at runtime and can fail the cook. Warnings usually point at real mistakes.", "编译报错的蓝图运行时会出问题，还可能导致打包失败。警告通常也指向真实的错误。" },
					{ "Open the Blueprint, click Compile and resolve the messages in the Compiler Results.", "打开蓝图点“编译”，按“编译器结果”里的信息逐条解决。" } },
				{ "Blueprint.LooseNodes", 21, ESeverity::Info, false, true, true,
					{ "Blueprint · Loose nodes", "蓝图 · 游离节点" },
					{ "Nodes connected to nothing do nothing. They are leftovers that confuse the next reader.", "没有任何连线的节点不会执行，是残留物，会误导后来看图的人。" },
					{ "Open the Blueprint and delete the unconnected nodes, or wire them up.", "打开蓝图，删掉没连线的节点，或把它们接上。" } },
				{ "Blueprint.FunctionSize", 22, ESeverity::Warning, false, true, true,
					{ "Blueprint · Function too big", "蓝图 · 函数过大" },
					{ "Big functions are hard to read and to debug. Split them into smaller ones.", "函数太大难读也难调试，拆成几个小函数。" },
					{ "Select part of the function's nodes, right-click and choose Collapse to Function.", "选中函数里的一部分节点，右键“折叠到函数”。" } },
				{ "Blueprint.FunctionDescription", 23, ESeverity::Info, false, true, true,
					{ "Blueprint · Public function without description", "蓝图 · 公开函数没有描述" },
					{ "Other people call public functions. A description tells them what it does without opening the graph.", "公开函数是给别人调用的，有描述别人不用点进去就知道它做什么。" },
					{ "Select the function in My Blueprint and fill in Description in the Details panel.", "在“我的蓝图”里选中函数，在细节面板填“描述”。" } },
				{ "Blueprint.VariableTooltip", 24, ESeverity::Info, false, true, true,
					{ "Blueprint · Editable variable without tooltip", "蓝图 · 可编辑变量没有提示" },
					{ "Instance-editable variables show up in the Details panel for designers. A tooltip tells them what the value does.", "可编辑变量会出现在细节面板里给设计师调，有提示他们才知道这个值的作用。" },
					{ "Select the variable and fill in Tooltip in the Details panel, or turn off Instance Editable.", "选中变量，在细节面板填“提示文本”，或关掉“可编辑实例”。" } },
			}, {
				{ "maxFunctionNodes", { "Function node limit", "函数节点上限" }, EParamKind::Number, {
					{ "30", { "30", "30" }, {} },
					{ "50", { "50", "50" }, {} },
					{ "100", { "100", "100" }, {} },
				}, "50", true },
			} },
			{ "Sound", { "Sound", "音频" }, {
				{ "Sound.SampleRate", 26, ESeverity::Warning, false, true, true,
					{ "Sound · Sample rate", "音频 · 采样率" },
					{ "Sound waves use one of the project's sample rates, so quality and memory stay predictable.", "音频使用项目约定的采样率，音质和内存才可控。" },
					{ "Resample the source file and reimport.", "把源文件重采样后重新导入。" } },
			}, {
				{ "sampleRates", { "Allowed sample rates", "允许的采样率" }, EParamKind::List, {
					{ "44k48k", { "44.1k + 48k", "44.1k + 48k" }, { "44100", "48000" } },
					{ "common", { "22.05k + 44.1k + 48k", "22.05k + 44.1k + 48k" }, { "22050", "44100", "48000" } },
				}, "common", true },
			} },
		};
		return All;
	}

	inline const FStandard* FindStandard(const std::string& Id)
	{
		for (const FStandard& Standard : GetStandards())
		{
			if (Id == Standard.Id)
			{
				return &Standard;
			}
		}
		return nullptr;
	}

	/** The rule with this id; null when there is none. bIgnoreCase: "texture.toobig" finds "Texture.TooBig", for ids a person typed. */
	inline const FRule* FindRule(const std::string& Id, bool bIgnoreCase = false)
	{
		auto Same = [bIgnoreCase](const std::string& A, const char* B)
		{
			return bIgnoreCase
				? A.size() == std::strlen(B) && std::equal(A.begin(), A.end(), B, [](char X, char Y) { return std::tolower(static_cast<unsigned char>(X)) == std::tolower(static_cast<unsigned char>(Y)); })
				: A == B;
		};
		for (const FStandard& Standard : GetStandards())
		{
			for (const FRule& Rule : Standard.Rules)
			{
				if (Same(Id, Rule.Id))
				{
					return &Rule;
				}
			}
		}
		return nullptr;
	}

	/** "Texture.TooBig" -> "Texture". */
	inline std::string StandardIdOfRule(const std::string& RuleId)
	{
		return RuleId.substr(0, RuleId.find('.'));
	}

	/** Every rule of every standard, in the order the panel and the reports list them. */
	inline std::vector<const FRule*> RulesInListOrder()
	{
		std::vector<const FRule*> Rules;
		for (const FStandard& Standard : GetStandards())
		{
			for (const FRule& Rule : Standard.Rules)
			{
				Rules.push_back(&Rule);
			}
		}
		std::stable_sort(Rules.begin(), Rules.end(), [](const FRule* A, const FRule* B) { return A->Order < B->Order; });
		return Rules;
	}

	/** What a profile gets for this standard when it has no entry for it: on, every parameter at its default, rules off that are off by default. */
	inline FEntry DefaultEntry(const FStandard& Standard)
	{
		FEntry Entry;
		Entry.Standard = Standard.Id;
		for (const FParam& Param : Standard.Params)
		{
			Entry.Params.emplace_back(Param.Id, Param.Default);
		}
		for (const FRule& Rule : Standard.Rules)
		{
			if (!Rule.bDefaultOn)
			{
				Entry.Rules.emplace_back(Rule.Id, ERuleLevel::Off);
			}
		}
		return Entry;
	}
}
