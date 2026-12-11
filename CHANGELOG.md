# 更新日志 / Changelog

### v0.1

- 命名检查与修复：类型前缀 / 后缀、单词首字母大写、分隔符；每行预览 `旧名 → 新名`，新名字里高亮改动的部分，可改、可批量查找替换，一键重命名，改完可一键撤销
- 文件夹与位置检查：非法字符、大小写、禁用名、路径过长、资产在根目录、关卡不在 Maps 文件夹
- 贴图尺寸检查：不是 2 的幂（UI 纹理组不查）；超过上限，可一键设“最大纹理尺寸”，不动源图
- 一键清理重定向器、导出 HTML 报告（汇总卡片、目录、深浅色自适应）、忽略（单条问题，或整个资产 / 文件夹）
- 贴图设置检查并可一键修复：法线贴图压缩设置、数据贴图 sRGB；高面数网格无 LOD；空文件夹（可一键删除）；资产名非英文字符；残留重定向器；失效的引用；未被引用的资产（默认关）
- 深度检查（可选，会加载资产）：蓝图编译状态、游离节点、函数过大、缺描述 / 提示，静态网格光照 UV，音频采样率
- 需手动处理的问题都写明“怎么修”，行上可直接打开资产；改名后自动清理重定向器
- 新建 / 导入的资产命名不对时弹提示，点一下进面板修
- 命令行检查 `-run=AssetDoctor`（CI 用，可带基线只拦新增问题）、Python / 蓝图接口、JSON 报告
- 默认只读资产注册表，不加载资产；检查配置是项目 Config 下的 JSON 文件，可改、能 diff；界面中英双语
- 版本控制：改名、改设置、写忽略列表都先签出；签出不了时结果条如实说明
- 图标：等轴测方块加急救十字（绿底白十字，ISO 7010 的急救 / 安全色）；菜单、标签页、右键菜单用同剪影的单色图标
- UE 5.8+ 项目启用引擎自带的 MCP 插件时，扫描、修复、命名建议作为 MCP 工具出现，agent 直接可用；插件不替项目开启 MCP
- 随插件带一个给 agent 的 skill（`Skills/asset-doctor`）：检查、修复、改检查配置三件事各一条命令，以及从项目现有命名推出检查配置的步骤；规范目录（`-ListStandards`）、校验检查配置（`-ValidateProfile`）、用另一份配置扫描（`-Profile=`）命令行、Python、MCP 都有

- Naming check and fix: type prefix / suffix, capitalized words, separators; every row previews `old name → new name`, with the changed characters highlighted, editable, with bulk find and replace, one-click rename and one-click undo
- Folder and location checks: illegal characters, casing, disallowed names, long paths, assets in the content root, levels outside the maps folder
- Texture size checks: not a power of two (the UI texture group is exempt); larger than the limit, fixed in one click by setting Maximum Texture Size, the source image is untouched
- One-click redirector fix-up, HTML report export (summary cards, table of contents, light and dark), ignore (a single finding, or a whole asset / folder)
- Texture setting checks with one-click fix: normal map compression, sRGB on data textures; dense meshes without LODs; empty folders (one-click delete); non-English asset names; leftover redirectors; broken references; unreferenced assets (off by default)
- Deep scan (optional, loads assets): Blueprint compile state, loose nodes, oversized functions, missing descriptions / tooltips, static mesh lightmap UVs, sound sample rates
- Every issue without auto fix says how to fix it and opens the asset from its row; redirectors are fixed up automatically after renaming
- A notice when newly created or imported assets break the naming rules, one click to fix them in the panel
- Command line check `-run=AssetDoctor` for CI (with an optional baseline so only new issues fail), Python / Blueprint API, JSON report
- Reads the Asset Registry only by default, never loads assets; the check profile is a JSON file in the project's Config folder, editable and diffable; UI in English and Chinese
- Source control: renames, setting fixes and the ignore list are checked out first; when a checkout fails the result bar says so
- Icon: an isometric cube with a first-aid cross (white on green, the ISO 7010 first-aid / safe colour); a one-colour glyph of the same shape in menus, the tab and context menus
- On UE 5.8+ with the engine's MCP plugin enabled, scan, fix and name suggestions show up as MCP tools for agents; the plugin never turns MCP on itself
- A short agent skill ships with the plugin (`Skills/asset-doctor`): check, fix and edit the check profile, one command each, plus the steps to derive a profile from a project's existing naming; the standards catalog (`-ListStandards`), profile validation (`-ValidateProfile`) and scanning with another profile (`-Profile=`) are in the command line, Python and MCP
