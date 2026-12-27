# CapSurf WPT Tier 1 交接文档 (`PROGRESS.md`)

- **交接时间**：2026-12-28 02:32（`P2937` 结项，`HEAD = 748293cb`，已暂停开发等待新 `agy` 接手）
- **旧版备份**：前序 `PROGRESS.md`（Phase 1922）已无损备份至 `PROGRESS_H3.md`（另有 `PROGRESS_H1.md` / `PROGRESS_H2.md`）
- **权威基线（`test/stats.db`）**：
  - `suite='wpt'`：**`11,697 / 11,801`（`99.12%`）**，`FAIL=0`，`TIMEOUT=0`，`CRASH=0`，`UPSTREAM_BUG=104`
  - `suite='wpt-tier1'`：**`1,398 / 1,933`（`72.3%`）**（`FAIL=524`，`TIMEOUT=10`，`CRASH_0=1`；距离 **`1,400` 仅差 2 条！**）
  - **合计**：**`13,095 / 13,734`（`95.35%`）**
- **Tier 1 分目录进度**：
  - `IndexedDB`: **`442/442 (100.0%)`**（`P2896–P2897` 满绿，领先 Moli `+15`）
  - `accessibility`: **`57/57 (100.0%)`**
  - `preload`: **`27/27 (100.0%)`**
  - `navigation-timing`: **`34/39 (87.2%)`**（剩 5）
  - `navigation-api`: **`336/443 (75.8%)`**（剩 107，本轮冲刺 `293 -> 336`）
  - `trusted-types`: **`156/213 (73.2%)`**（剩 57）
  - `resource-timing`: **`51/77 (66.2%)`**（剩 26）
  - `content-security-policy`: **`150/245 (61.2%)`**（剩 95）
  - `custom-elements`: **`79/161 (49.1%)`**（剩 82）
  - `focus`: **`17/36 (47.2%)`**（剩 19）
  - `service-workers`: **`49/193 (25.4%)`**（剩 144，`fetch-event.https.html` 已从 `7/43` 推进至 **`25/43`**）
- **构建快照 & 跨 AGY**：
  - 最新验证快照：`./temp/wpt_dbg_p2937`（对应 `HEAD = 748293cb`）
  - 已保存待验证补丁：**`temp/p2938_ready.patch`**（含 3 个已过 `--strict-raii` 的正交改动：`fetch_core_impl.cp`、`html_element_impl.cp`、`web_apis_misc_impl.cp`；工作树已还原至干净 `HEAD = 748293cb`）
  - 跨 AGY `task_queue.py unacked --agent capsurf_agy --json`：无待处理新请求（历史 `resolved_notice` 已记录）。

---

## 4.1 当前阻塞与未完成项

1. **已就绪待编译验收（`temp/p2938_ready.patch`，预计立刻突破 `1,400+`）**：
   - `src/js/impl/html_element_impl.cp`（`heScheduleIframeBodyFocusEvent` 判空 `body.onfocus`/`onblur`）：预计翻盘 `focus/activeelement-after-immediately-focusing-{same,different}-site-iframe.html`（**+2 PASS**），保 `same-site-iframe.html` 2/2。
   - `src/js/impl/fetch_core_impl.cp`（`sw_url` 保留 fragment）：预计 `service-workers/service-worker/fetch-event.https.html` **`25/43 -> 26/43`**。
   - `src/js/impl/web_apis_misc_impl.cp`（`navCreateTransition` 独立 `finished` Promise + `navResolve/RejectTransitionFinished`）：服务端重启前刚落盘（已通过 `--strict-raii`），待验证 `transition-realms-and-identity.html` / `navigate-204-205-download-then-same-document.html`。
2. **`service-workers/`（剩 144）高价值未完成项**：
   - **已定位 11 条 `rem 1` 富矿**（`temp/sw_harvest_out.jsonl`）：`fetch-event-respond-with-custom-response.https.html` (10/11)、`controller-with-no-fetch-event-handler.https.html` (4/5，根因在 `wpt_native_runner.cp:12451` 强注 `ACAO: *`)、`claim-not-using-registration.https.html` (1/2，根因在 `web_apis_misc_impl.cp` `_sw_regs` 按 origin 单槽覆盖而非按 scope 索引)、`fetch-error.https.html` (2/3)、`multi-globals/url-parsing.https.html` (2/3)、`performance-timeline.https.html` (1/2)、`clients-matchall-include-uncontrolled.https.html` (1/2)、`ServiceWorkerGlobalScope/postmessage.https.html` (1/2)。
   - `fetch-event.https.html`（25/43）：剩 `EventSource`（`xhr_sse_impl.cp`）、`isReloadNavigation`/`isHistoryNavigation`（11 条，需宿主导航状态联动）、`no-cache` reload、`XHR upload progress`。
