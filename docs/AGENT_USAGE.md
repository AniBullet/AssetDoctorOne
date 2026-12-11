# 给 AI Agent / 自动化脚本用

Asset Doctor 可以不开界面使用。三条路径，输出同一份 JSON。

| 场景 | 用法 |
|:---|:---|
| 编辑器没开（CI、命令行 agent） | 命令行 `-run=AssetDoctor` |
| 编辑器开着，能跑 Python（MCP、远程执行） | `unreal.AssetDoctorLibrary` |
| 编辑器工具蓝图 | 节点分类 `Asset Doctor` |
| 编辑器开着，项目启用了引擎自带的 MCP 插件（UE 5.8+） | MCP 工具 `asset_doctor_scan` / `asset_doctor_fix` / `asset_doctor_suggest_name` / `asset_doctor_list_standards` / `asset_doctor_validate_profile`，参数说明随工具下发 |

## 命令行

```bat
UnrealEditor-Cmd.exe "D:\Proj\Proj.uproject" -run=AssetDoctor /Game/Env /Game/Char -Json=D:\out\report.json -FailOn=warning -unattended -nopause
```

| 参数 | 含义 | 默认 |
|:---|:---|:---|
| `/Game/...` | 要检查的内容文件夹，可多个，含子文件夹 | `/Game` |
| `-Json[=路径]` | 写 JSON 报告 | 不写；不给路径则 `Saved/AssetDoctorOne/Report.json` |
| `-Html` | 写 HTML 报告到 `Saved/AssetDoctorOne/` | 不写 |
| `-Deep` | 加跑深度规则（会加载蓝图、静态网格、音频，慢） | 关 |
| `-FailOn=error\|warning\|info\|none` | 出现该级别及以上问题时退出码为 1 | `error` |
| `-Baseline=文件` | 该文件（之前的 JSON 报告）里已有的问题视为已知：不列出、不计入退出码 | 不用 |
| `-UpdateBaseline` | 用本次结果重写 `-Baseline` 指向的文件，退出码 0 | |
| `-Profile=文件` | 这次扫描用这份检查配置，不用项目自己的（上线新约定前试跑），见下面“检查配置的入口” | 项目自己的 |

退出码：`0` 通过，`1` 有达到 `FailOn` 级别的问题，`2` 报告写不出去、基线读不了、`-Profile` 指的文件不存在，或检查配置文件不是合法 JSON。

老项目接入：先存一份基线，之后 CI 只拦新增的问题，老问题慢慢清。问题按“规则 + 资产路径”匹配，资产改名或移动后会算作新问题。带基线时 `-Json` / `-Html` 里也只有新增的问题。相对路径从项目目录算起。`-UpdateBaseline` 那一次只写基线，不写其他报告。

```bat
:: 一次性：把现状存成基线，提交进仓库
UnrealEditor-Cmd.exe Proj.uproject -run=AssetDoctor /Game -Baseline=D:\Proj\Build\AssetDoctorBaseline.json -UpdateBaseline
:: CI：只对基线之外的问题失败
UnrealEditor-Cmd.exe Proj.uproject -run=AssetDoctor /Game -Baseline=D:\Proj\Build\AssetDoctorBaseline.json -FailOn=warning
```

每个问题也会打一行日志：`[warning] Naming.Affix  /Game/Env/rock  -> SM_Rock`

## Python（编辑器内）

```python
import json, unreal

report = json.loads(unreal.AssetDoctorLibrary.scan_to_json(["/Game/Env"], False))
for issue in report["issues"]:
    print(issue["severity"], issue["rule"], issue.get("asset", issue["folder"]), issue.get("suggestedName", issue.get("detail", "")))

unreal.AssetDoctorLibrary.suggest_name("/Game/Env/rock")   # -> "SM_Rock"，名字没问题时返回 ""
unreal.AssetDoctorLibrary.fix_naming(["/Game/Env"])        # 按建议改名，返回改了几个
unreal.AssetDoctorLibrary.fix_all(["/Game/Env"])           # 改名 + 改设置类修复（法线贴图压缩、数据贴图 sRGB）
```

`fix_naming` 改名后会顺手清理重定向器（设置里 `bFixRedirectorsAfterRename` 可关）。稳妥起见之后再存一次：`unreal.EditorAssetLibrary.save_directory("/Game/Env")`。

## JSON 结构

