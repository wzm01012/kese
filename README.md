# kese · V1 循环（第一人称射击 Roguelite）

从零搭建的可运行版本：**6 个武器槽 + 8 把武器（T1–T3）+ 击杀经验 → 升级三选一 + 19 个节点的三层流程**（土豆兄弟式成长循环）。
全部模型为几何体 + 纯色材质，无贴图、无正式美术资产。

- 技术栈：**OpenGL 4.5 Core**、C++20 + CMake、GLFW / glad / glm / ImGui / miniaudio（程序化音效，无音频资产）
- 设计依据：GDD v0.5（B 方案：T3 封顶 + 精英房两波 + 单房最短时长/增援）
- 建设说明原文：[docs/V0_灰盒_建设说明.md](docs/V0_灰盒_建设说明.md)
- 武器数值与设计意图：[docs/WEAPONS.md](docs/WEAPONS.md)
- 验收结果：[docs/验收报告.md](docs/验收报告.md)

---

## 玩法循环（V1）

1. **6 个武器槽**：LV1 起手 2 槽，每 3 级 +1（LV4=3 / LV7=4 / LV10=5 / LV13=6）。`1-6` 直选、滚轮在已装备槽之间循环。
2. **混合开火**：**当前选中的槽是“手动槽”**，只有按左键才开火、朝准星方向打；其余槽自动锁敌开火（射程内最近且有视线的目标）。所以槽 1 手动、槽 2-6 自动是默认状态，切到哪一槽哪一槽就变手动。
3. **8 把武器**：战术步枪 / 手枪 / 霰弹枪 / 激光枪 / 振动刀 / 电磁枪 / 榴弹发射器 / 无人机，每把有自己的射速、弹道、FX 与音效；同名武器可以叠加升阶，**最高 T3**（倍率 1.0 / 1.7 / 2.9）。
4. **升级三选一**：击杀给经验，满经验升级 → **战斗立刻暂停**弹出 3 张卡（属性 50% / 武器 30% / 机制 20%），`1/2/3` 或鼠标点击选择。清房不弹卡。
5. **19 个节点**：3 层 ×（5 普通 + 1 精英）+ 首领。精英房分两波（先杂兵、缓冲 1.5s 再出精英），WASD 走位打完整条线。
6. **B 方案护栏**：每房有 `minTime`（一层 30s / 二层 42s / 三层 48s / 精英 +8s），**在最短时长前清空会补刷 50% 编制（最多 2 次，经验打 6 折）**，避免“输出高 → 房间短 → 更安全”的正反馈把时长压没。

---

## 快速开始

### 依赖（Debian/Ubuntu）

```bash
sudo apt-get install -y build-essential cmake pkg-config \
  libglfw3-dev libglm-dev libgl1-mesa-dev libx11-dev libxrandr-dev \
  libxinerama-dev libxcursor-dev libxi-dev
```

ImGui、glad、stb 已内置在 `third_party/`，无需联网。

### 构建

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

构建后 `shaders/` 与 `assets/` 会自动复制到可执行文件旁（`build/`），直接运行即可。

### Windows x64（免安装）

发行包解压后直接双击 `kese_v0.exe` 即可，**不需要装任何运行时**（libgcc / libstdc++ / winpthread 已静态链接，只依赖系统自带的 KERNEL32/USER32/GDI32/SHELL32/msvcrt）。

运行要求：

- **OpenGL 4.5 Core**：显卡驱动要支持（2015 年后的独显、Intel HD 5xx 以上的核显基本都满足）。驱动太旧会在日志里提示创建上下文失败，更新显卡驱动即可。
- **必须在本机桌面运行**：Windows 远程桌面（RDP）默认只提供 OpenGL 1.1，会起不来；需要远程玩请用 VNC/Parsec 这类把画面传出来的方案，而不是 RDP。
- `shaders/`、`assets/` 必须和 `kese_v0.exe` 放在同一层目录（程序会从 exe 所在目录找资源）。

#### Windows 黑屏 / 起不来怎么排查

每次启动都会在 **exe 同目录**写 `kese_v0.log`（追加写，不覆盖上一次），里面记录：程序目录、资源根、`GL_VERSION` / `GL_RENDERER` / `GL_VENDOR` / GLSL 版本、每个着色器的编译/链接日志、渲染目标与 FBO 状态、OpenGL 错误（带阶段名）、以及启动 1–2 秒后的“上屏自检”像素值。

| 现象 | 处理 |
| --- | --- |
| 弹出“缺少运行资源” | 说明只解压了 exe 或直接在压缩包里双击。把 zip 完整解压到文件夹，保持 `shaders/`、`assets/` 与 exe 同层 |
| 弹出“需要 OpenGL 4.5” | 更新显卡驱动；不要用 RDP；双显卡笔记本设为“高性能显卡” |
| 窗口能开、HUD 可见但 3D 全黑 | 程序会自动检测并切到兼容渲染；也可以手动加 `--safe` 启动，或在游戏里按 `F9` 切换 |
| 想看显卡信息 | `kese_v0.exe --gl-info`，结果写进 `kese_v0.log` |

