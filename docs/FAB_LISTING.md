# Fab 上架文案（草稿）

上架时直接复制。带【待补】的要等本地编过、截到图之后再填。Fab 的商品页以英文为主，中文放在描述后半段。

## 基本信息

| 字段 | 内容 |
|:---|:---|
| 名称 | AssetDoctorOne |
| 类别 | Tools & Plugins > Engine Tools（代码插件） |
| 价格 | 免费 |
| 支持引擎 | 5.1 – 5.9【以本地实际编过的版本为准】 |
| 平台 | Win64（Editor）。Mac / Linux 没验证过就不勾 |
| 模块 | AssetDoctorOne（Editor） |
| 网络 / 第三方 | 不联网，不含第三方库 |
| 文档链接 | https://github.com/AniBullet/asset-doctor-one |

## 一句话（短描述）

Check your project's assets against naming and setup conventions, and fix what can be fixed in one click.

给项目资产做规范体检，能自动修的一键修好。

## 描述（英文）

AssetDoctorOne is a health check for your Content folder. Right-click any folder, and within a second you see every asset that breaks your conventions, grouped by rule, with a one-line reason for each rule.

**See the fix before you apply it.** Every naming issue is shown as `old name → new name` with the changed characters highlighted. Edit a suggestion in place, find and replace across many, untick what you want to keep, then press Fix. Redirectors left behind are cleaned up for you, and Undo Renames puts the old names back if you change your mind.

**What it checks**

- Naming: type prefix / suffix (Blueprints refined by parent class), capitalized words, separators, non-English characters
- Folders: illegal characters, casing, disallowed names, empty folders (one-click delete)
- Location: paths that are too long, assets in the content root, levels outside the maps folder
- Textures: size not a power of two, too large, normal map compression, sRGB on data textures (the last three with a one-click fix)
- Meshes: dense meshes without LODs or Nanite
- Optional deep scan: Blueprint compile state, loose nodes, oversized functions, missing descriptions; lightmap UVs; sound sample rates

**Built to be low effort**

- Reads the Asset Registry only, so a default scan does not load assets
- Issues without an automatic fix tell you how to fix them and open the asset from their row
- Ignore a single finding, a whole asset or a folder; the list is shared with the team
- A notice when a newly created or imported asset breaks the naming rules
- The project's check profile is a plain JSON file in the project's Config folder, so the team shares one set and can review changes as a text diff
- Defaults follow Epic's recommended naming conventions, filled in with the Gamemakin (Allar) style guide

**For CI and AI agents**

- Command line: `-run=AssetDoctor /Game -Json -FailOn=warning`, with an optional baseline so only new issues fail
- Python / Blueprint API and a JSON report
- A short skill for AI agents ships with the plugin: check, fix, and write or derive a check profile

UI in English and Chinese, following the editor language. This plugin is AI-assisted.

## 描述（中文）

AssetDoctorOne 给项目的 Content 目录做体检。右键任意文件夹，一秒内看到所有不合规范的资产，按规则归组，每条规则旁边写着为什么。

**先看结果再修。** 命名问题每行显示 `旧名 → 新名`，高亮改动的字符。新名可以直接改、可以批量查找替换，不想改的取消勾选，然后点修复。改名留下的重定向器自动清理，改错了可以一键撤销改名。

检查范围：命名（类型前后缀、大小写、分隔符、非英文字符）、文件夹、路径位置、贴图尺寸与设置、高面数网格 LOD；可选的深度检查覆盖蓝图、光照 UV、音频采样率。

默认只读资产注册表，不加载资产。检查配置是项目 Config 下的一个 JSON 文本文件，随项目入库、能看 diff。支持命令行（可带基线，只拦新增问题）、Python / 蓝图接口和 JSON 报告，方便 CI 和 AI Agent 调用。

## 技术信息（Technical Details）

- Code Modules: AssetDoctorOne (Editor)
- Number of Blueprints: 0
- Number of C++ Classes:【待补，编过后数一下】
- Network Replicated: No
- Supported Development Platforms: Win64
- Supported Target Build Platforms: 不适用（仅编辑器）
- Documentation: GitHub README
- Important Notes: 批量改名前请先提交版本控制

## 标签

`naming convention` `linter` `asset validation` `rename` `editor tool` `pipeline` `quality` `batch`

## 截图清单【待补】

1. 主面板：一次扫描的结果，能看到分组、`旧名 → 新名` 和高亮
2. 修复后：结果条 + 剩下的手动问题和“怎么修”一行
3. 内容浏览器右键菜单入口
4. 检查配置（规则页或 Profile.json）
5. 命令行 / JSON 输出

可先用 `docs/design/ui-v2.html` 原型对照构图，正式截图必须来自真实编辑器。

## 提交前

- `BuildAllEngines.ps1` 勾选的每个版本都过
- `Package.ps1` 结尾预检通过
- 支持版本、平台只勾实际验证过的
