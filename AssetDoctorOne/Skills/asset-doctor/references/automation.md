# 自动化入口

三条路径，输出同一份 JSON；要给人看的报告另写一份单文件 HTML（摘要 + 按规则分组的问题、原因、怎么修）。

| 功能 | 命令行 | Python（`unreal.AssetDoctorLibrary`） | MCP |
|:---|:---|:---|:---|
| 扫描出 JSON | `-Json[=文件]` | `scan_to_json` / `scan_to_json_with_profile` | `asset_doctor_scan` |
| 扫描出 HTML 报告 | `-Html[=文件]` | `scan_to_html` | `asset_doctor_scan` 加 `html` / `html_file` |
| 用另一份配置试跑 | `-Profile=文件` | `scan_to_json_with_profile` / `scan_to_html` 的配置参数 | `asset_doctor_scan` 加 `profile_file` |
| 只拦新增（基线） | `-Baseline` / `-UpdateBaseline` | — | — |
| 规范目录 | `-ListStandards` | `list_standards` | `asset_doctor_list_standards` |
| 校验配置文件 | `-ValidateProfile` | `validate_profile` | `asset_doctor_validate_profile` |
| 建议名 | — | `suggest_name` | `asset_doctor_suggest_name` |
| 自动修复 | — | `fix_naming` / `fix_all` | `asset_doctor_fix`（`naming_only`） |
| 忽略、排除、恢复默认 | — | `ignore_issue` / `ignore_asset` / `exclude_folder` / `restore_default_profile` | — |
| 迁移旧设置 | — | `migrate_legacy_settings` / `delete_legacy_settings` | — |

| 场景 | 用法 |
|:---|:---|
| 编辑器没开（CI、命令行 agent） | 命令行 `-run=AssetDoctor` |
| 编辑器开着，能跑 Python（远程执行）；或编辑器没开，用 `-run=pythonscript -script=脚本.py` 跑 | `unreal.AssetDoctorLibrary` |
| 编辑器开着，项目启用了引擎自带的 MCP 插件（UE 5.8+） | MCP 工具 `asset_doctor_scan` / `asset_doctor_fix` / `asset_doctor_suggest_name` / `asset_doctor_list_standards` / `asset_doctor_validate_profile`，参数说明随工具下发 |

## 命令行

```bat
UnrealEditor-Cmd.exe "D:\Proj\Proj.uproject" -run=AssetDoctor /Game/Env /Game/Char -Json=D:\out\report.json -FailOn=warning -unattended -nopause
```

| 参数 | 含义 | 默认 |
|:---|:---|:---|
| `/Game/...` | 要检查的内容文件夹，可多个，含子文件夹 | `/Game` |
| `-Json[=路径]` | 写 JSON 报告；不给路径则 `Saved/AssetDoctorOne/Report.json`。相对路径从引擎可执行文件所在目录算，写绝对路径 | 不写 |
| `-Html[=路径]` | 写 HTML 报告；不给路径则 `Saved/AssetDoctorOne/Report_时间.html`。相对路径从项目目录算。写不出去时退出码 `2` | 不写 |
| `-Deep` | 加跑深度规则（会加载蓝图、静态网格、音频，慢） | 关 |
| `-FailOn=error\|warning\|info\|none` | 出现该级别及以上问题时退出码为 1 | `error` |
| `-Baseline=文件` | 该文件（之前的 JSON 报告）里已有的问题视为已知：不列出、不计入退出码 | 不用 |
| `-UpdateBaseline` | 用本次结果重写 `-Baseline` 指向的文件，退出码 0 | |
| `-Profile=文件` | 这次扫描用这份检查配置，不用项目自己的（上线新约定前试跑） | 项目自己的 |
| `-ListStandards` + `-Json=文件` | 输出规范目录，不扫描；不给 `-Json` 则 `Saved/AssetDoctorOne/Standards.json` | |
| `-ValidateProfile=文件`（可加 `-Json=文件`） | 校验检查配置文件，不扫描；不给文件就校验项目自己的 | |