如果仍然黑屏，把 exe 同目录的 `kese_v0.log` 发回给开发者 —— 里面有显卡型号、失败阶段与像素自检结果，足够定位。

交叉编译（Linux 上出 Windows 包）：

```bash
cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake \
  -Dglfw3_DIR=<glfw-3.4 静态库安装前缀>/lib/cmake/glfw3 \
  -DGLM_INCLUDE_DIR=<只含 glm/ 的目录，不要指向 /usr/include>
cmake --build build-win -j$(nproc)
```

### 运行

```bash
cd build
./kese_v0            # 直接进入 60 秒 demo（不需要任何命令行参数）
```

其他入口：

| 命令 | 作用 |
| --- | --- |
| `./kese_v0` | 直接进入可玩循环（默认，从节点 1 开始打 19 个节点） |
| `./kese_v0 --verify` | 无窗口逻辑层验收自检（24 项：6 槽/自动开火/经验升级/三选一/T3 封顶/精英两波/增援/19 节点） |
| `./kese_v0 --shot <目录>` | 导出 13 张 1920×1080 截图：3/5/10 m × flat/toon、0.8/3.0 px 描边宽度、掠射角/墙角/大房间/描边来源调试回归机位 |
| `./kese_v0 --shot <目录> --shot-res 1280x720` | 指定截图分辨率（跨分辨率回归，已验证 720p / 1080p / 1440p） |
| `./kese_v0 --stability <秒>` | 自动交战稳定性测试（隐藏窗口，采样内存） |
| `./kese_v0 --panel` | 启动即打开参数面板 |
| `./kese_v0 --no-shadows` | 调试：关闭硬边阴影 |
| `./kese_v0 --safe` | 兼容渲染：跳过 MRT/描边/FXAA/色阶，直接画到窗口（黑屏排查用） |
| `./kese_v0 --gl-info` | 只把显卡/OpenGL 信息写进 `kese_v0.log` 后退出 |

## 操作

| 按键 | 功能 |
| --- | --- |
| 右键按住拖拽 | 转视角（默认方式，VNC / noVNC 可用） |
| 方向键 / IJKL | 转视角（键盘兜底） |
| 鼠标左键 | 当前选中的槽开火（振动刀 = 挥砍，激光枪 = 持续光束）；其余槽自动锁敌 |
| 1 / 2 / 3 / 4 / 5 / 6 | 选槽位 1-6（未解锁的槽按了无效） |
| 鼠标滚轮 | 在已装备槽之间循环（上 = 上一槽，下 = 下一槽） |
| 1 / 2 / 3（三选一弹卡时） | 选择对应卡片 |
| 鼠标移动（关闭 VNC 鼠标模式并点击锁定后） | 转视角（仅本地桌面） |
| WASD | 移动 |
| Shift | 冲刺（冷却 1.0s，无敌 0.25s） |
| R | 换弹 |
| Enter | 重开一局（阵亡 / 通关后） |
| F1 | 参数面板（六项可调 + 三档强化预设 + 槽位/成长状态 + 输入灵敏度/反转/VNC 鼠标模式） |
| F2 | flat / toon 一键切换 |
| F9 | 兼容渲染开关（黑屏时切，画面正常则不用动） |
| F3 | 进入对比场景并循环 3m / 5m / 10m 固定机位 |
| F5 | 截图当前 3D 画面（不含 HUD，存到 `screenshots/`） |
| Esc | 退出对比场景 / 释放鼠标 |
| F10 | 退出 |

> 默认开启「VNC 鼠标模式」：不调用 `GLFW_CURSOR_DISABLED`，点击画面不会锁定指针，视角只由右键拖拽和键盘控制。
> Xvnc/noVNC 不支持指针锁定，一旦锁定，游戏读到的仍是绝对坐标，会表现为「光标在左半边就一直左转、在右半边就一直右转」。
> 只有本地桌面才建议在 F1 面板里关掉该开关，用「点击锁定 + 自由鼠标」操作。

---

## 目录结构

