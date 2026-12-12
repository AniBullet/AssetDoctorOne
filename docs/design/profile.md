# 检查配置（Profile）设计与实施计划

术语见 [GLOSSARY.md](../../GLOSSARY.md)，存放位置的决定见 [ADR 0001](../adr/0001-profile-as-json-in-config.md)。

## 目标

- 每个项目一份自己的检查配置：哪些资产按哪些规范、用什么参数查。
- 人以**选择**为主完成配置，几乎不填写；AI 通过一份 JSON 和一份规范目录就能读写，不开编辑器也行。
- 加规则 / 规范只动“规范描述 + 判断逻辑”，不再加设置字段、不改界面。
- 不在 Content 或项目别处留东西，没改过就零文件。

不做：同一项目内切换多套配置；用户自己定义新规范；表达式 / 脚本规则（第一版）。

## 模型

```
检查配置 ── 条目[] ── 规范（内置） ── 规则[]（固定 id、默认严重级别）
              │          └─ 参数（每个有选项列表，含“自定义”）
              └─ 选择器：文件夹[]、资产类型[]（都可空 = 全部）
           ── 排除的文件夹[]、忽略的资产[]、忽略的单条问题[]
```

### 内置规范

规范 id 就是现有规则 id 的前缀，**规则 id 一个不改**，基线、忽略列表、JSON 报告的使用方都不受影响。

| 规范 | 规则 | 主要参数（选项） |
|:--|:--|:--|
| Naming 命名 | Affix、Separators、Casing、Characters | 方案：Epic 官方（默认）/ Epic + 社区（Allar）/ 自定义（展开前缀表）；旧前缀 |
| Folder 文件夹 | Characters、Casing、Disallowed、Empty | 禁用名：常用（Assets、Asset）/ 自定义 |
| Location 位置 | PathTooLong、TopLevel、Maps | 路径上限：100 / 140 / 180 / 自定义；关卡文件夹：Maps / 自定义 |
| Texture 贴图 | PowerOfTwo、TooBig、Suffix、NormalMap、Linear | 最大尺寸：2048 / 4096 / 8192；后缀表：常用 / 自定义（规则默认关，查不查由规则勾选决定） |
| StaticMesh 静态网格 | NoLODs、LightmapUVs（深度） | 无 LOD 面数上限：2 万 / 5 万 / 10 万 |
| Usage 引用 | BrokenReference、Unreferenced | — |
| Blueprint 蓝图（深度） | Compile、LooseNodes、FunctionSize、FunctionDescription、VariableTooltip | 函数节点上限：30 / 50 / 100 |
| Sound 音频（深度） | SampleRate | 允许采样率：22.05k+44.1k+48k（默认）/ 44.1k+48k / 自定义 |

深度规则仍只在深度扫描时跑，“深度”是规则的属性，不影响配置怎么写。

### 一个资产被多条条目管到时

对每个资产、每个规范，挑**最具体**的那条条目，它说了算（整条替换，不合并参数）：

1. 文件夹限定越深越具体；没限定文件夹最不具体。
2. 文件夹一样深时，限定了资产类型的更具体。
3. 还一样时，排在后面的优先。

配置里没出现的规范用它的内置默认（开 / 关、默认参数），所以插件升级加了新规范，旧配置照常工作。

### 文件

```json
{
  "version": 1,
  "entries": [
    { "standard": "Naming", "params": { "scheme": "EpicAllar" } },
    { "standard": "Naming", "folders": ["/Game/ThirdParty"], "enabled": false },
    { "standard": "Texture", "params": { "maxSize": 4096 },
      "rules": { "Texture.PowerOfTwo": "off", "Texture.TooBig": "error" } },
    { "standard": "Texture", "folders": ["/Game/UI"], "rules": { "Texture.PowerOfTwo": "off" } }
  ],
  "excludedFolders": ["/Game/Developers"],
  "ignoredAssets": [],
  "ignoredIssues": ["Naming.Affix|/Game/Env/rock"]
}
```

