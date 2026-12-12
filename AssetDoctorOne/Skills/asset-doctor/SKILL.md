---
name: asset-doctor
description: Check and fix Unreal Engine asset naming, folder, path, texture and reference conventions with the Asset Doctor One plugin, and read or write the project's check profile (Config/AssetDoctorOne/Profile.json), including deriving a profile from the project's existing naming. 用 Asset Doctor One 检查、修复 UE 项目资产的命名、文件夹、路径、贴图、引用约定，读写项目的检查配置，或从项目现有命名推出一份检查配置。
---

# Asset Doctor One

插件在项目里启用后，三件事：检查、修复、改检查配置。检查什么由项目的**检查配置**决定：若干条目，每条是“一套规范 + 可选的文件夹 / 资产类型选择器 + 参数和严重级别”；没有配置文件就用内置默认。

## 1. 检查（只读，编辑器不用开）

```bat
UnrealEditor-Cmd.exe Proj.uproject -run=AssetDoctor /Game -Json=D:\out\report.json -unattended -nopause
```

先看 JSON 顶层的 `errors`、`warnings`、`autoFixable`、`byRule`，再翻 `issues`。`rule` 和字段名稳定，可以按它判断；`title`、`detail`、`howToFix` 是随编辑器语言变的文字，不要解析。加 `-Deep` 才查蓝图、光照 UV、音频（会加载资产，慢）。

要给人看的报告：加 `-Html=D:\out\report.html`（只写 `-Html` 则存到 `Saved/AssetDoctorOne/`），单文件、可直接发给别人；Python 用 `scan_to_html`，MCP 给 `asset_doctor_scan` 传 `html: true`。

## 2. 修复（会改项目）

```python
unreal.AssetDoctorLibrary.fix_all(["/Game/Env"])   # 改名 + 改设置类问题 + 删空文件夹，返回改了几个
```

需要编辑器里的 Python（或 MCP 工具 `asset_doctor_fix`），命令行不能修。先扫描，范围大时先让人确认。有 `suggestedName` 或 `fix` 的才能自动修；其余按 `rule` 归类，连同 `howToFix` 汇报给人，不要自己移动文件夹或资产。

## 3. 改检查配置

文件是 `Config/AssetDoctorOne/Profile.json`，纯文本，可以直接读写，只写与默认不同的部分就行。**能写什么以工具输出为准，不要凭记忆**：

```bat
UnrealEditor-Cmd.exe Proj.uproject -run=AssetDoctor -ListStandards -Json=D:\out\standards.json -unattended -nopause
UnrealEditor-Cmd.exe Proj.uproject -run=AssetDoctor -ValidateProfile=Config/AssetDoctorOne/Profile.json -unattended -nopause
```

第一条输出规范目录（规范、规则、参数选项、默认值、中英说明），第二条校验配置文件，退出码 `0` 才算通过。改完再扫描，对比前后。

## 何时读哪份参考

| 要做的 | 读 |
|:---|:---|
| 写或改配置文件、弄清哪个条目管哪个资产、从项目现有命名推出配置 | [references/profile.md](references/profile.md) |
| 命令行参数、退出码、基线（老项目只拦新增）、HTML 报告、Python / MCP 全部调用、JSON 报告字段、忽略、旧设置迁移 | [references/automation.md](references/automation.md) |
