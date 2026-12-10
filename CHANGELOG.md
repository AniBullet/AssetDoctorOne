# 更新日志 / Changelog

### v0.1

- 命名规范检查：按资产类型检查前缀 / 后缀，只读 Asset Registry，不加载资产
- 名字主体检查：每个单词首字母大写，`-`、`+`、空格、连续下划线统一成单个 `_`，可在设置里关
- 一键修复：批量重命名为建议名，同名冲突会标出并跳过
- 规则可在 `项目设置 > 插件 > Asset Doctor One` 里改，随项目配置入库

- Naming check: prefix / suffix per asset type, reads the Asset Registry only, never loads assets
- Name body check: PascalCase words, and `-`, `+`, spaces or doubled underscores become one `_`; both can be turned off
- One-click fix: batch rename to the suggested names, name conflicts are flagged and skipped
- Rules are editable in `Project Settings > Plugins > Asset Doctor One` and saved with the project config