```
CMakeLists.txt
src/
  main.cpp              入口，命令行分发
  app/App.*             窗口、主循环、热重载、demo/稳定性/截图三种模式
  core/Params.h         全部可调数值（参数面板改这里，下一帧生效）
  core/Input.*          键鼠输入（回调锁存，低帧率也不漏按键，含滚轮/数字键切武器）
  core/Audio.*          程序化音效（miniaudio 单声道混音，无设备自动静音）
  gfx/Pipeline.*        固定渲染队列：阴影→Opaque(MRT)→Transparent→描边→FXAA→色阶/暗角
  gfx/RenderTargets.*   MRT 三张图 + 后处理中间图
  gfx/ShadowMap.*       2048 硬边平行光阴影
  gfx/Shader.*          着色器加载（支持 #include）
  gfx/Mesh.*            单位立方体/圆柱/平面
  gfx/Camera.h          第一人称相机
  gfx/Scene.h           渲染对象与场景视图
  game/Room.*           房间几何、碰撞体、射线、出生点
  game/Weapon.*         8 把武器的数值表（T1–T3）与爆发/周期 DPS 推导
  game/Run.*            成长数据：敌人档位、19 节点表、经验曲线、属性/机制卡池
  game/Game.*           6 武器槽（手动+自动开火）/敌人 AI/伤害与暴击结算/经验与三选一/房间状态机/渲染列表
  ui/Ui.*               HUD（准星、生命+护盾、等级经验、6 槽、节点波次、三选一卡面）+ 参数面板
  ui/UiGlyphs.h         由 tools/gen_glyph_ranges.py 生成的字形表
  verify/Verify.cpp     逻辑层验收自检
  verify/Capture.cpp    1080p 固定机位对比图导出
shaders/                toon/flat/transparent/shadow/outline/fxaa/grade
assets/fonts/           UI 中文字体（Noto Sans CJK SC 子集，OFL）
docs/                   建设说明存档、验收报告、武器数值与设计意图（WEAPONS.md）
tools/                  字形生成、运行、打包、描边回归检查脚本
                        （check_outline_regress.py：黑带 / 成片填充 / 全局近黑兜底；
                         前两项阈值由 W0、FXAA 足迹、分块、分辨率推导，全局兜底按分辨率分档 720p 5% / 1080p·1440p 4%）
third_party/            glad / imgui / stb_image_write / miniaudio（已接入程序化音效）
```

## 渲染管线（固定顺序，不可调换）

```
阴影(depth only) → Opaque 写全部 MRT(颜色/视空间法线/线性深度)
→ Transparent 远到近、关深度写、只混颜色不写法线深度
→ 全屏描边(只采样 Opaque 深度+法线) → FXAA → 色阶/暗角 → ImGui 最后上屏
```

- 渲染目标 MSAA 关闭（1x），抗锯齿只用 FXAA。
- 描边（`shaders/outline.frag`）：
  - 深度判据一：邻域重建位置相对「中心像素切平面」的有符号距离 > eps，平面法线直接取 MRT 的视空间法线；4 邻域；`eps = base × (1080/height) × max(1, depth/ref)`，base 默认 0.03 m（分辨率越高像素越小 → 容差越小）。
  - 深度判据二（粗判据）：`|Δdepth| > coarse × (1080/height) × max(1, depth/ref)²`，coarse 默认 0.35 m，只负责捞远处薄几何；按 depth² 缩放是为了不在贴地/贴墙掠射面上误报。
  - 判据三：法线不连续。三者取并集。
  - 面板「描边来源调试」可把每条边按来源着色：红 = 平面项、蓝 = 粗深度项、绿 = 法线项（`regress_outline_debug.png` 即该视图）。
  - 已知边界：粗判据阈值随距离平方增长，远处薄件紧贴平行共面背景时会漏边；判据假设眼高约 1.7 m，改眼高（蹲/趴/载具）需重跑掠射回归。
- 光照：半球环境光（天空色 / 地面色按法线 y 插值，直接进 toon 光照，不加 pass、不加 shadow map）+ 单主平行光 3 阶色阶（过渡 0.03）+ 单阶高光 + 硬边阴影。环境光两色、天花板基色均可在参数面板实时调整（默认值见验收报告 r4 节）。
- 材质：独立 toon shader 与 flat 调试 shader，共享顶点输入布局、相机/材质 UBO 与公共光照函数（`shaders/common.glsl`）。
- 后处理：toon 走 FXAA → 色阶 + 暗角；**flat 只走 FXAA**（跳过描边、色阶、暗角，保持纯色对照）。

细节与实现说明见 [docs/验收报告.md](docs/验收报告.md) 的「渲染管线符合性」一节。

## 已知限制（V0 范围内）

- 透明物体不写法线/深度 MRT，其身后不会产生正确描边（说明中已列为已知瑕疵，V0 不修）。
- 描边粗判据按 depth² 放大，极远处（>25 m）与背景只差几厘米的薄片可能漏边。
- 室内平行光下墙体/地面/天花不参与投影（否则整个室内全黑），只有掩体和敌人投影。
- 音效是程序化合成的占位音（`src/core/Audio.cpp`），不是正式音效资产；无音频设备时自动静音。
- 榴弹为“射线命中点爆炸”，没有实体抛射物/弹道下坠；振动刀没有耐久，只有挥砍冷却。
- 参数面板的伤害/射速/后坐力只作用于步枪；其余 7 把武器的数值在 `core/Params.h` 独立字段中，面板暂无滑条。
- 敌人寻路是“直线追击 + 撞墙后沿墙滑行”，没有导航网格；复杂掩体后可能绕远，靠 24 项自检里的「绕掩体接近玩家」兜底。
- 8 把武器 / 26 张卡 / 19 节点的手感与数值只在逻辑层验证过（`--verify` 24 项）+ 软件渲染下 VNC 实跑，**没有真人手感数据**；通关时长、难度曲线未标定。
- 没有存档、手柄、联机（说明明确不做）。
- 无 MSAA / Bloom / SSAO / 软阴影。
- 本仓库在 Linux + Mesa llvmpipe 软件渲染环境下开发与验证，帧率不代表真机。
