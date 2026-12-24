# 素材来源与许可记录（V1.10.17）

本文档按用户硬性约束维护：**只用 CC0 / 可商用授权的免费素材，或引擎内自建几何；来源不明的素材一律不用**。
每个新增素材必须写清「来源链接 / 作者 / 许可证」，无许可信息的素材不得进仓库。

## 1. 敌人模型（5 个 OGA OBJ + 1 个下载的 Quaternius OBJ）

### 1.0 沿用 OpenGameArt 包（V1.10.13，CC0）

来源：OpenGameArt 条目 **50+ Monsters Pack 3D**，作者 **isaiah658**，条目页明确标注
`License(s): CC0 1.0 Universal (Public Domain Dedication)`；包内 `Credits.txt` 也写明
“Everything included is licenced as Creative Commons 0 (CC0)”。

- 条目页：<https://opengameart.org/content/50-monsters-pack-3d>
- 下载文件：<https://opengameart.org/sites/default/files/50_monsters_pack_3d_version_1.0.zip>
- 下载日期：2026-12-24
- 许可全文：CC0 1.0 <https://creativecommons.org/publicdomain/zero/1.0/>（公共领域，**无署名义务**）
- 原始许可说明随素材保留在 [`assets/enemies/SOURCE-CREDITS.txt`](../assets/enemies/SOURCE-CREDITS.txt)

| 仓库文件 | 原包文件 | 对应敌人 | 用途 |
| --- | --- | --- | --- |
| `assets/enemies/grunt.obj` | **V1.10.16 起改为 Quaternius Zombie，见 1.2** | 突袭体（近战） | 大头僵尸，自带 512×512 图集 |
| `assets/enemies/shooter.obj` | `Monster #22.obj` | 狙击体（远程） | 瘦高长袍 + 尖顶，站远处施法 |
| `assets/enemies/bomber.obj` | `Monster #33.obj` | 自爆体 | 尖刺圆壳，冲脸自爆 |
| `assets/enemies/shield.obj` | `Monster #10.obj` | 盾卫 | 圆盾状躯体 + 覆面头盔，正面难缠 |
| `assets/enemies/elite.obj` | **V1.10.18 起改为 OGA Cartoon Medieval Knight，见 1.3** | 守卫者（精英） | 重甲骑士，自带 1024×1024 全彩贴图 |
| `assets/enemies/boss.obj` | `Monster #1.obj` | 熔炉之核（首领） | 原包最大体型，巨型石躯 |

改动说明：

- **只取几何（OBJ 的 v / vn / vt / f）**，不做重拓扑；文件内容原样复制，未修改。
- 运行时做「按身高缩放 + 包围盒水平居中 + 脚底贴地」，不写回文件。
- 同一类型在四个关卡之间复用同一个模型，只按关卡调色板混 12% 强调色，
  因此同屏能看出「类型 + 关卡」两层信息，也避免为每关重复下载资产。
- 4 个 OGA 模型合计约 200 KB；V1.10.16 的突袭体是 680 KB 的 OBJ + 6 KB 图集，
  V1.10.18 的精英是 164 KB 的 OBJ + 867 KB 的 1024² 贴图（`--verify` 实测 13,007 三角 / 全六类）。
- V1.10.15：突袭体曾按玩家参考图改成引擎内低模几何复刻（`src/game/EnemyModel.cpp::buildGrunt`，26 件）；
- V1.10.16：按玩家新要求把突袭体换成**下载的 Quaternius Zombie**（1.2 节，自带 512×512 贴图），
  引擎复刻保留为**资产缺失时的回退**；其余四类继续用包内 `#22 / #33 / #10 / #1` 模型与调色板。
  候选对比中试过 `#48`（狐）与 `#55`（蟹）做盾卫，因剪影不符回退 `#10`；所有候选均来自同一 CC0 包。

### 1.1 敌人贴图（V1.10.14，同一 CC0 素材包）

来自同一压缩包的 `UV Textures/Normal Colors/Monster #N Normal Color Palette.png`，
原样复制为 `assets/enemies/*_palette.png`，**未做任何修改 / 压缩 / 放大**：