- 第一次改动时写出完整内容（默认条目全写进去），所见即所得；之后只按用户操作增删。
- 写出的文本格式固定：2 空格缩进，列表一项一行，成员顺序固定（`version`、`entries`、`excludedFolders`、`ignoredAssets`、`ignoredIssues`；条目内 `standard`、`folders`、`types`、`enabled`、`params`、`rules`），所以 diff 只出现真改动的行。条目里与规则默认级别相同的 `rules` 项不写（读回来也会丢掉）；参数写出当前值，默认值也写。
- 写之前先签出已有的文件，新文件写完后标记添加；“恢复默认”删除文件（版本控制下标记删除），并清掉本次会话里没写进文件的改动。
- `rules` 里一条规则可设 `off` / `error` / `warning` / `info`，不写就是默认。
- 读不懂的字段保留不丢、在面板和命令行里报出来，不静默忽略。读取规则（`Core/ProfileReader.h`）：
  - 不认识的字段名、参数名、规则 id、规范 id 是“未知字段”；认识的字段但值不合适是“无效值”。每一处报出位置（`entries[2].params.maxSize`）和中英说明。
  - 无效值按没写处理（参数用默认、级别用默认），不会悄悄变成“关”；文件其余部分照常生效。
  - 条目的 `folders` / `types` 写错（非列表、不以 `/` 开头、空项）时，整条条目不生效，免得范围被悄悄放宽成“全部”。条目缺 `standard` 或规范 id 不存在，整条不生效。
  - 缺 `version` 或版本比插件认得的新，报出但仍按认得的部分读。
  - `excludedFolders` 没写 = 内置的（`/Game/Developers`、`/Game/L10N`）；写 `[]` = 什么都不排除。`entries`、`ignoredAssets`、`ignoredIssues` 没写 = 空。
  - 文件不是合法 JSON（或根不是对象）时整份不生效：面板和 Python 那次扫描用插件内置默认，并在横幅 / JSON 报告的 `profile`（`unreadable: true` 和原因）里报出；命令行不扫描，以退出码 2 结束。项目只要有 `Profile.json`，旧 `DefaultAssetDoctorOne.ini` 就不会被拿来顶替，读不懂也一样。
  - 写文件（“忽略”）在读到的 JSON 上加一行，不重写整份，所以未知字段和成员顺序原样保留；文件不是合法 JSON、或要加的字段不是列表时不动文件，那次改动只在本次会话生效，并在横幅里说明。
- 命名方案“自定义”的前缀表：键是完整类路径（`"/Script/Engine.StaticMesh"`，不是短名），值是前缀文本，或 `{ "prefix": "A_", "suffix": "_Cue", "parent": "/Script/Engine.ActorComponent" }`，同一个类要多个前缀时写成它们的数组（`"/Script/Engine.Material": ["M_", "PPM_"]`）。前缀和后缀至少有一个。
- 选择器的两个字段叫 `folders` 和 `types`，都可省略（省略 = 全部）。
- 参数值不在该参数的选项里就是自定义值：数字写数字，名称写字符串，列表写数组，命名前缀表写对象（`"scheme": { "/Script/Engine.StaticMesh": "SM_" }`，写法见下）。选项值写成字符串或数字（`"maxSize": 4096`、`"scheme": "epic"`）。
- 参数的选项里没有“关”：要关一项检查就取消对应规则的勾选（`rules` 里写 `off`）；默认关的规则（`Texture.Suffix`、`Usage.Unreferenced`）勾选后写成它的严重级别。

## 界面（先改 `docs/design/ui-v2.html` 原型）

面板加“规则”页：

