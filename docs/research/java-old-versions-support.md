# Java 1.18–1.20.6 支持（B-003，2026-12-31）+ 26.4.1 覆盖（B-004，2027-01-01）

承接 B-002（其他 1.21+ 版本组世界类型适配）。USAGE/requirements 此前明确 “Java 1.20.6 及更早不支持”；
本轮补上 **Java 1.18–1.20.6 全部正式版**，共 4 个群系算法组（追加 id 7..10，保留既有 0..6）：
**范围核对（2027-01-01）**：Mojang manifest 当前 release 共 34 个 ≥1.18（1.18…26.4.1）；11 组全部覆盖。
26.4.1 于 2026-12-17 正式发布，worldgen 数据与 26.4 逐字节相同（仅 `ClearLevelChunkHeightmapsFix` 等修复），
并入现有 id6 组 `26.4–26.4.1`（MC_26_4 / btree264）；未单独跑 26.4.1 真机 oracle。

> **2027-01-01 B-005 更正（后文旧残差数字以本节为准）**：此前“1.20.6 default 全量 70列/24chunk、旧 amplified 8列”大多来自
> 5×5 forceload **外圈/边界 chunk** 的 oracle 口径污染（3×3 邻域未全部就绪），不是 clean 内部残差。按 **3×3 完全邻域 interior
> 144 chunk/版** 重比，真正残差仅：old default 2 列（`1824390,-784961#216`、`1824391,-784959#186`；旧62/模型63）、old amp 1 列
> （`-784239,854357#250`；旧64/模型65）、far default 1 列（`2010,-1993#43`；旧69/模型68）、amp 边缘 `908437,-1128692#121`
> （旧182/模型241）。修复：
> 1) 新增 `src/core/worldgen/java_legacy/`（archive legacy-double density 最小源 + amplified 表/slide，`lgl_` 前缀），旧 era 仅当
>    `|d263 final_density|≤1e-4` 时用 legacy double 判定 solid/air（far y68 archive=+2.15e-8；amp y64=+1.68e-7；y240=+2.44e-8）。
> 2) `spread263.c` source 转换补 vanilla `FlowingFluid.getNewLiquid` 的 below 条件：需 `>=2 source 邻居 && (下方 solid 或
>    同类 source)`；旧实现把“下方 air 的水洞”误升为 source，导致2列多水。local/region 两路都修，26.3 真机同样的2列=62。
>
> **修复后 clean 验证=0**：old1.19.4/1.20.6 default interior144；old1.19.4/1.20.6/1.21.5 amp interior144；old1.21.5 amp401
> (102,656列)；old1.21.5 default 五区1125(288,000列)；1.19.2 真机（重试成功，features-on）strict-clean85=0/21,760
> （clean122差异全为 pointed_dripstone/water feature）；1.18.2 feature-on default16 全0（8无树chunk0差，含叶chunk差仅树）；
> 26.4 amp401=0。**唯一新发现边缘列**：`-853420,-1369461#186`（old1.18.2–1.20.6 与 26.3 真机=25，模型=63；位于 5×5 forceload
> 边缘 chunk；疑邻域生成顺序/carver 边界伪影，未完全定因；不计入 clean 验收）。旧四组 real hit/HPos、旧 RTree 全量 NBT、旧
> Large/Single real oracle 仍未做（沿 B-003 边界）。

| id | 标签 | cubiomes MC | 真实 RTree（cubiomes 表） | 说明 |
|---|---|---|---|---|
| 7 | 1.20–1.20.6 | MC_1_20_6 | btree20 (6-ary, 9112 nodes / 7593 leaves / 139 params) | 与 1.20.x 同树；trail_ruins 有，ancient_city 有，trial_chambers 无 |
| 8 | 1.19.3–1.19.4 | MC_1_19_4 | btree19 (6-ary, 9112 / 7593 / 139) | 无 trail_ruins (1.20+)，无 trial_chambers |
| 9 | 1.19–1.19.2 | MC_1_19_2 | btree192 (10-ary, 8438 / 7593 / 107) | 1.19.x inline worldgen；无 trail_ruins |
| 10 | 1.18–1.18.2 | MC_1_18_2 | btree18 (10-ary, 8421 / 7578 / 114) | 无 ancient_city / trail_ruins / trial_chambers；1.18/1.18.1 按同代结构推断（未单独 oracle） |

**实现（源码）**
- `version_registry.cpp`: 追加 4 个 Java 组（labels 新→旧）；`defaultVersionId(Java)=6 (26.4)` 不变；
  `qml_bridge` 接受 Java id 0..10（11 组）；UI 帮助/About/LowY/精确档提示/翻译更新为 11 组。