| 仓库文件 | 原包文件 | 尺寸 | 字节 | 许可 |
| --- | --- | --- | --- | --- |
| `assets/enemies/shooter_palette.png` | `Monster #22 Normal Color Palette.png` | 4×1 | 78 | CC0 1.0 |
| `assets/enemies/bomber_palette.png` | `Monster #33 Normal Color Palette.png` | 3×1 | 69 | CC0 1.0 |
| `assets/enemies/shield_palette.png` | `Monster #10 Normal Color Palette.png` | 4×1 | 78 | CC0 1.0 |
| `assets/enemies/boss_palette.png` | `Monster #1 Normal Color Palette.png` | 3×1 | 75 | CC0 1.0 |

- 调色板合计 **300 字节**，无 mipmap、无压缩纹理；渲染时用 **GL_NEAREST** 采样（线性过滤会把 3–6 px 的相邻色块糊成渐变）。
- 4 个 OBJ 的 UV 覆盖率 **100%**（每个面都有 `vt`），无“缺 UV 靠平色补”的类型；包内没有 `usemtl` / `mtllib` / `g` 材质分组，
  每只怪只有一张调色板，因此按「每类型 1 网格 + 1 贴图」接入即可。
- V1.10.15 曾把突袭体改成引擎几何复刻，并把 `Monster #43` 留作备用；V1.10.16 按玩家新要求把突袭体换成
  下载的 Quaternius 僵尸（见 1.2），`Monster #43` 的 OBJ / 调色板已从仓库移除；
  V1.10.15 的引擎复刻（`src/game/EnemyModel.cpp::buildGrunt`）保留为**资产缺失时的回退**。

引擎内拼装模型（V1.10.12 的 `src/game/EnemyModel.cpp`，6 类 × 4 关主题）仍然保留：
当 `assets/enemies/` 缺失或某个 OBJ 解析失败时按原样回退，不会出现空模型 / 崩溃。

### 1.2 近战突袭体（V1.10.16，网上下载、自带贴图，CC0）

玩家要求「近战敌人模型从网上下载一只替换，必须自带贴图，造型参照参考图；
只接受 CC0 或明确可商用的免费素材」。选型结果：

- 站点：**Poly Pizza**（可直连，页面给出结构化许可字段）
- 模型页：<https://poly.pizza/m/VlXjG0N8Eg>（模型名 **Zombie**）
- 作者：**Quaternius**（<https://quaternius.com>）
- 许可证：**CC0 1.0 Universal（Public Domain）**，页面写 “Public Domain (CC0)”，
  页面数据 `"Licence":"CC0 1.0"`；**无署名义务**（仍完整记录作者与来源）
- 下载：页面内 `modelviewer` 的 `src` 直链
  <https://static.poly.pizza/c4002f69-6979-42e8-ad6e-2f4e14fc3a9d.glb>（981,672 字节，2026-12-24）
- 原始格式：FBX / GLTF 双格式，GLB 内含 7,822 个三角面、32 段动画、2 个蒙皮、1 张 512×512 图集
  （`Zombie_Atlas.png`，6,256 字节，87 种颜色）

仓库内文件与转换方式：

| 仓库文件 | 来源 | 说明 |
| --- | --- | --- |
| `assets/enemies/grunt.obj` | 上述 GLB | `tools/import_glb.py` 离线转换：烘焙 `Idle` 第 0 帧姿势 → 合并 `Zombie` + `Eyelid` 网格 → OBJ（v/vt/vn/f） |
| `assets/enemies/grunt_texture.png` | GLB 内 `images[0]` | 原样导出（512×512，未压缩 / 未缩放 / 未改色） |
| `assets/enemies/grunt_LICENSE.txt` | — | 来源链接、作者、许可、改动说明（与素材同目录） |
| `tools/import_glb.py` | 本仓库 | glTF 2.0 → OBJ + PNG 转换脚本（仅离线使用，运行时不引入 glTF 依赖） |

- 造型对照玩家参考图：**大头 + 圆胖躯干 + 短腿 + 大拳头**的比例一致；
  但这是作者的僵尸角色，**皮肤是原作绿色、短裤蓝色、球鞋白红**，与参考图的土黄 + 橙腹配色不同——
  按「下载素材原貌」交付，**没有改贴图颜色**，如需统一配色后续可换模型或做调色板变体。