- 左边一列规范（名称、开着几条规则或“关”、深度检查的标一下），末尾是“不检查的文件夹”和“更多”；右边是选中的那个：标题和“启用”、范围页签（每个条目一个，第一个是“全部资产”）、参数表、规则行。
- 参数是下拉（只有选“自定义”才出现输入框）；规则是勾选框加一个严重级别下拉，关着的规则显示“关”；文件夹用内容浏览器的路径选择器点选，类型用类选择器。
- “+ 单独设置”展开一条小条，先选范围再“添加”，新页签直接选中；“恢复默认”删掉配置文件。没有“全部资产”条目的规范说明它用内置默认，给一个按钮加上这一条。
- 结果页的“忽略”照旧，写进同一个文件（先签出，新文件标记添加）。

界面按规范描述生成，所以新规范自动出现在下拉里。

规则页的存取（`SAssetDoctorRulesPage`、`Core/ProfileEdit.h`、`AssetDoctorProfileStore::SaveProfile`）：

- 每处改动（下拉、勾选、输入框回车 / 失焦、选择器、加删行）立刻存盘，没有“保存”按钮；没改动（选了同一项）不写文件。没有文件时第一次改动写出全部（旧项目设置在生效的话也一并写进去），之后在文件原样上替换条目、排除的文件夹和两个忽略列表，**根上不认识的成员和 `version` 原样保留**。
- 文件里读不懂的部分（未知字段、无效值、范围写错的条目）页内用橙字列出，从这页保存时保留：没改动的条目原样不动（无效值也留着，照样报出）；改动的条目按页面重写，但条目里不认识的字段、参数名、规则 id 留着，只有无效值换成页面上显示的值；读不了的条目（范围写错、规范不存在）留在原位。条目靠读取时记下的位置（`FEntry::FileIndex`）对回文件。文件不是合法 JSON 时页面只读，只能“恢复默认”。
- 写不进去（只读、磁盘错误）时不保存，页内提示原因，页面回到文件里实际的样子；版本控制签出 / 标记添加失败时已保存，提示请自己处理。
- 输入框里的自定义值不合规时变红、不存；“自定义…”里的值恰好等于某个选项时，文件里写成那个选项（读回来就是选项），页面在你换走之前仍显示“自定义…”。
- 回到“体检结果”页时，如果规则页改过配置，自动重扫一次。

## 代码改动

| 位置 | 改什么 |
|:--|:--|
| `Core/Standards.h`（新） | 规范描述：id、规则、默认严重级别、参数及选项、默认条目；纯 C++ |
| `Core/Profile.h`（新） | 配置的数据结构、条目解析（上面的“最具体”规则）、参数取值；纯 C++，主机测 |
| `Tests/CoreTests.cpp` | 解析优先级、默认补齐、未知字段、规则覆盖的用例，先写 |
| `AssetDoctorProfileStore`（新） | 读写 `Profile.json`（UE 的 JSON 解析 → Core 结构）、签出 / 标记添加、零文件默认、从旧 ini 迁移 |
| `AssetDoctorScanner.cpp` | `Settings->bXxx` 换成“对这个资产 / 文件夹解析出的条目”；`GetRules` 来自规范描述 |
| `AssetDoctorDeepScan.cpp` | 同上 |
| `AssetDoctorOneSettings` | 只剩个人偏好（新资产命名提示、改名后清重定向器），改成每人自己的编辑器偏好设置；其余字段删除 |
| `SAssetDoctorPanel` | 规则页；忽略写配置文件 |
| 命令行 / Python / MCP | 新增：列出规范目录（JSON）、校验配置文件；扫描可指定另一份配置文件（CI 试新约定用） |
| `Tools/smoke_test.py` | 加：写一份配置 → 扫描 → 文件夹覆盖生效 → 删配置回默认 |
| 文档 | `PLAN.md` 架构与取舍、`AGENT_USAGE.md` 改为指向 skill、`NAMING_RULES.md` 改为“方案”、`AGENTS.md` 的“加一条规则”流程 |

### 迁移

项目有 `Config/DefaultAssetDoctorOne.ini` 而没有 `Profile.json` 时：