```json
{
  "tool": "AssetDoctorOne",
  "schema": 1,
  "scope": "/Game/Env",
  "deep": false,
  "assets": 120,
  "assetsWithIssues": 7,
  "errors": 1, "warnings": 5, "infos": 2,
  "redirectors": 0,
  "autoFixable": 5,
  "byRule": { "Naming.Affix": 4, "Naming.Casing": 1, "Folder.Characters": 1, "Texture.PowerOfTwo": 2 },
  "issues": [
    {
      "rule": "Naming.Affix",
      "severity": "warning",
      "title": "命名 · 类型前缀 / 后缀",
      "folder": "/Game/Env",
      "asset": "/Game/Env/rock",
      "name": "rock",
      "class": "/Script/Engine.StaticMesh",
      "suggestedName": "SM_Rock"
    },
    {
      "rule": "Folder.Characters",
      "severity": "error",
      "title": "文件夹 · 非法字符",
      "folder": "/Game/新建文件夹",
      "detail": "影响 12 个资产",
      "howToFix": "在内容浏览器里给文件夹改名，再对上级文件夹执行“修复重定向器”。"
    }
  ]
}
```

- 有 `fix` = 可以一键修复（`fix_all` 会做）：改贴图设置，或删除空文件夹。内容是将要做的改动
- `redirectors`（顶层）= 范围内残留的重定向器数量
- `autoFixable`（顶层）= `fix_all` 能修掉的问题数；`byRule` = 每条规则的问题数。先看这两个再决定要不要遍历 `issues`
- 有 `suggestedName` = 可以自动改名修复；`suggestedName` 和 `fix` 都没有 = 需要人工处理，具体情况在 `detail`，做法在 `howToFix`
- 没有 `asset` 字段 = 问题出在文件夹本身
- `rule` 和字段名是稳定的，可以按它写判断；`title`、`detail`、`howToFix` 是给人看的文字，随编辑器语言变，不要解析

## 检查配置文件

项目里有 `Config/AssetDoctorOne/Profile.json` 时，面板、命令行、Python、MCP 的扫描都按它执行；没有这个文件就用内置默认；项目还留着旧版的 `Config/DefaultAssetDoctorOne.ini` 且值与默认不同时，按旧值扫描（见下面“旧项目设置的迁移”）。结构和优先级规则见 [design/profile.md](design/profile.md)。

- 每个问题的 `severity` 是检查配置给这条规则在这个位置定的级别，可能和规则的默认级别不同；顶层 `errors` / `warnings` / `infos` 按它统计，`-FailOn` 也按它判断
- 文件里有读不懂的字段或无效值时，命令行每处打一行 `Warning`（`Asset Doctor: profile: entries[0].params.maxSzie: ...`），其余部分照常生效；JSON 报告多一个 `profile` 对象：`{"file": 路径, "unreadable": false, "problems": ["entries[0].params.maxSzie: ..."]}`，没有这个文件时报告里没有 `profile`
- 文件不是合法 JSON 时：命令行报 `Error` 并以退出码 `2` 结束，什么都没检查；Python / MCP 的报告里 `profile.unreadable` 为 `true`，那次扫描改用内置默认（有旧 ini 时按旧 ini）
- 面板里同样会在结果页上方列出这些问题

## 旧项目设置的迁移

老版本把规则放在 `Config/DefaultAssetDoctorOne.ini`（项目设置）。新版本打开编辑器后把其中与默认不同的值转成 `Config/AssetDoctorOne/Profile.json`，弹一次提示，旧文件由人决定删不删。命令行和 Python 不写文件：

- 项目有这个 ini、没有 `Profile.json` 时，扫描按旧值进行，JSON 报告顶层多一个 `"legacyIni": "<旧文件路径>"`，命令行打一行 `Warning`（`Asset Doctor: the project has no profile file, so the old project settings in ... were used`）。报告里的问题和迁移之后一致。
- 想在没有编辑器界面的环境里完成迁移：`unreal.AssetDoctorLibrary.migrate_legacy_settings()`，返回 `{"migrated", "failed", "legacyFile", "profileFile", "notice"}`；已有 `Profile.json`、没有旧文件、旧值与默认相同时什么都不做（`migrated` 为 `false`）。迁移完用 `delete_legacy_settings()` 删旧文件（版本控制下标记删除）。
- ini 里的“新资产命名提示”“改名后清重定向器”不进 `Profile.json`，是每人自己的编辑器偏好。

## 检查配置的入口

三件事，命令行、Python、MCP 都有：看规范目录、校验一份检查配置文件、扫描时用另一份检查配置文件。