3. **`trusted-types/`（剩 57）**：
   - `should-sink-type-mismatch-violation-be-blocked-by-csp-001.html` (0/15) 与 `should-trusted-type-policy-creation-be-blocked-by-csp-001/002/003.html`（仍 `promise did not settle`，即使已初始化 `__capsurf_active_window_stack` 并补了 `__capsurf_configure_iframe_tt_csp` 与 `iframe_win_obj.dispatchEvent`，需在 `send-plain-string-to-trusted-type-sink.html` 运行时打点查卡点）。
   - `default-policy*.html`（4 文件，各缺 1 个异步 SPV 子测，注意不能全局改 `ttDispatchViolation` 为 `queueMicrotask`）。
   - `Element-insertAdjacentHTML.html` / `Element-outerHTML.html` / `block-string-assignment-to-Element-*.html`（4 文件仍报 `Illegal invocation`，`script-enforcement-005.html` 1/4）。
4. **`custom-elements/`（剩 82）**：
   - `CustomElementRegistry-upgrade.html`（2/5，克隆节点 `elementInternals` 为 `undefined` 且仍有 `GlobalABElement`）。
   - `scoped-registry-initialize-upgrades.html`（10/12，`HTMLDocument` / `XHTMLDocument`）。
5. **`navigation-api/`（剩 107）**：
   - `navigate-204-205-download-then-same-document.html`、`transition-realms-and-identity.html`、`activation-replace-cross-origin.html`、`anchor-download*.html`、`back/navigate-cross-document-event-order*.html`、`scroll-behavior/` 最后 2 条。
6. **`navigation-timing/`（剩 5）**：`test-navigation-type-backforward.html` / `test-timing-client-redirect.html`（3/3 子测过但 reftest fail）、`navigation-type-post-backforward.html`、`prefetch-transfer-size-*.html`。
7. **`resource-timing/`（剩 26）**：`cached-image-gets-single-entry.html`（3 次加载产生 7 条记录）、`render-blocking-status-link.html`、`initiator-url/external-script*.html`、`tentative/stylesheet-initiated.html`。

---

## 4.2 已排除的死胡同（避坑记录）

1. **`ttDispatchViolation` 改为 `queueMicrotask` / `setTimeout(0)`**：虽然能过 `default-policy*.html` 4 条，但立刻回归 **23 条 `trusted-types-reporting*.html`**（测试同步检查违规计数）。`P2926` 已 `git checkout` 回退，**严禁再试**。
2. **裸跑多文件 `WPT_FILES_LIST` 不套单文件超时**：`navigation-activation/activation-after-bfcache*.html` 等依赖远程 bfcache 轮询会永久挂死，拖死整批 120s+。必须逐文件套 `timeout 10~15`。
3. **`xargs bash -c` 内使用 `<(echo {})`**：进程替换 fd 在子 shell 边界失效，制造批量假 `TIMEOUT_OR_CRASH`。应落盘临时小文件 `lf` 再读。
4. **`WPT_FILTER` 带前导 `/` 跑 `wpt-tier1`**：部分用例匹配返回 0 文件。统一用**无前导 `/`** 的 `WPT_FILES_LIST=<file>`。
5. **`navMakeResultPair(ctx, realm_g, ex_c, ex_f)` 后再 `JS_FreeValue(ex_c/ex_f)`**：`navMakeResultPair` 已转移所有权，二次释放导致 `traverseTo-repeated.html` `SIGSEGV at 0x8`（`P2936b` 已修）。
6. **把 `WPT_THREADS=16` 全量扫盘的 `FAIL` 行直接导入 `stats.db`**：`frame-ancestors-nested-cross-in-cross-*` 等少量用例并发敏感，**只导入已核验的 `PASS` 行**。
7. **`activation-after-bfcache*.html` 在单 Tab 无头模式下**：依赖 WPT `dispatcher.js` + `runBfcacheTest` 远端执行器轮询，非 `navigation.activation` getter 缺陷，勿浪费时间改 getter。
8. **`navigation-api/navigation-methods/navigate-*.html` 路径误写**：`navigate-file-url.html` / `navigate-intercept-interrupted.html` / `navigate-interrupted*.html` 实际位于 `navigation-api/navigation-methods/return-value/` 下。

---

## 4.3 关键约定与约束

- 已去重固化至 `GEMINI.md`（§10.3）：
  1. `cap build -p wpt_dbg` 最新 release `cpc` 基准（`cpc check` 1.5 万行 `0.14s`、`touch` 重编 `0.41s`、单文件 `1.06–1.62s`、多文件合批 `6.59–11.61s`）。
  2. `WPT_FILES_LIST` 无前导 `/` + 禁 `xargs bash -c` `<(echo)` + `stats_db.py` 入库前 `.lstrip("/")` + 并发扫盘只导 `PASS`。
  3. `ttDispatchViolation` 禁改异步（回归 23 条）。
  4. QuickJS `navMakeResultPair` 等转移所有权函数禁二次 `JS_FreeValue`。
- 其他红线（已在 `GEMINI.md`）：
  - Safe CP `--strict-raii`（`raw_alloc: 0, zig_unmanaged: 0`）。
  - `<= 3` 路严格正交子智能体，用完即 `kill` 禁止复用，禁子智能体跑 `cap build` 或改 `stats.db`/`SESSION.md`。
  - 每轮 `git commit` 排除 `SESSION.md`、`SESSION_H.md`、`PROGRESS_H*.md`、`test/stats.db`、`test/stats.md`、`temp/`、`bin/`，禁 `--amend`。

