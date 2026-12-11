# 命名方案

命名规范（`Naming`）的“方案”参数决定类型前缀 / 后缀从哪张表来。检查配置里不写就用默认方案；要换方案或自己写表，见下面“怎么选方案”。

| 方案（`scheme` 的值） | 说明 |
|:---|:---|
| `EpicAllar`（默认） | 本文档的表：Epic 官方推荐为主，官方没写的用 Gamemakin (Allar) 风格指南，两边都没有的用社区通行写法 |
| `Epic` | 只用 Epic 官方页面上列出的前缀，官方没列的类型不查前后缀；表见下面“`Epic` 方案的表” |
| 自定义 | 项目自己的前缀表（整张替换内置表），写法见 `docs/design/profile.md` 和规范目录里该参数的 `custom` |

下面的表是内置方案 `EpicAllar` 的内容，代码里是 `Core/NamingTable.h`，改表时两处同步。

命名格式：`前缀_资产名_描述_变体`，例如 `SM_Rock_Mossy_01`。检查前缀、后缀，以及名字主体的大小写和分隔符。

取值顺序：**Epic 官方推荐** → 官方没写的用 **Gamemakin (Allar) 风格指南**（原 Linter 的规则）→ 两边都没有的新类型用**社区通行写法**。

> Epic 一栏已逐行对照官方页面（UE 5.9 文档，2026-12 查阅）。官方只给前缀表，没有贴图后缀表。
> 插件类型（Niagara、Control Rig、媒体等）的类路径凭记忆填写，写错的后果是该条规则不生效，需在引擎里核对：
> https://dev.epicgames.com/documentation/en-us/unreal-engine/recommended-asset-naming-conventions-in-unreal-engine-projects

