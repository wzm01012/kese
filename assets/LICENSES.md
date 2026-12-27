# 第三方素材清单与许可（V1.10.38）

本版本新增了武器 3D 模型 / 武器图标 / 道具图标 / 属性（身体部位）图标。全部素材均为 **CC0 1.0（公共领域）**、本仓库自制（同样以 CC0 释放），或按用户 2026-12-23 放宽后的规则“可免费下载”的素材；不含任何“来路不明”、盗版或从商业游戏拆出的资源。

> V1.10.1（2026-12-23）：只调整悬浮武器摆位与开火弹道，**未新增或替换任何素材**，清单与许可保持不变。
> V1.10.2（2026-12-24）：只调整悬浮枪朝向与振动刀挥砍轨迹，**未新增或替换任何素材**，清单与许可保持不变。
> **V1.10.37（2026-12-27）：按用户要求“重新找更精致的武器模型”，把 7 把枪/刀从 byzmod3d「Low Poly Weapon Pack」整体换成 Quaternius「Ultimate Gun Pack」（同为 CC0）。旧 7 个 OBJ 已删除，新 7 个 OBJ 见第 1 节；无人机仍为本仓库自制（第 2 节）。**
> V1.10.38（2026-12-27）：V1.10.37 误把敌人分关卡资产一起回退，本版按用户上传的 V1.10.36 源码包恢复全部敌人资产与代码；**素材许可没有任何变化**，武器部分与 V1.10.37 完全相同。

- 核实日期：2026-12-27
- 许可全文：CC0 1.0 <https://creativecommons.org/publicdomain/zero/1.0/>
- 素材根目录：`assets/weapons/`、`assets/icons/weapons/`、`assets/icons/items/`、`assets/icons/stats/`

## 1. 武器 3D 模型（7 个，第三方 CC0）

来源：OpenGameArt 条目 **Ultimate Gun Pack**，作者 **Quaternius**，条目页标注 `License(s): CC0`（CC0 1.0 公共领域，可商用、可修改、无署名义务；本清单仍按要求登记出处）。

- 条目页：<https://opengameart.org/content/low-poly-guns-pack>
- 下载包：<https://opengameart.org/sites/default/files/ultimate_gun_pack_by_quaternius.zip>
- 下载日期：2026-12-27；包 SHA-256 前 24 位：`6bbae4cd42a520bd2ed95881`
- 改动：**仅做朝向适配**（`tools/prep_weapon_models.py`）：枪械源模型枪口朝本地 +X，绕 Y 轴 +90° 转到 -Z（与仓库既有约定一致，`WeaponAssetDef.yawDeg = 180` 保持不变）；刺刀源模型刀尖朝 +X，绕 Z 轴 +90° 把长轴转到 +Y（`Viewmodel` 近战分支按「长轴 = 本地 +Y」挥砍）。**未改造型、未缩放、未重拓扑**；运行时仍由 `AssetLibrary::normalizeModel` 做「包围盒居中 + 最长轴 = 1」。
- 生成命令：`python3 tools/prep_weapon_models.py "<解包后的>/Ultimate Gun Pack - July 2019/OBJ" assets/weapons`

| 文件 | 对应武器 | 源模型 | 规模（顶点 / 面） | 许可 |
| --- | --- | --- | --- | --- |
| `assets/weapons/rifle_ar1.obj` | 战术步枪 Rifle | `AssaultRifle_1.obj` | 700 / 561 | CC0 1.0 |
| `assets/weapons/pistol_p4.obj` | 手枪 Pistol | `Pistol_4.obj` | 687 / 618 | CC0 1.0 |
| `assets/weapons/shotgun_s3.obj` | 霰弹枪 Shotgun | `Shotgun_3.obj` | 524 / 453 | CC0 1.0 |
| `assets/weapons/laser_sr2.obj` | 激光枪 Laser（长枪身 + 青色自发光） | `SniperRifle_2.obj` | 886 / 834 | CC0 1.0 |
| `assets/weapons/blade_bayonet.obj` | 振动刀 Blade（刺刀） | `Accessories/Bayonet_2.obj` | 188 / 180 | CC0 1.0 |
| `assets/weapons/tesla_bp2.obj` | 电磁枪 Tesla（紫色自发光） | `Bullpup_2.obj` | 1358 / 1085 | CC0 1.0 |
| `assets/weapons/grenade_so.obj` | 榴弹发射器 Grenade（短管折开式） | `Shotgun_SawedOff.obj` | 500 / 451 | CC0 1.0 |

