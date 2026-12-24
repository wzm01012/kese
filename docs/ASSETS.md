# 素材来源与许可记录（V1.10.23）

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

### 1.3 精英「守卫者」第三 / 第四关本体：Quaternius Big arm（**CC-BY 3.0**，V1.10.23）

- 站点：Poly Pizza；模型页 <https://poly.pizza/m/KaVJET0WHx>（**Big arm**，作者 **Quaternius**）
- 许可证：**CC-BY 3.0**（Creative Commons Attribution 3.0 Unported），全文
  <https://creativecommons.org/licenses/by/3.0/>
- **署名义务（已落实两处，不得删除）**：
  1. 游戏内：关卡选择 / 关于面板底部固定一行「「Big arm 巨臂」by Quaternius — CC-BY 3.0」
     （`src/ui/Ui.cpp::drawLevelSelectPanel`，开局即见，游戏中按 M 可随时查看）；
  2. 文档：本节 + `README.md` 变更条目 + `assets/enemies/elite_LICENSE.txt`。
- 数据：**5,670 三角**、1 张 **512×512 图集（3,524 字节）**、14 段动画（只烘焙 `Idle` 第 0 帧）
- 归一化包围盒 **1.438 × 1.000 × 0.416**（宽 × 高 × 深）；× 4.60 m 档位后 **6.61 × 4.60 × 1.91 m**
- 朝向：本地正面 **+Z**（胸口 / 头朝 +Z），`yawDeg = 180` 对齐工程约定；正脸已在四关近景逐只复核

| 仓库文件 | 说明 |
| --- | --- |
| `assets/enemies/elite.obj` | 上述 GLB 经 `tools/import_glb.py` 转 OBJ（烘焙 Idle 第 0 帧、身高归一化 1.0、脚底 y=0、x/z 居中） |
| `assets/enemies/elite_texture.png` | GLB `images[0]` 原样导出（512×512，3,524 B），未改色 / 未缩放 / 未重压缩 |
| `assets/enemies/elite_LICENSE.txt` | 来源、作者、许可、署名义务、改动说明 |

### 1.4 精英「守卫者」第一 / 第二关本体：Quaternius Mimic（CC0，V1.10.23）

- 站点：Poly Pizza；模型页 <https://poly.pizza/m/B8HrWzkuNp>（**Mimic**，**Quaternius**，**CC0 1.0**）
- 数据：**11,377 三角**、1 张 **1024×1024 图集（28,281 字节）**、无动画
- 归一化包围盒 **0.759 × 1.000 × 0.538**；× 4.60 m 后 **3.49 × 4.60 × 2.47 m**
- 朝向：锁扣 / 开口那一面是本地 **+Z**，`yawDeg = 180`；转向下始终把「会咬人的那一面」朝玩家
- 文件：`assets/enemies/elite_mimic.obj` / `elite_mimic_texture.png` / `elite_mimic_LICENSE.txt`

### 1.5 精英装饰件（V1.10.23：两只本体各 6–8 件小体量强调）

- 全部是引擎内方块 + 平色着色，不新增第三方素材；坐标是「身高 1.0 / 正面 +Z / 脚底 y=0」的模型空间。
- 宝箱怪（6 件，72 三角）：箱盖缝描边、锁扣、锁孔发光、2 个铰链、背灯 —— 保留箱子剪影；
- 巨臂（8 件，96 三角）：发光视缝、双肩甲、腰带 + 带扣、胸板 + 胸核、背灯；
- 四关换色（同关每只一致）：街区钢灰 + 危险橙 / 实验室冷钢蓝 + 毒绿 / 庭院砂岩 + 暖金 / 雾沼苔绿 + 荧光青；
  本体贴图不染色，只保留其他敌人同样的 12% 强调色混色。
- 判定：`Game::castShot` 取「本体水平半宽 ×0.98 ∪ 装饰外缘，夹在碰撞半径 2.8 倍内」→
  宝箱怪 **2.35 m**（撞上限）、巨臂 **2.35 m**（臂展 3.31 m 按武器件处理，不进胶囊）；
  碰撞半径仍 **0.84 m**（后巷 1.80 m 通过），胶囊高度 = 4.60 m。

