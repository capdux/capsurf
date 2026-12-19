# CapSurf WPT 收尾交接文档 (`PROGRESS.md`)

- **生成时间**：2026-12-20（Phase 1922 结项，已暂停测试等待新 `agy` 接手）
- **当前权威基线（`test/stats.db`）**：
  - **`[WPT] total=11801 | PASS=11101 (94.1%) | FAIL=700 | TIMEOUT=0 | UPSTREAM_BUG=0 | PENDING=0`**
  - **`Subtests PASS = 1,652,957 | FAIL = 113,656`**
  - **`100%` 目录**：`204 / 358`（`57.0%`）
- **里程碑达成（自 `11,068` 起净增 `+33 PASS`，0 新增回归）**：
  - 突破 **`11,100` / `94.1%`**，`FAIL` 降至 **`700`**（仅差 1 个击穿 `< 700`）
  - **`css/filter-effects/filter-function/filter-function-001..008.html` 达成 8/8（100%）全绿**
  - **`/css/filter-effects/` 正式退出 Top 12 未通过目录**
  - `agy-comm.service`：`active`，`unacked = []`；`SESSION.md` / `SESSION_H.md` 审计通过（`COMM` 590/590 零缺失，4 条漏录用户指令已补录）
- **Top 12 未通过目录（`stats.db` 去重权威值）**：
  1. `[-80]` `40/120` `/editing/run/`
  2. `[-40]` `330/370` `/css/CSS2/tables/`
  3. `[-40]` `1/41` `/wasm/core/multi-memory/`
  4. `[-35]` `235/270` `/css/css-values/`
  5. `[-26]` `73/99` `/css/css-grid/subgrid/`
  6. `[-25]` `0/25` `/wasm/core/memory64/`
  7. `[-22]` `125/147` `/css/css-lists/`
  8. `[-20]` `22/42` `/css/css-grid/alignment/self-baseline/`
  9. `[-17]` `132/149` `/css/css-grid/abspos/`
  10. `[-15]` `123/138` `/css/css-grid/alignment/`
  11. `[-14]` `86/100` `/css/css-position/`
  12. `[-12]` `72/84` `/selection/`

---

## 4.1 当前阻塞与未完成项

1. **`selection/shadow-dom/tentative/Range-isPointInRange.html`（`1/2`，差 1 子测试即击穿 `FAIL < 700`）**：
   - Phase 1922 已在 `src/js/impl/selection_impl.cp` 放行 `qjs_sel_get_range_at` 返回已折叠的跨 shadow range。
   - 剩余唯一失败已定位在 **`src/js/impl/range_impl.cp:1252-1259`**（`qjs_range_compare_point`）：对 Test 1 的 collapsed range + shadow tree 节点抛出了 `WrongDocumentError`（期望返回 `-1`；注意 Test 2 非 collapsed 时仍期望抛 `WrongDocumentError`）。
2. **`css/css-values/urls/resolve-relative-to-stylesheet.html`（`2/3`）**：
   - 唯一失败 `stylesheet-relative-document-variable-image`：预期 `http://web-platform.test:8000/css/css-values/urls/support/images/test.png`（必须按引用 `var()` 的外链 `<link href="support/relative-urls.css">` 解析，而非变量定义所在 `<style>` 文档 URL）。
   - 需运行时打点确认 `qjs_resolveWithCascadeIfNeeded`（`src/js/impl/cssom_cascade_impl.cp:4372-4450`）中 `val_s` 与 `win_opt`（为何跳过 L4417 的 `ccResolveCssUrlsIfNeeded(..., win.sheet_href)`）。
3. **`selection/extend-selection-in-shadow-tree.html` & `selection/anonymous/details-ancestor.html`**：
   - 精确根因均在 **`src/eval/wpt_native_runner.cp`**（`__capsurf_test_driver_action_sequence`）：L2192 `pointerDown` 无 `ptrOrigin` 跳过 `collapse`；L2137-2147 `pointerMove` 无 `origin` 硬设为 `doc.body, childNodes.length`（`4`）。
4. **`css/css-grid/subgrid/auto-track-sizing-001.html`（`diff=38032`）、`002.html`（`diff=7324`）、`grid-gap-007.html`（`diff=17656`）、`abs-pos-001.html`（`diff=28282`）**：
   - Phase 1912–1915 已大幅收窄 `001`（`68171→38032`）与 `002`（`9205→7324`），仍需进一步排查 `td_prepareSubgridProxies` / `td_resolveSubgridTracks`。
5. **`css/css-grid/alignment/self-baseline/grid-self-baseline-002/003/004.html` & `grid-baseline-align/justify-001.html`**：
   - 需通过 `src/layout/moli_adapter.cp` -> `MoliGridItemPlacement` 桥接 `ComputedStyle.alignContentStr()` 的 `baseline` / `last baseline`（`stylo.ComputedValues` 无该方法）。
