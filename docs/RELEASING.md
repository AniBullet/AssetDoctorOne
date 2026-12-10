# 发版流程

1. 本地全引擎编译：`.\BuildAllEngines.ps1`（只编装了的版本，可传 `-Versions 5.4,5.7`）。有失败不发版。
2. 编辑器里跑自动化测试：`工具 > Session Frontend > Automation`，勾 `AssetDoctorOne`。
3. 改 `AssetDoctorOne/AssetDoctorOne.uplugin`：`VersionName` 升版本，整数 `Version` 加一。
4. 在 `CHANGELOG.md` 顶部加 `### vX.Y` 小节（中英各一段）。
5. 合到 main，在 GitHub Actions 手动运行 **Release**：打出每个引擎版本的 zip 并发布 Release。
6. Fab：把 `NN_AssetDoctorOne_UE5.x.zip` 逐个上传到对应引擎版本。首次上架后把 Fab 链接填进 `.uplugin` 的 `MarketplaceURL`。

本地只打包：`.\Package.ps1`，产物在 `Packages/Release/`。
