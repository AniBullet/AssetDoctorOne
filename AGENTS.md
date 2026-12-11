# AGENTS.md

## 结构

- `AssetDoctorOne/` 插件本体（单个 Editor 模块）
- `AssetDoctorOne/Source/AssetDoctorOne/Private/Core/` 判断逻辑，纯 C++，不能引入 UE 头文件
- `Tests/` 核心逻辑的主机测试，`./Tests/run.sh`，不需要引擎
- `docs/DEVELOPMENT.md` 开发循环、调试手段、查 bug 的顺序；`Dev.ps1` 是对应的脚本
- `Tools/preflight.py` 发版预检（CI 也跑）
- `Tools/smoke_test.py` 编辑器内端到端冒烟（`Dev.ps1 smoke`）：造错资产 → 扫描 → 修复 → 校验
- `docs/PLAN.md` 规划与架构，`docs/design/ui-v2.html` 界面交互原型，`docs/NAMING_RULES.md` 默认命名规则及来源

## 用它检查资产

不开界面的用法（命令行、Python、JSON 结构、规则 id）见 `docs/AGENT_USAGE.md`。

## 改动规则

- 改判断逻辑：先在 `Tests/CoreTests.cpp`（命名用例在 `Private/Tests/NameSolverCases.inl`）加用例，再改 `Core/`，跑 `./Tests/run.sh`
- 加一条规则：`AssetDoctorTypes.h` 加 id → `Core/Standards.h` 的规范描述（规则列表由它生成）→ `AssetDoctorScanner.cpp` 的 `Scan` → 设置开关 → `docs/PLAN.md` 功能表 → `docs/AGENT_USAGE.md` 规则 id 表
- 改默认命名规则表：同步改 `docs/NAMING_RULES.md`
- 界面文字用 `Tr(英文, 中文)`，两种语言都要写
- `FString::Printf` / `UE_LOG` 的格式串必须是 `TEXT("...")` 字面量，不能是三元表达式或变量；按语言二选一时把三元写在 `Printf` 外面（预检会查）
- 加了能自动修的规则：给问题填 `FixLabel`（或 `SuggestedName`），规则的 `bAutoFix` 设为 true，`fix_all`、面板 `OnFix`、`Tools/smoke_test.py` 一起改
- 引擎侧代码在这个环境里编不了：改完跑 `./Tests/run.sh` 和 `python3 Tools/preflight.py --strict`，并在 `docs/PLAN.md` 的“要顺带确认的假设”里记下凭记忆写的 API
- 改界面交互：先改 `docs/design/ui-v2.html` 原型，跑 `python Tools/proto_test.py`（脚本点一遍规则页，需要 Python Playwright 和本机 Edge / Chrome），再改 `SAssetDoctorPanel`
- 改图标：改 `Tools/make_icon.py` 再运行它，彩色 `Icon128.png` 和单色 `Icons/Glyph.svg` 一起重新生成，不手改图片
- 引擎侧代码要兼容 UE 5.1 到 5.9，改完在 Windows 上跑 `BuildAllEngines.ps1`
- 默认扫描只用 Asset Registry 数据，不加载资产；要加载资产的规则放 `AssetDoctorDeepScan.cpp`

## 发版

见 `docs/RELEASING.md`。

## Agent skills

### Issue tracker

GitHub Issues（`AniBullet/asset-doctor-one`，公开仓库），用 `gh` 操作。见 `docs/agents/issue-tracker.md`。

### Triage labels

默认五个标签：`needs-triage`、`needs-info`、`ready-for-agent`、`ready-for-human`、`wontfix`。见 `docs/agents/triage-labels.md`。

### Domain docs

单一领域：根目录 `GLOSSARY.md` + `docs/adr/`。见 `docs/agents/domain.md`。
