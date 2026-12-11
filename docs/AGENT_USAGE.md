# 给 AI Agent / 自动化脚本用

Asset Doctor 可以不开界面使用：命令行、Python、MCP，输出同一份 JSON。完整说明在随插件分发的 skill 里，这里只指路。

## Skill

`AssetDoctorOne/Skills/asset-doctor/`，三层，按需读取：

| 文件 | 内容 |
|:---|:---|
| [SKILL.md](../AssetDoctorOne/Skills/asset-doctor/SKILL.md) | 入口，几十行：检查、修复、改检查配置三件事，各一条命令；何时读哪份参考 |
| [references/profile.md](../AssetDoctorOne/Skills/asset-doctor/references/profile.md) | 检查配置的结构与优先级；从项目现有命名推出检查配置的步骤 |
| [references/automation.md](../AssetDoctorOne/Skills/asset-doctor/references/automation.md) | 命令行参数与退出码、基线、Python / MCP 调用、JSON 报告字段、忽略、旧项目设置的迁移 |

用户把 `Skills/asset-doctor` 文件夹复制到自己 agent 的 skills 目录就能用（Claude Code 是 `.claude/skills/`，别的 agent 按各自的约定）。

## 规范目录

规范、规则、参数选项、默认值不写进文档，由工具现场输出，所以和代码永远一致：

```bat
UnrealEditor-Cmd.exe Proj.uproject -run=AssetDoctor -ListStandards -Json=D:\out\standards.json -unattended -nopause
```

Python：`unreal.AssetDoctorLibrary.list_standards()`；MCP：`asset_doctor_list_standards`。输出里的 `profile` 说明检查配置文件的写法和哪个条目管哪个资产。

## 检查配置在哪

`Config/AssetDoctorOne/Profile.json`，没有就是内置默认。设计见 [design/profile.md](design/profile.md)，存放位置的决定见 [ADR 0001](adr/0001-profile-as-json-in-config.md)。

## 维护这些文件的人

skill 里写到的命令行选项、Python 函数、MCP 工具、示例配置，发版预检（`Tools/preflight.py`）和主机测试（`Tests/CoreTests.cpp` 的 `SkillCases`）会对着代码检查；入口文件超过 60 行、抄了规则清单也会让预检失败。改命令或配置写法时同步改 skill。