6. **`css/css-lists/`（`inline-list.html`、`inline-block-list.html`、`list-item-definition.html`、`counters-006.html`）**：
   - `inline list-item` / `inline flow-root list-item` 需在 `src/layout/moli_adapter.cp:ma_mapDisplay` + `src/layout/style_bridge.cp:LayoutDisplay` 保留 `is_list_item` 标记；`list-item-definition.html` 需 `taffy_driver.cp` 为 `display: list-item` 的 `::before`/`::after` 生成独立块与 marker 盒。
7. **`css/CSS2/tables/table-vertical-align-baseline-008/009.xht` & `border-collapse-006.html` & `border-collapse-offset-002.xht`**：
   - `008`/`009` 为 `float: left; font-size: 0` + `establishes_ifc` + `inline-table`；`border-collapse-006`/`offset-002` 需结合不破坏 `border-conflict-element-001a~e` 的方案推进。
8. **待专门 Release 批次处理项**：
   - `editing/run/multitest.html`、`fontname.html?1001-2000` 等超大 JS 套件（Debug 下易超 60–480s）。
   - `wasm/core/multi-memory/`（1/41）与 `memory64/`（0/25）依赖 WAMR 编译选项。
   - `css/css-position/overlay/overlay-transition-*.html` 需原生 `overlay`、`transition-behavior: allow-discrete` 与 `::backdrop` 样式生成。

## 4.2 已排除的死胡同（避坑记录）

- **外边框半宽拆分（Phase 1911A，`taffy_driver.cp`）**：将外侧边框拆半写入 `table_style.border` 并投影后外扩，导致 `border-conflict-element-001d`（`PASS→FAIL 48000`）与 `001e`（`PASS→FAIL 31600`）严重回归，且恶化 `border-collapse-006`/`offset-002`，已回退。
- **`vertical-rl` 正交 `horizontal-tb` 网格项强设 `synth_bl_x = 0.0`（Phase 1919A，`taffy_driver.cp`）**：导致 `grid-self-baseline-003`（`70866→83080`）与 `004`（`9968→36502`）像素差回升，已回退。
- **`counters-005.html` 退出 `::before` 时弹出隐式创建的 `counter-increment`（Phase 1922C）**：经核对 CSS Lists 3 §5.1/§5.2 规范，隐式创建的计数器作用域必须保留给后续兄弟 `.u`，未改动 `cascade.cp`。
- **`resolve-relative-to-stylesheet.html` 按变量定义所在 `<style>` 解析 `url(...)`（Phase 1914A/B）**：得到 `.../urls/images/test.png`（错），规范要求按引用 `var()` 的外链样式表 `.../urls/support/images/test.png` 解析，已回退。
- **Phase 1909 `window_css_rawmap_impl.cp` `rwEvalMediaQueryExpr` + `cssom_cascade_impl.cp` `ccHasFontRelativeUnit`**：未命中 `typed_arithmetic_cycle`（仍 `20px`）且使 `if-media-invalidation` 耗时超 45s，已回退。
- **上游 WPT 自身缺陷（不要硬改引擎）**：`editing/run/{fontname,bold,underline,forecolor,insertparagraph}` 部分切片系 `subset-tests.js` 从 `execCommand` 后截断；`css/css-typed-om/{background,object}-position.html` 缺 `gTestSyntaxExamples['<position>']`；`fetch/http-cache/post-patch.any.html` 缺 `expected_response_text`；`dom/events/Event-dispatch-throwing-multiple-globals.html` 误用 `event.currentTarget`；`css/css-position/position-absolute-in-inline-005/006` 的 RTL 参考页为 3 行非矩形绿色区域。
- **`editing/run/` 的 `delete-to-make-editing-host-empty.html` 走 `test_driver` 键盘事件**，不走 `editing_modelcontext_impl.cp` 的 `execCommand("delete")`。
- **`box_builder.cp` 非 `table-anonymous-objects-*`、`grid-baseline-*`、`filtered-*-is-container`、`position-absolute-dynamic-relayout-005/006` 的根因**，排查相关用例可直接跳过 `box_builder.cp`。

## 4.3 关键约定与约束（已同步固化至 `GEMINI.md`）

