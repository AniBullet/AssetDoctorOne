# 开发、调试、查 bug

## 日常循环

```powershell
.\Dev.ps1 link  -Project D:\Proj\Proj.uproject   # 一次：把插件链接进项目的 Plugins（不复制，改这里项目里即生效）
.\Dev.ps1 build                                  # 编译项目的编辑器（-Project 首次用过后会记住）
.\Dev.ps1 test                                   # 无界面跑插件的自动化测试，列出失败项
.\Dev.ps1 scan -Folder /Game/Env -Deep           # 命令行检查，输出 JSON
.\Dev.ps1 smoke                                  # 端到端冒烟：造几个命名错误的资产 → 扫描 → 一键修复 → 校验 → 清理
.\Dev.ps1 shot                                   # 规则页中英文截图，离屏渲染到项目的 Saved\UiShot（不开窗口）
.\Dev.ps1 open                                   # 开编辑器并打开插件的详细日志
.\Dev.ps1 log                                    # 打印上次编辑器日志里和插件有关的行
.\Dev.ps1 core                                   # 纯 C++ 核心测试（要 bash：Git for Windows 或 WSL）
```

| 改了什么 | 跑什么 |
|:---|:---|
| `Private/Core/` 里的判断逻辑 | `Dev.ps1 core`（或推上去让 CI 跑），再 `Dev.ps1 test` |
| 扫描器、面板等引擎侧代码 | `Dev.ps1 build`，编辑器里手点一遍 |
| 规则页的样子或交互 | `Dev.ps1 build` → `Dev.ps1 shot`，中英文两套图都看一遍 |
| 准备发版 | `BuildAllEngines.ps1` → `Package.ps1`（自带预检） |

`Dev.ps1` 在搭建环境里只做过语法检查，没在 Windows 上实跑过；第一次用如果报错，把输出贴出来改。

## 第一次在本地跑（按顺序）

1. `.\Dev.ps1 link -Project <你的 .uproject>`，再 `.\Dev.ps1 build`。有编译错误：只贴**第一条** error 和它前后几行。
2. `.\Dev.ps1 test`：引擎内跑命名用例（和 CI 上的主机测试是同一批），以及 `AssetDoctorOne.Panel.RulesPage`：无界面把规则页和整个面板真的构造出来，每个规范（含单独设置的页签、不检查的文件夹、更多）都选一遍，两种语言的文字引擎字体都画得出，改动写进 `Config/AssetDoctorOne/Profile.json` 再读回来。
3. `.\Dev.ps1 smoke`：主流程（扫描、建议名、改名、清重定向器、JSON）走一遍，每项一行 `ok` / `FAIL`。也可以在编辑器里 `工具 > 执行 Python 脚本` 选 `Tools/smoke_test.py`；把脚本里 `KEEP` 改成 `True` 会留下测试资产，方便在面板上手点。
4. 开面板手点一遍，对照 `docs/PLAN.md` 里“要顺带确认的假设”。
5. `.\BuildAllEngines.ps1`：装了的引擎版本各编一次。

每一步失败都把输出原样贴回来。冒烟脚本和 `Dev.ps1` 都没在真实引擎上跑过，第一次失败也可能是脚本本身的问题。

## 界面截图（`Dev.ps1 shot`）

改了界面（规则页的布局、文字、交互）后跑一次：`.\Dev.ps1 shot`。它用 `-RenderOffscreen` 跑自动化测试 `AssetDoctorOne.UiShot`（`Private/Tests/AssetDoctorUiShotTests.cpp`），把规则页离屏画出来，用页面自己的按钮和下拉走一遍主要操作（关规则、改严重级别、自定义参数和填错值、加单独设置、命名前缀表展开与筛选、窄窗口、不检查的文件夹、更多、恢复默认），每一步存一张 PNG，中文 `zh_*`、英文 `en_*`，在项目的 `Saved\UiShot\`。

- 每张图旁边有同名 `.txt`：图上每段文字和它画出来的宽高，找空标签、被截断的字、没翻译的字用它比看图快。
- 点击前先重画一次，再用命中网格判断这个控件能不能点到（被盖住、在窗口外、禁用都报错）。
- 背景应是编辑器面板色 `#242424`，日志里有 `[uishot] background` 一行；颜色发白或发黑说明伽马算了两次，见文件里 `FWidgetRenderer` 那段注释。
- 文件夹和类选择器是弹窗，点不到：测试通过友元 `FRulesPageShotAccess` 直接做它们选完后做的事。
- 测试会改、会删项目的 `Config/AssetDoctorOne/Profile.json`，结束时原样放回。`Dev.ps1 test`（`-nullrhi`）里它跳过自己。
- 离屏渲染画不出的：勾选框的对勾（已勾的画成实心蓝块）、悬停和按下状态、弹出菜单相对按钮的位置（菜单是单独画的）、输入框填错时的错误弹框（测试只查 `HasError()`）。这些还得在真编辑器里看。

## 调试手段

| 想知道 | 怎么看 |
|:---|:---|
| 插件做了什么、花了多久 | 输出日志里筛 `LogAssetDoctor`。每次扫描一行：资产数、问题数、耗时 |
| 每一条发现 | 启动参数 `-LogCmds="LogAssetDoctor Verbose"`，或控制台 `Log LogAssetDoctor Verbose` |
| 怀疑是界面的问题还是扫描的问题 | 控制台 `AssetDoctor.Scan /Game/Env`（加 `deep` 跑深度检查）：不经过面板，结果直接进日志 |
| 某个资产为什么报 / 不报 | Python：`unreal.AssetDoctorLibrary.suggest_name("/Game/Env/rock")`；规则匹配看 `Core/NameSolver.h` 的 `MatchRules` |
| 用户反馈的问题怎么复现 | 让对方在面板 `导出 → 复制诊断信息` 贴过来（引擎 / 插件版本、生效的检查配置文件、各规则命中数），再要一份 `导出 → JSON 文件` |
| 判断逻辑的 bug | 先在 `Tests/CoreTests.cpp` 或 `NameSolverCases.inl` 写一条会失败的用例，再改 `Core/` |

## 查 bug 的顺序

1. **先复现成一条命令**：能用 `AssetDoctor.Scan` 或 `suggest_name` 复现的，就不用开面板点。
2. **判断是哪一层**：`Core/`（纯逻辑，有主机测试）→ `AssetDoctorScanner`（读注册表、组装问题）→ `SAssetDoctorPanel`（显示和操作）。控制台命令结果对、面板不对，就是面板层。
3. **逻辑层的 bug 一律先补用例**再改，CI 会一直守着。
4. **编译错误**：只看第一条 error，后面的多半是连带的。跨版本的 API 差异用 `ENGINE_MAJOR_VERSION` / `ENGINE_MINOR_VERSION` 判断，写在用到的那一处，不要散成一堆宏。

## 注册表标签不确定时

好几条规则依赖资产注册表里的标签名和取值（`Dimensions`、`CompressionSettings`、`SRGB`、`Triangles`、`LODs`、`NaniteEnabled`）。怀疑某个版本对不上时，在编辑器 Python 里看实际值：

```python
import unreal
data = unreal.EditorAssetLibrary.find_asset_data("/Game/Env/T_Rock_N")
print(data.get_tag_value("CompressionSettings"), data.get_tag_value("SRGB"))
```