- RTree：由 cubiomes 序列化真实表生成 `biome_lookup_{18,192,194,120}.{c,h}`（同 B-002 生成器；order 10/6 通用 walk）；
  `GATE263_TREE_{18,192,194,120}=6..9`；`gate263_set_tree_version` 分派；`biome_tree_export` GPU 导出 6..9；
  GPU `Runtime::trees[10]`/上限 10；`treeForVersionId` 7→120, 8→194, 9→192, 10→18；
  cubiomes adapter 使用 MC_1_20_6 / MC_1_19_4 / MC_1_19_2 / MC_1_18_2（map/biome 预览、estimateFrameY 走既有 cubiomes 路径）。
- **early-risk 版本存在性修复**：此前 trial_chambers 对所有非 26.3 版本触发（旧版本没有 → 假 risk 会从
  `certifiedOnly` 剔除合法旧 hit）；现改为 trial_chambers 仅 id 0..6、trail_ruins 仅 id 0..7、ancient_city 仅
  id 0..9；mineshaft `mc_for_version_id` 增加 7..10（cubiomes 旧分支；`moveBelowSeaLevel(63,−64,rng,10)`
  在 1.18.2/1.19.2 反编译确认）。既存已知 default hit 的旧 4 组 early flags 均 0（修前 trial 可能假触发）。
- 世界类型沿用：LargeBiomes = large climate（数值复核：normalized large vs default **样条数值完全相同**，仅
  坐标名/包装不同；勿被整文件 JSON 差异误导）；SingleSwamp = default 地形 + gate bypass；Amplified 样条与
  slide 在 1.19.4–1.21.5 相同（1.19.4 真机确认），1.18.2/1.19.2 用共享表复现真机（见下）。

**真机 oracle（各版本真实 server，seed −143551518615525778；工件在 `_scratch/runs/20261231-old-java/oracle/`）**
- **1.19.4 / 1.20.6**（有数据包，terrain-only frozen；1.19.4 无 `/tick` 用 gamerules；1.20.6 frozen）：
  - default **16/16 采样 chunk 0 列差**（hash `0x0862f8bfda266577`）；amplified **16/16 0 列差**
    （hash `0x951cc8bd72fc849c`，与 26.3/其他组相同）。
  - 1.19.4 amplified 抽样150 chunk 0 差；1.20.6 amplified 抽样200 chunk 仅 1 列（−7，正是 B-002 legacy
    旧版同一残差列 `515503,1079064#103`）。
  - default 全量：1.20.6 1345 chunk 24 chunk/70 列残差（0.020%；大多数 ±1，少数 cave/fluid 列 −43/−38/−15，
    集中在 5×5 forceload 邻域）；1.19.4 在相同24 chunk上的残差逐列相同（即当前共享引擎的 legacy 地形残差，
    非1.20.6特有）；1.19.4 抽样200 chunk 仅1列(−1)。16 个采样中心 chunk 全为0差。
- **1.18.2**（1.18.x worldgen 为代码内联，无数据包；features 无法关闭 → real world features on）：
  - 16 采样 chunk 中 8 个无 logs/leaves 的 chunk **0 列差**；含树 chunk 的差为特征（oracle 高于模型）。
  - 120 个陆地 chunk（30,720 列）对拍：oracle<模型 仅 **2 列**（1 列 −38 在 `-853420,-1369461` x10,z11，
    同一列在 1.18.2/1.19.4/1.20.6 均出现，属共享引擎 cave/fluid 残差；1 列 −1）；其余 879 列 oracle>模型
    为树/特征增高（hist 峰 6–8，最大29），符合 features-only 方向 → **未观察到“1.18 地形整体结构错位”**。
  - RE 指出 1.18.2 使用 legacy BlendedNoise（xz_scale1.0/y1.0）而非 1.19+ 的 old_blended_noise(0.25/0.125)；
    实测高度图差异为极少数列而非全图偏差，本轮沿用共享引擎（不新增 legacy-double 引擎），记录为已知残差。
- **未做**：旧 4 组 real hut/HPos 真机（terrain-only 高度图已证；default 已知 hit (15008,−54,−2784) 在 4 组
  CPU fast/exhaustive + GPU fast 均命中；early flags 0）；旧 RTree 仅做结构校验+已知 hit 门（未做全量 NBT biome 对照）；
  1.19.2 真机 world 未跑（inline worldgen；RE 判其 terrain/树数据与1.19.4等价，按此假设支持）；1.18/1.18.1
  未单独 oracle；旧版本 Large/Single real 未跑；未 bump/未打包/未发布。
- **测试**：`testB003OldJavaVersions()`（+61 checks）验证4张旧树结构0问题、default/amplified 16-chunk oracle
  hash、旧4组 default 已知 hit（fast/exhaustive+flags0）、amplified HPos 107；`testB002VersionAdaptation` 的
  amplified oracle hash 扩到11组。core **3757 checks PASS**；已知默认 hit 旧4组 GPU fast 均命中。
