<a id="readme-top"></a>

<div align="center">

# AssetDoctorOne

**虚幻引擎资产命名规范检查与一键修复**<br>
Unreal Engine Asset Naming Checker & Batch Fixer

[![Unreal Engine](https://img.shields.io/badge/Unreal%20Engine-5.1%2B-313131?logo=unrealengine)](https://www.unrealengine.com/)
[![License](https://img.shields.io/github/license/AniBullet/AssetDoctorOne)](#许可与声明)

[规划](docs/PLAN.md) | [默认规则](docs/NAMING_RULES.md) | [更新日志](CHANGELOG.md) | [English](#english)

</div>

> 开发中：v0.1 的代码已就位，还没在各引擎版本上编译验证，暂未上架 Fab。

右键文件夹，查出命名不合规范的资产，勾选后一键改名。

## 功能

| 功能 | 说明 |
|:---|:---|
| 命名检查 | 按资产类型检查前缀 / 后缀，蓝图按父类细分。只读资产注册表，不加载资产，大项目也快 |
| 一键修复 | 给出建议名，批量重命名，引用由编辑器自动更新。重名冲突会标出并跳过 |
| 规则可改 | 默认规则以 Epic 官方推荐为主、Allar 风格指南补充，可在项目设置里增删改，随项目入库 |

## 使用

1. 把 `AssetDoctorOne` 文件夹放进项目的 `Plugins` 目录，启用后重启编辑器
2. 内容浏览器里**右键文件夹或资产** → `Check Naming (Asset Doctor)`；或 `工具 > Asset Doctor` → `Scan Project`
3. 核对 `现名 → 建议名`，取消不想改的，点 `Fix Checked`

**规则设置**：`编辑 > 项目设置 > 插件 > Asset Doctor One`

改名后原位置会留下重定向器，可在内容浏览器右键文件夹 → `修复重定向器` 清理。批量改名前建议先提交版本控制。

## 开发

```bash
./Tests/run.sh          # 命名核心测试，不需要引擎
.\BuildAllEngines.ps1   # Windows：用本机装的 UE 5.1-5.9 逐个编译
```

结构和约定见 [AGENTS.md](AGENTS.md)。

## English

Right-click a folder, find the assets that break your naming convention, tick them and rename in one go.

- **Check**: prefix / suffix per asset type, Blueprints refined by parent class. Reads the Asset Registry only, so nothing gets loaded.
- **Fix**: suggested names, batch rename, references updated by the editor. Name clashes are flagged and skipped.
- **Rules**: defaults follow Epic's recommended conventions, filled in with the Gamemakin (Allar) style guide. Edit them in `Project Settings > Plugins > Asset Doctor One`; they are saved with the project config.

**Usage**: Content Browser → right-click folders or assets → `Check Naming (Asset Doctor)`, or `Tools > Asset Doctor` → `Scan Project`. Review, then `Fix Checked`.

## 许可与声明

- 代码以 [MIT License](LICENSE) 授权
- 命名规则参考 [Gamemakin UE5 Style Guide](https://github.com/Allar/ue5-style-guide)（Michael Allar）与 Epic 官方推荐命名规范，感谢原 Linter 插件
- 插件使用 AI 辅助编写 / This plugin is AI-assisted.

---

<sub>© Bullet.S · [X / Twitter](https://x.com/aniBulletCom) · [回到顶部](#readme-top)</sub>