## 2. 武器 3D 模型（1 个，本仓库自制）

| 文件 | 说明 | 生成脚本 | 许可 |
| --- | --- | --- | --- |
| `assets/weapons/drone.obj` | 无人机 Drone（机体 / 四机臂 / 旋翼盘 / 前置镜头，364 顶点 / 206 面） | `tools/gen_drone_model.py` | 本仓库自制，CC0 1.0 |

CC0 素材库里没有可直接下载的 OBJ 无人机（`futuristic-drone-in-3d` 只提供 `.blend`），因此按预案用程序化几何补齐；V1.10.38 重新检索后仍然如此，故保留。

## 3. 图标（52 个，由脚本生成）

| 目录 | 数量 | 生成方式 | 许可 |
| --- | --- | --- | --- |
| `assets/icons/weapons/*.png` | 8（128×128，RGBA） | `tools/gen_icons.py` 读取上表 OBJ，做正交 3/4 视角软件光栅化 + 兰伯特着色 | CC0 1.0（衍生自 CC0 模型） |
| `assets/icons/items/*.png` | 26（96×96，RGBA） | `tools/gen_icons.py` 程序化图元绘制（子弹 / 齿轮 / 护盾 / 药瓶等） | 本仓库自制，CC0 1.0 |
| `assets/icons/stats/*.png` | **18（96×96，RGBA，V1.10.0 新增）** | `tools/gen_icons.py` 的 `STAT_ICONS` 表程序化图元绘制 | 本仓库自制，CC0 1.0 |

### 3.1 V1.10.0 属性 / 身体部位图标（18 个，逐项）

需求是“按提升的身体部位配图标”（参考 Brotato）：移速=疾跑鞋、攻击范围=眼睛、生命=肺、伤害=肌肉、攻速=反应能力（神经）。

| 文件 | 部位 / 属性 | 用途 |
| --- | --- | --- |
| `assets/icons/stats/speed.png` | 疾跑鞋 | 移动速度（属性面板） |
| `assets/icons/stats/range.png` | 眼睛 | 攻击距离（升级卡「战术测距」/属性面板） |
| `assets/icons/stats/vitality.png` | 肺 | 生命上限 / 再生（升级卡「体质强化」） |
| `assets/icons/stats/damage.png` | 肌肉（屈臂） | 伤害（升级卡「弹头淬炼」） |
| `assets/icons/stats/rate.png` | 神经 / 闪电 | 攻速（升级卡「扳机调校」） |
| `assets/icons/stats/crit.png` | 靶心 | 暴击率（「要害直觉」） |
| `assets/icons/stats/critmul.png` | 爆裂星 | 暴击伤害（「致命一击」） |
| `assets/icons/stats/armor.png` | 胸甲 | 护甲 / 减伤（「护甲训练」） |
| `assets/icons/stats/dodge.png` | 步法 | 闪避窗口（「预判身法」） |
| `assets/icons/stats/magnet.png` | 磁铁 | 拾取范围（「磁力亲和」） |
| `assets/icons/stats/xp.png` | 笔记 | 经验获取（「战术复盘」） |
| `assets/icons/stats/gold.png` | 金币 | 货币获取（「拾荒本能」） |
| `assets/icons/stats/area.png` | 爆炸 | 群战伤害（「群体压制」） |
| `assets/icons/stats/elite.png` | 骷髅 | 精英 / 首领伤害（「破甲技巧」） |
| `assets/icons/stats/accuracy.png` | 准星 | 命中精度（「稳枪训练」） |
| `assets/icons/stats/discount.png` | 优惠券 | 商店 / 刷新折扣 |
| `assets/icons/stats/barrier.png` | 能量罩 | 护盾 |
| `assets/icons/stats/slot.png` | 齿轮 | 槽位 / 等级等杂项 |

**为什么是程序化生成**：这 18 个图标是“身体部位语义”的定制图，公开的 CC0 图标包里没有一套能同时覆盖“肺 / 肌肉 / 神经 / 疾跑鞋”且风格统一的素材；按需求里“找不到的用程序化生成并在清单里注明”的兜底条款，全部由 `tools/gen_icons.py` 用图元绘制（圆 / 椭圆 / 三角 / 线段），本仓库自制并以 CC0 释放，无第三方署名义务。