| 要做的 | 命令行（`-run=AssetDoctor`，不开界面） | Python（编辑器内） | MCP 工具 |
|:---|:---|:---|:---|
| 规范目录 | `-ListStandards [-Json=文件]`，默认写 `Saved/AssetDoctorOne/Standards.json` | `unreal.AssetDoctorLibrary.list_standards()` | `asset_doctor_list_standards` |
| 校验配置文件 | `-ValidateProfile[=文件] [-Json[=文件]]`，不给文件就校验项目自己的 | `validate_profile(文件)`，空串 = 项目自己的 | `asset_doctor_validate_profile`（参数 `file`） |
| 用另一份配置扫描 | `/Game ... -Profile=文件` | `scan_to_json_with_profile(["/Game"], False, 文件)` | `asset_doctor_scan` 的参数 `profile_file` |

相对路径从项目目录算起。

**规范目录**完全由规范描述生成，所以和代码永远一致，写配置文件前先读它，不要凭记忆：

```json
{
  "tool": "AssetDoctorOne", "schema": 1,
  "profile": { "file": "Config/AssetDoctorOne/Profile.json", "version": 1, "ruleLevels": ["off", "error", "warning", "info"],
               "precedence": { "en": "...", "zh": "..." }, "fileFields": [ ... ], "entryFields": [ ... ] },
  "standards": [
    {
      "id": "Texture", "title": { "en": "Textures", "zh": "贴图" }, "deep": false,
      "rules": [ { "id": "Texture.TooBig", "severity": "warning", "defaultLevel": "warning", "defaultOn": true, "autoFix": true, "deep": false,
                   "title": { "en": "...", "zh": "..." }, "why": { "en": "...", "zh": "..." }, "howToFix": { "en": "...", "zh": "..." } } ],
      "params": [ { "id": "maxSize", "title": { "en": "Largest size", "zh": "最大尺寸" }, "kind": "number", "default": 8192,
                    "options": [ { "value": 2048, "title": { "en": "2048", "zh": "2048" } }, ... ],
                    "allowCustom": true, "custom": { "type": "number", "description": { "en": "...", "zh": "..." } } } ],
      "defaultEntry": { "standard": "Texture", "params": { "maxSize": 8192, "...": "..." }, "rules": {} }
    }
  ]
}
```

- `rules[].defaultLevel` 是不写时的级别（`off` = 默认不开，`defaultOn` 为 `false`）；`severity` 是打开后的级别；`deep` 的规则只在深度扫描里跑
- `params[].options[].value` 就是配置文件里该参数要写的值（数字参数是数字）；`kind` 为 `list` 的选项多一个 `items`，是这个选项代表的列表；`custom` 说明自定义值写成什么形状；`allowCustom` 为 `false` 时只能选选项
- `defaultEntry` 是这套规范没有条目管到时用的条目，写法就是配置文件里一个条目的写法
- `profile.precedence` 说明多个条目都管到同一个资产时谁生效

**校验结果**：

```json
{ "tool": "AssetDoctorOne", "schema": 1, "file": "D:/Proj/Config/trial.json", "valid": false, "unreadable": false, "entries": 2,
  "problems": [ { "kind": "unknownField", "path": "entries[0].params.maxSzie", "message": { "en": "...", "zh": "..." } } ] }
```

`kind` 是 `unknownField`（不认识的字段、参数、规则、规范）或 `invalidValue`（认识但值不对）；`path` 是问题在文件里的位置；`unreadable` 为 `true` 是文件不存在或不是合法 JSON（`problems` 里写原因）。`valid` 为 `false` 时命令行 `-ValidateProfile` 以非零退出码结束：`1` 文件有问题，`2` 文件不存在或不是合法 JSON；每个问题打一行 `Error` 日志。没有项目自己的检查配置文件时 `-ValidateProfile` 说一声没有、退出码 `0`；Python / MCP 返回 `valid: true`、`file: ""`。

**用另一份配置扫描**：结果和“把那个文件当作项目的检查配置再扫描”一致，JSON 报告的 `profile.file` 写的是那个文件，其余照常（基线、`-FailOn`、`-Json` 都能同时用）。项目自己的文件不会被改动。文件里有读不懂的字段时和项目自己的文件一样：每处打一行 `Warning`，其余照常扫描；想让写错的配置直接失败，先跑一次 `-ValidateProfile` 看退出码。文件不存在或不是合法 JSON 时什么都不扫：命令行报 `Error` 退出码 `2`，Python / MCP 返回 `{"error": "...", "profile": {校验结果}}`（MCP 里是错误结果）。

## 忽略

检查配置文件 `Config/AssetDoctorOne/Profile.json` 里三个列表，扫描结果（界面、命令行、JSON）都会跳过它们：

