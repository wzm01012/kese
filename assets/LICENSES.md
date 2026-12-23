# 第三方素材清单与许可（V1.9.0）

本版本新增了武器 3D 模型 / 武器图标 / 道具图标。全部素材均为 **CC0 1.0（公共领域）** 或本仓库自制（同样以 CC0 释放），不含任何“来路不明”或需署名/传染性的素材。

- 核实日期：2026-12-23
- 许可全文：CC0 1.0 <https://creativecommons.org/publicdomain/zero/1.0/>
- 素材根目录：`assets/weapons/`、`assets/icons/weapons/`、`assets/icons/items/`

## 1. 武器 3D 模型（7 个，第三方 CC0）

来源：OpenGameArt 条目 **Low Poly Weapon Pack**，作者 **byzmod3d**，条目页明确标注 `License: CC0 (Public Domain) — free to use for any purpose, no attribution required`。

- 条目页：<https://opengameart.org/content/low-poly-weapon-pack>
- 下载日期：2026-12-23
- 改动：**未修改文件内容**。游戏在加载时做“平移到包围盒中心 + 最长轴缩放到 1”的运行时归一化（不写回文件）。

| 文件 | 对应武器 | 直链 | 许可 |
| --- | --- | --- | --- |
| `assets/weapons/m16.obj` | 战术步枪 Rifle | <https://opengameart.org/sites/default/files/m16.obj> | CC0 1.0 |
| `assets/weapons/pistol.obj` | 手枪 Pistol | <https://opengameart.org/sites/default/files/pistol.obj> | CC0 1.0 |
| `assets/weapons/12_gauge.obj` | 霰弹枪 Shotgun | <https://opengameart.org/sites/default/files/12_gauge.obj> | CC0 1.0 |
| `assets/weapons/sniper.obj` | 激光枪 Laser（长枪身 + 青色自发光） | <https://opengameart.org/sites/default/files/sniper.obj> | CC0 1.0 |
| `assets/weapons/karambit.obj` | 振动刀 Blade | <https://opengameart.org/sites/default/files/karambit.obj> | CC0 1.0 |
| `assets/weapons/stg44.obj` | 电磁枪 Tesla（紫色自发光） | <https://opengameart.org/sites/default/files/stg44.obj> | CC0 1.0 |
| `assets/weapons/rpg7_1.obj` | 榴弹发射器 Grenade | <https://opengameart.org/sites/default/files/rpg7_1.obj> | CC0 1.0 |

## 2. 武器 3D 模型（1 个，本仓库自制）

| 文件 | 说明 | 生成脚本 | 许可 |
| --- | --- | --- | --- |
| `assets/weapons/drone.obj` | 无人机 Drone（机体 / 四机臂 / 旋翼盘 / 前置镜头，364 顶点 / 206 面） | `tools/gen_drone_model.py` | 本仓库自制，CC0 1.0 |

CC0 素材库里没有可直接下载的 OBJ 无人机（`futuristic-drone-in-3d` 只提供 `.blend`），因此按预案用程序化几何补齐。

## 3. 图标（34 个，由脚本生成）

| 目录 | 数量 | 生成方式 | 许可 |
| --- | --- | --- | --- |
| `assets/icons/weapons/*.png` | 8（128×128，RGBA） | `tools/gen_icons.py` 读取上表 OBJ，做正交 3/4 视角软件光栅化 + 兰伯特着色 | CC0 1.0（衍生自 CC0 模型） |
| `assets/icons/items/*.png` | 26（96×96，RGBA） | `tools/gen_icons.py` 程序化图元绘制（子弹 / 齿轮 / 护盾 / 药瓶等） | 本仓库自制，CC0 1.0 |

重新生成：`python3 tools/gen_drone_model.py && python3 tools/gen_icons.py`（仅依赖 Python 标准库）。

## 4. 第三方代码依赖

| 文件 | 用途 | 许可 | 来源 |
| --- | --- | --- | --- |
| `third_party/stb/stb_image.h` | PNG/JPG/TGA 解码（图标贴图加载） | **Public Domain / MIT 双许可**（文件头原文 "public domain"） | <https://github.com/nothings/stb/blob/master/stb_image.h> |
| `third_party/stb/stb_image_write.h` | 截图写 PNG（V1.4 起既有） | 同上 | 同上 |

## 5. 评估过但未采用的素材源

| 来源 | 结论 | 原因 |
| --- | --- | --- |
| Kenney（<https://kenney.nl/assets/blaster-kit>） | 未采用 | 站点对沙箱请求返回 `403`（199 字节），无法下载 |
| Quaternius（<https://quaternius.com>） | 未采用 | 下载走 Google Drive 文件夹，无法直链取包 |
| poly.pizza | 未采用 | 搜索 API 需要 API key（返回 `You need an API key`） |
| Poly Haven（模型区） | 未采用 | 模型均为场景道具（家具 / 岩石 / 食物），没有武器 |
| OpenGameArt 其它武器条目（`scifi-weapon`、`energy-rifle`、`emg-01a`、`futuristic-drone-in-3d`、`low-poly-staffs`、`mk2-grenade` 等） | 未采用 | 只提供 `.blend` / `.fbx` / 打包 zip（6–27MB，沙箱带宽 60s 内下不完）；OBJ 直链是最小依赖方案 |
| Poly Haven / ambientCG 的 PBR 贴图 | 未采用 | 本批 CC0 OBJ 不含 UV 与 MTL，照片级 PBR 贴图无处可贴；图标走“模型投影渲染”更贴合现有 toon 风格 |

## 6. 未引入的内容（如实说明）

- 没有引入第三方贴图 / 法线贴图 / HDRI：本批模型无 UV，贴图管线已实现（`src/gfx/Texture.*` + `uAlbedo` 采样），当前只用于图标纹理与未来的带 UV 模型。
- 没有引入任何第三方音频：音效仍为 `src/core/Audio.cpp` 程序化合成。
- 字体沿用仓库既有 `assets/fonts/ui_cjk.otf`（OFL，V1.4.6 起）。