退出码：`0` 通过，`1` 有达到 `FailOn` 级别的问题（`-ValidateProfile` 时是文件有问题），`2` 报告写不出去、基线读不了、`-Profile` 指的文件不存在，或检查配置文件不是合法 JSON。

**基线（老项目接入）**：先存一份基线，之后 CI 只拦新增的问题，老问题慢慢清。问题按“规则 + 资产路径”匹配，资产改名或移动后算新问题。带基线时 `-Json` / `-Html` 里也只有新增的问题。`-UpdateBaseline` 那一次只写基线，不写其他报告。相对路径从项目目录算起。

```bat
:: 一次性：把现状存成基线，提交进仓库
UnrealEditor-Cmd.exe Proj.uproject -run=AssetDoctor /Game -Baseline=D:\Proj\Build\AssetDoctorBaseline.json -UpdateBaseline
:: CI：只对基线之外的问题失败
UnrealEditor-Cmd.exe Proj.uproject -run=AssetDoctor /Game -Baseline=D:\Proj\Build\AssetDoctorBaseline.json -FailOn=warning
```

每个问题也会打一行日志：`[warning] Naming.Affix  /Game/Env/rock  -> SM_Rock`。检查配置里有读不懂的字段时，每处一行 `Warning`，其余照常扫描；想让写错的配置直接失败，先跑 `-ValidateProfile` 看退出码。

## Python

```python
import json, unreal

api = unreal.AssetDoctorLibrary
report = json.loads(api.scan_to_json(["/Game/Env"], False))        # 第二个参数 True = 深度
trial = json.loads(api.scan_to_json_with_profile(["/Game/Env"], False, "D:/trial.json"))   # 用另一份配置文件扫描，"" = 项目自己的
catalog = json.loads(api.list_standards())                          # 规范目录
check = json.loads(api.validate_profile("D:/trial.json"))           # 校验，"" = 项目自己的
html = api.scan_to_html(["/Game/Env"], False, "D:/out/env.html", "")  # 写 HTML 报告，返回完整路径；"" 路径 = Saved/AssetDoctorOne 下新文件，最后的 "" = 项目自己的配置；写不出返回 ""
api.suggest_name("/Game/Env/rock")                                  # -> "SM_Rock"，名字没问题时返回 ""
api.fix_naming(["/Game/Env"])                                       # 只改名，返回改了几个
api.fix_all(["/Game/Env"])                                          # 改名 + 改设置类修复（法线贴图压缩、数据贴图 sRGB、最大纹理尺寸）+ 删空文件夹
```

`fix_naming` 改名后会顺手清理重定向器（编辑器偏好里 `bFixRedirectorsAfterRename` 可关）。稳妥起见之后再存一次：`unreal.EditorAssetLibrary.save_directory("/Game/Env")`。

MCP 的 `asset_doctor_scan` 加 `"html": true`（或 `"html_file": "路径"`）时，同一次扫描顺带写 HTML，返回的 JSON 多一个 `htmlReport`：文件完整路径，写不出时为 `""`。

