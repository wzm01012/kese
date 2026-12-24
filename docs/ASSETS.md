# 素材来源与许可记录（V1.10.22）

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
| `assets/enemies/elite.obj` | **V1.10.22 起为 Quaternius Giant（第三 / 四关，见 1.3）** | 守卫者（精英） | 块状巨躯，自带 32×32 调色板图集 |
| `assets/enemies/elite_mech.obj` | **V1.10.22 新增 Quaternius Mech（第一 / 二关，见 1.5）** | 守卫者（精英） | 狗头机械守卫，自带 32×32 调色板图集 |
| `assets/enemies/boss.obj` | `Monster #1.obj` | 熔炉之核（首领） | 原包最大体型，巨型石躯 |

改动说明：

- **只取几何（OBJ 的 v / vn / vt / f）**，不做重拓扑；文件内容原样复制，未修改。
- 运行时做「按身高缩放 + 包围盒水平居中 + 脚底贴地」，不写回文件。
- 同一类型在四个关卡之间复用同一个模型，只按关卡调色板混 12% 强调色，
  因此同屏能看出「类型 + 关卡」两层信息，也避免为每关重复下载资产。
- 4 个 OGA 模型合计约 200 KB；V1.10.16 的突袭体是 680 KB 的 OBJ + 6 KB 图集，
  V1.10.19 的精英是 383 KB 的 OBJ + 3.5 KB 的 32×32 贴图（`--verify` 实测 14,412 三角 / 全六类）。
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

### 1.3 精英「守卫者」第三 / 第四关本体：Quaternius Giant（V1.10.19 起，V1.10.22 起只负责三、四关）

> V1.10.22 玩家要求「精英按关卡分模型」：第一 / 二关用 Mech（见 1.5），第三 / 四关用这只巨人。
> 两只同走一条 OBJ + 32×32 图集管线、同一个 4.60 m 档位（`height=2.30 × scale=2.0`），只是剪影不同。

玩家要求「精英模型换成和近战僵尸同系列的：从 Quaternius 的 CC0 角色包里挑一只最合适做
『厚重装甲守卫』的」。近战僵尸（突袭体）就是 Poly Pizza 上 **Quaternius** 的 `Zombie`，
所以本轮也从同一作者的 CC0 角色里选，选型结果：

- 站点：**Poly Pizza**（作者 Quaternius，结构化字段 `"Licence": "CC0 1.0"`）
- 模型页：<https://poly.pizza/m/BldaiPtyJa>（**Giant**，作者 **Quaternius**，<https://quaternius.com>）
- 许可证：**CC0 1.0 Universal（Public Domain Dedication）**，无署名义务；
  许可全文 <https://creativecommons.org/publicdomain/zero/1.0/>
- 下载：<https://static.poly.pizza/260aff73-1409-4a45-9746-b078229d8cf3.glb>
  （245,620 字节，2026-12-24；页面 `"Type": "FBX"`，Poly Pizza 提供 GLB 镜像）
- 自带动画 7 段（`EnemyArmature|Attack / Death / HitRecieve / Idle / Jump / Run / Walk`，1 个蒙皮），
  本次只烘焙 `Idle` 第 0 帧做静态姿势

选型对比（同为 Quaternius 在 Poly Pizza 上的 CC0 且自带贴图）：

| 候选 | 贴图 | 三角 | 宽/高 | 结论 |
| --- | --- | --- | --- | --- |
| **Giant**（本版采用） | 原生 32×32 图集 | 3,812 | 0.76 | 块状巨躯、驼背前探、体重最足，撑得起 4.60 m 的精英 |
| Skeleton（带甲 + 红缨盔） | 原生 32×32 图集 | 6,854 | 0.62 | 有盔甲但骨架细长，不像「厚重」 |
| Skeleton（持斧 / 持匕首） | 1024×1024 图集 | 11.7k / 14.3k | 1.34 / 0.98 | 双臂横张，包围盒比身高还宽，命中胶囊与窄巷都不合适 |

其余 Quaternius 角色（Orc / Goleling / 士兵 / SWAT 等）在 GLB 内 `images: []`，是纯材质色，不满足「自带贴图」。

仓库内文件与转换方式：

| 仓库文件 | 来源 | 说明 |
| --- | --- | --- |
| `assets/enemies/elite.obj` | GLB 的 `Giant` 网格 | `tools/import_glb.py` 离线转换：烘焙 Idle 第 0 帧、归一化身高 1.0、脚底 y=0、x/z 居中 → OBJ（3,158 顶点 / 3,812 三角） |
| `assets/enemies/elite_texture.png` | GLB 的 `images[0]`（`Atlas.png`） | 原样导出（32×32，3,567 字节），未改色 / 未缩放 / 未重压缩 |
| `assets/enemies/elite_LICENSE.txt` | — | 来源链接、作者、许可原文、改动说明（与素材同目录） |
| `tools/import_glb.py` | 本仓库 | 新增 `--height`（归一化身高）与 `--no-uv-flip`（个别 FBX 转出的 GLB 已是左下原点 UV） |

- **UV 方向坑（如实记录）**：这只 GLB 由 FBX 转出，UV 已是左下原点；按脚本默认翻 V 会采到图集里的
  空白像素，整只渲染成白色。实测对比后改用 `--no-uv-flip` 原样导入，与近战僵尸（需要翻 V）区分开。
- 运行参数：`EnemyAssetDef` 里 `height=2.30 m`（乘体型倍率 2.0 = 世界身高 **4.60 m**）、`yawDeg=180`
  （导入后实测模型本地正面是 **+Z**，按工程约定「本地正面 -Z」补 180°，与突袭体一致）；
  32×32 贴图 ≤64 px，沿用**最近邻**过滤。
