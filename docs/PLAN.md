# AssetDoctorOne 规划

一句话：给 UE 项目的资产"体检"，查出不合规范的地方，能自动修的一键修好。

```
体检                诊断                      治疗                   收尾
选范围, 秒级扫描 ─► 按规则归组, 讲清为什么 ─► 预览 旧名→新名, 一键修 ─► 清理重定向器
   ▲                                             │
检查配置(Config 里的 JSON, 入库)           引用由编辑器更新
```

界面与交互设计（可点原型）：[docs/design/ui-v2.html](design/ui-v2.html)

## 定位

原 Linter 是参考，不是蓝本。规则沿用它背后的 Allar 风格指南并按 Epic 官方表更新；界面、交互、架构全部重做。

| | 原 Linter | AssetDoctorOne |
|:---|:---|:---|
| 入口 | 向导多步，先选规则集 | 右键文件夹 / 资产，直接出结果 |
| 结果 | 每个资产一张大卡片，规则说明重复上百遍 | 按规则归组，一条规则讲一次；可按文件夹、类型分组 |
| 修复预览 | 点 Rename All 才弹确认窗，不能逐个调整 | 每行就是 `旧名 → 新名`，新名可改，实时查重名 |
| 批量改名 | 独立的小工具 | 并入面板：对已勾选的新名字查找替换 |
| 文件夹问题 | 按资产报，一个坏文件夹刷几百行 | 按文件夹报一行，写明影响多少资产 |
| 修完之后 | 留下重定向器自己处理 | 结果条上一键清理 |
| 忽略 | 没有 | 行上“忽略”只忽略这一条（规则 + 路径），右键可整个资产 / 文件夹不查；写入检查配置文件 `Config/AssetDoctorOne/Profile.json`（首次写出完整内容） |
| 扫描 | 逐个加载资产 | 只读 Asset Registry，不加载 |
| 规则存放 | 插件里的 uasset + 3 个模块 | 项目 `Config/AssetDoctorOne/Profile.json`（检查配置：规范 + 选择器），可 diff、可入库，见 [ADR 0001](adr/0001-profile-as-json-in-config.md) |
| 改名算法 | 开头 3 字符内的 `_` 前内容直接砍 | 只替换已知前缀，不丢内容，有单元测试 |
| 语言 | 英文 | 跟随编辑器语言，中 / 英 |

## 功能