- 运行时：`EnemyAssetDef` 里 `height=2.05 m`、`yawDeg=180`（模型本地正面 +Z → 本工程约定 -Z）；
  512×512 贴图用**线性过滤**，四类调色板仍用最近邻。
- 许可核验：不满足「自带贴图」的候选已排除，例如 Quaternius **Orc**（`images: []`、`textures: 0`，纯材质色）；
  `Kenney.nl` 在本环境直连返回 **403**，未能下载；`poly.pizza` / `quaternius.com` / `opengameart.org` 均可访问。

### 1.3 精英「守卫者」（V1.10.18，网上下载、自带贴图，CC0）

玩家要求「普通精英·守卫者的本体模型也换成从网上下载的，必须自带贴图，
要能看清是『厚重装甲的大块头守卫』定位」。选型结果：

- 站点：**OpenGameArt**（CC0 条目可直连下载；Kenney.nl 在本环境仍返回 403）
- 条目页：<https://opengameart.org/content/cartoon-medieval-knight>（**Cartoon Medieval Knight**）
- 作者：**Lucian Pavel**（2017-09-01 发布）
- 许可证：**CC0 1.0 Universal（Public Domain）**，条目页 `License(s): CC0`；
  版权说明原文 “Not Neccesary, but if you want to credit, credit with my opengameart name”——**无署名义务**
- 下载：<https://opengameart.org/sites/default/files/Cartoon%20Medieval%20Knight.zip>
  （2,071,874 字节，2026-12-24；内含 `Knight.fbx` / `Knight.png` / `Knight.blend`）
- 原始格式：二进制 FBX 7.4（Blender 2.78 导出，Z 轴向上，T 姿，带骨骼但本次不取骨骼）
  ——`1,348` 顶点 / `5,408` 多边形顶点 / `1,143` UV，源文件 `1,802` 三角

仓库内文件与转换方式：

| 仓库文件 | 来源 | 说明 |
| --- | --- | --- |
| `assets/enemies/elite.obj` | `Knight.fbx` | `tools/import_fbx.py` 离线转换：Z-up→Y-up、三角化、手臂下压 62°、归一化身高 1.0 → OBJ（v/vt/f，2,536 三角） |
| `assets/enemies/elite_texture.png` | `Knight.png` | 原样复制（1024×1024 RGBA，867 KB），未改色 / 未缩放 / 未重压缩 |
| `assets/enemies/elite_LICENSE.txt` | — | 来源链接、作者、许可原文、改动说明（与素材同目录） |
| `tools/import_fbx.py` | 本仓库 | 二进制 FBX → OBJ 转换脚本（仅离线使用，运行时不引入 FBX 依赖） |

- 定位匹配：封闭头盔 + 胸甲 + 金色包边 + 红裙甲 + 厚重护手护胫，剪影是「厚重装甲的大块头守卫」；
  玩家参考图里的「甲片 / 肩甲 / 头冠 / 披风 / 能量核心 / 巨型武器 / 臂甲」由 1.4 的引擎装饰件补足。
- 运行参数：`EnemyAssetDef` 里 `height=2.30 m`（乘体型倍率 2.0 = 世界身高 **4.60 m**）、`yawDeg=180`
  （导出后实测模型本地正面是 **+Z**，按工程约定「本地正面 -Z」补 180°，与突袭体一致）；1024² 贴图用**线性过滤**。
- 近似处理（如实说明）：原模型是 T 姿，导入时把手臂绕肩关节整体下压 62°，
  肩部接缝由装饰件的肩甲盖住；不带骨骼动画，仍是静态网格 + 转向 / 受击闪白 / 死亡下沉。
- 未采用的候选：Poly Pizza 上 Quaternius 的角色均为纯材质色（`images: []`，无贴图）；
  Kay Lousberg 的 CC0 角色包只上架了万圣节道具；Poly by Google 归档模型大多顶点色无贴图；
  OpenGameArt 其它 CC0/CC-BY 候选要么只有 `.blend`（本环境无 Blender），要么是载具 / 道具。

### 1.4 精英装饰件（V1.10.17 起，V1.10.18 按新本体重新对位）

- 31 件全部是引擎内图元（方块 / 圆锥）拼装 + **平色着色**，不新增任何第三方素材或贴图；
  坐标用「归一化身高 1.0、正面 +Z、脚底 y=0」的模型空间，与本体共用同一个变换矩阵。