| 分类 | 资产类型 | 前缀 | 后缀 | 来源 | 与原 Linter 的差异 |
|:---|:---|:---|:---|:---|:---|
| 模型 | Static Mesh | `SM_` | | Epic | 原为 `S_` |
| | Skeletal Mesh | `SK_` | | Epic | |
| | Skeleton | `SKEL_` | | Epic | |
| | Physics Asset | `PHYS_` | | Epic | |
| | Physical Material | `PM_` | | Epic | |
| 材质 | Material | `M_`（后期材质可用 `PPM_`） | | Epic | 原后期为 `PP_` |
| | Material Instance | `MI_` | | Epic | |
| | Material Function | `MF_` | | Allar | |
| | Material Function Instance | `MFI_` | | 社区 | 新增 |
| | Material Parameter Collection | `MPC_` | | Allar | |
| | Subsurface Profile | `SP_` | | Allar | |
| 贴图 | Texture 2D | `T_` | | Epic | |
| | Texture Cube | `TC_` 或 `HDR_` | | Allar / Epic | |
| | Render Target | `RT_` | | Allar | |
| | Cube Render Target | `RTC_` | | Allar | |
| | Light Profile | `TLP_` | | Allar | |
| 动画 | Animation Sequence | `AS_` | | Epic | 原为 `A_` |
| | Animation Montage | `AM_` | | Epic | |
| | Animation Composite | `AC_` | | Allar | |
| | Blend Space | `BS_` | | Epic | |
| | Aim Offset | `AO_` | | Allar | |
| | Animation Blueprint | `ABP_` | | Epic | |
| | Control Rig | `Rig_`（也接受 `CR_`） | | Epic / 社区 | 新增 |
| | IK Rig / IK Retargeter | `IK_` / `RTG_` | | 社区 | 新增 |
| | Level Sequence | `LS_` | | Epic | 新增 |
| 蓝图 | Blueprint | `BP_` | | Epic | |
| | Actor Component 蓝图 | `AC_` | | Epic | 原为 `BP_` |
| | Blueprint Interface | `BI_` | | Epic | 原为 `BPI_` |
| | Function Library | `BPFL_` | | Allar | |
| | Widget Blueprint | `WBP_` | | Epic | |
| | Editor Utility Widget / Blueprint | `EUW_` / `EUB_` | | 社区 | 新增 |
| | Enum | `E_` | | Epic | 原为 `E` |
| | Struct | `F_` | | Epic | 原为 `F` |
| AI | AI Controller | `AIC_` | | Allar | |
| | Behavior Tree / Blackboard | `BT_` / `BB_` | | Allar | |
| | BT Task / Decorator / Service | `BTTask_` / `BTDecorator_` / `BTService_` | | Allar | |
| | Environment Query | `EQS_` | | 社区 | 新增 |
| GAS | Gameplay Ability / Effect / Cue | `GA_` / `GE_` / `GC_` | | 社区（Lyra） | 新增 |
| 数据 | Data Table | `DT_` | | Epic | |
| | Curve Table | `CT_` | | Epic | 原为 `Curve_` |
| | Curve (Float / Vector / Color) | `Curve_` | | Allar | |
| | Primary Data Asset | `DA_` | | 社区 | 新增 |
| | String Table | `ST_` | | 社区 | 新增 |
| 输入 | Input Action / Mapping Context | `IA_` / `IMC_` | | 社区（Lyra） | 新增 |
| 特效 | Niagara System / Emitter / Function | `FXS_` / `FXE_` / `FXF_` | | Epic | 新增 |
| | Cascade Particle System | `PS_` | | Allar | |
| 音频 | Sound Wave | `A_` | | Allar | |
| | Sound Cue | `A_` | `_Cue` | Allar | |
| | Sound Attenuation / Mix / Reverb | `ATT_` / `Mix_` / `Reverb_` | | Allar | |
| | Dialogue Voice / Wave | `DV_` / `DW_` | | Allar | |
| | MetaSound Source | `MSS_` | | 社区 | 新增 |
| 媒体 | Media Player / Source / Texture | `MP_` / `MS_` / `MT_` | | Epic / Allar | |
| | Media Output / Profile | `MO_` / `MPR_` | | Epic | 新增 |
| 植被 / 地形 | Foliage Type | `FT_` | | Allar | |
| | Landscape Grass Type / Layer Info | `LG_` / `LL_` | | Allar | |
| 2D | Paper Sprite / Flipbook | `SPR_` / `PFB_` | | Allar | |
| | Paper Tile Map / Tile Set | `TM_` / `TS_` | | Allar | |
| 其他 | Font / Slate Brush / Slate Style | `Font_` / `Brush_` / `Style_` | | Allar | |
| | Force Feedback / Touch Interface | `FFE_` / `TI_` | | Allar | |
| | OCIO Profile / Level Snapshot / Remote Control Preset | `OCIO_` / `SNAP_` / `RCP_` | | Epic | 新增 |

## `Epic` 方案的表

来源：Epic 文档 “Recommended Asset Naming Conventions”（UE 5.9 文档，2026-12-11 查阅，36 行）：
https://dev.epicgames.com/documentation/en-us/unreal-engine/recommended-asset-naming-conventions-in-unreal-engine-projects

代码里是 `Core/NamingTable.h` 的 `EpicNameRows()`，改表时两处同步。页面上的每一行对应一行（结构体两个类路径算一行），不加别的：

| 页面分组 | 资产类型 | 前缀 |
|:---|:---|:---|
| General | HDRI（Texture Cube） / Material / Post Process Material / Material Instance | `HDR_` / `M_` / `PPM_` / `MI_` |
| | Physics Asset / Physics Material / Skeletal Mesh / Static Mesh / Texture（Texture 2D） / OCIO Profile | `PHYS_` / `PM_` / `SK_` / `SM_` / `T_` / `OCIO_` |
| Blueprints | Blueprint / Actor Component / Blueprint Interface / Animation Blueprint | `BP_` / `AC_` / `BI_` / `ABP_` |
| | Curve Table / Data Table / Enum / Structure / Widget Blueprint | `CT_` / `DT_` / `E_` / `F_` / `WBP_` |
| Particle Effects | Niagara Emitter / System / Function | `FXE_` / `FXS_` / `FXF_` |
| Skeletal Mesh Animations | Rig（Control Rig） / Skeleton / Montage / Animation Sequence / Blend Space | `Rig_` / `SKEL_` / `AM_` / `AS_` / `BS_` |
| ICVFX | nDisplay Configuration | `NDC_` |
| Animation | Level Sequence | `LS_` |
| Media | Media Source / Output / Player / Profile | `MS_` / `MO_` / `MP_` / `MPR_` |
| Other | Level Snapshot / Remote Control Preset | `SNAP_` / `RCP_` |