| 类别 | 规则 | 严重度 | 自动修复 | 版本 |
|:---|:---|:---|:---|:---|
| 命名 | 类型前缀 / 后缀（蓝图按父类细分） | 警告 | 改名 | v0.1 |
| | 分隔符统一成下划线 | 警告 | 改名 | v0.1 |
| | 单词首字母大写 | 警告 | 改名 | v0.1 |
| | 资产名含非英文字符 | 错误 | 手动 | v0.1 |
| 文件夹 | 非法字符（空格、中文、符号） | 错误 | 手动 | v0.1 |
| | 空文件夹 | 提示 | 删除（只删磁盘上没有任何文件的） | v0.1 |
| | 首字母大写 | 警告 | 手动 | v0.1 |
| | 禁用的文件夹名 | 警告 | 手动 | v0.1 |
| 位置 | 路径过长（默认 140） | 错误 | 手动 | v0.1 |
| | 资产直接放在内容根目录 | 警告 | 手动 | v0.1 |
| | 关卡不在 Maps 文件夹 | 警告 | 手动 | v0.1 |
| 贴图 | 尺寸不是 2 的幂 | 提示 | 手动 | v0.1 |
| | 尺寸超上限（默认 8192），已设“最大纹理尺寸”的不报 | 警告 | 改设置 | v0.1 |
| | 用途后缀 `_D` `_N` 等（列表自定，默认关：Epic 官方没有给表） | 警告 | 手动 | v0.1 |
| | 法线贴图设置（按后缀识别：压缩应为 Normalmap、sRGB 关） | 警告 | 改设置 | v0.1 |
| | 数据贴图（_ORM、_R、_Mask…）开着 sRGB | 警告 | 改设置 | v0.1 |
| 网格 | 高面数（默认 5 万）没有 LOD 也没开 Nanite | 警告 | 手动 | v0.1 |
| 使用 | 没有被任何资产引用（默认关，误报多） | 提示 | 手动 | v0.1 |
| | 范围内残留的重定向器 | | 一键清理 | v0.1 |
| 深度检查（要加载资产，扫描菜单里勾选） | 蓝图编译有错误 / 警告 | 错误 | 手动 | v0.1 |
| | 蓝图游离节点 | 提示 | 手动 | v0.1 |
| | 蓝图函数节点数超上限（默认 50） | 警告 | 手动 | v0.1 |
| | 公开函数没有描述、可编辑变量没有提示 | 提示 | 手动 | v0.1 |
| | 静态网格光照 UV | 警告 | 手动 | v0.1 |
| | 音频采样率不在允许列表 | 警告 | 手动 | v0.1 |
| 工具 | 批量改新名字、清理重定向器、导出 HTML 报告、忽略列表 | | | v0.1 |
| | 面板“规则”页：左边列规范、右边编辑选中的那个（范围页签、参数、规则）、“+ 单独设置”、自定义参数、不检查的文件夹、恢复默认；控件由规范描述生成，每处改动立即写进检查配置 | | | v0.2 |
| 自动化 | 新建 / 导入资产命名不对时弹提示，点一下进面板修 | | | v0.1 |
| | 命令行检查（CI）、Python / 蓝图接口、JSON 报告，见 [AGENT_USAGE.md](AGENT_USAGE.md) | | | v0.1 |
| | 旧项目设置（`DefaultAssetDoctorOne.ini`）自动迁移成检查配置，个人偏好改放编辑器偏好设置 | | | v0.2 |
| | 给 agent 的 skill（`AssetDoctorOne/Skills/asset-doctor/`，随插件分发）：入口几十行讲检查、修复、改检查配置，参考讲检查配置结构与优先级、从项目现有命名推出检查配置的步骤、自动化入口与基线；规范目录由工具现场输出，不写进文档 | | | v0.2 |
| | 规范目录（`-ListStandards` / `list_standards` / MCP）、校验检查配置文件（`-ValidateProfile` / `validate_profile`）、扫描时指定另一份检查配置（`-Profile=` / `scan_to_json_with_profile`） | | | v0.2 |
| 以后 | 蓝图变量命名、粒子发射器命名；文件夹改名修复（牵连面大，先不做） | | | 待定 |

v0.2 的"深度检查"对应原 Linter 里需要加载资产的那批规则，会做成可选的第二遍扫描，不拖慢默认体检。

## 架构

