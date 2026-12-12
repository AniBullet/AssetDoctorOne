# AGENTS.md

## 结构

- `AssetDoctorOne/` 插件本体（单个 Editor 模块）
- `AssetDoctorOne/Source/AssetDoctorOne/Private/Core/` 判断逻辑，纯 C++，不能引入 UE 头文件
- `Tests/` 核心逻辑的主机测试，`./Tests/run.sh`，不需要引擎
- `docs/DEVELOPMENT.md` 开发循环、调试手段、查 bug 的顺序；`Dev.ps1` 是对应的脚本
- `Tools/preflight.py` 发版预检（CI 也跑）
- `Tools/smoke_test.py` 编辑器内端到端冒烟（`Dev.ps1 smoke`）：造错资产 → 扫描 → 修复 → 校验
- `docs/PLAN.md` 规划与架构，`docs/design/ui-v2.html` 界面交互原型，`docs/NAMING_RULES.md` 内置命名方案（Epic + Allar）及来源，`docs/design/profile.md` 检查配置设计

## 用它检查资产

不开界面的用法（命令行、Python、MCP、JSON 报告、检查配置）见随插件分发的 skill：`AssetDoctorOne/Skills/asset-doctor/SKILL.md`（入口几十行，参考在 `references/`；`docs/AGENT_USAGE.md` 只是指路）。规范和规则的清单不写进文档，用 `-run=AssetDoctor -ListStandards` 现场输出。

## 改动规则

- 改判断逻辑：先在 `Tests/CoreTests.cpp`（命名用例在 `Private/Tests/NameSolverCases.inl`）加用例，再改 `Core/`，跑 `./Tests/run.sh`
- 给已有规范加一条规则：在 `Core/Standards.h` 里该规范的 `Rules` 加一行（id、`Order`、默认级别、是否自动修 / 深度 / 默认开、中英标题和说明）；规则列表、规范目录、规则页都由它生成，不加设置字段，不改界面 → `AssetDoctorTypes.h` 加 `FName` id → `AssetDoctorScanner.cpp` 的 `Scan`（深度规则放 `AssetDoctorDeepScan.cpp`）里用 `Planner.ForAsset("规范 id", 资产).IsOn("规则 id")` 决定跑不跑，用 `Level(…)` / `Number(…)` / `Text(…)` / `List(…)` 取级别和参数 → 判断逻辑先在 `Tests/CoreTests.cpp` 写用例 → 目录里规则总数写死在 `CoreTests.cpp` 的 `CatalogCases` 和 `Tools/smoke_test.py` 的 `automation_checks`，一起改 → `docs/PLAN.md` 功能表
- 规则要参数：同一个规范的 `Params` 加参数（id、中英标题、选项列表、默认值、要不要“自定义”），不用另写读取代码
- 加一套规范：`Standards.h` 的 `GetStandards()` 加一个 `FStandard`（规范 id 是规则 id 的前缀），扫描里用 `Planner.ForAsset("新规范 id", …)`（文件夹用 `ForFolder`）；数量与顺序写死的地方：`CoreTests.cpp` 的 `CatalogCases`、`Tools/smoke_test.py` 的 `automation_checks` 和 `ALL_STANDARDS`、`docs/design/profile.md` 的内置规范表、MCP 工具 `asset_doctor_list_standards` 的说明文字（`AssetDoctorMcp.cpp`）
- 给 agent 的 skill（`AssetDoctorOne/Skills/asset-doctor/`）：入口不超过 60 行，不抄规则 / 规范清单；文档里出现的命令行选项、Python 函数、MCP 工具、示例配置，预检和主机测试会对着代码查，改了命令或配置写法就同步改它
- 改内置命名方案的前缀表（`Core/NamingTable.h`）：同步改 `docs/NAMING_RULES.md`
- 界面文字用 `Tr(英文, 中文)`，两种语言都要写
- `FString::Printf` / `UE_LOG` 的格式串必须是 `TEXT("...")` 字面量，不能是三元表达式或变量；按语言二选一时把三元写在 `Printf` 外面（预检会查）
- 加了能自动修的规则：给问题填 `FixLabel`（或 `SuggestedName`），规则的 `bAutoFix` 设为 true，`fix_all`、面板 `OnFix`、`Tools/smoke_test.py` 一起改
- 引擎侧代码在这个环境里编不了：改完跑 `./Tests/run.sh` 和 `python3 Tools/preflight.py --strict`，并在 `docs/PLAN.md` 的“要顺带确认的假设”里记下凭记忆写的 API
- 改界面交互：先改 `docs/design/ui-v2.html` 原型，跑 `python Tools/proto_test.py`（脚本点一遍规则页，需要 Python Playwright 和本机 Edge / Chrome），再改 `SAssetDoctorPanel`
- 改图标：改 `Tools/make_icon.py` 再运行它，彩色 `Icon128.png` 和单色 `Icons/Glyph.svg`（16px）、`Icons/Toolbar.svg`（20px）一起重新生成，不手改图片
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