---

## 4.4 下一步行动（Next Step）

新会话启动后**第一件事**（30 秒内突破 **`1,400 / 1,933`**）：
```bash
git apply temp/p2938_ready.patch
ulimit -s unlimited && /root/.cap/bin/cpc brief --strict-raii -n 8 src/js/impl/fetch_core_impl.cp src/js/impl/html_element_impl.cp src/js/impl/web_apis_misc_impl.cp
bash -lc 'set -e; ulimit -s unlimited; export RUST_MIN_STACK=268435456; /root/.cap/bin/cap build -p wpt_dbg && cp -f bin_wpt_dbg/wpt_native_cli/test/wpt/wpt_native_cli temp/wpt_dbg_p2938'
```
随后逐文件（`timeout 15`）复测这 6 个目标：
- `focus/activeelement-after-immediately-focusing-same-site-iframe.html`
- `focus/activeelement-after-immediately-focusing-different-site-iframe.html`
- `focus/activeelement-after-focusing-same-site-iframe.html`（回归保护，必保 2/2）
- `service-workers/service-worker/fetch-event.https.html`
- `navigation-api/ordering-and-transition/transition-realms-and-identity.html`
- `navigation-api/ordering-and-transition/navigate-204-205-download-then-same-document.html`

验收后导入 `PASS`、`stats_db.py report`、提交 `P2938` 并立刻按 3 路正交继续推进：
1. `service-workers/` 剩余 `rem 1`（`web_apis_misc_impl.cp` `_sw_regs` 按 scope 索引解 `claim-not-using-registration.https.html`、`xhr_sse_impl.cp`、`wpt_native_runner.cp:12451` 审慎评估 `ACAO: *`）。
2. `trusted-types/` 运行时定位 `send-plain-string-to-trusted-type-sink.html` 卡点 + `Element-insertAdjacentHTML`/`outerHTML` 剩余 `Illegal invocation`。
3. `custom-elements/registries/` `CustomElementRegistry-upgrade.html` (`elementInternals`) + `scoped-registry-initialize-upgrades.html` (`HTMLDocument`/`XHTMLDocument`)。

---

## 4.5 经验

1. **先打「1 处根因翻盘多文件」集群，收益远超逐用例磨**：
   - 初始化 `globalThis.__capsurf_active_window_stack = []`（`html_image_iframe_impl.cp`）唤醒全部 iframe 钩子；
   - `fixtureHtml` 快路径补 1 行 `__capsurf_sw_find_controller_for_url(resolvedUrl) > 0` 守卫（`html_image_iframe_impl.cp:7827`），立刻解封 `clients-get.https.html` 3/3、`fetch-event.https.html` 7->25/43 以及 3 条免费 SW PASS；
   - `wtgResetFocusedWindow`（`wtg_cache_popup.cp`）+ `hlSwitchFocusedWindow` `!had_prev`（`history_location_impl.cp`）一举打通 `focus/` 弹窗焦点与 `hasFocus()` 体系；
   - `exportTail` `lexDecls` 改为实时 getter/setter 绑定（`html_image_iframe_impl.cp:5002`）修好了跨 `<script>` `let/const` 共享。
2. **善用「零重编免费收割」**：核心架构修复（如 SW `fixtureHtml` 守卫）落地后，立刻用当前最新二进制对整个目标目录跑一轮 `timeout 10` 免费收割，顺带导出 `rem 1`（仅差 1 个子测试）清单作为下一批精准打击目标。
3. **每轮改完必做核心兄弟回归**：正是靠 `trusted-types-reporting.html` 154 条 PASS 回归检查，秒抓了 `ttDispatchViolation` `queueMicrotask` 的 23 条回归并当轮回退，守住零回归底线。
4. **严格执行 `P2925–P2937` 的高速闭环**：3 路严格正交子智能体同时改码/定位 -> 主智能体合批 `--strict-raii` -> 单次 `cap build -p wpt_dbg`（~4–12s）-> 逐文件定向探针 -> 立即入库+原子提交+推送，单轮稳定净增 `+3~+8 PASS`。

---

## 4.6 其他（省 Token 与高效规范）

- 已合并入 `GEMINI.md`：无前导 `/` `WPT_FILES_LIST`、`xargs` 避坑、`ttDispatchViolation` 禁改异步、QuickJS 所有权转移禁双释放、13M release `cpc` 增量基准。
- 子智能体 prompt 固定只喂：`/data/dev/cp/CP_PITFALLS.md` + 独占文件清单 + 精确失败用例与报错信息 + 只读快照路径，禁止其跑 `cap build` 或改 `stats.db`/文档，极大降低上下文与冲突成本。
- 大型失败目录（如 `service-workers/`）优先输出 `rem 1` 排序表，先清 1-line 胜率最高的目标再啃硬骨头。
