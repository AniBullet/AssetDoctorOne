# 检查配置

## 它是什么

`Config/AssetDoctorOne/Profile.json`：一个项目一份，随版本控制共享。**没有这个文件 = 内置默认**，所以不改约定就不要创建它。文件里没提到的规范按内置默认生效，插件升级加了新规范，旧文件照常工作；所以只写与默认不同的部分就够，不必先导出完整默认。

规范、规则、参数选项、默认值不在这里列：它们由工具现场输出，写之前先拿目录（命令见 [automation.md](automation.md)），不要凭记忆写。目录的 `profile.fileFields` / `entryFields` 说明文件每个字段的写法。

## 结构

```json
{
  "version": 1,
  "entries": [
    { "standard": "Naming", "folders": ["/Game/ThirdParty"], "enabled": false },
    { "standard": "Texture", "params": { "maxSize": 4096 }, "rules": { "Texture.TooBig": "error" } },
    { "standard": "Texture", "folders": ["/Game/UI"], "params": { "maxSize": 4096 }, "rules": { "Texture.TooBig": "error", "Texture.PowerOfTwo": "off" } }
  ],
  "excludedFolders": ["/Game/Developers", "/Game/L10N"],
  "ignoredAssets": [],
  "ignoredIssues": ["Naming.Affix|/Game/Env/rock"]
}
```

- `entries[]`：每条 = 一套规范（`standard`，必填）+ 选择器 + 参数 + 规则覆盖。
  - 选择器 `folders`（内容文件夹，含子文件夹）、`types`（资产类的完整类路径，如 `/Script/Engine.Material`，子类也算），都可省略，省略 = 全部。写错（不是列表、不以 `/` 开头、有空项）时整条不生效，免得范围被悄悄放宽成全部。
  - `enabled: false` 关掉这条管到的范围里的整套规范。
  - `params`：参数 id → 选项值（目录里 `options[].value`，数字参数写数字）或自定义值（形状见目录里该参数的 `custom`）。
  - `rules`：规则 id → `off` / `error` / `warning` / `info`，不写 = 规则的默认级别。默认关的规则要打开，就写成想要的级别。
- `excludedFolders`：里面的东西都不查。不写这个字段 = 内置的 `/Game/Developers`、`/Game/L10N`；写 `[]` = 什么都不排除。
- `ignoredAssets`：这个资产什么都不查。`ignoredIssues`：只忽略一条发现，写 `规则 id|资产路径`（文件夹问题写文件夹路径）。
- 不认识的字段会被保留，但校验会报出来；写错的值按没写处理（用默认），不会悄悄变成“关”。

## 哪个条目管这个资产

对每个资产、每套规范，在管到它的条目里挑**最具体**的一条，**整条替换，不合并**：

1. 文件夹限定越深越具体，没限定文件夹的最不具体。
2. 文件夹一样深时，限定了 `types` 的更具体。
3. 还一样时，排在后面的优先。

没有任何条目管到的规范，用它的内置默认条目。所以上面例子里 `/Game/UI` 的条目要把 `maxSize` 和 `Texture.TooBig` 再写一遍：它一管到 UI 贴图，通用的 Texture 条目就不再起作用，没写的参数回到默认值。

## 从项目现有命名推出一份检查配置

目标：配置贴合项目现状，只写与某个内置命名方案的差异，扫描结果不被满屏“误报”淹没。每一步先看工具输出，再决定写什么。

1. **先扫描，看前缀分布。** 不带配置文件扫一遍（没有 `Profile.json` 就是默认），看 `byRule` 里 `Naming.Affix` 占多少。差异太大时看每个类型实际用什么前缀；编辑器里可以直接统计：

```python
import collections, unreal
registry = unreal.AssetRegistryHelpers.get_asset_registry()
count = collections.Counter()
for data in registry.get_assets_by_path("/Game", recursive=True):
    name = str(data.asset_name)
    prefix = name.split("_")[0] + "_" if "_" in name else ""
    count[("%s.%s" % (data.asset_class_path.package_name, data.asset_class_path.asset_name), prefix)] += 1
for (asset_class, prefix), number in sorted(count.items(), key=lambda item: -item[1]):
    print(number, asset_class, prefix or "(no prefix)")
```

   没有编辑器时用报告里的 `Naming.Affix` 问题：每条带 `class`、`name`、`suggestedName`，把 `name` 的前缀和 `suggestedName` 的前缀按类型数一数。
2. **选最接近的命名方案。** 目录里 Naming 的 `scheme` 参数列出现成方案。用另一份配置文件各扫一次（`scan_to_json_with_profile` 或 `-Profile=`），选 `Naming.Affix` 问题最少的；方案没区别就留默认，不写 `scheme`。
3. **只把差异写成覆盖。** 差异有四种写法，按这个顺序想：
   - 某个类型整体用了别的前缀：写一条限定这个类型的条目，`scheme` 给自定义表，表里**只放这个类型**（自定义表是整张替换，限定了 `types` 就不影响别的类型）。
   - 某个文件夹不适用（第三方包、迁移中的老内容）：一条限定 `folders` 的条目，`enabled: false`，或只在 `rules` 里把对应规则设 `off`。
   - 某条规则项目就是不要：`rules` 里设 `off`；想降级就设 `warning` / `info`。
   - 项目里有“旧前缀”的资产要改成新前缀（`M_Stone` → `MAT_Stone`）：把旧前缀写进这条的 `legacyPrefixes`（自定义列表）。不认识的前缀会被当成名字的一部分，建议名变成 `MAT_M_Stone`。
4. **校验。** `-ValidateProfile` 或 `validate_profile`，必须 `valid: true`、没有 `problems`。
5. **再扫描对比。** 用 `-Profile=` 试跑，对比前后的 `byRule`：被你改掉的那类问题应该消失，别的规则的数字不该变；问题全没了但你关了很多规则，说明写得太松。剩下的少数派就是项目里真正不一致的资产，汇报给人，不要为了让数字好看再加覆盖。
6. **落盘。** 对比满意再把文件放到 `Config/AssetDoctorOne/Profile.json`，告诉人改了什么、为什么；资产本身不要自己改。

例子：项目的材质叫 `MAT_Brick`（个别还是旧的 `M_Stone`），其余类型照 Epic 的规矩，第三方包不检查。差异只有两条：

```json
{
  "version": 1,
  "entries": [
    { "standard": "Naming", "types": ["/Script/Engine.Material"], "params": { "scheme": { "/Script/Engine.Material": "MAT_" }, "legacyPrefixes": ["M_"] } },
    { "standard": "Naming", "folders": ["/Game/ThirdParty"], "enabled": false }
  ]
}
```
