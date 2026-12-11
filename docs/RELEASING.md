# 发版流程

1. 本地全引擎编译：`.\BuildAllEngines.ps1`（只编装了的版本，可传 `-Versions 5.4,5.7`）。有失败不发版。
2. 自动化测试：`.\Dev.ps1 test`，或编辑器里 `工具 > Session Frontend > Automation` 勾 `AssetDoctorOne`。
3. 改 `AssetDoctorOne/AssetDoctorOne.uplugin`：`VersionName` 升版本，整数 `Version` 加一。
4. 在 `CHANGELOG.md` 顶部加 `### vX.Y` 小节（中英各一段）。
5. 打包：`.\Package.ps1`（可传 `-Versions 5.7,5.8`）。产物在 `Packages/Release/`，结尾自动跑预检。
6. 合到 main，在 GitHub Actions 手动运行 **Release**：同样打包 + 预检，并发布 GitHub Release。
7. Fab：在商品的每个引擎版本下上传对应的 `NN_AssetDoctorOne_UE5.x.zip`。首次上架后把 Fab 链接填进 `.uplugin` 的 `MarketplaceURL`。商品页文案草稿在 [FAB_LISTING.md](FAB_LISTING.md)。

## Fab 对代码插件压缩包的要求

来自 Fab 官方文档《Asset File Format and Structure Requirements in Fab》的 Unreal Engine Code Plugins 一节（2026-12 查阅）：

| 要求 | 这里怎么满足 |
|:---|:---|
| 上传 `.zip`，一个 zip 只含一个插件，不加密 | `Package.ps1` 每个 zip 里只有一个 `AssetDoctorOne/` 文件夹 |
| 必须包含 `.uplugin`、`Source`、`Content`、`Config` | 插件没有内容资产，打包时补一个空的 `Content/`；预检会查这四项 |
| 至少一个代码模块 | `AssetDoctorOne`（Editor） |
| Fab 会按你勾选的每个引擎版本自动编译；编译失败会退回草稿并给出日志 | 发版前 `BuildAllEngines.ps1` 全过；模块写了 `PlatformAllowList` |
| 不同引擎版本功能不同才需要分别上传 | 代码是同一份；仍按版本各出一个带 `EngineVersion` 的 zip，上传时不会选错 |

没在官方文档里查到明确条文、但沿用老商城惯例一并检查的：每个源文件首行有版权声明、文件和目录名只用英文字母数字、插件内路径不超过 170 字符。

**待确认**：同一份代码是否只传一个不带 `EngineVersion` 的 zip 就能让 Fab 编所有版本。首次上架时在上传页试一下，结论记到这里。

## 预检查什么

`python Tools/preflight.py [--zips Packages/Release]`，CI 每次提交都跑源码部分：

- `.uplugin`：必填字段、`Version` 是整数、模块有 `PlatformAllowList`、源码里不带 `EngineVersion`
- 模块的 `.Build.cs` 存在，`Config`、`Resources/Icon128.png` 存在，没有混入 `Binaries` / `Intermediate`
- 源文件是合法 UTF-8、首行有一致的版权声明、路径长度和命名合规
- 不用编译器也能查出的编译错误：`Printf` / `UE_LOG` 的格式串不是 `TEXT("...")` 字面量
- 给 agent 的 skill（`Skills/asset-doctor/`）：入口 `SKILL.md` 有 `name` / `description`、不超过 60 行，参考文件都被它链到，文档里没有抄规则清单，文档里写到的命令行选项、Python 函数、MCP 工具在代码里都有
- `CHANGELOG.md` 有当前版本的小节
- zip：顶层只有插件文件夹、四项必备齐全、带 `Skills/asset-doctor/SKILL.md`、`EngineVersion` 和文件名一致、版本号和源码一致