## 报告 JSON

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
  "byRule": { "Naming.Affix": 4, "Naming.Casing": 1, "Texture.PowerOfTwo": 2 },
  "issues": [
    { "rule": "Naming.Affix", "severity": "warning", "title": "命名 · 类型前缀 / 后缀", "folder": "/Game/Env",
      "asset": "/Game/Env/rock", "name": "rock", "class": "/Script/Engine.StaticMesh", "suggestedName": "SM_Rock" },
    { "rule": "Folder.Characters", "severity": "error", "title": "文件夹 · 非法字符", "folder": "/Game/新建文件夹",
      "detail": "影响 12 个资产", "howToFix": "在内容浏览器里给文件夹改名，再对上级文件夹执行“修复重定向器”。" }
  ]
}
```

- `severity` 是检查配置给这条规则在这个位置定的级别，可能和规则的默认级别不同；顶层 `errors` / `warnings` / `infos` 按它统计，`-FailOn` 也按它判断。
- 有 `suggestedName` = 可以自动改名；有 `fix` = 可以一键改设置或删空文件夹，内容是将要做的改动；两个都没有 = 要人工处理，情况在 `detail`，做法在 `howToFix`。
- 没有 `asset` 字段 = 问题出在文件夹本身。`redirectors` = 范围内残留的重定向器数；`autoFixable` = `fix_all` 能修掉的问题数；`byRule` = 每条规则的问题数。先看这几个再决定要不要遍历 `issues`。
- 检查配置有问题时报告多一个 `profile` 对象：`{"file", "unreadable", "problems"}`；项目没有配置文件、旧版项目设置在起作用时多一个顶层 `legacyIni`。

## 规范目录和校验结果

`list_standards` / `-ListStandards` / `asset_doctor_list_standards` 输出：`profile`（文件位置、版本、规则级别、优先级说明、`fileFields`、`entryFields`）和 `standards[]`。每套规范有 `rules[]`（`id`、`defaultLevel`、`defaultOn`、`autoFix`、`deep`、中英 `title` / `why` / `howToFix`）、`params[]`（`options[].value` 就是文件里要写的值；`kind` 为 `list` 的选项带 `items`；`custom` 说明自定义值写成什么形状，`allowCustom` 为 `false` 时只能选选项）、`defaultEntry`（写法同文件里的一个条目）。

校验结果：`{"valid", "unreadable", "file", "entries", "problems": [{"kind", "path", "message": {"en", "zh"}}]}`。`kind` 是 `unknownField`（不认识的字段、参数、规则、规范）或 `invalidValue`（认识但值不对）；`path` 是问题在文件里的位置（`entries[0].params.maxSzie`）；`unreadable` 为 `true` 是文件不存在或不是合法 JSON。项目没有自己的检查配置时校验返回 `valid: true`、`file: ""`。

用另一份配置扫描时，结果和“把那个文件当作项目的检查配置”一致，报告里 `profile.file` 写的是那个文件，项目自己的文件不会被改动；文件不存在或不是合法 JSON 时什么都不扫（命令行退出码 `2`，Python 返回 `{"error", "profile"}`）。

## 忽略

扫描结果都会跳过检查配置里的 `excludedFolders`、`ignoredAssets`、`ignoredIssues`（含义见 [profile.md](profile.md)）。Python 有同样的写入调用，返回 `True` 表示已写进文件，`False` 表示只在本次编辑器会话生效（文件只读、不是合法 JSON 等，原因在输出日志里）：

```python
api.ignore_issue("Naming.Affix", "/Game/Env/rock")   # ignoredIssues
api.ignore_asset("/Game/Env/rock")                   # ignoredAssets
api.exclude_folder("/Game/ThirdParty")               # excludedFolders
api.restore_default_profile()                        # 删除 Profile.json，回到内置默认
```

项目里还没有这个文件时，第一次写入会写出完整内容（每套规范的默认条目、排除的文件夹）加这一条；之后在文件原样上加一行，不认识的字段保留。接了版本控制时，写之前先签出，新文件标记添加。这些调用会改项目文件，要人同意才用。

## 旧版项目设置

老版本把规则放在 `Config/DefaultAssetDoctorOne.ini`。项目有这个文件、没有 `Profile.json` 时：编辑器打开几秒后自动转成 `Profile.json` 并提示一次，旧文件里加一行 `MigratedToProfile=True` 标记（之后谁都不再读它，删掉 `Profile.json` 也一样），删不删由人决定；命令行和 Python 不写文件，按旧值在内存里扫描，报告多 `legacyIni`，命令行打一行 `Warning`。要在没有界面的环境里迁移：`api.migrate_legacy_settings()`（返回 `{"migrated", "failed", "legacyFile", "profileFile", "notice"}`），之后 `api.delete_legacy_settings()` 删旧文件。

## 建议流程

1. 扫描拿报告，先看汇总再看 `issues`。人要看结果时顺带写 HTML 报告，把路径告诉人。
2. 有 `suggestedName` 或 `fix` 的交给 `fix_all`（只想改名用 `fix_naming`），然后保存。
3. 没有 `suggestedName` 的按 `rule` 分类、连同 `howToFix` 汇报给人，不要自己移动文件夹或资产。
4. 再扫一次确认。