```
AssetDoctorOne (Editor 模块)
├─ Core/                 纯 C++，无 UE 依赖，主机可测
│   ├─ NameSolver.h        命名：规则匹配 + 建议名 + 改动原因
│   ├─ PathRules.h         文件夹名、位置
│   ├─ TextureRules.h      尺寸解析、2 的幂
│   ├─ Standards.h         规范描述：规则（id、中英文字、严重级别、自动修 / 深度）、参数及选项、默认条目；规则列表由它生成
│   ├─ Profile.h           检查配置的内存结构与条目解析：哪个条目管这个资产（最具体者说了算）、跑哪些规则、级别、参数；排除与忽略
│   ├─ ProfileReader.h     检查配置文件的 JSON 树 → 检查配置 + 读不懂的字段 / 无效值清单（中英说明）
│   ├─ Catalog.h           规范目录、校验结果、单个条目的 JSON（由规范描述生成）+ 一个小的 JSON 文本输出
│   ├─ ProfileWriter.h     检查配置 → JSON 树（条目用 Catalog.h 的 EntryToNode）→ 固定格式的文本（每个列表项一行）；在读到的 JSON 树上加一条忽略、或整份换成当前配置（ApplyProfile，保留不认识的根成员）
│   ├─ ProfileEdit.h       规则页对配置做的事：勾选 / 严重级别、选参数选项或填自定义值（数字、文本、列表、前缀表）、加删行、换规范、选择器；全由规范描述驱动，主机可测
│   ├─ NamingTable.h       内置命名表（“Epic 官方”默认，“Epic + 社区”可选）
│   ├─ LegacySettings.h    旧项目设置的值 → 等价的检查配置（只给迁移用）
│   └─ LegacyIni.h         旧的 Config/DefaultAssetDoctorOne.ini 文本 → 旧设置的值 → 检查配置；与默认相同则不必迁移；两项个人偏好单独读出
├─ AssetDoctorProfileStore 当前生效的检查配置从哪来：Config/AssetDoctorOne/Profile.json（引擎 JSON 解析后交给 ProfileReader）；没有文件时，有旧 DefaultAssetDoctorOne.ini 且与默认不同就按它在内存里拼（命令行 / 未迁移时），否则内置默认。也管写：“忽略”、规则页的整份保存（SaveProfile，保留文件里不认识的根成员；写不进去就如实报告、不保存）、恢复默认（签出 / 标记添加 / 标记删除，“忽略”写不进去时只在会话内生效），以及一次性迁移（MigrateLegacySettings：旧 ini → Profile.json）和删除旧 ini
├─ AssetDoctorPlanner    扫描用：按资产 / 文件夹解析条目，类继承链走资产注册表
├─ AssetDoctorScanner    收集资产 → 跑规则 → 报告；改名；清理重定向器；导出
├─ AssetDoctorTypes      规则、问题、报告的数据结构
├─ AssetDoctorOneSettings 个人偏好：新资产命名提示、改名后清重定向器（UDeveloperSettings，编辑器偏好设置，每人每项目，存在 Saved/Config 下）；检查什么不在这里，在 Profile.json
├─ SAssetDoctorPanel     面板 (Slate)：体检结果、规则两页
├─ SAssetDoctorRulesPage 规则页 (Slate)：左列规范、右边编辑选中的规范（范围页签、参数表、规则行），按规范描述逐类生成控件（选项下拉、自定义输入框、规则勾选、文件夹 / 类选择器），没有逐个规范的代码
└─ AssetDoctorOneModule  标签页 + 内容浏览器右键菜单 (UToolMenus)

Skills/asset-doctor/     给 agent 的 skill（Markdown，随插件分发；不是代码，预检和主机测试对着代码查它）
├─ SKILL.md              入口：检查、修复、改检查配置，各一条命令；何时读哪份参考
└─ references/           profile.md 检查配置与推导步骤；automation.md 命令行 / Python / MCP / 基线
```

取舍：

- **判断逻辑不依赖 UE**：这部分最绕，也最该测。脱离引擎后 CI 上几秒跑完；代价是核心里用 `std::basic_string`，由扫描器做一次转换。
- **问题是数据，不是文本**：每个问题带规则 id、目标、建议名。面板、导出、以后的命令行都读同一份报告。
- **规则用类路径字符串匹配**：Niagara、GAS 等插件没启用时规则自然不生效，不用硬依赖它们。
- **检查配置放 Config 里的 JSON 而不是项目设置或数据资产**：团队共用一份、能 diff、能入库、AI 不开编辑器也能读写，见 [ADR 0001](adr/0001-profile-as-json-in-config.md)。代价是不能一键切换多套预设，规则页要自己写。取代了原先“规则放项目设置”的做法。
- **给 agent 的说明做成渐进式 skill，不写进一份长文档**：入口几十行，agent 先读它，需要时再读参考；规范、规则、参数选项由 `-ListStandards` 现场输出，文档里不抄，所以不会和代码对不上。代价是 skill 里仍有命令和示例配置会随代码变，所以让预检（命令行选项、Python 函数、MCP 工具、入口长度、规则清单）和主机测试（示例配置能被读取且无问题）守着。
- **旧项目设置只迁移一次、不自动删**：项目有 `Config/DefaultAssetDoctorOne.ini` 而没有 `Profile.json` 时，编辑器打开后几秒把与默认不同的值写成 `Profile.json`，弹一次提示（“删除旧配置”“保留”）。之后有了 `Profile.json`，旧文件不再被读；迁移时还在旧文件的段里写一行 `MigratedToProfile=True`（同样签出 / 标记添加），带标记的旧文件即使 `Profile.json` 被删也不再被读或迁移，“恢复默认”因此回到插件内置默认。命令行和 Python 在迁移前按旧值在内存里扫描，报告里带 `legacyIni`，命令行打一行警告。旧文件里与默认相同的值不迁移（不生成文件）。个人偏好不进共享文件，迁移时带给执行迁移的人自己的编辑器偏好。
- **重命名、重定向器交给引擎**：版本控制签出、引用修复都由 `IAssetTools` 处理，不自己造。
- **版本控制**：所有写操作都先签出。改名、清重定向器走 `IAssetTools`；改设置类修复走 `UEditorLoadingAndSavingUtils::SavePackages`（会先签出），保存后仍是脏的包算“没保存”，横幅如实报；“忽略”写 `Profile.json` 前用 `USourceControlHelpers` 签出，新文件写完后标记添加，写不进去（只读、不是合法 JSON）时横幅说明只在本次会话生效（改动存在内存里，直到编辑器关闭或“恢复默认”）；“恢复默认”删文件（版本控制下标记删除）。删空文件夹只删磁盘上没有任何文件的目录，Git 和 Perforce 都不跟踪空目录，不涉及签出。
- **界面文字不用 LOCTEXT**：`Tr(英文, 中文)` 按编辑器语言取，不需要编译 .locres 就能带两种语言。代价是不走引擎本地化流程，加第三种语言要改代码。

