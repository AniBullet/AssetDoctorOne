<a id="readme-top"></a>

<div align="center">

# AssetDoctorOne

**虚幻引擎资产规范体检与一键修复**<br>
Unreal Engine Asset Convention Checker & Batch Fixer

[![Unreal Engine](https://img.shields.io/badge/Unreal%20Engine-5.1%2B-313131?logo=unrealengine)](https://www.unrealengine.com/)
[![License](https://img.shields.io/github/license/AniBullet/AssetDoctorOne)](#许可与声明)

[规划](docs/PLAN.md) | [界面设计](docs/design/ui-v2.html) | [命名方案](docs/NAMING_RULES.md) | [给 Agent / CI 用](docs/AGENT_USAGE.md) | [更新日志](CHANGELOG.md) | [English](#english)

</div>

> 开发中：v0.1 的代码已就位，还没在各引擎版本上编译验证，暂未上架 Fab。

给项目资产做体检：右键文件夹，查出不合规范的命名、文件夹、路径和贴图尺寸，命名问题勾选后一键修复。

![面板设计原型](docs/design/preview.png)

<sub>上图来自界面设计原型（[可点版本](docs/design/ui-v2.html)），不是编辑器实拍；上架前会换成真实截图。</sub>

## 功能

| 功能 | 说明 |
|:---|:---|
| 命名检查与修复 | 类型前缀 / 后缀（蓝图按父类细分）、单词首字母大写、分隔符。每行显示 `旧名 → 新名`，新名可改，可批量查找替换，一键重命名 |
| 文件夹与位置 | 文件夹非法字符、大小写、禁用名；路径过长；资产放在根目录；关卡不在 Maps 文件夹 |
| 贴图 | 尺寸不是 2 的幂（UI 纹理组不查）；超过上限，可一键设“最大纹理尺寸”；用途后缀（列表自定，默认关）；法线贴图 / 数据贴图的压缩和 sRGB 设置，可一键改对 |
| 网格与清理 | 高面数网格没有 LOD / Nanite；空文件夹（可一键删除）；残留重定向器；失效的引用（引用了已不存在的资产）；未被引用的资产（默认关） |
| 深度检查（可选） | 蓝图编译状态、游离节点、函数过大、缺描述 / 提示；静态网格光照 UV；音频采样率。会加载资产，在扫描菜单里勾选 |
| 新资产提示 | 新建 / 导入的资产命名不对时弹提示，点一下进面板修 |
| 命令行 / 脚本 | `-run=AssetDoctor` 给 CI 用，Python / 蓝图接口，JSON 报告，方便 AI Agent 调用 |
| 收尾工具 | 一键清理重定向器、导出 HTML 报告、忽略列表 |
| 快 | 默认只读资产注册表，不加载资产 |
| 规则可改 | 命名默认照 Epic 官方推荐表（UE 5.9 文档），Allar 风格指南与社区写法作为可选方案，写在项目 `Config/AssetDoctorOne/Profile.json` 里，随项目入库 |
| 中英双语 | 界面跟随编辑器语言 |

## 使用

1. 把 `AssetDoctorOne` 文件夹放进项目的 `Plugins` 目录，启用后重启编辑器
2. 内容浏览器里**右键文件夹或资产** → `用 Asset Doctor 检查`；或 `工具 > Asset Doctor` → `扫描`
3. 问题按规则归组。核对绿色的新名字，点一下可以改，不想改的取消勾选
4. 点 `修复`。改名留下的重定向器会自动清理，然后自动重扫。改错了点结果条上的 `撤销改名`
5. 剩下“需手动”的问题，分组头下面写着怎么修，行上点 `打开` / `定位` 直接过去。改完按 `F5` 重扫

**检查什么**：写在项目 `Config/AssetDoctorOne/Profile.json`（没改过就没有这个文件，用内置默认）；老版本的项目设置会在第一次打开时自动转成它。**个人偏好**（新资产命名提示、改名后清重定向器）：面板右上角 `偏好`，或 `编辑 > 编辑器偏好设置 > 插件 > Asset Doctor One`，只影响你自己

批量改名前建议先提交版本控制。接了 Perforce / Git 等版本控制时，改名、改设置、写忽略列表都会先签出；签出不了的不会悄悄失败，结果条上会说明。`撤销改名` 只改回名字，同一次修复里删掉的空文件夹不会恢复。

## 给 AI Agent / CI 用

```bat
UnrealEditor-Cmd.exe Proj.uproject -run=AssetDoctor /Game -Json -FailOn=warning
```

```python
unreal.AssetDoctorLibrary.scan_to_json(["/Game/Env"], False)   # JSON 报告
unreal.AssetDoctorLibrary.fix_naming(["/Game/Env"])            # 按建议改名
```

UE 5.8+ 开着引擎自带的 MCP 插件（Unreal MCP）时，连上编辑器的 agent 会直接看到 `asset_doctor_scan`、`asset_doctor_fix`、`asset_doctor_suggest_name` 三个工具，不用额外配置；没开就没有，其他不受影响。

插件自带一个给 agent 的 skill（`AssetDoctorOne/Skills/asset-doctor/`）：检查、修复、改检查配置三件事各一条命令，以及“从项目现有命名推出检查配置”的步骤；规范和规则清单由 `-run=AssetDoctor -ListStandards` 现场输出。参数、JSON 结构见 [docs/AGENT_USAGE.md](docs/AGENT_USAGE.md)（指向 skill 的参考）。

## 开发

```bash
./Tests/run.sh          # 核心逻辑测试，不需要引擎
.\Dev.ps1 build         # Windows：链接进项目后编译、测试、命令行扫描（见 docs/DEVELOPMENT.md）
.\BuildAllEngines.ps1   # Windows：用本机装的 UE 5.1-5.9 逐个编译
.\Package.ps1           # 按引擎版本打 Fab 用的 zip，并跑发版预检
```

结构和约定见 [AGENTS.md](AGENTS.md)。

## English

A health check for your project's assets: right-click a folder, see what breaks your conventions, and fix naming in one go.

- **Naming, with fix**: type prefix / suffix (Blueprints refined by parent class), capitalized words, separators. Every row shows `old name → new name`; edit the new name in place, find and replace in bulk, then rename everything checked.
- **Folders and location**: illegal folder characters, casing, disallowed names, paths that are too long, assets in the content root, levels outside the maps folder.
- **Textures**: size not a power of two (the UI texture group is exempt); larger than the limit, fixed in one click by setting Maximum Texture Size; usage suffix from your own list (off by default).
- **Texture settings, with fix**: normal maps with the wrong compression or sRGB on, data textures (_ORM, _R, _Mask...) with sRGB on. One click sets them right.
- **Meshes and cleanup**: dense meshes without LODs or Nanite, empty folders (one-click delete), leftover redirectors, broken references (to assets that no longer exist), unreferenced assets (off by default).
- **Deep scan (optional)**: Blueprint compile state, loose nodes, oversized functions, missing descriptions / tooltips, static mesh lightmap UVs, sound sample rates. Loads assets; tick it in the Scan menu.
- **New asset notice**: a toast when a newly created or imported asset breaks the naming rules, one click to fix.
- **Command line and scripting**: `-run=AssetDoctor` for CI, a Python / Blueprint API and a JSON report, so AI agents can use it too. The plugin ships a short agent skill (`AssetDoctorOne/Skills/asset-doctor/`); see [docs/AGENT_USAGE.md](docs/AGENT_USAGE.md).
- **After the fix**: redirectors left by renames are fixed up automatically, HTML report export, ignore list. `F5` rescans, `Ctrl+F` searches.
- **Fast**: reads the Asset Registry only, nothing gets loaded.
- **Rules**: naming defaults to Epic's recommended conventions (UE 5.9 docs); the Gamemakin (Allar) style guide and community prefixes are an opt-in scheme. They live in `Config/AssetDoctorOne/Profile.json` in the project (no file until something is changed), and settings from older versions are converted into it the first time the project opens. Personal preferences are in `Editor Preferences > Plugins > Asset Doctor One`.
- **Language**: the UI follows the editor language (English / Chinese).

**Usage**: Content Browser → right-click folders or assets → `Check with Asset Doctor`, or `Tools > Asset Doctor` → `Scan`. Review the new names (the changed characters are highlighted), then `Fix`. Issues without an automatic fix say how to fix them and open the asset from their row.

## 许可与声明

- 代码以 [MIT License](LICENSE) 授权
- 命名规则参考 [Gamemakin UE5 Style Guide](https://github.com/Allar/ue5-style-guide)（Michael Allar）与 Epic 官方推荐命名规范，感谢原 Linter 插件
- 插件使用 AI 辅助编写 / This plugin is AI-assisted.

---

<sub>© Bullet.S · [X / Twitter](https://x.com/aniBulletCom) · [回到顶部](#readme-top)</sub>
