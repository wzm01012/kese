# assets/preview —— 预览素材（暂未启用）

本目录**不参与游戏**：`assets/enemies/` 下的 6 类敌人模型没有任何改动，
这些只是给玩家挑「精英·守卫者」新本体用的候选，选定后才会导入正式资产。

- `candidates/<名字>/model.obj` + `model_texture.png`：第一轮候选（`tools/import_glb.py` 离线转换）
- `candidates/shots/<名字>.png`：统一机位预览图（`--shot-candidates` 渲染）
- `candidates2/<名字>/`：第二轮候选（Quaternius GLB 转换 + OGA 50+ Monsters 原始 OBJ）
- `candidates2/shots/<名字>.png`：第二轮预览图（同一入口、同一机位）
- 清单与点评：`docs/精英候选对比_V1.10.19.md`、`docs/精英候选对比_第二轮.md`
- 对比图：`docs/img/v1.10.19_candidates_compare.png`、`docs/img/candidates_compare_round2.png`

清理方式：`rm -rf assets/preview`（不影响构建与运行；游戏内精英与判定都不读这里）。
