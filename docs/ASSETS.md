# 素材来源与许可记录（V1.10.12）

本文档按用户硬性约束维护：**只用 CC0 / 免费商用素材，或引擎内自建几何；来源不明的素材一律不用**。
每个新增素材必须写清「来源链接 / 作者 / 许可证」，无许可信息的素材不得进仓库。

## 1. 敌人模型：全部为引擎内低多边形几何拼装（无外部素材）

V1.10.12 的六类敌人模型（突袭体 / 狙击体 / 自爆体 / 盾卫 / 守卫者 / 熔炉之核）
**没有使用任何第三方模型、贴图或 glTF/OBJ 文件**，而是用引擎自带的 4 种单位图元
（立方体 `prims::cube`、圆柱 `cylinder`、球 `sphere`、圆锥 `cone`）按类型拼装：

| 文件 | 内容 | 来源 | 许可 |
| --- | --- | --- | --- |
| `src/game/EnemyModel.h` | 部件数据结构（图元 / 位置 / 尺寸 / 颜色 / 自发光 / 武器标记） | 本仓库自写 | 本仓库自制，CC0 1.0 |
| `src/game/EnemyModel.cpp` | 6 类敌人 × 4 关主题的模型拼装与配色（每类 14–24 个图元） | 本仓库自写 | 本仓库自制，CC0 1.0 |
| `src/game/Game.cpp` | 把部件映射到 `prims::*` 并按 `Enemy::pos / yawDeg / scale` 组装 | 本仓库自写 | 本仓库自制，CC0 1.0 |

- 颜色、尺寸、发光强度是代码里的常量，不需要贴图，也没有 UV / 材质文件。
- 同一类型在四个关卡之间**只改变颜色**（装甲按 22–30% 混入关卡主题色，强调色与发光件取关卡色），
  骨架（部件数量 / 位置 / 尺寸）完全一致，因此不需要为每关单独准备素材。
- 因此本批敌人模型**没有第三方署名义务，也不存在许可污染风险**。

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

- **没有引入任何第三方敌人模型 / 骨骼动画 / glTF**：按需求允许的“先用引擎内几何拼装实现”，
  首版不增加 glTF 解析依赖，三平台构建配置保持不变。
- 没有新增贴图：模型是纯色平涂 + 自发光件，贴图体积增加为 0。
- 没有从任何商业游戏提取、也没有使用来源不明的模型包。