- 打开编辑器几秒后，把与默认不同的值转成 `Profile.json`（`Core/LegacyIni.h` 读 ini 文本，`LegacySettings.h` 拼成配置，`ProfileWriter.h` 写出），弹一次提示，带“删除旧配置”和“保留”两个按钮，**不自动删**。
- 写出 `Profile.json` 后，在旧文件自己的段里加一行标记 `MigratedToProfile=True`（上面一行注释说明，其余内容原样不动；`Core/LegacyIni.h` 的 `MarkLegacyIniMigrated`），和 `Profile.json` 一样先签出、新文件标记添加，提交后全队都有这个标记。带标记的旧文件不再被读、不再迁移，**`Profile.json` 被删掉（“恢复默认”或手动删）之后也一样**，所以“恢复默认”就是插件内置默认，“保留”按钮说的“不会再问”也成立。
- 标记写不进去（只读等）：`Profile.json` 照样生效，提示如实说明旧文件没标记上、`Profile.json` 被删后它会重新生效、请删掉它。
- “恢复默认”删 `Profile.json` 之前，如果旧文件还会生效（没有标记、与默认不同），先给它补上标记；补不上就不删，提示原因，免得删完旧设置回来。
- 旧文件里的值与默认全都相同（或只有空的段）：不生成文件，不提示。
- 写不进去（目录建不了、只读）：提示说明，旧值照常生效，下次打开编辑器再试。
- 命令行和 Python 不写文件：遇到这种项目按旧值在内存里扫描，JSON 报告多一个顶层 `legacyIni`（旧文件路径），命令行打一行 `Warning`。Python 里可以调 `migrate_legacy_settings()` 代替编辑器做迁移，`delete_legacy_settings()` 删旧文件。
- 旧 ini 是 UE 写的：数组每项一行 `+Key=`，没有的键取默认（编辑器不写空数组，读回来也是默认），结构体 `(AssetClass="…",ParentClass=None,Prefix="…",Suffix="")`。命名表与内置表相同（`/Script/Engine.UserDefinedStruct` 与 `/Script/CoreUObject.UserDefinedStruct` 算同一个类，重复的行算一行）就不写自定义表。
- 个人偏好（`bNotifyOnNewAssets`、`bFixRedirectorsAfterRename`）不进 `Profile.json`；旧文件里不是默认值时，迁移时写进执行迁移的人自己的编辑器偏好（`Saved/Config/…/EditorPerProjectUserSettings.ini`）。别的队友不受影响。

## 给 agent 的 skill

放在插件里 `AssetDoctorOne/Skills/asset-doctor/`，随插件分发，用户复制到自己 agent 的 skills 目录。三层：

1. `SKILL.md`（几十行）：这是什么；三件事——检查、修复、改检查配置；各给一条命令；遇到什么再读哪份参考。
2. `references/profile.md`：配置文件结构、优先级规则、“从项目现有命名推出一份配置”的步骤（先扫一遍看哪些前缀占多数 → 选最接近的方案 → 只把差异写成覆盖 → 校验 → 再扫对比）。`references/automation.md`：命令行、Python、MCP、基线、退出码。
3. 规范目录不写进文档，由工具现场输出（`-ListStandards` / Python / MCP），文档永远不会和代码对不上。

## 实施顺序

1. 原型：`ui-v2.html` 加规则页。
2. Core：规范描述 + 配置解析 + 测试（`./Tests/run.sh`）。
3. 存取与迁移；扫描器、深度扫描改用配置；删设置字段。
4. 面板规则页。
5. 命令行 / Python / MCP 新入口；skill；文档。
6. 验证：`./Tests/run.sh`、`python3 Tools/preflight.py --strict`、`BuildAllEngines.ps1`、`Dev.ps1 smoke`。

## 要确认的假设

- `Config/` 下自建子目录里的 .json 不会被打包流程拷进包（插件是编辑器模块，即使拷了也无害）。
- 内容浏览器的路径选择器（`SPathPicker`）和类选择器在 5.1–5.9 接口一致。
- `FJsonSerializer` 写出的缩进格式稳定，保证 diff 只出现真改动的行。
