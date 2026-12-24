# 素材来源与许可记录（V1.10.14）

本文档按用户硬性约束维护：**只用 CC0 / 可商用授权的免费素材，或引擎内自建几何；来源不明的素材一律不用**。
每个新增素材必须写清「来源链接 / 作者 / 许可证」，无许可信息的素材不得进仓库。

## 1. 敌人模型（6 个 OBJ，第三方 CC0，V1.10.13）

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
| `assets/enemies/grunt.obj` | `Monster #43.obj` | 突袭体（近战，**备用**） | 角刃巨兽；V1.10.15 起突袭体按玩家参考图改用引擎几何，本文件不再参与渲染 |
| `assets/enemies/shooter.obj` | `Monster #22.obj` | 狙击体（远程） | 瘦高长袍 + 尖顶，站远处施法 |
| `assets/enemies/bomber.obj` | `Monster #33.obj` | 自爆体 | 尖刺圆壳，冲脸自爆 |
| `assets/enemies/shield.obj` | `Monster #10.obj` | 盾卫 | 圆盾状躯体 + 覆面头盔，正面难缠 |
| `assets/enemies/elite.obj` | `Monster #41.obj` | 守卫者（精英） | 宽肩巨臂，剪影明显大于杂兵 |
| `assets/enemies/boss.obj` | `Monster #1.obj` | 熔炉之核（首领） | 原包最大体型，巨型石躯 |

改动说明：

- **只取几何（OBJ 的 v / vn / vt / f）**，不加载包内贴图、不做材质替换、不做重拓扑；
  文件内容原样复制，未修改。
- 运行时做「按身高缩放 + 包围盒水平居中 + 脚底贴地」，不写回文件。
- 同一类型在四个关卡之间复用同一个模型，只按关卡调色板改平色（金属蓝 / 砂岩金 / 苔绿 / 钢灰 + 危险橙），
  因此同屏能看出「类型 + 关卡」两层信息，也避免为每关重复下载资产。
- 6 个模型合计约 300 KB；三角形合计随模型替换略升（`--verify` 实测值见验收报告），保持低模管线。
- V1.10.15：突袭体最终**不再使用第三方模型**——玩家提供参考图，改为引擎内低模几何复刻（`src/game/EnemyModel.cpp::buildGrunt`，26 件，无外部网格 / 贴图）；
  `grunt.obj` 与其调色板作为备用保留（可随时切回），许可仍为 CC0 / isaiah658。其余五类继续用包内 `#22 / #33 / #10 / #41 / #1` 模型与调色板。
  候选对比中试过 `#48`（狐）与 `#55`（蟹）做盾卫，因剪影不符回退 `#10`；所有候选均来自同一 CC0 包。

### 1.1 敌人贴图（V1.10.14，同一 CC0 素材包）

来自同一压缩包的 `UV Textures/Normal Colors/Monster #N Normal Color Palette.png`，
原样复制为 `assets/enemies/*_palette.png`，**未做任何修改 / 压缩 / 放大**：

| 仓库文件 | 原包文件 | 尺寸 | 字节 | 许可 |
| --- | --- | --- | --- | --- |
| `assets/enemies/grunt_palette.png` | `Monster #43 Normal Color Palette.png` | 3×1 | 78 | CC0 1.0 |
| `assets/enemies/shooter_palette.png` | `Monster #22 Normal Color Palette.png` | 4×1 | 78 | CC0 1.0 |
| `assets/enemies/bomber_palette.png` | `Monster #33 Normal Color Palette.png` | 3×1 | 69 | CC0 1.0 |
| `assets/enemies/shield_palette.png` | `Monster #10 Normal Color Palette.png` | 4×1 | 78 | CC0 1.0 |
| `assets/enemies/elite_palette.png` | `Monster #41 Normal Color Palette.png` | 3×1 | 75 | CC0 1.0 |
| `assets/enemies/boss_palette.png` | `Monster #1 Normal Color Palette.png` | 3×1 | 75 | CC0 1.0 |

- 合计 **453 字节**，无 mipmap、无压缩纹理；渲染时用 **GL_NEAREST** 采样（线性过滤会把 3–6 px 的相邻色块糊成渐变）。
- 6 个 OBJ 的 UV 覆盖率 **100%**（每个面都有 `vt`），无“缺 UV 靠平色补”的类型；包内没有 `usemtl` / `mtllib` / `g` 材质分组，
  每只怪只有一张调色板，因此按「每类型 1 网格 + 1 贴图」接入即可。

引擎内拼装模型（V1.10.12 的 `src/game/EnemyModel.cpp`，6 类 × 4 关主题）仍然保留：
当 `assets/enemies/` 缺失或某个 OBJ 解析失败时按原样回退，不会出现空模型 / 崩溃。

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

- **没有 CC-BY 素材**：本批敌人模型全部为 CC0，无署名义务；因此游戏内不需要额外署名界面，
  但作者与来源仍完整记录在本文件与 `assets/enemies/SOURCE-CREDITS.txt`，便于追溯。
- **没有引入骨骼动画 / glTF 运行时依赖**：第三方模型作为静态低模整体渲染（转向 / 出生生长 /
  受击闪白 / 死亡下沉仍由引擎状态驱动），构建依赖与三平台配置保持不变。
- 没有新增贴图：模型按关卡配色平涂，贴图体积增加为 0。
- 没有从任何商业游戏提取、也没有使用来源不明的模型包。