- 生成命令：`python3 tools/gen_icons.py`（只依赖 Python 标准库，离线可复现）
- 覆盖关系：`src/game/StatIcons.h` 的 `StatIconId` 与上表一一对应；缺文件时游戏不崩，升级卡/属性行自动退回纯文字。

## 4. 第三方代码依赖

| 文件 | 用途 | 许可 | 来源 |
| --- | --- | --- | --- |
| `third_party/stb/stb_image.h` | PNG/JPG/TGA 解码（图标贴图加载） | **Public Domain / MIT 双许可**（文件头原文 "public domain"） | <https://github.com/nothings/stb/blob/master/stb_image.h> |
| `third_party/stb/stb_image_write.h` | 截图写 PNG（V1.4 起既有） | 同上 | 同上 |

## 5. 评估过但未采用的素材源

| 来源 | 结论 | 原因 |
| --- | --- | --- |
| Kenney（<https://kenney.nl/assets/blaster-kit>） | 未采用（V1.10.37 复评） | 官网仍 `403`；OGA 镜像 `kenney_blaster-kit_2.1.zip`（CC0，40 把）可下载，但全是科幻玩具风爆能枪，与现有关卡 / 敌人 / 武器命名（战术步枪、霰弹枪…）风格不搭，故未采用 |
| Quaternius（<https://quaternius.com>） | **已采用（V1.10.37）** | 官网走 Google Drive 不可直链，但 OGA 镜像 `ultimate_gun_pack_by_quaternius.zip`（CC0，39 把 OBJ）可直接下载；见第 1 节 |
| poly.pizza | 未采用 | 搜索 API 需要 API key（返回 `You need an API key`） |
| Poly Haven（模型区） | 未采用 | 模型均为场景道具（家具 / 岩石 / 食物），没有武器 |
| OpenGameArt「High-poly AK-47」（CC0，15 694 面 OBJ） | 未采用（V1.10.37 评估） | 单把模型且写实度远高于其它 7 把，混在一起精细度断层；只做 1 把会让其余武器显得更糙 |
| OpenGameArt「low poly modern weapons」/「Various Small Arms」 | 未采用（V1.10.37 评估） | 只提供 `.blend`，沙箱无 Blender，无法导出 OBJ |
| OpenGameArt「LowPoly RPG7」 | 未采用（V1.10.37 评估） | 只提供 `.fbx` + 贴图，无 OBJ；榴弹发射器改用同套「短管折开式」外形 |
| OpenGameArt「RPG Pack」/「rocket_launcher」（CC0） | 未采用（V1.10.37 评估） | 只提供 Godot `.blend` / 贴图，无可用 OBJ |
| OpenGameArt「Blaster Kit」（Kenney 镜像）、「Cethiel's Weapons」 | 未采用（V1.10.37 评估） | Kenney 为科幻爆能枪（风格不搭）；Cethiel 是奇幻刀剑盾，没有枪械 |
| OpenGameArt 其它武器条目（`scifi-weapon`、`energy-rifle`、`emg-01a`、`futuristic-drone-in-3d`、`low-poly-staffs`、`mk2-grenade` 等） | 未采用 | 只提供 `.blend` / `.fbx`；OBJ 直链是最小依赖方案 |
| Poly Haven / ambientCG 的 PBR 贴图 | 未采用 | 本批 CC0 OBJ 不含 UV 与 MTL，照片级 PBR 贴图无处可贴；图标走“模型投影渲染”更贴合现有 toon 风格 |
| Kenney 图标包（Game Icons / Interface，CC0） | 未采用（V1.10.0 重新评估） | 都是通用符号（箭头 / 按钮 / 道具），没有“肺 / 肌肉 / 神经 / 疾跑鞋”这类身体部位语义，凑不齐 18 项统一风格 |
| OpenGameArt 的 body parts / organs 图标搜索 | 未采用（V1.10.0） | 没有成套 CC0 直链包（多为单张 PNG 或需登录的 zip），逐张下载无法保证风格一致 |

## 6. 未引入的内容（如实说明）

- 没有引入第三方贴图 / 法线贴图 / HDRI：本批模型无 UV，贴图管线已实现（`src/gfx/Texture.*` + `uAlbedo` 采样），当前只用于图标纹理与未来的带 UV 模型。
- 没有引入任何第三方音频：音效仍为 `src/core/Audio.cpp` 程序化合成。
- 字体沿用仓库既有 `assets/fonts/ui_cjk.otf`（OFL，V1.4.6 起）。
