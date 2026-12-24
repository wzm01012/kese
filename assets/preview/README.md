# assets/preview —— 预览素材（暂未启用）

本目录**不参与游戏**：`assets/enemies/` 下的 6 类敌人模型没有任何改动，
这些只是给玩家挑「精英·守卫者」新本体用的候选，选定后才会导入正式资产。

- `candidates/<名字>/model.obj` + `model_texture.png`：候选本体（`tools/import_glb.py` 离线转换）
- `candidates/shots/<名字>.png`：统一机位预览图（`--shot-candidates` 渲染）
- 清单与点评：`docs/精英候选对比_V1.10.19.md`

清理方式：`rm -rf assets/preview`（不影响构建与运行）。