## 验证

| 项 | 方式 | 状态 |
|:---|:---|:---|
| 命名、路径、贴图尺寸的判断逻辑 | `./Tests/run.sh`，CI 每次提交跑 | 通过 |
| 界面交互 | `docs/design/ui-v2.html` 原型，脚本点过一遍 | 通过（仅原型） |
| 同一批命名用例在引擎内 | Session Frontend → `AssetDoctorOne.Naming` | 待本地跑 |
| UE 5.1–5.9 编译 | `BuildAllEngines.ps1` | 通过（2026-12-11，Windows 本机 9 个版本） |
| 扫描 → 修复 → 引用正常 → 清理重定向器 | 手测 | 待本地跑 |
| 深度检查、新资产提示、命令行、Python 接口 | 手测：见下 | 待本地跑 |
| 独立代码审查（逐文件查编译 / API 问题） | 子代理通读一遍，已按结论修 | 完成（不能代替编译） |

本地首次验证时要顺带确认的假设：

- 条目解析里“没有任何条目管到这个资产的规范”也用内置默认条目（不只是“配置里没出现的规范”），所以只写一条“命名 · 关闭 · 第三方文件夹”不会让命名在别处也关掉
- 命名方案“Epic 官方”（默认，`Core/NamingTable.h` 的 `EpicNameRows`）照 Epic 文档页逐行写；nDisplay 配置的类路径 `/Script/DisplayCluster.DisplayClusterBlueprint` 已在 UE 5.9 源码核对；“Sequencer Edits”（`EDIT_`）页面没给资产类，按关卡序列（`LevelSequence`）收为 `LS_` 之外的第二个前缀，待确认
- Control Rig 在 UE 5.8 起有新的资产类 `/Script/ControlRig.ControlRigRuntimeAsset`（`ControlRigBlueprint` 移到 `ControlRigBlueprintLegacy.h`），两个类路径都收；新建的 Control Rig 存成哪一个没在编辑器里看过。Media Profile 5.8 起在 `MediaProfile` 插件，Cascade 5.9 起在 `CascadeRuntime`，引擎有类重定向，资产注册表里报的是新路径（凭推断）
- 健康度圆环（`SAssetDoctorPanel.cpp` 的 `SHealthRing`）用 `FSlateDrawElement::MakeLines(…, TArray<FVector2f>, …, bAntialias, Thickness)` 画弧，5.1 / 5.3 / 5.9 头文件里核对过这个重载
- 旧设置文件的“已迁移”标记用和 `Profile.json` 同一条写入路径（`USourceControlHelpers::CheckOutOrAddFile` 先签出再写）；`DefaultAssetDoctorOne.ini` 里多出的未知键（`MigratedToProfile`）引擎读配置时忽略，不会报错（凭记忆，个人偏好类已不读这个文件）
- 扫描代码里写错的规范 / 规则 / 参数 id 由 `AssetDoctor::UnknownIdHook` 报出，编辑器模块在 `AssetDoctorPlanner.cpp` 里用命名空间级静态对象在模块加载时把它设成 `ensureMsgf(false, …)`（凭记忆：静态初始化时只赋函数指针，不调用引擎）
- 迁移旧设置（`AssetDoctorProfileStore::MigrateLegacySettings`、`LegacyIni.h`）：旧 ini 的格式照 UE 5.7 实际写出的文件（数组 `+Key=` 一行一项、结构体 `(AssetClass="…",ParentClass=None,Prefix="…",Suffix="")`、空数组不写）；别的版本写出的格式没逐个核对，读不懂的值按没写处理（取默认）。同一个文件里重复的命名行读成一行（编辑器读 `+` 行当集合）
- 个人偏好类 `UAssetDoctorOneSettings` 用 `config = EditorPerProjectUserSettings`、`GetContainerName()` 返回 `Editor`，在编辑器偏好设置里出现，`SaveConfig()` 写到 `Saved/Config/<平台>/EditorPerProjectUserSettings.ini`（5.9 上冒烟验证了写入位置）
- 迁移提示用 `FNotificationInfo::ButtonDetails` / `FNotificationButtonInfo(Text, ToolTip, Delegate, SNotificationItem::CS_Pending)`、`SubText`，`SNotificationItem::SetCompletionState` / `ExpireAndFadeout`（凭记忆，5.9 和 5.1 编译通过，提示本身没在带界面的编辑器里看过）
- 检查配置文件用 `FJsonSerializer::Deserialize(Reader, TSharedPtr<FJsonValue>&)`（接受任意根类型）读取，出错信息取 `TJsonReader::GetErrorMessage()` / `GetLineNumber()`；5.1–5.9 里这几个接口的名字和签名凭记忆写
- skill 的前置说明（`name` / `description`）按 Agent Skills 的通行格式写；目前只在 Claude Code 的 skill 目录里确认过会被识别，别的 agent 按各自的约定放。skill 里的 Python 统计脚本用 `unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path(路径, recursive=True)`、`AssetData.asset_name`、`asset_class_path.package_name` / `asset_name`（5.9 冒烟测试里跑过，别的版本凭记忆）
- `FilterPlugin.ini` 里 `/Skills/...` 让引擎打包（BuildPlugin 之外的流程）也带上 skill 文件夹；`Package.ps1` 本来就整个插件文件夹都打包
- `FPaths::ProjectConfigDir()` 在编辑器和 Commandlet 里都指向项目的 `Config/`
- 命令行 `-ValidateProfile=<文件>` / `-Profile=<文件>` 用 `ParseCommandLine` 取到的 `Values`（和 `-Baseline=` 同一套）；带盘符的 Windows 路径不会被它拆开
- `TOptional`（`LoadForCheck` 的返回值，`IsSet` / `GetValue`）、`IFileManager::FileExists` 在 5.1–5.9 都在；`-Profile=` / `scan_to_json_with_profile` 不再用全局的“当前文件”，读好的配置直接交给这次扫描的 `FAssetDoctorPlanner`
- MCP 工具 `asset_doctor_list_standards` / `asset_doctor_validate_profile` 沿用现有工具的写法（`ObjectSchema({}, {})` 表示没有参数），只在 UE 5.8+ 编译
- `FJsonObject::Values` 遍历顺序等于文件里的书写顺序（命名前缀表的行序靠它，只影响同类多个前缀时报改名建议用哪个）
- 写检查配置文件（`AssetDoctorProfileStore`）：`FFileHelper::SaveStringToFile(String, File, EEncodingOptions::ForceUTF8WithoutBOM)` 对只读文件返回 false 而不是抛错；`IFileManager::IsReadOnly`、`IFileManager::Delete(File, false, EvenReadOnly = true, Quiet = true)`、`IFileManager::DeleteDirectory(Dir, false, false)`（只删空目录）；`USourceControlHelpers::CheckOutOrAddFile(File, bSilent)`、`MarkFileForDelete(File, bSilent)`、`LastErrorMsg()` 的名字和签名在 5.1–5.9 一致（凭记忆，由 `BuildAllEngines.ps1` 与带版本控制的项目确认；没有版本控制提供者的环境里签出 / 标记添加 / 标记删除这几条路没有跑过）
- 写出的文件依赖 `FJsonObject::Values` 的遍历顺序等于文件里的书写顺序（读到的未知字段和成员顺序靠它原样写回）；冒烟测试在 5.9 上验证了“手写文件保留未知字段与成员顺序”
- `Core/Standards.h` 里的中文是 UTF-8 窄字符串字面量，经 `UTF8_TO_TCHAR` 转成 `FString`（5.1 与 5.9 的 DLL 里已确认是 UTF-8 字节，其余版本待 `BuildAllEngines.ps1` 与面板里看中文）
- 贴图尺寸取自资产注册表的 `Dimensions` 标签
- 内容浏览器路径视图返回的虚拟路径以 `/All/` 开头
- 规则页（`SAssetDoctorRulesPage`）：`FContentBrowserModule::Get().CreatePathPicker(FPathPickerConfig)` 的 `OnPathSelected` 默认给内部路径（`/Game/UI`），在 5.1 与 5.9 的头文件里核对过；没有 `DefaultPath` 时不触发初始选中（凭记忆，手测）。类选择器用 `FClassViewerModule::CreateClassViewer`（模块 `ClassViewer`，`EClassViewerMode::ClassPicker`、`EClassViewerDisplayMode::ListView`、`bShowObjectRootClass`、`FOnClassPicked`），选中类写成 `UClass::GetPathName()`（`/Script/Engine.StaticMesh`）；默认不加过滤，类表是否包含所有资产类、搜索框好不好用待手测
- 规则页下拉用 `FMenuBuilder` 菜单加 `SComboButton`，输入框出错用 `SEditableTextBox::SetError(FText)`，换行的标签用 `SWrapBox::UseAllottedSize`（5.1 与 5.9 的头文件里都有）；面板上两页用 `SSegmentedControl` + `SWidgetSwitcher`
- 规则页在 `-nullrhi` 的 `UnrealEditor-Cmd` 里能构造出来：自动化测试 `AssetDoctorOne.Panel.RulesPage`（`Dev.ps1 test` 会跑）在 5.9 上通过；真窗口里的交互（点击、弹出菜单、选择器）没有自动化，按原型手测
- 规则页两栏版（`SAssetDoctorRulesPage`）用到的引擎接口，凭记忆写、由 5.1 与 5.9 的编译确认，真窗口里的样子靠离屏渲染看过、点击和弹出菜单没有自动化：
  `SGridPanel`（参数表和命名前缀表的“标签列取最长标签的宽度”靠列自动宽；`AddSlot(Column, Row)` 返回可直接接 `[...]` 的槽，5.0 起如此）；
  `SWrapBox::InnerSlotPadding(FVector2D)`（范围页签和 chip 行的间距）；
  `SComboButton::ButtonStyle(FAppStyle::Get(), "NoBorder")`（严重级别下拉去框，只留彩色文字和箭头；`HAlign` 默认就是 `HAlign_Fill`，两版头文件里核对过）；
  `FAppStyle::GetBrush("NoBorder")` 当“什么都不画”的刷子（未选中的列表行、页签下划线）；`FCoreStyle::GetDefaultFontStyle("Bold", 12)` 做窗格标题；
  `SCheckBox` 的内容里放文字和小标，整行标题可点、悬停显示规则 id 与原因；`SButton::SimulateClick`（自动化测试里点“+ 单独设置”）；
  自定义命名前缀表默认折成一行摘要，“展开编辑”后上方有 `SSearchBox`（`InitialText`、`HintText`、`OnTextChanged`）筛选；筛掉的行每个格子包一层 `SBox` 设 `Collapsed`，靠 `SGridPanel` 不给折叠的格子留位置（凭记忆，`Dev.ps1 shot` 的 `07c_table_filtered` 图里看）；
  没验证的：窄窗口（右栏窄于约 600 px）下展开的前缀表——一行约 520 px（标签列取最长的“Blueprint, parent GameplayCueNotify_Actor”），右栏只有竖向滚动，窄了会被截断（`Dev.ps1 shot` 的 `07d_table_narrow` 图）；勾选框的对勾在离屏渲染里画不出来（已勾的显示成实心蓝块，和已存在的截图一致），真实编辑器里的对勾没有对过；下拉菜单展开后的样子、悬停与按下状态没有离屏渲染过