| 字段 | 含义 | 例子 |
|:---|:---|:---|
| `excludedFolders` | 文件夹里的东西都不查（不写这个字段 = 内置的 `/Game/Developers`、`/Game/L10N`） | `/Game/ThirdParty` |
| `ignoredAssets` | 这个资产什么都不查 | `/Game/Env/Rock` |
| `ignoredIssues` | 只忽略一条发现：`规则 id\|路径` | `Texture.PowerOfTwo\|/Game/UI/T_Logo` |

面板里点“忽略”就是往这三个列表加一行；Python（`unreal.AssetDoctorLibrary`）有同样的四个调用，返回 `True` 表示已写进文件，`False` 表示只在本次编辑器会话生效（文件只读、不是合法 JSON 等，原因在输出日志里）：

```python
unreal.AssetDoctorLibrary.ignore_issue("Naming.Affix", "/Game/Env/rock")   # ignoredIssues
unreal.AssetDoctorLibrary.ignore_asset("/Game/Env/rock")                   # ignoredAssets
unreal.AssetDoctorLibrary.exclude_folder("/Game/ThirdParty")               # excludedFolders
unreal.AssetDoctorLibrary.restore_default_profile()                        # 删除 Profile.json，回到内置默认
```

项目里还没有这个文件时，第一次写入会写出完整内容（每套规范的默认条目、排除的文件夹）加这一条；之后在文件原样上加一行，不认识的字段保留。接了版本控制时，写之前先签出，新文件标记添加。

## 规则 id

| id | 含义 | 级别 | 自动修复 |
|:---|:---|:---|:---|
| `Naming.Affix` | 类型前缀 / 后缀不对 | warning | 是 |
| `Naming.Separators` | 分隔符不是单个下划线 | warning | 是 |
| `Naming.Casing` | 单词首字母没大写 | warning | 是 |
| `Naming.Characters` | 资产名有非英文字符 | error | 否 |
| `Folder.Characters` | 文件夹名有空格、中文、符号 | error | 否 |
| `Folder.Casing` | 文件夹名小写开头 | warning | 否 |
| `Folder.Disallowed` | 文件夹名在禁用列表 | warning | 否 |
| `Folder.Empty` | 空文件夹 | info | 是（删除） |
| `Location.PathTooLong` | 资产路径过长 | error | 否 |
| `Location.TopLevel` | 资产直接放在内容根目录 | warning | 否 |
| `Location.Maps` | 关卡不在关卡文件夹 | warning | 否 |
| `Texture.PowerOfTwo` | 贴图尺寸不是 2 的幂 | info | 否 |
| `Texture.TooBig` | 贴图超过尺寸上限，且没设“最大纹理尺寸” | warning | 是（改设置） |
| `Texture.Suffix` | 贴图没有约定的用途后缀（默认关） | warning | 否 |
| `Texture.NormalMap` | 法线贴图的压缩设置不对或开着 sRGB | warning | 是（改设置） |
| `Texture.Linear` | 数据贴图（_ORM、_R、_Mask…）开着 sRGB | warning | 是（改设置） |
| `StaticMesh.NoLODs` | 高面数网格没有 LOD 也没开 Nanite | warning | 否 |
| `Usage.Unreferenced` | 没有被任何资产引用（默认关） | info | 否 |
| `Usage.BrokenReference` | 引用了已经不存在的资产（已删、移走或插件没启用） | error | 否 |
| `Blueprint.Compile` | 蓝图编译有错误或警告（深度） | error | 否 |
| `Blueprint.LooseNodes` | 蓝图里有没连线的节点（深度） | info | 否 |
| `Blueprint.FunctionSize` | 蓝图函数节点太多（深度） | warning | 否 |
| `Blueprint.FunctionDescription` | 公开函数没有描述（深度） | info | 否 |
| `Blueprint.VariableTooltip` | 可编辑变量没有提示（深度） | info | 否 |
| `StaticMesh.LightmapUVs` | 光照 UV 缺失或有问题（深度） | warning | 否 |
| `Sound.SampleRate` | 采样率不在允许列表（深度） | warning | 否 |

## 规则在哪改

`Config/AssetDoctorOne/Profile.json`，见上面“检查配置文件”。纯文本，可以直接读写；改完下次扫描生效。老版本的 `Config/DefaultAssetDoctorOne.ini` 只在迁移时读一次，之后不再生效。

## 给 agent 的建议流程

1. `scan_to_json` 或命令行拿报告
2. 有 `suggestedName` 或 `fix` 的交给 `fix_all`（只想改名用 `fix_naming`），然后保存
3. 没有 `suggestedName` 的按 `rule` 分类、连同 `howToFix` 汇报给人，不要自己移动文件夹或资产
4. 再扫一次确认
