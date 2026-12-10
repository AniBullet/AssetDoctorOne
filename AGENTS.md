# AGENTS.md

## 结构

- `AssetDoctorOne/` 插件本体（单个 Editor 模块）
- `AssetDoctorOne/Source/AssetDoctorOne/Private/NameSolver.h` 命名核心，纯 C++，不能引入 UE 头文件
- `Tests/` 命名核心的主机测试，`./Tests/run.sh`，不需要引擎
- `docs/PLAN.md` 功能规划与架构，`docs/NAMING_RULES.md` 默认规则表及来源

## 改动规则

- 改命名算法：先在 `Private/Tests/NameSolverCases.inl` 加用例，再改 `NameSolver.h`，跑 `./Tests/run.sh`
- 改默认规则表：同步改 `docs/NAMING_RULES.md`
- 引擎侧代码要兼容 UE 5.1 到 5.9，改完在 Windows 上跑 `BuildAllEngines.ps1`
- 检查阶段只用 Asset Registry 数据，不加载资产

## 发版

见 `docs/RELEASING.md`。