- 近似处理：不带骨骼动画，仍是静态网格 + 转向 / 受击闪白 / 死亡下沉；
  肩甲、腰带、视缝等只由 1.4 的 8 件小体量装饰补足（不再挂 31 件重型甲片）。
- 未采用的站点/资产：Kenney.nl 在本环境仍返回 **403**；quaternius.com 的骑士包走 Google Drive，
  本环境 TLS 被重置；Poly by Google 归档多为顶点色无贴图。

### 1.4 精英装饰件（V1.10.22：两只本体各 8 件小体量强调）

- 全部是引擎内图元（方块）拼装 + **平色着色**，不新增任何第三方素材或贴图；
  坐标用「归一化身高 1.0、正面 +Z、脚底 y=0」的模型空间，与本体共用同一个变换矩阵。
- 按玩家要求「保持模型原貌、不加厚甲」，每只只挂 **8 件**，颜色一律取关卡主题色：
  第一 / 二关（Mech）：胸板 + 胸核、左右肩甲、腰线 + 腰灯、领口灯、背灯；
  第三 / 四关（Giant）：发光视缝、左右肩甲、腰带 + 带扣、胸板 + 胸核、背脊条。
- 三角面：每只 **96**（8 件 × 12 三角），本体 4,008（Mech）/ 3,812（Giant），
  合计 4,104 / 3,908，都远低于「≤2× 本体」预算。
- 四关换色（同关每只一致）：街区钢灰 + 危险橙 / 实验室冷钢蓝 + 毒绿 / 庭院砂岩 + 暖金 / 雾沼苔绿 + 荧光青；
  本体贴图**不再整体染色**（只保留其他敌人同样的 12% 强调色混色），主题色靠这 8 件表达。
- 对位依据（两只分别实测切片）：
  Mech —— 胸 y 0.45–0.60（前表面 z≈0.30）、肩 y≈0.66（|x|≈0.36）、腰 y≈0.30、领口 y≈0.70；
  Giant —— 眼线 y≈0.88（前探 z≈0.25）、肩 y≈0.79（|x|≈0.32）、腰 y≈0.40、躯干前表面 z≈+0.06。
- 判定：`Game::castShot` 取「本体水平半宽 ×0.98 ∪ 装饰外缘，夹在碰撞半径 2.8 倍内」——
  Mech 命中胶囊 **1.89 m**、Giant **1.66 m**（本体半宽 2.04 / 1.75 m）；碰撞半径仍是 **0.84 m**
  （后巷 1.80 m、直径 1.68 m + 0.10 m 余量通过），胶囊高度 = 4.60 m。
- 历史：V1.10.17–V1.10.21 曾用 31 件重型装饰（头冠 / 披风 / 巨斧等）贴合当时的本体，
  V1.10.22 按「不加厚甲」精简为 8 件。

### 1.5 精英「守卫者」第一 / 第二关本体：Quaternius Mech（V1.10.22 新增，CC0）

- 站点：**Poly Pizza**；模型页 <https://poly.pizza/m/D5wW2jDO42>（**Mech**，作者 **Quaternius**）
- 许可证：**CC0 1.0 Universal**（页面结构化字段 `"Licence":"CC0 1.0"`），无署名义务
- 下载：<https://static.poly.pizza/750173d2-53aa-4318-95dc-5f8e6d2dcad2.glb>（2026-12-24）
- 数据：**4,008 三角**、1 张 **32×32 图集（612 字节）**、17 段动画（同样只烘焙 `Idle` 第 0 帧）

| 仓库文件 | 来源 | 说明 |
| --- | --- | --- |
| `assets/enemies/elite_mech.obj` | 上述 GLB 的 `Mech` 网格 | `tools/import_glb.py` 离线转换：烘焙 Idle 第 0 帧、归一化身高 1.0、脚底 y=0、x/z 居中 |
| `assets/enemies/elite_mech_texture.png` | GLB 的 `images[0]` | 原样导出（32×32，612 字节），未改色 / 未缩放 / 未重压缩 |
| `assets/enemies/elite_mech_LICENSE.txt` | — | 来源链接、作者、许可原文、改动说明 |

- **UV 方向**：与巨人一样由 FBX 转出，图集取色条在 `v≈0.36` 下半区，必须 `--no-uv-flip`
  （翻 V 会整只采到空白、渲染成白色 —— 已用「两种采样颜色饱和度」对比复核）。
- 比例：归一化后 **0.887 × 1.000 × 0.669**（宽 × 高 × 深），放大到 4.60 m 后
  **4.08 × 4.60 × 3.08 m**；巨人 4.60 m 档位下是 **3.50 × 4.60 × 2.41 m**，两者身高一致、体量接近。
- 朝向：模型本地正面（狗头 / 胸甲面）为 **+Z**，`yawDeg=180` 后与工程约定「本地正面 -Z」一致，
  转向逻辑下正脸始终朝玩家。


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
- 贴图体积：突袭体 512×512 全彩图集（6,256 B）；精英两只各一张 32×32 原生调色板图集
  （Giant 3,567 B / Mech 612 B）；其余四类仍是 3–6×1 调色板（合计 300 B）。
- 没有从任何商业游戏提取、也没有使用来源不明的模型包；下载不到的站点（Kenney 403）已在上文如实记录。
- V1.10.22 精英 · 守卫者按关卡分两只 Quaternius CC0 本体（1.3 的 Giant / 1.5 的 Mech），
  网格与贴图原样使用；装饰件精简为每只 8 件引擎内方块（1.4 节），**不新增任何第三方素材或贴图**。