- 权威 SQLite 统计库为 **`test/stats.db`**（严禁查空库 `test/wpt/stats.db`）。
- 构建必须使用 `systemd-run --scope --slice=agy.slice -p MemoryMax=16G -p TasksMax=128 --unit=<name> bash -lc 'set -e; ulimit -s 131072; export RUST_MIN_STACK=67108864; bash temp/fast_build.sh'`，结束后 `systemctl stop <name>.scope`。
- 探针二进制统一为 **`./bin_wpt_dbg/wpt_native_cli/test/wpt/wpt_native_cli`**（加 `ulimit -s unlimited && timeout 25-30 env WPT_THREADS=1 WPT_FILES_LIST=...`）。
- 新派发子智能体统一使用 **`Model: "inherit"`**（当前用户已切换为 Helium Medium）。
- 严格保留 `src/js/impl/collections_node_impl.cp`、`src/js/impl/cssom_color_impl.cp`、`test/stats.md`、`test/wpt/stats.db`、`test_bak/`、`temp/` 等既有脏状态不动；`SESSION.md` / `SESSION_H.md` 仅本地留档，严禁推送 GitHub。
- 3 小时定时审计任务（`task-19509`）已在交接前取消，新 `agy` 启动后按需重建。

## 4.4 下一步行动（Next Step）

1. **新 `agy` 启动后立即检查**：`systemctl is-active agy-comm.service`、`python3 /root/.agy/comm/task_queue.py unacked --agent capsurf_agy --json`、`git status -s src/`，并重建 3 小时定时审计 cron。
2. **第一击直接击穿 `FAIL < 700`**（3 路 `Model: "inherit"` 全新子智能体互斥并行）：
   - **A 路（`src/js/impl/range_impl.cp`）**：修复 `qjs_range_compare_point`（L1252-1259）在 collapsed range + shadow tree 节点时返回 `-1`（保留 non-collapsed 抛 `WrongDocumentError`），直接拿下 `selection/shadow-dom/tentative/Range-isPointInRange.html`（`1/2 → 2/2`，**`FAIL = 699`！**）。
   - **B 路（`src/eval/wpt_native_runner.cp`）**：修复 `__capsurf_test_driver_action_sequence` 的 `pointerDown`（L2192）与 `pointerMove`（L2137-2147），收割 `selection/extend-selection-in-shadow-tree.html` 与 `selection/anonymous/details-ancestor.html`。
   - **C 路（`src/layout/moli_adapter.cp` + 配套 `style_bridge.cp` / `taffy_driver.cp`）**：保留 `inline list-item` / `inline flow-root list-item` 语义，或桥接 `ComputedStyle.alignContentStr()` `baseline`/`last baseline` 推进 `css/css-lists/` 与 `css/css-grid/alignment/`。

## 4.5 经验

- **先用 `stats.db` 挑近满贯与同源集群，拒绝盲搜**：本轮靠 `filter-function-001..008`、`css/css-values/` `calc-*`/`lh`/`attr`、`css/CSS2/tables/` `border-collapse`、`css/css-position/` 连续打出 **+33 PASS（0 回归）**。
- **跨层特性按「`cascade.cp` 解析字段 → `painter.cp` / `taffy_driver.cp` 消费」两步接力**，单文件子智能体边界清晰、极少冲突、命中率极高（如 `filter(<image>, drop-shadow)`、`bg_size_*_pct`、`transform_sx/sy`、`border-collapse` `<col>`/`<tr>` 全都 1–2 轮秒通）。
- **每批 `<2s` 回归冒烟闸门价值巨大**：Phase 1911A 与 1919A 都在 1 秒多内捕获兄弟用例回归并秒级单文件回滚，保持 `main` 全程零新增回归。
- **精确给子智能体写清行号、现象与二进制路径**（如 `./bin_wpt_dbg/wpt_native_cli/test/wpt/wpt_native_cli`），避免浪费步数瞎找文件；Helium Medium 子智能体单文件修复普遍 30–60 秒完成并一次通过 `cpc brief`。

## 4.6 其他（Token 极致节省与提效规则，已写入 `GEMINI.md`）

- 每次改 `cascade.cp` / `taffy_driver.cp` / `painter.cp` 前，先记住 Zig 0.17 避坑点（已固化进 `GEMINI.md`）：
  - `@max(@as(f32, 0.0), v_f32)`（先声明 `const v_f32: f32 = @floatCast(v);`）
  - `CssColor.parse(tv)` 单参数
  - `rwDupeZ(alloc, s)` 替代不存在的 `alloc.dupeZ`
  - `alignContentStr()` 在 `ComputedStyle` 上而非 `stylo.ComputedValues`
- `fast_build.sh` 增量重编 1–3 个文件仅需 `30–45s`，尽量合批 2–3 个已过 `cpc brief` 文件一次编译验证。
- Debug 下避开超慢 JS 套件（`editing/run/multitest.html`、`fontname.html?1001-2000`），避免白白耗尽 timeout 与 Token。
- 审计 `SESSION.md` 时用脚本对比 `transcript.jsonl`（`USER_INPUT`）与 `/root/.agy/comm/TASK_QUEUE.jsonl`，秒级查缺补漏、零遗漏留痕。