- 页面上的 “Sequencer Edits”（`EDIT_`）没有收：页面没说是哪种资产类。
- nDisplay 配置的类路径（`/Script/DisplayCluster.DisplayClusterBlueprint`）凭记忆填写，需在引擎里核对。
- 与 `EpicAllar` 的差别：`TC_`、`CR_` 这类备选前缀没有；材质函数、音频、AI、GAS、输入、Cascade、2D、字体等官方没列的类型都不查前后缀。`NDC_` 只在 `Epic` 里有。

## 怎么选方案

- 项目大体照这张表，个别类型不同：只写差异，一条限定该类型的条目 + 只含该类型的自定义表，其余类型照常用 `EpicAllar`。例子和完整步骤在 skill 的 `references/profile.md`（`AssetDoctorOne/Skills/asset-doctor/`）。
- 某个文件夹（第三方包）不查命名：一条限定文件夹的条目，`enabled: false`。
- 项目改过前缀、旧资产还带老前缀：把老前缀放进 `legacyPrefixes`，建议名会把老前缀换成新前缀，而不是叠在一起。

## 规则怎么匹配

- 子类沿用父类规则，自己有规则时用自己的（`Blend Space 1D` 沿用 `BS_`，`Aim Offset` 用自己的 `AO_`）
- 蓝图按父类细分：父类是 `ActorComponent` 的蓝图要 `AC_`，其余 `BP_`
- 同一类型写多条规则 = 任一条通过即可，建议名按第一条生成
- 前后缀都留空的规则 = 该类型免检
- 没有规则的类型不检查前后缀（比如关卡 `World`），但仍检查名字主体

## 建议名怎么生成

| 现名 | 类型 | 建议名 | 说明 |
|:---|:---|:---|:---|
| `Rock` | Static Mesh | `SM_Rock` | 补前缀 |
| `sm_Rock` | Static Mesh | `SM_Rock` | 修大小写 |
| `S_Rock` / `T_Rock` | Static Mesh | `SM_Rock` | 换掉别的规范的前缀 |
| `SMRock` | Static Mesh | `SM_Rock` | 前缀漏了下划线 |
| `Rock_01` | Static Mesh | `SM_Rock_01` | 不认识的开头保留不动 |
| `Shot` | Sound Cue | `A_Shot_Cue` | 前后缀一起补 |

## 名字主体（前后缀之间的部分）

两项都默认开启，可在检查配置里分别关掉（`Naming.Casing`、`Naming.Separators` 设为 `off`）。没有前后缀规则的类型（比如关卡）也会查这两项。

| 现名 | 建议名 | 说明 |
|:---|:---|:---|
| `SM_rock_mossy` | `SM_Rock_Mossy` | 每个单词首字母大写 |
| `SM_rockWall` / `SM_ROCK` | `SM_RockWall` / 不变 | 只把首字母改大写，其余不动 |
| `SM_Rock-01` / `SM_Rock__01_` | `SM_Rock_01` | `-`、`+`、空格、连续或结尾的 `_` 统一成单个 `_` |
| `SM_石头_big` | `SM_石头_Big` | 中文等非 ASCII 字符原样保留，不报错 |

原 Linter 会把开头 3 个字符内的 `_` 之前部分直接砍掉（`My_Mesh` → `SM_Mesh`），这里只换已知前缀，不丢名字内容。