- 件数明细：头冠环带 1 + 冠角 3 + 发光视缝 1 + 肩甲 2 + 肩刺 2 + 护胸 1 + 能量核心 1 +
  腰带 1 + 带扣 1 + 披风 1 + 上臂环甲 2 + 前臂护甲 2 + 巨斧 3 + 护膝 2 + 膝甲强调条 2 + 胸甲铆钉 4 + 背刺 2。
- 三角面：装饰约 **632**（`--verify` 估算口径）+ 本体 2,536 = **≈3,168**（上限 2× 本体 = 5,072）。
- 四关换色（同关每只一致）：街区钢灰 + 危险橙 / 实验室冷钢蓝 + 毒绿 / 庭院砂岩 + 暖金 / 雾沼苔绿 + 荧光青。
- 判定：非武器装饰外缘 **1.24 m**（前臂护甲），命中胶囊按此取 **1.21 m** 半径（覆盖肩甲 / 臂甲）；
  巨斧 3 件标 `weapon=true`，只做视觉、不进胶囊，避免「看得见斧刃却打不到」以外的判定虚胖。
  碰撞半径仍是 **0.84 m**（后巷 1.80 m 通过），胶囊高度 **4.54 m**。

## 2. 仓库里已有的其它素材（沿用旧记录，本次未改动）

武器 3D 模型 / 武器图标 / 道具图标 / 属性图标 / 第三方代码依赖的完整清单
（含 OpenGameArt `Low Poly Weapon Pack` by **byzmod3d** 的 CC0 直链、自制无人机 OBJ、
`stb_image` 的 Public Domain/MIT 双许可等）见 **[assets/LICENSES.md](../assets/LICENSES.md)**。

要点：

| 类别 | 来源 / 作者 | 许可 |
| --- | --- | --- |
| 7 个武器 OBJ | OpenGameArt「Low Poly Weapon Pack」/ byzmod3d | CC0 1.0（公共领域，免署名）<https://opengameart.org/content/low-poly-weapon-pack> |
| 无人机 OBJ | 本仓库 `tools/gen_drone_model.py` 生成 | 本仓库自制，CC0 1.0 |
| 武器 / 道具 / 属性图标（52 张） | `tools/gen_icons.py` 生成（部分由 CC0 OBJ 投影） | CC0 1.0 |
| UI 中文字体 `assets/fonts/ui_cjk.otf` | 仓库既有字体（OFL） | SIL Open Font License |
| `third_party/stb/*.h` | nothings/stb | Public Domain / MIT 双许可 |
| 音效 | `src/core/Audio.cpp` 程序化合成 | 本仓库自制，无外部音频 |

## 3. 未引入的内容（如实说明）

- **没有 CC-BY 素材**：本批敌人模型全部为 CC0（OGA 包 + Poly Pizza 上 Quaternius 的 Zombie），无署名义务；
  游戏内不需要额外署名界面，但作者与来源完整记录在本文件与 `assets/enemies/*LICENSE*` / `SOURCE-CREDITS.txt`。
- **没有引入骨骼动画 / glTF 运行时依赖**：下载模型在离线阶段把 Idle 首帧烘焙成静态姿势，
  运行时仍是「整体网格 + 转向 / 出生生长 / 受击闪白 / 死亡下沉」，构建依赖与三平台配置保持不变。
- 贴图体积：2 张全彩图集（突袭体 512×512 / 精英 1024×1024），其余四类仍是 3–6×1 调色板（合计 300 B）。
- 没有从任何商业游戏提取、也没有使用来源不明的模型包；下载不到的站点（Kenney 403）已在上文如实记录。
- V1.10.18 精英 · 守卫者的装饰件（肩甲 / 头冠 / 面罩 / 胸甲 / 披风 / 巨斧 / 臂甲 / 护膝 / 背刺，32 件 ≈470 三角）
  全部是本仓库引擎内图元（方块 / 圆锥）拼装 + 平色着色，**不新增任何第三方素材或贴图**；
  精英本体是 1.3 节下载的 OGA CC0 重甲骑士（`elite.obj` + `elite_texture.png`），网格与贴图原样使用。