### 1.6 首领「熔炉之核」四关本体（V1.10.23，全部 Quaternius）

四只都归一化到身高 1.0，档位 **2.16 × 体型 4.0 = 8.64 m**，占比一致；只换剪影与主题色装饰。

| 关卡 | 模型 | 页面 | 许可 | 三角 | 贴图 | 归一化包围盒 | 8.64 m 下尺寸 | 朝向修正 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| 第一关 · 街区 | Mech 机械守卫 | [D5wW2jDO42](https://poly.pizza/m/D5wW2jDO42) | CC0 1.0 | 4,008 | 32×32 / 612 B | 0.887×1.000×0.669 | 7.66×8.64×5.78 m | `yawDeg=180`（+Z 正面） |
| 第二关 · 实验室 | Yeti 雪怪 | [xtMYEVzyw0](https://poly.pizza/m/xtMYEVzyw0) | CC0 1.0 | 3,070 | 32×32 / 3,567 B | 0.983×1.000×0.662 | 8.49×8.64×5.72 m | `yawDeg=180`（+Z 正面） |
| 第三关 · 庭院 | Skeleton 重甲骷髅 | [DM4QScSmbS](https://poly.pizza/m/DM4QScSmbS) | CC0 1.0 | 6,854 | 32×32 / 3,567 B | 0.616×1.000×0.549 | 5.32×8.64×4.74 m | `yawDeg=180`（+Z 正面） |
| 第四关 · 雾沼 | Skeleton 巨骨战锤 | [1XZD9GK6Kj](https://poly.pizza/m/1XZD9GK6Kj) | CC0 1.0 | 11,668 | 1024² / 9,014 B | 1.347×1.000×1.006 | 11.64×8.64×8.69 m | **`yawDeg=0`（本地正面 -Z，经 0°/180° 对照渲染确认）** |

- 文件：`boss_yeti.*`、`boss_skeleton.*`、`boss_axe.*` 及同名 `_LICENSE.txt`；
  第一关首领直接复用 `elite_mech.obj` / `elite_mech_texture.png`（同一份 Quaternius Mech，不重复入库），
  许可见 `assets/enemies/elite_mech_LICENSE.txt`，档位在资产表里单独写 2.16 m。
- UV：四只都按 GLB 原方向导入（`--no-uv-flip` 自动判定），贴图原样、未改色 / 未缩放 / 未重压缩。
- 装饰件（每只 5–6 件、60–72 三角）：Mech 视缝 + 胸板胸核 + 双肩甲 + 背灯；雪怪双眼灯 + 胸核 + 肩线 + 领口条；
  重甲骷髅面甲视缝 + 冠饰 + 胸核 + 双肩线；巨骨战锤面部视缝 + 胸腔核心 + 背冠 + 双肩线（装饰同样放在 -Z 侧）。
- 碰撞：碰撞半径 **仍 2.00 m**（8.64 m 档位的躯干占地，臂展 / 锤子按武器件处理）；实测四关世界身高都是 8.64 m。
  命中胶囊按各自包围盒重算：第三关 **2.61 m**、第四关 **4.40 m（撞 2.2× 上限）**、其他两关 3.75 / 4.17 m。

### 1.7 第一关出怪点开阔化（V1.10.23，不涉及新素材）

四个出怪点从「贴楼 / 挨车 / 靠后巷」挪到马路与十字路口：`(-14, 0)`、`(14, 0)`、`(0, -13)`、`(0, 0)`。
`--verify` 新增断言逐点核对：净空半径 ≥2.5 m 内无挡人碰撞体（实测最小 **3.65 m**）、0.84 m 圆不被
`resolveCircle` 推开、与 5 辆车最近 **3.75 m**（要求 ≥2.0 m）、四点间距 ≥6 m、四只怪刷出后都不在几何体内。
本次未移动停车位 / 长椅 / 垃圾箱——原位置就不在四个新点 2.5 m 内。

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