- 截图测试（`AssetDoctorOne.UiShot`，`Dev.ps1 shot`）：`FWidgetRenderer(true, true)` 加 `CreateTargetFor(Size, TF_Bilinear, false)` 颜色才对（5.9 上试过四种组合）；`GUsingNullRHI` 在 `RHI.h` 里声明，5.1–5.9 都在（凭记忆，由编译确认）；`SMenuAnchor::OnGetMenuContent`、`SEditableTextBox::OnEditableTextChanged / OnEditableTextCommitted` 是受保护成员，测试用派生类取成员指针拿到，引擎改名会编译失败
- 只改大小写的重命名（`sm_Rock` → `SM_Rock`）在 Windows 上能成功
- 插件类型的类路径（Niagara、Control Rig、媒体等）
- `UUserDefinedStruct` 在新版本搬到了 CoreUObject（规则里两个路径都列了）
- 新建资产时 `OnInMemoryAssetCreated` 拿到的已经是最终名字（影响新资产提示准不准）
- 改名后自动 `FixupReferencers` 不弹多余对话框；`-run=AssetDoctor` 在无界面下能跑完
- 贴图的 `MaxTextureSize` 注册表标签存在（没有的话“尺寸过大”退回手动修）
- 贴图的 `LODGroup` 注册表标签存在且 UI 组的值以 `_UI` 结尾（用来跳过 UI 贴图的 2 的幂检查；取不到时照常报）
- 贴图的 `CompressionSettings`、`SRGB` 和静态网格的 `Triangles`、`LODs`、`NaniteEnabled` 注册表标签的名字与取值（`TC_Normalmap`、`True`）
- 改设置类修复保存后，注册表标签随之更新，重扫不再报
- 空文件夹判断（`GetSubPaths` + `HasAssets`）不把只含外部 Actor 的目录误报
- 删除空文件夹：`DeleteDirectory` + `RemovePath` 后内容浏览器里文件夹消失，重扫不再报
- “撤销改名”：改名并清完重定向器后，再改回原名能成功
- 新名字的差异高亮用的富文本样式名 `RichTextBlock.BoldHighlight` 在各版本的编辑器样式里都有；点击后输入框能拿到焦点
- 不清重定向器时“撤销改名”：旧名被重定向器占着，改回是否成功由引擎决定（失败时横幅会如实报“N/M”）
- 接了 Perforce 的项目里：改设置类修复会弹签出；拒绝签出时横幅报“改了但没保存”；“忽略”能签出 / 添加 `Profile.json`，“恢复默认”能标记删除，签出失败时横幅说“已写入但没签出”
- 失效引用：`GetDependencies(包名, 数组)` 默认只返回包依赖；`GetAssetsByPackageName` 两参数可用；`DoesPackageExist` 对没挂载的插件路径返回 false；真实项目里误报多不多（软引用、编辑器专用引用）
- 命令行基线：`-Baseline=x.json -UpdateBaseline` 写出，之后带 `-Baseline=x.json` 只报新增
- 命令行：`UnrealEditor-Cmd.exe Proj.uproject -run=AssetDoctor /Game -Json -Deep`
- Python：`unreal.AssetDoctorLibrary.scan_to_json(["/Game"], False)`

引擎版本：目标 5.1–5.9（含 5.9 预览版），以新版本为先。5.0 和 UE4 没有 `FTopLevelAssetPath` 等接口，要另加兼容层，等 5.x 全部编过再评估。
