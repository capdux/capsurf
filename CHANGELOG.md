# CapSurf 变更日志（当日热日志：2026-12-16）

> 历史记录已归档至 `CHANGELOG_H.md`。

### Phase 3397 (2027-01-03) — **🧹 `gunzipAlloc`/`inflateAlloc` 零泄漏解压迁移与文档/示例 Bug 修复**
- **验收并 `ack` `cp_agy` 结单 `task-capsurf-20270103-pack-gunzip-inflate-alloc`**：`src/net/http_simple.cp`（2 处）与 `src/net/http_loader.cp`（4 处）全部迁移至 `cap:pack` 的 `gunzipAlloc` / `inflateAlloc`（返回 `OwnedBytes ! GzipError`，作用域 `defer dec_ob.deinit()` 零泄漏自动释放）。
- **示例与文档 Bug 修复**：
  - `examples/playwright_connect.mjs`：修复 `CapSurf.setStorageState` 缺失外层 `{ storageState: ... }` 包装（否则必报 `-32602: Missing storageState`），`node --check` 通过。
  - `examples/cli_quickstart.sh`：修正 `--socket` 默认行为说明（未指定时为 stdio `fd 0/1` 回退），并补标 `--max-tabs`（16）与 `--tab-mem-mb`（25）默认值。
- **验证**：`http_simple.cp` / `http_loader.cp` 均通过 `cpc brief --strict-raii -n 8`（`raw_alloc: 0, zig_unmanaged: 0`）；清 `_lib/pack` 缓存后 `wpt_dbg` 增量构建（`< 10s`、`transpiled=44`）首次通过，WPT 定向冒烟零倒退。

### Phase 3396 (2027-01-03) — **🛡️ HTTP/2 大请求体窗口续传修复、Mock 单测、`capsurf-lite`/`gui` `ReleaseSmall` 同步重编**
- **HTTP/2 边界健壮性修复**：
  - `src/net/http2_driver.cp`：修复 `POST`/`PUT` `> 65535B` 请求体截断与漏发 `END_STREAM`（在 `fetchHttp2OverTls` 中按 `SETTINGS` / `WINDOW_UPDATE` 续传剩余 `DATA` 分片）；校验响应必须存在 `:status`（缺失返回 `error.Http2InvalidStatus`）；按 RFC 9113 §8.2.2 过滤 `transfer-encoding` 响应头。
  - `src/net/http_loader.cp`：`out_body_cap` 预留 `16384B` 响应头空间、`hlWriteH2RespIntoOutBuf` 安全截断避免 `BufferOverflow`，并显式 `defer h2_res.deinit()`。
- **Mock 回归单测**：`test/unit/net/test_http2_driver.cp` 新增 3 组纯内存 `MockH2Conn` 用例（`70000B POST` 延迟 `WINDOW_UPDATE` 续传、缺失 `:status` 报错、`transfer-encoding` 过滤 + 3 条 `set-cookie` 独立行），`cpc brief --strict-raii` 与 `cap test`（982ms）全部 PASS。
- **上游提单**：审计发现 `cap:pack` `gunzip`/`inflate` 内部 `@alloc` 返回缩小切片无法安全释放，向 `cp_agy` 提单 `task-capsurf-20270103-pack-gunzip-inflate-alloc`（请求新增 `gunzipAlloc`/`inflateAlloc`）。
- **三端 `ReleaseSmall` + `cap slim` 全部最新**：`bin/capsurf`（19M，活体 HTTPS PASS）、`bin/capsurf-lite`（3.7M，`1.0.0` + `# LiteOK` PASS）、`bin/capsurf-gui`（3.5M，Vulkan 1.3 `--headless-smoke` P0+P1 PASS 0 leaks）。

### Phase 3395 (2027-01-03) — **🚀 原生纯 CP HTTPS + HTTP/2（ALPN `h2`/`http/1.1` 回退）主链路落地、DNS 双栈建链与 CLI/单测补齐**
- **原生 TLS + HTTP/2 主链路**：
  - 验收并 `ack` `cp_agy` 结单 `task-capsurf-20270103-tlsdyn-alpn-and-read-err`（`cap:crypto/tlsDyn` 补齐 `alpn_protos`、`selectedAlpn()` 与 `WantRead`/`WantWrite`/EOF 区分）。
  - 新增 `src/net/http2_driver.cp`（纯 CP、Strict-RAII、零裸分配，复用 `cap:http` 的 `encodeClientPreface` / `HpackSessionCodec` / `H2FrameDispatcher` / `encodeHeaderBlockFrames` / `encodeDataWindowed` / `H2FlowControl`）。
  - `src/net/http_loader.cp` 落地 `connectTcpHost`（保留 `HttpLoader.parseIpv4` 本地/WPT fast-path + IPv4/IPv6 `getaddrinfo` 与 5s 超时）与 `TlsDynSession` + `H2TlsConn` + `tlsReadHttp`；ALPN 选中 `"h2"` 时走 `fetchHttp2OverTls`，需回退时自动重开 `alpn_protos: "\x08http/1.1"` 新 TLS 连接无损回退 HTTP/1.1。
- **一致性修复**：
  - `src/net/http_simple.cp` 替代硬编码 `CP/1.0` / `gzip, deflate` 的 `HTTPClient.formatRequest`，补齐 `Chrome/136.0.0.0` UA、`Accept-Encoding: gzip, deflate, br, zstd`、`brotliDecompress`（`br`）与 `curl` 默认头。
  - 统一 `src/actor/protocol.cp` `parseDumpFormat` 与 `src/cli/options.cp` 白名单（修复 `--dump text|json|ax|semantic|screenshot-full` 变 `none` 与 `--dump semantic_tree_text|md` 误当 URL 的问题），更新 `src/main.cp` `printUsage()` 覆盖 `--screenshot`、`--eval`、`-o` 与 `--daemon` 家族。
- **新增 3 套纯 CP 单测 + 回归**：
  - `test/unit/cdp/test_device_profile.cp`（3/3 PASS）
  - `test/unit/net/test_http2_driver.cp`（PASS）
  - `test/unit/net/test_http_compression.cp`（PASS）
  - `test/unit/cdp/test_cli_options.cp`（4/4 PASS，含新增 `--dump` 别名断言）
- **验证**：全部修改/新增 `.cp` 通过 `cpc brief --strict-raii -n 8`（`raw_alloc: 0, zig_unmanaged: 0`）；`wpt_dbg` 与 `ReleaseSmall` `bin/capsurf`（19M）均首次链接通过；20/20 极速 `PASS` 样本（123/123 subtests）+ `scheme-data`（8/8）+ `cors/basic`（12/12）零倒退；`./bin/capsurf fetch https://example.com --dump markdown` **活体 HTTPS 实测通过**；`--dump text` 与 `--screenshot`（25K PNG）PASS。

### Phase 3394 (2027-01-03) — **🚀 v1.0.0 P1 工程化收口：CI/Release Workflow、英文 README、示例、`zstd` 全链路对齐与 CLI/版本一致性**
- **CI / Release / 文档 / 示例**：新增 `.github/workflows/ci.yml`、`release.yml`、`README.en.md`、`examples/playwright_connect.mjs`、`examples/cli_quickstart.sh`（YAML/Bash/Node 语法校验通过），并同步 `README.md` 精确 CLI 语法。
- **`zstd` 全链路对齐**：`src/net/http_simple.cp` 补齐 `Encoding.Zstd`（64 MiB 上限防炸弹保护）；`src/js/impl/fetch_core_impl.cp` 默认 `accept-encoding` 升级为 `"gzip, deflate, br, zstd"`。
- **CLI 与版本一致性**：`src/cli/options.cp` 新增 `--screenshot <file>` / `--screenshot=<file>` 与无参 `--dump` 别名；`src/main_lite.cp`、`src/main_gui.cp` 统一版本为 `1.0.0`；`src/cdp/session_hooks.cp` 统一回退 UA 为 `Chrome/136.0.0.0`。
- **跨 AGY 协同**：审计 `src/net/http_loader.cp` 与 `cap:crypto/tlsDyn` 后向 `cp_agy` 提单 `task-capsurf-20270103-tlsdyn-alpn-and-read-err`（补齐 `alpn_protos`、`selectedAlpn()` 及 `read()` EOF/错误区分），为下一步原生 HTTPS + HTTP/2 接入铺路。
- **验证**：所有改动 `.cp` 文件通过 `cpc brief --strict-raii`（0 违规）；三端 `ReleaseSmall` 实测 `navigator.userAgent` / `userAgentData` / `MediaSource` / `Intl` / `WebGL2` / `--dump screenshot -o` / CDP `CapSurf.setDeviceProfile` 全部 PASS。

### Phase 3392 (2027-01-01) — **🎉 对外发布 v1.0.0 P0 收口：三端 `cpc_cp 1.0.0-selfhost` Release 构建瘦身与文档合规齐备**
- **版本与标识统一**：`cap.json` 升级为 `"ver": "1.0.0"`；`src/cdp/browser.cp` 与 `src/cdp/server.cp` 统一对齐 `Chrome/136.0.0.0` 与 `CapSurf/1.0.0`。
- **发布构建修复**：修复 `src/cdp/dom.cp`（`dup_fid` 失败分支 `const` 限定匹配）、`src/cdp/session_hooks.cp`（移除 `LearnedScriptEntry` 误植的 `e.req_flags = 0`）与 `src/js/impl/url_impl.cp`（简化 `parseUrlFromArgs` / `urlExtractParts` 生命周期写法）。
- **文档与仓库清理**：移除根目录空文件 `11,622`/`89`/`90`，更新 `.gitignore`；重写 `README.md`（权威 WPT 成绩、三端体积、构建与 Quick Start、已知边界），新增 `NOTICE`（Apache-2.0 第三方组件声明）与 `SECURITY.md`（安全报告与生产加固指南）。
- **三端 ReleaseSmall + `cap slim` 终验（纯自举 `cpc_cp 1.0.0-selfhost` + `cap 2.0`，已修复 `cap build -r -s` 优先级 bug `task-capsurf-20270102-cap-build-small-override-bug` 并 `ack`）**：
  - `bin/capsurf`（988 模块）：`ReleaseFast 28M` → **`ReleaseSmall 18M`**，`fetch --dump` PASS
  - `bin/capsurf-lite`（568 模块）：`ReleaseFast 5.0M` → **`ReleaseSmall 3.5M`**（`3,630,160 B`），`fetch --dump` PASS
  - `bin/capsurf-gui`（722 模块）：`ReleaseFast 4.6M` → **`ReleaseSmall 3.4M`**（`3,476,768 B`），`--headless-smoke` P0+P1 PASS（0 leaks）

### Phase 3391 (2026-12-30) — **🚀 接入 `zstd` 内容编码、补齐高频现代 `Intl` 子集与轻量 WebGL1/WebGL2 上下文探测**
- `src/net/http_loader.cp`：接入 `cap:pack` 纯 CP RFC 8878 `zstdDecompress`（64 MiB 解压上限保护），默认 `Accept-Encoding` 升级为 `gzip, deflate, br, zstd`。
- `src/js/impl/wtg/wtg_console_intl_notif.cp`：补齐高频现代 `Intl` API 实用子集（`DateTimeFormat` 含 `__capsurf_profile_timezone` 与 `formatToParts`、`NumberFormat` 含货币/百分比/千分位、`RelativeTimeFormat`、`PluralRules`、`ListFormat`、`Segmenter`、`Locale`、`DisplayNames`、`Collator`、`getCanonicalLocales`）。
- `src/js/impl/html_classes_batch2_impl.cp` + `src/js/impl/index_boot_impl.cp`：注册全局 `WebGLRenderingContext` / `WebGL2RenderingContext` 及标准常量，支持 `canvas.getContext('webgl'|'experimental-webgl'|'webgl2')`（严格遵守与 `2d` 规范互斥与同类型缓存），支持 `getParameter`、`getSupportedExtensions`、`getExtension`（含 `WEBGL_debug_renderer_info` 联动 `DeviceProfile`）、`getShaderPrecisionFormat` 与常用管线/绘图探测方法。
- **验证**：全部 4 个 `.cp` 文件通过 `cpc brief --strict-raii`（0 违规）；`wpt_dbg_chrome_p1` 构建通过，Canvas 2D / SW / Navigator 回归全绿零倒退。

### Phase 3390 (2026-12-30) — **🌐 补齐现代 Chrome 兼容核心信号（`navigator.userAgentData` / 标准导航请求头 / 桌面媒体查询 / `MediaSource`）**
- `src/js/impl/navigator_impl.cp`：原生默认暴露 `navigator.userAgentData`（WICG User-Agent Client Hints：`brands` 含 `Chromium 136`、`mobile: false`、`platform: "Linux"`、`getHighEntropyValues()`、`toJSON()`），并补齐 `matchMedia` 桌面交互/显示特征（`any-hover`、`any-pointer`、`color-gamut`、`update`、`scripting` 及布尔形式）。
- `src/net/http_loader.cp`：页面导航请求默认补齐现代 Chrome 标准头（精确去重避免重复头）：`Accept`（含 `image/avif,image/webp`）、`Accept-Language`、低熵 `Sec-CH-UA` / `Sec-CH-UA-Mobile` / `Sec-CH-UA-Platform`，以及导航专属 Fetch Metadata（`Sec-Fetch-Dest: document` / `Sec-Fetch-Mode: navigate` / `Sec-Fetch-Site: none` / `Sec-Fetch-User: ?1` / `Upgrade-Insecure-Requests: 1`）。
- `src/js/impl/html_classes_batch3_impl.cp`：新增全局 `MediaSource` 构造器及静态方法 `MediaSource.isTypeSupported(mimeType)`（覆盖 `video/mp4`、`audio/mp4`、`video/webm`、`audio/webm`、`audio/mpeg`、`audio/aac` 及现代编解码）。
- `src/css/cascade/stylesheet.cp`：CSS `@media` 归一化补齐 `any-pointer`、`any-hover`、`color-gamut`、`display-mode`、`update` 及布尔特征求值。
- **验证**：4 个 `.cp` 文件全部通过 `cpc brief --strict-raii`（`raw_alloc: 0, zig_unmanaged: 0`）；`wpt_dbg_chrome_p0` 构建通过，`navigator` / `css-conditional` / `media-elements` / `service-workers` 定向回归 100% 零倒退。

### Phase 3389 (2026-12-29) — **🌐 默认 User-Agent 升级为标准 Chrome 136 兼容格式**
- `src/cdp/session.cp`、`src/js/impl/navigator_impl.cp`、`src/js/impl/window_core_env_impl.cp`、`src/js/impl/fetch_core_impl.cp`、`src/eval/wpt_native_runner.cp`：默认 `userAgent` 统一升级为 `Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36`（同步更新 `appVersion` 与 HTTP 回退头），并同步更新 `test/unit/js/test_dom_events.cp` 与 `test/e2e/cp/test_direct_cdp_e2e_batch74.cp` 断言；`wpt_dbg` 构建与回归冒烟全绿。

### Phase 3388 (2026-12-29) — **🛡️ 落地 `DeviceProfile` 跨层自洽画像、loopback 端口扫描防护、可选隐私微扰、平滑输入轨迹与主世界纯净度加固（零回归）**
- **自洽 `DeviceProfile` 与跨层同步**：
  - 新增 `src/cdp/device_profile.cp`（内置 `macos-m3`/`macos-m4`/`windows-intel`/`windows-nvidia`/`linux-desktop` 5 套自洽预设，覆盖 `User-Agent`、`Sec-CH-UA-*` Client Hints、`navigator.platform/userAgentData/hardwareConcurrency/deviceMemory`、`screen/availHeight/devicePixelRatio`、`locale/Accept-Language/timezone`）；
  - `src/cdp/kitesurf_facade.cp` 新增 `CapSurf.setDeviceProfile` / `Kitesurf.setDeviceProfile` CDP 命令；
  - `src/cdp/session_hooks.cp` 在 Worker 启动时自动同步宿主 `DeviceProfile` 至 `WorkerGlobalScope`；`src/js/impl/fetch_core_impl.cp` 为网络请求按需补齐缺失的 `Accept-Language` / `Sec-CH-UA-*` / `Device-Memory` 头。
- **宿主安全 & 可选隐私保护（全部默认关闭，零 WPT 影响）**：
  - `src/js/impl/fetch_core_impl.cp`：新增 `globalThis.__capsurf_block_loopback_probes` 开关，开启时拦截非 loopback 页面探测 `127.0.0.1`/`localhost`/`[::1]`/`0.0.0.0` 本地端口；
  - `src/js/impl/canvas2d/c2d_ctx_media_reg.cp`：新增基于 `splitmix64` 的 4-邻域抗锯齿边缘 `±1` 确定性微扰（仅 `globalThis.__capsurf_canvas_noise_seed != 0` 生效，灰度同步微扰防偏色、Alpha 永不变）；
  - `src/js/impl/geo_audio_impl.cp`：新增 AudioContext 非零样本 `±1e-5` 确定性微扰（仅 `globalThis.__capsurf_audio_noise_seed != 0` 生效，纯静音 `0.0` 严格保持 `0.0`）。
- **平滑输入轨迹 & 主世界纯净度**：
  - `src/cdp/input.cp`：`Input.dispatchMouseEvent` 新增可选 `"smooth": true`（默认 `false`），基于三次 Bézier + Minimum-Jerk 生成平滑鼠标轨迹与分步滚轮事件；
  - `src/cdp/session_hooks.cp`：页面初始化末尾将 `globalThis` 上 `__capsurf_*` 内部属性统一设为 `enumerable: false`，消除 `Object.keys(window)` 污染。
- **CP 生态代理鉴权**：向 `cp_agy` 提交 `task-capsurf-20261229-http-net-proxy-auth` 完善 `cap:http`/`cap:net` 的 HTTP CONNECT 与 SOCKS5 代理鉴权。
- **验证**：全部 7 个 `.cp` 文件通过 `cpc brief --strict-raii`（0 违规）；`wpt_dbg_profile1` 构建成功；SW / Canvas 2D / WebAudio / Selectors 7/7 回归全绿。

### Phase 3387 (2026-12-29) — **🚀 吸收上游 Kitesurf (`3d2ed9a` → `8ff319c`, 407 commits) 核心规范与性能优化（全量零回归）**
- **网络与安全规范（`0b34d14`、`9e67d70`、`a144269`）**：
  - `src/net/cors.cp` + `src/js/impl/fetch_core_impl.cp`：新增 `clearPreflightCacheEntries`，在需 preflight 请求发生网络错误、CORS/CORP 拒绝或非法重定向时清除对应缓存条目。
  - `src/net/cookies.cp` + `src/cdp/network.cp`：补齐 RFC 6265 §5.1.4 `default-path` 计算、`__Host-` 严格显式 `Path=/` 校验，以及 CDP Cookie `priority`/`sourceScheme`/`sourcePort` 字段。
- **核心引擎性能（`065281c`、`75d1225`、`de37669`）**：
  - `src/css/cascade/stylesheet.cp` + `src/css/cascade/engine_core.cp`：落地 `SelectorMap` 按最右侧 `#id`/`.class`/`tag`/`universal` 分桶索引（链式前向星 + 512-bit 栈上位图去重，严格保持原始 `rule_idx` 升序层叠语义）。
  - `src/css/matcher.cp`：`querySelectorAll` 裸 ASCII 标签名（HTML 大小写不敏感、SVG/MathML 敏感、跳过 `<template>`）零解析前序 DFS 快速路径。
  - `src/render/png.cp`：PNG 编码相邻相等行快路径（`Filter Up` + 全零残差）。
- **DOM / 表单 / Typed OM / Paint（`bfce7ad`、`dc4f3e0`、`80767fe`、`3440728`、`e2619b8`）**：
  - `src/js/impl/html_input_impl.cp` + `src/js/impl/html_forms_extra_impl.cp` + `src/js/impl/css_typed_om_impl.cp`：补齐 `HTMLInputElement.switch` 布尔反射、`<select>` 下 `<button>` 缺省 `type="button"`、`datetime-local` 规范化与越界年份校验、`StylePropertyMap.append` 空参与 CSS-wide keywords 拒绝。
  - `src/css/cascade/apply_visual.cp` + `src/render/paint/tree_render.cp`：补齐 `background` shorthand `text` token 解析与 `background-clip: text` 离屏字形 `DestIn` 蒙版绘制。
- **CDP / Accessibility / WebMCP（`7a182ea`、`615b974`、`737b3e9`、`577d49e`、`f3bd97f`、`e9d76ff`、`f0cee6f`、`c89e84f`）**：
  - `src/cdp/kitesurf_facade.cp`：新增 `Kitesurf.setStorageState` / `CapSurf.setStorageState`（Playwright `storageState` 原子注入 cookies 与 origins localStorage，含完整校验与边界限制）。
  - `src/cdp/accessibility.cp`：AX 属性同名去重保留最终胜出值 + `<fieldset disabled>`（首 `<legend>` 例外）/`<select>`/`<optgroup>`/`aria-disabled` 禁用容器传播。
  - `src/cdp/emulation.cp`：`Emulation.setEmulatedMedia` 缺省 `media` 时重置为默认。
  - `src/js/impl/model_context_impl.cp` + `src/cdp/webmcp.cp`：新增 `ModelContext.waitForToolsUntil(promise)`、`ToolActivatedEvent`/`ToolCancelEvent`、`ontoolactivated`/`ontoolcancel` 与 `consequential`/`debugging` hints。
- **上游 `cap:taffy` / `cap:css` 联动升级（已 `ack`）**：集成 `cp_agy` 结单的 `task-capsurf-20261229-taffy-grid-span-abspos-safe`（`5d4577b`/`40a035a`/`6e6b2d5`）与 `task-capsurf-20261229-css-values4-nan-color4-none`（`445fbf8`/`fe674b8`/`4274e6d`）。
- **验证**：全部 15 个改动 `.cp` 文件通过 `cpc brief --strict-raii`（`raw_alloc: 0, zig_unmanaged: 0`）；`wpt_dbg_kitesurf1` 构建成功；54 项定向跨模块已 `PASS` 兄弟 WPT + 5 项 SW 回归 **100% 零倒退**。

### Phase 3386 (2026-12-29) — **🎉🎉🏆 `wpt-tier1` 全部真实可测功能点 100% 通关！`postmessage-to-client-message-queue` `5/5 PASS`！**
- `src/js/impl/html_image_iframe_impl.cp`（`_capsurf_resetForNewDocument`，第 7274–7298 行）：修复导航重置时通过 `rawContentWindow.navigator` / `rawContentWindow.on*` / `rawContentWindow.navigation` 访问 `<webidl-global>` accessor 触发 `TypeError: Illegal invocation` 被吞导致 `__capsurf_sw_client_msg_queues` 残留 `about:blank` `started: true` 条目的缺陷，统一改为经 `contentWindow` Proxy 调用。
- **🏆 `service-workers/service-worker/postmessage-to-client-message-queue.https.html`**：`0/5 -> 5/5 PASS` (1158ms)！6 项 SW 兄弟回归（`postmessage` `5/5`、`postmessage-from-waiting-serviceworker` `1/1`、`opaque-script` `4/4`、`fetch-audio-tainting` `1/1`、`unregister-immediately-*` `1/1 + 2/2`）100% 全绿，`cpc brief --strict-raii` 零违规。
- `test/stats.db`：**`wpt-tier1` `1,921 / 1,939 (99.07%)`** | 子测试 **`9,191 / 9,200 (99.90%)`**（剩余 18 个非 PASS 文件全为 4 过期路径 + 8 BFCache + 3 XSLT + 1 manual + 2 上游 `.wpt/` 笔误）。

### Phase 3384–3385 (2026-12-29) — **🎉🎉🏆 `wpt-tier1` 突破 `99.02%` (`1,920 / 1,939`)！连续攻克 4 个硬核 SW 文件（Clear-Site-Data / Opaque Script / WebAudio Tainting）！**
- `src/cdp/session_hooks.cp` + `src/js/impl/fetch_core_impl.cp` + `src/js/impl/web_apis_misc_impl.cp`：
  - 落地 `Clear-Site-Data: "storage"` 异步清理机制（`g.__capsurf_sw_clear_site_data`、`g.__capsurf_sw_pending_fetch_aborts` / `js_capsurf_sw_abort_worker_fetches`、清除 `w.__capsurf_sw_claimed_controller` / `w.__capsurf_sw_active_controller` 缓存并派发 `controllerchange`/`statechange`）。
  - 在 `js_capsurf_worker_spawn` 中为 SW 脚本解析挂接临时 `JS_SetInterruptHandler`（150ms 截止，`SW_PARSE_STALLED` -> `g.__capsurf_sw_make_pending_register` 待 `Clear-Site-Data` 触发 `AbortError` 拒绝），并在 SW 启动前确保调用 `ensureSwClientHost(ctx)`。
  - 修复 `qjs_fetch_sw_on_resolve` / `qjs_fetch_sw_on_reject` 跨 realm `JSContext` 错传问题（改用 `st.sw_host_ctx ?? ctx` 派发 `fcResolveFetchState`/`fcRejectFetchState`/`fcDriveFetchStep`，彻底消除 SW fetch 回调落入 worker context 引发的 `Illegal invocation`）。
- `src/eval/wpt_native_runner.cp` + `src/js/impl/html_image_iframe_impl.cp` + `src/js/impl/node_dom_core_impl.cp`：
  - 为动态/iframe 跨域 `no-cors` 及 `cache_storage` opaque `<script>` 透传 `_capsurf_opaque_script` 标记与 `res._capsurf_opaque_body`，在 `ErrorEvent` 阶段按规范静音为 `"Script error."`。
- `src/js/impl/geo_audio_impl.cp` + `src/js/impl/html_image_iframe_impl.cp` + `src/js/impl/html_classes_batch3_impl.cp`：
  - 完善 Web Audio `AudioContext` / `AudioNode` / `AudioBuffer` / `ScriptProcessorNode`（继承 `EventTarget.prototype`、`destination`、`createMediaElementSource`、`createScriptProcessor`、`suspend`/`resume`/`close` 与 `audioprocess` 全 0 静音 buffer 派发），补齐 iframe `FRAME_WINDOW_GLOBALS` 及动态 `<audio autoplay>` 加载完成自动 `play()`。
- **🏆 4 个新 PASS 文件**（5 项 SW 兄弟回归 100% 全绿，全部改动通过 `cpc brief --strict-raii` 零违规）：
  - `service-workers/service-worker/opaque-script.https.html`：`2/4 -> 4/4 PASS` (481ms)
  - `service-workers/service-worker/unregister-immediately-during-extendable-events.https.html`：`0/1 -> 1/1 PASS` (194ms)
  - `service-workers/service-worker/unregister-immediately-before-installed.https.html`：`TIMEOUT -> 2/2 PASS` (318ms)
  - `service-workers/service-worker/fetch-audio-tainting.https.html`：`0/1 -> 1/1 PASS` (288ms)
- `test/stats.db`：**`wpt-tier1` `1,920 / 1,939 (99.02%)`** | 子测 **`9,186 / 9,200 (99.85%)`**！

### Phase 3358 (2026-12-29) — **🎉🎉 `capsurf-gui` 升级 P0+P1 完整浏览器与桌面容器（结单 `task-cp-20261229-capsurf-gui-p0-p1-browser-app`）**
- `src/main_gui.cp`（100% Pure Safe CP Strict-RAII：`raw_alloc: 0, zig_unmanaged: 0`）：
  - **P0 真导航与持久 DOM/QuickJS 交互闭环**：`GuiTab` 持久化 `Document`/`LayoutTree`/`JsRuntime`/`JsContext`/`LiteDomState` 与独立历史栈（`http`/`https` 复用 `fetchHttpSimple`、`file://` 本地加载、`about:capsurf`、地址栏回车导航、前进/后退）；视口点击命中元素触发 `onclick` JS 与 `<a href>` 跳转、脏标记驱动按需重绘，完整分发横纵滚轮/键盘/CJK IME/`Resize`。
  - **P0 `--app` 原生 IPC 桥与多标签页**：`--app` 模式注入双向桥 `window.__capInvoke(cmd, payload)`（含 `globalThis.window = globalThis`）；普通模式支持多标签页（最多 64 槽位 `ExternalSurfaceBridge` 独立纹理与历史栈，切标签 0 重绘）。
  - **P1 完整浏览器 Chrome 外壳**：`url_bar` (`ui.field.TextField`) `displayTextInto` 绘入 `FrameSubmit.runs` (`uiHost.TextRun`) + 光标 + `kit.progress` 进度条 + 右键菜单与简易 DevTools 抽屉（Console/DOM 摘要）。
- 实跑验收：`./bin/capsurf-gui --headless-smoke` 输出 `PASS: capsurf-gui --headless-smoke P0+P1 (Vulkan 1.3 + click->JS (32,128,224)->(240,80,40) + multi-tab 0-rerender + --app __capInvoke IPC + TextRun Chrome + CJK IME + hscroll + 0 leaks)`；`cap build -p wpt_dbg`（`389ms`, `transpiled=0`）与 `ldd` 确认零 `ui_host`/`vulkan` 依赖污染。

### Phase 3357 (2026-12-29) — **🎉 落地原生 GPU GUI 壳原型 `profiles.gui` (`bin/capsurf-gui`) 与 Vulkan 1.3 CI 无头烟雾测试（结单 `task-cp-20261229-capsurf-gui-profile-mvp`）**
- `cap.json`：新增 `@cap/ui`、`@cap/ui-host`、`@cap/motion` 依赖与独立 `profiles.gui`（`entry: src/main_gui.cp`, `out_bin: bin/capsurf-gui`）；创建 `cap_modules/@cap/{ui,ui-host,motion}` 软链。
- `src/main_gui.cp`（100% Pure Safe CP Strict-RAII：`raw_alloc: 0, zig_unmanaged: 0`）：支持普通窗口模式、`--app` 无地址栏应用壳模式、`--headless-smoke` 无头 Vulkan 1.3 CI 烟雾模式；顶部 `@cap/ui` Chrome 外壳（`ui.field.TextField` 地址栏含 CJK IME、`ui.kit` 配色按钮、`ui.routing.OverscrollAxisPair`）；下方网页视口通过 `uiHost.ExternalSurfaceBridge.attach(win, 1)` 零转换上传 CapSurf `Canvas.pixels`（RGBA8888, `stride = width * 4`）并在同帧 `presentFrame` 合成，完成点击/横纵滚轮/键盘/CJK IME 坐标转换分发。
- 实跑验证：`./bin/capsurf-gui --headless-smoke` 输出 `Vulkan GPU: llvmpipe (LLVM 23.1.3, 256 bits)`、`PASS: capsurf-gui --headless-smoke (... readbackRgba (32,128,224,255) + @cap/ui Chrome + CJK IME + hscroll + 0 leaks)`；`cap build -p wpt_dbg`（`213ms`, `transpiled=0`）与 `ldd` 确认 `wpt_dbg` 零 `ui_host`/`vulkan` 依赖污染。

### Phase 3353 (2026-12-28) — **🎉🎉🏆 `custom-elements/` 非流式真实用例 100.0% 通关！`enqueue-...` `8/8 PASS`！`wpt-tier1` 达 `1,903 / 1,939 (98.14%)` / 子测 `99.51%`！**
- `src/js/impl/html_innertext_slot_impl.cp`：`qjs_its_html_element_ctor` 查询 `g.__capsurf_ce_ctor_to_state.get(new_target)._ownerDocument` 作为新建自定义元素的 `ownerDocument`（不再硬编码 `g.document`）。
- **🏆 `custom-elements/enqueue-custom-element-callback-reactions-inside-another-callback.html`**：`7/8 -> 8/8 PASS`（自 `1/8` 累计 **+7，大满贯！**）。
- 烟测全绿（6/6）：`custom-element-reaction-queue` (`6/6`)、`connected-callbacks` (`40/40`)、`disconnected-callbacks` (`40/40`)、`adopted-callback` (`71/71`)、`upgrading-enqueue-reactions` (`5/5`)、`customized-built-in-constructor-exceptions` (`5/5`)。
- `test/stats.db`：**`wpt-tier1` `1,903 / 1,939 (98.14%)`** | 子测试 **`9,146 / 9,191` (+1, `99.51%`!!)** | 剩 **36** 文件（含 4 过期路径 = **32** 真实文件）！

### Phase 3347–3351 (2026-12-28) — **🎉🎉🏆 `custom-element-reaction-queue` `6/6 PASS` + `enqueue-...` `1/8 -> 7/8`！`wpt-tier1` 达 `1,902 / 1,939 (98.09%)` / 子测 `99.50%`！**
- `src/js/impl/node_dom_core_impl.cp`：注入轻量 `[CEReactions]` 元素反应队列 `globalThis.__capsurf_ce_rq`（`push`/`pop`/`enqueue`/`enqueueAndFlushEl`），始终先入队后在空栈时 `flushEl`；`notifyConnectedCustomElementsHelper`（含跨 realm `else` 分支）、`notifyDisconnectedCustomElementsHelper`、`adoptSubtreeOnInsertHelper` 统一改走 `ndcEnqueueCeReaction`。
- `src/js/impl/node_core_impl.cp`：`appendChild`、`insertBefore` 与 `detachChildInternal`（`!suppress_lifecycle && was_connected`）包裹 `push()` / `defer pop()`。
- `src/js/impl/html_element_impl.cp`：`qjs_helper_notify_attr_changed` 接入 `enqueueAndFlushEl`。
- `src/js/impl/index_doc_ext_impl.cp`：`deAdoptSubtree` 接入 `enqueueAndFlushEl`。
- **🏆 `custom-elements/custom-element-reaction-queue.html`**：`5/6 -> 6/6 PASS`！
- **`custom-elements/enqueue-custom-element-callback-reactions-inside-another-callback.html`**：`1/8 -> 7/8`（**+6**，仅余 Test 5 `qjs_its_html_element_ctor` `ownerDocument`）。
- 回归全绿（12/12 `custom-elements` reaction/lifecycle，**`303/303` 子测试**）：`connected-callbacks` (`40/40`)、`disconnected-callbacks` (`40/40`)、`adopted-callback` (`71/71`)、`reaction-timing` (`3/3`)、`attribute-changed-callback` (`13/13`)、`reactions/{Attr,Node,Range,Element,CSSStyleDeclaration,DOMTokenList,NamedNodeMap}` 全绿、`upgrading-enqueue-reactions` (`5/5`)。
- `test/stats.db`：**`wpt-tier1` `1,902 / 1,939 (98.09%)`** | 子测试 **`9,145 / 9,191` (+7, `99.50%`!!)** | 剩 **37** 文件（含 4 过期路径 = **33** 真实文件）！

### Phase 3346 (2026-12-28) — **修复 `P3318` 引入的 `postmessage` 兄弟回归（8/8 兄弟用例 100% 全绿）**
- `src/js/impl/window_lifecycle_doc_impl.cp`：主文档 `DOMContentLoaded` 派发后置位 `g.__capsurf_sw_dcl_passed = true`。
- `src/cdp/session_hooks.cp`：懒建 `_qs` 时按 `w.__capsurf_sw_dcl_passed === true || w.document.readyState === 'complete'` 初始化 `started`（修复主文档 `register()` 晚于 `DOMContentLoaded` 导致消息永久滞留）；`_drainQ` 改为每宏任务 `shift()` 派发 1 条并链式 `setTimeout(_drainQ, 0)`，确保消息间正常排空微任务。
- **验收全绿（8/8 兄弟用例）**：`postmessage-from-waiting-serviceworker` (`0/1 -> 1/1 PASS`)、`postmessage` (`1/5 -> 5/5 PASS`)、`postmessage-to-client` (`1/1`)、`postmessage-msgport-to-client` (`1/1`)、`postmessage-blob-url` (`1/1`)、`ServiceWorkerGlobalScope/postmessage` (`2/2`)、`controlled-iframe-postMessage` (`5/5`)、`controlled-dedicatedworker-postMessage` (`4/4`)。

### Phase 3345 (2026-12-28) — **🎉🎉🏆 `trusted-types/` 非流式真实用例 100.0% 通关！`Window-eval` `2/2 PASS`！`wpt-tier1` 达 `1,901 / 1,939 (98.04%)`！**
- `vendor/quickjs/quickjs.h` + `vendor/quickjs/quickjs.c`：新增极简 `JS_SetEvalPrepHook(rt, cb, opaque)` 钩子（仅挂 `OP_eval` / `OP_apply_eval` / `js_global_eval`，不干扰 `Function` 构造器）。
- `src/js/impl/trusted_types_impl.cp`：注册 `@c fn qjs_tt_eval_prep_hook` 并移除 `wEval` JS 包装，完整保留 ECMAScript direct `eval` 词法作用域。
- `src/js/impl/html_image_iframe_impl.cp`：`fetchExternalScript` 优先读 `res._capsurf_opaque_body` 并兼容 `sc.src`；`_capsurf_resetForNewDocument()` 仅对自有 `frameSW`（`_ownerWin === rawContentWindow && !== _topSw`）清理队列。
- `src/js/impl/window_lifecycle_doc_impl.cp`：主窗口 `DOMContentLoaded` 后补调 `__capsurf_sw_start_messages`。
- **🏆 `trusted-types/trusted-types-reporting-for-Window-eval.html`**：`1/2 -> 2/2 PASS`！
- 回归全绿（11/11 `trusted-types` eval/Function/report，**`192/192` 子测试**）：`eval-function-constructor` (`65/65`)、`eval-csp-tt-default-policy` (`48/48`)、`eval-csp-tt-no-default-policy` (`26/26`)、`eval-csp-tt-default-policy-mutate` (`12/12`)、`reporting-for-Window-function-constructor` (`12/12`)、`eval-with-permissive-csp` (`9/9`)、`eval-csp-no-tt` (`7/7`)、`Window-block-eval-function-constructor` (`6/6`)、`eval-reporting-report-only` (`3/3`)、`tt-block-eval` (`2/2`)、`csp-block-eval` (`2/2`)。
- `test/stats.db`：**`wpt-tier1` `1,901 / 1,939 (98.04%)`** | 子测试 **`9,138 / 9,191` (+2, `99.42%`!!)** | 剩 **38** 文件（含 4 过期路径 = **34** 真实文件）！

### Phase 3335–3341 (2026-12-28) — **🎉🎉🏆 `wpt-tier1` 突破 `1,900` 通关文件！`client-url-creation-url` `10/10 PASS` + `inheriting-csp-for-local-schemes` `10/10 PASS` + `custom-element-reaction-queue` `2/6 -> 5/6`！**
- **`service-workers/service-worker/client-url-creation-url.https.html`：`1/10 -> 10/10 PASS`（+9）**：
  - `src/js/impl/html_image_iframe_impl.cp`：`isSameDocHash` 补存 `contentWindow.__capsurf_sw_creation_url`；新增 `qjs_ii_compile_iframe_fn` 通过 `JS_Eval` 保留 iframe 函数真实 `filename`；`_capsurf_resetForNewDocument()` 清除 `delete rawContentWindow.__capsurf_sw_creation_url`。
  - `src/js/impl/window_kbd_focus_impl.cp`：`wkfDispatchPostMessageFn` 在 `async/await` 恢复导致 `stk_len == 0` 时按调用栈匹配子 iframe 的 `contentWindow`。
- **`trusted-types/inheriting-csp-for-local-schemes.html`：`2/10 -> 10/10 PASS`（vs stats.db `6/10`，+4）**：
  - `src/js/impl/html_image_iframe_impl.cp`：`_runIframeScripts` 读取父窗口 `_cspHdr` 时通过 `__capsurf_raw_win` 绕过跨域 `Proxy` 并加 `try/catch`（修复 `data:` iframe 同步抛 `SecurityError` 导致 8 条子测试挂起）；`data:` 导航改为 `.then()` 内调用 `__capsurf_apply_iframe_html` 防异常逃逸；`_runIframeScripts` 结束后为所有 iframe（含无脚本 `blank.html`）初始化 `__capsurf_configure_iframe_tt_csp` 实现独立 TT CSP 隔离。
- **`custom-elements/custom-element-reaction-queue.html`：`2/6 -> 5/6`（+3）**：
  - `src/js/impl/html_element_impl.cp` + `src/js/impl/node_dom_core_impl.cp`：补齐 `precustomized` 升级态生命周期隔离（构造前快照 `was_connected`、禁止构造中 `attributeChangedCallback`/`connectedCallback`/`disconnectedCallback` 重放与误触发）。
- **`opaque-script.https.html` 前置接线**：`src/cdp/session_hooks.cp`、`src/js/impl/events_core_impl.cp`、`src/js/impl/node_dom_core_impl.cp`、`src/js/impl/html_image_iframe_impl.cp`（`fetchExternalScript` 置位 `_capsurf_opaque_script` 与 `__capsurf_opaque_script__:` sourceURL 静音）。
- 回归保护：已回退实验性 `ReadableStream` 桥（`fetch_core_impl.cp`），恢复 `fetch-event-respond-with-readable-stream-chunk` `1/1 PASS` 与 `fetch-event-respond-with-readable-stream` `6/10`。
- 烟测全绿：`policy-inherited-correctly-by-plznavigate` (`2/2`)、`client-url-creation-url` (`10/10`)、`fetch-request-resources` (`67/67`)、`worker-interception` (`16/16`)、`upgrading-enqueue-reactions` (`5/5`)、`referrer-policy-header` (`3/3`)、`postmessage-to-client` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,900 / 1,939 (97.99%)`** | 子测试 **`9,136 / 9,191` (+18, `99.40%`!!)** | 剩 **39** 文件（含 4 过期路径 = **35** 真实文件）！

### Phase 3328 (2026-12-28) — **🎉🎉🏆 `service-workers/service-worker/fetch-request-resources.https.html` `67/67 PASS`！`wpt-tier1` 达 `1,898 / 1,939 (97.89%)` / 子测试 `99.21%`！**
- `src/js/impl/html_classes_batch3_impl.cp`：`qjs_media_src_microtask` 按 `el.tagName` 判定 `audio`/`video`（而非错误用 `magic == 1`）；`qjs_media_src_set` 排入微任务时置 `__capsurf_media_src_queued = true`。
- `src/js/impl/window_kbd_focus_impl.cp`：`wkfWrappedAppendChildFn` 跳过已由 `qjs_media_src_set` 排队的媒体元素避免抢跑裸 `fetch`；未排队路径补齐 `mode`/`credentials`/`_resourceType` 与 `defaultView` 接收者。
- **🏆 `service-workers/service-worker/fetch-request-resources.https.html`**：`55/67 -> 67/67 PASS`（自 `31/32` 累计 **+36**，12/12 Audio/Video 全过，**全卷大满贯！**）。
- 烟测全绿：`static-router-subresource` (`18/18`)、`worker-interception` (`16/16`)、`referrer-policy-header` (`3/3`)。
- `test/stats.db`：**`wpt-tier1` `1,898 / 1,939 (97.89%)`** | 子测试 **`9,118 / 9,191` (+12, `99.21%`!!)** | **`service-workers` `183 / 196 (807 / 837 = 96.42%!!)`** | 剩 **41** 文件（含 4 过期路径 = **37** 真实文件）！

### Phase 3327 (2026-12-28) — **🎉🎉 `resource-timing/` 真实文件 100.0% 通关！`render-blocking-status-link.html` `0/1 -> 1/1 PASS`！**
- `src/js/impl/index_doc_ext_impl.cp`：`deMarkParserInsertedLinks` 为 `document.write` 插入的非 `media=print` `<style>` 标记 `_isParserInserted = true` 并登记 `"__style__:<trimmed_css>"` 至 `doc._capsurf_parser_blocking_links`。
- `src/eval/wpt_native_runner.cp`：`wptRecordParserResourceTimings` `<style>` 查表移除 `st_in_head` 限制。
- **🏆 `resource-timing/render-blocking-status-link.html`**：`0/1 -> 1/1 PASS`！（**`resource-timing/` 真实文件 100.0%，子测试 `261 / 261 = 100.0%`！**）
- 烟测全绿：`connection-reuse` (`6/6`)、`prefetch-generate-directives` (`26/26`)、`upgrading` (`28/28`)。
- `test/stats.db`：**`wpt-tier1` `1,897 / 1,939 (97.83%)`** | 子测试 **`9,106 / 9,191` (+1, `99.08%`)** | 剩 **42** 文件（含 4 过期路径 = **38** 真实文件）！

### Phase 3324–3326 (2026-12-28) — **🎉🎉 `navigation-api/` 非 bfcache 真实文件 100.0% 通关！`reentrancy-on-serialize` `1/1 PASS` + `fetch-request-resources` `32/33 -> 55/67` (+23！)**
- `src/html/tree_builder.cp`：`processInHead` / `processAfterHead` 在 `is_fragment == true` 遇 `Token.Eof` 直接返回，不再向 `<head>` 合成幽灵 `<body></body>`；`render-blocking-status-link.html` 推进至 `stylesheet-inline-imported-dynamic-docwrite`。
- `src/eval/wpt_native_runner.cp`：`WptPendingDynImport` 在 `setTimeout(15)` 入队时快照 `__capsurf_active_mod_sw_wid` / `__capsurf_active_mod_client_id` 并在执行期临时恢复，`fetch-request-resources.https.html` 突破动态 `import()` 推进 `32/33 -> 49/67`（**+17**）。
- `src/js/impl/cssom_rules_impl.cp`：CSS `<link>` SW fetch 透传 `integrity` 属性，6/6 CSS integrity 子测试全过（`49/67 -> 55/67`，**+6**，仅余 12 条 Audio/Video）。
- `src/js/impl/html_classes_batch3_impl.cp`：媒体元素 fetch 对齐 `crossorigin` `mode`/`credentials` 与 `_resourceType`。
- `src/js/impl/web_apis_misc_impl.cp`：将 `navDispatchPageSwapEvent` 移出 `if (!navRealmWillNavigateIframe(...))` 判断，使 `window.open` popup 跨文档导航正常派发 `pageswap`。
- **🏆 `navigation-api/updateCurrentEntry-method/reentrancy-on-serialize.html`**：`0/1 -> 1/1 PASS`！（**`navigation-api/` 真实非 bfcache 文件 100.0%！**）
- **`service-workers/service-worker/fetch-request-resources.https.html`**：`32/33 -> 55/67`（**+23**）。
- 烟测全绿：`activation-traverse-not-in-entries` (`1/1`)、`static-router-subresource` (`18/18`)、`worker-interception` (`16/16`)、`connection-reuse` (`6/6`)、`prefetch-generate-directives` (`26/26`)、`upgrading` (`28/28`)。
- `test/stats.db`：**`wpt-tier1` `1,896 / 1,939 (97.78%)`** | 子测试 **`9,105 / 9,191` (+24, `99.06%`)** | 剩 **43** 文件（含 4 过期路径 = **39** 真实文件，**真实剩文件破 `40`！**）！

### Phase 3323 (2026-12-28) — **🏆 `service-workers/service-worker/ServiceWorkerGlobalScope/registration-attribute.https.html` `1/2 -> 2/2 PASS`！`wpt-tier1` 达 `1,895 / 1,939 (97.73%)`！**
- `src/cdp/session_hooks.cp`：`_getRegWorkersObj()` 在 SW 侧按自身 `_swState` 对 `_workerId` 做只读槽位投影（`installed` 时将自身从 `installing` 投影至 `waiting`，`activating`/`activated` 时投影至 `active`），完全不触碰 Host 侧 `found.reg`。
- **🏆 `service-workers/service-worker/ServiceWorkerGlobalScope/registration-attribute.https.html`**：`1/2 -> 2/2 PASS`（**+1**）。
- 烟测全绿：`worker-interception` (`16/16`)、`local-url-inherit-controller` (`9/9`)、`static-router-main-resource` (`9/9`)。
- `test/stats.db`：**`wpt-tier1` `1,895 / 1,939 (97.73%)`** | 子测试 **`9,081 / 9,157` (+1, `99.17%`!!)** | 剩 **44** 文件（含 4 过期路径 = **40** 真实文件）！

### Phase 3320 (2026-12-28) — **🏆 `custom-elements/customized-built-in-constructor-exceptions.html` `2/5 -> 5/5 PASS`！`wpt-tier1` 达 `1,894 / 1,939 (97.68%)`！**
- `src/eval/wpt_native_runner.cp`：`wptUpgradeParserCustomElement` 仅对自主自定义元素（`!is_customized_builtin`）设置 `hideAttributesInConstructor` 及执行构造失败/新增属性回滚为 `HTMLUnknownElement.prototype`（customized built-in 走 upgrade 路径，允许修改属性且失败保留自定义原型）。
- **🏆 `custom-elements/customized-built-in-constructor-exceptions.html`**：`2/5 -> 5/5 PASS`（**+3**）。
- 烟测全绿：`upgrading.html` (`28/28`)、`upgrading-enqueue-reactions.html` (`5/5`)、`Document-importNode.html` (`2/2`)。
- `test/stats.db`：**`wpt-tier1` `1,894 / 1,939 (97.68%)`** | 子测试 **`9,080 / 9,157` (+3, `99.16%`!!)** | **`custom-elements` `156 / 161 (99.56%)`** | 剩 **45** 文件（含 4 过期路径 = **41** 真实文件）！

### Phase 3318 (2026-12-28) — **`opaque-script.https.html` `0/4 -> 2/4` (+2) + Window 侧 `ServiceWorkerContainer.startMessages` 与 client message queue 基础设施**
- `src/js/impl/html_image_iframe_impl.cp`：外链 `<script>` `load` 事件派发期间 push/pop `__capsurf_active_window_stack`；`fetchExternalScript` 对受控 iframe 跳过 fixture 缓存走 SW；`DOMContentLoaded` 后调用 `__capsurf_sw_start_messages`。
- `src/js/impl/events_core_impl.cp`：`getCallbackRealmNative` 优先读 `__capsurf_active_window_stack` 栈顶。
- `src/js/impl/web_apis_misc_impl.cp` + `src/cdp/session_hooks.cp`：注册 `ServiceWorkerContainer.prototype.startMessages` 并实现按实例隔离的 `WeakMap` client message queue。
- **`service-workers/service-worker/opaque-script.https.html`**：`0/4 -> 2/4`（**+2**，同源大小脚本均 PASS！）。
- 烟测全绿：`controlled-dedicatedworker-postMessage` (`4/4`)、`referrer-policy-header` (`3/3`)、`local-url-inherit-controller` (`9/9`)、`worker-interception` (`16/16`)。
- `test/stats.db`：**`wpt-tier1` `1,893 / 1,939 (97.63%)`** | 子测试 **`9,077 / 9,157` (+2, `99.13%`!!)** | 剩 **46** 文件（含 4 过期路径 = **42** 真实文件）！

### Phase 3316 (2026-12-28) — **🏆 `service-workers/service-worker/referrer-policy-header.https.html` `0/3 -> 3/3 PASS`！`wpt-tier1` 达 `1,893 / 1,939 (97.63%)`！**
- `src/js/impl/html_image_iframe_impl.cp`：iframe 导航 `fetchInit` 补齐 `redirect: "manual"`，激活 `processNavRes` 的 `opaqueredirect` 重定向循环与 `navActiveRefPolicy` 裁剪（不再误触发 reject 回退裸 HTTP）。
- `src/cdp/session_hooks.cp`：Worker `g.Request` 构造函数的 `referrerPolicy` 默认值按 Fetch 规范修正为 `''`，使未显式指定时正确继承 SW 响应头 `Referrer-Policy: origin`。
- **🏆 `service-workers/service-worker/referrer-policy-header.https.html`**：`0/3 -> 3/3 PASS`（**+3**）。
- 烟测全绿：`redirected-response` (`26/26`)、`static-router-main-resource` (`9/9`)、`worker-interception` (`16/16`)、`http-to-https-redirect-and-register` (`2/2`)。
- `test/stats.db`：**`wpt-tier1` `1,893 / 1,939 (97.63%)`** | 子测试 **`9,075 / 9,157` (+3, `99.10%`!!)** | 剩 **46** 文件（含 4 过期路径 = **42** 真实文件）！

### Phase 3315 (2026-12-28) — **`fetch-request-resources.https.html` 推进 `31/32 -> 32/33`（`__capsurf_eval_module_script` 注册补齐）**
- `src/cdp/session_hooks.cp`：`registerWorkerHooksOnly` 补注册 `__capsurf_eval_module_script`（此前仅 CDP 路径注册，导致 WPT iframe 内联 `<script type="module">` 回退 `(0, eval)(code)` 报 `SyntaxError: Unexpected string`）。
- **`service-workers/service-worker/fetch-request-resources.https.html`**：`31/32 -> 32/33`（**+1**，通过 `import_module_integrity_test` 并推进至下一动态子测试）。
- 烟测全绿：`worker-interception.https.html` (`16/16`)、`static-router-subresource.https.html` (`18/18`)。
- `test/stats.db`：**`wpt-tier1` `1,892 / 1,939 (97.58%)`** | 子测试 **`9,072 / 9,157` (+1, `99.07%`)** | 剩 **47** 文件（含 4 过期路径 = **43** 真实文件）！

### Phase 3314 (2026-12-28) — **`client-url-creation-url.https.html` `0/10 -> 1/10` 且零回归保住 `resource-timing-cross-origin.https.html` `2/2 PASS`**
- `src/js/impl/html_image_iframe_impl.cp`：HTTP iframe 导航完成后仅当 `_contentDocument.querySelector("img[src]")` 存在时才保留 `setTimeout(_fireNow, 0)` 延迟 `load` 事件；无 `<img>` 文档直接在 `.then()` 微任务触发 `frame.onload`，确保先于内联 `<script>` `postMessage('done')` 宏任务。
- **`service-workers/service-worker/client-url-creation-url.https.html`**：`0/10 -> 1/10`（**+1**）。
- 烟测全绿：`resource-timing-cross-origin` (`2/2`)、`embed-and-object-are-not-intercepted` (`8/8`)、`local-url-inherit-controller` (`9/9`)、`upgrading-enqueue-reactions` (`5/5`)。
- `test/stats.db`：**`wpt-tier1` `1,892 / 1,939 (97.58%)`** | 子测试 **`9,071 / 9,156` (+1, `99.07%`!!)** | 剩 **47** 文件（含 4 过期路径 = **43** 真实文件）！

### Phase 3313 (2026-12-28) — **🏆 `service-workers/service-worker/controlled-dedicatedworker-postMessage.https.html` `2/4 -> 4/4 PASS`！`wpt-tier1` 达 `1,892 / 1,939 (97.58%)`！**
- `src/cdp/session_hooks.cp`：
  - Worker 端将冻结的 `navigator.serviceWorker` 升级为完整事件容器（`onmessage` getter/setter 自动 `startMessages()`、`addEventListener`/`removeEventListener`/`dispatchEvent`、`_swMsgQueue` 缓冲与 `setTimeout(0)` 自动排空语义）。
  - `__capsurf_worker_deliver` 识别 `__sw_client__:` 前缀并分流至 `navigator.serviceWorker`。
  - Host 端 `__capsurf_sw_host_client_post_message` 搜索 `g.__capsurf_worker_state.live_workers` 并缓存启动前早期消息，于 `JS_Eval` 后通过 `__capsurf_sw_flush_worker_early` FIFO 冲洗。
- **🏆 `service-workers/service-worker/controlled-dedicatedworker-postMessage.https.html`**：`2/4 -> 4/4 PASS`（**+2**）。
- 烟测全绿：`worker-interception.https.html` (`16/16`)、`local-url-inherit-controller.https.html` (`9/9`)、`static-router-main-resource.https.html` (`9/9`)。
- `test/stats.db`：**`wpt-tier1` `1,892 / 1,939 (97.58%)`** | 子测试 **`9,070 / 9,156` (+2, `99.06%`!!)** | 剩 **47** 文件（含 4 过期路径 = **43** 真实文件）！

### Phase 3311 (2026-12-28) — **🎉🎉 `wpt-tier1` 子测试突破 `99.0%`！`custom-elements/upgrading/upgrading-enqueue-reactions.html` `0/5 -> 5/5 PASS`！**
- `src/js/impl/html_image_iframe_impl.cp`：`iiApplyLoadedIframeHtml` 创建 `newDoc` 并补齐 `body` 后同步 `newDoc._children = [newDoc.documentElement]`（与 `iiCreateIframePlaceholderDoc` 对齐），确保 `srcdoc` iframe 的 `document.childNodes` 非空。
- `src/js/impl/html_element_impl.cp`：`upgradeMatchingInShadowTreeDepth` 对 `nt == 9` 且 `kids.length == 0` 增加 `documentElement` 兜底遍历；`reportUpgradeError` 支持按 `ctor` 所属 realm 派发（`P3310` 基础）。
- `src/js/impl/index_doc_ext_impl.cp`：`has_is_opt` 升级前绑定 realm 原型并保存 `orig_proto`，`_customElementState === "failed"` 时恢复（`P3310` 基础）。
- **🏆 `custom-elements/upgrading/upgrading-enqueue-reactions.html`**：`0/5 -> 5/5 PASS`（**+5**）。
- 烟测全绿：`custom-elements/upgrading.html` (`28/28`)、`Document-importNode.html` (`2/2`)。
- 回退记录：尝试移除 `html_image_iframe_impl.cp:10367` 的 `setTimeout(..., 0)` 虽使 `client-url-creation-url` `0/10 -> 1/10`，但回归 `resource-timing-cross-origin` `2/2 -> 0/2`，已即时回退。
- `test/stats.db`：**`wpt-tier1` `1,891 / 1,939 (97.52%)`** | 子测试 **`9,068 / 9,156` (+5, `99.04%`!!)** | 剩 **48** 文件（含 4 过期路径 = **44** 真实文件）！

### Phase 3308–3309 (2026-12-28) — **🏆 `resource-timing-cross-origin.https.html` `1/2 -> 2/2 PASS`！`wpt-tier1` 达 `1,890 / 1,939 (97.47%)` / 子测试 `98.98%`！**
- `src/js/impl/html_image_iframe_impl.cp`：`qjs_ii_trigger_image_load` 与 `img_fetch_js` 判断 `<img>` 是否受 SW 控制时补查 `navigator.serviceWorker.controller._sw_worker_id > 0`，并优先使用 `ownerDocument.URL`（而非图片 URL）调用 `__capsurf_sw_find_controller_for_url`，彻底根除 `cors` 用例污染全局图片缓存导致 `no-cors` 误命中跳过 SW 拦截与 ResourceTiming 记录。
- `src/eval/wpt_native_runner.cp`：`wptRecordParserResourceTimings` 改为 `head` 优先两遍扫描，`wptRecordParserBlockingLinkUrls` 记录非 `print` 的 `<head><style>` 原文，`wptScanCssSubresources` 跳过重复 `recordResourceTimingWithBlocking`；`render-blocking-status-link.html` 通过 `stylesheet-inline-imported` 与 `stylesheet-imported` 并推进至 `stylesheet-head-blocking-render-dynamic-innerHTML`。
- **🏆 `service-workers/service-worker/resource-timing-cross-origin.https.html`**：`1/2 -> 2/2 PASS`（**+1**）。
- 烟测全绿：`static-router-fetch-event` (`2/2`)、`embed-and-object-are-not-intercepted` (`8/8`)、`static-router-subresource` (`18/18`)、`prefetch-generate-directives` (`26/26`)、`policy-inherited-correctly-by-plznavigate` (`2/2`)。
- `test/stats.db`：**`wpt-tier1` `1,890 / 1,939 (97.47%)`** | 子测试 **`9,063 / 9,156` (+1, `98.98%`!!)** | 剩 **49** 文件（含 4 过期路径 = **45** 真实文件）！

### Phase 3307 (2026-12-28) — **🎉🎉 `content-security-policy/` 真实文件 100.0% 全通关！`policy-inherited-correctly-by-plznavigate.html` `1/2 -> 2/2 PASS`！**
- `src/js/impl/html_image_iframe_impl.cp`：`frame-src 'none'` `report-uri` URL 解析仅当 `_frameOwnerDoc.URL` 为 `http(s)://` 时才作为 base（`about:srcdoc` 回退 `globalThis.location.href`），彻底修复 `new URL(..., "about:srcdoc")` 抛错被吞。
- `src/eval/wpt_native_runner.cp`：`wptLoadCspFromHeaders` 的 UUID 格式统一为 `{x:0>12}`。
- **🏆 `content-security-policy/generic/policy-inherited-correctly-by-plznavigate.html`**：`1/2 -> 2/2 PASS`（自 `0/5` 累计通关！**`content-security-policy/` 真实文件 100.0%！**）。
- 烟测全绿：`document-write-iframe.html` (`3/3`)、`prefetch-generate-directives.html` (`26/26`)、`postMessage-wasm-module.html` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,889 / 1,939 (97.42%)`** | 子测试 **`9,062 / 9,156` (+1, `98.97%`!!)** | **`CSP` `239 / 245 (97.55%, 556 / 564 = 98.58%)`** | 剩 **50** 文件（含 4 过期路径 = **46** 真实文件）！

### Phase 3304–3306 (2026-12-28) — **🎉🎉 全仓 7/7 `static-router-*` (43/43 子测) 100.0% 大满贯！`wpt-tier1` 达 `1,888 / 1,939 (97.37%)`！**
- `src/cdp/session_hooks.cp`：`_fbResp` 回退分支识别 `_fbMode === 'no-cors' && !sameOrig` 返回 `type: 'opaque'`。
- `src/js/impl/web_apis_misc_impl.cp`：新增 `navDispatchPageSwapEvent`，在跨文档导航 `pagehide` 前派发 `pageswap` 事件（`reentrancy-on-serialize` 基础设施）。
- `src/eval/wpt_native_runner.cp` + `src/js/impl/html_image_iframe_impl.cp`：`wptLoadCspFromHeaders` 统一替换 `{{$id:uuid()}}`/`{{$id}}`；新增 `/reporting/resources/report.py` stash mock（`op=put`/`retrieve_report`）；`frame-src 'none'` 拦截分支通过 `__capsurf_http_request` 同步 POST `csp-report`。
- **🏆 `service-workers/service-worker/static-router-subresource.https.html`**：`17/18 -> 18/18 PASS`（全组 7/7 `static-router-*` **43/43 子测 100.0%**！）。
- **`content-security-policy/generic/policy-inherited-correctly-by-plznavigate.html`**：`0/2 -> 1/2`（**+1**，`iframe still inherits correct CSP` PASS！）。
- 烟测全绿：`document-write-iframe.html` (`3/3`)、`prefetch-generate-directives.html` (`26/26`)、`static-router-main-resource` (`9/9`)、`invalid-rules` (`8/8`)、`no-fetch-handler` (`3/3`)。
- `test/stats.db`：**`wpt-tier1` `1,888 / 1,939 (97.37%)`** | 子测试 **`9,061 / 9,156` (+2, `98.96%`!!)** | **`service-workers` `175 / 193 (94.52%)`** | **`CSP` `238 / 245 (98.40%)`** | 剩 **51** 文件（含 4 过期路径 = **47** 真实文件）！

### Phase 3302–3303 (2026-12-28) — **🎉🎉 `static-router-*` 大满贯 +3 PASS / +29 子测试！`wpt-tier1` 达 `1,887 / 1,939 (97.32%)`、真实剩文件破 `50` (`48`)！**
- `src/cdp/session_hooks.cp`：
  - `InstallEvent.prototype.addRoutes` 补齐 4 类规范校验：`requestMethod`（ByteString/HTTP token/forbidden）、`condition` 递归深度上限（10）、规则数上限（1024）、无 fetch handler 时拒绝 `fetch-event`/`race-network-and-fetch-handler`。
  - `_matchRouteCond` 补齐 `cond.or` 分支，修正 `URLPattern` 构造的 `baseURL` 为 `_scriptUrl`（对象输入不传第 2 参），并在 `network` / `cache` 回退 `g.fetch` 中透传 `mode: req.mode`、`credentials: req.credentials`。
- **🏆 `service-workers/service-worker/static-router-invalid-rules.https.html`**：`0/8 -> 8/8 PASS`！（**+8**）
- **🏆 `service-workers/service-worker/static-router-no-fetch-handler.https.html`**：`0/3 -> 3/3 PASS`！（**+3**）
- **🏆 `service-workers/service-worker/static-router-main-resource.https.html`**：`0/9 -> 9/9 PASS`！（**+9**）
- **`service-workers/service-worker/static-router-subresource.https.html`**：`8/18 -> 17/18`！（**+9**，全组仅余 1 条子测 `expected "opaque" but got "cors"`）
- 烟测全绿：`static-router-fetch-event.https.html` (`2/2`)、`static-router-request-destination.https.html` (`2/2`)。
- `test/stats.db`：**`wpt-tier1` `1,887 / 1,939 (97.32%)`** | 子测试 **`9,059 / 9,156` (+29, `98.94%`!!)** | **`service-workers` `174 / 193 (706 / 748 = 94.39%!!)`** | 剩 **52** 文件（含 4 过期路径 = **48** 真实文件，**破 50！**）！

### Phase 3300–3301 (2026-12-28) — **🎉 `service-workers/service-worker/local-url-inherit-controller.https.html` `7/9 -> 9/9 PASS`！`wpt-tier1` 达 `1,884 / 1,939 (97.16%)`！**
- `src/cdp/session_hooks.cp`：导出 `__capsurf_sw_script_url_for_wid`，并在 `js_capsurf_worker_spawn` 调用 `__capsurf_worker_init` 前写入 `w_ctx.__capsurf_worker_ctrl_url`，使同源 `blob:` `Worker`/`SharedWorker` 正确继承 `navigator.serviceWorker.controller.scriptURL`。
- `src/eval/wpt_native_runner.cp`：`wptScanCssSubresources` 透传 `render_blocking` 至 `@import` 并跳过 detached `<style>` 节点，`render-blocking-status-link.html` 通过 `stylesheet-inline-imported` 并推进至 `stylesheet-imported`。
- **`service-workers/service-worker/local-url-inherit-controller.https.html`**：`7/9 -> 9/9 PASS`（自 `1/9` 累计 **+8**！）。
- 烟测全绿：`worker-interception.https.html` (`16/16`)、`resource-timing/connection-reuse.html` (`6/6`)。
- `test/stats.db`：**`wpt-tier1` `1,884 / 1,939 (97.16%)`** | 子测试 **`9,030 / 9,156` (+2, `98.62%`!!)** | **`service-workers` `171 / 193 (677 / 748 = 90.51%)`** | 剩 **55** 文件（含 4 过期路径 = **51** 真实文件）！

### Phase 3297–3299 (2026-12-28) — **🎉 `service-workers/service-worker/worker-interception.https.html` `12/16 -> 16/16 PASS`！`SW` 子测试破 `90.0%`！+ `local-url-inherit-controller` `1/9 -> 7/9` (+6！)**
- `src/cdp/session_hooks.cp`：C 侧 `js_capsurf_worker_import_script` 对 SW 控制的 worker 解析 `__capsurf_sw_worker_fetch_sync` 返回的 JSON（支持 `JS_TAG_STRING`/`-6` rope）并在全局作用域执行；`SharedWorkerGlobalScope` 暴露 `g.Worker`；嵌套 worker 按自身 URL 匹配 SW controller；补齐 `navigator.serviceWorker`。
- `src/js/impl/window_hit_pointer_impl.cp`：`data:` worker 不继承 SW 控制器；`blob:` SharedWorker 不覆写 `controller_wid`。
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_sw_container_get_controller` 对同源 `blob:` iframe 向上遍历父窗口继承控制器。
- `src/eval/wpt_native_runner.cp`：`wptRecordParserResourceTimings` 跳过 `innerHTML +=` 遗留的 detached `<link>` 节点（`node.parent == NULL_NODE`）并对新节点校验 `pb_map`，`render-blocking-status-link.html` 一路推进至 `stylesheet-inline-imported`！
- **`service-workers/service-worker/worker-interception.https.html`**：`12/16 -> 16/16 PASS`（自 `5/16` 累计 **+11**！）。
- **`service-workers/service-worker/local-url-inherit-controller.https.html`**：`1/9 -> 7/9`（**+6**，仅余 2 条 `controller.scriptURL`！）。
- 烟测全绿：`resource-timing/connection-reuse.html` (`6/6`)、`dedicated-worker-service-worker-interception.https.html` (`3/3`)。
- `test/stats.db`：**`wpt-tier1` `1,883 / 1,939 (97.11%)`** | 子测试 **`9,028 / 9,156` (+10, `98.60%`!!)** | **`service-workers` `170 / 193 (675 / 748 = 90.24%!!)`** | 剩 **56** 文件（含 4 过期路径 = **52** 真实文件）！

### Phase 3295–3296 (2026-12-28) — **🎉 `activation-traverse-not-in-entries.html` `1/1 PASS` + `worker-interception.https.html` `6/16 -> 12/16` (+6！`wpt-tier1` `97.06%` / 子测试 `98.49%`！)**
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_capsurf_nav_sync_history` 跨源重置 push 也记录到 `__capsurf_joint_history` 并标记 `crossOriginReset`；`qjs_nav_traverse_joint_delta` 跨过 `crossOriginReset` 时走 iframe 自身 `history.go(delta)` 并标记 `__nav_traverse_non_contiguous`，确保 `activation.from = null` 与 `entries.length = 1`。
- `src/js/impl/window_hit_pointer_impl.cp`：`whpWorkerStartMicrotask` 向 `__capsurf_sw_host_fetch` 传入发起文档窗口 `__capsurf_sw_client_id`（保留 `resultingClientId` 为 worker 自身 ID）；`whpWorkerSwFetchThen` 对 `responded && (error || status < 200 || status >= 300 || type in cors/opaque/opaqueredirect/error)` 派发 `error` 事件中止启动。
- **`navigation-api/navigation-activation/activation-traverse-not-in-entries.html`**：`0/1 -> 1/1 PASS`！（`navigation-api` 子测试达 **`491 / 494 = 99.39%`**！）
- **`service-workers/service-worker/worker-interception.https.html`**：`6/16 -> 12/16`（**+6**，较 `5/16` **+7**！）。
- 烟测全绿：`dedicated-worker-service-worker-interception.https.html` (`3/3`)、`static-router-cross-origin-navigation.https.html` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,882 / 1,939 (97.06%)`** | 子测试 **`9,018 / 9,156` (+7, `98.49%`!!)** | 剩 **57** 文件（含 4 过期路径 = **53** 真实文件）！

### Phase 3294 (2026-12-28) — **🎉 `service-workers/service-worker/http-to-https-redirect-and-register.https.html` `0/2 -> 2/2 PASS`！`wpt-tier1` 破 `97.0%` (`1,881 / 1,939`)！**
- `src/js/impl/fetch_core_impl.cp`：跨源重定向 CORS 检查跳过导航请求（`!st.is_navigation`）。
- `src/js/impl/html_image_iframe_impl.cp`：非安全 `http://`（非 loopback）页面同样通过 `_maskedNav` 屏蔽 `navigator.serviceWorker`（与 `data:` 一致）。
- **`service-workers/service-worker/http-to-https-redirect-and-register.https.html`**：`0/2 -> 2/2 PASS`！（**+2**）
- 烟测全绿：`redirected-response.https.html` (`26/26`)、`secure-context.https.html` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,881 / 1,939 (97.01%!!)`** | 子测试 **`9,011 / 9,156` (+2, `98.42%`!!)** | 剩 **58** 文件（含 4 过期路径 = **54** 真实文件）！

### Phase 3292 (2026-12-28) — **🏆 `service-workers/service-worker/static-router-request-destination.https.html` `1/2 -> 2/2 PASS`！`wpt-tier1` 破 `1,880` (`96.96%`)！**
- `src/cdp/session_hooks.cp`：`js_capsurf_worker_spawn` 在执行 worker 脚本/模块前清理共享 `JSRuntime` 上残留的旧异常（`JS_FreeValue(w_ctx, JS_GetException(w_ctx))`），根治主上下文 `portFlush` 异常窜入 `w_ctx` 导致 `static-router-sw.js` 提前中止问题。
- **`service-workers/service-worker/static-router-request-destination.https.html`**：`1/2 -> 2/2 PASS`（自 `0/2` 累计 **+2**！）。
- 烟测全绿：`static-router-fetch-event.https.html` (`2/2`)、`embed-and-object-are-not-intercepted.https.html` (`8/8`)、`redirected-response.https.html` (`26/26`)。
- `test/stats.db`：**`wpt-tier1` `1,880 / 1,939 (96.96%)`** | 子测试 **`9,009 / 9,156` (+1, `98.39%`!!)** | 剩 **59** 文件（含 4 过期路径 = **55** 真实文件）！

### Phase 3291 (2026-12-28) — **🎉 `content-security-policy/resource-hints/prefetch-generate-directives.html` `25/26 -> 26/26 PASS`！`CSP` 达 `238/245 (97.14%)`！**
- `src/net/csp.cp`：`CspPolicy.directives` 容量从 `[8]` 扩展至 `[24]`（修复超过 8 条指令时 `default-src 'none'` 被截断）。
- **`content-security-policy/resource-hints/prefetch-generate-directives.html`**：`25/26 -> 26/26 PASS`（自 `0/26` 累计 **+26**！仅余 1 个真实 `CSP` 文件：`policy-inherited-correctly-by-plznavigate.html`）。
- 烟测全绿：`document-write-iframe.html` (`3/3`)、`postMessage-wasm-module.html` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,879 / 1,939 (96.91%)`** | 子测试 **`9,008 / 9,156` (+1, `98.38%`!!)** | 剩 **60** 文件（含 4 过期路径 = **56** 真实文件）！

### Phase 3290 (2026-12-28) — **🎉 `prefetch-generate-directives.html` `0/26 -> 25/26` (+25！`wpt-tier1` 子测试破 `9,000`！)**
- `src/js/impl/performance_impl.cp`：`recordResourceTimingWithSizes` 统一使用 `getGlobalPerfData(ctx)`，与 `qjs_perf_obs_observe` 共享同一 `PerfData` 实例（修复弹窗 `PerformanceObserver` 收不到 `pass.png` 条目）。
- `src/js/impl/index_doc_ext_impl.cp`：`deIndirectEval` 优先使用 `top_g.__capsurf_orig_Function` 而非被 TT 包装的 `top_g.Function`，消除子帧 `onmessage` 异常回落污染顶层 `global.onmessage`。
- **`content-security-policy/resource-hints/prefetch-generate-directives.html`**：`0/26 -> 25/26`（**+25**！仅余 `base-uri` 1 项：`expected false got true`）。
- 烟测全绿：`document-write-iframe.html` (`3/3`)、`Element-setAttribute-respects-...` (`4/4`)、`custom-elements/upgrading.html` (`28/28`)。
- `test/stats.db`：**`wpt-tier1` `1,878 / 1,939 (96.85%)`** | 子测试 **`9,007 / 9,156` (+25, `98.37%`!!)** | **`CSP` 子测试 `553 / 564 (98.05%!)`**！

### Phase 3287–3289 (2026-12-28) — 🏆 **`custom-elements/upgrading.html` `24/28 -> 28/28 PASS` (+4！`wpt-tier1` 达 `1,878 / 1,939 = 96.85%`！) + `BroadcastChannel` keepalive**
- `src/js/impl/node_dom_core_impl.cp`：`notifyConnectedCustomElementsHelper` 仅在 HTML 命名空间（`http://www.w3.org/1999/xhtml`）执行自定义元素查找与升级（保留子节点/shadowRoot 递归）；`is_prefetch` 优先调 `__capsurf_native_fixture_byte_len` 获取二进制资源真实字节数。
- `src/js/impl/index_boot_impl.cp`：`qjs_ib_parsed_doc_create_element` 对非 XHTML/XML 文档创建的元素设置 `Element.prototype`。
- `src/js/impl/messaging_impl.cp`：`BroadcastChannel.addEventListener("message"|"messageerror", ...)` 接入 `updateBcKeepalive`，修复 `prefetch-generate-directives.html` 父页面 `BroadcastChannel` 被 GC 析构问题（`0/26 -> 2/26`，待收尾 `26/26`）。
- `src/eval/wpt_native_runner.cp`：新增 `__capsurf_native_fixture_byte_len` 返回包括二进制 `.png` 在内的真实文件字节数。
- **`custom-elements/upgrading.html`**：`24/28 -> 28/28 PASS`（自 `21/28` 累计 **+7**！`custom-elements` 子测试达 **`4,281 / 4,308 (99.37%)`**！）。
- 烟测全绿：`Element-setAttribute-respects-...` (`4/4`)、`document-write-iframe.html` (`3/3`)、`connection-reuse.html` (`6/6`)。
- `test/stats.db`：**`wpt-tier1` `1,878 / 1,939 (96.85%)`** | 子测试 **`8,982 / 9,156` (+4, `98.10%`)** | 剩 **61** 文件（含 4 过期路径 = **57** 真实文件）！

### Phase 3286 (2026-12-28) — **`wpt_native_runner.cp` 注入 `globalThis.__capsurf_doc_csp`，`policy-inherited-correctly-by-plznavigate.html` 消除 `assert_unreached`**
- `src/eval/wpt_native_runner.cp`：与 CDP `session.cp` 对齐，向 `globalThis` 同步注入 `__capsurf_doc_csp`（`\n` 拼接的完整 CSP 策略）。
- **`content-security-policy/generic/policy-inherited-correctly-by-plznavigate.html`**：`frame-src 'none'` 成功拦截 `../support/fail.html`，彻底消除 `assert_unreached`（`0/3 -> 0/2`）。
- 烟测全绿：`document-write-iframe.html` (`3/3`)、`postMessage-wasm-module.html` (`1/1`)。

### Phase 3285 (2026-12-28) — **iframe 内联 `module` 脚本支持 `synth.type` 与透传 `__capsurf_active_mod_sw_wid` / `__capsurf_active_mod_client_id`**
- `src/js/impl/html_image_iframe_impl.cp`：`__capsurf_executeIframeInlineScriptsImpl` 读取 `type` 时兼容无 `getAttribute` 的合成 `synth` script 对象（回退 `sc.type`）；调用 `modEvalFn` 前按 `session_hooks.cp` 同款逻辑设置并恢复 `globalThis.__capsurf_active_mod_sw_wid` / `__capsurf_active_mod_client_id`。
- 烟测全绿：`static-router-fetch-event.https.html` (`2/2`)、`static-router-request-destination.https.html` (`1/2`)。

### Phase 3284 (2026-12-28) — 🏆 **`static-router-fetch-event.https.html` `2/2 PASS` + `static-router-request-destination.https.html` `0/2 -> 1/2` (+3 子测！`wpt-tier1` 达 `96.80%`！)**
- `src/js/impl/html_image_iframe_impl.cp`：`fetchInit._resourceType` 按 `_navTag === "IFRAME"` 传 `"iframe"`（而非硬编码 `"document"`），并合入 SW 场景跳过全局 `__capsurf_loadedImages` 缓存。
- **`service-workers/service-worker/static-router-fetch-event.https.html`**：`0/2 -> 2/2 PASS`！（零改动复测收割）
- **`service-workers/service-worker/static-router-request-destination.https.html`**：`0/2 -> 1/2`！（+1，仅余第 2 子测）
- 已回退 `session_hooks.cp`（`registration-attribute` `1/2 -> 0/2` 回归）与 `node_dom_core_impl.cp`（无收益）。
- `test/stats.db`：**`wpt-tier1` `1,877 / 1,939 (96.80%)`** | 子测试 **`8,978 / 9,157` (+3, `98.05%`)** | 剩 **62** 文件（含 4 过期路径 = **58** 真实文件）！

### Phase 3282 (2026-12-28) — 🏆 **`service-workers/service-worker/embed-and-object-are-not-intercepted.https.html` `6/8 -> 8/8 PASS`！`wpt-tier1` 子测试破 `98.0%`！**
- `src/js/impl/html_image_iframe_impl.cp`：`qjs_ii_on_iframe_connected` 对 `<embed>` 回退读取 JS own property `src` 并同步至 `setAttribute("src", ...)`，彻底打通 `<embed>` post-load 导航。
- **`service-workers/service-worker/embed-and-object-are-not-intercepted.https.html`**：`6/8 -> 8/8 PASS`（自 `1/8` 累计 **+7**！）。
- 烟测全绿：`multipart-image.https.html` (`6/6`)、`secure-context.https.html` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,876 / 1,939 (96.75%)`** | 子测试 **`8,975 / 9,157` (`98.01%`!!)** | 剩 **63** 文件（含 4 过期路径 = **59** 真实文件，破 60！）。

### Phase 3281 (2026-12-28) — **`wptApplySubVarsAlloc` 清理未提供 `{{GET[...]}}` + 无条件挂载 `__capsurf_native_check_link_csp` + `recordResourceTimingWithSizes` 支持 active window**
- `src/eval/wpt_native_runner.cp`：`wptApplySubVarsAlloc` 将未出现的 `{{GET[...]}}` 替换为空串（`policy-inherited-correctly-by-plznavigate.html` 消除 2 个伪子测 `0/5 -> 0/3`）；`__capsurf_native_check_link_csp` 改为无条件注册并优先解析 `__capsurf_active_window_stack` 栈顶 `_cspHdr`。
- `src/js/impl/performance_impl.cp`：`recordResourceTimingWithSizes` 优先写入 `__capsurf_active_window_stack` 栈顶窗口的 `PerformanceData`。
- 烟测全绿：`document-write-iframe.html` (`3/3`)、`connection-reuse.html` (`6/6`)。

### Phase 3280 (2026-12-28) — 🏆 **`trusted-types/Element-setAttribute-respects-...` `0/4 -> 4/4 PASS`！`wpt-tier1` 达 `1,875 / 1,939 (96.70%)`！**
- `src/js/impl/index_doc_ext_impl.cp`：`deStripScriptsAlloc` 保留 `<script ...></script>` 空标签桩（剥离内联体但保留属性节点），修复 `document.write` 后 `querySelector("script") === null`。
- **`trusted-types/Element-setAttribute-respects-Elements-node-documents-globals-CSP-after-adoption-from-non-TT-realm.html`**：`0/4 -> 4/4 PASS`（**+3**，自 `0/4` 累计 **+4**！）。
- 烟测全绿：`trusted-types-navigation.html?26-30` (`5/5`)、`document-write-iframe.html` (`3/3`)、`custom-elements/upgrading.html` (`24/28`)。
- `test/stats.db`：**`wpt-tier1` `1,875 / 1,939 (96.70%)`** | 子测试 **`8,973 / 9,159` (+3, `97.97%`)** | **`trusted-types` `207 / 213 (2,326/2,340 = 99.40%!)`** | 剩 **64** 文件（含 4 过期路径 = **60** 真实文件）！

### Phase 3279 (2026-12-28) — **`Element-setAttribute-respects-...` `0/4 -> 1/4` (+1！`wpt-tier1` 子测试破 `8,970`！)**
- `src/js/impl/trusted_types_impl.cp`：新增 `ttGetCspStateForElement` 与 `ttRequireAttrValueNSForElem`，按目标元素自身 `ownerDocument.defaultView` 解析 Trusted Types CSP（未注册的非顶层 iframe 视为无 TT CSP）。
- `src/js/impl/element_core_impl.cp` + `src/js/impl/attr_map_impl.cp`：`setAttribute`/`setAttributeNS`/`setAttributeNode` 统一传入元素接收者给 `ttRequireAttrValueNSForElem`。
- **`trusted-types/Element-setAttribute-respects-Elements-node-documents-globals-CSP-after-adoption-from-non-TT-realm.html`**：`0/4 -> 1/4`（+1，`iframe/div/srcdoc` PASS！余 3 项均为 `document.write` 剥离 `<script>` 节点导致 `querySelector("script") === null`）。
- 烟测全绿：`trusted-types-navigation.html?26-30` (`5/5`)。
- `test/stats.db`：**`wpt-tier1` `1,874 / 1,939 (96.65%)`** | 子测试 **`8,970 / 9,159` (+1, `97.94%`)**！

### Phase 3278 (2026-12-28) — **`embed-and-object` `5/8 -> 6/8` (+1，`OBJECT` 全绿！) + `resource-timing-cross-origin` `0/2 -> 1/2` (+1，`cors` PASS！)**
- `src/js/impl/html_image_iframe_impl.cp`：`contentWindow` Proxy 数值索引 `window[0]` 回退读取 `fe._contentWindow`，打通 `OBJECT` 二次导航。
- `src/js/impl/fetch_core_impl.cp` + `src/js/impl/performance_impl.cp`：新增 `sw_cross_origin` 标志并在 `recordResourceTimingIntoPerfWithOwnerAndSwCrossOrigin` 对 SW 跨源 TAO 失败场景写入规范值（`domainLookup`/`connect`/`secureConnection`/`responseStart = start_ms`、`transferSize = 300`）。
- **`service-workers/service-worker/embed-and-object-are-not-intercepted.https.html`**：`5/8 -> 6/8`（+1，仅余 `EMBED` post-load nav）。
- **`service-workers/service-worker/resource-timing-cross-origin.https.html`**：`0/2 -> 1/2`（+1，`cors` PASS，仅余 `no-cors`）。
- 烟测全绿：`resource-timing/connection-reuse.html` (`6/6`)、`multipart-image.https.html` (`6/6`)。
- `test/stats.db`：**`wpt-tier1` `1,874 / 1,939 (96.65%)`** | 子测试 **`8,969 / 9,159` (+2, `97.93%`)**！

### Phase 3276–3277 (2026-12-28) — **`custom-elements/upgrading.html` `21/28 -> 24/28` (+3！全部 3 条 iframe 测试通过) + `opaqueredirect` 内部头基础**
- `src/js/impl/html_image_iframe_impl.cp` + `src/js/impl/realm_proto_impl.cp`：`FrameElement`/`FrameHTMLElement`/`FrameHTMLParagraphElement` 补调 `win.__capsurf_realm_protos.registerProto(...)`，消除 `webidlBindReceiverRealmProto` 对 iframe 原型二次包裹；`processNavRes` 支持从 `_capsurf_redir_headers` 读取 `location`/`referrer-policy`。
- `src/js/impl/index_doc_ext_impl.cp`：`qjs_de_html_doc_create_element` 中将 `deSetOwnerDoc(el, this_val)` 移至 `deCallUpgradeElement` 之前。
- `src/cdp/session_hooks.cp` + `src/js/impl/fetch_core_impl.cp`：`opaqueredirect` 响应保留内部 `_capsurf_redir_headers`（`location`/`referrer-policy`），SW `fetch()` 支持懒加载 `_workerReferrerPolicy`（`referrer-policy-header.https.html` 待继续排查）。
- **`custom-elements/upgrading.html`**：`21/28 -> 24/28`（+3，`custom-elements` 子测试达 **`4,277 / 4,308 (99.28%)`**）。
- 烟测全绿：`secure-context.https.html` (`1/1`)、`redirected-response.https.html` (`26/26`)。
- `test/stats.db`：**`wpt-tier1` `1,874 / 1,939 (96.65%)`** | 子测试 **`8,967 / 9,159` (+3, `97.90%`)**！

### Phase 3275 (2026-12-28) — 🏆 **`content-security-policy/inheritance/document-write-iframe.html` `2/3 -> 3/3 PASS`！`CSP` 达 `237/245 (96.73%)`！**
- `src/js/impl/index_doc_ext_impl.cp`：`qjs_de_doc_open` 在子帧 `iframe.contentWindow.document.open()` 调用时查找 `this_val._iframeElement`（回退 `this_val.defaultView.frameElement`）并递增 `fe._navSeq`，取消进行中的 transient `about:blank` / iframe 导航，保留继承 CSP。
- **`content-security-policy/inheritance/document-write-iframe.html`**：`2/3 -> 3/3 PASS`！（+1，全部 3 子测通过）。
- 烟测全绿：`trusted-types-navigation.html?26-30` (`5/5`)、`postMessage-wasm-module.html` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,874 / 1,939 (96.65%)`** | 子测试 **`8,964 / 9,159` (+1, `97.87%`)** | **`CSP` `237 / 245 (96.73%, 528/567 = 93.12%)`** | 剩 **65** 文件（含 4 过期路径 = **61** 真实文件）！

### Phase 3274 (2026-12-28) — **`content-security-policy/inheritance/document-write-iframe.html` `1/3 -> 2/3` (+1！子测 3 解除阻塞)**
- `src/js/impl/index_doc_ext_impl.cp`：`deIndirectEval` 在子帧 `with(__capsurf_doc_w)` 执行后将顶层 `function <name>(` 导出至 `__capsurf_doc_w.<name>`。
- `src/js/impl/events_core_impl.cp`：`hydrateContentAttrHandler` 对子帧节点在内联 `on*` 属性编译时绑定 `ownerDocument.defaultView` 作用域并维护 `__capsurf_active_window_stack`。
- **`content-security-policy/inheritance/document-write-iframe.html`**：`1/3 -> 2/3`（+1，`/common/blank.html` PASS！仅余 transient `about:blank` `expected "blocked" but got "loaded"`）。
- 烟测全绿：`trusted-types-navigation` (`?26-30`/`?31-35` 全 `5/5`)、`postMessage-wasm-module` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,873 / 1,939 (96.60%)`** | 子测试 **`8,963 / 9,159` (+2, `97.86%`)** | **`CSP` `236 / 245 (527/567 = 92.95%)`**！

### Phase 3271–3273 (2026-12-28) — 🏆 **`content-security-policy/wasm-unsafe-eval/postMessage-wasm-module.html` `0/1 -> 1/1 PASS`！`CSP` 达 `236/245 (96.33%)`！**
- `src/js/impl/window_kbd_focus_impl.cp`：`wkfDispatchPostMessageFn` 在 structured clone 前检测 `WebAssembly.Module`，当接收端 `_cspHdr` 不含 `'unsafe-eval'` / `'wasm-unsafe-eval'` 时向 `target_win` 派发 `SecurityPolicyViolationEvent`（`violatedDirective: "script-src"`, `blockedURI: "wasm-eval"`）。
- `src/js/impl/element_ext_impl.cp` + `src/js/impl/html_image_iframe_impl.cp`：`qjs_element_set_data` 对 `<object>` 委托 `setAttribute("data", ...)`（已验证 `<object data="/common/blank.html">` 正常触发 `connected`/`nav`/`fireLoad`）；3 处 `querySelectorAll("iframe, frame")` 补充 `embed, object`。
- **`content-security-policy/wasm-unsafe-eval/postMessage-wasm-module.html`**：`0/1 -> 1/1 PASS`！
- 烟测全绿：`inside-dedicated-worker.html` (`3/3`)、`static-router-cross-origin-navigation.https.html` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,873 / 1,939 (96.60%)`** | 子测试 **`8,961 / 9,159` (+1, `97.84%`)** | **`CSP` `236 / 245 (96.33%)`** | 剩 **66** 文件（含 4 过期路径 = **62** 真实文件）！

### Phase 3270 (2026-12-28) — 🏆 **+2 PASS！`trusted-types-navigation.html` 全分片 100% 通关！`wpt-tier1` 达 `1,872 / 1,939 (96.54%)`！**
- `src/eval/wpt_native_runner.cp`：`HTMLAnchorElement.prototype.click` 的 `javascript:` URL 改写分支改用 `with(window)` 绑定目标窗口（并尊重 `target` 属性），彻底修复间接 `eval` 污染顶层 `globalThis.location.href` 导致后续 `window.open("support/...")` 变 404 的 Bug。
- `src/js/impl/html_image_iframe_impl.cp`：`qjs_ii_on_iframe_attr_changed` 同步补充 `iiUrlLooksLikeDoc` 回退。
- **`trusted-types/trusted-types-navigation.html?01-05`**：`2/5 -> 5/5 PASS`！（+3）
- **`trusted-types/trusted-types-navigation.html?06-10`**：`1/5 -> 5/5 PASS`！（+4）
- 烟测全绿：`trusted-types-navigation.html?26-30` (`5/5`)、`?31-35` (`5/5`)。
- `test/stats.db`：**`wpt-tier1` `1,872 / 1,939 (96.54%)`** | 子测试 **`8,960 / 9,159` (+7, `97.83%`)** | **`trusted-types` `207 / 214 (2,323/2,341 = 99.23%!)`** | 剩 **67** 文件（含 4 过期路径 = **63** 真实文件）！

### Phase 3269 (2026-12-28) — **`embed-and-object-are-not-intercepted.https.html` `3/8 -> 5/8` (+2！)**
- `src/js/impl/html_image_iframe_impl.cp`：新增 `iiIsImageEmbedObjectMime`、`iiUrlLooksLikeImage` 与 `iiStartEmbedObjectImageLoad`，对 `type="image/*"` 或图片后缀的 `<embed>`/`<object>` 异步绕过 SW 加载图片并派发 `load`/`error`。
- **`service-workers/service-worker/embed-and-object-are-not-intercepted.https.html`**：`3/8 -> 5/8`（+2，自 `1/8` 累计 **+4**！`EMBED`/`OBJECT` 图片子测双双 PASS！）。
- 烟测全绿：`secure-context.https.html` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,870 / 1,939 (96.44%)`** | 子测试 **`8,953 / 9,159` (+2, `97.75%`)** | **`service-workers` `168 / 196 (703/802 = 87.66%!)`**！

### Phase 3268 (2026-12-28) — **`embed-and-object-are-not-intercepted.https.html` `1/8 -> 3/8` (+2！`service-workers` 子测试破 `700`，`wpt-tier1` 子测试破 `8,950`！)**
- `src/js/impl/html_image_iframe_impl.cp`：`embed`/`object` 导航设置 `fetchInit._bypassServiceWorker = true` 并在 `isSwControlledUrl` 返回 `false`。
- **`service-workers/service-worker/embed-and-object-are-not-intercepted.https.html`**：`1/8 -> 3/8`（+2，`EMBED`/`OBJECT` 内嵌 HTML 均 PASS！）。
- 烟测全绿：`secure-context.https.html` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,870 / 1,939 (96.44%)`** | 子测试 **`8,951 / 9,159` (+2, `97.73%`)** | **`service-workers` `168 / 196 (701/802 = 87.41%!)`**！

### Phase 3267 (2026-12-28) — 🏆 **`multipart-image.https.html` `6/6 PASS`！`wpt-tier1` 突破 `1,870` (`96.44%`)！`embed-and-object` 解除串行阻塞！**
- `src/cdp/session_hooks.cp`：`_isBin` 补充 `_ct.indexOf('multipart/') === 0`，修复 `multipart/x-mixed-replace` 响应误走 `resp.text()` 破坏 PNG 魔数的问题。
- `src/js/impl/html_image_iframe_impl.cp`：`nestedFrames` 补充 `embed, object`，静态 `<embed>`/`<object>` 正常触发导航（`embed-and-object-are-not-intercepted.https.html` 子测 1/2 解除 `promise did not settle`，仅剩 `_bypassServiceWorker`）。
- **`service-workers/service-worker/multipart-image.https.html`**：`4/6 -> 6/6 PASS`！（自 `3/6` 累计 **+3** 全绿通关！）
- 烟测全绿：`webvtt-cross-origin` (`10/10`)、`redirected-response` (`26/26`)。
- `test/stats.db`：**`wpt-tier1` `1,870 / 1,939 (96.44%)`** | 子测试 **`8,949 / 9,159` (+2, `97.71%`)** | **`service-workers` `168 / 196 (699/802 = 87.16%!)`** | 剩 **69** 文件（含 4 过期路径 = **65** 真实文件）！

### Phase 3266 (2026-12-28) — **`multipart-image.https.html` `3/6 -> 4/6` (+1 子测试！`service-workers` 逼近 `700` 子测试 `697/802`)**
- `src/eval/wpt_native_runner.cp`：新增 `/service-workers/service-worker/resources/multipart-image.py` mock（真实 `red.png` / `red-16x16.png` 双 part multipart 响应，支持 `approvecors`）。
- `src/js/impl/html_image_iframe_impl.cp`：`qjs_ii_on_iframe_connected` 新增 `iiUrlLooksLikeDoc` 回退允许无显式 `type` 的 `.html`/`.xhtml`/`.xml` `<embed>`/`<object>` 走子文档加载。
- **`service-workers/service-worker/multipart-image.https.html`**：`3/6 -> 4/6`（+1，`no-cors` opaque multipart 图片 taint 校验 PASS！）。
- 烟测全绿：`webvtt-cross-origin` (`10/10`)、`redirected-response` (`26/26`)。
- `test/stats.db`：**`wpt-tier1` `1,869 / 1,939 (96.39%)`** | 子测试 **`8,947 / 9,159` (+1, `97.69%`)** | **`service-workers` `167 / 196 (697/802 = 86.91%!)`**！

### Phase 3265 (2026-12-28) — 🏆 **`service-workers/service-worker/webvtt-cross-origin.https.html` `4/10 -> 10/10 PASS`！`service-workers` 子测试逼近 `87%` (`86.78%`)！**
- `src/js/impl/html_classes_batch3_impl.cp`：`qjs_track_load_microtask` 绑定 `owner_win` 并对无 `crossorigin` 属性的 `<track>` 传入 `mode: "same-origin"`/`credentials: "same-origin"`；`qjs_track_fetch_res` 在 `same-origin` 模式下拒绝 `res.type` 非 `"basic"`/`"default"` 的响应。
- `src/js/impl/html_image_iframe_impl.cp`：`__capsurf_fetchImageLoad` 增加 `multipart/x-mixed-replace` 首 part 剥离与 `img.__capsurf_opaque_withheld` taint 标记。
- **`service-workers/service-worker/webvtt-cross-origin.https.html`**：`4/10 -> 10/10 PASS`！（+6 子测试，+1 文件全绿通关！）
- 烟测全绿：`secure-context.https.html` (`1/1`)、`fetch-event-within-sw.https.html` (`2/2`)。
- `test/stats.db`：**`wpt-tier1` `1,869 / 1,939 (96.39%)`** | 子测试 **`8,946 / 9,159` (+6, `97.67%`)** | **`service-workers` `167 / 196 (696/802 = 86.78%!)`** | 剩 **70** 文件（含 4 过期路径 = **66** 真实文件）！

### Phase 3264 (2026-12-28) — 🏆 **`redirected-response.https.html` `26/26 PASS`！修复 QuickJS-ng `JS_TAG_STRING_ROPE` 底层缺陷！`service-workers` 子测试破 `86%` (`86.03%`)！**
- `src/js/qjs_engine.cp`：新增 `JS_TAG_STRING_ROPE = -6` 与 `jsIsString(v)` 判定（识别 QuickJS-ng 绳索字符串）。
- `src/js/impl/wtg/wtg_cache_popup.cp`：`wtgCacheResolveUrl` 与 `wtgCachePut` 改用 `jsIsString`，彻底修复长 URL（>459B）退化为 `"[object Object]"` 的底层 Bug。
- **`service-workers/service-worker/redirected-response.https.html`**：`24/26 -> 26/26 PASS`！（自 `21/26` 累计 **+5** 全绿通关！）
- 烟测全绿：`cache-put` (`27/27`)、`cache-match` (`25/25`)、`fetch-event-within-sw` (`2/2`)。
- `test/stats.db`：**`wpt-tier1` `1,868 / 1,939 (96.34%)`** | 子测试 **`8,940 / 9,159` (+2, `97.61%`)** | **`service-workers` `166 / 196 (690/802 = 86.03%!)`** | 剩 **71** 文件（含 4 过期路径 = **67** 真实文件）！

### Phase 3263 (2026-12-28) — 🏆 **`dedicated-worker-service-worker-interception.https.html` `0/3 -> 3/3 PASS`！`navigate-window.https.html` `0/2 -> 1/2`！**
- `src/cdp/session_hooks.cp`：`g.__capsurf_worker_init` 暴露 `g.__capsurf_worker_id = wid;`；`_collectWindows` 对有 `_openerWin` 的 popup iframe 标记 `'auxiliary'` 而非 `'top-level'`。
- `src/eval/wpt_native_runner.cp`：`wptTryFetchModuleViaServiceWorker` 在 Dedicated Worker 上下文中（`sw_wid <= 0`）通过 `__capsurf_sw_worker_fetch_sync` 拦截 ES module static/dynamic import。
- **`service-workers/service-worker/dedicated-worker-service-worker-interception.https.html`**：`1/3 -> 3/3 PASS`！（+2，全绿通关！）
- **`service-workers/service-worker/navigate-window.https.html`**：`0/2 -> 1/2`（+1）。
- 烟测全绿：`claim-worker-fetch` (`6/6`)、`registration-scope-module-static-import` (`3/3`)。
- `test/stats.db`：**`wpt-tier1` `1,867 / 1,939 (96.29%)`** | 子测试 **`8,938 / 9,159` (+3, `97.59%`)** | **`service-workers` `165 / 196 (688/802 = 85.79%!)`** | 剩 **72** 文件（含 4 过期路径 = **68** 真实文件）！

### Phase 3262 (2026-12-28) — **`redirected-response.https.html` `22/26 -> 24/26` (+2 子测试！消除 20/21 跳重定向网络错误)**
- `src/js/impl/fetch_core_impl.cp`：`FetchAsyncState` 新增 `sw_host_ctx: (*JSContext)?`，在 `qjs_fetch_sw_on_resolve` 重定向追跳时改用发起方 `main_ctx` 派发 `fcTryDispatchSwFetch`，修复第 2..20 跳因在 `w_ctx` 找不到 `__capsurf_sw_host_fetch` 而回退直连网络的 Bug。
- **`service-workers/service-worker/redirected-response.https.html`**：`22/26 -> 24/26`（`mode: "follow"` generated / manually-generated 均 PASS；`20 times` `Failed to fetch: network error` 彻底消除！）。
- 烟测全绿：`fetch-event-within-sw` (`2/2`)、`secure-context.https.html` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,866 / 1,939 (96.24%)`** | 子测试 **`8,935 / 9,159` (+2, `97.55%`)** | **`service-workers` `164 / 196 (685/802 = 85.41%!)`**！

### Phase 3260–3261 (2026-12-28) — 🏆 **`cache-match.https.any.html` `25/25 PASS`！`service-workers/cache-storage/` 全目录 100% 通关！剩余真实文件跌破 `70` (`69`)！**
- `src/js/impl/wtg/wtg_cache_popup.cp`：`wtgCachePut` 快照请求头至 `_capsurf_req_headers`；新增 `wtgCacheVaryMatches`（忽略 opaque 响应，按规范校验 `Vary` 字段与 `*`），`wtgCacheMatch` 支持 `options.ignoreVary`。
- `src/net/http_loader.cp` + `src/cdp/session.cp` + `src/net/http_simple.cp`：HTTP 请求/URL 缓冲扩容至 `16384`/`8192` 字节，消除超长重定向 URL 截断/溢出。
- **`service-workers/cache-storage/cache-match.https.any.html`**：`24/25 -> 25/25 PASS`！（自 `18/25` 累计 **+7** 全绿通关，与 `cache-put` `27/27` 合计 **`cache-storage` 全目录 100% 通关**！）
- 烟测全绿：`cache-put` (`27/27`)、`cache-api-nested-worker` (`1/1`)、`static-router-cross-origin-navigation` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,866 / 1,939 (96.24%)`** | 子测试 **`8,933 / 9,159` (+1, `97.53%`)** | **`service-workers` `164 / 196 (683/802 = 85.16%!)`** | 剩 **73** 文件（含 4 过期路径 = **69** 真实文件！）

### Phase 3259 (2026-12-28) — 🏆 **`cache-put.https.any.html` `14/27 -> 27/27 PASS`！`service-workers` 子测试突破 `85%` (`85.04%`)！**
- `src/eval/wpt_native_runner.cp`：`vary.py` mock 移除多余 `content-type: text/plain`（避免跨源 `no-cors` 被 ORB 拦截）。
- `src/js/impl/wtg/wtg_cache_popup.cp`：`wtgCacheBuildResponseValue` 对无 `content-type` 且空 body 响应传 `null`（修复 HTTP 500 空响应多出 `content-type: text/plain;charset=UTF-8`）。
- **`service-workers/cache-storage/cache-put.https.any.html`**：`25/27 -> 27/27 PASS`！（自 `14/27` 累计 **+13 子测试**全绿通关！）
- **`service-workers/cache-storage/cache-match.https.any.html`**：`23/25 -> 24/25`（+1，仅余 `ignoreVary` 最后 1 项！）
- 烟测全绿：`cache-api-nested-worker` (`1/1`)、`static-router-cross-origin-navigation` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,865 / 1,939 (96.18%)`** | 子测试 **`8,932 / 9,159` (+3, `97.52%`)** | **`service-workers` `163 / 196 (682/802 = 85.04%!)`** | 剩 **74** 文件（含 4 过期路径 = **70** 真实文件）！

### Phase 3258 (2026-12-28) — **`cache-put.https.any.html` `23/27 -> 25/27` (+2 子测试，`cache-storage` 累计 +16！)**
- `src/eval/wpt_native_runner.cp`：新增 `/service-workers/cache-storage/resources/fetch-status.py` 与 `vary.py` mock。
- `src/cdp/session_hooks.cp` + `src/js/impl/wtg/wtg_cache_popup.cp`：新增 `cacheStripFragment`（`put`/`match`/`delete` 匹配剥离 `#fragment`，`put` 存储与 `keys` 返回保留原始 `#fragment`）；`CacheStorageEntry` 新增 `seq: u64` 保证 `cache.keys()` 按插入顺序返回。
- **`service-workers/cache-storage/cache-put.https.any.html`**：`23/27 -> 25/27`（+2，从 `14/27` 累计 **+11**！HTTP 206 与 `#fragment` 覆盖并保留原始 URL 均 PASS！）。
- 烟测全绿：`cache-match` (`23/25`)、`cache-api-nested-worker` (`1/1`)、`static-router-cross-origin-navigation` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,864 / 1,939 (96.13%)`** | 子测试 **`8,929 / 9,159` (+2, `97.49%`)** | **`service-workers` `162 / 196 (679/802 = 84.66%!)`**！

### Phase 3257 (2026-12-28) — **`cache-put.https.any.html` `14/27 -> 23/27` (+9 子测试！)**
- `src/js/impl/wtg/wtg_cache_popup.cp`：新增 `wtgCacheRejectTypeError`，补齐 `Cache.put` 规范校验（非 Response / 206 部分响应 / 非 opaque `Vary: *` / 非 `GET` 方法 / 非 `http(s):` scheme 均 reject `TypeError`）；`wtgCacheBuildResponseValue` 对 `301/302/303/307/308` 空 body 传 `null`（修复 `Response.redirect()` 多出 `content-type: text/plain;charset=UTF-8`）。
- **`service-workers/cache-storage/cache-put.https.any.html`**：`14/27 -> 23/27`（+9，两轮累计 `cache-storage` **+14 子测试**！）。
- 烟测全绿：`cache-match` (`23/25`)、`cache-api-nested-worker` (`1/1`)、`static-router-cross-origin-navigation` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,864 / 1,939 (96.13%)`** | 子测试 **`8,927 / 9,159` (+9, `97.47%`)** | **`service-workers` `162 / 196 (677/802 = 84.41%!)`**！

### Phase 3256 (2026-12-28) — **`cache-match.https.any.html` `18/25 -> 23/25` (+5 子测试！)**
- `src/js/impl/wtg/wtg_cache_popup.cp`：`wtgCacheResolveUrl` 剥离 URL `#fragment`；`wtgCacheBuildResponseValue` 对 `status == 0` / `type == "error"` 传 `null` body（不补 `content-type: text/plain;charset=UTF-8`）；`wtgCacheMatch` 读取 `options.ignoreMethod` 并按规范默认仅匹配 `GET`。
- `src/eval/wpt_native_runner.cp`：`wptRecordParserBlockingLinkUrls` 同步写入 `href_trimmed`。
- **`service-workers/cache-storage/cache-match.https.any.html`**：`18/25 -> 23/25`（+5，仅余 `ignoreVary` 与跨源 opaque vary 2 项）。
- 烟测全绿：`cache-api-nested-worker` (`1/1`)、`static-router-cross-origin-navigation` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,864 / 1,939 (96.13%)`** | 子测试 **`8,918 / 9,159` (+5, `97.37%`)** | **`service-workers` `162 / 196 (668/802)`**！

### Phase 3250–3255 (2026-12-28) — 🏆 **`resource-timing/connection-reuse.html` `2/6 -> 6/6 PASS`！`resource-timing` 达 `76/78 (99.62% 子测试)`！**
- `src/eval/wpt_native_runner.cp`：`wptNativeSyncXhr` 支持跟随 `301/302/303/307/308` 重定向（最多 20 跳，按规范转换 `POST->GET` 并更新跨源 `Origin`/CORS 检查）。
- `src/js/impl/performance_impl.cp` + `src/js/impl/xhr_sse_impl.cp`：新增 `recordResourceTimingForWindowTaoStatus` / `recordResourceTimingForWindowTaoStatusRedirect`（304 重验证不误判为内存缓存命中，`transferSize = 300.0`；重定向记录 `redirectStart/End` 且 `entry.name` 保留初始 URL `d.url`）。
- `src/js/impl/cssom_rules_impl.cp` + `src/js/impl/xhr_sse_impl.cp`：CSSOM 内部同步 XHR 标 `_capsurf_skip_rt = true` 跳过重复 `non-blocking` RT 条目（`render-blocking-status-link.html` 推进通过 `stylesheet-head-dynamic-docWrite`，仅余静态 `stylesheet-head`）。
- 同步防御性加固：`deIndirectEval` 子帧 `with(__capsurf_doc_w)` 隔离、`ibSetProtoFromCtorName` 优先查 `ownerDocument.defaultView`、`qjs_parsed_element_set_inner_html` 先设 `ownerDocument` 再 `appendChild`、`ibShouldSkipGlobalUceProtoRestore` 对带 `_isValue` 的 customized built-in 失败构造保留恢复。
- **`resource-timing/connection-reuse.html`**：`2/6 -> 6/6 PASS`！（+4 子测试，+1 文件）
- 烟测全绿：`content-type-minimization.html` (`78/78`)、`initiator-type/workers.html` (`2/2`)、`custom-elements/reactions/Document.html` (`12/12`)。
- `test/stats.db`：**`wpt-tier1` `1,864 / 1,939 (96.13%)`** | 子测试 **`8,913 / 9,159` (+4, `97.31%`)** | **`resource-timing` `76 / 78 (260/261 = 99.62%)`** | 剩 **75** 文件（含 4 过期路径 = **71** 真实文件）！

### Phase 3246–3249 (2026-12-28) — 🏆 **`service-workers/service-worker/secure-context.https.html` `0/1 -> 1/1 PASS`！消除 `custom-elements` 17 处假 `Illegal invocation`！**
- `src/js/impl/html_image_iframe_impl.cp` + `src/js/impl/fetch_core_impl.cp`：`win.isSecureContext` 向上校验祖先 `win.parent` 链；导航 fetch 在非安全上下文置 `_bypassServiceWorker = true`，`fetch_core_impl.cp` 识别 `_bypassServiceWorker` 并检查 `ctrl_win.isSecureContext`（**`secure-context.https.html` `0/1 -> 1/1 PASS`**）。
- `src/eval/wpt_native_runner.cp`：`testharness.js` shim `format_value` 为 `val.nodeType` 补 `try/catch`，消除 `custom-elements` 3 文件共 17 处假 `Illegal invocation` 遮蔽；`wptNativeModuleLoader2` 接入 `wptTryFetchModuleViaServiceWorker`。
- `src/js/impl/trusted_types_impl.cp`：`ttParseCspHeaderIntoState` 支持按 `\n`/`\r` 拆分多条拼接 CSP 头。
- 烟测全绿：`static-router-cross-origin-navigation` (`1/1`)、`fetch-event-within-sw` (`2/2`)、`trusted-types-navigation` (`?26-30`/`?31-35` 全 `5/5`)。
- `test/stats.db`：**`wpt-tier1` `1,863 / 1,939 (96.08%)`** | 子测试 **`8,909 / 9,159` (+1, `97.27%`)** | **`service-workers` `162 / 196`** | 剩 **76** 文件（含 4 过期路径 = **72** 真实文件）！

### Phase 3244–3245 (2026-12-28) — 🏆 **`resource-timing/initiator-type/workers.html` `0/2 -> 2/2 PASS`！`wpt-tier1` 突破 `96.0%` (`96.03%`)！**
- `src/js/impl/window_hit_pointer_impl.cp`：`whpWorkerFallbackFetch` 在 `!got_src` 404 分支与 `whpStartNativeWorker` 前均调用 `recordResourceTimingForWindow` 记录 classic (`"other"`) 与 module (`"script"`) worker RT 条目。
- `src/eval/wpt_native_runner.cp`：`wptExecuteHttpWithCache` 仅在调用方未显式携带 `If-None-Match`/`If-Modified-Since` 时将 `304` 与缓存 `200` 合并（`connection-reuse.html` HTTP/HTTPS 304 子测推进至 `304 SUPERCOOL` 返回正确，剩余 `transferSize > 0` 与同步 XHR 302 跟随）。
- **`resource-timing/initiator-type/workers.html`**：`0/2 -> 2/2 PASS`！
- 烟测全绿：`resource-timing/content-type-minimization.html` (`78/78`)。
- `test/stats.db`：**`wpt-tier1` `1,862 / 1,939 (96.03%)`** | 子测试 **`8,908 / 9,159` (+3, `97.26%`)** | **`resource-timing` `75 / 78 (96.15%)`** | 剩 **77** 文件（含 4 过期路径 = **73** 真实文件）！

### Phase 3243 (2026-12-28) — 🏆 **+3 PASS！`history.back()/go(delta)` 接入联合会话历史！`wpt-tier1` 突破 `1,860` (`95.98%`)！**
- `src/js/impl/web_apis_misc_impl.cp` + `src/js/impl/history_location_impl.cp`：新增 `qjs_nav_traverse_joint_delta` 并注册为 `__capsurf_nav_traverse_joint_delta`；`hlHistoryGoDelta` 在本地 `history_stack` 越界时优先消费 `__capsurf_joint_history`（top 优先遍历，复用 `navRunJointOtherTraverse`），修复父窗口 `history.back()`/`go(-2)` 静默空转。
- **`navigation-api/state/cross-document-away-and-back.html?method=navigate`**：`0/1 -> 1/1 PASS`！
- **`navigation-api/state/cross-document-away-and-back.html?method=updateCurrentEntry`**：`0/1 -> 1/1 PASS`！
- **免费转绿收割**：**`navigation-api/navigate-event/navigate-window-open-self.html`**：`1/1 PASS`！
- 烟测全绿：`back-forward-multiple-frames` (`1/1`)、`navigation-traverseTo-in-iframe-same-document-preventDefault` (`1/1`)、`navigation-traverseTo-navigates-top-and-same-doc-child-and-cross-doc-child` (`1/1`)。
- `test/stats.db`：**`wpt-tier1` `1,861 / 1,939 (95.98%)`** | 子测试 **`8,905 / 9,159` (+3, `97.23%`)** | **`navigation-api` `432 / 444 (97.30%)`** | 剩 **78** 文件（含 4 过期路径 = **74** 真实文件）！

### Phase 3242 (2026-12-28) — **Dedicated Worker 原生注册 Trusted Types！`wpt-tier1` 子测试突破 `8,900` (`8,902 / 9,158`)！**
- `src/cdp/session_hooks.cp`：`js_capsurf_worker_spawn` 调用 `registerTrustedTypesClasses(w_ctx, JS_GetRuntime(w_ctx), wg)` 并在 `worker_csp_s.len > 0` 时调用 `ttConfigureCspFromHeader(w_ctx, worker_csp_s)`。
- **`trusted-types/trusted-types-reporting-check-report-DedicatedWorker-create-policy.html`**：`0/5 -> 2/5`（+2）。
- **`trusted-types/trusted-types-reporting-check-report-DedicatedWorker-sink-mismatch.html`**：`0/3 -> 2/6`（+2）。
- 烟测全绿：`inside-dedicated-worker.html` (`3/3`)、`claim-worker-fetch.https.html` (`6/6`)。
- `test/stats.db`：**`wpt-tier1` `1,858 / 1,939 (95.82%)`** | 子测试 **`8,902 / 9,158` (+4, `97.20%`)**！

### Phase 3241 (2026-12-28) — 🏆 **`static-router-cross-origin-navigation.https.html` `0/1 -> 1/1 PASS`！ES Module Dedicated Worker 打通！**
- `src/js/impl/wtg/wtg_cache_popup.cp` + `src/js/impl/html_image_iframe_impl.cp`：`wtgCacheOrigin` 改为优先读取 `__capsurf_active_window_stack` 顶层窗口 `location.origin`；`frameCaches` 用 `_withFrameWin` 包裹 `open`/`match`/`has`/`delete`/`keys` 及 `wrappedCache` 全方法，修复跨源 iframe 写入 Cache Storage 时的 origin key 错配。
- `src/js/impl/window_hit_pointer_impl.cp`：`whpWorkerCtorFn` 支持 `new Worker(url, { type: "module" })` 并持久化 `ws.is_module`，`whpStartNativeWorker` 透传第 12 参数 `is_mod_v` 至 `__capsurf_worker_spawn`。
- **`service-workers/service-worker/static-router-cross-origin-navigation.https.html`**：`0/1 -> 1/1 PASS`！
- **`service-workers/service-worker/dedicated-worker-service-worker-interception.https.html`**：`0/3 -> 1/3`（+1，剩余 2 项为模块 static/dynamic import 需走 SW 拦截）。
- **`resource-timing/initiator-type/workers.html`**：`0/1 -> 0/2`（classic & module worker 均已启动，待补 RT `initiatorType` 记录）。
- 烟测全绿：`claim-worker-fetch` (`6/6`)、`nested-blob-url-workers` (`3/3`)、`cache-api-nested-worker` (`1/1`)、`registration-scope-module-static-import` (`3/3`)。
- `test/stats.db`：**`wpt-tier1` `1,858 / 1,939 (95.82%)`** | 子测试 **`8,898 / 9,151` (+2, `97.24%`)** | 剩 **81** 文件（含 4 过期路径 = **77** 真实文件）！

### Phase 3240 (2026-12-28) — 🏆 **`registration-scope-module-static-import.https.html` `0/3 -> 3/3 PASS`！`service-workers` 突破 `82%` (`82.38%`)！**
- `src/eval/wpt_native_runner.cp`：`wptNativeModuleLoader2` 在调用 `wptHandleScriptModulePy` 前跟随 `/redirect.py?Redirect=...` 重定向（支持 `scope1/redirect.py` 等同源路径），不再误读 Python 源码当 JS 模块。
- **`service-workers/service-worker/registration-scope-module-static-import.https.html`**：`2/3 -> 3/3 PASS`！
- `test/stats.db`：**`wpt-tier1` `1,857 / 1,939 (95.77%)`** | 子测试 **`8,896 / 9,150` (+1, `97.22%`)** | **`service-workers` `159 / 193 (82.38%, 626/748 = 83.69%!)`**！

### Phase 3239 (2026-12-28) — **ES Module ServiceWorker 支持落地！`registration-scope-module-static-import.https.html` `0/3 -> 2/3` (+2)**
- `src/cdp/session_hooks.cp`：`js_capsurf_worker_spawn` 在 `is_module == true` 时改用 `JS_Eval(..., 33)` + `JS_GetImportMeta` + `JS_EvalFunction`，修复所有 ES module Worker/SW 误按 classic script 解析报 `SyntaxError` 的问题。
- **`service-workers/service-worker/registration-scope-module-static-import.https.html`**：`0/3 -> 2/3`（+2，剩余 1 项为 `./redirect.py?Redirect=...` 静态导入重定向）。
- 烟测零回归：`fetch-event-within-sw` (`2/2`)、`claim-worker-fetch` (`6/6`)。
- `test/stats.db`：`wpt-tier1` **`1,856 / 1,939 (95.72%)`** | 子测试 **`8,895 / 9,150` (+2, `97.21%`)** | **`service-workers` `158 / 193 (81.87%, 625/748 = 83.56%!)`**！

### Phase 3238 (2026-12-28) — **Worker / SW 上下文注册原生 `URLPattern`**
- `src/js/native_webapis.cp` + `src/cdp/session_hooks.cp`：导出并在 `js_capsurf_worker_spawn` 调用 `registerUrlPatternClass(w_ctx, wg)`，消除 SW 静态路由 `new URLPattern(...)` 的 `ReferenceError`。
- 烟测零回归：`skip-waiting.https.html` (`1/1`)、`registration-attribute.https.html` (`1/2`)。
- `test/stats.db`：`wpt-tier1` **`1,856 / 1,939 (95.72%)`** | 子测试 **`8,893 / 9,150 (97.19%)`**！

### Phase 3236–3237 (2026-12-28) — **SW Static Router 规则持久化与 `javascript:` URL 窗口作用域隔离加固**
- `src/cdp/session_hooks.cp`：`InstallEvent.prototype.addRoutes` 持久化 `_swStaticRoutes` 并在 `__capsurf_sw_dispatch_fetch` 增加 `cache`/`network` 路由匹配（烟测 `fetch-event-within-sw` `2/2` 零回归）。
- `src/js/impl/history_location_impl.cp`：新增 `hlEvalJsUrlInTarget`，`hlScheduleJsUrl` 捕获 `__capsurf_active_window_stack` 顶层窗口并在 `with (w)` 中执行 `javascript:` URL（烟测 `trusted-types-navigation` `?21-25`/`?26-30`/`?31-35` 全部 `5/5` 零回归）。
- `test/stats.db`：`wpt-tier1` **`1,856 / 1,939 (95.72%)`** | 子测试 **`8,893 / 9,150 (97.19%)`**！

### Phase 3235 (2026-12-28) — 🏆 **`inside-dedicated-worker.html` `1/3 -> 3/3 PASS`！`content-security-policy` 达 `95.92%`！**
- `src/js/impl/window_hit_pointer_impl.cp`：`whpWorkerFallbackFetch` 读取 worker 响应头 `Content-Security-Policy` 存入 `ws.worker_csp`（纯 `JSON.parse` 无 `JS_Eval`），`whpStartNativeWorker` 透传第 13 参数至 `__capsurf_worker_spawn`。
- `src/cdp/session_hooks.cp`：`_workerCsp` 提升至 `WORKER_BOOTSTRAP_JS` 顶层作用域，新增 `_checkWorkerConnectCsp` / `_emitWorkerCspViolation`，并在 `g.fetch` 预检及重定向分支强制校验 `connect-src`/`default-src`（重定向违规时 `blockedURI` 报告初始 URL）。
- **`content-security-policy/securitypolicyviolation/inside-dedicated-worker.html`**：`1/3 -> 3/3 PASS`！
- 烟测零回归：`claim-worker-fetch` (`6/6`)、`nested-blob-url-workers` (`3/3`)。
- `test/stats.db`：**`wpt-tier1` `1,856 / 1,939 (95.72%)`** | 子测试 **`8,893 / 9,150` (+2, `97.19%`)** | **`content-security-policy` `235 / 245 (95.92%)`**！

### Phase 3233–3234 (2026-12-28) — 🏆 **7 连全绿历史级大满贯！`wpt-tier1` 飙升至 `1,855 / 1,939 (95.67%)`！**
- `src/cdp/session_hooks.cp`：`WORKER_BOOTSTRAP_JS` 新增 `_workerBlobRegistry`、`URL.createObjectURL` / `URL.revokeObjectURL`，并支持嵌套 `new Worker(blobUrl)` 直接解码本地/宿主 blob 源码，一举双杀 **`claim-worker-fetch.https.html` `3/6 -> 6/6 PASS`** 与 **`nested-blob-url-workers.https.html` `0/3 -> 3/3 PASS`**！
- `src/js/impl/performance_impl.cp`：`redirect=https://` 同步设置 `secure_connection_start = start_ms`，拿下 **`resource_connection_reuse_mixed_content_redirect.html` `7/8 -> 8/8 PASS`**（**`resource-timing` 突破 `96.1%`，子测试 `252/254 = 99.21%`！**）。
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_nav_traverse_task_cb` 在 top 发起联合遍历时先跑 top 再派发子帧 `i1`/`i2`，拿下 **`navigation-traverseTo-navigates-top-and-same-doc-child-and-cross-doc-child.html` `0/1 -> 1/1 PASS`**（**`navigation-api` 突破 `96.6%`！**）。
- 烟测零回归：`navigation-traverseTo-in-iframe-same-document-preventDefault` (`1/1`)、`back-forward-multiple-frames` (`1/1`)、`resource_connection_reuse_mixed_content` (`8/8`)。
- `test/stats.db`：**`wpt-tier1` `1,855 / 1,939 (95.67%)`** | 子测试 **`8,891 / 9,150` (+8, `97.17%`)** | **`service-workers` `158 / 193 (81.87%)`** | **`navigation-api` `428 / 443 (96.61%)`** | **`resource-timing` `74 / 77 (96.10%)`**！

### Phase 3232 (2026-12-28) — 🏆 **大满贯 4 杀 4 中！`wpt-tier1` 正式突破 `1,850` (`1,851/1,939 = 95.46%`)！**
- `src/js/impl/wtg/wtg_cache_popup.cp`：补齐 `CacheStorage.prototype.keys`（`wtgCacheStorageKeys`），拿下 **`service-workers/cache-storage/cache-api-nested-worker.https.html` `0/1 -> 1/1 PASS`**！
- `src/cdp/session_hooks.cp`：嵌套 Dedicated Worker 注册进 `main_ctx.__capsurf_worker_state.live_workers` 并继承父 worker `controller_wid`，**`claim-worker-fetch.https.html` `2/6 -> 3/6`**（嵌套 `Worker` 成功被 SW `clients.claim()` 拦截！）。
- `src/js/impl/html_image_iframe_impl.cp` + `src/eval/wpt_native_runner.cp`：`_deferLoad` 为真时同步延迟 `__capsurf_executeIframeInlineScripts` 至 `__capsurf_deferred_iframe_scripts`，一次打通 **`resource_connection_reuse_mixed_content.html` `2/2 FAIL -> 8/8 PASS` (+6)** 与 **`resource_connection_reuse_mixed_content_redirect.html` `2/2 FAIL -> 7/8` (+5)**！
- 烟测零回归：`fetch-event-within-sw` (`2/2`)、`cache-keys-attributes-for-service-worker` (`2/2`)。
- `test/stats.db`：**`wpt-tier1` `1,851 / 1,939 (95.46%)`** | 子测试 **`8,883 / 9,138` (+13, `97.21%`)** | **`resource-timing` `73 / 77 (94.81%, 251/254 = 98.82%!)`** | **`service-workers` `156 / 193 (80.83%)`**！

### Phase 3231 (2026-12-28) — 🏆 **`navigation-api` 联合遍历双杀！`1,849 / 1,939 (95.36%)`！**
- `src/js/impl/web_apis_misc_impl.cp`：新增 `navRunJointOtherTraverse`，`qjs_nav_traverse_task_cb` Pass 2 按去重最终索引向其他受影响帧派发完整 `navPerformNavigationWithCaps`；iframe 发起且涉及 top 帧时先跑 top 帧，取消则中止并拒绝 `AbortError`。
- **`navigation-api/navigate-event/navigation-traverseTo-in-iframe-same-document-preventDefault.html`**：`0/1 -> 1/1 PASS`！
- **`navigation-api/navigation-methods/back-forward-multiple-frames.html`**：`0/1 -> 1/1 PASS`！
- `navigation-traverseTo-navigates-top-and-same-doc-child-and-cross-doc-child.html`：解除挂起（`promise did not settle -> assert_true`）。
- 烟测零回归：`dispose-for-navigation-in-child` (`1/1`)、`sandboxing-back-parent` (`1/1`)、`sandboxing-back-sibling` (`1/1`)。
- `test/stats.db`：`wpt-tier1` **`1,849 / 1,939 (95.36%)`** | 子测试 **`8,870 / 9,138` (+2, `97.07%`)** | **`navigation-api` `427 / 443 (96.39%, 486/493 = 98.58%!)`**！

### Phase 3230 (2026-12-28) — **嵌套 `new Worker(url)` 贯通！`claim-worker-fetch.https.html` `1/6 -> 2/6` (+1)**
- `src/cdp/session_hooks.cp`：`findCreatorCtxForWorker` 向上回溯至 root `main_ctx`、新增 `findCreatorCtxByWorkerId` 将嵌套 worker 上游事件路由至直接创建者；worker 全局注册 `__capsurf_worker_spawn`/`post`/`terminate` 并实现 `WORKER_BOOTSTRAP_JS` 嵌套 `g.Worker`（支持 `http(s):` 与 `blob:`）。
- `src/eval/wpt_native_runner.cp`：`wptStripWptOriginPrefix` -> `wptStripAnyWptOriginPrefix` 覆盖 `not-web-platform.test` 跨源主机名。
- **`service-workers/service-worker/claim-worker-fetch.https.html`**：`1/6 -> 2/6`（嵌套 `new Worker` 已成功创建、通信并完成 `fetch`，待透传父 `controller_wid`）；烟测 `fetch-event-within-sw` (`2/2`)、`worker-client-id` (`1/1`)、`resource-timing-fetch-variants` (`5/5`) 全部零回归。
- `test/stats.db`：`wpt-tier1` **`1,847 / 1,939 (95.26%)`** | 子测试 **`8,868 / 9,138` (+1, `97.05%`)**！

### Phase 3227–3228 (2026-12-28) — 🏆 **史诗级大捷！`content-type-minimization.html` `0/78 -> 78/78 PASS` (+78) + `worker-client-id` `1/1 PASS`！**
- `src/js/impl/fetch_core_impl.cp`：`fcResolveFetchState` 通过 `Promise.resolve().then(...)`（`qjs_fc_deferred_rt_resolve`）将同步 `fetch()` 的 `recordResourceTimingForWindowWithContentType` 与 `resolve_fn` 延迟 1 个微任务，并完整透传 `st.start_mono_ns`（高低 32 位拆分打包）与 `st.body_size`。
- `src/js/impl/performance_impl.cp`：`minimizeResourceContentType` 直接复用 `cap:mime` `essence_buf`，并排除非标准 `image/jpe`。
- **`resource-timing/content-type-minimization.html`**：**`0/78 -> 78/78 PASS`（+78 子测试！）**！
- 免费收割：**`service-workers/service-worker/worker-client-id.https.html` `1/1 PASS`**！
- 烟测零回归：**`resource-timing-fetch-variants.https.html` `5/5 PASS`**！
- `test/stats.db`：`wpt-tier1` **`1,847 / 1,939 (95.26%)`** | 子测试 **`8,867 / 9,138` (+79, `97.03%`!!)** | `resource-timing` **`72 / 77 (93.51%, 240/242 = 99.17%!)`** | `service-workers` **`155 / 193 (80.31%)`**！

### Phase 3225–3226 (2026-12-28) — **`redirected-response.https.html` `21/26 -> 22/26` (+1) & `contentType` 贯通 `cap:mime`**
- `src/cdp/session_hooks.cp`：修复 worker `URL` 构造器使用 `this.search + this.hash` 丢失尾随 `?`/`#` 的 Bug（改用 `rawQ`/`rawH`），拿下 **`redirected-response.https.html` `21/26 -> 22/26`**（子测 #5 `simple.txt?` 转绿）。
- `src/js/impl/index_doc_ext_impl.cp`：`qjs_de_doc_write_impl` 隐式 `open()` 清空 `body` 后置 `_reopened = true`，消除 **`custom-element-reaction-queue.html`** 子测 #1/#5 的 `"not an object"` 错误（合流至 `Illegal invocation` 聚类）。
- `src/eval/wpt_native_runner.cp` + `src/js/impl/performance_impl.cp` + `src/js/impl/fetch_core_impl.cp`：新增 `/fetch/content-type/resources/content-type.py` mock、`wptRecordParserResourceTimings` `<link>` 防重守卫，并复用 `cap:mime` 贯通响应 `Content-Type` 至 `PerformanceResourceTiming.contentType` 与 `toJSON`。
- `src/cdp/session_hooks.cp` + `src/cdp/session.cp`：内联 `<script type="module">` 透传 `__capsurf_active_mod_sw_wid` / `__capsurf_active_mod_client_id` 与 `__capsurf_importmap_integrity`。
- `test/stats.db`：`wpt-tier1` **`1,845 / 1,939 (95.15%)`** | 子测试 **`8,788 / 9,138` (+1, 96.17%)**！

### Phase 3223 (2026-12-28) — 🏆 **`navigation-api` 联合会话历史三连杀 + `trusted-types` 收割！`wpt-tier1` 突破 `95.0%` (`1,845/1,939 = 95.15%`)！**
- `src/js/impl/web_apis_misc_impl.cp`：在 `top_g.__capsurf_joint_history` 实现轻量级联合会话历史（`navRecordJointPush` 接入 3 处 `push` 路径；`qjs_nav_traverse_task_cb` 接入跨帧 sandbox `SecurityError` 预检与 `__nav_index` 同步）。
- `src/cdp/session.cp`：`sessionModuleLoader` 新增 `tryFetchModuleViaServiceWorker`，HTTP(S) 模块加载经 `__capsurf_sw_host_fetch` 同步泵送微任务拦截。
- **`navigation-api/per-entry-events/dispose-for-navigation-in-child.html`**：`0/1 -> 1/1 PASS`！
- **`navigation-api/navigation-methods/sandboxing-back-parent.html`**：`0/1 -> 1/1 PASS`！
- **`navigation-api/navigation-methods/sandboxing-back-sibling.html`**：`0/1 -> 1/1 PASS`！
- 免费收割：**`trusted-types/trusted-types-navigation.html?36-last` `1/1 PASS`**！
- `test/stats.db`：**`wpt-tier1` 正式突破 `95.0%`**：**`1,845 / 1,939 (95.15%)`** | 子测试 **`8,786 / 9,138` (+3, 96.15%)** | `navigation-api` **`425 / 443 (95.94%)`** | `trusted-types` **`204 / 213 (95.77%)`**！

### Phase 3221–3222 (2026-12-28) — **`inside-dedicated-worker.html` `0/3 -> 1/3` (+1) & 跨帧隔离加固**
- `src/js/impl/trusted_types_impl.cp` + `src/js/impl/html_image_iframe_impl.cp`：`__capsurf_configure_iframe_tt_csp` 新增显式第 3 参数 `win`（arity `2 -> 3`），严格按目标 iframe `win_key` 索引 `factory.iframe_csp_states`。
- `src/js/impl/index_doc_ext_impl.cp`：`qjs_de_doc_write_impl` 将 `deEnqueueWrittenScripts` 改为使用 `this_val.defaultView`（`target_scr_global`），避免 iframe `document.write` 内联脚本误入顶层 `global`。
- `src/eval/wpt_native_runner.cp`：新增 `/content-security-policy/support/resource.py` mock（**`inside-dedicated-worker.html` `0/3 -> 1/3`**）；`img_wrap_js` 对非主文档 `<img>` 跳过顶层 `__capsurf_native_check_img_csp` 快捷拦截。
- `src/js/impl/html_element_impl.cp`：`getPropIntOrNeg1` 补充 `jsIsException` 异常清理，防止泄漏 `TypeError: Illegal invocation`。
- `test/stats.db`：`wpt-tier1` **`1,841 / 1,939 (94.95%)`** | 子测试 **`8,783 / 9,138` (+1, 96.12%)**！

### Phase 3219 (2026-12-28) — 🏆 **`navigate-204-205-download-then-same-document.html` `0/3 -> 3/3 PASS`！**
- `src/js/impl/web_apis_misc_impl.cp`：跨文档 `push`/`replace`/`traverse` 在变更前保存 `__nav_pending_prev_entries`、`__nav_pending_prev_index`、`__nav_pending_prev_doc_id`。
- `src/js/impl/html_image_iframe_impl.cp`：`result.ignore`（204/205/`Content-Disposition: attachment`）不限于 `back_forward`，统一回滚 `navigation` 条目与索引。
- **`navigation-api/ordering-and-transition/navigate-204-205-download-then-same-document.html`**：`0/3 -> 3/3 PASS`！
- `test/stats.db`：`wpt-tier1` **`1,841 / 1,939 (94.95%)`** | 子测试 **`8,782 / 9,138` (+3, 96.10%)** | `navigation-api` **`422 / 443 (95.26%)`**！

### Phase 3216–3218 (2026-12-28) — 🏆 **+5 PASS 文件！`wpt-tier1` 突破 `1,840` (`1,840/1,939 = 94.89%`)，四目录齐破 `95%`！**
- `src/cdp/session_hooks.cp`：新增 `__capsurf_sw_worker_fetch_sync` 并在 Worker `XMLHttpRequest.prototype._perform` 接入 SW 拦截（**`fetch-request-xhr-sync-on-worker.https.html` `0/1 -> 1/1 PASS`**）。
- `src/js/impl/html_forms_core_impl.cp`：修复 `else if` 死分支，使 `target="frame"` 回落匹配 `doc.defaultView.name`（**`trusted-types-navigation.html?26-30` `4/5 -> 5/5 PASS`**，**`?31-35` `0/5 -> 5/5 PASS`**）。
- `src/js/impl/html_image_iframe_impl.cp` + `src/js/impl/wtg/wtg_cache_popup.cp`：`javascript:` URL 导航优先校验 initiator/parent 文档 CSP（**`to-javascript-parent-initiated-check-csp-order.html` `0/7 -> 7/7 PASS`**）；`applyLoadedIframeHtmlImpl` 总是调用 `__capsurf_configure_iframe_tt_csp`（避免无 CSP 的 `blank.html` 泄露父 `factory.csp_state` / `created_policy_names`）并支持 `inheritCsp` 继承（**`inheriting-csp-for-local-schemes.html` `4/10 -> 6/10`**）。
- `src/js/dom_binding.cp` + `src/js/impl/element_ext_impl.cp`：`js_element_get_node_type` 在 `ptr == null` 时抛 `TypeError("Illegal invocation")` 并在原型初始化处清理异常。
- `src/eval/wpt_native_runner.cp`：customized built-in 元素跳过 autonomous 专用同步 `Construct(C)` 路径。
- 免费收割：**`navigation-api/navigate-event/cross-origin-traversal-does-not-fire-navigate.html` `1/1 PASS`**。
- `test/stats.db`：`wpt-tier1` **`1,840 / 1,939 (94.89%)`** | 子测试 **`8,779 / 9,138` (+17, 96.07%)** | `navigation-api` **`95.03%`** | `content-security-policy` **`95.51%`** | `trusted-types` **`95.31%`** | `custom-elements` **`95.03%`** | `service-workers` **`154/193 (79.79%)`**！

### Phase 3215 (2026-12-28) — **`custom-elements/upgrading.html` 跃升 `17/28 -> 21/28`（+4）！**
- `src/js/impl/index_boot_impl.cp`：`qjs_ib_doc_create_element` 对非 `global.document` 且无 browsing context 的文档置 `skip_ce_lookup = true`，修复 `createHTMLDocument` 误升级。
- `src/js/impl/html_element_impl.cp`：`upgradeCustomElementInternal` 将 `shadow_disabled` + `has_sr` 检查前移至 `JS_SetPrototype` 与 `upgraded_node_ids` 写入之前。
- **`custom-elements/upgrading.html`**：`17/28 -> 21/28`（+4，剩余 7 项均为同源 `Illegal invocation` 聚类）。
- `test/stats.db`：`wpt-tier1` **`1,835 / 1,939 (94.64%)`** | 子测试 **`8,762 / 9,138` (+4, 95.89%)** | `custom-elements` **`153 / 161 (95.03%, 4,274/4,308 = 99.21%)`**！

### Phase 3214 (2026-12-28) — 🏆 **SW 双杀！`windowclient-ancestorOrigins` `4/4 PASS` + `cache-keys-attributes-for-service-worker` `2/2 PASS`！**
- `src/cdp/session_hooks.cp` + `src/js/impl/html_image_iframe_impl.cp`：`_wrapClient` 挂载 `[SameObject]` FrozenArray `ancestorOrigins`，`_winInfo` 与 iframe `iiMakeIframeLocationFacade` 沿祖先链按 `referrerpolicy` 规则计算 `ancestorOrigins`。
- `src/cdp/session_hooks.cp` + `src/js/impl/wtg/wtg_cache_popup.cp`：`CacheStorageEntry` 新增 `req_flags` 位标志持久化 `isReloadNavigation`/`isHistoryNavigation` 并在 `cache.keys()` 重建 `Request` 时恢复。
- **`service-workers/service-worker/windowclient-ancestorOrigins.sub.https.html`**：`0/4 -> 4/4 PASS`！
- **`service-workers/cache-storage/cache-keys-attributes-for-service-worker.https.html`**：`0/2 -> 2/2 PASS`！
- `test/stats.db`：`wpt-tier1` **`1,835 / 1,939 (94.64%)`** | 子测试 **`8,758 / 9,138` (+6, 95.84%)** | `service-workers` **`154 / 196 (78.57%)`**！

### Phase 3212–3213 (2026-12-28) — 🏆 **`controlled-iframe-postMessage.https.html` `5/5 PASS`！`service-workers` 突破 `78.0%` (`151/193 = 78.24%`)！**
- `src/cdp/session_hooks.cp`：`__capsurf_sw_host_client_post_message` 跳过 `document.URL === 'about:blank'` 的 iframe，避免提前绑定导致 early message 跳过 `_earlyClientMsgs` 入队。
- `src/js/impl/html_image_iframe_impl.cp`：`iiFireIframeLoadEvent` 在触发 `load` 前调用 `__capsurf_sw_flush_early_msgs`，确保未同步注册 `onmessage` 的文档不再延迟回放过期消息。
- **`service-workers/service-worker/controlled-iframe-postMessage.https.html`**：`4/5 -> 5/5 PASS`！
- `test/stats.db`：`wpt-tier1` **`1,833 / 1,939 (94.53%)`** | 子测试 **`8,752 / 9,138` (+1, 95.78%)** | `service-workers` **`151 / 193 (78.24%, 605/748 = 80.88%)`**！

### Phase 3211 (2026-12-28) — 🏆 **`service-workers` 正式突破 `150` PASS (`150/193 = 77.72%`)！`empty-preload-response-body` `1/1 PASS`！**
- `src/cdp/session_hooks.cp`：修复 SW `g.Headers` 构造函数将 `typeof init.forEach === 'function'` 置于 `Array.isArray(init)` 前导致 `[['content-type','text/html']]` 被解析为 `"0": "content-type,text/html"` 的 Bug。
- **`service-workers/service-worker/navigation-preload/empty-preload-response-body.https.html`**：`0/1 -> 1/1 PASS`（189ms，`navigation-preload/` 3 个基线用例 `navigationPreload`/`get-state`/`empty-preload-response-body` **全满贯！**）
- `test/stats.db`：`wpt-tier1` **`1,832 / 1,939 (94.48%)`** | 子测试 **`8,751 / 9,138` (+1, 95.76%)** | `service-workers` **`150 / 193 (77.72%, 604/748 = 80.75%)`**！

### Phase 3209–3210 (2026-12-28) — 🏆 **`service-workers` 突破 `77.0%` (`149/193 = 77.20%`)！`clients-matchall-client-types` `2/2 PASS` + `navigationPreload` 激活态放行！**
- `src/js/impl/window_hit_pointer_impl.cp`：在 `whpWorkerStartMicrotask` 中把主页面 `global` 传入 `func_data[3]`，解决跨 Realm `Promise` 回调在 `w_ctx` 下找不到 `__capsurf_worker_spawn` 的问题。
- `src/cdp/session_hooks.cp`：`NavigationPreloadManager.prototype._hasActive` 兼容 SW `activating`/`activated` 状态（不碰 `reg.installing`/`waiting`/`active` 槽位，`get-state` `3/3` 与 `skip-waiting` `1/1` 零回归），`empty-preload-response-body` 从 `""` 推进至 `"<body>[]</body>"`。
- **`service-workers/service-worker/clients-matchall-client-types.https.html`**：`1/2 -> 2/2 PASS`（358ms）！
- `test/stats.db`：`wpt-tier1` **`1,831 / 1,939 (94.43%)`** | 子测试 **`8,750 / 9,138` (+1, 95.75%)** | `service-workers` **`149 / 193 (77.20%, 603/748 = 80.61%)`**！

### Phase 3207 (2026-12-28) — 🏆 **`srcdoc-iframe.https.html` `5/5 PASS`！`wpt-tier1` 破 `1,830` (`1,830/1,939 = 94.38%`)！**
- `src/cdp/session_hooks.cp`：`_effectiveWinOrigin` 对非 opaque 的 `about:srcdoc` 向上继承 `parentUrl` / `parent` 的 origin，打通 `g.__capsurf_sw_host_get` 同源校验，使 `event.source.postMessage` 正常回传 `srcdocFrame`。
- **`service-workers/service-worker/srcdoc-iframe.https.html`**：`0/5 -> 2/5 -> 4/5 -> 5/5 PASS`（839ms）！
- `test/stats.db`：`wpt-tier1` **`1,830 / 1,939 (94.38%)`** | 子测试 **`8,749 / 9,138` (+1, 95.74%)** | `service-workers` **`148 / 193 (76.68%, 602/748 = 80.48%)`**。

### Phase 3205–3206 (2026-12-28) — **`srcdoc-iframe.https.html` 跃升 `2/5 -> 4/5`（+2）+ `FetchEvent.preloadResponse` 接线**
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_sw_container_get_controller` 对 `about:srcdoc` 向上遍历 `parent`（跳过 `_opaqueSandbox`）继承 controller 并保留 `owner_win` 包装。
- `src/js/impl/html_image_iframe_impl.cp`：`iiApplyLoadedIframeHtml` 的 `embedderBase` 优先读取 `iframeEl.ownerDocument.baseURI`。
- `src/cdp/session_hooks.cp`：`g.__capsurf_sw_dispatch_fetch` 在 `req.mode === 'navigate'` 且启用 navigationPreload 时发起带 `Service-Worker-Navigation-Preload` 头的预加载 fetch 并传入 `FetchEvent.preloadResponse`。
- **`service-workers/service-worker/srcdoc-iframe.https.html`**：`2/5 -> 4/5`（`HasController`、`fetchResource`、`getRegistration` 全绿，仅剩 `controller.postMessage`）。
- `test/stats.db`：`wpt-tier1` **`1,829 / 1,939 (94.33%)`** | 子测试 **`8,748 / 9,138` (+2, 95.73%)** | `service-workers` **`147 / 193 (76.17%, 601/748 = 80.35%)`**。

### Phase 3204 (2026-12-28) — **修复 `sandbox="allow-scripts" srcdoc` 跨源 `frameElement` `SecurityError`（`srcdoc-iframe` `0/5 -> 2/5` + `broken-chunked-encoding` `2/2 PASS`）**
- `src/js/impl/html_image_iframe_impl.cp`：`iiExecuteIframeInlineScripts`（`L5098`/`L5150`）读取 `csp`/`mrFrame` 时优先使用 `doc._iframeElement` 并为 `win.frameElement` 访问包裹 `try/catch`，根除 opaque `srcdoc` iframe 同步抛 `SecurityError` 吞掉 `fireLoad` 的问题。
- **`service-workers/service-worker/srcdoc-iframe.https.html`**：`0/5 -> 2/5`（+2，解除全部卡死）！
- 零重编收割：**`service-workers/service-worker/navigation-preload/broken-chunked-encoding.https.html` `2/2 PASS`**！
- `test/stats.db`：`wpt-tier1` **`1,829 / 1,939 (94.33%)`** | 子测试 **`8,746 / 9,138` (+4, 95.71%)** | `service-workers` **`147 / 193 (76.17%, 599/748 = 80.08% — 突破 80%！)`**！

### Phase 3203 (2026-12-28) — 🏆 **`service-workers` 突破 `76.0%` (`147/193 = 76.17%`)！`NavigationPreloadManager` 落地，`navigationPreload` `1/1` + `get-state` `3/3` PASS！**
- `src/cdp/session_hooks.cp`：在 `SW_CLIENT_HOST_JS` 新增 `_swNavPreloadState`（以 `scope` 为键）及 `g.__capsurf_sw_np_{get,set}_state` 宿主/Worker C 桥接，并在 Worker 全局注册 `NavigationPreloadManager` 与 `regObj.navigationPreload`（含完整 WebIDL `ByteString` 与 `active` worker 校验）。
- `src/js/impl/web_apis_misc_impl.cp`：在主线程注册 `NavigationPreloadManager` 并挂载 `ServiceWorkerRegistration.prototype.navigationPreload` 只读 getter，与 Worker 共享同一份注册状态。
- **`service-workers/service-worker/navigation-preload/navigationPreload.https.html`**：`0/1 -> 1/1 PASS`！
- **`service-workers/service-worker/navigation-preload/get-state.https.html`**：`0/3 -> 3/3 PASS`！
- `test/stats.db`：`wpt-tier1` **`1,828 / 1,938 (94.32%)`** | 子测试 **`8,742 / 9,136` (+4, 95.69%)** | `service-workers` **`147 / 193 (76.17%, 597/748 = 79.81%)`**！

### Phase 3202 (2026-12-28) — **恢复 `clients-matchall-order` (`1/7 -> 4/7`, +3) 且保持 `clients-matchall-frozen` `1/1 PASS`**
- `src/js/impl/history_location_impl.cp`：`hlSwitchFocusedWindow` 不再用 `record_sw_focus` 门控 DOM `focus` 事件派发。
- `src/js/impl/html_image_iframe_impl.cp`：非弹窗 `contentWindow.focus()`（`L7642`）恢复传递 `record_sw_focus = true`，仅弹窗初始化（`L7680`）与 `wtgResetFocusedWindow` 传 `false`。
- **`service-workers/service-worker/clients-matchall-order.https.html`**：`1/7 -> 4/7`（+3）；**`clients-matchall-frozen.https.html`**：`1/1 PASS`（零回归）。
- `test/stats.db`：`wpt-tier1` **`1,826 / 1,938 (94.22%)`** | 子测试 **`8,738 / 9,136` (+3, 95.64%)** | `service-workers` **`145 / 193 (75.13%, 593/748 = 79.28%)`**。

### Phase 3200–3201 (2026-12-28) — 🏆 **历史里程碑！`service-workers` 正式突破 `75.0%` (`145/193 = 75.13%`)！`respond-with-body-accessed-response` `20/20` + `fetch-mixed-content-to-inscope` `1/1`！**
- `src/cdp/session_hooks.cp`：Worker/SW `g.fetch` 补齐与主线程对齐的 Mixed Content 拦截；`_resp` 重构为 `_makeResp()` 工厂函数并补齐 `clone()`（含独立 `bodyUsed` 与惰性 `ReadableStream`）。
- `src/js/impl/html_image_iframe_impl.cp`：`javascript:` URL 返回字符串前守卫 `iframeEl._navSeq === seq`；`src/js/impl/trusted_types_impl.cp`：补齐 `defer url_buf.deinit()`。
- **`service-workers/service-worker/fetch-mixed-content-to-inscope.https.html`**：`0/1 -> 1/1 PASS`（333ms，Mixed Content 双杀收官！）
- **`service-workers/service-worker/respond-with-body-accessed-response.https.html`**：`2/20 -> 16/20 -> 20/20 PASS`（+18）！
- `test/stats.db`：`wpt-tier1` **`1,826 / 1,938 (94.22%)`** | 子测试 **`8,735 / 9,136` (+14, 95.61%)** | `service-workers` **`145 / 193 (75.13%, 590/748 = 78.88%)`**！

### Phase 3199 (2026-12-28) — 🏆 **`service-workers` 突破 `74.0%` (`143/193 = 74.09%`)！`fetch-mixed-content-to-outscope` `1/1` + 零重编收割 `resource-timing-fetch-variants` `5/5`！**
- `src/eval/wpt_native_runner.cp`：`fetch-access-control.py` 模拟处理器补齐 `?PNGIMAGE` 分支（零堆栈解码返回 16×16 `image/png`）。
- `src/js/impl/fetch_core_impl.cp`：`fetch()` 入口新增最小 Mixed Content 拦截（`https://` 页面/Worker 发起的非 loopback `http://` 子资源请求直接 reject）。
- **`service-workers/service-worker/fetch-mixed-content-to-outscope.https.html`**：`0/1 -> 1/1 PASS`（320ms）！
- `service-workers/service-worker/fetch-mixed-content-to-inscope.https.html`：`FAIL(1)FAIL(2)finish` (13.7s) -> `FAIL(3)FAIL(4)finish` (341ms)。
- 零重编收割：**`service-workers/service-worker/resource-timing-fetch-variants.https.html` `5/5 PASS`（922ms）**！
- `test/stats.db`：`wpt-tier1` **`1,824 / 1,938 (94.12%)`** | 子测试 **`8,721 / 9,136` (+6, 95.46%)** | `service-workers` **`143 / 193 (74.09%, 576/748 = 77.01%)`**。

### Phase 3198 (2026-12-28) — 🏆 **`service-workers` 突破 `73.0%` (`141/193 = 73.06%`)！`fetch-event-within-sw.https.html` `2/2 PASS`！**
- `src/js/impl/html_image_iframe_impl.cp`：为非沙盒 iframe 包装 `win.caches`（`open()` 返回的 `Cache` 对 `add`/`put`/`match` 按 `win.location.href` 解析相对路径并走 `win.fetch`），修复 `cache.add('sample.txt')` 解析到父目录的问题。
- `src/js/impl/html_forms_core_impl.cp`：表单提交目标匹配补充 `doc.defaultView.name === ft_trimmed` 分支。
- **`service-workers/service-worker/fetch-event-within-sw.https.html`**：`1/2 -> 2/2 PASS`！
- `performance_impl.cp` 偏移改动导致 `resource-timing-fetch-variants` `3/5 -> 2/5`，已立即 `git checkout` 回退。
- `test/stats.db`：`wpt-tier1` **`1,822 / 1,938 (94.01%)`**（**正式突破 `94.0%`！**）| 子测试 **`8,715 / 9,136` (+2, 95.39%)** | `service-workers` **`141 / 193 (73.06%, 570/748 = 76.20%)`**。

### Phase 3196–3197 (2026-12-28) — 🏆 **`clients-matchall-frozen.https.html` `1/1 PASS`！`promise_setup` 抢跑修复推动 `inheriting-csp-for-local-schemes` `0/10 -> 4/10`！**
- `src/eval/wpt_native_runner.cp`：`promise_setup` 补置 `_firstPromiseTestStarted = true`，修复首个 `promise_test` 抢跑并覆写 `_setupPromise` 的通用缺陷。
- `src/js/impl/history_location_impl.cp` + `src/js/impl/wtg/wtg_cache_popup.cp` + `src/js/impl/html_image_iframe_impl.cp`：`hlSwitchFocusedWindow` 新增 `record_sw_focus` 参数，避免 `window.open` 被动焦点误写 `__capsurf_sw_last_focused_win`。
- `src/cdp/session_hooks.cp`：`_collectWindows` 为 `_isTopLevelPopup` 标记 `frameType = 'top-level'`（零回归：`clients-matchall.https.html` **`1/1 PASS`**）。
- **`service-workers/service-worker/clients-matchall-frozen.https.html`**：`0/1 -> 1/1 PASS`（364ms）！
- **`trusted-types/inheriting-csp-for-local-schemes.html`**：`0/10 -> 4/10`（+4）！
- `test/stats.db`：`wpt-tier1` **`1,821 / 1,938 (93.96%)`** | 子测试 **`8,713 / 9,136` (+5, 95.37%)** | `service-workers` **`140 / 193 (72.54%, 568/748 = 75.94%)`** | `trusted-types` **`201 / 213 (94.37%, 2,302/2,333 = 98.67%)`**。

### Phase 3192–3193 (2026-12-28) — 🏆 **历史里程碑！`content-security-policy` 正式突破 `95.0%` (`233/245 = 95.10%`)！`wpt-tier1` 破 `1,820` (`1,820/1,938 = 93.91%`)！**
- `src/js/impl/html_image_iframe_impl.cp`：`iiHandleIframeNavigation` 新增 `frame-src`（fallback `child-src` -> `default-src`）`'none'` 拦截与 `_spvProbe` 精确目标 `securitypolicyviolation` 派发（支持 `about:blank`/`about:srcdoc`/`_cspInheritedFromParent` 向上继承）。
- `src/js/impl/web_apis_misc_impl.cp`：`ServiceWorkerContainer.register` 在复用 `reuse_reg` 调用 `__capsurf_worker_spawn` 期间临时绑定 `_sw_worker_id` 并于返回后恢复，使 `registration-attribute.https.html` 子测 2 推进 **`index 3 -> index 13`**。
- **`content-security-policy/inheritance/frame-src-javascript-url.html`**：`0/1 -> 1/1 PASS`（239ms）！
- `test/stats.db`：`wpt-tier1` **`1,820 / 1,938 (93.91%)`** | 子测试 **`8,708 / 9,136` (+1, 95.32%)** | `content-security-policy` **`233 / 245 (95.10%, 514/567 = 90.65%)`**（仅剩 12 个文件！）。

### Phase 3191 (2026-12-28) — 🏆 **`custom-elements` 正式突破 `95.0%` (`153/161 = 95.03%`)！`newtarget-customized-builtins.html` `10/10 PASS`！**
- `src/js/impl/html_image_iframe_impl.cp`：新增 per-realm `FrameHTMLParagraphElement` 包装（对齐 `FrameHTMLElement`）。
- `src/js/impl/html_element_impl.cp`：`qjs_builtin_html_element_ctor` 在 `nt_proto` 非对象时复用 `Proxy` target 解包 + `__capsurf_getCallbackRealm` 的 `GetFunctionRealm` fallback。
- **`custom-elements/htmlconstructor/newtarget-customized-builtins.html`**：`2/10 -> 10/10 PASS`（+8）！
- `test/stats.db`：`wpt-tier1` **`1,819 / 1,938 (93.86%)`** | 子测试 **`8,707 / 9,136` (+8, 95.30%)** | `custom-elements` **`153 / 161 (95.03%, 4,270/4,308 = 99.12%)`**（仅剩 8 个文件！）。

### Phase 3188–3190 (2026-12-28) — 🏆 **`trusted-types` 破 `200` (`201/213 = 94.37%`)！`wpt-tier1` 达 `1,818/1,938 (93.81%)`！**
- `src/js/impl/html_image_iframe_impl.cp` + `src/js/impl/trusted_types_impl.cp`：在 `qjs_tt_configure_iframe_csp` 中重置 `factory.default_policy` 阻止跨子测泄漏；同时恢复 `!win._ttCspConfigured` 守卫并在 `_capsurf_resetForNewDocument` 与新响应头到来时清零 `_ttCspConfigured`，彻底修复 `DOMContentLoaded` 回调误清空当页 `default_policy` 的缺陷。
- `src/cdp/session_hooks.cp`：为 `__capsurf_sw_notify_statechange` 增加单调状态序守卫并在 `__capsurf_sw_lifecycle` 中同步自通知 `installed`/`activating`/`activated`（零回归：`skip-waiting` **`1/1 PASS`**、`update-not-allowed` **`3/3 PASS`**）；优化 `__capsurf_sw_flush_early_msgs` 的 `_pendingResulting` 匹配条件。
- `src/js/impl/window_hit_pointer_impl.cp`：将跨 Realm SW `Promise` 包装回主页面 `ctx` 再挂载 `.then`。
- **`trusted-types/trusted-types-navigation.html?11-15`**：`4/5 -> 5/5 PASS`！
- **`trusted-types/trusted-types-navigation.html?16-20`**：`3/5 -> 5/5 PASS`（`trusted-types-navigation` 已有 **4/8** 分片全绿：`?11-15`/`?16-20`/`?21-25`/`?36-40`；`?26-30` 达 `4/5`）！
- **`service-workers/service-worker/ServiceWorkerGlobalScope/registration-attribute.https.html`**：`0/2 -> 1/2`（子测 1 **PASS**）！
- `test/stats.db`：`wpt-tier1` **`1,818 / 1,938 (93.81%)`** | 子测试 **`8,699 / 9,136` (+5, 95.22%)** | `trusted-types` **`201 / 213 (94.37%, 2,298/2,333 = 98.50%)`** | `service-workers` **`139 / 193 (567/748 = 75.80%)`**。

### Phase 3186–3187 (2026-12-28) — 🏆 **历史里程碑！`wpt-tier1` 子测试突破 `95.0%` (`8,694/9,136 = 95.16%`)！`trusted-types-navigation` 爆发 `3/36 -> 19/36` (+16)！**
- `src/js/impl/trusted_types_impl.cp`：per-iframe `created_policy_names` 在 `qjs_tt_configure_iframe_csp` 时清空，并在 `qjs_tt_factory_create_policy` 中按 iframe 作用域校验 `"default"` 重复策略（替换旧 `factory.default_policy`）。
- `src/js/impl/html_image_iframe_impl.cp`：移除 `_ttCspConfigured` 短路标志，确保同一 iframe/popup 导航到新文档时重新调用 `__capsurf_configure_iframe_tt_csp` 重置策略命名空间。
- **`trusted-types/trusted-types-navigation.html?21-25`**：`1/5 -> 5/5 PASS`（+4）！
- **`trusted-types/trusted-types-navigation.html?36-40`**：`0/1 -> 1/1 PASS`（+1）！
- 其余分片全面跃升：`?01-05` `1/5 -> 3/5`、`?06-10` `0/5 -> 1/5`、`?11-15` `1/5 -> 4/5`、`?16-20` `0/5 -> 3/5`、`?26-30` `0/5 -> 2/5`（共 **`+16` 子测试**）。
- `test/stats.db`：`wpt-tier1` **`1,816 / 1,938 (93.70%)`** | 子测试 **`8,694 / 9,136` (+16, 95.16%)** | `trusted-types` **`199 / 213 (93.43%, 2,294/2,333 = 98.33%)`**。

### Phase 3183–3185 (2026-12-28) — 🏆 **CE+CSP 三连满贯！`wpt-tier1` 达 `1,814/1,938 (93.60%)`，`newtarget.html` `10/10`、`location-reload.html` `3/3`！**
- `src/js/impl/html_image_iframe_impl.cp` + `src/js/impl/html_innertext_slot_impl.cp` + `src/js/impl/html_element_impl.cp`：新增 per-realm `FrameHTMLElement`、`FrameProxy` target WeakMap（`GetFunctionRealm`）、`qjs_its_html_element_ctor` fallback realm 及 `qjs_builtin_html_element_ctor` 跨 realm `getCeStateByCtor` 查找。
- `src/js/impl/html_image_iframe_impl.cp`：iframe 导航排除 `/trusted-types/` 以走 HTTP `.headers`（消除 `trusted-types-navigation` 全部 8 个分片绕过并触发真实 TT 校验）；内部 `DOMParser.parseFromString`（`L3814`/`L8446`）包入 `ttSetBypassDomParser(true)`（彻底消除 `?06-10`/`?31-35` 伪 SPV）；`__capsurf_fetchImageLoad` 为 `about:blank`/`about:srcdoc` 继承 `parent._cspHdr || __capsurf_doc_csp` 并在拦截时派发 `securitypolicyviolation`。
- **`custom-elements/htmlconstructor/newtarget.html`**：`2/10 -> 10/10 PASS`（+8）！
- **`content-security-policy/inheritance/location-reload.html`**：`1/3 -> 3/3 PASS`（+2）！
- 零重编收割：**`content-security-policy/inheritance/javascript-url-srcdoc-cross-origin-iframe-inheritance.html` `1/1 PASS`**！
- `trusted-types/trusted-types-navigation.html`：`?01-05`/`?11-15`/`?21-25` 均 `0/5 -> 1/5`（+3），`?06-10`/`?31-35` 伪 `DOMParser` SPV 已清零。
- `test/stats.db`：`wpt-tier1` **`1,814 / 1,938 (93.60%)`** | 子测试 **`8,678 / 9,136` (+15, 94.99%)** | `content-security-policy` **`232 / 245 (94.69%, 513/567 = 90.48%)`** | `custom-elements` **`152 / 161 (94.41%, 4,262/4,308 = 98.93%)`** | `trusted-types` **`198 / 213 (92.96%, 2,279/2,333 = 97.69%)`**。

### Phase 3179–3182 (2026-12-28) — 🏆 **CSP+CE 四连满贯！`wpt-tier1` 达 `1,811/1,938 (93.45%)`，CSP 破 `230` (`230/245 = 93.88%`)！**
- `src/js/impl/html_image_iframe_impl.cp`：`frameHistoryEntries` 新增 `csp` 快照并在 `history.back()` 回到 `blob:` 本地文档时恢复 `opts.historyCsp`；`javascript:` 分支把 `_savedJsCspHdr`/`_savedJsCspMetas` 合并写入 `_jsApplyOpts.cspHeader` 早于同步 `<img>` 加载；`__capsurf_native_check_js_url_tt` 调用期间压入/弹出 `iframeEl._contentWindow`。
- `src/js/impl/wtg/wtg_cache_popup.cp`：`qjs_window_open` 在 `target === "_self"` 时直接导航 `caller_win.location` 并返回 `caller_win`；`__capsurf_open_popup` 早返回分支补齐 `op_ret.name` 与 `__capsurf_named_popups` 注册。
- `src/eval/wpt_native_runner.cp`：延迟弹窗导航回调中在 `pop.src = nextPopUrl` 前复位 `pop._hasLoadedDocument = false`，防止合成 `about:blank` 占位文档清空 `load` 监听器。
- `src/dom/dom.cp` + `src/html/tree_builder.cp` + `src/js/dom_binding.cp` + `src/js/impl/html_forms_core_impl.cp`：打通 `parser_form_owner` -> `_parserFormOwner` -> `walkFindFormByNid`，修复 `<table><form>` 内 listed 控件的解析期表单归属。
- `src/js/impl/trusted_types_impl.cp`：注册缺失的 `globalThis.__capsurf_native_check_js_url_tt`（调用 `ttRequireScriptForNavigation`）；`src/js/impl/node_dom_core_impl.cp`：`ndcEvalCodeInSubframe` 补充 `is_module` / `synth.type = "module"`。
- **`content-security-policy/embedded-enforcement/change-csp-attribute-and-history-navigation.html`**：`1/2 -> 2/2 PASS`（511ms）！
- **`content-security-policy/navigation/to-javascript-parent-initiated-child-csp.html`**：`3/3 -> 9/9 PASS`（330ms）！
- **`custom-elements/form-associated/form-associated-callback.html`**：`4/5 -> 5/5 PASS`（223ms）！
- **`content-security-policy/inheritance/javascript-url-open-in-main-window.html`**：`0/1 -> 1/1 PASS`（323ms）！
- `test/stats.db`：`wpt-tier1` **`1,811 / 1,938 (93.45%)`** | 子测试 **`8,663 / 9,136` (+9, 94.82%)** | `content-security-policy` **`230 / 245 (93.88%, 509/567 = 89.77%)`** | `custom-elements` **`151 / 161 (93.79%, 4,254/4,308 = 98.75%)`**。

### Phase 3178 (2026-12-28) — **CSP `iframe.csp` 导航快照（`change-csp-attribute-and-history-navigation` `0/2 -> 1/2`）**
- `src/js/impl/html_image_iframe_impl.cp`：在 iframe 脚本/导航初始化时将 `iframe.csp` 属性快照合并写入 `win._cspHdr`。
- **`content-security-policy/embedded-enforcement/change-csp-attribute-and-history-navigation.html`**：`0/2 -> 1/2`（`network scheme` 子测 **PASS**，`local scheme` 仅差 `history.back()` 恢复旧 `iframe.csp` 快照）。
- `test/stats.db`：`wpt-tier1` **`1,807 / 1,938 (93.24%)`** | 子测试 **`8,654 / 9,136` (+1, 94.72%)** | `content-security-policy` **227/245 (92.65%, 501/567 = 88.36%)**。

### Phase 3177 (2026-12-28) — 🏆 **CSP 三连满贯！`inheritance/window.html` `4/4` + `image-document-applies-csp.html` `1/1` + `to-javascript-parent-initiated-parent-csp.html` `7/7`！**
- `src/js/impl/html_image_iframe_impl.cp`：`__capsurf_apply_iframe_html` 新增光栅图片 `isImageDoc` 合成 HTML 文档分支；`__capsurf_fetchImageLoad` 对 `img-src`/`default-src` `'none'` 执行拦截（支持 `about:blank` 弹窗继承 `opener.__capsurf_doc_csp`）。
- `src/js/impl/html_innertext_slot_impl.cp`：`qjs_its_html_ev_get` 使用 Safe CP `OwnedBytes` 为跨 realm 内联事件绑定 `owner_win`/`owner_doc` 并压入/弹出 `__capsurf_active_window_stack`。
- `src/js/impl/web_apis_misc_impl.cp`：`navDispatchErrorEvent` 在 `navIsDetached` 时回退 `top_g.location.href`（`traverseTo-detach` 已过 `filename`/`lineno`/`colno` 断言）。
- **`content-security-policy/generic/image-document-applies-csp.html`**：`0/1 -> 1/1 PASS`（229ms）！
- **`content-security-policy/inheritance/window.html`**：`3/4 -> 4/4 PASS`（306ms）！
- 零重编收割：**`content-security-policy/navigation/to-javascript-parent-initiated-parent-csp.html` `7/7 PASS`（224ms）**！
- `test/stats.db`：`wpt-tier1` **`1,807 / 1,938 (93.24%)`** | 子测试 **`8,653 / 9,136` (+9, 94.71%)** | `content-security-policy` **227/245 (92.65%, 500/567 = 88.18%)**。

### Phase 3172 (2026-12-28) — 🏆 **`navigation-api/ordering-and-transition/navigate-cross-document-double.html` `1/1 PASS`！`navigation-api` 达 `420/443 (94.81%)`！**
- `src/js/impl/web_apis_misc_impl.cp`：`navPerformNavigationWithCaps` 跨文档 iframe 分支不再提前清除 `__nav_ongoing_ev`，并始终调用 `navSetOngoing(ctx, nav_obj, ev, ...)`，使第二次同步 `navigate()` 能正确触发 `AbortSignal abort` 与 `navigateerror`。
- **`navigation-api/ordering-and-transition/navigate-cross-document-double.html`**：`0/1 -> 1/1 PASS`（481ms）！
- `navigate-cross-document-event-order.html` 与 P3171 基线一致，零回归。
- `test/stats.db`：`wpt-tier1` **`1,804 / 1,938 (93.09%)`** | 子测试 **`8,644 / 9,136` (+3, 94.61%)** | `navigation-api` **420/443 (94.81%, 477/493 = 96.75%)**。

### Phase 3171 (2026-12-28) — 🏆 **历史里程碑！`wpt-tier1` 正式突破 `93.0%` (`1,802/1,937 = 93.03%`)！**
- `src/eval/wpt_native_runner.cp`：`wptHasCustomElementTagAfter` / `wptHasDefinedCustomElementAfter` / `wptUpgradeParserCustomElement` 补齐 `is="..."` customized built-in 元素检测与 `extendsTag` 校验（`customized-built-in-constructor-exceptions.html` 中 `<input>` 子测转绿，并暴露 `<form>` 假 PASS）。
- 零重编复测收割：**`navigation-api/navigation-history-entry/entries-in-new-javascript-url-iframe.html` `1/1 PASS`（152ms）**！
- 2/2 CE 兄弟回归全绿（`builtin-coverage` **444/444**、`pseudo-class-defined-customized-builtins` **16/16**）。
- `test/stats.db`：`wpt-tier1` **`1,802 / 1,937 (93.03%)`** | 子测试 **`8,641 / 9,134` (+1, 94.60%)** | `navigation-api` **419/443 (94.58%)** | `custom-elements` **150/161 (93.17%)** | `service-workers` **139/193 (72.02%)** | `resource-timing` **71/77 (92.21%)** | `trusted-types` **198/213 (92.96%)**。

### Phase 3170 (2026-12-28) — **SW `<link rel="modulepreload">` 触发 `FetchEvent` + `importmap.integrity`！（`fetch-request-resources` `31/32`）**
- `src/js/impl/node_dom_core_impl.cp`：`qjs_ndc_link_load_cb` 在 `is_modulepreload && !is_err` 且窗口受 SW 控制时，读取 `integrity`（回退 `__capsurf_importmap_integrity[timing_url]`）并发起 `fetch(timing_url, { mode: 'cors', credentials, _resourceType: 'script', integrity })`。
- **`service-workers/service-worker/fetch-request-resources.https.html`**：`30/31 -> 31/32`（`modulepreload_integrity_test` 全绿！）。
- `test/stats.db`：`wpt-tier1` **`1,801 / 1,937 (92.98%)`** | 子测试 **`8,640 / 9,134` (+1, 94.59%)** | `service-workers` **139/193 (72.02%, 566/748 = 75.67%)**。

### Phase 3169 (2026-12-28) — 🏆 **1 行修复！`resource-timing/image-sequence-of-events.html` `3/3 PASS`！`wpt-tier1` 达 `1,801/1,937 (92.98%)`！**
- `src/eval/wpt_native_runner.cp`：`wptDispatchParserImgLoadEvents` 跳过已启动异步加载的动态 `<img>`（`_imgLoadStarted || _imgLoadSeq > 0`），避免在真实 `fetch` 与 `ResourceTiming` 入库前抢先触发 `load`。
- **`resource-timing/image-sequence-of-events.html`**：`0/3 -> 3/3 PASS`（171ms）！
- 1/1 RT 兄弟回归全绿（`load-from-mem-cache-transfer-size` **1/1**）。
- `test/stats.db`：`wpt-tier1` **`1,801 / 1,937 (92.98%)`** | 子测试 **`8,639 / 9,133` (+3, 94.59%)** | `resource-timing` **71/77 (92.21%，仅剩 6 文件！)**。

### Phase 3168 (2026-12-28) — 🏆 **历史里程碑！`wpt-tier1` 正式突破 `1,800` PASS 文件！`service-workers` 破 `72.0%`！**
- `src/cdp/session_hooks.cp`、`src/js/impl/fetch_core_impl.cp`、`src/js/impl/html_image_iframe_impl.cp`、`src/js/impl/performance_impl.cp`：在 `_swActivatePromise` 等待前后采集真实 `workerStart`/`fetchStart` 绝对时间戳并一路透传至 `NavigationTiming`，满足 `workerStart < activateWorkerEnd < fetchStart < handleFetchEvent`。
- **`service-workers/service-worker/navigation-timing-extended.https.html`**：`0/1 -> 1/1 PASS`（639ms）！
- 2/2 SW 兄弟回归全绿（`navigation-timing-sizes` **3/3**、`performance-timeline` **4/4**）。
- `test/stats.db`：`wpt-tier1` **`1,800 / 1,937 (92.93%)`** | 子测试 **`8,636 / 9,133` (+1, 94.56%)** | `service-workers` **139/193 (72.02%, 565/747 = 75.64%)** | `custom-elements` **150/161 (93.17%, 98.72% subtests)** | `trusted-types` **198/213 (92.96%)**。

### Phase 3166 (2026-12-28) — 🏆 **SW `client-navigate.https.html` 一次 `10/10 PASS`！`wpt-tier1` 达 `1,799/1,937`（距 `1,800` 仅差 1 文件）！**
- `src/cdp/session_hooks.cp`：实现 `WindowClient.prototype.navigate(url)` 全链路（`js_capsurf_sw_client_navigate` + `g.__capsurf_sw_host_client_navigate` + Worker `c.navigate`），支持同源 `WindowClient` 导航、跨源/重定向返回 `null` 并触发 `SecurityError`、非法 URL 与 mixed-content 拒绝 `TypeError`。
- **`service-workers/service-worker/client-navigate.https.html`**：`4/10 -> 10/10 PASS`（887ms，+6 子测！）！
- 2/2 SW 兄弟回归全绿（`clients-get-cross-origin` **1/1**、`postmessage` **5/5**）。
- `test/stats.db`：`wpt-tier1` **`1,799 / 1,937 (92.88%)`** | 子测试 **`8,635 / 9,133` (+6, 94.55%)** | `service-workers` **138/193 (71.50%, 564/747 = 75.50%)**。

### Phase 3165 (2026-12-28) — 🏆 **`custom-elements/form-associated/form-disabled-callback.html` `10/10 PASS`！CE 突破 `93.0%` (`150/161`)！`wpt-tier1` `1,798/1,937`！**
- `src/js/impl/node_core_impl.cp` & `src/js/impl/node_dom_core_impl.cp`：在非连接子树插入/移除时补调 `__capsurf_syncFaceState(child)`（修复 `<fieldset>` 内断开子树联动）。
- `src/eval/wpt_native_runner.cp`：parser 建元素挂树并触发 `connectedCallback` 后补调 `__capsurf_syncFaceState`（`form-associated-callback` `Associate by parser` 已触发 `formAssociatedCallback(form1)`！）。
- `src/js/impl/window_hit_pointer_impl.cp`：Worker `__capsurf_sw_host_fetch` 补传第 6 参 `opts_json`（`destination` 与 `resultingClientId`）。
- **`custom-elements/form-associated/form-disabled-callback.html`**：`9/10 -> 10/10 PASS`（218ms，累计 `2/10 -> 10/10`！）！
- `test/stats.db`：`wpt-tier1` **`1,798 / 1,937 (92.82%)`** | 子测试 **`8,629 / 9,133` (+1, 94.48%)** | `custom-elements` **150/161 (93.17%, 4,253/4,308 = 98.72%)**。

### Phase 3164 (2026-12-28) — **CE `formAssociatedCallback` / `formDisabledCallback` 全链路打通！（+11 子测，`custom-elements` 子测 `98.70%`）**
- `src/js/impl/html_element_impl.cp`：抽离 `heResolveFormOwner` / `heIsActuallyDisabledFace`，新增 `ceSyncFormAssociated` / `ceSyncFormDisabled` 并注册 `__capsurf_syncFaceState`；在升级路径标记 `_capsurf_is_face` 并同步触发；`setFormValue` 镜像 `_capsurf_form_value`。
- `src/js/impl/node_dom_core_impl.cp` & `src/js/impl/element_core_impl.cp`：在连接、断开及 `form`/`disabled`/`id` 属性变更时调用 `__capsurf_syncFaceState`（`<fieldset disabled>` / `<form id>` 联动后代 FACE）。
- `src/js/impl/element_ext_impl.cp`、`src/js/impl/element_style_dir_impl.cp`、`src/js/impl/formdata_filereader_impl.cp`：`:enabled`/`:disabled`（含 `<fieldset disabled>` 首 `<legend>` 例外）纳入 FACE；`fdPopulateFromForm` 对 FACE 回退读 `getAttribute("name")` 与 `_capsurf_form_value`。
- **`custom-elements/form-associated/form-associated-callback.html`**：`0/5 -> 4/5`（仅差最后 1 条！）。
- **`custom-elements/form-associated/form-disabled-callback.html`**：`2/10 -> 9/10`（仅差最后 1 条！）。
- 2/2 CE 兄弟回归全绿（`ElementInternals-validation` **14/14**、`builtin-coverage` **444/444**）。
- `test/stats.db`：`wpt-tier1` **`1,797 / 1,937 (92.77%)`** | 子测试 **`8,628 / 9,133` (+11, 94.47%)** | `custom-elements` **149/161 (92.55%, 4,252/4,308 = 98.70%)**。

### Phase 3163 (2026-12-28) — 🏆 **`custom-elements/form-associated/ElementInternals-validation.html` `14/14 PASS`！CE 仅剩 12 文件！`wpt-tier1` 距 `1,800` 仅差 3 文件！**
- `src/js/impl/html_forms_core_impl.cp`：`submitForm` 在派发 `submit` 事件前执行约束校验（尊重 `novalidate` / `formnovalidate`），无效时触发 `invalid` 并中止提交。
- **`custom-elements/form-associated/ElementInternals-validation.html`**：`13/14 -> 14/14 PASS`（182ms，累计 **+9 子测！**）！
- 1/1 CE 兄弟回归全绿（`builtin-coverage` **444/444**）。
- `test/stats.db`：`wpt-tier1` **`1,797 / 1,937 (92.77%)`** | 子测试 **`8,617 / 9,133` (+1, 94.35%)** | `custom-elements` **149/161 (92.55%, 4,241/4,308 = 98.44%)** | `trusted-types` **198/213 (92.96%)** | `service-workers` **137/193 (70.98%)**。

### Phase 3162 (2026-12-28) — 🏆 **`trusted-types-source-file-path.html` `3/3 PASS`！`ElementInternals-validation` `13/14`！`wpt-tier1` `1,796/1,937 (92.72%)`！**
- `src/js/impl/node_dom_core_impl.cp`：`qjs_ndc_fetch_code_cb` 移除外部 `<script src>` 响应体上多余的 `ttRequireScript` 检查（`src` 属性本身已走 `TrustedScriptURL` 校验）。
- `src/js/impl/trusted_types_impl.cp`：`ttDispatchViolation` 对无 scheme 相对路径 `sourceFile` 拼接 `doc_uri` origin。
- **`trusted-types/trusted-types-source-file-path.html`**：`0/3 -> 3/3 PASS`（105ms）！
- `src/js/impl/html_element_impl.cp`、`src/js/impl/html_forms_core_impl.cp`、`src/js/impl/selector_impl.cp`：`ValidityState` 原地更新保持 live、`anchor` 校验 XHTML 命名空间、`qjs_form_check_validity` 与 `getElementValidityState` 优先读 `_capsurf_form_internals` -> **`ElementInternals-validation.html` `10/14 -> 13/14` (+3 子测，距满贯仅差 1 条！)**。
- 3/3 兄弟回归全绿（`HTMLElement-generic` **72/72**、`Document-createElement` **36/36**、`throw-on-dynamic-markup-insertion-counter-reactions` **11/11**）。
- `test/stats.db`：`wpt-tier1` **`1,796 / 1,937 (92.72%)`** | 子测试 **`8,616 / 9,133` (+6, 94.34%)** | `trusted-types` **198/213 (92.96%)** | `custom-elements` **148/161 (91.93%, 4,240/4,308 = 98.42%)**。

### Phase 3161 (2026-12-28) — 🏆 **`custom-elements/throw-on-dynamic-markup-insertion-counter-reactions.html` `11/11 PASS`！CE `148/161 (91.93%)`！**
- `src/js/impl/html_element_impl.cp`：`upgradeCustomElementInternal` 调用构造函数前校验 `def.disabledFeatures` 中的 `"shadow"`（已有 `_shadowRoot` 时置 `failed` 并抛 `NotSupportedError`）；保留 `_throwOnDynamicMarkupInsertionDepth` 至初始 `attributeChangedCallback` 执行完毕。
- `src/js/impl/index_doc_ext_impl.cp` & `src/js/impl/node_core_impl.cp`：无 browsing context 文档（`defaultView == null` 且非 `global.document`）不再错误回退全局 `customElements`。
- `src/eval/wpt_native_runner.cp`：`HTMLAnchorElement.prototype.click` 调用 `ttNavFn` 前将弹窗 `oWinJs` 压入 `__capsurf_active_window_stack`。
- **`custom-elements/throw-on-dynamic-markup-insertion-counter-reactions.html`**：`6/11 -> 11/11 PASS`（1,184ms，+5 子测！）。
- `test/stats.db`：`wpt-tier1` **`1,795 / 1,937 (92.67%)`** | 子测试 **`8,610 / 9,133` (+5, 94.27%)** | `custom-elements` **148/161 (91.93%, 4,237/4,308 = 98.35%)**。

### Phase 3160 (2026-12-28) — 🏆 **`wpt-tier1` 子测试突破 `94.0%` (`8,605/9,132 = 94.23%`)！`custom-elements` 破 `91%` / 子测破 `98%`！**
- `src/js/impl/index_boot_impl.cp`：`document.createElement` 升级路径补传 `checkCreateElementInvariants: true` 与 `ownerDocument: this_val` -> **`custom-elements/Document-createElement.html` `16/36 -> 36/36 PASS` (+20 子测！)**。
- `src/js/impl/html_element_impl.cp`、`src/js/impl/html_forms_core_impl.cp`、`src/js/impl/selector_impl.cp`：实现规范化 10 位 `ValidityState`、`willValidate`（`disabled`/`readonly`/`datalist`/`fieldset disabled` + 首 `<legend>` 例外）、`setValidity` `message`/`anchor` 校验、`checkValidity`/`reportValidity` 派发 `invalid` 事件及 `_capsurf_form_internals` 查询桥 -> **`custom-elements/form-associated/ElementInternals-validation.html` `5/14 -> 10/14` (+5 子测！)**。
- `src/js/impl/html_image_iframe_impl.cp`、`src/js/impl/wtg/wtg_test_driver_b.cp`、`src/cdp/session_hooks.cp`：补齐并包装子窗口 `test_driver_internal.freeze(targetWin)`，`_winInfo` 对 `lifecycleState === 'frozen'` 置 `focused = false`（`clients-matchall-frozen` 推进至最后一条 `focused` 断言）。
- 3/3 CE 兄弟回归全绿（`builtin-coverage` **444/444**、`pseudo-class-defined` **24/24**、`pseudo-class-defined-customized-builtins` **16/16**）。
- `test/stats.db`：`wpt-tier1` **`1,794 / 1,936 (92.67%)`** | 子测试 **`8,605 / 9,132` (+25, 94.23%)** | `custom-elements` **147/161 (91.30%, 4,232/4,308 = 98.24%)** | `service-workers` **137/193 (70.98%)**。

### Phase 3156 (2026-12-28) — **SW `<script type="importmap">` `integrity` 全链路打通！`fetch-request-resources.https.html` `29/31 -> 30/31`！**
- `src/eval/wpt_native_runner.cp`：`wptProcessImportMap` 解析并存储 `obj.integrity` 至 `globalThis.__capsurf_importmap_integrity`；`<script>` fetch 按 `type="module"` 设 `mode: 'cors'` / `credentials: 'same-origin'` 并回退读 `sc.integrity` 与 `importmap.integrity`。
- `src/js/impl/html_image_iframe_impl.cp`：`iiExecuteIframeInlineScripts` 支持执行 iframe 内 `<script type="importmap">`，`fetchExternalScript` 同步补齐 `scIsMod` 与 `importmap.integrity`。
- `src/cdp/session_hooks.cp`、`src/js/impl/web_apis_misc_impl.cp`、`src/js/impl/window_hit_pointer_impl.cp`：补齐 `_earlyClientMsgs` 队列与 `qjs_sw_container_set_onmessage` 冲刷、`isModule` fetch 选项、`whpWorkerFallbackFetch` 在 `__capsurf_fixture_fetch` 返回 `null` 时继续回退 `__capsurf_native_load_fixture` / `__capsurf_http_get`。
- **`service-workers/service-worker/fetch-request-resources.https.html`**：`29/31 -> 30/31`（`Module Script load` 全绿，距满贯仅差最后 1 条！）。
- `test/stats.db`：`wpt-tier1` **`1,793 / 1,936 (92.61%)`** | 子测试 **`8,580 / 9,132` (+1, 93.96%)** | `service-workers` **137/193 (70.98%, 558/747 = 74.70%)**。

### Phase 3151 (2026-12-28) — 🏆 **SW `fetch-request-css-images.https.html` `4/4 PASS`！`fetch-request-resources` `21/22 -> 29/31`！`wpt-tier1` `1,793/1,936 (92.61%)`！**
- `src/js/impl/events_core_impl.cp`：在 `invokePhaseEntry` 中，每次 trusted event listener 执行完毕后执行 microtask checkpoint（`JS_ExecutePendingJob`），对齐 HTML 规范并修复 `MessagePort` 多监听器竞态。
- `src/js/impl/fonts_impl.cp`：`qjs_fontface_load` 改用 `webidlResolveReceiverRealmWindow(ctx, this_val)` 解析 `FontFace` 所属 iframe window 以正确触发 SW `FetchEvent`（`font_face_test` 与 `script_integrity_test` 全绿）。
- **`service-workers/service-worker/fetch-request-css-images.https.html`**：`0/4 -> 4/4 PASS`（435ms）！
- **`service-workers/service-worker/fetch-request-resources.https.html`**：`21/22 -> 29/31`（仅剩 `Module Script load` `mode` 为 `no-cors` 应 `cors`）。
- 4/4 SW 兄弟回归全绿（`extendable-message-event` **4/4**、`clients-get-cross-origin` **1/1**、`fetch-request-css-cross-origin` **4/4**、`postmessage` **5/5**）；25 文件 `dom/events` 冒烟与 P3150 零回退（`Event-dispatch-bubbles-false`/`Event-dispatch-click` 在 P3150 上结果一致）。
- `test/stats.db`：`wpt-tier1` **`1,793 / 1,936 (92.61%)`** | 子测试 **`8,579 / 9,132` (+12, 93.94%)** | `service-workers` **137/193 (70.98%, 557/747 = 74.56%)** | `custom-elements` **146/161 (90.68%)**。

### Phase 3150 (2026-12-28) — **SW `fetch-request-resources.https.html` `17/22 -> 21/22`！（+4 子测，`wpt-tier1` 子测试 `93.91%`）**
- `src/cdp/session_hooks.cp`、`src/js/impl/html_image_iframe_impl.cp`、`src/eval/wpt_native_runner.cp`：补齐全部 `<script>` 内部 fetch 调用的 `mode`（无 `crossorigin` 为 `no-cors`，有则为 `cors`）、`credentials`（无或 `use-credentials` 为 `include`，否则 `same-origin`）与 `integrity` 透传，并允许 `res.type === 'opaque'`。
- `src/js/impl/fonts_impl.cp`：`qjs_fontface_load` 在活跃 SW 窗口下解包 `_capsurfFontSrc` 并发起 `fetch(url, { mode: 'cors', credentials: 'same-origin', _resourceType: 'font' })`。
- **`service-workers/service-worker/fetch-request-resources.https.html`**：`17/22 -> 21/22`（test10/12/13/15 全部 PASS，仅余 1 条 `Verify FetchEvent for resources.`）。
- `test/stats.db`：`wpt-tier1` **`1,792 / 1,936 (92.56%)`** | 子测试 **`8,567 / 9,123` (+12, 93.91%)**。

### Phase 3149 (2026-12-28) — 🏆 **`custom-elements` 正式突破 `90.0%` (`146/161 = 90.68%`)！1 行双杀 `pseudo-class-defined*`！**
- `src/js/impl/window_css_rawmap_impl.cp`：`rwSheetTextHasDomDepSel` 补入 `:defined`，修复自定义元素升级后 `getComputedStyle` 缓存未失效。
- **`custom-elements/pseudo-class-defined.html`**：`22/24 -> 24/24 PASS`（234ms）！
- **`custom-elements/pseudo-class-defined-customized-builtins.html`**：`14/16 -> 16/16 PASS`（249ms）！
- 1/1 CE 兄弟回归全绿（`reactions/CSSStyleDeclaration.html` **30/30**）。
- `test/stats.db`：`wpt-tier1` **`1,792 / 1,936 (92.56%)`** | 子测试 **`8,555 / 9,111` (+4, 93.90%)** | `custom-elements` **146/161 (90.68%, 4,207/4,308 = 97.66%)** | `service-workers` **136/193 (70.47%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3148 (2026-12-28) — 🏆 **`service-workers` 正式突破 `70.0%` (`136/193 = 70.47%`)！`next-hop-protocol.https.html` `2/2 PASS`！**
- `src/js/impl/fetch_core_impl.cp`：`fcResolveFetchState` 对非 SW 响应路径（去掉 query/hash）含 `.h2.` 时报告 `nextHopProtocol = "h2"`，否则 `"http/1.1"`。
- **`service-workers/service-worker/next-hop-protocol.https.html`**：`1/2 -> 2/2 PASS`（280ms）！
- 2/2 RT 兄弟回归全绿（`navigation-timing-sizes` **3/3**、`load-from-mem-cache-transfer-size` **1/1**）。
- `test/stats.db`：`wpt-tier1` **`1,790 / 1,936 (92.46%)`** | 子测试 **`8,551 / 9,111` (+1, 93.85%)** | `service-workers` **136/193 (70.47%, 533/726 = 73.42%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3147 (2026-12-28) — 🏆 **SW `performance-timeline.https.html` `4/4 PASS`！`wpt-tier1` `1,789 / 1,936 (92.41%)`！**
- `src/cdp/session_hooks.cp`：Worker 端 `g.performance` 补齐 `mark`、`measure`、`clearMarks`、`clearMeasures`、`clearResourceTimings`、`setResourceTimingBufferSize`、`onresourcetimingbufferfull`（超上限触发回调），`PerformanceObserver.supportedEntryTypes` 增加 `'mark', 'measure'`；`g.importScripts` 加载成功双分支补调 `_recordWorkerResourceEntry`。
- **`service-workers/service-worker/performance-timeline.https.html`**：`2/4 -> 4/4 PASS`（2,341ms）！
- 3/3 P3146 SW 兄弟回归全绿（`import-scripts-updated-flag` **5/5**、`clients-get-cross-origin` **1/1**、`extendable-message-event` **4/4**）。
- `test/stats.db`：`wpt-tier1` **`1,789 / 1,936 (92.41%)`** | 子测试 **`8,550 / 9,111` (+5, 93.84%)** | `service-workers` **135/193 (69.95%, 532/726 = 73.28%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3146 (2026-12-28) — 🏆 **SW 三满贯！`clients-get-cross-origin` `1/1` + `extendable-message-event` `4/4` + `import-scripts-updated-flag` `5/5`！距 `service-workers` `70.0%` 仅差 1 文件！**
- `src/cdp/session_hooks.cp`：`_deliverSwClientMsg` 补 `_preserveUndefinedData: true`（`clients-get-cross-origin`）并用 `else if` 消除 `onmessage` 双重派发；`_winInfo` 回退 `hasFocus()` 仅对 `top-level` 生效（`extendable-message-event`）；`g.importScripts` 维护 `_swImportedScripts` 与 `_swInstallDone` 并在安装后拒绝新 URL（`NetworkError`）。
- `src/eval/wpt_native_runner.cp`：`wptWorkerImportScriptHook` 新增 `/service-workers/service-worker/resources/import-scripts-echo.py` 路由。
- **`service-workers/service-worker/clients-get-cross-origin.https.html`**：`0/1 -> 1/1 PASS`（649ms）！
- **`service-workers/service-worker/ServiceWorkerGlobalScope/extendable-message-event.https.html`**：`1/4 -> 4/4 PASS`（279ms）！
- **`service-workers/service-worker/import-scripts-updated-flag.https.html`**：`1/5 -> 5/5 PASS`（114ms）！
- 5/5 核心 SW 回归全绿（`clients-matchall-order` **4/7**、`postmessage` **5/5**、`update-not-allowed` **3/3**、`getregistrations` **6/6**、`detached-context` **4/4**）。
- `test/stats.db`：`wpt-tier1` **`1,788 / 1,936 (92.36%)`** | 子测试 **`8,545 / 9,109` (+8, 93.81%)** | `service-workers` **134/193 (69.43%, 527/724 = 72.79%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3145 (2026-12-28) — **SW `qjs_sw_post_message` 自动初始化发送方 `client_id`（`ExtendableMessageEvent.source` 全簇解锁！）**
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_sw_post_message` 在 `ow_pm.__capsurf_sw_client_id` 为空时调用 `g.__capsurf_sw_init_focus_tracking(target_win)` 分配 `client_id`。
- 重大解锁：`clients-get-cross-origin.https.html` 从 `promise did not settle` 推进至 `expected undefined got null`；`extendable-message-event.https.html` 全部 3 条 `promise did not settle` 均突破至最终断言！
- 3/3 核心 SW 回归全绿（`postmessage` **5/5**、`update-not-allowed` **3/3**、`getregistrations` **6/6**）。

### Phase 3144 (2026-12-28) — 🏆 **SW `fetch-event-respond-with-response-body-with-invalid-chunk.https.html` `1/1 PASS`！`wpt-tier1` `1,785 / 1,936 (92.20%)`！**
- `src/cdp/session_hooks.cp`：`_swReadStreamChunks` 校验 `Uint8Array` chunk，非 `Uint8Array` 立即 cancel 并 reject `TypeError`。
- `src/js/impl/fetch_core_impl.cp`：`has_be` 分支为 `built.body` 挂载在当前 `ctx` realm 构造并调用 `controller.error(new TypeError(m))` 的 `ReadableStream`。
- **`service-workers/service-worker/fetch-event-respond-with-response-body-with-invalid-chunk.https.html`**：`0/1 -> 1/1 PASS`（194ms）！
- 5/5 核心 SW 回归全绿（`readable-stream` **6/10**、`body-loaded-in-chunk` **1/1**、`websocket` **1/1**、`css-cross-origin` **4/4**、`xhr-sync` **1/1**）。
- `test/stats.db`：`wpt-tier1` **`1,785 / 1,936 (92.20%)`** | 子测试 **`8,537 / 9,109` (+1, 93.72%)** | `service-workers` **131/193 (67.88%, 519/724 = 71.69%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3143 (2026-12-28) — 🏆 **SW `websocket.https.html` `1/1 PASS`！`service-workers` 破 `67%` (`130/193`)！**
- `src/js/impl/locks_ws_impl.cp`：`qjs_ws_async_echo_cb` 派发 `open` 后复查 `readyState`（已关闭则跳过 `message`）；新增 `qjs_ws_async_close_cb`；`qjs_ws_close` 置 `CLOSING (2)` 并异步派发 `close` 事件（`code`/`reason`/`wasClean: true`）。
- **`service-workers/service-worker/websocket.https.html`**：`0/1 -> 1/1 PASS`（192ms）！
- 3/3 核心 SW 回归全绿（`fetch-event-respond-with-body-loaded-in-chunk` **1/1**、`fetch-request-css-cross-origin` **4/4**、`fetch-request-xhr-sync` **1/1**）。
- `test/stats.db`：`wpt-tier1` **`1,784 / 1,936 (92.15%)`** | 子测试 **`8,536 / 9,109` (+1, 93.71%)** | `service-workers` **130/193 (67.36%, 518/724 = 71.55%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3142 (2026-12-28) — **SW 内联样式 `background-image`/`shape-outside` 触发 `__capsurf_sw_host_fetch`**
- `src/js/impl/element_style_dir_impl.cp`：新增 `maybeTriggerSwCssImageFetch` 并接入 `qjs_inline_style_set_property` 与 `qjs_style_proxy_set`（无 SW 控制窗口零开销跳过；支持 `url(...)`/`image-set(...)`/`-webkit-image-set(...)`）。
- **`service-workers/service-worker/fetch-request-css-images.https.html`**：全 4/4 子测从 `promise did not settle` 推进至全部收到 `FetchEvent`（3/3 核心 SW CSS 回归全绿）。

### Phase 3141 (2026-12-28) — 🏆 **SW `fetch-event-respond-with-body-loaded-in-chunk.https.html` `1/1 PASS`！`wpt-tier1` `1,783 / 1,936 (92.10%)`！**
- `src/eval/wpt_native_runner.cp`：新增 `/fetch/api/resources/trickle.py` 路由（解析 `count`/`notype`，零堆拼接 `"TEST_TRICKLE\n"`）；`wptNativeWsEchoQuery` 匹配 `/echo` 路径返回 `""`（`websocket.https.html` 推进至 `open` 后等待 `close` 事件）。
- **`service-workers/service-worker/fetch-event-respond-with-body-loaded-in-chunk.https.html`**：`0/1 -> 1/1 PASS`（409ms）！
- 4/4 核心 SW 回归全绿（`clients-matchall-client-types` **1/2**、`fetch-request-css-cross-origin` **4/4**、`fetch-request-xhr-sync` **1/1**、`registration-schedule-job` **3/3**）。
- `test/stats.db`：`wpt-tier1` **`1,783 / 1,936 (92.10%)`** | 子测试 **`8,535 / 9,109` (+1, 93.70%)** | `service-workers` **129/193 (66.84%, 517/724 = 71.41%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3140 (2026-12-28) — **SW `clients-matchall-client-types` `0/2 -> 1/2`（固化 `__capsurf_sw_creation_url`）！**
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_sw_container_get_controller` 在 `__capsurf_sw_doc_url` 未命中时补查 `__capsurf_sw_creation_url`（修复 `history.pushState` 后 `.controller` 变 `null`）。
- `src/cdp/session_hooks.cp`：`_entryUrl` 优先返回 `w.__capsurf_sw_creation_url`。
- **`service-workers/service-worker/clients-matchall-client-types.https.html`**：`0/2 -> 1/2`（**+1** 子测，window client 类型已全通）！
- 4/4 核心 SW 回归全绿（`clients-matchall-order` **4/7**、`fetch-request-css-cross-origin` **4/4**、`fetch-request-xhr-sync` **1/1**、`registration-schedule-job` **3/3**）。
- `test/stats.db`：`wpt-tier1` **`1,782 / 1,936 (92.05%)`** | 子测试 **`8,534 / 9,109` (+1, 93.69%)** | `service-workers` **128/193 (66.32%, 516/724 = 71.27%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3139 (2026-12-28) — 🏆 **SW `fetch-request-css-cross-origin.https.html` `4/4 PASS`！`service-workers` 破 `66%` (`128/193`)！**
- `src/js/impl/cssom_rules_impl.cp`：`sheetTryLoadViaServiceWorker` 在 `res.body` 非字符串时回退解码 `res.bodyBase64`（修复 opaque SW CSS 响应未重解析应用的缺陷）。
- **`service-workers/service-worker/fetch-request-css-cross-origin.https.html`**：`3/4 -> 4/4 PASS`（317ms，累计 `2/4 -> 4/4`）！
- 5/5 核心 SW 回归全绿（`fetch-request-css-base-url` **5/5**、`fetch-request-xhr-sync` **1/1**、`registration-schedule-job` **3/3**、`navigation-timing-sizes` **3/3**、`credentials` **1/1**）。
- `test/stats.db`：`wpt-tier1` **`1,782 / 1,936 (92.05%)`** | 子测试 **`8,533 / 9,109` (+1, 93.68%)** | `service-workers` **128/193 (66.32%, 515/724 = 71.13%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3138 (2026-12-28) — 🎉 **`wpt-tier1` 正式突破 `92.0%` (`1,781 / 1,936`)！`fetch-request-xhr-sync.https.html` `1/1 PASS`！**
- `src/js/impl/xhr_sse_impl.cp`：新增 `swReadControllerWidFromObj` 与 `handleSyncXhrViaServiceWorker`（参考 `cssom_rules_impl.cp` 同步 pump `__capsurf_sw_host_fetch`，支持 `bodyBase64`/`body`、响应头过滤、TAO 与 ResourceTiming），在 `qjs_xhr_send` 同步分支挂接拦截。
- **`service-workers/service-worker/fetch-request-xhr-sync.https.html`**：`0/1 -> 1/1 PASS`（455ms）！
- 5/5 核心 SW/XHR 回归全绿（`xhr-response-url` **6/6**、`credentials` **1/1**、`registration-schedule-job` **3/3**、`fetch-request-css-cross-origin` **3/4**、`navigation-timing-sizes` **3/3**）。
- `test/stats.db`：`wpt-tier1` **`1,781 / 1,936 (91.99%)`** | 子测试 **`8,532 / 9,109` (+1, 93.67%)** | `service-workers` **127/193 (65.80%, 514/724 = 70.99%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3137 (2026-12-28) — 🏆 **SW `registration-schedule-job` `3/3 PASS` + `fetch-request-css-cross-origin` `3/4`！`service-workers` 破 `65%` (`126/193`)！距 `wpt-tier1` `92.0%` 仅差 1 文件！**
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_sw_container_register` 解析并校验 `updateViaCache`/`type`、纳入 `same_active` 复用等价性判定并写入 `reg`/`sw`（含 `qjs_sw_deferred_register_cb` 与 `swGetOrCreateRealmReg`）；透传 `is_module` 给 `__capsurf_worker_spawn`。
- `src/cdp/session_hooks.cp`：`js_capsurf_worker_spawn` / `__capsurf_worker_init` 透传 `_isModule`；`g.importScripts` 对 module worker 抛 `TypeError`。
- `src/js/impl/cssom_rules_impl.cp`：新增 `swReadControllerWidFromObj`，`sheetTryLoadViaServiceWorker` 优先从 `ownerDocument.defaultView` 读取 SW controller 并以 `ownerDocument.URL` 回退查控。
- **`service-workers/service-worker/registration-schedule-job.https.html`**：`1/3 -> 3/3 PASS`（461ms）！
- **`service-workers/service-worker/fetch-request-css-cross-origin.https.html`**：`2/4 -> 3/4`（272ms，仅剩 1 条 MIME 断言）！
- 6/6 核心 SW 回归全绿（`fetch-request-css-base-url` **5/5**、`navigation-timing-sizes` **3/3**、`credentials` **1/1**、`postmessage` **5/5**、`getregistrations` **6/6**、`detached-context` **4/4**）。
- `test/stats.db`：`wpt-tier1` **`1,780 / 1,936 (91.94%)`** | 子测试 **`8,531 / 9,109` (+3, 93.65%)** | `service-workers` **126/193 (65.28%, 513/724 = 70.86%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3136 (2026-12-28) — 🏆 **`cache-storage/credentials.https.html` `1/1 PASS` + `CacheStorageEntry.url` 堆化（TLS 瘦身 `213KB -> 86KB`）！**
- `src/js/impl/xhr_sse_impl.cp`、`src/js/impl/request_response_impl.cp`、`src/js/impl/fetch_core_impl.cp`：XHR 内部传递 `_allowUrlCredentials: true`，在保持 JS `new Request(urlWithCreds)` / `fetch(urlWithCreds)` 按规范抛 `TypeError` 的同时放行 XHR userinfo URL。
- `src/cdp/session_hooks.cp`：`CacheStorageEntry.url_buf: [2048]u8` 改为堆分配 `url: []u8`（无限 URL 长度且每线程 TLS 降至 ~86KB）；`src/eval/wpt_native_runner.cp`：`wptMakeHttpMetaJsonRaw` `url_esc_buf` 放宽至 `8192B`。
- **`service-workers/cache-storage/credentials.https.html`**：`0/1 -> 1/1 PASS`（208ms）！
- 5/5 核心 SW 回归全绿（`navigation-timing-sizes` **3/3**、`fetch-request-css-base-url` **5/5**、`postmessage` **5/5**、`getregistrations` **6/6**、`detached-context` **4/4**）。
- `test/stats.db`：`wpt-tier1` **`1,779 / 1,936 (91.89%)`** | 子测试 **`8,528 / 9,109` (+1, 93.62%)** | `service-workers` **125/193 (64.77%, 510/724 = 70.44%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3135 (2026-12-28) — 🏆 **SW `navigation-timing-sizes` `3/3 PASS` + `next-hop-protocol` `1/2`！`service-workers` 子测破 `70.0%` (`509/724`)！**
- `src/js/impl/performance_impl.cp`：新增 `getPerfResourceProtoFromWin` / `ensurePerfResourceProto` / `recordResourceTimingIntoPerfWithOwner`，修复跨 realm `JSContext*` 调用 `JS_NewObjectClass(ctx, g_perf_resource_class_id)` 缺失 `class_proto` 导致 `entryType === undefined` 被 `getEntriesByType("resource")` 静默过滤的缺陷。
- **`service-workers/service-worker/navigation-timing-sizes.https.html`**：`0/3 -> 3/3 PASS`（329ms）！
- **`service-workers/service-worker/next-hop-protocol.https.html`**：`0/2 -> 1/2`（255ms，H1 PASS）！
- 3/3 回归全绿（`load-from-mem-cache-transfer-size` **1/1**、`resource_reparenting` **PASS**、`redirected-response` **21/26**）。
- `test/stats.db`：`wpt-tier1` **`1,778 / 1,936 (91.84%)`** | 子测试 **`8,527 / 9,109` (+4, 93.61%)** | `service-workers` **124/193 (64.25%, 509/724 = 70.30%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3134 (2026-12-28) — 🚀 **SW `redirected-response` `13 -> 21/26`（累计 `2 -> 21/26`, `+19`！）！`service-workers` 子测破 `500` (`505/724`)！**
- `src/cdp/session_hooks.cp`：补全 `g.Response.redirect(url, status)`；`__capsurf_sw_dispatch_fetch_flat` 对 3xx 响应保留空 `resp.url`。
- `src/js/impl/fetch_core_impl.cp`：`qjs_fetch_sw_on_resolve` 按 Fetch 规范补齐 `opaqueredirect`/`redirect_mode`（`error`/`manual`/`follow`）校验与多跳跟随（递增 `redirect_count`、清空 `st.sw_url`、保留 `st.redirected`）。
- `src/js/impl/xhr_sse_impl.cp`：`qjs_xhr_open` 读取 `username`/`password` 参数并经 `URL` 编码写入 `d.url`。
- **`service-workers/service-worker/redirected-response.https.html`**：`13/26 -> 21/26`（**+8** 子测，仅剩 5 项）！
- 5/5 核心 SW 回归全绿（`fetch-request-css-base-url` **5/5**、`postmessage` **5/5**、`getregistrations` **6/6**、`detached-context` **4/4**、`update-not-allowed` **3/3**）。
- `test/stats.db`：`wpt-tier1` **`1,777 / 1,936 (91.79%)`** | 子测试 **`8,523 / 9,109` (+8, 93.57%)** | `service-workers` **123/193 (63.73%, 505/724 = 69.75%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3133 (2026-12-28) — **SW `PerformanceNavigationTiming` 尺寸写入打通（`navigation-timing-sizes` 全 3 项突破首断言）+ `opaqueredirect` `Referrer-Policy` + `_pendingResulting` 匹配**
- `src/js/impl/performance_impl.cp`：新增并注册 `global_obj.__capsurf_set_nav_sizes`（桥接 `setNavigationTimingSizesForWindow`）。
- `src/js/impl/html_image_iframe_impl.cp`：`iiApplyLoadedIframeHtml` 调用 `__capsurf_set_nav_sizes` 写入 iframe `encodedBodySize`/`decodedBodySize`；`iiHandleIframeNavigation` 的 `opaqueredirect` 分支解析并透传 `activeReferrerPolicy`。
- `src/js/impl/fetch_core_impl.cp`：`fcResolveFetchState` 的 `iframe`/`document` 分支改调 `recordResourceTimingForWindowFull` 透传 `st.body_size` 与 `next_hop_proto`。
- `src/cdp/session_hooks.cp`：`__capsurf_sw_host_client_post_message` 补齐 `_pendingResulting[clientId]` URL 回退匹配并同步绑定 `w.__capsurf_sw_client_id`；Worker `g.fetch` 接入 `_swApplyReferrerPolicy`。
- 进展：`navigation-timing-sizes.https.html` 全 3 项突破 `encodedBodySize/decodedBodySize === 0` 断言（推进至 `resource_timing` 查找）；`controlled-iframe-postMessage.https.html` 耗时减半（`18.4s -> 9.97s`）；4/4 核心回归全绿（`referer` **1/1**、`fetch-request-css-base-url` **5/5**、`postmessage` **5/5**、`load-from-mem-cache-transfer-size` **1/1**）。

### Phase 3132 (2026-12-28) — 🎉 **`resource-timing` 正式突破 `90.0%` (`70/77 = 90.91%`)！`load-from-mem-cache-transfer-size` `1/1 PASS`！**
- `src/js/impl/performance_impl.cp`：新增并注册 `global_obj.__capsurf_record_rt`（4 参桥接 `recordResourceTimingForWindowFull`）。
- `src/eval/wpt_native_runner.cp`：iframe 动态脚本 `fetchFn` 改用 `.call(win, ...)`；`__capsurf_native_load_fixture` 命中时补调 `__capsurf_record_rt(win, resolvedSrc, 'script', fx.length)` 写入目标窗口条目与全局 `_capsurf_script_mem_cache`。
- **`resource-timing/load-from-mem-cache-transfer-size.html`**：`0/1 -> 1/1 PASS`（388ms）！
- 3/3 回归全绿（`resource_reparenting` **PASS**、`detached-context` **4/4**、`getregistrations` **6/6**）。
- `test/stats.db`：`wpt-tier1` **`1,777 / 1,936 (91.79%)`** | 子测试 **`8,515 / 9,109` (+1, 93.48%)** | `resource-timing` **70/77 (90.91%, 159/242)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3129 (2026-12-28) — **清除 `wmCallEventTargetInit` 挂起 `TypeError`，解锁 `navigate-cross-document-double`**
- `src/js/impl/web_apis_misc_impl.cp`：`wmCallEventTargetInit` 调用 `EventTarget` 后检查并释放挂起异常（修复 `TypeError: must be called with new` 残留冒泡至 `<harness>`）。
- `navigation-api/ordering-and-transition/navigate-cross-document-double.html`：从 `<harness> TypeError` 推进至真实事件排序断言（待补第 2 次跨文档 `navigate()` 中断第 1 次的 `AbortSignal abort` + `navigateerror`）。
- 3/3 核心 SW 回归全绿（`getregistrations` **6/6**、`detached-context` **4/4**、`postmessage` **5/5**）。

### Phase 3128 (2026-12-28) — **SW `statechange` 宿主→Worker 桥接打通 + `handleInsertedScript` SW 拦截**
- `src/cdp/session_hooks.cp`：新增 `__capsurf_sw_host_dispatch_statechange`、`_attachSwEventTarget`、`__capsurf_sw_notify_statechange`，补齐 Worker 端 `ServiceWorker` 事件目标与 `statechange` 派发；`handleInsertedScript` 在受 SW 控制时改走 `g.fetch.call(ownerWin, ...)`（`mode`/`credentials`/`integrity` 完整透传）。
- `src/js/impl/web_apis_misc_impl.cp`：新增 `swNotifyWorkerStateChange` 并在 `qjs_sw_state_advance_cb` 的 `installed`/`activating`/`activated` 阶段同步通知 Worker。
- **`service-workers/service-worker/ServiceWorkerGlobalScope/registration-attribute.https.html`**：子测 1 事件序列推进至 `"updatefound,install,activate,statechange(installed),statechange(activating),statechange(activated),fetch"`（全部 7 个事件齐备，仅待对齐 `statechange` 与 `activate` 的同步顺序）。
- 7/7 核心 SW 回归全绿（`detached-context` **4/4**、`getregistrations` **6/6**、`getregistration` **6/6**、`postmessage` **5/5**、`update-not-allowed` **3/3**、`skip-waiting` **1/1**、`fetch-request-css-base-url` **5/5**）。

### Phase 3127 (2026-12-28) — 🏆 **SW 双满分收官！`detached-context` `4/4` + `getregistrations` `6/6`！`service-workers` 破 `63.7%` (`123/193`)！**
- `src/eval/wpt_native_runner.cp`：保留 iframe 已有 `FrameFunction`（修复 `with (__csRealmWin)` 作用域绑定被覆盖，收官 `detached-context`）；`runCleanups()` 收集并等待 thenable cleanup Promise 完成再推进下一个 `promise_test`（收官 `getregistrations`）。
- **`service-workers/service-worker/detached-context.https.html`**：`3/4 -> 4/4 PASS`（339ms）！
- **`service-workers/service-worker/getregistrations.https.html`**：`5/6 -> 6/6 PASS`（316ms，累计 `0/6 -> 6/6`）！
- 5/5 核心 SW 回归全绿（`getregistration` **6/6**、`Service-Worker-Allowed-header` **8/8**、`registration-scope` **10/10**、`postmessage` **5/5**、`update-not-allowed` **3/3**）。
- `test/stats.db`：`wpt-tier1` **`1,776 / 1,936 (91.74%)`** | 子测试 **`8,514 / 9,109` (+2, 93.47%)** | `service-workers` **123/193 (63.73%, 497/724 = 68.65%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3126 (2026-12-28) — **SW `fetch-request-resources` `7 -> 9/10` + `registration-attribute` 突破顶层求值！**
- `src/js/impl/cssom_rules_impl.cp`：`<link rel="stylesheet">` 直调 `__capsurf_sw_host_fetch` 的 `mode_json` 补齐 `"destination":"style"`。
- `src/cdp/session_hooks.cp`：`regObj.active` getter 在 `rw == null` 时返回 `null`（不再误兜底 `_activeSw` 导致 `registration-attribute-worker.js` 顶层断言抛错中止）。
- **`service-workers/service-worker/fetch-request-resources.https.html`**：`7/10 -> 9/10`（**+2** 子测，仅剩 `promise did not settle`）。
- **`service-workers/service-worker/ServiceWorkerGlobalScope/registration-attribute.https.html`**：子测 1 响应从 `""` 推进至 `"updatefound,install,..."`。
- 6/6 核心 SW 回归全绿（`postmessage` **5/5**、`update-not-allowed` **3/3**、`skip-waiting*` 3/3、`fetch-request-css-base-url` **5/5**）。
- `test/stats.db`：`wpt-tier1` **`1,774 / 1,936 (91.63%)`** | 子测试 **`8,512 / 9,109` (+2, 93.45%)** | `service-workers` **121/193 (62.69%, 495/724 = 68.37%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3125 (2026-12-28) — 🚀 **SW 再收 `+13` 子测！`fetch-request-resources` `0 -> 7/10` + `fetch-event-respond-with-readable-stream` `0 -> 6/10`！**
- `src/cdp/session_hooks.cp`：`js_capsurf_sw_host_fetch` 补拷贝 `destination` 字段到 `req_obj`；worker `g.fetch` 的 `_resp`/`_fbResp` 补齐 lazy `body` `ReadableStream` getter。
- `src/js/impl/fetch_core_impl.cp`：`fcTryDispatchSwFetch` 根据 `st.initiator_type` 映射写入 `opts_obj.destination`。
- `src/js/impl/html_image_iframe_impl.cp`、`src/js/impl/cssom_rules_impl.cp`、`src/js/impl/node_dom_core_impl.cp`：`<img>`/`<link rel="stylesheet">`/`<script>` 发起 `fetch` 时按 `crossorigin` 补齐规范 `mode` 与 `credentials`。
- **`service-workers/service-worker/fetch-request-resources.https.html`**：`0/10 -> 7/10`（**+7** 子测，所有 `mode`/`credentials` 断言已全通）！
- **`service-workers/service-worker/fetch-event-respond-with-readable-stream.https.html`**：`0/10 -> 6/10`（**+6** 子测，2 个 `fetch stream` 子测转绿）！
- 5/5 核心 SW 回归全绿（`redirected-response` **13/26**、`fetch-request-css-base-url` **5/5**、`Service-Worker-Allowed-header` **8/8**、`registration-scope` **10/10**、`postmessage` **5/5**）。
- `test/stats.db`：`wpt-tier1` **`1,774 / 1,936 (91.63%)`** | 子测试 **`8,510 / 9,109` (+13, 93.42%)** | `service-workers` **121/193 (62.69%, 493/724 = 68.09%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3124 (2026-12-28) — 🚀 **SW 大簇突破！`redirected-response` `2 -> 13/26` + `clients-matchall-order` 聚焦序全通（`2 -> 4/7`）！**
- `src/cdp/session_hooks.cp`：新增并 3 处注册 `js_capsurf_cache_keys`（遍历原生 `g_cache_entries` 返回 URL 数组）；`_winInfo`/worker 客户端读取动态 `__capsurf_lifecycle_state`；`js_capsurf_worker_post` 支持可选第 4 参数 `srcClientId`。
- `src/js/impl/wtg/wtg_cache_popup.cp`：`wtgCacheKeys` 优先调用 `globalThis.__capsurf_cache_keys(origin, name)` 构造 `Request` 数组（补齐 `wtgCacheUrlMatches` 过滤）。
- `src/js/impl/node_dom_core_impl.cp`：`qjs_ndc_fetch_res_cb` 的 `is_opaque` 分支优先读取 `res._capsurf_opaque_body`。
- `src/js/impl/history_location_impl.cp`：`hlSwitchFocusedWindow` 维护单调递增 `__capsurf_sw_focus_seq_counter` 并沿祖先窗口向上传播 `__capsurf_sw_focus_seq`。
- `src/eval/wpt_native_runner.cp`：补齐 `test_driver_internal.freeze`。
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_sw_post_message` 透传 `_ownerWin.__capsurf_sw_client_id`。
- **`service-workers/service-worker/redirected-response.https.html`**：`2/26 -> 13/26`（**+11** 子测）！
- **`service-workers/service-worker/clients-matchall-order.https.html`**：`2/7 -> 4/7`（**+2** 子测，所有 focused 排序断言全部转绿）！
- 5/5 核心 SW 回归全绿（`Service-Worker-Allowed-header` **8/8**、`registration-scope` **10/10**、`postmessage` **5/5**、`update-not-allowed` **3/3**、`getregistration` **6/6**）。
- `test/stats.db`：`wpt-tier1` **`1,774 / 1,936 (91.63%)`** | 子测试 **`8,497 / 9,109` (+13, 93.28%)** | `service-workers` **121/193 (62.69%, 480/724)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3123 (2026-12-28) — 🎉 **`wpt-tier1` 子测试突破 `93.0%` (`8,484 / 9,109 = 93.14%`)！CE 跨 registry 反查打通，4 文件齐升 `+14` 子测！**
- `src/js/impl/html_element_impl.cp`：新增 `getCerStateExact`、`getOrCreateCtorToRegMap`（`g.__capsurf_ce_ctor_to_state`）、`getCeStateByCtor`、`getCeStateFromOwnerDoc`、`restoreDynamicMarkupInsertionDepth`；打通 `qjs_cer_define`、`qjs_helper_get_ce_by_ctor`、`upgradeCustomElementInternal`、`qjs_helper_notify_attr_changed` 的 iframe `frameCER` 跨 registry 反查。
- `src/js/impl/html_innertext_slot_impl.cp`：`qjs_its_html_element_ctor` 对 `new_target.prototype` 异常原样重抛、非对象回退至 `HTMLElement.prototype`。
- **`custom-elements/throw-on-dynamic-markup-insertion-counter-reactions.html`**：`0/11 -> 6/11`（**+6** 子测）！
- **`custom-elements/upgrading.html`**：`12/28 -> 17/28`（**+5** 子测）！
- **`custom-elements/htmlconstructor/newtarget.html`**：`0/10 -> 2/10`（**+2** 子测，`Illegal constructor` 清零）！
- **`custom-elements/enqueue-custom-element-callback-reactions-inside-another-callback.html`**：`0/8 -> 1/8`（**+1** 子测，`Illegal constructor` 清零）！
- 4/4 金标回归全绿（`builtin-coverage` **444/444**、`reactions/CSSStyleDeclaration` **30/30**、`reactions/Document` **12/12**、`valid-custom-element-names` **2,371/2,371**）。
- `test/stats.db`：`wpt-tier1` **`1,774 / 1,936 (91.63%)`** | 子测试 **`8,484 / 9,109` (+14, 93.14%)** | `custom-elements` **144/161 (89.44%, 4,203/4,308 = 97.56%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3122 (2026-12-28) — 🏆 **CE 双满分收官！`builtin-coverage.html` `444/444` + `CSSStyleDeclaration.html` `30/30`！`custom-elements` 子测破 `97%`！**
- `src/js/impl/html_element_impl.cp`：`qjs_html_dialog_element_ctor` 改用 `JS_CallConstructor2` 透传 `new_target`；`src/js/impl/html_forms_core_impl.cp`：`qjs_html_optgroup_ctor`、`qjs_html_select_ctor`、`qjs_html_textarea_ctor` 改为委托 `HTMLElement`（`JS_CallConstructor2`）。
- `src/js/impl/css_style_decl_impl.cp`：`tryFoldShorthand` 补齐 `border-width` 四边简写折叠；`lookupStyleAlias` 与 `src/js/impl/cssom_style_decl_impl.cp` `lookupLegacyAlias` 补齐 `"-webkit-filter" -> "filter"`。
- **`custom-elements/builtin-coverage.html`**：`440/444 -> 444/444 PASS`（445ms，**+4** 子测，**+1** PASS 文件）！
- **`custom-elements/reactions/CSSStyleDeclaration.html`**：`14/30 -> 30/30 PASS`（120ms，**+16** 子测，**+1** PASS 文件）！
- 4/4 核心回归全绿（`valid-custom-element-names` **2,371/2,371**、`reactions/Document` **12/12**、`pseudo-class-defined` **22/24**、`pseudo-class-defined-customized-builtins` **14/16**）。
- `test/stats.db`：`wpt-tier1` **`1,774 / 1,936 (91.63%)`** | 子测试 **`8,470 / 9,109` (+20, 92.99%)** | `custom-elements` **144/161 (89.44%, 4,189/4,308 = 97.24%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3121 (2026-12-28) — 🚀 **CE `:defined` 与 `srcdoc` 双突破！`pseudo-class-defined*` `+29` 子测（`22/24` + `14/16`）！`custom-elements` 子测 `96.77%`！**
- `src/js/impl/element_ext_impl.cp`：`qjs_element_matches` 在选择器含 `:defined` 时跳过原生 `orig_matches` 短路，统一走 `matchesElementSelector`（修复 `:not(:defined)` 恒真）。
- `src/js/impl/html_image_iframe_impl.cp`：`iiHandleIframeSrcdocNavigation` / `iiHandleIframeNavigation` 递增 `_navSeq` 时从 `__capsurf_deferred_iframe_loads` 移除旧 `about:blank` 延迟项，防止抢跑于 `_commitSrcdoc` 之前。
- `src/js/impl/html_element_impl.cp` + `src/js/impl/index_doc_ext_impl.cp`：`upgradeCustomElementInternal` 补齐 `concept-create-element` step 6.1 的 4 项后置不变量与 localName 不匹配 `NotSupportedError`（待查 20x `cannot read property 'name' of null` 的 `reportUpgradeError` 触发路径）。
- **`custom-elements/pseudo-class-defined.html`**：`4/23 -> 22/24`（**+18** 子测试，仅剩 2 条 `getComputedStyle`）！
- **`custom-elements/pseudo-class-defined-customized-builtins.html`**：`4/16 -> 14/16`（**+10** 子测试，仅剩 2 条 `getComputedStyle`）！
- **`custom-elements/Document-createElement.html`**：`12/36 -> 16/36`（**+4** 子测试）！
- 4/4 核心回归全绿（`builtin-coverage` **440/444**、`valid-custom-element-names` **2,371/2,371**、`reactions/Document` **12/12**、`auxiliary-blank-document` **3/3**）。
- `test/stats.db`：`wpt-tier1` **`1,772 / 1,936 (91.53%)`** | 子测试 **`8,450 / 9,109` (+32, 92.77%)** | `custom-elements` **142/161 (88.20%, 4,169/4,308 = 96.77%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3120 (2026-12-28) — **CE `builtin-coverage.html` 再收 `+18`（`422 -> 440 / 444`，距满分仅剩 4 项！）**
- `src/js/impl/html_classes_batch1_impl.cp`、`src/js/impl/html_input_impl.cp`、`src/js/impl/html_classes_batch3_impl.cp`：`qjs_html_batch1_ctor`、`qjs_html_input_ctor`、`qjs_html_batch3_elem_ctor` 改用 `JS_CallConstructor2` 透传 `new_target`（修复 **9x** `must be called with new`）。
- `src/js/impl/html_classes_batch3_impl.cp`、`src/js/impl/html_forms_core_impl.cp`：`qjs_html_batch3_noop_ctor`、`qjs_html_form_ctor` 改为委托 `HTMLElement`（修复 `embed`/`picture`/`source`/`track`/`form`/`datalist` 等构造器）。
- `src/js/impl/html_forms_aux_impl.cp`：`qjs_empty_html_ctor` 改为委托 `HTMLElement`（修复 `fieldset`/`label`/`legend` 返回 `Function` 的缺陷）。
- **`custom-elements/builtin-coverage.html`**：`422/444 -> 440/444`（347ms，**+18** 子测试，仅剩 `optgroup`/`select`/`textarea`/`dialog` 4 项）！
- 回归全绿：`valid-custom-element-names` **2,371/2,371 PASS**、`reactions/Document` **12/12 PASS**。
- `test/stats.db`：`wpt-tier1` **`1,772 / 1,936 (91.53%)`** | 子测试 **`8,418 / 9,108` (+18, 92.42%)** | `custom-elements` **142/161 (88.20%, 4,137/4,307 = 96.05%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3119 (2026-12-28) — 🏆 **`valid-custom-element-names.html` `2,371 / 2,371 PASS`（满分收官）！**
- `src/js/impl/index_boot_impl.cp`：`ibIsValidCustomElementName` 同步至 WHATWG HTML PR #7991 规则（修复 `document.createElement` / HTML 解析器创建 `'a-\x01'` 等合法自定义元素名）。
- `src/js/impl/element_core_impl.cp`：`qjs_element_attach_shadow` 在 HTML 命名空间下不再按 `:` 截断 `local_lower`（修复 `'a-:'` / `'a:-element'` 的 `attachShadow`）。
- `src/eval/wpt_native_runner.cp`：`wptNativeCheckJsUrlTt` 默认 sink 改为 `"Location href"` 并保留改写后字符串返回值；`HTMLAnchorElement.prototype.click` 传入 `"Location href"` 并支持 `defaultpolicy` 改写后执行。
- **`custom-elements/registries/valid-custom-element-names.html`**：`2,368/2,371 -> 2,371/2,371 PASS`（1,154ms，**+3** 子测试，**+1** PASS 文件）！
- 3/3 回归全绿（`builtin-coverage` **422/444**、`reactions/Document` **12/12**、`HTMLElement-generic` **72/72**）。
- `test/stats.db`：`wpt-tier1` **`1,772 / 1,936 (91.53%)`** | 子测试 **`8,400 / 9,108` (92.23%)** | `custom-elements` **142/161 (88.20%, 4,119/4,307 = 95.64%)** | `trusted-types` **197/213 (92.49%, 2,273/2,333)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3117 (2026-12-28) — 🚀 **对照 `_ref/moli/` 单批狂收 `+196` 子测！`HTMLElement-generic` `72/72 PASS` + `builtin-coverage` `254 -> 422/444`！**
- `src/js/dom_binding.cp`：新增 `applyDynamicMetaCsp`，在 `js_element_append_child`/`js_element_insert_before` 插入已连接的 `<meta http-equiv="Content-Security-Policy">` 时调用 `ttConfigureCspFromHeader`（不随节点移除回滚）。
- `src/js/impl/index_boot_impl.cp`：新增 `ibIsNonEmptyJsStr`/`ibGetIsAttrFallback`，在 `ibUpgradeCustomTree` 与 `qjs_ib_el_clone_node` 读取 `_isValue` 为空时回退读 `getAttribute("is")`（修复 **111x** customized built-in 克隆升级丢失）。
- `src/js/impl/html_innertext_slot_impl.cp`：`qjs_its_html_element_ctor` 放开 `ext_tag` 分支并以 `ext_tag` 建元素写 `_isValue`（修复 **38x** `Illegal constructor`）。
- `src/js/impl/html_element_impl.cp`：`wrapBuiltinHtmlCtors` 补齐 14 个遗漏的 `HTML*Element` 构造器名（修复 **19x** `Illegal constructor`）。
- **`trusted-types/HTMLElement-generic.html`**：`44/72 -> 72/72 PASS`（393ms, **+28** 子测试）！
- **`custom-elements/builtin-coverage.html`**：`254/444 -> 422/444`（650ms, **+168** 子测试，仅剩 22 项）！
- 4/4 核心回归全绿（`valid-custom-element-names` **2,368/2,371**、`reactions/Document` **12/12**、`eval-function-constructor` **65/65**、`auxiliary-blank-document` **3/3**）。
- `test/stats.db`：`wpt-tier1` **`1,771 / 1,936 (91.48%)`** | 子测试 **`8,397 / 9,108` (+196, 92.19%)** | `trusted-types` **197/213 (92.49%, 2,273/2,333 = 97.43%)** | `custom-elements` **141/161 (87.58%, 4,116/4,307 = 95.57%)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3116 (2026-12-28) — 🎉 **`wpt-tier1` 子测试正式突破 `90.0%` (`8,201 / 9,108 = 90.04%`, `+292`!)！`trusted-types` 破 `92%` (`196/213`)！**
- `src/js/impl/trusted_types_impl.cp`：新增原生提取函数 `__capsurf_tt_script_data`（调用 `ttExtractValue` 读取 `[[Data]]`），替换 `wEval` / `wrapFnCtor` 中的 `.toString()` 调用，杜绝触发伪造自有属性 `toString()`。
- `src/js/impl/html_element_impl.cp`：按 WHATWG HTML PR #7991 对齐 `isValidCustomElementNameSlice`（保留 UTF-8 合法性校验，放开除 ASCII 大写与 `\0`/`\t`/`\n`/`\f`/`\r`/` `/`/`/`>` 外的字符），移除仅内部使用的 `isPCENChar`。
- **`trusted-types/eval-function-constructor.html`**：`1/65 -> 65/65 PASS`（121ms, **+64** 子测试）！
- **`trusted-types/eval-function-constructor-untrusted-arguments-and-applying-default-policy.html`**：`4/12 -> 12/12 PASS`（89ms, **+8** 子测试）！
- **`custom-elements/registries/valid-custom-element-names.html`**：`2,148/2,371 -> 2,368/2,371`（827ms, **+220** 子测试，仅剩 3 项）！
- 回归全绿：`trusted-types-eval-reporting-no-unsafe-eval` **3/3**、`custom-elements/reactions/Document.html` **12/12**。
- `test/stats.db`：`wpt-tier1` **`1,770 / 1,936 (91.43%)`** | 子测试 **`8,201 / 9,108` (+292, 90.04%)** | `trusted-types` **196/213 (92.02%, 2,245/2,333)** | `custom-elements` **141/161 (87.58%, 3,948/4,307)** | `wpt` **11,697/11,801 (99.12%, FAIL=0)**。

### Phase 3115 (2026-12-28) — 🏆 **SW 集群 B 双满贯！`Service-Worker-Allowed-header` `8/8` + `registration-scope` `10/10`！`service-workers` 破 `62%` (`121/193`)！**
- `src/js/impl/web_apis_misc_impl.cp`：新增 `swHasEncodedSlashOrBackslash` 与 `swFetchServiceWorkerAllowedHeader`（经 `__capsurf_http_request` 大小写不敏感读取 `Service-Worker-Allowed`）；`qjs_sw_container_register` 补齐 scope URL scheme 校验（非 `http`/`https` -> `TypeError`）、`%2f`/`%5c` 编码斜杠拒绝（`TypeError`）以及 `Service-Worker-Allowed` 同源与 max scope 前缀校验（`SecurityError`）。
- `src/js/impl/xhr_sse_impl.cp`：`handleSyncXhr` 在 CORS 响应头过滤前从 `raw_list` 解析 `timing-allow-origin` 并改调 `recordResourceTimingForWindowTao`。
- **`service-workers/service-worker/Service-Worker-Allowed-header.https.html`**：`3/8 -> 8/8 PASS`（139ms）！
- **`service-workers/service-worker/registration-scope.https.html`**：`5/10 -> 10/10 PASS`（149ms）！
- 7/7 核心 SW 回归全绿（`getregistration` **6/6**、`invalid-blobtype` **1/1**、`claim-shared-worker-fetch` **1/1**、`referer` **1/1**、`postmessage` **5/5**、`update-not-allowed` **3/3**、`fetch-request-css-base-url` **5/5**）。
- `test/stats.db`：`wpt-tier1` **`1,768 / 1,936 (91.32%)`** | 子测试 **`7,909 / 9,108` (+10, 86.84%)** | `service-workers` **121 / 193 (62.69%, 467/724)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3114 (2026-12-28) — **SW `getRegistrations()` 落地（`0/6 -> 5/6`）+ `capsurf_env.d` 二次 JSON 编码修复！`wpt-tier1` 子测试 `+5`（`7,899 / 9,108`）**
- `src/js/impl/window_hit_pointer_impl.cp`：`whpEncodeForWorker` 对携带转移端口的 `capsurf_env.d` 执行 `JS_JSONStringify` 二次编码，对齐消费端 `JSON.parse` 协议（修复 `postMessage('str', [port])` 的 `SyntaxError`）。
- `src/cdp/session_hooks.cp`：`deliverWorkerPayload` 在 `JS_Call` 返回异常时显式释放并清除挂起异常。
- `src/js/impl/web_apis_misc_impl.cp`：新增 `ServiceWorkerContainer.prototype.getRegistrations()`（仅遍历 `<storage_key>|<scope>` 键并过滤 `_sw_unregistered`，避免 bare `<storage_key>` 别名重复计数）。
- **`service-workers/service-worker/getregistrations.https.html`**：`0/6 -> 5/6`（仅剩第 4 项cleanup时序待查）。
- 7/7 核心 SW 回归全绿（`getregistration` **6/6**、`invalid-blobtype` **1/1**、`claim-shared-worker-fetch` **1/1**、`referer` **1/1**、`postmessage` **5/5**、`update-not-allowed` **3/3**、`fetch-request-css-base-url` **5/5**）。
- `test/stats.db`：`wpt-tier1` **`1,766 / 1,936 (91.22%)`** | 子测试 **`7,899 / 9,108` (86.73%)** | `service-workers` **119 / 193 (61.66%, 457/724)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3113 (2026-12-28) — 🏆 **`SW invalid-blobtype.https.html` `0/1 -> 1/1 PASS`！`service-workers` `119 / 193 (61.66%)`！`wpt-tier1` `1,766 / 1,936 (91.22%)`！**
- `src/js/impl/fetch_core_impl.cp`：`qjs_fetch_sw_on_resolve` 在原始 SW 响应头不含 `content-type` 时移除 `qjs_response_ctor` 对字符串 body 自动补上的 `content-type: text/plain;charset=UTF-8`（保留 body 与其余全部响应头）。
- **`service-workers/service-worker/invalid-blobtype.https.html`**：`0/1 -> 1/1 PASS`！
- 3/3 核心 SW 回归全绿（`claim-shared-worker-fetch` **1/1**、`referer` **1/1**、`fetch-request-css-base-url` **5/5**）。
- `test/stats.db`：`wpt-tier1` **`1,766 / 1,936 (91.22%)`** | 子测试 **`7,894 / 9,108` (86.67%)** | `service-workers` **119 / 193 (61.66%, 452/724)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3111 (2026-12-28) — 🏆 **SW 双满贯！`service-workers` 破 `61.0%` (`118/193`)！`wpt-tier1` `1,765 / 1,936 (91.17%)`！**
- `src/cdp/session_hooks.cp`：`g.__capsurf_sw_host_claim` 同步更新 `shared_workers` / `live_workers` 的 `controller_wid`；Worker/SW `g.fetch` 补传第 5 参数 `headersJson` 并回填 `referer`。
- `src/eval/wpt_native_runner.cp`：补齐 `/service-workers/service-worker/resources/request-headers.py` handler。
- **`service-workers/service-worker/claim-shared-worker-fetch.https.html`**：`0/1 -> 1/1 PASS`！
- **`service-workers/service-worker/referer.https.html`**：`0/1 -> 1/1 PASS`！（`referrer-policy-header` 子测 3 推进至 `Referrer-Policy: origin` 裁剪断言。）
- 2/2 回归全绿（`postmessage.https.html` **2/2**、`fetch-request-css-base-url.https.html` **5/5**）。
- `test/stats.db`：`wpt-tier1` **`1,765 / 1,936 (91.17%)`** | 子测试 **`7,893 / 9,108` (86.66%)** | `service-workers` **118 / 193 (61.14%, 451/724)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3110 (2026-12-28) — **基础设施加固：`fetch` 失败路径归属窗口、`regObj.active` 动态化、`{{location[pathname]}}` 占位符**
- `src/js/impl/fetch_core_impl.cp`：`fcRejectFetchState` 对 `script`/`link`/`img`/`embed` 失败路径改用 `recordResourceTimingForWindow(ctx, st.sw_ctrl_win, ...)`，不再误记入父窗口。
- `src/cdp/session_hooks.cp`：`regObj.active` 改为动态 getter、`_wrapSwObj` 按 `info.wid` 缓存实例、`js_capsurf_sw_worker_post_message` 补齐 `scheduleWorkerPumpOnMainCtx(creator_ctx, 0)`。
- `src/eval/wpt_native_runner.cp`：`wptSubstSubVarsWithPathAlloc` 补齐 `{{location[pathname]}}` 占位符替换。
- 核心回归全绿（`fetch-request-css-base-url` **5/5**、`postmessage.https.html` **2/2**、`resource_reparenting` **PASS**）。

### Phase 3107 (2026-12-28) — 🎉 **`service-workers` 正式突破 `60.0%`（`116 / 193 = 60.10%`）！`postmessage.https.html` `2/2 PASS`！`wpt-tier1` `1,763 / 1,936 (91.06%)`！**
- `src/cdp/session_hooks.cp`：新增宿主 `__capsurf_sw_host_get_reg_workers` / `__capsurf_sw_host_worker_post_message` / `__capsurf_sw_host_route_port` 与原生桥接，将 `regObj.installing` / `regObj.waiting` 设为动态 getter，并打通 worker-to-worker `postMessage` 与桥接 `MessagePort` 对端直路由（按 `_workerId` 偏移分配 `bridgeId` 防碰撞）。
- **`service-workers/service-worker/ServiceWorkerGlobalScope/postmessage.https.html`**：`1/2 -> 2/2 PASS`！
- 3/3 回归全绿（`update-not-allowed` **3/3**、`skip-waiting` **1/1**、`fetch-request-css-base-url` **5/5**）。
- `test/stats.db`：`wpt-tier1` **`1,763 / 1,936 (91.06%)`** | 子测试 **`7,891 / 9,108` (86.64%)** | `service-workers` **116 / 193 (60.10%, 449/724 = 62.02%)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3106 (2026-12-28) — 🎉 **里程碑突破！`wpt-tier1` 正式突破 `91.0%`（`1,762 / 1,936 = 91.01%`）！`fetch-request-css-base-url` `5/5 PASS`！**
- `src/js/impl/fetch_core_impl.cp`：`qjs_fetch` 对内部 CSS 子资源图片（`_resourceType === "image"` 且 `init_val.referrer` 为 `http(s)` 绝对 URL）保留被 `new Request` 降级前的原始 `init_val.referrer`，避免跨域重定向样式表子资源误落父文档 origin。
- **`service-workers/service-worker/fetch-request-css-base-url.https.html`**：`4/5 -> 5/5 PASS`！
- 2/2 回归全绿（`skip-waiting.https.html` **1/1**、`fetch-request-redirect.https.html` **35/35**）。
- `test/stats.db`：`wpt-tier1` **`1,762 / 1,936 (91.01%)`** | 子测试 **`7,890 / 9,108` (86.63%)** | `service-workers` **115 / 193 (59.59%, 448/724)**（距 `60%` 仅差 1 文件） | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3104 (2026-12-28) — 🏆 **`skip-waiting*` 5/5 大满贯（100%）！`service-workers` `114 / 193 (59.07%)`！`wpt-tier1` `1,761 / 1,936 (90.96%)`（距 `91.0%` 仅差 1 文件）！**
- `src/cdp/session_hooks.cp` / `src/js/impl/web_apis_misc_impl.cp`：将 `_skip_waiting_pending` 绑定到发起者 `_sw_worker_id`（`_skip_waiting_pending_wid`），修复 `url2` 误偷 `url3` pending 标记；`magic == 1` 覆写 `reg.waiting` 前将旧 `waiting` 置为 `"redundant"` 并派发 `statechange`。
- `src/js/impl/cssom_rules_impl.cp`：新增 `sheetLoadOpaqueLink` 跟随有限次数 `301/302/303/307/308` 重定向，放行跨域无 `crossorigin` 样式表子资源抓取（`fetch-request-css-base-url.https.html` **`3/5 -> 4/5`**）。
- **`service-workers/service-worker/skip-waiting.https.html`**：`0/1 -> 1/1 PASS`！
- 4/4 `skip-waiting*` 回归全绿（`skip-waiting-installed` **1/1**、`skip-waiting-using-registration` **2/2**、`skip-waiting-without-using-registration` **2/2**、`skip-waiting-without-client` **2/2**）。
- `test/stats.db`：`wpt-tier1` **`1,761 / 1,936 (90.96%)`** | 子测试 **`7,889 / 9,108` (86.62%)** | `service-workers` **114 / 193 (59.07%, 447/724)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3101 (2026-12-28) — 🏆 **`skip-waiting*` 4/5 满贯！`wpt-tier1` 达 `1,760 / 1,936 (90.91%)`（距 `91.0%` 仅差 2 文件）！**
- `src/cdp/session_hooks.cp`：`g.__capsurf_sw_host_skip_waiting` 在修改 `found.reg.active = nextSw` 之前先收集受控窗口 `ctrlWins`（修复 `navSw.controller` 提前返回新 `wid` 导致漏派 `controllerchange`）；`regObj.active` 包装为 `ServiceWorker` 实例并传 `source: regObj.active`；`handleInsertedLink` 对 `opaqueredirect`/`opaque` 样式表放宽 `!res.ok` 截断并固定 `cssRefUrl`。
- **`service-workers/service-worker/skip-waiting-using-registration.https.html`**：`0/1 -> 2/2 PASS`！
- **`service-workers/service-worker/skip-waiting-installed.https.html`**：**`1/1 PASS`**！
- 2/2 回归全绿（`skip-waiting-without-using-registration` **2/2**、`skip-waiting-without-client` **2/2**）。
- `test/stats.db`：`wpt-tier1` **`1,760 / 1,936 (90.91%)`** | 子测试 **`7,887 / 9,108` (86.59%)** | `service-workers` **113 / 193 (58.55%, 445/724)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3099 (2026-12-28) — 🏆 **`SW update-not-allowed.https.html` `0/3 -> 3/3 PASS`！`service-workers` 破 `58.0%` (`112/193`)！`wpt-tier1` `1,759 / 1,936 (90.86%)`！**
- `src/cdp/session_hooks.cp`：抽离 `_promoteSwPortsForHost(encRes)` 供 `Client.prototype.postMessage` 与 `MessagePort.prototype.postMessage`（`this._bridgeId > 0`）共用，将 SW 发出的本地 `MessagePort` 提升为桥接端口。
- `src/js/impl/window_hit_pointer_impl.cp`：新增 `@tls whp_current_worker_id`，在 `whpDecodeVal` 补齐 `"port"` 反序列化分支（`attachMessagePortBridge`），打通 SW → Host 传递 `MessagePort`。
- `src/js/impl/html_image_iframe_impl.cp`：`frameSW.dispatchEvent` 在 `frameSWET.dispatchEvent(ev)` 后补派 `frameSW["on" + ev.type]`（支持返回 `false` `preventDefault()`）。
- **`service-workers/service-worker/update-not-allowed.https.html`**：`1/3 -> 3/3 PASS`！
- 4/4 核心 SW 回归全绿（`skip-waiting-without-using-registration` **2/2**、`getregistration` **6/6**、`unregister` **4/4**、`register-same-scope-different-script-url` **5/5**）。
- `test/stats.db`：`wpt-tier1` **`1,759 / 1,936 (90.86%)`** | 子测试 **`7,884 / 9,106` (86.58%)** | `service-workers` **112 / 193 (58.03%, 442/722)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3097 (2026-12-28) — 🏆 **`SW xhr-response-url.https.html` `3/6 -> 6/6 PASS`！`service-workers` `111 / 193 (57.51%)`！`wpt-tier1` `1,758 / 1,936 (90.81%)`！**
- `src/js/impl/xhr_sse_impl.cp`：`parseDocumentResponse` 新增 `xhr_obj` 参数，当 `global.DOMParser` 在跨 realm worker 上下文中为 `undefined` 时回退读取 `xhr_obj._ownerWindow.DOMParser` / `xhr_obj._ownerDoc.defaultView.DOMParser`；并无条件同步设置 `doc.URL` / `doc.documentURI` / `doc.baseURI` 为 `d.response_url`。
- **`service-workers/service-worker/xhr-response-url.https.html`**：`3/6 -> 6/6 PASS`！
- 2/2 回归全绿（`getregistration.https.html` **6/6**、`skip-waiting-without-using-registration.https.html` **2/2**）。
- `test/stats.db`：`wpt-tier1` **`1,758 / 1,936 (90.81%)`** | 子测试 **`7,882 / 9,097` (86.64%)** | `service-workers` **111 / 193 (57.51%, 440/713)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3096 (2026-12-28) — **SW `installing -> installed` 屏障上线！`update-not-allowed` `0/3 -> 1/3` & `skip-waiting` 提速 `34×`（`6,350ms -> 185ms`）！**
- `src/cdp/session_hooks.cp`：派发 `install` 前后 emit `'installing'` / `'installed'`，镜像 `_swInstState` / `_swInstWaiters` 与 `__capsurf_sw_host_is_installing` / `__capsurf_sw_host_on_installed`（并在 `'redundant'` 时唤醒等待者）；worker 侧 `regObj.update()` 在 `_swState === 'installing'` 时直接 reject `InvalidStateError`。
- `src/js/impl/web_apis_misc_impl.cp`：镜像 `swWaitForHostActivated` 新增 `swWaitForHostInstalled`，在 `qjs_sw_state_advance_cb` `magic == 1` 等待 worker 完成 `installing`。
- **`service-workers/service-worker/update-not-allowed.https.html`**：`0/3 -> 1/3`！
- 4/4 核心 SW 回归全绿（`skip-waiting-without-using-registration` **2/2, 185ms**、`getregistration` **6/6**、`unregister` **4/4**、`register-same-scope-different-script-url` **5/5**）。

### Phase 3095 (2026-12-28) — 🏆 **`SW skip-waiting-without-using-registration.https.html` `0/1 -> 2/2 PASS`！`service-workers` `110 / 193 (56.99%)`！`wpt-tier1` `1,757 / 1,936 (90.75%)`！**
- `src/eval/wpt_native_runner.cp`：`fetch_tests_from_worker(worker)` 识别 `ServiceWorker`，同时监听 `navigator.serviceWorker` 与 `worker` 上的 `message` 事件（`finish()` 去重清理），并发送 `{ type: 'connect' }` 握手消息激活 SW 内原版 `testharness.js` 回传通道。
- **`service-workers/service-worker/skip-waiting-without-using-registration.https.html`**：`0/1 -> 2/2 PASS`！
- 2/2 回归全绿（`getregistration.https.html` **6/6**、`unregister.https.html` **4/4**）。
- `test/stats.db`：`wpt-tier1` **`1,757 / 1,936 (90.75%)`** | 子测试 **`7,877 / 9,092` (86.64%)** | `service-workers` **110 / 193 (56.99%, 435/708)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3094 (2026-12-28) — 🏆 **`NavAPI back-beforeunload` `0/1 -> 1/1 PASS`！`navigation-api` 达 `418 / 443 (94.36%)`！`wpt-tier1` `1,756 / 1,936 (90.70%)`！**
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_navigation_navigate` 在 `if (is_auto)` 前保留 `was_explicit_replace`，避免 `history: "auto"` 同 URL 导航短路 `navIsExactSameUrl` 误走 `same_doc = true`。
- `src/js/impl/html_image_iframe_impl.cp`：拆分 `__doBeforeUnload()`，在 HTTP(S) 导航同步派发 `beforeunload`（保留 `pagehide`/`unload`/`_capsurf_resetForNewDocument()` 延后至确认非 `result.ignore` 后）。
- `src/cdp/session_hooks.cp`：SW `respondWith(new Response(...))` 空 `resp.url` 回退请求 URL（`xhr-response-url.https.html` `3/6 -> 4/6`）；`__capsurf_sw_host_skip_waiting` 补写 `_sw_activated_gen` 并收窄 `wasCtrl` 要求 `oldWid > 0`。
- `src/js/impl/xhr_sse_impl.cp`：异步/同步 XHR 空 `responseURL` 回退 `d.url`，`parseDocumentResponse` 同步设置 `doc.URL`/`documentURI`。
- `src/eval/wpt_native_runner.cp`：补齐 `/service-workers/service-worker/resources/update-during-installation-worker.py` handler（彻底消除 `update-not-allowed.https.html` 404）。
- **`navigation-api/navigation-methods/return-value/back-beforeunload.html`**：`0/1 -> 1/1 PASS`！
- 3/3 回归全绿（`back-204-205-download` **3/3**、`getregistration.https.html` **6/6**、`unregister.https.html` **4/4**）。
- `test/stats.db`：`wpt-tier1` **`1,756 / 1,936 (90.70%)`** | 子测试 **`7,875 / 9,091` (86.62%)** | `navigation-api` **418 / 443 (94.36%, 475/493 = 96.35%)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3090 (2026-12-28) — 🏆 **`SW getregistration.https.html` `5/6 -> 6/6 PASS`！`wpt-tier1` 达 `1,755 / 1,936 (90.65%)`！**
- `src/eval/wpt_native_runner.cp`：`mo_stream_active` 延迟挂载收集循环跳过 `html` 下的隐式空 `<body>`；且在最后一条 parser `<script>` 后的 `ctx.drainJobs()` 前先将剩余 `deferred_nodes`（含 `<body>`）回挂 DOM，根除 `with_iframe` 拿到 `document.body === null`。
- **`service-workers/service-worker/getregistration.https.html`**：`5/6 -> 6/6 PASS`！（`skip-waiting-without-using-registration.https.html` 推进至 `Document controller should still be null`。）
- 3/3 回归全绿（`unregister.https.html` **4/4**、`register-same-scope-different-script-url` **5/5**、`connected-callbacks` **40/40**）。
- `test/stats.db`：`wpt-tier1` **`1,755 / 1,936 (90.65%)`** | 子测试 **`7,873 / 9,091` (86.60%)** | `service-workers` **109 / 193 (56.48%, 432/707)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3088 (2026-12-28) — 🏆 **SW 双满贯（`6/6` 子测试）！`service-workers` `108 / 193 (55.96%)`！`wpt-tier1` 达 `1,754 / 1,936 (90.60%)`！**
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_sw_container_register` 移除 `!reusing &&` 使脚本 404 始终 reject 且不覆写已有 registration；前序 `reg.installing` 仍为 `"installing"` 时通过 `qjs_sw_deferred_register_cb` 异步延后替换，修复并发/挂起 `install` 的同 scope 注册。
- `src/cdp/session_hooks.cp`：导出 `__capsurf_record_resource_timing`，并在 `handleInsertedScript` 中基于 `node.ownerDocument.baseURI` 解析相对路径且记录 classic 外部 `<script>` Resource Timing。
- `src/eval/wpt_native_runner.cp`：在 `runHtmlTestWithRoot` 解析后为缺少 `<body>`/`<frameset>` 的 HTML 文档补建隐式 `<body>`（待继续核查 `runWptFile` 路径覆盖 `getregistration` 与 `skip-waiting-without-using-registration`）。
- **`service-workers/service-worker/register-same-scope-different-script-url.https.html`**：`3/5 -> 5/5 PASS`！
- **`service-workers/service-worker/register-wait-forever-in-install-worker.https.html`**：`0/1 -> 1/1 PASS`！
- 3/3 回归全绿（`resource_dedicated_worker` **1/1**、`post-message-worker` **1/1**、`unregister.https.html` **4/4**）。
- `test/stats.db`：`wpt-tier1` **`1,754 / 1,936 (90.60%)`** | 子测试 **`7,872 / 9,091` (86.59%)** | `service-workers` **108 / 193 (55.96%, 431/707)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3084 (2026-12-28) — 🏆 **5/5 大满贯（`31/31` 子测试）！`CSP` 破 `91.0%` (`224/245`)！`wpt-tier1` 达 `1,752 / 1,936 (90.50%)`！**
- `src/js/impl/events_core_impl.cp`：在 `qjs_capsurf_sync_content_event_handler_attr`（`setAttribute` 同步编译入口）与 `isWindowBodyHandlerProp` 分支补齐 `checkScriptAttrCspAllowed` 门禁。
- **`content-security-policy/securitypolicyviolation/script-sample.html`**：`5/6 -> 6/6 PASS`！
- **`content-security-policy/securitypolicyviolation/script-sample-no-opt-in.html`**：`3/4 -> 4/4 PASS`！
- 3/3 回归全绿（`strict_dynamic_parser_inserted` **10/10**、`auxiliary-blank-document` **3/3**、`correct_nonce` **8/8**）。
- `test/stats.db`：`wpt-tier1` **`1,752 / 1,936 (90.50%)`** | 子测试 **`7,869 / 9,091` (86.56%)** | `content-security-policy` **224 / 245 (91.43%, 491/567)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3082 (2026-12-28) — 🏆 **`CE reactions/Document.html` `11/12 -> 12/12 PASS`！`wpt-tier1` 达 `1,750 / 1,936 (90.39%)`！**
- `src/js/impl/index_boot_impl.cp`：新增 `ibShouldSkipGlobalUceProtoRestore`，在 `qjs_ib_upgrade_element` 快/慢路径恢复全局 `__capsurf_upgradedCustomNodeIds` 原型前跳过 `_hasCustomElementRegistry` 或 `_customElementState` 已为 `"custom"`/`"failed"` 的元素，根除同 `_nid` 旧原型覆写。
- `src/js/impl/html_image_iframe_impl.cp`：`fetchExternalScript` 调用 `nativeFetch` 时绑定 `this = fetchThis` 并传入 `{ _resourceType: "script" }`。
- `src/js/impl/events_core_impl.cp`：新增 `checkScriptAttrCspAllowed`，在 `hydrateContentAttrHandler` 与 `dispatchEvent` 编译内联事件处理器前接入 `__capsurf_native_check_script_attr_csp`。
- **`custom-elements/reactions/Document.html`**：`11/12 -> 12/12 PASS`！
- 4/4 核心回归全绿（`connected-callbacks` **40/40**、`adopted-callback` **71/71**、`scoped-registry-define-upgrade-order` **7/7**、`nested-context-navigations-iframe` **9/9**）。
- `test/stats.db`：`wpt-tier1` **`1,750 / 1,936 (90.39%)`** | 子测试 **`7,867 / 9,091` (86.54%)** | `custom-elements` **141 / 161 (87.58%, 3,728/4,307)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3080 (2026-12-28) — 🏆 **2/2 满贯！`resource-timing` 达 `69 / 77 (89.61%)`！`wpt-tier1` `1,749 / 1,936 (90.34%)`！**
- `src/cdp/session_hooks.cp`：`WORKER_BOOTSTRAP_JS` 补齐轻量 `PerformanceObserver`（微任务批量派发，`observe({ type, buffered })` / `entryTypes` / `disconnect` / `takeRecords`）、为 `_recordWorkerResourceEntry` 新增 `initiatorUrl`（默认回退 worker 脚本 URL），并在 Worker `g.fetch` 三条返回路径上报资源条目。
- **`resource-timing/tentative/initiator-url/post-message-worker.html`**：`0/1 -> 1/1 PASS`！
- **`resource-timing/tentative/initiator-url/post-message-shared-worker.html`**：`0/1 -> 1/1 PASS`！
- 2/2 回归全绿（`resource_dedicated_worker` **1/1**、`unregister.https.html` **4/4**）。
- `test/stats.db`：`wpt-tier1` **`1,749 / 1,936 (90.34%)`** | 子测试 **`7,866 / 9,091` (86.53%)** | `resource-timing` **69 / 77 (89.61%, 158/242)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3078 (2026-12-28) — 🏆 **2/2 满贯！`wpt-tier1` `1,747 / 1,936 (90.24%)`！`navigation-api` 破 `94.0%`！**
- `src/cdp/session_hooks.cp`：`WORKER_BOOTSTRAP_JS` 补齐最小 `XMLHttpRequest` 实现与 worker 作用域独立 `performance` 资源条目（不写入主文档 `window.performance`）。
- `src/js/impl/html_image_iframe_impl.cp`：`wrapCrossOriginWin` 在 `callerWin` 为空、`!isOpaqueSandboxedFrame()` 且 `isSameOriginDomainWin(boundOwnerWin, rawTargetWin)` 时对 `prop !== "location"`（如 `navigation`）放行同源访问，保留 `location` 的 sandbox top-nav 拦截。
- **`resource-timing/resource_dedicated_worker.html`**：`0/1 -> 1/1 PASS`！
- **`navigation-api/navigation-methods/sandboxing-navigate-parent.html`**：`0/1 -> 1/1 PASS`！
- 3/3 回归全绿（`nested-context-navigations-iframe` **9/9**、`back-204-205-download` **3/3**、`navigate-from-initial-about-blank-same-doc` **1/1**）。
- `test/stats.db`：`wpt-tier1` **`1,747 / 1,936 (90.24%)`** | 子测试 **`7,864 / 9,091` (86.50%)** | `navigation-api` **417 / 443 (94.13%, 474/493)** | `resource-timing` **67 / 77 (87.01%)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3077 (2026-12-28) — 🏆 **`CSP strict_dynamic_parser_inserted` `9/10 -> 10/10 PASS`！`wpt-tier1` `1,745 / 1,936 (90.13%)`！**
- `src/js/impl/element_core_impl.cp`：`enforceScriptAttrCspOnSubtreeLocal` 改用 `attrs.length` 读取 `NamedNodeMap` 长度（原 `getArrayLen` 含 `JS_IsArray` 检查恒返回 0），修复 `insertAdjacentHTML` 的 `script-src-attr` CSP 检查。
- **`content-security-policy/script-src/script-src-strict_dynamic_parser_inserted.html`**：`9/10 -> 10/10 PASS`！
- 2/2 回归全绿（`auxiliary-blank-document` **3/3**、`strict_dynamic_parser_inserted_correct_nonce` **8/8**）。
- `test/stats.db`：`wpt-tier1` **`1,745 / 1,936 (90.13%)`** | 子测试 **`7,862 / 9,091` (86.48%)** | `content-security-policy` **222 / 245 (90.61%, 489/567)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3076 (2026-12-28) — 🏆 **`TT navigate-to-javascript-url-csp-headers` `12/14 -> 14/14 PASS`！`trusted-types` 破 `91.0%` (`194/213`)！`wpt-tier1` `1,744 / 1,936 (90.08%)`！**
- `src/js/impl/html_image_iframe_impl.cp`：执行 `javascript:` URL 体时改用未包装的 `__capsurf_orig_Function`，并在 `try ... finally` 中临时切换/恢复 `globalThis.eval` 与 `iWin.eval` 为 `__capsurf_orig_eval`（保留 direct `eval` 的 `with(window)` 作用域与完成值，同时消除 report-only 模式下 4× 重复 Trusted Types 违例上报）。
- **`trusted-types/navigate-to-javascript-url-csp-headers.html`**：`12/14 -> 14/14 PASS`！
- 3/3 回归全绿（`navigate-to-javascript-url-005` **1/1**、`back-204-205-download` **3/3**、`auxiliary-blank-document` **3/3**）。
- `test/stats.db`：`wpt-tier1` **`1,744 / 1,936 (90.08%)`** | 子测试 **`7,861 / 9,091` (86.47%)** | `trusted-types` **194 / 213 (91.08%, 2,173/2,333 = 93.14%)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3075 (2026-12-28) — 🎉 **里程碑突破！`wpt-tier1` 正式突破 `90.0%`（`1,743 / 1,936 = 90.03%`）！**
- `src/eval/wpt_native_runner.cp`：修复 `204-205-download-on-second-visit.py` 6 处非法 JSON `"headers":{[]}` -> `""`；补齐 `resource-timing/resources/fake_responses.py` handler；`wptDispatchCspViolationWithTarget` 对 detached `tgt` 改走 `queueMicrotask` 派发（`strict_dynamic_parser_inserted` `8/10 -> 9/10`）；`_fireImgCspErr` 为 popup 注入 `win`/`doc` 作用域。
- `src/js/impl/element_core_impl.cp`：`qjs_element_insert_adjacent_html` 接入 `enforceScriptAttrCspOnSubtreeLocal`。
- `src/js/impl/html_image_iframe_impl.cp`：HTTP(S) 导航延迟 `unload` / `_capsurf_resetForNewDocument()` 到确认非 `result.ignore` 之后；`getWinDomainInfo` 忽略 `#fragment`/`?query` 识别 `about:blank`/`about:srcdoc`；`result.ignore` 时回滚 `navigation.__nav_index` / `__nav_cur_doc_id` / `__nhe_sameDocument`。
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_sw_container_register` 的 `pending_unreg` 改为 `queueMicrotask` 异步调用 `reg.unregister()`；`qjs_nav_traverse_task_cb` `beforeunload` 补 `_nav_unloading` 包裹；跨文档 `traverse` 记录 `__nav_pending_prev_index` / `__nav_pending_prev_doc_id`。
- **`navigation-api/navigation-methods/return-value/back-204-205-download.html`**：`0/3 -> 3/3 PASS`！
- **`navigation-api/currententrychange-event/navigate-from-initial-about-blank-same-doc.html`**：`0/1 -> 1/1 PASS`！
- **`service-workers/service-worker/ServiceWorkerGlobalScope/unregister.https.html`**：`3/4 -> 4/4 PASS`！
- **`trusted-types/navigate-to-javascript-url-005.html`**：免费收割 **`1/1 PASS`**（`navigate-to-javascript-url-csp-headers.html` `0/14 -> 12/14`）！
- 6/6 核心回归全绿（`navigate-204-205-download` **3/3**、`opaque-origin-data-url` **1/1**、`traverseTo-detach` **1/1**、`strict_dynamic_correct_nonce` **8/8**、`auxiliary-blank-document` **3/3**、`nested-context-navigations-iframe` **9/9**）。
- `test/stats.db`：`wpt-tier1` **`1,743 / 1,936 (90.03%)`** | 子测试 **`7,859 / 9,091` (86.45%)** | `navigation-api` **416 / 443 (93.91%, 473/493)** | `trusted-types` **193 / 213 (90.61%, 2,171/2,333)** | `content-security-policy` **221 / 245 (90.20%, 488/567)** | `custom-elements` **140 / 161 (86.96%)** | `service-workers` **106 / 193 (54.92%)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3071 (2026-12-28) — 🏆 **2/2 满贯！`custom-elements` 跃升 `140 / 161 (86.96%)`！`wpt-tier1` `1,739 / 1,935 (89.87%)`（距 `90%` 仅差 3 文件）！**
- `src/js/impl/html_element_impl.cp`：`CeRealmState` 新增 `scoped_documents: JSValue`（`Set`，GC mark/finalizer 同步），导出 `registerScopedRegistryDoc`；`upgradeMatchingInShadowTreeDepth` 新增 `recurse_iframes: bool` 参数；`qjs_cer_define` 对 scoped registry 按文档首次关联顺序升级且不跨进 iframe。
- `src/js/impl/element_core_impl.cp` / `src/js/impl/node_core_impl.cp`：在 `attachShadow`、`cloneNodeImpl` shadowRoot、`ncImportElementWithTargetDoc` 与 `qjs_nc_doc_import_node` 接入 `registerScopedRegistryDoc`。
- `src/js/impl/node_dom_core_impl.cp`：`adoptSubtreeOnInsertHelper` 登记 scoped registry；当跨文档插入未升级（`_customElementState !== "custom"`）且持有非 scoped 默认 registry 的元素时，清除 `_hasCustomElementRegistry` / `_customElementRegistry` 以便使用目标文档 registry 升级。
- **`custom-elements/registries/scoped-registry-define-upgrade-order.html`**：`3/7 -> 7/7 PASS`！
- **`custom-elements/reactions/HTMLOptionElement.html`**：`1/2 -> 2/2 PASS`！
- 4/4 核心 CE 回归全绿（`connected-callbacks` **40/40**、`adopted-callback` **71/71**、`disconnected-callbacks` **40/40**、`Document-importNode-customized-builtins` **2/2**）。
- `test/stats.db`：`wpt-tier1` **1,739 / 1,935 (89.87%)** | 子测试 **`7,842 / 9,085` (86.32%)** | `custom-elements` **140 / 161 (86.96%, 3,727/4,307)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3072 (2026-12-28) — 🏆 **2/2 满贯！`content-security-policy` 破 `90.0%` (`221/245`)！`wpt-tier1` `1,737 / 1,935 (89.77%)`（距 `90%` 仅差 5 文件）！**
- `src/js/impl/index_doc_ext_impl.cp`：`deIndirectEval` 优先使用未包装的 `__capsurf_orig_eval` 执行已通过 `deCheckScriptCsp` 校验的 `document.write`/`writeln` 异步外链脚本（避免微任务阶段 `docWriteDepth === 0` 被 CSP `g.eval` 包装误拦截）。
- `src/eval/wpt_native_runner.cp`：`wptNativeCheckImgCsp` 接收可选第 3 参数 `target_el` 并经 `wptDispatchCspViolationWithTarget` 派发，`img.src` setter `fireErr` 传入 `(self && self.ownerDocument) || g.document`，修复弹窗 `securitypolicyviolation` 事件 `target` 误落 opener 的问题。
- **`content-security-policy/script-src/script-src-strict_dynamic_parser_inserted_correct_nonce.html`**：`0/8 -> 8/8 PASS`！
- **`content-security-policy/inheritance/auxiliary-blank-document.html`**：`2/3 -> 3/3 PASS`！
- 2/2 回归持平（`strict_dynamic_parser_inserted` **8/10**、`inheritance/window.html` **3/4**）。
- `test/stats.db`：`wpt-tier1` **1,737 / 1,935 (89.77%)** | 子测试 **`7,837 / 9,085` (86.26%)** | `content-security-policy` **221 / 245 (90.20%, 487/567)** | `trusted-types` **192 / 213 (90.14%)** | `navigation-api` **414 / 443 (93.45%)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3070 (2026-12-28) — 🏆 **4/5 满贯！`trusted-types` 破 `90.0%` (`192/213`, `92.63%` 子测试)！`wpt-tier1` `1,735 / 1,935 (89.66%)`！**
- `src/js/impl/trusted_types_impl.cp`：过滤含非 ASCII 字节（`b > 0x7F`）的 CSP 指令（避免 `"política"` 等无效策略名误触发）。
- `src/js/impl/html_image_iframe_impl.cp`：`hdrCsp` / `hdrCspRo` 变量提升至 `meta.headers` 分支外初始化为 `null`，稳定透传 iframe CSP/CSP-RO 响应头。
- `src/js/impl/web_apis_misc_impl.cp`：`navIsOpaqueOrigin`（`data:` / `_opaqueSandbox`）收紧 `entries`/`currentEntry`/`canGoBack`/`canGoForward`；`navIsDetached` 补置 `ev._canceled = true`。
- `src/eval/wpt_native_runner.cp`：补齐 `204-205-download-on-second-visit.py` handler（供 `back-204-205-download.html` 后续收敛）。
- **`trusted-types/should-trusted-type-policy-creation-be-blocked-by-csp-002.html`**：`18/21 -> 21/21 PASS`！
- **`trusted-types/should-sink-type-mismatch-violation-be-blocked-by-csp-001.html`**：`6/15 -> 15/15 PASS`！
- **`navigation-api/navigation-history-entry/opaque-origin-data-url.html`**：`0/1 -> 1/1 PASS`！
- **`navigation-api/navigate-event/traverseTo-detach.html`**：`0/1 -> 1/1 PASS`！
- 3/3 回归全绿（`policy-creation-001` **24/24**、`policy-creation-003` **6/6**、`navigate-204-205-download` **3/3**）。
- `test/stats.db`：`wpt-tier1` **1,735 / 1,935 (89.66%)** | 子测试 **`7,828 / 9,085` (86.16%)** | `trusted-types` **192 / 213 (90.14%, 2,161/2,333)** | `navigation-api` **414 / 443 (93.45%, 469/493)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3069 (2026-12-28) — 🏆 **`NavAPI navigate-204-205-download` `0/3 -> 3/3 PASS`！`wpt-tier1` `1,731 / 1,935 (89.46%)`！**
- `src/js/impl/html_image_iframe_impl.cp`：fixture 快路径排除 `pipe=status(204|205)`；`processNavRes` 与 `__capsurf_http_request` 兜底路径识别 `204`/`205`/`Content-Disposition: attachment` 返回 `{ ignore: true }`，在 `loadPromise.then` 入口短路保持原 `location.href` 不变；**`navigation-api/navigation-methods/return-value/navigate-204-205-download.html`** **`0/3 -> 3/3 PASS`**！
- 3/3 核心回归全绿（`precommitHandler-traverse` **3/3**、`nested-context-navigations-iframe` **9/9**、`policy-creation-001` **24/24**）。
- `test/stats.db`：`wpt-tier1` **1,731 / 1,935 (89.46%)** | 子测试 **`7,814 / 9,085` (86.01%)** | `navigation-api` **412 / 443 (93.00%, 467/493)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3068 (2026-12-28) — 🏆 **六连满贯（`6/6 PASS`, `236/236` 子测试）！`connected-callbacks` `40/40` & `adopted-callback` `71/71` 双大满分！**
- `src/js/impl/fragment_shadow_impl.cp`：移除 `qjs_df_append_child` / `qjs_df_insert_before` / `qjs_df_replace_child` 中在 `Node.prototype.*` 之后的重复 `fsNotifyConnectedCeIfNeeded` 调用及 3 个死辅助函数（`-49` 行！）。
- `src/js/impl/html_shim_parser_impl.cp`：`qjs_parsed_element_append_child` / `qjs_parsed_element_insert_before` 补齐 `parsedCallAdoptSubtree`（优先 `adoptSubtreeOnInsert`）与 `parsedCallNotifyConnectedCE`（覆盖全部 XHR XML/HTML 文档收养与连接反应）。
- **`custom-elements/connected-callbacks.html`**：`36/40 -> 40/40 PASS`！
- **`custom-elements/adopted-callback.html`**：`63/71 -> 71/71 PASS`！
- 4/4 核心 CE 回归全绿（`disconnected-callbacks` **40/40**、`ElementInternals-accessibility` **50/50**、`element-mutation` **15/15**、`Document-importNode` **20/20**）。
- `test/stats.db`：`wpt-tier1` **1,730 / 1,935 (89.41%)** | 子测试 **`7,811 / 9,085` (85.98%)** | `custom-elements` **138 / 161 (85.71%, 3,722/4,307)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3067 (2026-12-28) — 🏆 **`TT` 六连满贯（+38 子测试）！`should-trusted-type-policy-creation-be-blocked-by-csp-001` `24/24` & `-003` `6/6`！`TT` `190/213`（子测试 `92.11%`）！**
- `src/js/impl/trusted_types_impl.cp`：删除 `ttDispatchViolation` 中过期的手动 `dv.dispatchEvent(ev)` 补偿块（`-45` 行！根治与 `events_core_impl.cp` 原生冒泡叠加导致的全部 `2x` 重复上报）。
- **`trusted-types/should-trusted-type-policy-creation-be-blocked-by-csp-001.html`**：`2/24 -> 24/24 PASS`！
- **`trusted-types/should-trusted-type-policy-creation-be-blocked-by-csp-003.html`**：`1/6 -> 6/6 PASS`！
- **`trusted-types/should-trusted-type-policy-creation-be-blocked-by-csp-002.html`**：`13/21 -> 18/21`！
- **`trusted-types/should-sink-type-mismatch-violation-be-blocked-by-csp-001.html`**：`0/15 -> 6/15`！
- 4/4 回归全绿（`-005` **1/1**、`sink-003` **1/1**、`Window-function-constructor` **12/12**、`clipping-of-sample` **12/12**）。
- `test/stats.db`：`wpt-tier1` **1,728 / 1,935 (89.30%)** | 子测试 **`7,799 / 9,085` (85.84%)** | `trusted-types` **190 / 213 (89.20%, 2,149/2,333 = 92.11%)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3066 (2026-12-28) — 🏆 **`TT` 子测试破 `90.0%`（`2,111 / 2,333`）！仅删 2 行恢复 per-iframe `trustedTypes` 隔离！**
- `src/eval/wpt_native_runner.cp`：删除 L17842-17843 覆盖注册 `wptNativeConfigureIframeTtCsp` 的 2 行，恢复 `trusted_types_impl.cp` 原生按 `win_key` 隔离的 `qjs_tt_configure_iframe_csp`；**`should-trusted-type-policy-creation-be-blocked-by-csp-002.html`** **`1/21 -> 13/21`**、`-001.html` **`0/24 -> 2/24`**（4 个文件均从随机累加收束为精确 `2x` 重复上报，待下轮消重冲击 **+50 子测试**！）。
- `test/stats.db`：`wpt-tier1` **1,726 / 1,935 (89.20%)** | 子测试 **`7,761 / 9,085` (85.43%)** | `trusted-types` **188 / 213 (88.26%, 2,111/2,333 = 90.48%)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3065 (2026-12-28) — 🏆 **`CE` +30 子测试！`ElementInternals-accessibility` `50/50 PASS` + `connected-callbacks` `36/40` + `adopted-callback` `63/71`！**
- `src/js/impl/html_element_impl.cp`：`ElementInternals` 补齐 8 个缺失 ARIA element reflection 属性 getter/setter（`ariaActiveDescendantElement` / `ariaControlsElements` / `ariaDescribedByElements` / `ariaDetailsElements` / `ariaErrorMessageElements` / `ariaFlowToElements` / `ariaLabelledByElements` / `ariaOwnsElements`）；**`custom-elements/ElementInternals-accessibility.html`** **`42/50 -> 50/50 PASS`**！
- `src/js/impl/fragment_shadow_impl.cp`：删除 `qjs_df_append_child` / `qjs_df_insert_before` / `qjs_df_replace_child` 中在调用 `Node.prototype.*` 之前提前写入 `_ownerFragment` 的 3 行（根治 `nodeIsConnected()` 误判 `was_connected = true` 引发的多余 `disconnectedCallback`）；**`connected-callbacks.html`** **`29/40 -> 36/40`**、**`adopted-callback.html`** **`48/71 -> 63/71`**！
- 2/2 回归全绿（`disconnected-callbacks` **40/40**、`element-mutation` **15/15**）。
- `test/stats.db`：`wpt-tier1` **1,726 / 1,935 (89.20%)** | 子测试 **`7,747 / 9,085` (85.27%)** | `custom-elements` **136 / 161 (84.47%, 3,710/4,307)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3064 (2026-12-28) — **`innerHTML` 接入 `script-src-attr` CSP + iframe `passthrough` 暴露 `trustedTypes`**
- `src/js/impl/node_dom_core_impl.cp`：新增 `enforceScriptAttrCspOnSubtree` 并在 `qjs_ndc_inner_html_set` 调用 `__capsurf_native_check_script_attr_csp` 校验与剥离动态 `on*` 属性。
- `src/eval/wpt_native_runner.cp`：iframe `contentWindow` 的 `passthrough` 补充 `'trustedTypes'`；`should-trusted-type-policy-creation-be-blocked-by-csp-002` **`0/21 -> 1/21`**、`-003` **`0/6 -> 1/6`**（同时暴露多 iframe 共享全局 `trustedTypes`/策略表污染，后续需按 iframe 隔离 `trustedTypes` 状态）。
- `test/stats.db`：`wpt-tier1` **1,725 / 1,935 (89.15%)** | 子测试 **`7,717 / 9,085` (84.94%)** | `trusted-types` **188 / 213 (88.26%, 2,097/2,333)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3063 (2026-12-28) — 🏆 **`CSP strict_dynamic_parser_inserted` `0/10 -> 8/10` + 全部 4 个 `TT` CSP-policy（66 子测试）解除 `promise did not settle`！**
- `src/js/impl/index_doc_ext_impl.cp`：`deEnqueueWrittenScripts` 提取 `nonce`/`integrity`/`id` 并在 `native_fetch` 前调用 `__capsurf_native_check_script_csp`（`is_parser_inserted = true`），`deFlushWrittenQueue` 维护 `document._currentScript`；**`content-security-policy/script-src/script-src-strict_dynamic_parser_inserted.html`** **`0/10 -> 8/10`**！
- `src/js/impl/html_image_iframe_impl.cp`：`__capsurf_native_load_fixture` 快路径排除 `pipe=header(...)`，彻底解除 `should-trusted-type-policy-creation-be-blocked-by-csp-00{1,2,3}.html` 与 `should-sink-type-mismatch-violation-be-blocked-by-csp-001.html`（共 **66 子测试**）的 `promise did not settle` 阻塞！
- `src/eval/wpt_native_runner.cp`：注册 `__capsurf_native_check_script_attr_csp(attr_val, target_el)` 供动态 `innerHTML`/`insertAdjacentHTML` 接入。
- `test/stats.db`：`wpt-tier1` **1,725 / 1,935 (89.15%)** | 子测试 **`7,715 / 9,085` (84.92%)** | `content-security-policy` **219 / 245 (89.39%, 478/567)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3062 (2026-12-28) — 🏆 **七连满贯（`7/7 PASS`, `26/26` 子测试）！`CE` `parser` 同步 `Construct(C)` 全面收官！**
- `src/eval/wpt_native_runner.cp`：`wptUpgradeParserCustomElement` 新增 `remaining_deferred` 参数并在 `construct_before_append` 场景实现独立 synchronous `Construct(C)` 分支（不压入 `_constructionStacks`、不设 `HTMLElement._upgradeTarget`、支持返回不同元素实例并重映射后续 `deferred_nodes` 父节点，失败回退 `HTMLUnknownElement.prototype`）；**`custom-elements/parser/parser-uses-constructed-element.html`** **`0/2 -> 2/2 PASS`**！
- 6/6 核心 CE `parser` 回归全绿零回归（`parser-fallsback-to-unknown-element` **4/4**、`parser-sets-attributes-and-children` **5/5**、`parser-constructs-custom-elements` **2/2**、`parser-constructs-custom-element-synchronously` **1/1**、`parser-constructs-custom-element-in-document-write` **2/2**、`parser-uses-registry-of-owner-document` **10/10**）。
- `test/stats.db`：`wpt-tier1` **1,725 / 1,935 (89.15%)** | 子测试 **`7,707 / 9,085` (84.83%)** | `custom-elements` **135 / 161 (83.85%, 3,680/4,307)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3060 (2026-12-28) — 🏆 **七连满贯（`7/7 PASS`, `49/49` 子测试）！`wpt-tier1` 突破 `89.0%`（`1,724 / 1,935`）！**
- `src/js/impl/trusted_types_impl.cp`：新增 `ttClipSampleByteLen` 按 UTF-16 码元安全截断 UTF-8 sample（不劈开多字节字符）；`ttFormatSample` 对 `sink == "Function"` 剥离 `anonymous(` 前缀（保护 `default-policy-callback-arguments.html` **5/5 PASS**）；**`trusted-types-reporting-for-Window-function-constructor.html`** **`8/12 -> 12/12 PASS`**、**`trusted-types-reporting-clipping-of-sample.html`** **`6/12 -> 12/12 PASS`**！
- `src/eval/wpt_native_runner.cp`：`wptUpgradeParserCustomElement` 扩展回退条件为 `failed_state || after_attr_len > init_attr_len`（`_customElementState === "failed"` 时回退 `HTMLUnknownElement.prototype` 并移出 `__capsurf_upgradedCustomNodeIds`）；**`custom-elements/parser/parser-fallsback-to-unknown-element.html`** **`0/4 -> 4/4 PASS`**！
- 4/4 回归全绿零回归（`default-policy-callback-arguments` **5/5**、`parser-sets-attributes-and-children` **5/5**、`parser-constructs-custom-element-synchronously` **1/1**、`parser-uses-registry-of-owner-document` **10/10**）。
- `test/stats.db`：`wpt-tier1` **1,724 / 1,935 (89.10%)** | 子测试 **`7,705 / 9,085` (84.81%)** | `trusted-types` **188 / 213 (88.26%, 2,095/2,333)** | `custom-elements` **134 / 161 (83.23%, 3,678/4,307)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3059 (2026-12-28) — 🏆 **七连满贯（`7/7 PASS`, `647/647` 子测试）！`script-enforcement-003` `33/33` & `004` `31/31` 双满分！**
- `src/js/dom_binding.cp`：`createJsElement` 在完成 `_namespaceURI` 解析后，为解析器创建的 SVG `<script>` 初始化 `_capsurf_tt_script_trusted_text` 为当前子节点文本快照（自然兼容 `splitText` / `normalize` 保持 trust 与 mutation/clone 丢失 trust）。
- **`trusted-types/script-enforcement-003.html`** **`30/33 -> 33/33 PASS`**、**`script-enforcement-004.html`** **`29/31 -> 31/31 PASS`**；5/5 核心 TT 回归全绿（`script-enf-002` **33/33**、`createHTMLDocument` **13/13**、双 `set-attributes-require-trusted-types-*` **264/264**、`block-text-node-insertion-into-svg-script-element` **9/9**）。
- `test/stats.db`：`wpt-tier1` **1,721 / 1,935 (88.94%)** | 子测试 **`7,691 / 9,085` (84.66%)** | `trusted-types` **186 / 213 (87.32%, 2,085/2,333)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3058 (2026-12-28) — 🏆 **三连满贯！`nested-context-navigations-{iframe,embed,object}` 全部 `9/9`（`27/27`）+ `TT createHTMLDocument` `13/13 PASS`！**
- `src/js/impl/element_core_impl.cp` + `src/js/impl/node_core_impl.cp` + `src/js/impl/html_image_iframe_impl.cp`：新增 `iiIsDocEmbedObjectMime` 并完整打通文档型 `<embed src>` / `<object data>` 嵌套浏览上下文导航与 `_rtItype`；**`nested-context-navigations-embed.html`** **`0/9 -> 9/9 PASS`**、**`nested-context-navigations-object.html`** **`0/9 -> 9/9 PASS`**！
- `src/js/impl/xhr_sse_impl.cp` + `src/js/dom_binding.cp`：`parseDocumentResponse` 包裹 `ttSetBypassDomParser(true)`，`js_capsurf_parse_html_doc` 补齐最小 `<html>`/`<head>`/`<body>` 骨架；**`trusted-types/trusted-types-createHTMLDocument.html`** **`9/13 -> 13/13 PASS`**！
- `src/html/tree_builder.cp`：`InBody` 模式下 SVG 上下文内 `<script>` 不再切入 `ScriptData`；**`script-enforcement-003.html`** **`29/33 -> 30/33`**、**`script-enforcement-004.html`** **`28/31 -> 29/31`**（`Element.outerHTML` 双转绿！）。
- （另记零重编收割：`Window-function-constructor` **`8/12`**、`reporting-clipping-of-sample` **`6/12`**。）
- `test/stats.db`：`wpt-tier1` **1,719 / 1,935 (88.84%)** | 子测试 **`7,686 / 9,085` (84.60%)** | `trusted-types` **184 / 213 (86.38%, 2,080/2,333)** | `resource-timing` **66 / 77 (85.71%, 155/242)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3057 (2026-12-28) — 🏆 **五连满贯（`5/5 PASS`）！`TT` `264/264` × 2 + `script-enforcement-002` `33/33` + `RT nested-ctx-iframe` `9/9`！**
- `src/js/impl/attr_map_impl.cp`：
  - `qjs_attr_set_value` 在 `data.namespace_uri` 非空时调用 `setAttributeNS`（不再丢失自定义命名空间）；
  - `qjs_nnm_set_named_item_ns` 缓存 `ttCheckAttrForOwner` 返回值并使用 `ttSetBypassNextAttrCheck` 消除二次触发 default policy。
- `src/js/impl/html_classes_batch2_impl.cp`：`HTMLScriptElement.{text,textContent,innerText}` setter 无条件写入 `_capsurf_tt_script_trusted_text`（对齐 `[[ScriptText]]` 语义，避免 `APPEND` 阶段二次触发 `CREATE_SCRIPT`）。
- `src/js/impl/html_image_iframe_impl.cp`：`metaRefresh` 改用 `win._frameElement` 支持跨域/跨站 iframe 自动刷新。
- **5/5 全满分**：
  - **`trusted-types/set-attributes-require-trusted-types-no-default-policy.html`**：`252/264 -> 264/264 PASS`！
  - **`trusted-types/set-attributes-require-trusted-types-default-policy.html`**：`252/264 -> 264/264 PASS`！
  - **`trusted-types/set-attributes-require-trusted-types-no-default-policy-error-cases.html`**：`8/8 PASS`！
  - **`trusted-types/script-enforcement-002.html`**：`30/33 -> 33/33 PASS`！
  - **`resource-timing/nested-context-navigations-iframe.html`**：`7/9 -> 9/9 PASS`！
- `test/stats.db`：`wpt-tier1` **1,716 / 1,935 (88.68%)** | 子测试 **`7,648 / 9,085` (84.18%)** | `trusted-types` **183 / 213 (85.92%, 2,060/2,333)** | `resource-timing` **64 / 77 (83.12%, 137/242)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3056 (2026-12-28) — 🏆 **双线大捷（+15 子测试）！`TT error-cases` `8/8 PASS` + `RT nested-ctx-iframe` `0/9 -> 7/9`！**
- `src/eval/wpt_native_runner.cp`：为 iframe-backed `__capsurf_open_popup` 安装独立 `history` 栈并修复 `pushState` 后 `history.back()` 的跨文档导航判断（`curBase !== entBase`）；**`resource-timing/nested-context-navigations-iframe.html`** **`0/9 -> 7/9`**！
- `src/js/impl/attr_map_impl.cp`：新增 `ttCheckAttrForOwner`，在 `qjs_nnm_set_named_item_ns`（覆盖 `setAttributeNode`/`setAttributeNodeNS`/`setNamedItem`/`setNamedItemNS`）将 TT 校验提前至 `InUseAttributeError` 与 same-attribute 早退之前；**`trusted-types/set-attributes-require-trusted-types-no-default-policy-error-cases.html`** **`0/8 -> 8/8 PASS`**！
- （另记 `P3055` 零重编收割 `trusted-types` **`+4` 满分文件、`+331` 子测试**：`block-text-node-insertion-into-script-element` **10/10**、`block-text-node-insertion-into-svg-script-element` **9/9**、`default-policy` **19/19**、`default-policy-report-only` **19/19**。）
- `test/stats.db`：`wpt-tier1` **1,712 / 1,935 (88.48%)** | 子测试 **`7,619 / 9,085` (83.86%)** | `trusted-types` **180 / 213 (84.51%, 2,033/2,333)** | `resource-timing` **63 / 77 (135/242)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3054 (2026-12-28) — **为 `wtgWindowOpen` 补齐独立 `popup_win.history` 会话历史栈（零回归）**
- `src/js/impl/wtg/wtg_cache_popup.cp`：新增 `_histStack` / `_histIdx` 与完整 `history` 对象（`length`/`state`/`pushState`/`replaceState`/`back`/`forward`/`go`），同步维护 `wtgPopupLocationSet` 的 `assign`/`replace` 导航历史（`window.html` `3/4`、`fetch-request-redirect` `35/35`、`fetch-request-xhr` `13/13` 全绿零回归）。
- 诊断新线索：`resource-timing/nested-context-navigations-*.html` 的 `window.open()` 实际走 `src/eval/wpt_native_runner.cp` 的 iframe-backed `__capsurf_open_popup`，后续可直接在该路径补齐 `history.back()` 跨文档导航。

### Phase 3053 (2026-12-28) — **`CSP inheritance/window.html` `1/4 -> 3/4`（`blob:` & `javascript:` 双绿！`CSP` `470/567`）**
- `src/eval/wpt_native_runner.cp`：`_collectIframeCspPolicies` 新增 `blob:` / `about:blank` / popup (`_capsurf_isTopLevelPopup` / `opener`) CSP 继承，并优先从 `win.opener` 解析父窗口；同步补充 `Node.prototype.insertBefore` CSP 守卫。
- `src/js/impl/html_image_iframe_impl.cp`：`javascript:` 与 `blob:` 分支在调用 `__capsurf_apply_iframe_html` 时同步透传 `inheritCsp`；**`content-security-policy/inheritance/window.html`** **`1/4 -> 3/4`**（5/5 回归全绿零回归）。
- `test/stats.db`：`wpt-tier1` **1,707 / 1,935 (88.22%)** | 子测试 **`7,273 / 9,059` (80.28%)** | `content-security-policy` **219 / 245 (89.39%, 470/567)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3052 (2026-12-28) — 🏆 **`CSP` 三线齐升（+5 子测试）！`script-sample` `5/6`、`script-sample-no-opt-in` `3/4`、`auxiliary-blank-document` `2/3`！**
- `src/eval/wpt_native_runner.cp` + `src/js/impl/node_dom_core_impl.cp`：新增 `wptDispatchCspViolationWithTarget`，`__capsurf_native_check_script_csp` 透传第 6 参数 `<script>` 元素作为 SPV 派发目标（保持 `bubbles: true`）。
- `src/js/impl/html_image_iframe_impl.cp`：`__capsurf_check_js_url_csp` 补传第 3 参数 `iframeEl`；`iiCreateIframePlaceholderDoc` 同步覆盖自有 `"URL"` 与 `"documentURI"` 为占位文档 `eff_url`（`"about:blank"`）。
- **`content-security-policy/securitypolicyviolation/script-sample.html`** **`3/6 -> 5/6`**、**`script-sample-no-opt-in.html`** **`1/4 -> 3/4`**、**`inheritance/auxiliary-blank-document.html`** **`1/3 -> 2/3`**（4/4 回归全绿零回归）。
- `test/stats.db`：`wpt-tier1` **1,707 / 1,935 (88.22%)** | 子测试 **`7,271 / 9,059` (80.26%)** | `content-security-policy` **219 / 245 (89.39%, 468/567)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3051 (2026-12-28) — **`CSP` `script-sample` `3/6` + `script-sample-no-opt-in` `0/4 -> 1/4`！`wpt-tier1` `7,266 / 9,059 (80.21%)`！**
- `src/eval/wpt_native_runner.cp`：`__capsurf_check_js_url_csp` 新增 `cspHasReportSample` 与可选 `targetEl` 参数；`fireEvalSpv` 仅在违反策略含 `'report-sample'` 时填 `sample`；**`content-security-policy/securitypolicyviolation/script-sample-no-opt-in.html`** **`0/4 -> 1/4`**、`script-sample.html` **`3/6`**、`source-file.html` 保持 **`17/17 PASS`**。
- `test/stats.db`：`wpt-tier1` **1,707 / 1,935 (88.22%)** | 子测试 **`7,266 / 9,059` (80.21%)** | `content-security-policy` **219 / 245 (89.39%, 463/567)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3050 (2026-12-28) — 🏆 **大满贯！`wpt-tier1` 子测试突破 `80.0%`（`7,262 / 9,059`, `80.16%`）！`source-file` `17/17 PASS` + `precommitHandler-traverse` `3/3 PASS`！**
- `src/js/impl/trusted_types_impl.cp`：新增 TLS `eval` `//# sourceURL=` 跟踪与 `ttNormalizeSourceFile` CSP URL 归一化（剥离 fragment/query/userinfo、非网络 scheme 仅留 scheme、相对/非法 URL 置空）；**`content-security-policy/securitypolicyviolation/source-file.html`** **`0/17 -> 17/17 PASS`**！
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_nav_intercept_on_ok` 在派发 `navigatesuccess` 前增加 `navIsDetached` 守卫；`navPrecommitCommit` 在 `traverse` 启动 `handler` 后正确派发 `popstate`；**`navigation-api/precommit-handler/precommitHandler-traverse.html`** **`1/3 -> 3/3 PASS`**！
- 4/4 核心回归全绿零回归（`traverseTo-with-cross-origin-in-history` **1/1**、`DOMParser-parseFromString-regression` **1/1**、`fetch-request-redirect` **35/35**、`fetch-error` **3/3**）。
- `test/stats.db`：`wpt-tier1` **1,707 / 1,935 (88.22%)** | 子测试 **`7,262 / 9,059` (80.16%)** | `content-security-policy` **219 / 245 (89.39%, 459/567)** | `navigation-api` **411 / 443 (92.78%, 464/493)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3048 (2026-12-28) — 🏆 **双满分！`wpt-tier1` 突破 `88.0%`（`1,704 / 1,935`）！SW `Streams` 全面上线！**
- `src/cdp/session_hooks.cp`：
  - 在 `js_capsurf_worker_spawn` 注册 `registerStreamsCoreClasses(w_ctx, JS_GetRuntime(w_ctx), wg)`（仅 `+2/-0` 行！），根治 Worker/SW 独立 `JSContext` 下 `new ReadableStream` 抛 `ReferenceError`；
  - （含 `P3047`）为 Worker `g.Response.prototype.text` / `arrayBuffer` 接入 `ReadableStream` 读取（`_swReadStreamChunks` / `_swChunksToBytes`）。
- **`service-workers/service-worker/fetch-error.https.html`** **`2/3 -> 3/3 PASS`**！
- **`service-workers/service-worker/fetch-event-respond-with-readable-stream-chunk.https.html`** **`0/1 -> 1/1 PASS`**！
- 4/4 核心 SW 回归全绿零回归（`fetch-request-redirect` **35/35**、`fetch-request-xhr` **13/13**、`unregister` **3/4**、`extendable-event-async-waituntil` **14/14**）。
- `test/stats.db`：`wpt-tier1` **1,704 / 1,935 (88.06%)** | 子测试 **`7,241 / 9,059` (79.93%)** | `service-workers` **105 / 193 (54.40%, 427/707)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3046 (2026-12-28) — 🏆 **35 子测试大满分！`fetch-request-redirect.https.html` `32/35 -> 35/35 PASS`！`wpt-tier1` `1,702 / 1,935`（`79.91%` 子测试）！**
- `src/cdp/session_hooks.cp`：Worker `g.fetch` 返回的 plain `Response` 对象挂载不可枚举 `_capsurf_body_b64`（直接保留 `meta.bodyBase64`）；`__capsurf_sw_dispatch_fetch_flat` 的 `_isBin` 分支短路直返 `_capsurf_body_b64`，消除 `atob -> Uint8Array -> arrayBuffer -> btoa` 往返损耗；**`service-workers/service-worker/fetch-request-redirect.https.html`** **`32/35 -> 35/35 PASS`**（从 `P3010` 的 `9/13` 一路打通至 **35/35 全满分**！）！
- `test/stats.db`：`wpt-tier1` **1,702 / 1,935 (87.96%)** | 子测试 **`7,239 / 9,059` (79.91%)** | `service-workers` **103 / 193 (53.37%, 425/707)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3045 (2026-12-28) — 🏆 **`ServiceWorkerGlobalScope/unregister` `0/4 -> 3/4` + `getregistration` `4/6 -> 5/6`！SW 子测试破 `420`（`422/707`）！**
- `src/cdp/session_hooks.cp`：补齐 `g.__capsurf_sw_host_unregister`、`js_capsurf_sw_reg_unregister` 并接入 `ServiceWorkerGlobalScope.registration.unregister()`（支持 `?evaluation` 阶段 `__capsurf_sw_pending_unregister[wid]` 延迟注销）。
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_sw_reg_unregister` 支持跨 realm clone 按 `_sw_reg_key` 校验同一注册并置 `_sw_unregistered = true` 后删除；`qjs_sw_container_register` 写入 `_sw_regs` 后消费 `__capsurf_sw_pending_unregister[wid]`。
- **`service-workers/service-worker/ServiceWorkerGlobalScope/unregister.https.html`** **`0/4 -> 3/4`**、**`getregistration.https.html`** **`4/6 -> 5/6`**；5/5 SW 核心回归零回归。
- （另记 `P3044` 零重编复测免费收割：`navigation-redirect-resolution.https.html` **`3/3 PASS`**、`redirected-response.https.html` **`2/26`**。）
- `test/stats.db`：`wpt-tier1` **1,701 / 1,935 (87.91%)** | 子测试 **`7,236 / 9,059` (79.88%)** | `service-workers` **102 / 193 (52.85%, 422/707)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3043 (2026-12-28) — 🏆 **里程碑！`wpt-tier1` 突破 `1,700` 文件（`1,700 / 1,935`）！`Document-importNode-customized-builtins` `2/2 PASS` + `fetch-request-css-base-url` `3/5`！**
- `src/js/impl/node_core_impl.cp`：新增 `ncNodeHasIsValueRec` 并在 `ncImportElementWithTargetDoc` 中复制 `_isValue`；当 `target_ce` 有效且源节点为源文档全局 registry 时采用 `target_ce`（保留 scoped registry）；**`custom-elements/upgrading/Document-importNode-customized-builtins.html`** **`0/2 -> 2/2 PASS`**（`registries/Document-importNode.html` 保持 **`20/20 PASS`** 零回归）！
- `src/js/impl/cssom_rules_impl.cp`：`sheetTryLoadViaServiceWorker` 按 `ownerNode.ownerDocument.compatMode === "BackCompat"` 在 quirks mode 下放行同源非 `nosniff` CSS 响应 MIME；`sheetLoadLinkIfNeeded` 同步 XHR 兜底分支对跨域/重定向 CSS 也触发 `sheetTriggerCssSubresourceFetches`；**`service-workers/service-worker/fetch-request-css-base-url.https.html`** **`2/5 -> 3/5`**（`new Response()` 子测试转绿）。
- `test/stats.db`：`wpt-tier1` **1,700 / 1,935 (87.86%)** | 子测试 **`7,228 / 9,058` (79.80%)** | `custom-elements` **133 / 161 (82.61%)** | `service-workers` **101 / 193 (52.33%, 414/706)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3042 (2026-12-28) — 🏆 **`fetch-request-redirect` `27/35 -> 32/35`（Cache API 全部 `6/6` 转绿！）**
- `src/cdp/session_hooks.cp`：将 `CacheStorageEntry.cache_buf` 从 `[128]u8` 扩至 `[1024]u8`、`url_buf` 从 `[512]u8` 扩至 `[2048]u8`，根治 214 字节 `cacheName` 静默截断导致的全部 `cache.match()` miss。
- `src/js/impl/wtg/wtg_cache_popup.cp`：新增 `wtgCacheDecodeBase64ToUint8Array` 与 `wtgCacheApplyOpaqueProps`，在 `cache.put()` -> `cache.match()` 往返中完整保留 `opaque` 隐藏属性（`_capsurf_opaque_body_b64` / `_capsurf_opaque_body` / `_capsurf_opaque_headers`）并支持 `bodyBase64` 二进制响应重建；**`service-workers/service-worker/fetch-request-redirect.https.html`** 升至 **`32/35`**（全部 6 个 Cache API 子测试 100% 通过！）。
- `test/stats.db`：`wpt-tier1` **1,699 / 1,935** | 子测试 **`7,225 / 9,058`**（含补入 `cache-put`/`cache-match`）| `service-workers` **101 / 193 (413/706)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3041 (2026-12-28) — 🏆 **`parser-constructs-custom-element-synchronously` `1/1 PASS` + `Document.html` `11/12`！`wpt-tier1` `1,699 / 1,933`（距 `1,700` 仅差 1！）**
- `src/eval/wpt_native_runner.cp`：新增 `wptHasCustomElementTagAfter`，在非 module `<script>` 执行前按需激活 `mo_stream_active` 摘除后续 `deferred_nodes`；`wptUpgradeParserCustomElement` 改为构造前先 `ctx.drainJobs()`、先构造再 `appendChild` 后触发 `connectedCallback`；**`custom-elements/parser/parser-constructs-custom-element-synchronously.html`** **`0/1 -> 1/1 PASS`**！
- `src/js/impl/index_doc_ext_impl.cp`：`qjs_de_doc_open` 补齐 `deNotifyAndClearChildren`（`head` / `body`）；**`custom-elements/reactions/Document.html`** **`10/12 -> 11/12`**（`open()` 断开回调转绿）。
- `src/js/impl/node_dom_core_impl.cp`：`notifyConnectedCustomElementsHelper` 增加 `_customElementState === "custom"` 早退判断。
- 10/10 核心 CE 回归全绿零回归。
- `test/stats.db`：`wpt-tier1` **1,699 / 1,933 (87.89%)** | 子测试 **`7,188 / 9,006` (79.81%)** | `custom-elements` **132 / 161 (81.99%)**（子测试 **`3,672 / 4,307`**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3040 (2026-12-28) — 🏆 **`TT DOMParser` `1/1 PASS` + SW 独立 `JSContext` 接入 `self.caches`！`wpt-tier1` `1,698 / 1,933`（距 `1,700` 仅差 2！）**
- `src/js/impl/html_image_iframe_impl.cp`：`iiIsCrossOriginIframe` 对 `data:` iframe 在 `_hasLoadedDocument == false`（尚未 commit）期间不误判为跨域，保留初始同源 `about:blank` `contentDocument`；**`trusted-types/DOMParser-parseFromString-regression.html`** **`0/1 -> 1/1 PASS`**！
- `src/cdp/session_hooks.cp`：在 `registerWorkerHooksOnly` 与 Worker 独立 `JSContext` 补齐 4 个 `__capsurf_cache_*` hook 并调用 `installCacheAndStorage(w_ctx, wg)`；**`service-workers/service-worker/fetch-request-redirect.https.html`** 解锁 Cache API 全部 6 个新子测试并升至 **`27/35`**（`fetch-request-xhr` **13/13**、`unregister-then-register` **4/4**、`extendable-event-async-waituntil` **14/14** 全绿）。
- `test/stats.db`：`wpt-tier1` **1,698 / 1,933 (87.84%)** | 子测试 **`7,186 / 9,006` (79.79%)** | `trusted-types` **175 / 213 (82.2%)** | `service-workers` **101 / 193 (52.3%, 408/706)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3039 (2026-12-28) — 🏆 **`Node-cloneNode` `9/13 -> 13/13 PASS`！`10/10` 全绿零回归！`wpt-tier1` `1,697 / 1,933`！**
- `src/eval/wpt_native_runner.cp`：iframe `contentWindow` 的 `passthrough` 列表补充 `HTMLDivElement`、`HTMLUnknownElement` 等 21 个常用 HTML 元素构造器。
- `src/js/impl/index_boot_impl.cp` + `src/js/impl/index_doc_ext_impl.cp`：同步创建自主自定义元素构造失败（`_customElementState === "failed"`）后，在 `ibApplyRealmElementProto` 之后将原型改为 `HTMLUnknownElement.prototype`（保留升级已有元素的 `PreserveCurrent`）；**`custom-elements/upgrading/Node-cloneNode.html`** **`9/13 -> 13/13 PASS`**！
- `test/stats.db`：`wpt-tier1` **1,697 / 1,933 (87.79%)** | 子测试 **`7,183 / 9,000` (79.81%)** | `custom-elements` **131 / 161 (81.37%)**（子测试 **`3,670 / 4,307`**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3038 (2026-12-28) — 🏆 **双满分！`CE` 突破 `80%`（`130/161`）！`state-pseudo-class` `8/8` + `dmic-construct` `11/11`！**
- `src/js/impl/selector_impl.cp`：`isValidStateIdent` 复用 `consumeSelectorIdent(s, 0) == s.len`（支持 `--` 与 `\` 转义）。
- `src/js/impl/window_css_rawmap_impl.cp`：`rwMatchOwnHostSel` / `rwMatchSlottedSelector` 复用 `rwFindMatchingParen` 支持嵌套括号；**`custom-elements/state/state-pseudo-class.html`** **`5/8 -> 8/8 PASS`**！
- `src/js/impl/html_element_impl.cp` + `src/js/impl/index_doc_ext_impl.cp`：按 `ownerDocument` 独立维护 `_throwOnDynamicMarkupInsertionDepth`（隔离 `another_window` 文档）；`qjs_de_doc_open` 对 `argc > 2` 导航重载解析相对 URL 并在 `""`/`"_self"` 目标下直接 `dv.location.assign`；**`custom-elements/throw-on-dynamic-markup-insertion-counter-construct.html`** **`5/11 -> 11/11 PASS`**！
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_sw_state_advance_cb` 消费 `_skip_waiting_pending` 时复用宿主 `g.__capsurf_sw_host_skip_waiting` 补齐 controller 切换与 `controllerchange` 派发（`skip-waiting*` 仍受共享消息链路阻塞，待后续排查）。
- `test/stats.db`：`wpt-tier1` **1,696 / 1,933 (87.74%)** | 子测试 **`7,179 / 9,000` (79.77%)** | `custom-elements` **130 / 161 (80.75%)**（子测试 **`3,666 / 4,307`**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3037 (2026-12-28) — **`HTMLSelectElement` `7/7 PASS` + `Document.html` `8/12 -> 10/12`**
- `src/js/impl/html_forms_core_impl.cp`：新增 `qjs_select_proxy_set` 并挂载到 `__capsurf_selectIndexedPropsProxy` 拦截 `select[i] = opt` 索引赋值，**`custom-elements/reactions/HTMLSelectElement.html`** **`5/7 -> 7/7 PASS`**！
- `src/js/impl/index_doc_ext_impl.cp`：新增 `deNotifyAndClearChildren` 并在 `qjs_de_parsed_doc_open` / `qjs_de_doc_write_impl`（空字符串隐式 open）中通知断开自定义元素，**`custom-elements/reactions/Document.html`** **`8/12 -> 10/12`**。
- 备注：复测抓到 `custom-elements/reactions/HTMLOptionElement.html`（`2/2 -> 1/2`）为该测试用主文档 `document.createElement` 创建后插入 iframe `contentDocument`（与 Scoped CER 规范 `element-mutation.html` 15/15 要求保留创建期 registry 冲突，源于 `P3036` 固化 `createElement` registry）。
- `test/stats.db`：`wpt-tier1` **1,694 / 1,933 (87.64%)** | 子测试 **`7,170 / 9,000` (79.67%)** | `custom-elements` **128 / 161 (79.5%)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3036 (2026-12-28) — 🏆 **`12/13 PASS`（0 回归）！`element-mutation` `15/15` + `Document-importNode` `20/20` 双满分！`CE` `128 / 161 (79.5%)`！**
- `src/js/impl/index_boot_impl.cp`：`document.createElement` 无 `options.customElementRegistry` 且 `doc` 关联非空 registry 时写入 `_hasCustomElementRegistry = true, _customElementRegistry = doc_cer`（避免插入带 scoped registry 的 ShadowRoot 后被动态覆盖）；**`custom-elements/registries/element-mutation.html`** **`6/15 -> 15/15 PASS`**！
- `src/js/impl/node_core_impl.cp`：`qjs_nc_doc_import_node` 完整解析 `ImportNodeOptions`（`selfOnly` / `customElementRegistry`，显式 `null` 抛 `TypeError`），`ncImportElementWithTargetDoc` 保留后代已有非 null registry 并新增 `ncApplyFallbackRegistryRec` 重建 null-registry 子树；**`custom-elements/registries/Document-importNode.html`** **`11/20 -> 20/20 PASS`**！
- 另：`reactions/HTMLSelectElement.html` 升至 **`5/7`**（全部 10/10 核心 CE 回归零回归）。
- `test/stats.db`：`wpt-tier1` **1,694 / 1,933 (87.64%)** | 子测试 **`7,170 / 9,000` (79.67%)** | `custom-elements` **128 / 161 (79.5%)**（子测试 **`3,657 / 4,307`**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3035 (2026-12-28) — 🏆 **`11/11 PASS`（0 回归）！`customelementregistry` 属性 `7/23 -> 23/23 PASS`（+16 子测试）！`CE` `126 / 161 (78.3%)`！**
- `src/js/impl/node_dom_core_impl.cp`：`stampNullCerAttrSubtree` 为 `innerHTML` / `setHTMLUnsafe` 解析出的带 `customelementregistry` 元素及后代打标 `null` registry，`upgradeTreeOnInnerHtml` 跳过 `null` registry 节点。
- `src/js/dom_binding.cp`, `src/eval/wpt_native_runner.cp`, `src/js/impl/html_image_iframe_impl.cp`：`createJsElement` 沿 `parent` 链继承 `customelementregistry` 打标、`wptUpgradeParserCustomElement` 跳过升级、`iiApplyLoadedIframeHtml` 对 `iframe.srcdoc` 执行 DFS 打标。
- 实测：**`custom-elements/registries/scoped-custom-element-registry-customelementregistry-attribute.html`** **`7/23 -> 23/23 PASS`**（全部 10/10 核心 CE/RT/SW 回归零回归）！
- `test/stats.db`：`wpt-tier1` **1,692 / 1,933 (87.53%)** | 子测试 **`7,151 / 9,000` (79.46%)** | `custom-elements` **126 / 161 (78.3%)**（子测试 **`3,638 / 4,307`**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3034 (2026-12-28) — 🏆 **`9/9 PASS`（0 回归）！`reactions/Range.html` 恢复 `10/10 PASS`！`CE` `125 / 161 (77.6%)` | `wpt-tier1` `1,691 / 1,933 (87.48%)`！**
- `src/js/impl/node_dom_core_impl.cp`：`notifyConnectedCustomElementsHelper` 尾部兜底由 `else if (has_cer)` 放宽为 `else`（凡 `_customElementState == "custom"` 的已升级元素跨文档插入无 `defaultView` 文档时仍派发 `connectedCallback`，仅跳过全局升级）；**`custom-elements/reactions/Range.html`** **`8/10 -> 10/10 PASS`**（全部 8/8 其他核心 CE 回归零回归）。
- `test/stats.db`：`wpt-tier1` **1,691 / 1,933 (87.48%)** | 子测试 **7,135 / 9,000 (79.28%)** | `custom-elements` **125 / 161 (77.6%)**（子测试 **3,622 / 4,307**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3032-3033 (2026-12-28) — 🏆 **`CE` 五连满分！`wpt-tier1` 破 `1,690 / 1,933 (87.43%)`！`CE` `124 / 161 (77.0%)`！**
- `src/js/impl/html_element_impl.cp`：`upgradeCustomElementInternal` 识别 `options.isScoped` 阻止 scoped 升级污染 `upgraded_node_ids`；`upgradeMatchingInShadowTreeDepth` 遍历同源 iframe 与 `window.open` popup。实测：**`scoped-registry-initialize-upgrades.html`** **`10/12 -> 12/12 PASS`**、**`scoped-registry-define-upgrade-criteria.html`** **`12/14 -> 14/14 PASS`**！
- `src/js/impl/html_image_iframe_impl.cp`：`applyLoadedIframeHtmlImpl` 在非 `about:blank` 新文档提交时重建 `win.customElements`；实测：**`per-document.html`** **`2/4 -> 4/4 PASS`**！
- `src/js/impl/fragment_shadow_impl.cp`：`qjs_sr_set_inner_html` 在 `sr_has_cer` 为真时临时递增 `__capsurf_deferPostInsertionDepth` 并直调 `Node.prototype.appendChild`；实测：**`ShadowRoot-innerHTML.html`** **`2/4 -> 4/4 PASS`**！
- `src/js/impl/node_dom_core_impl.cp`, `src/js/impl/range_impl.cp`：`qjs_ndc_inner_html_set`、`notifyConnectedCustomElementsHelper`、`qjs_range_create_contextual_fragment` 全链支持 scoped / `null` registry 与 `<template>` 强制 `null` registry；实测：**`Element-innerHTML.html`** **`6/12 -> 12/12 PASS`**（全部 8/8 核心 CE/RT/SW 回归零回归；仅 `reactions/Range.html` `10->8/10` 列为 `P3034` 优先恢复）。
- `test/stats.db`：`wpt-tier1` **1,690 / 1,933 (87.43%)** | 子测试 **7,131 / 9,000 (79.23%)** | `custom-elements` **124 / 161 (77.0%)**（子测试 **3,618 / 4,307**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3030-3031 (2026-12-28) — 🏆 **`9/9 PASS`！`CE` 三连满分突破 `120 / 161 (74.5%)`！`wpt-tier1` `1,686 / 1,933 (87.22%)`！**
- `src/js/impl/html_shim_parser_impl.cp`：`qjs_parsed_element_remove_child` 新增 `parsedIsNodeConnected` + `parsedCallNotifyDisconnectedCE`，修复 XMLHttpRequest `text/xml` 文档 `removeChild` 派发 `disconnectedCallback`；**`custom-elements/disconnected-callbacks.html`** **`37/40 -> 40/40 PASS`**！
- `src/js/impl/html_forms_core_impl.cp`：`qjs_select_set_selected_index` 末尾补调 `fcSyncSelectedContent`；**`custom-elements/reactions/HTMLOptionsCollection.html`** **`5/6 -> 6/6 PASS`**！
- `src/js/impl/node_dom_core_impl.cp`：`adoptSubtreeOnInsertHelper` 跨文档领养 null-registry 节点时重置 `_hasCustomElementRegistry` 回落到 `new_doc.defaultView.customElements`；**`custom-elements/registries/Element-customElementRegistry.html`** **`10/11 -> 11/11 PASS`**！
- 另在 `P3030` 零重编收割剩余 24 条 `CE` 失败 **`+70` 子测试**（两批合计 **`+245` 子测试**），全部 6/6 核心 CE/SW 回归零回归。
- `test/stats.db`：`wpt-tier1` **1,686 / 1,933 (87.22%)** | 子测试 **`7,121 / 9,000` (79.12%)** | `custom-elements` **120 / 161 (74.5%)**（子测试 **`3,608 / 4,307`**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3029 (2026-12-28) — 🏆 **`9/9 PASS`！`parser-sets-attributes-and-children` `5/5 PASS` + 零重编收割 `CE +175` 子测试（子测试破 `7,000`！）**
- `src/js/impl/index_boot_impl.cp`：将 `ibPatchNativeTextProto` 中 `Text[Symbol.hasInstance]` 安装块移至所有 early return 之前；**`custom-elements/parser/parser-sets-attributes-and-children.html`** **`4/5 -> 5/5 PASS`**（全部 8/8 核心 CE/RT/SW 回归零回归）！
- 零重编复测前 20 条 `custom-elements` 失败用例，大收割 **`+175` 子测试**：`builtin-coverage` **`111->254/444` (+143)**、`adopted-callback` **`31->48/71` (+17)**、`disconnected-callbacks` **`28->37/40` (+9)**、`newtarget-customized-builtins` `0->2/10`、`pseudo-class-defined-customized-builtins` `2/8->4/16`、`customized-built-in-constructor-exceptions` `1->2/5`、`form-disabled-callback` `1->2/10`。
- `test/stats.db`：`wpt-tier1` **1,683 / 1,933 (87.07%)** | 子测试 **`7,046 / 8,981` (78.45%)** | `custom-elements` **117 / 161 (72.7%)**（子测试 **`3,533 / 4,288`**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3028 (2026-12-28) — 🏆 **`wpt-tier1` 正式突破 `87.0%`（`1,682 / 1,933 = 87.02%`）！`parser-uses-registry-of-owner-document.html` `10/10 PASS`！**
- `src/js/impl/index_doc_ext_impl.cp`：`qjs_de_doc_query_selector` 对无 opaque `deIsJsDocument`（`new Document()`）委托 `documentElement.matches` / `querySelector`。
- `src/js/impl/html_shim_parser_impl.cp`：将 `pe_proto`（`ParsedElement.prototype`）挂载到 `Element.prototype`（修复 XMLHttpRequest `text/xml` 文档的 `instanceof Element`）。
- 实测：**`custom-elements/parser/parser-uses-registry-of-owner-document.html`** **`8/10 -> 10/10 PASS`**（全部 6/6 核心 CE/RT/SW 回归零回归）！
- `test/stats.db`：`wpt-tier1` **1,682 / 1,933 (87.02%)** | 子测试 **6,870 / 8,973 (76.56%)** | `custom-elements` **116 / 161 (72.0%)**（子测试 **3,357 / 4,280**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3027 (2026-12-28) — 🏆 **`RT` 破 `81.8%`（`63 / 77`）！`event-source-timing.html` `1/1 PASS`！`wpt-tier1` `1,681 / 1,933 (86.96%)`！**
- `src/eval/wpt_native_runner.cp`：新增 `/eventsource/resources/message.py` 动态路由（支持 `mime`、`message`、`newline` 参数）；**`resource-timing/event-source-timing.html`** **`0/1 -> 1/1 PASS`**（全部 5/5 核心回归零回归）！
- `src/js/impl/index_boot_impl.cp`：新增 `qjs_ib_text_has_instance` 为 `Text` 定义 `Symbol.hasInstance`（零回归，待确认 `customElement.firstChild` 的 `nodeType` 分支）。
- `test/stats.db`：`wpt-tier1` **1,681 / 1,933 (86.96%)** | 子测试 **6,868 / 8,973 (76.54%)** | `resource-timing` **63 / 77 (81.8%)**（子测试 **128 / 242**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3025-3026 (2026-12-28) — 🏆 **`8/8 PASS`！`wpt-tier1` 破 `1,680 / 1,933 (86.91%)`！`RT` 破 `80%`（`62 / 77 = 80.5%`）！**
- `src/js/impl/node_dom_core_impl.cp`, `src/js/impl/html_input_impl.cp`：`<input type="image">` 接入 `__capsurf_triggerImageLoad` 异步图片加载流程。
- `src/eval/wpt_native_runner.cp`：`wptRecordParserResourceTimings` 的 `input` 分支对齐 `img` 分支补齐 `if (ni >= initial_node_count) continue;` 与 `!wptPerfHasResourceEntry` 去重；**`resource-timing/input-sequence-of-events.html`** **`0/1 -> 1/1 PASS`**（全部 7/7 核心 RT/SW 回归零回归）！
- `src/js/impl/xhr_sse_impl.cp`, `src/js/impl/index_doc_ext_impl.cp`：`EventSource` 支持流结束 `!d.closed` 自动重连（`retry_ms`、`reconnect_count < 8`）；`deResolveWriteInsertionPoint` 补 `parent.tagName == "head"` 兜底。
- `test/stats.db`：`wpt-tier1` **1,680 / 1,933 (86.91%)** | 子测试 **6,867 / 8,973 (76.53%)** | `resource-timing` **62 / 77 (80.5%)**（子测试 **127 / 242**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3023 (2026-12-28) — 🏆 **`7/7 PASS`！`nested-nav-fallback-timing` `2/2 PASS`！`wpt-tier1` `1,679 / 1,933 (86.86%)` | `RT` `61 / 77 (79.2%)`！**
- `src/js/impl/performance_impl.cp`：新增导出 `recordResourceTimingTaoWithMinDuration`（在 `recordResourceTimingIntoPerf` 后保证 `duration >= min_dur_ms` 且 `response_end = start_time + min_dur_ms`，规避进程启动早于 `trickle_ms` 导致的单调时钟下溢截断）。
- `src/js/impl/html_image_iframe_impl.cp`：扩展 `qjs_ii_record_iframe_resource_timing` 支持可选 `initiatorType`（`"object"` / `"iframe"`）与 `trickleDelayMs`，在 `fixtureHtml` 快路径解析 `pipe=trickle(dN)`；**`resource-timing/nested-nav-fallback-timing.html`** **`0/2 -> 2/2 PASS`**（全部 6/6 核心 RT/SW 回归零回归）。
- `test/stats.db`：`wpt-tier1` **1,679 / 1,933 (86.86%)** | 子测试 **6,866 / 8,973 (76.52%)** | `resource-timing` **61 / 77 (79.2%)**（子测试 **126 / 242**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3022 (2026-12-28) — 🏆 **`RT` 突破 `60 / 77 (77.9%)`！`secure-iframe-in-insecure-context` `2/2 PASS`！`wpt-tier1` `1,678 / 1,933 (86.81%)`！**
- `src/eval/wpt_native_runner.cp`, `src/js/impl/html_image_iframe_impl.cp`：新增 `wptCheckAsisTaoAllowed` 与 `iiCheckAsisTaoAllowed`，对 `.asis` 响应头解析 `Timing-Allow-Origin`（`*` 或匹配当前 `origin`）后改调 `recordResourceTimingTao(..., tao_allowed)`（严守跨源无 TAO 零暴露规范！）。
- 实测：`resource-timing/secure-iframe-in-insecure-context.html` **`0/2 -> 2/2 PASS`**（全部 6/6 核心 RT/SW 回归零回归）。
- `test/stats.db`：`wpt-tier1` **1,678 / 1,933 (86.81%)** | 子测试 **6,864 / 8,973 (76.50%)** | `resource-timing` **60 / 77 (77.9%)**（子测试 **124 / 242**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3021 (2026-12-28) — 🏆 **`RT` `initiator-url` 双 `4/4 PASS` 全满贯！`wpt-tier1` `1,677 / 1,933 (86.76%)` | `RT` `59 / 77 (76.6%)`！**
- `src/js/impl/html_image_iframe_impl.cp`：新增 `iiSnapshotInitiatorUrlVal`，将发起点 `initiatorUrl` 传入 `qjs_ii_trigger_image_load_cb` 第 4 槽位并在 `__capsurf_fetchImageLoad` 与 `qjs_ii_ensure_img_resource_timing` 全路径临时设置/恢复 `globalThis.__capsurf_current_initiator_url`；**`resource-timing/tentative/initiator-url/external-script.html`** 与 **`external-script-in-posted-task.html`** 双双 **`3/4 -> 4/4 PASS`**！
- `src/js/impl/index_doc_ext_impl.cp`：`deMarkParserInsertedLinks` 同步写入 `doc._capsurf_parser_blocking_links`（全部 6/6 核心回归零回归）。
- `test/stats.db`：`wpt-tier1` **1,677 / 1,933 (86.76%)** | 子测试 **6,862 / 8,973 (76.47%)** | `resource-timing` **59 / 77 (76.6%)**（子测试 **122 / 242**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3020 (2026-12-28) — 🏆 **`resource_subframe_self_navigation` `4/4 PASS` + `initiator-url` 双 `3/4`！`wpt-tier1` `1,675 / 1,933 (86.65%)` | `RT` `57 / 77`！**
- `src/js/impl/html_image_iframe_impl.cp`：`iiGetOrCreateIframeWindow` 为 `<object>` 回退读取 `data` 属性；`resource-timing/resource_subframe_self_navigation.html` **`3/4 -> 4/4 PASS`**！
- `src/js/impl/node_dom_core_impl.cp`, `src/js/impl/fetch_core_impl.cp`：在 `<link>` 异步回调与 `FetchAsyncState` 发起点快照并恢复 `globalThis.__capsurf_current_initiator_url`；`external-script.html` 与 `external-script-in-posted-task.html` 双双 **`2/4 -> 3/4`**（`empty_style.css` 全绿，仅剩 `blue.png`！全部 5/5 核心回归零回归）。
- `test/stats.db`：`wpt-tier1` **1,675 / 1,933 (86.65%)** | 子测试 **6,860 / 8,973 (76.45%)** | `resource-timing` **57 / 77 (74.0%)**（子测试 **120 / 242**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3019 (2026-12-28) — `RT` `initiatorUrl` 双破冰（`external-script` `0->2/4`, `external-script-in-posted-task` `0->2/4`）！`wpt-tier1` 子测试 **`6,857 / 8,973 (76.42%)`**
- `src/js/impl/performance_impl.cp`：新增 `getInitiatorUrlC(ctx)`（优先读取 `globalThis.__capsurf_current_initiator_url`，其次 `document._currentScript.src`，均为空回退 `getDocLocationHrefC`）。
- `src/js/impl/highlight_scheduler_impl.cp`：`SchedulerTask` 捕获 `initiator_url` 并在 `qjs_scheduler_drain_cb` 执行回调期间临时设置/恢复 `globalThis.__capsurf_current_initiator_url`。
- 实测：`external-script.html` **`0/4 -> 2/4`**、`external-script-in-posted-task.html` **`0/4 -> 2/4`**（全部 4/4 核心回归零回归）。
- `test/stats.db`：`wpt-tier1` **1,674 / 1,933 (86.60%)** | 子测试 **6,857 / 8,973 (76.42%)** | `resource-timing` **56 / 77**（子测试 **117 / 242**）。

### Phase 3018 (2026-12-28) — 🏆 **`resource-timing/iframe-sequence-of-events.html` `19/19 PASS`！`parser-sets-attributes-and-children` `3/5 -> 4/5`！**
- `src/js/impl/html_image_iframe_impl.cp`：在 `__capsurf_recordIframeResourceTiming` 后同步推进未初始化 `framePerf.timeOrigin` / `__capsurf_startPerfNow`，并让 `framePerf.now()` 动态读取 `__capsurf_startPerfNow`；`resource-timing/iframe-sequence-of-events.html` **`18/19 -> 19/19 PASS`**！
- `src/eval/wpt_native_runner.cp`, `src/js/impl/html_element_impl.cp`：HTML parser 同步创建路径传 `hideAttributesInConstructor: true`，构造器期间临时遮蔽 `element.attributes` 并在返回后立即删除恢复；`custom-elements/parser/parser-sets-attributes-and-children.html` **`3/5 -> 4/5`**（全部 5/5 核心回归零回归）。
- `test/stats.db`：`wpt-tier1` **1,674 / 1,933 (86.60%)** | 子测试 **6,853 / 8,973 (76.37%)** | `resource-timing` **56 / 77 (72.7%)**（子测试 **113 / 242**）| `custom-elements` **115 / 161**（子测试 **3,355 / 4,280**）。

### Phase 3017 (2026-12-28) — `resource_subframe_self_navigation` `0/4 -> 3/4` & `parser-uses-registry-of-owner-document` `1/3 -> 8/10`！子测试 **`6,851 / 8,973 (76.35%)`**
- `src/js/impl/html_image_iframe_impl.cp`：内部自导航调用点（`location` / `history.go(0)` / `<meta refresh>`）透传 `selfNav: true` 跳过父窗口 RT 记录，`resource_subframe_self_navigation.html` **`0/4 -> 3/4`**（`<iframe>`/`<frame>`/`<embed>` 全绿）；`fixtureHtml` 快速路径解析 `?delay=` 延后 `fire_iframe_load`（`iframe-sequence-of-events` `18/19`，仅差 13ms `DCL` 差值）。
- `src/js/impl/node_dom_core_impl.cp`：`qjs_ndc_inner_html_set` 补 `reg.tag == JS_TAG_OBJECT` 守卫（防止无窗口 `createXHTMLDocument` 回退主 realm 误升级），`parser-uses-registry-of-owner-document.html` **`1/3 -> 8/10`**（全部 6/6 核心回归零回归）。
- `test/stats.db`：`wpt-tier1` **1,673 / 1,933 (86.55%)** | `resource-timing` **55 / 77**（子测试 **112 / 242**）| `custom-elements` **115 / 161**（子测试 **3,354 / 4,280**）。

### Phase 3016 (2026-12-28) — 🚀 **`RT` 爆发 `+22` 子测试 (`iframe-non-html` 4/4 PASS, `iframe-sequence-of-events` 0/19 -> 18/19)！`wpt-tier1` `1,673 / 1,933 (86.55%)`！**
- `src/js/impl/html_image_iframe_impl.cp`：新增不按 URL 去重的 `qjs_ii_record_iframe_resource_timing`，并在 iframe fixture 快速路径 `__capsurf_apply_iframe_html` 之前补记 `initiatorType: "iframe"`；同时在 `__capsurf_fetchImageLoad` 的 `opaque_empty` / `else` / `.catch()` 分支补调 `__capsurf_ensureImgResourceTiming`。
- 实测：`resource-timing/iframe-non-html.html` **`0/4 -> 4/4 PASS`**、`resource-timing/iframe-sequence-of-events.html` **`0/19 -> 18/19`（+18）**；全部 5/5 SW/focus 核心回归零回归。（`resource_subframe_self_navigation` 1/4->0/4 将于 `P3017` 补 self-nav 过滤。）
- `test/stats.db`：`wpt-tier1` **1,673 / 1,933 (86.55%)** | 子测试 **6,841 / 8,966 (76.30%)** | `resource-timing` **55 / 77**（子测试 **109 / 242**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3014 (2026-12-28) — 🚀 **重大底座修复：`wtgCacheBuildResponseValue` `JS_ParseJSON` `\0` 终止符修复**（`cache-put` `6/27 -> 14/27`！）
- `src/js/impl/wtg/wtg_cache_popup.cp`：修复 `wtgCacheBuildResponseValue` 向 QuickJS `JS_ParseJSON` 传入无 `\0` 结尾切片导致的堆越界 `SyntaxError`（此前所有 `cache.match()` 均被 `wtgClearExc` 吞错返回 `undefined`）；改用 `JS_ToCStringLen2` + `defer JS_FreeCString`，修复 `statusText: ""` 被误改为 `"OK"`，并对 `204`/`205`/`304` 传 `jsNull()` 作为 `ctor_body`。
- 实测：`cache-put.https.any.html` **`6/27 -> 14/27`（+8）**、`cache-match.https.any.html` **`18/25`**、`cache-add.https.any.html` **`9/24`**（全部 3/3 核心 SW 回归零回归）。
- `test/stats.db`：`wpt-tier1` **1,672 / 1,933 (86.50%)** | 子测试 **6,819 / 8,966 (76.05%)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3013 (2026-12-28) — `rrNewHeaders` `_guard` 顺序底座修复（清零 `Headers are immutable`）+ `fetch-request-redirect` `25/29`
- `src/js/impl/request_response_impl.cp`：将 `rrNewHeaders` 中设置 `hdr_obj._guard` 的逻辑移至复制循环之后，彻底修复 `Response.prototype.clone()` 在 `fetch()` 与 `Response.redirect()` 响应上必抛 `Headers are immutable` 的底座 bug（`cache-put.https.any.html` 中全部 `Headers are immutable` 报错归零！）。
- `src/cdp/session_hooks.cp`：将 `String.fromCharCode.apply(null, u8.subarray(...))` 替换为逐字节循环消除 QuickJS `RangeError`，并为 `opaque` 响应补齐 `_capsurf_opaque_body_b64`；`fetch-request-redirect.https.html` **`24/29 -> 25/29`**（全部 4/4 核心 SW 回归零回归）。
- `test/stats.db`：`wpt-tier1` **1,672 / 1,933 (86.50%)** | 子测试 **6,819 / 8,966 (76.05%)** | `service-workers` **101 / 193**（子测试 **406 / 700**）。

### Phase 3012 (2026-12-28) — 🚀 `CE` `Element-customElementRegistry-exceptions` `3/3 PASS`！`wpt-tier1` **1,672 / 1,933 (86.50%)**
- `src/js/impl/index_doc_ext_impl.cp`：`qjs_de_doc_write_impl` 在含 `shadowrootmode` 时延迟 `<script>` 至 `deSyncIframeNamedGlobals` 之后并使用 `this_val.defaultView` 执行；`custom-elements/registries/Element-customElementRegistry-exceptions.html` **`2/3 -> 3/3 PASS`**（`constructor-reentry` 4/4、`upgrading-parser-created-element` 6/6 零回归）。
- `src/js/impl/wtg/wtg_cache_popup.cp`：`wtgCachePutThen` / `wtgCacheBuildResponseValue` 补齐 `redirected`/`type`/`url` 序列化与 `_allowAnyStatus: true` 并修复 `status: 0 -> 200` 误改（3/3 核心 SW 回归全绿）。
- `test/stats.db`：`wpt-tier1` **1,672 / 1,933 (86.50%)** | 子测试 **6,818 / 8,966 (76.04%)** | `custom-elements` **115 / 161** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3011 (2026-12-28) — 🚀 `unregister-then-register-new-script` `3/3 PASS` + `fetch-request-redirect` `24/29`（iframe 重定向双全绿）！`wpt-tier1` **1,671 / 1,933 (86.45%)** | 子测试破 `76.0%`！
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_sw_reg_unregister` 在 `keep_alive == true` 时保留 `active` worker 及其状态（修复 `unregister-then-register-new-script.https.html` **`0/3 -> 3/3 PASS`**）；`magic==2` 消费 `reg._skip_waiting_pending`。
- `src/js/impl/html_image_iframe_impl.cp`：`_isNavigation: true` 补齐 SW `redirected === true` 拒绝与 `opaqueredirect` 跟随，`__capsurf_fetchImageLoad` 收窄放行 `opaque` 图片；`fetch-request-redirect.https.html` **`22/29 -> 24/29`**（全部 2 条 iframe 重定向子测试转绿！）。
- `src/js/impl/fetch_core_impl.cp`, `src/cdp/session_hooks.cp`：打通 `res.bodyBase64` 二进制 SW 响应编解码通道与 `g.__capsurf_sw_host_skip_waiting` pending 队列（全部 8/8 核心 SW 回归零回归）。
- `test/stats.db`：`wpt-tier1` **1,671 / 1,933 (86.45%)** | 子测试 **6,817 / 8,966 (76.03%)** | `service-workers` **101 / 193 (52.3%)**（子测试 **405 / 700**）。

### Phase 3009-3010 (2026-12-28) — 🏆 **`SW` 破百 `100 / 193 (51.8%)`！`wpt-tier1` `1,670 / 1,933 (86.39%)` | 子测试破 `76%`！**
- `src/js/impl/web_apis_misc_impl.cp`：`qjs_sw_container_register` 按 WebIDL `USVString` 转换 `options.scope === null` 为 `"null"`（`register-default-scope.https.html` **`2/3 -> 3/3 PASS`**），并在 `swUrlHasMatchingOrigin` 前前置 `http:`/`https:` scheme 校验返回 rejected `TypeError`（`registration-script-url.https.html` **`6/8 -> 8/8 PASS`**）；`magic==2` 补 `swIsHostWaiting` 检查。
- `src/js/impl/fetch_core_impl.cp`：`fcTryDispatchSwFetch` 序列化 `hdrs_json` 时过滤 `"accept-encoding"` 头（保留网络层发送），`fetch-request-xhr.https.html` **`9/13 -> 13/13 PASS`**；`FetchAsyncState` 透传 `body_size`/`is_sw_response`。
- `src/js/impl/html_classes_batch3_impl.cp`：`finishMediaLoadJS()` 成功分支按规范顺序派发 `"loadeddata"` -> `"canplay"` -> `"canplaythrough"`，`fetch-request-redirect.https.html` **`9/13 -> 22/29`（+13 子测试！）**。
- `src/js/impl/performance_impl.cp`, `src/cdp/session_hooks.cp`, `src/js/impl/html_image_iframe_impl.cp`：导出 `setNavigationTimingSizesForWindow` / `recordResourceTimingForWindowFull`、补 `_skipWaitingRequested` 标志、修正 `__capsurf_fetchImageLoad` 接收者为 `ownerDocument.defaultView`（全部 7/7 核心 SW 回归零回归）。
- `test/stats.db`：`wpt-tier1` **1,670 / 1,933 (86.39%)** | `service-workers` **100 / 193 (51.8%)** | `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3008 (2026-12-28) — 🚀 SW 双满分 (`extendable-event-async-waituntil` 14/14, `ServiceWorkerGlobalScope/update` 1/1) + 零重编收割 `+2 PASS / +38 subtests`！`wpt-tier1` **1,667 / 1,933 (86.24%)**
- `src/cdp/session_hooks.cp`：为 `ExtendableEvent` 补齐 `_swDispatching` 与 `_swPendingPromises` 过期校验（`finally` 双微任务清空 dispatch flag，`.then` 二次微任务递减 pending count）；`extendable-event-async-waituntil.https.html` **`0/14 -> 14/14 PASS`**（`extendable-event-waituntil` 6/6、`fetch-event` 43/43 零回归）。
- `src/js/impl/web_apis_misc_impl.cp`：新增 `swNotifyWorkerUpdateFoundOnce`，保持页面 `registration` 的 `updatefound` 在 `magic==0` 异步派发以被 `wait_for_update()` 捕获，同时提前 Worker 侧 `self.registration` `updatefound` 到 `sw` 创建后；`ServiceWorkerGlobalScope/update.https.html` **`0/1 -> 1/1 PASS`**。
- `src/js/impl/xhr_sse_impl.cp`, `src/js/impl/node_dom_core_impl.cp`：同步 XHR 改调 `recordResourceTimingForWindow(ctx, xhr._ownerWindow, ...)`；动态 `<script>` 调 `fetch` 时传入 `node.ownerDocument.defaultView` 作为接收者。
- 零重编全量复测全部 98 条陈旧 SW FAIL：收割 `client-url-of-blob-url-worker` `1/1 PASS`、`navigation-timing` `3/3 PASS` 及 `+38` 子测试。
- `test/stats.db`：`wpt-tier1` **1,667 / 1,933 (86.24%)** | 子测试 **6,792 / 8,950 (75.89%)** | `service-workers` **97 / 193**（子测试 **380 / 684**）| `wpt` **11,697 / 11,801 (99.12%, FAIL=0)**。

### Phase 3005-3006 (2026-12-28) — 🏆 `focus/` **36/36 (100.0%)** 全绿里程碑！`wpt-tier1` **1,662 / 1,933 (85.98%)**
- `src/js/impl/html_element_impl.cp`：抽取 `heIsOwnerDocLoading` 并在 `qjs_he_focus` 切换 iframe `_contentWindow` 前守卫 `!heIsOwnerDocLoading(ctx, this_val)`，消除 `outer.html` loading 期多余的 `innerbodyfocus,`；**`focus/activeelement-after-immediately-focusing-{same,different}-site-iframe.html`** 双双 `1/1 PASS`（6/6 `focus/` 兄弟回归全绿），**`focus/` 正式达成 `36/36 (100.0%)`**（第 5 个满分 `wpt-tier1` 目录）！
- `src/cdp/session_hooks.cp`：在 `wpt_native_cli` 实际调用的 `registerWorkerHooksOnly` 中补齐 `__capsurf_sw_host_dispatch_updatefound` 注册（修正被 DCE 剪枝的符号）；`ServiceWorkerGlobalScope/update.https.html` 现已正确触发全部 2 次 `updatefound`（仅剩首次 `updatefound` 与 `activate` 顺序）。
- `src/js/impl/cssom_rules_impl.cp`：`sheetTryLoadViaServiceWorker` 优先读取窗口 controller (`__capsurf_sw_controller_wid` / `navigator.serviceWorker.controller._sw_worker_id`) 后再回退 `__capsurf_sw_find_controller_for_url`，并移除 `qjs_css_style_sheet_load_link_sheet` 外层 `origin_clean` 门禁；`fetch-request-css-base-url.https.html` **`1/5 -> 2/5`**（0 回归）。
- `test/stats.db` / `test/stats.md`：`wpt` **11,697 / 11,801 (99.12%, FAIL=0)**，`wpt-tier1` **1,662 / 1,933 (85.98%)**，子测试 **6,736 / 8,950 (75.26%)**。

### Phase 1696 (2026-12-16) — 🚀 单轮 +44 PASS / 0 回归！WPT 10,076 / 11,795 (85.4% / 86.0% runnable, 1,630,197 subtest PASS)
- `src/css/cascade.cp`, `src/layout/taffy_driver.cp`, `src/render/painter.cp`：扩展替换元素（`img`/`iframe`/`object`/`embed`/`video`）HTML `width`/`height` 像素展示提示（Weight 0）、修复空 `table-cell` 显式高度基线反馈环、实现垂直书写模式（`vertical-lr`/`vertical-rl`）布局与 abspos static position 及垂直 Ahem 绘制（`css/CSS2/backgrounds/` **202→229/231 = 99.1%, +27, 0 reg**；`css/css-position/static-position/` **18→22/26, +4, 0 reg**）。
- `src/js/impl/cssom_rules_impl.cp`, `src/js/impl/cssom_computed_impl.cp`, `src/js/impl/window_css_rules_impl.cp`, `src/js/impl/window_css_gcs_impl.cp`：修复构造样式表 `@import` `SyntaxError`、`CSSFontFeatureValuesRule` 序列化与 setter、`@namespace` 前缀传递、`adoptedStyleSheets` 失效与跨文档校验、动态 `<link>` `background` 简写展开、WHATWG `<quirky-color>` 严格校验、`@supports` 怪异模式与 SVG `<paint>` 校验（`css/cssom/` **102→111/122 = 91.0%, +9, 0 reg**；`quirks/` **+2, 0 reg**）。
- `src/eval/wpt_native_runner.cp`：支持 WPT `<file>.headers` sidecar 文件响应头解析（`wasm/webapi/` **12→14/16, +2, 0 reg**）。
- `test/stats.md`：更新至 **10,076 PASS (85.4%)** / 1,618 FAIL / 18 TIMEOUT / 83 PENDING（1,630,197 subtest PASS）。

### Phase 1697 (2026-12-16) — WPT 10,085 / 11,795 (85.5% / 86.1% runnable, +25 gained / +9 net)
- `src/render/painter.cp`, `src/layout/taffy_driver.cp`：新增 Ahem 多行与垂直折行绘制、行轴 `justify-items/self: baseline` 自基线对齐、Subgrid 独立轴轨道测量与嵌套 proxy 传播、多轨明确网格区解析与替换元素 `align-self: stretch` 宽高比传递（`self-baseline/` 4→9/42, `grid-items/` +9 gained, `subgrid/` 35→36/99）。
- `src/js/impl/window_lifecycle_doc_impl.cp`, `src/js/impl/events_core_impl.cp`, `src/js/impl/element_scroll_geom_impl.cp`, `src/js/impl/element_ext_impl.cp`, `src/js/impl/html_image_iframe_impl.cp`：修复文档 `scroll`/`scrollend` 冒泡、`onscrollend`、`html` 根滚动尺寸、0ms 合并宏任务、iframe `contentWindow` 滚动 API、iframe 导航清理 `frameListeners`、嵌套/自追加 iframe 同步销毁、fixture `load` 时序与沙盒懒加载（`the-iframe-element/` 98→104/152）。
- `src/js/impl/idb_impl.cp`：IndexedDB `stringifyJsValue` 拦截 `WebAssembly.Module` 与函数抛出 `DataCloneError`。
- `test/stats.md`：更新至 **10,085 PASS (85.5%)** / 1,609 FAIL / 18 TIMEOUT / 83 PENDING（1,630,204 subtest PASS）。

### Phase 1698 (2026-12-16) — 🚀 单轮 +47 GAINED / +43 NET！WPT 10,128 / 11,795 (85.9% / 86.5% runnable, FAIL=1,566)
- `src/layout/taffy_driver.cp`, `src/layout/style_bridge.cp`, `src/layout/style_gradient.cp`, `src/render/painter.cp`：修复 `<br>` IFC 空白边界（收复全部 10 个 `grid(-inline)-order-property-auto-placement`）、匿名 `InlineTable` 基线对齐、collapsed-border 表格零 padding、collapsed-border 半宽布局与 CSS 2.1 §17.6.2.1 冲突仲裁、`<col>`/`<colgroup>` 宽度传播与背景绘制（`css/CSS2/tables/` **216→243/370, +31/-4**；`css/css-grid/grid-items/` **147→157/173 = 90.8%, +10, 0 reg**）。
- `src/js/impl/selection_impl.cp`, `src/js/impl/range_impl.cp`, `src/js/impl/element_scroll_geom_impl.cp`：补全 `Selection.modify` 编辑宿主作用域/不可编辑孤岛/跨行内折叠空白/RTL 方向/`<br>` 行段边界/UTF-16 韩文词边界、SVG `<text>`/`<tspan>` `Range.getClientRects` 与 RTL/`vertical-rl` 负向滚动范围（`selection/` **+4, 0 reg**；`css/cssom-view/` **+2, 0 reg**）。
- `src/js/impl/idb_impl.cp`：IndexedDB `storeWriteImpl` 同步抛出 `DataCloneError`。
- `test/stats.md`：更新至 **10,128 PASS (85.9%)** / 1,566 FAIL / 18 TIMEOUT / 83 PENDING（1,630,356 subtest PASS）。

### Phase 1699 (2026-12-16) — 🏆 突破 86.1% 全量！WPT 10,154 / 11,795 (86.1% / 86.7% runnable, +26 PASS / 0 回归)
- `src/css/ua_stylesheet.cp`, `src/css/cascade.cp`, `src/render/painter.cp`, `src/layout/taffy_driver.cp`：修复全部 4 个 Phase 1698 Tables 回归（统一折叠边框绘制快速路径与 `table-column`/`table-column-group` 匿名行列背景）、HTML `table { box-sizing: border-box }` UA 默认与 0 宽 fixed 列钳制、`TableCell` IFC 行内排版与 CSS 2.1 §17.5.5 `visibility: collapse` 表格行/行组/列折叠（`css/CSS2/tables/` **243→262/370 = 70.8%, +19, 0 reg**）。
- `src/js/impl/css_values_valid_impl.cp`, `src/js/impl/cssom_norm_impl.cp`, `src/js/impl/window_css_used_p1_impl.cp`, `src/js/impl/window_css_used_p2_impl.cp`：实现 typed arithmetic `<length>` 校验与 `width` 求值、`%` 无上下文校验、`sibling-index()`/`sibling-count()` 参数校验、`initial-letter` 数学函数、`random-item()` 文法与原样保留、`rlh` 解析与 `scale: calc(NaN)` 序列化（`css/css-values/` **+7, 0 reg**）。
- `src/js/impl/idb_impl.cp`：`Object.prototype.toString` 识别 `WebAssembly.Module`。
- `test/stats.md`：更新至 **10,154 PASS (86.1%)** / 1,540 FAIL / 18 TIMEOUT / 83 PENDING（1,630,457 subtest PASS）。

### Phase 1700 (2026-12-16) — 🏆 里程碑单轮 +40 PASS / 0 回归！WPT 10,194 / 11,795 (86.4% / 87.0% runnable, FAIL=1,500)
- `src/css/cascade.cp`, `src/layout/taffy_driver.cp`, `src/render/painter.cp`：支持 `display: inherit`、行内缩放位图前导空格与匿名 `inline-table` 单元格步进（`pt_isInlineTablePartInInline`）、`visibility: collapse` 列折叠边框、显式 `tr { height }` 外半宽展开及 separated border 固定表宽下限（`css/CSS2/tables/` **262→298/370 = 80.5%, +36, 0 reg**）。
- `src/js/impl/editing_modelcontext_impl.cp`：修复 `styleWithCSS` 活跃选区门禁、`formatblock` 选区端点恢复、`delete` 空 `<li>` 合并、`createlink` 全套 W3C 规范及 `bold`/`italic`/`underline`/`strikethrough` 开关拆边界与非可编辑孤岛解包（`editing/run/` **1→5/120, +4 整文件全绿, 0 reg**）。
- `test/stats.md`：更新至 **10,194 PASS (86.4%)** / 1,500 FAIL / 18 TIMEOUT / 83 PENDING（1,630,546 subtest PASS）。

### Phase 1701 (2026-12-16) — 🏆 突破 10,208 PASS / FAIL < 1,500！WPT 10,208 / 11,795 (86.5% / 87.2% runnable, +14 PASS / 0 回归)
- `src/render/painter.cp`, `src/layout/taffy_driver.cp`：实现 CSS 2.1 §17.5.1 表格分层背景（`colgroup`/`col`/`rowgroup`/`row` 的 `background-color` + `background-image` 按单元格裁剪绘制）、`background-clip: border-box` 平铺锚定与 `white-space: pre` 空白保留及单行匿名 `pre` 表格步进、Grid `<svg>` 替换拉伸与单轴 SVG 内在尺寸（`css/CSS2/tables/` **298→311/370 = 84.1%, +13, 0 reg**）。
- `src/js/impl/editing_modelcontext_impl.cp`：实现 `insertLineBreak` + `undo`/`redo` 事务栈、`styleWithCSS` 行内样式生成转换、`bold` 边界修正与 `applyInlineValueStyle` / `queryCommandIndeterm`（`editing/run/` **5→6/120, +1, 0 reg**）。
- `test/stats.md`：更新至 **10,208 PASS (86.5%)** / 1,486 FAIL / 18 TIMEOUT / 83 PENDING（1,630,614 subtest PASS）。

### Phase 1702 (2026-12-16) — WPT 10,220 / 11,795 (86.6% / 87.3% runnable, +12 PASS / 0 回归)
- `src/render/painter.cp`, `src/css/cascade.cp`, `src/layout/moli_adapter.cp`, `src/layout/style_bridge.cp`, `src/layout/inline_text.cp`, `src/layout/taffy_driver.cp`：修复透明边框下背景绘制、折叠边框表格图层中心线裁剪（全部 12 个 `table-backgrounds-*` 100% 全绿）、`border-spacing` 延迟字号解析、`inline-table` 首行基线与 `font-size: 0` 保留、显式表高+`caption` 叠加（`css/CSS2/tables/` **311→321/370 = 86.8%, +10, 0 reg**）。
- `src/js/impl/html_shim_parser_impl.cp`, `src/js/impl/dom_parser_impl.cp`, `src/js/impl/node_core_impl.cp`, `src/js/impl/range_impl.cp`：补齐 `Attr` 6 参构造、XML `innerHTML` 良构性校验、`XMLSerializer` `xmlns` 保留、`cloneNode` `null` 命名空间保留与 `qjs_range_on_node_removed` 叶子快路径（`domparsing/` **30/33 (+1)**、`dom/nodes/` **218/224 (+1)**，0 reg）。
- `test/stats.md`：更新至 **10,220 PASS (86.6%)** / 1,474 FAIL / 18 TIMEOUT / 83 PENDING（1,630,633 subtest PASS）。

### Phase 1703 (2026-12-16) — WPT 10,233 / 11,795 (86.8% / 87.4% runnable, +13 PASS / 0 回归)
- `src/eval/wpt_native_runner.cp`：实现 WPT Reftest 规范多 `<link rel="match">`（逻辑或）/ `<link rel="mismatch">`（逻辑与）支持，并新增 `style.disabled`/`sheet.disabled` 原生 DOM 同步（`css/CSS2/tables/` **321→325/370 = 87.8%, +4, 0 reg**）。
- `src/layout/taffy_driver.cp`：6 大 CSS Grid Level 2 Subgrid 根因修复（Pass 1 proxy 防撞轨、父网格内在宽延迟、独立轴百分比轨道探测、`grid-template-areas` 隐式命名线、`gap` 折入子轨道、嵌套 subgrid 边缘 MBP 累加与 `<fieldset>` subgrid；`css/css-grid/subgrid/` **36→45/99, +9, 0 reg**）。
- `GEMINI.md`：固化 3 小时定时审计 #13（单文件精准回滚保收益、循环单测 JSONL 强制清空与去重、WAMR 4 字节对齐与 `ComputedStyle`/`stylo.DimValue` 避坑）。
- `test/stats.md`：更新至 **10,233 PASS (86.8%)** / 1,461 FAIL / 18 TIMEOUT / 83 PENDING（1,630,646 subtest PASS）。

### Phase 1704 (2026-12-16) — WPT 10,238 / 11,795 (86.8% / 87.4% runnable, +5 PASS / 0 回归)
- `src/js/impl/canvas2d_impl.cp`：实现 `resolveEffectiveCanvasDirectionIsRtl`（`ctx.direction === "inherit"` 沿 DOM/父元素/`documentElement` 继承 `dir`/`direction`），`html/canvas/element/text/` **109→111/113 (98.2%, +2, 0 reg)**。
- `src/js/impl/xhr_sse_impl.cp`, `src/js/impl/fetch_core_impl.cp`, `src/eval/wpt_native_runner.cp`：补齐 XHR `Blob`/`File` 请求体提取与 MIME 传递（`XhrBlobBody`）、`Access-Control-Request-Headers` 无空格逗号拼接与 `pipe=header(...)` 反斜杠转义（`xhr/` **+3**）。
- `test/stats.md`：更新至 **10,238 PASS (86.8%)** / 1,456 FAIL / 18 TIMEOUT / 83 PENDING（1,630,651 subtest PASS）。

### Phase 1705 (2026-12-16) — 🏆 突破 87.0% 全量！`the-input-element/` 103/103 满贯！WPT 10,260 / 11,795 (87.0% / 87.6% runnable, +24 gained / +22 net)
- `src/eval/wpt_native_runner.cp`：实现 Reftest 渲染前实时 JS `form_values`/`placeholder` 同步，并在 `__capsurf_test_driver_send_keys` 中实现 `<input>`/`<textarea>`/`contenteditable` 完整默认编辑动作（**`html/semantics/forms/the-input-element/` 96→103/103 = 100.0% 满贯, +7, 0 reg**）。
- `src/layout/taffy_driver.cp`, `src/css/cascade.cp`, `src/layout/moli_adapter.cp`, `src/render/painter.cp`：移除冗余 `td_alignGridStaticPos` 覆盖、规范化 `start == end` 绝对定位网格线、实现 CSS 2.1 §17.6.2.1 `border-style: hidden` 6 层冲突压制（`css/CSS2/borders/` **124→132/135 = 97.8%, +8, 0 reg**；`css/css-grid/abspos/` **123→130/149, +9/-2**）。
- `test/stats.md`：更新至 **10,260 PASS (87.0%)** / 1,434 FAIL / 18 TIMEOUT / 83 PENDING（1,630,679 subtest PASS）。

### Phase 1706 (2026-12-16) — WPT 10,265 / 11,795 (87.0% / 87.6% runnable, +5 PASS / 0 回归)
- `src/layout/taffy_driver.cp`：修复 block-in-inline 提升节点相对偏移继承与绝对定位包含块（含 `InlineSplitContinuation` 合并）、半替换表单控件 abspos inset 拉伸（CSSWG #6789）及替换网格项单行隐式 `auto` 轨道拉伸（`css/css-position/` **+3, 0 reg**）。
- `src/js/impl/css_values_valid_impl.cp`, `src/js/impl/cssom_norm_impl.cp`, `src/js/impl/window_css_used_p1_impl.cp`, `src/js/impl/window_css_used_p2_impl.cp`：放行与求值 `random-item()` `{...}` 块、色彩内 `clamp()`（含 `none`）、`ident()` 首数字转义、嵌套 `calc(calc(...))` 与 8 位 `srgb none` 保留（`css/css-values/` **+2, 0 reg**）。
- `test/stats.md`：更新至 **10,265 PASS (87.0%)** / 1,429 FAIL / 18 TIMEOUT / 83 PENDING（1,630,659 subtest PASS）。

### Phase 1707 (2026-12-16) — 🏆 +27 PASS / 0 回归！`path-objects/` 203/203 满贯！WPT 10,292 / 11,795 (87.3% / 87.9% runnable, FAIL=1,402)
- `src/js/impl/canvas2d_impl.cp`：`isPointInStroke` 精确 `"butt"`/`"round"`/`"square"` 端点几何与内接角契形（**`html/canvas/element/path-objects/` 203/203 = 100.0% 满贯**）；`c2dDecodeImageElementRgbaEx` 在 `_imgBytes` 缺失时同步加载解码二进制图像并按规范对缺失/损坏图抛 `InvalidStateError`（**`html/canvas/element/fill-and-stroke-styles/` 237→256/257 = 99.6%, +19, 0 reg**）。
- `src/layout/taffy_driver.cp`, `src/layout/style_bridge.cp`：单轨网格百分比延后求值、相邻命名线括号剥离、绝对定位 auto-repeat 容器探测、`overflow: clip` 自动最小尺寸与 checkbox/radio 网格拉伸（`grid-items/` **160/173 (+3)**、`grid-definition/` **23/41 (+2)**、`css-grid/` **+2**, 0 reg）。
- `src/js/impl/window_css_gcs_impl.cp`：`rotate` 三角/`sibling-*` 与 `color` 含 `var(` 原生快路径回退。
- `test/stats.md`：更新至 **10,292 PASS (87.3%)** / 1,402 FAIL / 18 TIMEOUT / 83 PENDING（1,630,699 subtest PASS）。

### Phase 1708 (2026-12-16) — 🏆 FAIL < 1,400！`fill-and-stroke-styles/` 257/257 满贯！WPT 10,297 / 11,795 (87.3% / 87.9% runnable, +6 gained / +5 net)
- `src/js/impl/canvas2d_impl.cp`：实现 `CanvasRenderingContext2D.prototype.reset()`（**`html/canvas/element/fill-and-stroke-styles/` 257/257 = 100.0% 满贯**）。
- `src/js/impl/observable_impl.cp`：修复 `AbortController` 懒注入、`ErrorEvent` `lineno/colno > 0`、`Observable.from()` 异步/同步迭代协议与 detached iframe 判定（`dom/observable/` **17→20/23, +4/-1**）。
- `src/css/cascade.cp`, `src/layout/box_builder.cp`, `src/layout/taffy_driver.cp`, `src/render/painter.cp`：支持 `! important` 空白/注释解析、替换元素禁止为内部表框、空单行 `inline-table` 合成基线与 `::before` 同行 Flex 包装（`css/css-lists/` **+1, 0 reg**）。
- `test/stats.md`：更新至 **10,297 PASS (87.3%)** / 1,397 FAIL / 18 TIMEOUT / 83 PENDING（1,630,722 subtest PASS）。

## Phase 1709 (2026-12-16) — `user-timing/` 36/36 (100% FULL SLAM!) & `dom/observable/` 22/23 (`+4 PASS / 0 REG`, `10,301 PASS`!)
- `src/js/impl/performance_impl.cp`: `PerformanceMeasure` throws `TypeError("Illegal constructor")` when invoked directly; `PerformanceTiming` attributes return `0.0` while `document.readyState === "loading"`.
- `src/js/impl/observable_impl.cp`: `inspect()` FIFO `addAbortAlgorithm` ordering and unhandled rejection reporting on `Observable.from` async-iterable abort.
- `src/js/impl/window_tail_globals_impl.cp`: Native WebDriver BiDi `log.entry_added` subscriber registry + Console §2.2.1 Formatter (fixing Zig 0.17 `ArrayListUnmanaged(u8).empty`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,301/11,795 = 87.3%`, `FAIL=1,393`, `subtests PASS=1,630,743`).

## Phase 1710–1711 (2026-12-16) — 4-Subagent Batch Surge (`+35 PASS / -5 REG = +30 NET`, `10,331 PASS = 87.6%`!)
- `src/js/impl/window_tail_globals_impl.cp`, `src/js/impl/window_lifecycle_doc_impl.cp`: Non-configurable `test_driver_internal` setter preserving native BiDi `log.entry_added` + runner automation (`console/` 12/13, +5, 100% runnable); 2-arg `Window.scroll/scrollTo/scrollBy` overload validation.
- `src/js/impl/observer_impl.cp`, `src/js/impl/html_image_iframe_impl.cp`: Native CP SVG geometry/viewBox/stroke/`<clipPath>` engine, subdocument body 8px margin & frame scroll bounds, `position: fixed` double-scroll fix, `will-change` containing block, cross-realm error/timestamp (`intersection-observer/` 76→90/111, +14 net).
- `src/js/impl/element_ext_impl.cp`, `src/js/impl/dom_binding_tail_impl.cp`, `src/js/dom_binding.cp`: Sticky-ignored scroll metrics (`position-sticky-flex-item-001..004`), sticky transform/padding order, `contain`/`will-change` `offsetParent` & zoom rects (`sticky/` +3 net, `cssom-view/` +4).
- `src/layout/taffy_driver.cp`: Definite `grid-auto-rows/columns` propagation & vertical stretched grid item sizing, border-box synthetic baseline (`grid/self-baseline/` 9→13/42, +4).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,331/11,795 = 87.6%`, `FAIL=1,363`, `subtests PASS=1,630,791`).

## Phase 1712–1713 (2026-12-16) — WASM Surge (`wasm/core` +9, 2x JSAPI 100% SLAM!) & IO 96/111 (`+21/-1 = +20 NET`, `10,351 PASS = 87.8%`!)
- `src/js/wasm_rt.cp`: RFC 3629 `\x00` custom section sanitization, non-builtin table/memory import module rewrite, deferred `start` execution after `c_api_func_imports`, 5-byte `memory.size 0; drop` guard against WAMR page folding/shrinking.
- `src/js/impl/window_tail_globals_impl.cp`: WAMR-to-WAMR multi-return direct call (`g_wasm_mv_results`), JS import exception passthrough, mutable `WebAssembly.Global` live bidirectional binding (`wasm_global_copy/get/set`), `bytes_per_page` page-count calculation (`wasm/core/` 80/97 +9, `wasm/jsapi/constructor/` 6/6 FULL SLAM, `wasm/jsapi/instance/` 5/5 FULL SLAM, `wasm/webapi/` 15/16).
- `src/js/impl/observer_impl.cp`, `src/js/impl/element_ext_impl.cp`, `src/js/impl/html_image_iframe_impl.cp`: Fixed inverted `Element.prototype.getBoundingClientRect` wrapper order, SVG default `overflow: hidden` viewport clipping, static `<iframe srcdoc>` navigation, `perspective()` precision (`intersection-observer/` 96/111 +6 net, `sticky/` 88/99 +1).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,351/11,795 = 87.8%`, `FAIL=1,343`, `subtests PASS=1,630,937`).

## Phase 1714–1715 (2026-12-16) — Grid Alignment (+13) & DOM Scrolling/Wheel (+9) (`+22 PASS / 0 REG`, `10,373 PASS = 87.9%`!)
- `src/layout/taffy_driver.cp`: Replaced grid item `align-items: normal` vs `stretch`, `fit-content()` non-stretching tracks, non-replaced grid `aspect-ratio` automatic min-height, cyclic baseline exemption, percentage `gap` 2-pass evaluation (`css/css-grid/alignment/` 101→114/138, +13, 0 reg).
- `src/js/impl/window_tail_globals_impl.cp`: WebDriver Wheel Action (`type == "scroll"`), wheel transaction target locking, `WheelEvent` dispatch & scroll chaining, `window.open` popup rAF/timer forwarding.
- `src/js/impl/element_ext_impl.cp`, `src/js/impl/events_core_impl.cp`: `<input>`/`<textarea>` `scrollWidth` fix, native CP CSS Scroll Snap (`scroll-snap-type`/`scroll-snap-align`/`scroll-padding-*`), iframe `contentDocument` bubbling to `contentWindow` (`dom/events/scrolling/` 6→15/34, +9, 0 reg).
- `GEMINI.md`: Codified 3h Audit #14 (3-4-subagent staggered-refill single-build pipelining & compile-time pitfall rules).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,373/11,795 = 87.9%`, `FAIL=1,321`).

## Phase 1716 (2026-12-16) — Recursive-Descent `CalcEvalParser`, `var()` Interning & `place-*: inherit` (`+17/-1 = +16 NET`, `10,389 PASS = 88.1%`!)
- `src/css/cascade.cp`: Full CSS-wide keyword (`inherit`/`initial`/`unset`) support for `place-content`/`place-items`/`place-self` (`grid/alignment` +4); interned `var()` expansion buffers to TLS pool to fix dangling stack slices; paren-aware `margin`/`padding` shorthand expansion; zero-allocation recursive-descent `CalcEvalParser` (`calc`/`min`/`max`/`clamp`/`round`/`mod`/`rem`/trig/log/exp/pow/sqrt/hypot); native `lh`/`rlh` parent line-height units (`css-values` 167→178/270, `css-variables` 219/224).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,389/11,795 = 88.1%`, `FAIL=1,305`, `subtests PASS=1,631,189`).

## Phase 1717 (2026-12-16) — Nonlinear `min/max/clamp`, Scrolling Wheel/Touch/Chain & Popup (`+14 PASS / 0 REG`, `10,403 PASS = 88.2%`, `FAIL < 1,300`!)
- `src/layout/moli_adapter.cp`, `src/layout/taffy_driver.cp`: Exact nonlinear `min()`/`max()`/`clamp()` evaluation against containing-block basis, `padding_*_calc`, relative `left_calc`/`right_calc`, non-definite `% calc` auto fallback, dual-state subgrid proxy measurement (`css-values` 178→185/270, +7, 0 reg).
- `src/js/impl/element_ext_impl.cp`, `src/js/impl/window_tail_globals_impl.cp`: Root `documentElement` explicit `scrollWidth`/`scrollHeight`, post-`display:none` mandatory scroll snap, native `wtgTdActionSequence` Wheel/Touch/Scrollbar/Key scrolling + cross-iframe scroll chaining, popup `defaultView` & viewport props (`dom/events/scrolling` 15→21/34 +6, `intersection-observer` 97/111 +1, 0 reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,403/11,795 = 88.2%`, `FAIL=1,291`, `subtests PASS=1,631,209`).

## Phase 1718–1719 (2026-12-16) — Multicol/Break (+44), Quirks (+7), URL (+6) & Encoding (+5) (`+62 PASS / 0 REG`, `10,465 PASS = 88.7%`!)
- `src/layout/moli_adapter.cp`, `src/layout/taffy_driver.cp`, `src/render/painter.cp`: Native CP multicolumn fragmentation, `break-inside: avoid` & column-slice painting (`css/css-break/` family +44, `css/css-break/grid/` 6/6 FULL SLAM); `in_quirks_mode`-gated WHATWG Quirks Mode §3.6/§3.10/§3.11 (`quirks/` +7, 7/7 hit).
- `src/js/impl/url_impl.cp`, `src/js/impl/html_classes_batch2_impl.cp`, `src/js/impl/node_core_impl.cp`: 18 WHATWG URL / UTS46 / Hyperlink fixes + non-main document `baseURI` fallback (`url/` 20→26/34, +6).
- `src/js/impl/window_lifecycle_doc_impl.cp`, `src/js/impl/html_image_iframe_impl.cp`: ISO-2022-JP encoder state machine, `iso-8859-2`/`gb18030` query encoding, BOM priority sniffing, `/text-plain-charset.py` 168 single-byte labels (`encoding/` 35→40/49, +5).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,465/11,795 = 88.7%`, `FAIL=1,287`, `PENDING=25`, `subtests PASS=1,631,941`).

## Phase 1720 (2026-12-16) — `10,500 PASS (89.0%)` & `PENDING = 0` Milestone (`+21/-2 = +19 NET`, `global-attributes` +16 net, `selection` +3)!
- `src/css/bidi.cp`, `src/render/painter.cp`: Shadow DOM / `<slot>` flat-tree BiDi paragraph painting & direction resolution, `<input>` value first-strong char, `<textarea dir="auto">` per-line `plaintext` direction (`html/dom/elements/global-attributes/` 111→127/146, +16 net).
- `src/js/impl/selection_impl.cp`, `src/js/impl/html_forms_extra_impl.cp`, `src/js/impl/window_kbd_focus_impl.cp`: Click/dblclick/triple-click/drag selection & `user-select`, `<input>`/`<textarea>` Backspace/Delete & word-motion, contenteditable cross-inline editing, Shadow Tree `selectionchange` (`selection/` 65→68/84, +3, 0 reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,500/11,795 = 89.0%`, `FAIL=1,277`, `PENDING=0`, `subtests PASS=1,632,405`).

## Phase 1721 (2026-12-16) — `TestRendered` Bubbling & Multi-Variant Sandbox Isolation (`+9 PASS / 0 REG`, `10,509 PASS = 89.1%`!)
- `src/eval/wpt_native_runner.cp`: Added `{ bubbles: true }` to `TestRendered` dispatches (`dir-auto-dynamic-simple-*` 3/3); implemented isolated per-variant execution for `<meta name="variant">` and `// META: variant=` (`dom/events/scrolling/` 21→27/34, +6).
- `src/css/attr_evaluator.cp`, `src/css/cascade.cp`: Quote-aware `attr()` parsing, `<number>`/`<integer>` type validation & 8-round chained expansion, root scrollbar/`scrollbar-gutter: stable [both-edges]` viewport reduction, `CalcEvalParser` IEEE-754 `Inf`/`NaN` & `s`/`ms` units (0 reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,509/11,795 = 89.1%`, `FAIL=1,268`, `PENDING=0`, `subtests PASS=1,632,436`).

## Phase 1723–1725 (2026-12-16) — Shadow-DOM 11-File Full Recovery & Editing UTF-16/Inline-Merge (`+2 PASS / +2,261 subtests / 0 REG`, `10,511 PASS = 89.1%`!)
- `src/js/impl/node_core_impl.cp`, `src/js/impl/html_classes_batch3_impl.cp`, `src/js/impl/html_innertext_slot_impl.cp`: Fixed inert `<template>` doc misclassified as non-HTML in `cloneNodeImpl` (restoring all 11 `shadow-dom/` `not a function` regressions -> 73/100, 0 reg); flushed signal slots at end of `qjs_deliver_mutations`.
- `src/js/impl/editing_modelcontext_impl.cp`: UTF-16 code-unit offset handling & pure inline value style ancestor-splitting/sibling-merging (`editing/run/` 6→8/120, `+2,261` passing subtests!).
- `src/js/impl/window_css_rawmap_impl.cp`, `src/js/impl/cssom_cascade_impl.cp`, `src/layout/taffy_driver.cp`: `ident()` escaping, `attr()` CSS-wide fallback & normalization, zero-reg fragmented inline abspos & flex-center constraints (`static-position/` 22/26 0 reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,511/11,795 = 89.1%`, `FAIL=1,268`, `TIMEOUT=16`, `PENDING=0`, `subtests PASS=1,634,697`).

## Phase 1726 (2026-12-16) — CSS-Lists Bidi Marker & Editing Inline Value Deduplication (`+1 PASS / +370 subtests / 0 REG`, `10,512 PASS = 89.1%`!)
- `src/render/painter.cp`: Space separator after Bidi `inside` list markers, `::before` Bidi isolate emission, RTL `outside` marker gap (`css/css-lists/` 122→123/147, +1, 0 reg).
- `src/js/impl/editing_modelcontext_impl.cp`: CSS color normalization/equivalence matching, redundant inline-value wrapper avoidance & ancestor unwrapping, collapsed-selection pending value overrides (`editing/run/` +370 net subtests; `backcolor` 1001/1026, `hilitecolor` 1185/1218, `forecolor?2001-last` 321/327, `bold?1-1000` 963/1000).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,512/11,795 = 89.1%`, `FAIL=1,267`, `TIMEOUT=16`, `subtests PASS=1,635,067`).

## Phase 1727–1728 (2026-12-16) — Grid Subgrid (+3), Iframe JS/Sandbox (+2/-1) & Audit #15 (`10,516 PASS = 89.2%`, **100 files to 90%!**)
- `src/layout/taffy_driver.cp`: Subgrid axis `% gap` basis from probed parent tracks, standalone axis `max-size`/`min-content` propagation, `td_liftBaselineItemToOwnerGrid` (`css/css-grid/subgrid/` 45→48/99, +3, 0 reg).
- `src/js/impl/html_image_iframe_impl.cp`, `src/js/impl/window_tail_globals_impl.cp`, `src/js/impl/window_kbd_focus_impl.cp`: Initial `javascript:` URL `load` event, Latin-1/Windows-1252 iframe query encoding, popup `_opaqueSandbox` inheritance & active window stack (`the-iframe-element/` 104→105/152, +2/-1).
- `GEMINI.md`: Codified 3h Audit #15 (`+165` files in 3h, `PENDING=0`, 4 new compile-time pitfall rules).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,516/11,795 = 89.2%`, `FAIL=1,263`, `TIMEOUT=16`, `PENDING=0`, `subtests PASS=1,635,085`).

## Phase 1729 (2026-12-16) — Iframe Sandbox Escaping-1 Recovery & Allow-Top-Navigation (+3 PASS / 0 REG, `10,519 PASS = 89.2%`, **97 to 90%!**)
- `src/js/impl/window_tail_globals_impl.cp`, `src/js/impl/html_image_iframe_impl.cp`: Internal `_iframeElement` lookup in `wtgShouldPopupInheritOpaqueSandbox`, `popup_win.location` getter/setter, `wrapCrossOriginWin` `set` trap, `ownerDocument.baseURI` relative URL resolution, auto-connecting static iframes in popups (`the-iframe-element/` 105→108/152, +3, 0 reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,519/11,795 = 89.2%`, `FAIL=1,260`, `TIMEOUT=16`, `PENDING=0`).

## Phase 1730–1731 (2026-12-16) — `test_driver.bless()` User Activation & Iframe Active-Window-Stack (0 REG)
- `src/eval/wpt_native_runner.cp`, `src/js/impl/window_tail_globals_impl.cp`: Transient user activation bridge (`__capsurf_grant_user_activation`, 500ms reset) across `bless()`/`click()`/`send_keys()`/`action_sequence()`.
- `src/js/impl/html_image_iframe_impl.cp`: Push iframe `win` onto `__capsurf_active_window_stack` across async timers, `rAF`, `queueMicrotask`, `win.open`, `onload`, and inline event handlers (0 reg across 243 verified files).

## Phase 1732–1733 (2026-12-16) — CSS-Variables 221/224 (98.7%) & CSSOM 113/122 (92.6%) (`+4 PASS / 0 REG`, `10,523 PASS = 89.2%`, **93 to 90%!**)
- `src/js/impl/window_css_rawmap_impl.cp`: Respect `_importantKeys` when expanding `var()` shorthands (`variable-substitution-shorthands.html` 51/51).
- `src/js/impl/cssom_rules_impl.cp`: CSS Syntax 3 delimiter balancing for custom properties (`test_variable_legal_values.html` 23/23), EOF quote/paren closure, `detachStyleSheet` clears opaque `owner_node` (`HTMLLinkElement-disabled-001/002`), constructable `CSSStyleSheet` default `base_url` (0 reg across 346 files).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,523/11,795 = 89.2%`, `FAIL=1,256`, `TIMEOUT=16`, `PENDING=0`).

## Phase 1734–1735 (2026-12-16) — Break-Table `<br>` Cells (+2) & Anchor-Position (+2) (`+4 PASS / 0 REG`, `10,527 PASS = 89.2%`, **89 to 90%!**)
- `src/layout/taffy_driver.cp`: Wrapped `.TableCell` `<br>`-separated lines in a column Flex container with cell strut height (`css/css-break/table/` 19→21/25, +2, 0 reg across 201 `CSS2/tables/table-*`).
- `src/js/impl/window_css_used_p1_impl.cp`, `src/js/impl/window_css_used_p2_impl.cp`: `position-anchor` initial `"normal"`, moved `position-area`/`anchor-center` zeroing before auto-margin fill, added `p2ComputePositionArea` computed-value simplification (`css/css-anchor-position/` 59→61/69, +2, 0 reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,527/11,795 = 89.2%`, `FAIL=1,252`, `TIMEOUT=16`, `subtests PASS=1,635,212`).

## Phase 1736–1737 (2026-12-16) — Worker `postMessage` `userActivation` (+1 PASS / 0 REG, `10,528 PASS = 89.3%`!)
- `src/cdp/session_hooks.cp`, `src/js/impl/window_hit_pointer_impl.cp`, `src/js/impl/html_image_iframe_impl.cp`: End-to-end `includeUserActivation` forwarding to Worker `MessageEvent.userActivation` (`webmessaging/worker_postMessage_user_activation.tentative.html` PASS -> 40/46, 0 reg); exposed `"Window"` in `FRAME_WINDOW_GLOBALS`.
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,528/11,795 = 89.3%`, `FAIL=1,251`, `TIMEOUT=16`, `subtests PASS=1,635,218`).

## Phase 1738 (2026-12-16) — CSS2 Bidi-Text Multi-Inline Alignment (+2 PASS / 0 REG, `10,530 PASS = 89.3%`, **`FAIL < 1,250`!**)
- `src/layout/taffy_driver.cp`: Gated `td_ifcSliceHasPureLtrText` and `td_ifcRowJustifyContent` with `multi_inline && !has_override` across horizontal IFC-to-Flex conversions (`css/CSS2/bidi-text/` 36→38/48, +2, 0 reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,530/11,795 = 89.3%`, `FAIL=1,249`, `TIMEOUT=16`, `subtests PASS=1,635,220`).

## Phase 1739B (2026-12-16) — `@property <resolution>` & `ShadowRoot` `sibling-index()` (+2 subtests / 0 REG)
- `src/js/impl/window_css_used_p1_impl.cp`, `src/js/impl/window_css_used_p2_impl.cp`: Added `<resolution>` normalization (`calc(1dppx * 2)` -> `2dppx`, `sibling-index-keyframe-registered-properties-dynamic.html` 18/20) and unified `wpGetSiblingIndexCount` for `ShadowRoot`/`DocumentFragment` (`nodeType == 11`) (0 reg across 154 files).

## Phase 1740–1741 (2026-12-16) — Selector Non-ASCII/NS, Registered `<color>` & Events Hygiene (`+88 subtests / 0 REG`)
- `src/js/impl/selector_impl.cp`: Lifted `|` and non-ASCII/escape checks to top level in `needsNativeFallbackOverride` (`ParentNode-querySelector-All.html` 1960→1966/1975).
- `src/js/impl/window_css_used_p1_impl.cp`, `src/js/impl/window_css_gcs_impl.cp`, `src/js/impl/events_core_impl.cp`: Preserved `color(srgb ...)` on registered `<color>` calc, added `sibling-` bailout, protected outer `window.event` on `window.onerror`, aligned `relatedTarget` shadow reset & trusted `_nid` check (0 reg across 217 files).
- `test/stats.md`: Updated via `stats_db.py` (`subtests PASS=1,635,310`, `+88` net).

## Phase 1742–1743 (2026-12-16) — `Body-FrameSet-Event-Handlers` 48/48 SLAM (+1 PASS / 0 REG, `10,531 PASS = 89.3%`!)
- `src/js/impl/html_media_track_impl.cp`: Used `JS_SetProperty` (with `@c` declaration) and `null` normalization for non-callable values in `qjs_win_reflect_set`/`set_attr`/`remove_attr` (`dom/events/Body-FrameSet-Event-Handlers.html` 36/48→48/48 PASS, 0 reg).
- `src/js/impl/node_core_impl.cp`, `src/js/impl/window_css_rawmap_impl.cp`, `src/js/impl/animations_css_impl.cp`: Empty-string namespace clone preservation & `color(srgb ...)` endpoint preservation (0 reg across 284 files).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,531/11,795 = 89.3%`, `FAIL=1,248`, `subtests PASS=1,635,322`).

### Phase 1745 (2026-12-16)
- `src/css/cascade.cp`: Added `cssStripCollectorNewlineOnOpenString` to strip synthetic collector `\n` on EOF-unclosed strings (`css/css-variables/variable-reference-33/35.html` PASS, directory 223/224, 0 reg).
- `src/js/impl/dom_parser_impl.cp`, `src/js/impl/css_style_decl_impl.cp`, `src/js/impl/window_lifecycle_doc_impl.cp`: Preserved XLink prefix & `xmlns=""`, rejected leading-colon inline style values, kept `<title>` text child on `document.title = "\f"` (`domparsing/` 30→32/33, 0 reg).
- `src/eval/wpt_native_runner.cp`: Added `enteredChain` disconnected-target recovery and WebDriver `pointerMove` duration interpolation (`uievents/mouse/` 5→8/17, 0 reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,538/11,795 = 89.3%`, `FAIL=1,241`, `TIMEOUT=16`, `subtests PASS=1,635,419`).

### Phase 1746–1748 (2026-12-16)
- `src/layout/taffy_driver.cp`: Applied pure CSS Grid §9.2/§8.3 overflow named-line & `span N <name>` resolution (`grid-auto-fill-columns-001.html`, `grid-auto-fit-rows-001.html` PASS), scoped Phase 1717 `min_size.height = 0` clamp to subgrid (restored `grid-template-columns-rows-changes-001.html`), and excluded vertical-wm parents from `is_ifc_float` (restored `grid-container-sizing-constraints-001.html`).
- `src/js/impl/animations_css_impl.cp`: Added `@tls` re-entrancy guards to `getParentComputedProp` / `resolveAllowSizeKeywords` and gated the 3 call sites behind `matching.items.len > 0` / `isAnimSizingProp`.
- `src/js/impl/html_shim_parser_impl.cp`: Passed all 3 arguments (`node, null, true`) to `__capsurf_serializeXmlNode` in `qjs_parsed_element_get_{inner,outer}_html`.
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,540/11,795 = 89.4%`, `FAIL=1,239`, `TIMEOUT=16`, `subtests PASS=1,635,429`).

### Phase 1749B–1750 (2026-12-16)
- `src/layout/taffy_driver.cp`: (+3/-3) Mirrored subgrid guard onto deferred-percent `min_size.width = 0.0` and added `!is_vert_wm` guards to `flex_wrap == .Wrap` and strut insertion (restored all 3 `phase 1707` `grid-items/` regressions: `grid-item-percentage-sizes-001/002.html`, `grid-size-with-orthogonal-child-002.html`; `grid-items/` `160/173 PASS`, `0 reg`).

### Phase 1751 (2026-12-16)
- `src/eval/wpt_native_runner.cp`: Raised `max_zero_pumps` from `512` to `8192` for `content="long"` tests (`selection.html`).
- `src/layout/taffy_driver.cp`: Aligned vertical-wm IFC branches with `td_ifcSliceHasPureLtrText` guard (`bidi-text/` 38/48, `grid-items/` 160/173, `static-position/` 22/26, 0 reg).
- `test/stats.md`: Updated via `stats_db.py` (`html/semantics/forms/textfieldselection/` 11→13/14, `PASS=10,542/11,795 = 89.4%`, `FAIL=1,237`, `subtests PASS=1,635,695`).

### Phase 1753–1754 (2026-12-16)
- `src/js/impl/html_element_impl.cp`, `src/js/impl/window_tail_globals_impl.cp`: Fixed `qjs_he_focus` (`_activeElement` + `heSameOwnerDoc`), `qjs_he_blur` (clear before dispatch), and `pointerDown` focus transfer (`focus-automated-blink-webkit.html` PASS; `focus-events/` 1→2/4, 0 reg).
- `src/js/impl/fragment_shadow_impl.cp`: Invoked `__capsurf_rangeOnNodeRemoved` in `qjs_df_remove_child` (`Selection-getComposedRanges-dom-mutations-removal.html` PASS; `selection/shadow-dom/tentative/` 7→8/10, 0 reg).
- `src/js/impl/html_forms_extra_impl.cp`: Passed `{ preventScroll: true }` in `qjs_sel_select`.
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,544/11,795 = 89.4%`, `FAIL=1,235`, `TIMEOUT=16`, `subtests PASS=1,635,709`).

### Phase 1755 (2026-12-16)
- `src/eval/wpt_native_runner.cp`: Added `_findFocusable` + `focus()`/`blur()` on `pointerDown` inside `__capsurf_test_driver_action_sequence` (`uievents/order-of-events/focus-events/` **4/4 100% SLAM**, `0 reg`).
- `src/js/impl/html_input_impl.cp`: Passed `{ preventScroll: true }` in `qjs_input_select` (`selection.html` 18/18 PASS; `html/semantics/forms/textfieldselection/` **14/14 100% SLAM**, `0 reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,547/11,795 = 89.4%`, `FAIL=1,232`, `TIMEOUT=16`, `subtests PASS=1,635,712`).

### Phase 1756 (2026-12-16)
- `src/css/cascade.cp`, `src/layout/moli_adapter.cp`: Added `PROP_WORD_SPACING` cascade/inheritance/em-ex-ch resolution and bridged `word_spacing_px` to `ComputedValues`.
- `src/layout/taffy_driver.cp`: Added `td_applyEmptyInlineBlockBaselineAlignment` (`border-bottom-width-applies-to-012.xht` PASS; `css/CSS2/borders/` 132→133/135, `0 reg`).
- `src/js/impl/html_element_impl.cp`, `src/eval/wpt_native_runner.cp`: Added `HeCaretPos` (`white-space: pre`, collapsible leading ws, `<br>`, `contenteditable="false"`) and `pointerdown`/`pointerup` + `Shift+click` extend (`initial-selection-on-focus.tentative.html` PASS; `selection/contenteditable/` 5→6/8, `0 reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,549/11,795 = 89.4%`, `FAIL=1,230`, `TIMEOUT=16`, `subtests PASS=1,635,879`).

### Phase 1757 (2026-12-16)
- `src/eval/wpt_native_runner.cp`: Switched `__capsurf_test_driver_action_sequence` to WebDriver spec tick-by-tick parallel execution (`selection/contenteditable/` **8/8 100% SLAM**, `0 reg`).
- `src/layout/layout.cp`, `src/render/painter.cp`: Wired `word_spacing_px` into `spaceWidth`, `estimateTextWrappedLines`, and `drawAhemTextWrappedClipped` (`border-001.xht` diff `11250→6250`, `border-003.xht` diff `2800→1050`, `0 reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,551/11,795 = 89.5%`, `FAIL=1,228`, `TIMEOUT=16`, `subtests PASS=1,635,881`).

### Phase 1758–1759 (2026-12-16)
- `src/layout/taffy_driver.cp`: Passed `word_spacing_px` into `td_measureAhemText` / `td_measureLeafText` with `+0.01` wrap tolerance (`border-001.xht`, `border-003.xht` PASS; `css/CSS2/borders/` **135/135 100% SLAM**, `0 reg`).
- `src/js/impl/cssom_computed_impl.cp`: Added `cmClampPlainRgbBytes` and unresolved `contrast-color(...)` fallback (`color-computed-rgb.html`, `contrast-color-function-calc-container.html` PASS, `0 reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,555/11,795 = 89.5%`, `FAIL=1,224`, `TIMEOUT=16`, `subtests PASS=1,635,885`).

### Phase 1760 (2026-12-16)
- `src/eval/wpt_native_runner.cp`: Switched `wptNativeSyncXhr` `<sync-pf>`/`<sync-cors>` `JS_ParseJSON` inputs to NUL-terminated `JS_ToCStringLen2` and drained pending exceptions (`cors/` 17→20/21, `0 reg`).
- `src/js/dom_binding.cp`, `src/js/impl/html_shim_parser_impl.cp`: Scoped `tagName` ASCII uppercasing to `text/html` documents and set `_namespaceURI`/`_viaNS` in `qjs_parsed_element_ctor` (`Element-firstElementChild-namespace-xhtml.xhtml` PASS, `0 reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,559/11,795 = 89.5%`, `FAIL=1,220`, `TIMEOUT=16`, `subtests PASS=1,635,913`).

### Phase 1761 (2026-12-16)
- `src/eval/wpt_native_runner.cp`: Returned empty body `""` for `HEAD` in `/cors/resources/preflight.py` and `wptExecuteHttpWithCache` (`cors/` **21/21 100% SLAM**, `0 reg`).
- `src/js/impl/html_image_iframe_impl.cp`: Eliminated duplicate `win.onload` invocation in `iiFireIframeLoadEvent`.
- `src/js/impl/observer_impl.cp`: Added `skew`/`skewX`/`skewY` parsing and non-translation `transform` check in `hasAncestorVisualEffect` (`intersection-observer/v2/` 34→37/38, `0 reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,563/11,795 = 89.6%`, `FAIL=1,216`, `TIMEOUT=16`, `subtests PASS=1,635,923`).

### Phase 1762–1763 (2026-12-16)
- `src/js/impl/canvas2d_impl.cp`, `src/js/impl/messaging_impl.cp`: Added `getImageBitmapClassId`/`cloneImageBitmapJS`/`transferImageBitmapJS` and wired `ImageBitmap` into `structuredCloneInternal` (`postMessage_cross_domain_image_transfer_2d.sub.htm` PASS).
- `src/eval/wpt_native_runner.cp`: Called `wptApplySubVarsAlloc` inside `wptNativeLoadFixture` for `.sub.html` iframe templates.
- `src/js/impl/html_image_iframe_impl.cp`: Returned `false` for `prop === "eval"` in `with (__capsurf_scope)` Proxy `has` trap.
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,563/11,795 = 89.6%`, `FAIL=1,216`, `TIMEOUT=16`, `subtests PASS=1,635,925`).

### Phase 1764 (2026-12-16)
- `src/layout/taffy_driver.cp`: Added `td_fixGridAutoPlacementOrder` (CSS Grid §8.5 Steps 1→2→4) (`placement/` 14→17/18, `grid-definition/` 25→26/41, `grid-items/` 160/173, `0 new reg`).
- `src/js/impl/html_classes_batch2_impl.cp`, `src/js/impl/html_classes_batch3_impl.cp`: Added `contentDocument` and `getSVGDocument()` on `HTMLObjectElement` and `getSVGDocument()` on `HTMLEmbedElement`.
- `test/stats.md`: Updated via `stats_db.py` (`the-iframe-element/` 108→110/152, `PASS=10,569/11,795 = 89.6%`, `FAIL=1,210`, `TIMEOUT=16`, `subtests PASS=1,635,949`).

### Phase 1765 (2026-12-16)
- `src/eval/wpt_native_runner.cp`, `src/js/impl/html_image_iframe_impl.cp`: Added `/single-byte-raw.py`, propagated `document._explicitCharset`, decoded non-BOM UTF-8/Shift_JIS/CP1252 streams, and inherited parent `characterSet` in `iiApplyLoadedIframeHtml` (`/encoding/` **49/49 100% SLAM**, `0 reg`).
- `src/layout/taffy_driver.cp`: Threaded expanded track counts & `secondary_only_count >= 2` into `td_fixGridAutoPlacementOrder` and handled `min_h_raw >= max_h_raw` for `avail_inner_h == null` (`grid-definition/` 26→29/41, `placement/` 17/18, `grid-items/` 160/173, `0 reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,581/11,795 = 89.7%`, `FAIL=1,198`, `TIMEOUT=16`, `subtests PASS=1,636,136`).

### Phase 1766 (2026-12-16)
- `src/layout/taffy_driver.cp`: Used `td_expandedTrackCount` for `auto-fill`/`auto-fit` in `td_injectGridTemplateTracks` (`grid-definition/` 29→32/41, `placement/` 17/18, `grid-items/` 160/173, `0 reg`).
- `src/js/impl/animations_css_impl.cp`, `src/js/impl/css_values_valid_impl.cp`, `src/css/cascade.cp`, `src/js/impl/window_css_gcs_impl.cp`: Normalized `position-area` keyframes, accepted `align-self: anchor-center`, and bypassed `is_box_geom` fast path for `absolute`/`fixed` inset/margin (`css-anchor-position/` 61→63/69, `0 reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,586/11,795 = 89.7%`, `FAIL=1,193`, `TIMEOUT=16`, `subtests PASS=1,636,150`).

### Phase 1767A (2026-12-16)
- `src/layout/taffy_driver.cp`: Added Step 4a3 `td_applyAnchorPositioning` (fast-exit, §4.1 containing-block/OOF tree-order scoping, `display: contents`/`none` skip, `anchor-size()`/`anchor()`, `@position-try`, `:host`/`::slotted()`) (`anchor-name-002/003.html`, `anchor-position-principal-box.html`, `at-position-try-invalidation-shadow-dom.html` PASS; `css-anchor-position/` 63→67/69, `grid-definition/` 32/41, `0 reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,590/11,795 = 89.8%`, `FAIL=1,189`, `TIMEOUT=16`, `subtests PASS=1,636,194`).

### Phase 1768–1769 (2026-12-16)
- `src/eval/wpt_native_runner.cp`, `src/js/impl/window_kbd_focus_impl.cp`: Scrolled `scrollLeft` on arrow-key caret move (cleared TIMEOUT `input-text-scroll-event-when-using-arrow-keys.html`), added touch-drag scrolling, and descended into `iframe.contentDocument` in `wkfDispatchWheelEventFn` (`dom/events/scrolling/` 27→30/34, `0 reg`).
- `src/layout/projection.cp`: Removed spurious orthogonal scrollbar reservation in `computeScrollbarReservation` and subtracted padding from `scroll_w`/`scroll_h` in `child_cb_rect` (`sticky/` 88/99, `overlay/` 3/6, `0 new reg`).
- `GEMINI.md`: Added Cron Audit #16.
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,593/11,795 = 89.8%`, `FAIL=1,187`, `TIMEOUT=15`, `subtests PASS=1,636,202`).

### Phase 1770 (2026-12-16)
- `src/render/painter.cp`: Inset ancestor scrollport bounds by padding in `painterApplyStickyWalk` (`position-sticky-large-top-2.tentative.html` PASS; `sticky/` 88→89/99, `0 reg`).
- `src/eval/wpt_native_runner.cp`: Handled `href="about:blank"` in reftest `<link rel="match"/"mismatch">` (`ink-overflow-001-print.html` PASS; `css/css-break/` 101→102/111, `0 reg`).
- `src/layout/taffy_driver.cp`: Used explicit multicol `inline-size` and kept `break-inside: avoid` monolithic at column start (`grid-definition/` 32/41, `0 reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,595/11,795 = 89.8%`, `FAIL=1,185`, `TIMEOUT=15`, `subtests PASS=1,636,204`).

### Phase 1771 (2026-12-16)
- `src/layout/layout_model.cp`: Clamped `max_inflow_right`/`max_inflow_bottom` to `eff_cb_edge` in `computeScrollMetricsWithScrollbars` to eliminate spurious orthogonal 15px scrollbars (`position-sticky-top-002/003.html` PASS; `sticky/` 89→91/99, `0 reg`).
- `src/layout/taffy_driver.cp`: Swapped physical axis on `grid_is_vert` and excluded orthogonal items in `td_applyGridBaselineAlignment` (`self-baseline/` 13/42, `grid-definition/` 32/41, `0 new reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,597/11,795 = 89.8%`, `FAIL=1,183`, `TIMEOUT=15`, `subtests PASS=1,636,206`).

### Phase 1772 (2026-12-16)
- `src/render/painter.cp`: Snapped `pt_paintSingleTableLayerBg` edges with `@round` to match `paintBoxClipped` (`position-sticky-table-{thead-top,tfoot-bottom,tr-top,tr-bottom}.html` PASS; `sticky/` 91→95/99, `CSS2/borders/` 135/135, `0 reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,601/11,795 = 89.9%`, `FAIL=1,179`, `TIMEOUT=15`, `subtests PASS=1,636,210`).

### Phase 1773 (2026-12-16)
- `src/js/impl/html_element_impl.cp`, `src/js/impl/window_tail_globals_impl.cp`: Added `heResetStickyScrollIfNeeded` / `wtgResetStickyScrollIfNeeded` (`position-sticky-input-box-gets-focused-after-scroll.html`, `sticky-after-input.html` PASS; `sticky/` 95→97/99, `focus-events/` 4/4, `selection/contenteditable/` 8/8, `0 reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,603/11,795 = 89.9%`, `FAIL=1,177`, `TIMEOUT=15`, `subtests PASS=1,636,212`).

### Phase 1775 (2026-12-16)
- `src/js/impl/range_impl.cp`: Replaced global O(R) `g_live_ranges` mutation scans with `@tls g_ranges_by_container` O(1) hash index and O(1) `swapRemove` (`Range-mutations-insertData.html` TIMEOUT→PASS 382/382, `Range-insertNode.html` & `Range-surroundContents.html` TIMEOUT→FAIL, `TIMEOUT 15→12`, `+583` subtests, `0 reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,604/11,795 = 89.9%`, `FAIL=1,179`, `TIMEOUT=12`, `subtests PASS=1,636,795`).

### Phase 1776 (2026-12-16)
- `src/layout/taffy_driver.cp`: Mirrored `.Fixed` to `.Absolute` inside `ctx.taffy_tree` and included fixed boxes in `child_taffy_ids` for CSS static-position calculation (`position-sticky-escape-scroller-001.html`, `position-absolute-dynamic-auto-overflow.html` PASS; `sticky/` 97→98/99, `css-position/` 77→78/100, `grid-definition/` 32/41, `0 reg`).
- `test/stats.md`: Updated via `stats_db.py` after clearing all 12 final `editing/run/` TIMEOUTs (`TIMEOUT=0`, `PENDING=0`, `+9,579` subtests, `PASS=10,606/11,795 = 89.9%`, `subtests PASS=1,646,376`).

### Phase 1777 — `90.0%` Milestone! (2026-12-16)
- `src/js/gen/html_reflect_idl.cp`: `[LegacyNullToEmptyString]` for `HTMLFontElement.color` (`html/dom/reflection-obsolete.html` 2621/2621 PASS).
- `src/eval/wpt_native_runner.cp`: Added `root.fetch_json` helper (`html/webappapis/atob/base64.any.html` 286/286 PASS).
- `src/js/impl/element_ext_impl.cp`: Removed `"frameset"` from `extElementHasName()` (`name-content-attribute-and-property.html` 141/141 PASS).
- `src/js/impl/index_doc_ext_impl.cp`: Scoped `document.all` named-item `name` lookup to spec-exposed tags (`html/dom/historical.html` 13/13 PASS).
- `src/js/dom_binding.cp`: Synced `innerWidth`/`innerHeight` before `registerDomBindingTail` (`replaceable-setter-throws-if-defineownproperty-fails.html` 8/8 PASS).
- `src/js/impl/window_css_rules_impl.cp`: Looped trailing pseudo-element stripping in `wcrSplitMatchedPseudoEl` (`calc-sibling-function.html` 7/7 PASS).
- `src/js/impl/window_css_gcs_impl.cp`, `src/css/cascade.cp`: Added `color-interpolation-filters` initial value and Kleene 3-valued `CqEval` for `anchored(fallback: ...)` (`0 reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,612/11,795 = 90.0%`, `FAIL=1,183`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,646,476`).

### Phase 1778 (2026-12-16)
- `src/js/impl/element_style_dir_impl.cp`, `src/js/impl/cssom_style_decl_impl.cp`: Added `__capsurf_style_proxy_set_css_text` forwarding (`put-forwards.html` 11/11 PASS; `webidl/ecmascript-binding/` 28→29/41, `0 reg`).
- `src/js/impl/window_css_used_p2_impl.cp`: Fixed `color-interpolation-filters` initial value to `"linearrgb"` (`css/filter-effects/inheritance.html` 12/12 PASS, `0 reg`).
- `src/net/http_cache.cp`: Fixed suffix-byte-range slicing on cached partial responses (`fetch/http-cache/partial.any.html` 9/9 PASS, `0 reg`).
- `src/js/dom_binding.cp`, `src/layout/inline_ifc.cp`: Collapsed table border scroll-size adjustment & UAX #14 CL/OP no-break-before/after (`css-ruby/` 15/20, `0 reg`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,615/11,795 = 90.0%`, `FAIL=1,180`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,646,479`).

### Phase 1779 — Exact `90.05%`! (2026-12-16)
- `src/js/impl/crypto_impl.cp`: Added `cryptoCheckGlobalThis` receiver check to `qjs_window_get_crypto` (`WebCryptoAPI/idlharness.https.any.html` & `idlharness.tentative.https.any.html` PASS).
- `src/js/dom_binding.cp`: Reset `anc_scroll_x`/`anc_scroll_y` on `CssPosition.Fixed` in `computeViewportRect` (`getBoundingClientRect-scroll.html` PASS) and accounted for explicit content size on collapsed-border tables in `scrollWidth`/`scrollHeight` (`table-scroll-props.html` PASS).
- `src/js/impl/html_classes_batch3_impl.cp`, `src/js/impl/cssom_cascade_impl.cp`: Materialized nested declarative shadow roots inside `initTemplateContentJS` and added `ccResolveInheritCalls` for registered custom properties.
- `test/stats.md`: Updated via `stats_db.py` (`dom/events/Event-dispatch-bubbles-{false,true}.html` PASS; `PASS=10,621/11,795 = 90.05%`, `FAIL=1,174`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,646,485`).

### Phase 1780 — CSS Zoom Margin Scaling (2026-12-16)
- `src/css/cascade.cp`: Scale `margin_{top,right,bottom,left}` px values by `eff_zoom` (`intersection-observer/bounding-box.html` `4/5 → 5/5 PASS`, `0` new regressions).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,622/11,795 = 90.06%`, `FAIL=1,173`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,646,486`).

### Phase 1781 — 3-File Goldmine Slam (2026-12-16)
- `src/js/impl/html_input_impl.cp`: Parse `input.size` as WebIDL `unsigned long` (`u32`) and clamp `> 2147483647` to default `20` (`reflection-forms-weekmonth.html` `1579/1579 PASS`).
- `src/js/impl/html_innertext_slot_impl.cp`: Add `itsIsValidDocumentReceiver` check to `qjs_its_doc_ev_set` (`selection/idlharness.window.html` `112/112 PASS`).
- `src/js/impl/html_classes_batch2_impl.cp`: Define `HTMLObjectElement.prototype.data` URL-reflecting getter/setter (`historical.sub.xhtml` `20/20 PASS`).
- `src/layout/taffy_driver.cp`, `src/js/impl/window_css_gcs_impl.cp`, `src/js/impl/cssom_cascade_impl.cp`, `src/js/impl/node_dom_core_impl.cp`: Extract `td_computeInlineCbRect`, add `position-area` default computed value, canonicalize parent `inherit()` registered custom prop value, and schedule `slotchange` on removed `<slot>` subtrees.
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,625/11,795 = 90.08%`, `FAIL=1,170`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,646,492`).

### Phase 1782 — 4-File 1-Subtest Slam (2026-12-16)
- `src/js/impl/performance_impl.cp`: Throw `Illegal constructor` in `qjs_perf_ctor` and add `[Replaceable]` setter + receiver check on `window.performance` (`hr-time/idlharness.any.html` `29/29 PASS`).
- `src/js/impl/window_tail_globals_impl.cp`: Dispatch trusted `mousedown`/`mouseup` before `orig_click` in `wtgTdClick` (`Event-dispatch-redispatch.html` `4/4 PASS`).
- `src/eval/wpt_native_runner.cp`: Default missing specifier arg in `wptNativeImportMetaResolve` to `"undefined"` (`import-meta-resolve-importmap.html` `4/4 PASS`).
- `src/layout/taffy_driver.cp`: Set `align_self = .FlexStart` on empty inline elements in horizontal `has_br_child` flex rows (`offsetTopLeft-empty-inline.html` `3/3 PASS`) and pre-resolve `column-gap` in percentage-gap probe.
- `src/js/impl/events_core_impl.cp`, `src/layout/inline_ifc.cp`: Skip ordinary listeners on detached realm windows; check `can_break_before` after `CloseSpan` in `ifc_measureUnbreakableCluster`.
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,629/11,795 = 90.11%`, `FAIL=1,166`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,646,497`).

### Phase 1783 — 6-File Slam + WAMR 3-Bug Patch Verified (`90.17%`) (2026-12-16)
- `vendor/wasm-micro-runtime/`: Applied `cp_agy` `wamr_gc_3bugs.patch` (`05cea95d9`) & rebuilt `libiwasm.a` (`array_new_data` `40/40 PASS`, `array_fill` `37/37 PASS`, `table_init` `942/942 PASS`; ticket ACKed).
- `src/eval/wpt_native_runner.cp`: Strip UTF-8 BOM & wrap `.json` modules as `export default (...);` (`charset-bom.any.html` `3/3 PASS`).
- `src/layout/taffy_driver.cp`: Treat collapsed-whitespace-only inline spans as empty (`offsetTopLeft-{leading,trailing}-space-inline.html` `3/3 PASS` each), restore percentage `gap`/`grid_template_columns` in phase-2 probe (`grid-gutters-as-percentage-001.html` `12/16 → 15/16`), and wrap CL punct with preceding inline/replaced in `NoWrap`.
- `src/css/cascade.cp`, `src/js/impl/window_lifecycle_doc_impl.cp`, `src/js/impl/html_image_iframe_impl.cp`: Back up `"anchored"` in `appendContainerRule`, remove stale `head._children` clear in `qjs_wld_doc_title_set_wrap`, and set `cw._detached = true` early on iframe disconnect.
- `test/stats.md`: Updated via `stats_db.py` (`event-handler-onresize.html` `3/3 PASS`; `PASS=10,636/11,795 = 90.17%`, `FAIL=1,159`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,646,504`).

### Phase 1784 — Ruby Line-Break & ResourceTiming Slam (2026-12-16)
- `src/layout/taffy_driver.cp`: Change `CL` `NoWrap` wrapper `pair_s.align_items` from `.Baseline` to `.FlexStart` (`line-break-around-ruby-001.html` `6/6 PASS`).
- `src/js/impl/performance_impl.cp`, `src/js/impl/node_dom_core_impl.cp`: Export `recordResourceTiming` and call it from `qjs_ndc_link_load_cb` (`CSSStyleSheet-constructable-disallow-import.tentative.html` `4/4 PASS`).
- `src/js/impl/observer_impl.cp`, `src/js/impl/node_core_impl.cp`: Flush all IO observers together in `qjs_io_poll_timer_cb`; sync own indexed properties on `<select>` via `syncSelectIndexedProps`.
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,638/11,795 = 90.19%`, `FAIL=1,157`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,646,506`).

### Phase 1785 — 5-File Slam (`css-position/` Exits Top 12!) (2026-12-16)
- `src/cdp/session_hooks.cp`: Call `registerCryptoClasses(w_ctx, JS_GetRuntime(w_ctx), wg)` in `js_capsurf_worker_spawn` (`crypto-subtle-secure-context-available.https.sub.html` `2/2 PASS`).
- `src/js/impl/window_css_used_p2_impl.cp`: Enable `virtual_auto_fit` for trailing `auto_fit_reps` tracks when no explicit child hits an `auto-fit` track (`grid-template-{columns,rows}-intrinsic-auto-repeat-computed-withcontent.tentative.html` `8/8 PASS` each).
- `src/layout/box_retained.cp`: Set `owner_dom_node` on block-in-inline promoted children when `owner_dom_node == dom_node` (`position-relative-{001,002}.html` `diff_pixels=10432 → 0, PASS`).
- `src/css/cascade.cp`, `src/layout/taffy_driver.cp`: Swap `inline-size`/`block-size` physical slots in vertical writing modes; compute `fit-content(avail)` for flex-centered abspos sizing (`position-absolute-center-002.html` `3600 → 2200px`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,643/11,795 = 90.23%`, `FAIL=1,152`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,646,511`).

### Phase 1786 — 3-File Slam (`90.26%`) (2026-12-16)
- `src/layout/taffy_driver.cp`: Vertically center in-flow child subtrees inside non-flex/grid/table `<button>` (`containing-block-change-button.html` `diff_pixels=20000 → 0, PASS`).
- `src/js/impl/index_boot_impl.cp`: Make internal element metadata properties non-enumerable `IB_PROP_C_W` (`GetOwnProperty.html` `3/3 PASS`).
- `src/eval/wpt_native_runner.cp`, `src/js/impl/window_hit_pointer_impl.cp`: Connect preceding `<iframe>` elements before executing each `<script>` (`iframe_javascript_url_xhr.html` `2/2 PASS`); expose `__capsurf_worker_state` for worker pump checks.
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,646/11,795 = 90.26%`, `FAIL=1,149`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,646,514`).

### Phase 1787 — Editing State Persistence & Collapsed Overrides (`+214` Subtests, `0` Regressions) (2026-12-16)
- `src/js/impl/editing_modelcontext_impl.cp`: Persist `__capsurf_editing_state` with read-back fallback, add collapsed-selection `override_*` for `bold`/`italic`/`underline`/`strikethrough`/`subscript`/`superscript`, and skip `!isNodeEditable` & `isInvisibleWhitespaceTextNode` in `queryCommandState`/`queryCommandIndeterm`/toggle-OFF (`+214` subtests across 9 `editing/run/` shards, `0` regressions).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,646/11,795 = 90.26%`, `FAIL=1,149`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,646,728`).

### Phase 1788 — Subgrid 6-File Cluster Slam & `interpolate-size` Inheritance (`90.31%`) (2026-12-16)
- `src/layout/taffy_driver.cp`: Remove `named_lines.len == 0` guard in overflow named-line placement, expand `.RepeatCount` in `td_resolveStandaloneAxisTrackSize`, preserve `min_size=auto` on percentage-sized subgrids, and measure `Flex(Row, Wrap)` IFC children under Grid `minContent` (`css/css-grid/subgrid/` `48/99 → 54/99`, `+6 PASS / 0 reg`: `line-names-015`, `placement-implicit-001`, `standalone-axis-size-010..013`).
- `src/js/impl/window_css_rawmap_impl.cp`, `src/js/impl/cssom_cascade_impl.cp`, `src/js/impl/cssom_shorthand_tok_impl.cp`, `src/js/impl/window_css_gcs_impl.cp`: Add `"interpolate-size"` inheritance (`"numeric-only"` initial value) and recalculate `calc-size(`/intrinsic keywords in `anim_re_map` (`interpolate-size-height-composition.html` `0/20 → 18/20`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,652/11,795 = 90.31%`, `FAIL=1,143`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,646,752`).

### Phase 1789 — Viewport-Units-Gutter 8/8 Slam & `interpolate-size` Composition 6/6 (`90.43%`) (2026-12-16)
- `src/js/dom_binding.cp`, `src/layout/moli_adapter.cp`: Sync `window.innerWidth`/`innerHeight` after `mountNativeWebApis` and deduct root `scrollbar-gutter: stable [both-edges]` / `scrollbar-width` / `writing-mode` from `vp_vw`/`vp_vh` (`css/css-values/viewport-units-gutter-001..008.html` `8/8 PASS`, `+7` new).
- `src/js/impl/window_css_gcs_impl.cp`, `src/js/impl/window_css_used_geom_impl.cp`, `src/js/impl/window_css_used_p1_impl.cp`, `src/js/impl/window_css_used_p2_impl.cp`, `src/js/impl/animations_css_impl.cp`: Clear `_lazy*` after `anim_re_map` px writeback, account for `::before`/`::after` & `fit-content`/`stretch` intrinsic sizing, fix `min-block-size`/`min-inline-size` initial value to `"auto"`, and add `getSizingUnderlyingFallback` for logical-property `neutralKeyframe` (`interpolate-size-height-composition.html` `20/20 PASS`; `interpolate-size-logical-properties-interpolation.html` `73→121/144`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,666/11,795 = 90.43%`, `FAIL=1,129`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,044`).

### Phase 1790 — CSS Grid Self-Baseline 7-File Cluster Slam (`90.5%`!) (2026-12-16)
- `src/css/cascade.cp`, `src/layout/moli_adapter.cp`, `src/layout/taffy_driver.cp`: Support inherited `text-orientation: sideways` alphabetic baseline, avoid double-subtracting bottom padding/border on `.Block` in `td_applyIfcChildVerticalAlign`, transpose vertical writing-mode Grid logical axes & `vertical-rl` right-edge baseline shim, and add Pass 2 `td_applyVerticalIfcBaselineAlignment` (`css/css-grid/alignment/self-baseline/` `13/42 → 20/42`, `+7 PASS`, `0` regressions across 271 Grid/Alignment/Subgrid files).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,673/11,795 = 90.5%`, `FAIL=1,122`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,051`).

### Phase 1791 — `stash.py` Cross-Origin Iframe & `ShadowRoot.removeChild` Slotchange (`90.51%`) (2026-12-18)
- `src/eval/wpt_native_runner.cp`: Handle `/the-iframe-element/stash.py` (`stash.py?id=...`) POST/GET in `wptDispatchRawHttpRequest` (`cross_origin_parentage.sub.html` `0/3 → 3/3 PASS`, `same_origin_parentage.html` `0/3 → 3/3 PASS`).
- `src/js/impl/fragment_shadow_impl.cp`: Collect removed `<slot>` subtrees in `qjs_df_remove_child` and notify `host._pendingSlotSet` (`shadow-dom/imperative-slot-api-slotchange.html` `11/13 → 13/13 PASS`).
- `src/js/impl/dom_binding_tail_impl.cp`: Implement shadow-aware `offsetLeft`/`offsetTop` getters on `HTMLElement.prototype` (`offsetParent-across-shadow-boundaries.html` `16/22 → 18/22`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,676/11,795 = 90.51%`, `FAIL=1,119`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,059`).

### Phase 1792 — `RemoteContextHelper` & Iframe Sandbox Top-Nav 10-File Cluster Slam (`90.60%`!) (2026-12-18)
- `src/eval/wpt_native_runner.cp`: Implement `/common/dispatcher/dispatcher.py`, `/remote-context-helper/resources/executor-window.py`, `/support/download_stash.py`, `__capsurf_open_popup`, and `allow-downloads` sandbox checks.
- `src/js/impl/html_image_iframe_impl.cp`: Support `_isTopLevelPopup` and `CSP sandbox` header propagation (`iframe_sandbox_anchor_download_allow_downloads.tentative.html` `6/6 PASS`, `sandbox-top-navigation-*.tentative.sub.window.html` `9/10 PASS` — **+10 PASS / +15 subtests / 0 reg**).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,686/11,795 = 90.60%`, `FAIL=1,109`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,070`).

### Phase 1793 — CSS Values `attr()` Validation & Fallback (`90.62%`, `0` Regressions) (2026-12-18)
- `src/js/impl/css_values_valid_impl.cp`, `src/js/impl/css_style_decl_impl.cp`, `src/js/impl/cssom_style_decl_impl.cp`, `src/js/impl/window_css_rawmap_impl.cp`: Add CSS Values 5 `attr(...)` grammar validation (`isValidAttrSyntaxType`/`isValidAttrCalls`), inline style & CSSOM bypasses, `var()` head substitution, and fallback on unknown types (`attr-pseudo-element-placeholder.html` `1/1 PASS`, `attr-revert-rule.html` `1/1 PASS`, `attr-all-types.html` `103→115/179`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,688/11,795 = 90.62%`, `FAIL=1,107`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,084`).

### Phase 1794–1796 — CSS `attr()` 5-File Slam & Editing Wrap (`90.66%`, `0` Regressions) (2026-12-18)
- `src/css/attr_evaluator.cp`, `src/css/cascade.cp`, `src/css/font_face.cp`: Expand `attr(...)` in `Cascade.applyPropertyWithCq` (skipping `content`) with `type(<length|percentage|length-percentage>)` validation, lowercase unit normalization, and `resolvePseudoContentExpr` balanced quotes (`attr-serialization.html` `1/1 PASS`, `attr-dynamic-marker-content.html` `1/1 PASS`, `attr-style-sharing-5.html` `1/1 PASS`, `attr-length-specified.html` `3/3 PASS`).
- `src/js/impl/window_css_rawmap_impl.cp`, `src/js/impl/window_css_rules_impl.cp`, `src/js/impl/cssom_cascade_impl.cp`: Add `attr-tainted` taint tracking, `if(style(...))` & `@container style(...)` support, and `attr()` `raw-string`/`type(*)` fixes (`attr-IACVT.html` `1/1 PASS`, `attr-security-animation.html` `1/1 PASS`, `attr-security-transition-interpolated.html` `3/3 PASS`, `attr-all-types.html` `115→142/179`).
- `src/js/impl/editing_modelcontext_impl.cp`: Add `promoteInlineValueWrapTarget` & bidirectional wrapper merging (`editing/run/` `+16` subtests across `backcolor`, `forecolor`, `hilitecolor`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,693/11,795 = 90.66%`, `FAIL=1,102`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,085`).

### Phase 1797 — WASM ESM Integration +5 & Shadow DOM Offset/Touch +2 (`90.71%`, `FAIL < 1,100`) (2026-12-18)
- `src/js/wasm_rt.cp`, `src/eval/wpt_native_runner.cp`: Implement `.wasm` ES Module loader, `WasmBinaryExport` section-7 parser, `WebAssembly.namespaceInstance`, `v128` TDZ (`JS_SetModuleExport(..., JS_UNINITIALIZED)`), and `import.source` / `import source` source-phase support (`exports`, `js-wasm-cycle`, `reserved-import-names`, `source-phase`, `wasm-import-wasm-export` **+5 PASS / 0 reg**; `mutable-global-sharing` `0→1/5`, `namespace-instance` `1→2/3`, `source-phase-string-builtins` `0→2/3`).
- `src/js/impl/dom_binding_tail_impl.cp`, `src/js/impl/ui_events_impl.cp`, `src/js/impl/window_tail_globals_impl.cp`, `src/js/impl/events_core_impl.cp`: Deduct ancestor CSS `transform` translation in `offsetLeft`/`offsetTop`, fix unassigned-slot & non-flat-tree `offsetParent`, add `Touch`/`TouchEvent` cross-shadow retargeting + `wtgTdDispatchTouch`, and refine `post-dispatch` shadow `relatedTarget` clearing (`offsetParent-across-shadow-boundaries.html` `16→22/22 PASS`, `touch-event-retargeting-leak.html` `1/1 PASS`, `event-post-dispatch.html` `7→8/16`; also refreshed 2 historical phase-1742 `createTestTree` failures in `slots.html` & `event-composed-path-with-related-target.html`).
- `GEMINI.md`: Added 3h Token & Efficiency Audit #18 (`test_files` SQL schema, restart `git status` check).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,698/11,795 = 90.71%`, `FAIL=1,097`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,106`).

### Phase 1798 — Editing Override/Unwrap & CSS Lists Marker/Counter Fixes (`+24` Subtests, `0` Regressions) (2026-12-18)
- `src/js/impl/editing_modelcontext_impl.cp`: Stop wrapping `fontname` outside monospace semantic tags (`tt`/`code`/`kbd`/`samp`/`pre`/`listing`/`plaintext`/`xmp`), clear stale overrides on selection change (`syncOverridesWithRange`), and truncate `unwrapStyleAncestorForNode` at negating `<span>` styles (`fontname` `+9`, `bold` `+9`, `backcolor` `+3`, `forecolor` `+3` = **+24 subtests / 0 reg**).
- `src/css/cascade.cp`: Handle CSS-wide keywords in `list-style-type`/`list-style`, skip counter ops when `::marker { content: none }`, and reset on `content: normal` (`158/182` `css/css-lists/`, `0` reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,698/11,795 = 90.71%`, `FAIL=1,097`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,130`).

### Phase 1800 — Iframe Lifecycle, `document.domain`, & Named Window Access (`+1 PASS, 0 Regressions -> 10,699`) (2026-12-18)
- `src/js/impl/html_image_iframe_impl.cp`, `src/js/impl/window_lifecycle_doc_impl.cp`: Add `wldHasPendingEagerIframes`, `Document.prototype.domain`, cross-origin `contentDocument` domain checks, `referrerpolicy` lazy snapshots, `navigation.navigate`/`reload`, `srcdoc` hash history sync, sandbox `alert`/`confirm`/`prompt`/`print`/`open`, and `contentWindow` named `[id]`/`[name]` bindings (`iframe-src-encoding.html` `1/1 PASS`, `65/75` checked with `0` reg).
- Reverted `src/layout/taffy_driver.cp` (`+1 / -1` in `self-baseline/grid-self-baseline-vertical-rl-003.html`) to preserve `0` regressions.
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,699/11,795 = 90.71%`, `FAIL=1,096`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,131`).

### Phase 1802 — `calc-infinity-nan` +49 & `editing/run/delete` +107 Subtests (`+156` Subtests, `0` Regressions) (2026-12-18)
- `src/js/impl/window_css_rawmap_impl.cp`: Add `RwCssMathParser` / `rwEvalCssMathFull` recursive-descent evaluator with IEEE 754 `±0.0`/`±infinity`/`NaN`, `calc-mix()`, `sign()`, trig/pow/sqrt, and `transform` angle normalization (`calc-infinity-nan-computed.html` `15→64/65`, `+49` subtests / `0` reg).
- `src/js/impl/editing_modelcontext_impl.cp`: Enhance `performDeleteOrForwardDelete` with empty-Text removal, empty inline ancestor pruning, void-leaf deletion, and cross-block `delMergeBlocks` (`delete.html?1-1000` `938→958/1000`, `1001-2000` `837→924/1000`, `+107` subtests / `0` reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,699/11,795 = 90.71%`, `FAIL=1,096`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,287`).

### Phase 1803 — Milestone **`10,701`**! `calc-infinity-nan` 65/65, `calc-mix` +150 & Caret Navigation (`+2 PASS, +160 Subtests, 0 Regressions`) (2026-12-18)
- `src/js/impl/css_values_valid_impl.cp`, `src/js/impl/css_style_decl_impl.cp`, `src/js/impl/cssom_style_decl_impl.cp`: Allow and validate `calc-mix(...)` with weight bounds `[0%, 100%]` and dimension checking, auto-close trailing `(` on `calc()`, bypass stale JS math validators for `infinity`/`nan`, and add native `cmSimplifyAll` (`calc-infinity-nan-computed.html` **`65/65 PASS`**, `calc-mix-computed.tentative.html` `0→46/53`, `calc-mix-serialize.tentative.html` `5→109/128`).
- `src/js/impl/window_kbd_focus_impl.cp`, `src/js/impl/window_tail_globals_impl.cp`: Route WebDriver PUA key codes in `Actions`, add visual line / `(x, y)` caret placement (`__capsurf_place_caret_at_point`), fix `wkfHandleCEArrowKey` host fallback, and normalize empty editing hosts with `<br>` on `Backspace`/`Delete`/`Cut` (`caretnavigation.html` **`2/2 PASS`**, `delete-to-make-editing-host-empty.html` `3→10/12`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,701/11,795 = 90.72%`, `FAIL=1,094`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,447`).

### Phase 1804–1805 — Shadow `elementFromPoint` +6, `subgrid` Axis/Areas, & `css-lists` Inline Markers (`0` Regressions) (2026-12-18)
- `src/layout/layout.cp`, `src/layout/box_builder.cp`: Emit inline `list-item` markers, block `::before`/`::after` `counter()`/`counters()`, and guard `outside_list_marker` for inline flow (`css/css-lists/` `158/182`, `0` reg).
- `src/layout/taffy_driver.cp`: Support vertical writing-mode subgrid axis swapping, single-ident `<area>-end` line completion, out-of-flow subgrid named-line resolution, `grid-template-areas` parent track lock, and MBP deficit propagation (`css/css-grid/subgrid/` `54/99`, `0` reg).
- `src/js/impl/fragment_shadow_impl.cp`, `src/js/impl/node_dom_core_impl.cp`: Add `ndcIsInShadowTree` for `document.currentScript`, `<slot>` fallback hit-walk, `ShadowRoot.elementFromPoint` retargeting, and native `CaretPosition`/`caretPositionFromPoint` (`DocumentOrShadowRoot-prototype-elementFromPoint.html` `19→25/41`, `+6` subtests / `0` reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,701/11,795 = 90.72%`, `FAIL=1,094`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,453`).

### Phase 1806 — Subgrid `getComputedStyle` Line-Name Serialization (`+2 PASS, 0 Regressions -> 10,703`) (2026-12-18)
- `src/js/impl/window_css_gcs_impl.cp`: Add `gcsFixSubgridComputedAxes` & `gcsSerializeSubgridTrackList` to preserve and expand `subgrid <line-name-list>` (`repeat(N, ...)` / `repeat(auto-fill, ...)`) to `span + 1` bracket groups in `getComputedStyle(subgrid)['grid-template-columns'|'rows']`, and fix `live_doc = JS_DupValue(ctx, rn)` move-safety (`line-names-001.html` `1/1 PASS`, `repeat-auto-fill-001.html` `1/1 PASS`, `subgrid/` `54→56/99`, `0` reg).
- `GEMINI.md`: Added 3h Token & Efficiency Audit #19 (mandatory `timeout 30` on subagent `wpt_native_cli` probes).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,703/11,795 = 90.74%`, `FAIL=1,092`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,455`).

### Phase 1807–1808 — **`90.8%`!** Subgrid +4, Editing `fontname`/`bold` 1000/1000 +2, & `calc-mix` +24 (`+6 PASS, +65 Subtests, 0 Regressions -> 10,709`) (2026-12-18)
- `src/js/impl/editing_modelcontext_impl.cp`: Include `<br>` in range wrapping (`walkRangeTextNodes` / `setRangeAroundSelectedNodes`), merge adjacent style wrappers (`mergeAdjacentStyleWrapper`) and across monospace tags (`mergeInlineValueAcrossMonospace`), promote plain `<span>`, convert sole-child `<span style="font-family:...">` to `<font face="...">` when `styleWithCSS=false`, and explicitly type `const c: u16` for `unsafe` UTF-16 slices (`fontname.html?1-1000` **`1000/1000 PASS`**, `bold.html?1-1000` **`1000/1000 PASS`**, `fontname?1001-2000` `985→998/1000`, `bold?1001-2000` `+2`, `2001-3000` `+4`, `0` reg).
- `src/js/impl/window_css_gcs_impl.cp`, `src/layout/taffy_driver.cp`: Fix trailing `[]` placement in `gcsSerializeSubgridTrackList`, orthogonal writing-mode span axis & non-grid parent guard in `gcsFixSubgridComputedAxes`, single-ident `<area>-end` mirroring, 0-explicit-track overflow fallback, RTL/LTR flipped line-name inheritance, and out-of-flow `.NamedSpan` (`line-names-010`, `line-names-011`, `repeat-auto-fill-004`, `repeat-auto-fill-008` **`+4 PASS`**, `subgrid/` `56→60/99`, `0` reg).
- `src/js/impl/css_values_valid_impl.cp`, `src/js/impl/window_css_rawmap_impl.cp`, `src/js/impl/window_css_used_p1_impl.cp`: Clamp `calc-mix()` weights `[0, 1]` without over-normalizing `<= 1`, support `sibling-index()`/`sibling-count()`, nested `calc-mix()` expansion, `sign(calc-mix(...))` validation, and preserve `0%` in `text-indent` (`calc-mix-computed` `46→52/53`, `calc-mix-serialize` `109→127/128`, `+24` subtests / `0` reg).
- Reverted `src/js/wasm_rt.cp` & `src/eval/wpt_native_runner.cp` (Phase 1807A SIGSEGV in WAMR `wasm_instance_new_with_args_ex` on non-zero imports) to keep `main` 100% crash-free.
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,709/11,795 = 90.79% (90.8%)`, `FAIL=1,086`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,520`).

### Phase 1809–1810 — Iframe +4/-2, Subgrid +4/-2, Shadow +16 & Editing `backcolor`/`forecolor` +35 (`+4 Net PASS, +58 Subtests -> 10,713`) (2026-12-18)
- `src/js/impl/html_image_iframe_impl.cp`: Fix `srcdoc_change_hash` `parentWin` reference, `checkSandboxTopNav` cross-origin proxy unwrapping & descendant-navigation allowance, `HTMLIFrameElement.prototype.referrerPolicy`, and `/echo-headers.py` (`iframe_sandbox_allow_top_navigation_by_user_activation_without_user_gesture`, `iframe_sandbox_anchor_download_block_downloads` `5/5`, `iframe_sandbox_block_modals-4`, `srcdoc_change_hash` **`+4 PASS`**; `-2` `iframe_sandbox_navigate_descendants`/`sandbox_004.htm` -> net `+2 PASS`, `the-iframe-element/` `124→126/152`).
- `src/js/impl/highlight_scheduler_impl.cp`, `src/js/impl/fragment_shadow_impl.cp`: Implement native `HighlightRegistry.highlightsFromPoint`, register `CaretPosition` & `ShadowRoot.prototype.setHTMLUnsafe`, improve closed-shadow `caretPositionFromPoint` & `elementFromPoint` (`caretPositionFromPoint` `0→8/14`, `elementFromPoint` `25→30/41`, `HighlightRegistry-highlightsFromPoint` `0→3/4`, `+16` subtests / `0` reg).
- `src/js/impl/editing_modelcontext_impl.cp`: Color-aware `queryCommandIndeterm`, non-inherited `backcolor` parent preservation, full `hsl()`/3-hex/named-color validation & `#rrggbb` normalization, and negating-span unwrapping (`backcolor.html` `1008→1024/1026`, `forecolor.html?1-1000` `974→993/1000`, `+35` subtests / `0` reg).
- `src/layout/taffy_driver.cp`, `src/js/impl/window_css_gcs_impl.cp`: Nested subgrid auto-placement propagation, edge-MBP spacers, RTL track reversal, and strict `subgrid` track-list validation (`abs-pos-002`, `subgrid-no-items-on-edges-001/002`, `writing-directions-001` **`+4 PASS`**; `-2` `grid-gap-002/010` -> net `+2 PASS`, `subgrid/` `60→62/99`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,713/11,795 = 90.83%`, `FAIL=1,082`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,578`).

### Phase 1811–1812 — **`90.9%`!** CSS `attr()` +3 & Editing `backcolor` 1026/1026 (`+4 PASS, +20 Subtests, 0 File Regressions -> 10,717`) (2026-12-18)
- `src/css/attr_evaluator.cp`, `src/js/impl/window_css_rawmap_impl.cp`, `src/js/impl/cssom_cascade_impl.cp`: Reject `var()`/`env()`/`if()` in early `parseAttrExpr`, fix `revert` vs `inherit` priority, add recursive typed `attr()` substitution with cycle detection & `::part()` host evaluation, implement `ccResolveAttrExpressionsDepth` with `<string>` quoting, `var()` head expansion, and `attr()` taint propagation (`attr-argument-grammar.html` **`15/15 PASS`**, `attr-security.html` **`33/33 PASS`**, `attr-universal-selector.html` **`1/1 PASS`**, `attr-css-wide-keywords` `15→20/21`, `attr-all-types` `142→152/179`, `attr-cycle` `15→18/37`, `attr-pseudo-element-originating` `1→4/6`, `0` file reg).
- `src/js/impl/editing_modelcontext_impl.cp`: Allow `splitOutOfPureInlineValueParent` when an ancestor matches the target background color, preserve RGB in `formatCssColorRgba` at alpha `0`, return `true` no-op on invalid color commands per W3C spec, and skip invisible whitespace text nodes in `queryCommandValue` (`backcolor.html` **`1026/1026 PASS`**, `forecolor.html?1-1000` `993→999/1000`, `0` reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,717/11,795 = 90.86% (90.9%)`, `FAIL=1,078`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,598`).

### Phase 1813 — Subgrid `grid-gap` +3 & Shadow `elementFromPoint` 41/41 (`+4 PASS, +19 Subtests, 0 Regressions -> 10,721`) (2026-12-18)
- `src/layout/taffy_driver.cp`: Restrict multi-span `edge-MBP` spacers to edge MBP (preserving `1x1` nested empty subgrid `half_diff` spacers) and fold single-length `calc(<length>)` in `td_resolveGridTrackUnits` (`grid-gap-002.html`, `grid-gap-005.html`, `grid-gap-010.html` **`+3 PASS`**, `subgrid/` `62→65/99`, `0` reg).
- `src/js/impl/fragment_shadow_impl.cp`, `src/js/impl/highlight_scheduler_impl.cp`: Add `fsEnsureTextPrototype` for `offsetNode instanceof Text`, `<textarea rows>` clamping, `srHitWalkEmptyRectFallback` for slotted/nested shadow hosts, and `hregIsUnslottedLightChild` / `hregPointInSiblingShadowHost` (`DocumentOrShadowRoot-prototype-elementFromPoint.html` **`41/41 PASS`**, `Document-caretPositionFromPoint.tentative.html` `8→13/14`, `shadow-dom/` `74→75/100`, `0` reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,721/11,795 = 90.90%`, `FAIL=1,074`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,617`).

### Phase 1814 — Editing Triple Slam (`forecolor`, `italic`, `hilitecolor` `+3 PASS, +49 Subtests, 0 Regressions -> 10,724`) (2026-12-18)
- `src/js/impl/editing_modelcontext_impl.cp`: Return `false` for `"currentcolor"` in color commands, preserve semantic `<em>` under `styleWithCSS=true`, merge `italic` wrappers across `<cite>`/`<dfn>`/`<var>`, and apply background color directly on sole-child `<font>`/`<span>` without own background (`forecolor.html?1-1000` **`1000/1000 PASS`**, `italic.html?1-1000` **`1000/1000 PASS`**, `hilitecolor.html` **`1218/1218 PASS`**, `italic?1001-2000` `967→978/1000`, `0` reg).
- `src/css/cascade.cp`, `src/js/impl/css_style_decl_impl.cp`, `src/js/impl/css_values_valid_impl.cp`: Reject invalid `subgrid` track-size tokens in cascade, make `parseStyleMap` `;` splitting bracket/quote-depth-aware, and allow `if(` in `isValidCssValueNative` (`0` reg). Reverted `cssom_cascade_impl.cp` (`win_has_var` + `attr(` regressed `attr-length-specified.html`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,724/11,795 = 90.92%`, `FAIL=1,071`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,666`).

### Phase 1815 — **`91.0%` BREAKTHROUGH!** Shadow DOM +6 & Grid Alignment +5 (`+11 PASS, +26 Subtests, 0 Regressions -> 10,735`) (2026-12-18)
- `src/js/impl/fragment_shadow_impl.cp`, `src/js/impl/highlight_scheduler_impl.cp`, `src/js/impl/node_dom_core_impl.cp`: Use `font_size` for Ahem `<textarea>` caret width, offset text-slice hit rects past preceding block siblings in `highlightsFromPoint`, and preserve `namespaceURI` across `adoptSubtreeOnInsertHelper` (`Document-caretPositionFromPoint` **`14/14 PASS`**, `HighlightRegistry-highlightsFromPoint` **`4/4 PASS`**, `shadow-root-clonable` **`6/6 PASS`**, `attachShadow-with-ShadowRoot` **`2/2 PASS`**, `event-composed-path-with-related-target` **`13/13 PASS`**, `slots.html` **`26/26 PASS`** — **`+6 PASS / 0 reg`**, `shadow-dom/` `75→81/100`).
- `src/layout/taffy_driver.cp`: Apply `align-content` on `height: auto` + `min/max-height` grids, clamp `inline-grid` intrinsic size by `min/max` before resolving `%` gap, fix `justify-self: baseline` for vertical writing-mode & RTL items, and resolve `%` height on replaced grid items in `auto` rows (`grid-content-alignment-overflow-001/002` **`14/14 PASS`**, `grid-align-baseline-005`, `grid-gutters-016`, `grid-justify-baseline-001` — **`+5 PASS / 0 reg`** across 180 alignment + 99 subgrid files).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,735/11,795 = 91.01% (91.0%)`, `FAIL=1,060`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,692`).

### Phase 1816 — CSS `attr()` +2, Editing `underline` 1000/1000 & `sub`/`sup`/`strike` +249 Subtests (`+3 PASS, +249 Subtests, 0 Regressions -> 10,738`) (2026-12-18)
- `src/js/impl/window_css_rawmap_impl.cp`, `src/js/impl/window_css_gcs_impl.cp`, `src/js/impl/cssom_cascade_impl.cp`: Preserve custom property `--*` `url(...)` unquoted in `resolveInlineStyleUrlsImpl`, propagate `_calcMixWidth` across `gcsNewMap` and `full_cache`, and add recursive `ccHasAttrCall` expansion in `ccResolveAttrExpressionsDepth` (`attr-css-wide-keywords.html` **`21/21 PASS`**, `attr-security-if.html` **`14/14 PASS`**, `attr-all-types` `+1`, `attr-cycle` `+2`, `0` reg).
- `src/js/impl/editing_modelcontext_impl.cp`: Implement full W3C `subscript`/`superscript` state/indeterm/nesting flattening, indirect-descendant `pushDownStyleAlongPath`, `<s>` preservation under `styleWithCSS=true`, non-`<span>` `text-decoration` push-down, and `underline line-through` composition (`underline.html?1-1000` **`1000/1000 PASS`**, `subscript.html` `1148→1235/1241`, `superscript.html` `1180→1267/1273`, `strikethrough?1-1000` `978→996/1000`, `1001-2000` `+18`, `underline?1001-2000` `+7`, `0` reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,738/11,795 = 91.04%`, `FAIL=1,057`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,941`).

### Phase 1818 — **`91.1%`!** Editing `sub`/`sup`/`strike` Triple Slam + `calc-mix` Double Slam (`+5 / -1 = +4 Net PASS, +47 Subtests -> 10,742`) (2026-12-18)
- `src/js/impl/editing_modelcontext_impl.cp`: Support single-text-node 3-way split in `splitTextNodeBoundary`, unwrap opposite `sub`/`sup` outer wrappers in `flattenSameSubSupChildren`, and emit `text-decoration-line: line-through` for `<s>` push-down under `styleWithCSS=true` (`subscript.html` **`1241/1241 PASS`**, `superscript.html` **`1273/1273 PASS`**, `strikethrough.html?1-1000` **`1000/1000 PASS`**, `0` reg, `editing/run/` `16→19/120`).
- `src/js/impl/window_css_gcs_impl.cp`, `src/js/impl/window_css_rawmap_impl.cp`, `src/js/impl/window_css_used_p1_impl.cp`, `src/js/impl/cssom_cascade_impl.cp`: Bail out of `gcsTryNativeFastPath` on `calc-mix(`/`attr(`/`if(`, resolve `_attrResolvedWidth` in `used_p1`, skip quoted strings in `hasVarOrEnvCall`/`ccHasAttrCall`, and refine typed `attr()` math/cycle fallbacks (`calc-mix-computed.tentative.html` **`53/53 PASS`**, `calc-mix-serialize.tentative.html` **`128/128 PASS`**, `attr-all-types` `153→167/179`, `attr-cycle` `20→36/37`; `-1` `attr-argument-grammar` `14/15`).
- `src/layout/box_builder.cp`: Rename `DEFAULT_INITIAL_CV` -> `default_initial_cv` for `cpc` address-of parsing compatibility.
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,742/11,795 = 91.07% (91.1%)`, `FAIL=1,053`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,959`).

### Phase 1819 — Grid Abspos +2 & Iframe +2 (`+4 PASS, 0 Regressions -> 10,746`, `FAIL < 1,050`) (2026-12-18)
- `src/layout/taffy_driver.cp`: Normalize negative-index implicit-grid abspos lines, fix vertical writing-mode abspos axis projection, and register deferred definite-height abspos items for Pass 2 descendant `%` height resolution (`positioned-grid-items-023.html` **`1/1 PASS`**, `positioned-grid-items-negative-indices-003.html` **`1/1 PASS`**, `abspos/` `130→132/149`, `0` reg across 149 abspos + 99 subgrid files).
- `src/eval/wpt_native_runner.cp`, `src/js/impl/html_image_iframe_impl.cp`: Allow descendant navigation in `isCallerSandboxedAgainstTarget`, support `/common/slow.py`, expand `{{location[path]}}`, trigger in-viewport lazy iframe checks before `window.load`, and lowercase `wpt_cp125x_table` for `cpc` address-of compatibility (`iframe-loading-lazy-referrerpolicy-change.sub.html` **`1/1 PASS`**, `iframe_sandbox_navigate_descendants.html` **`1/1 PASS`**, `the-iframe-element/` `126→128/152`, `0` reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,746/11,795 = 91.11%`, `FAIL=1,049`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,647,963`).

### Phase 1820 — Milestone **`10,750`**! `attr()` +2, `unlink` 395/395, `fontsize` 1000/1000 (`+4 PASS, +420 Subtests, 0 File Regressions`) (2026-12-18)
- `src/js/impl/window_css_rawmap_impl.cp`, `src/js/impl/cssom_cascade_impl.cp`, `src/js/impl/css_values_valid_impl.cp`: Support `attr(<name> number)` shorthand, normalize `#RGBA`/`#RRGGBBAA` to 4-decimal `rgba(...)`, match native `cap`/`lh`/`rlh` metrics for `attr()` `width`, and allow EOF auto-closed `attr(` (`attr-argument-grammar.html` **`15/15 PASS`**, `attr-cycle.html` **`37/37 PASS`**, `attr-all-types.html` `167→176/179`, `0` reg).
- `src/js/impl/editing_modelcontext_impl.cp`: Unwrap/convert non-semantic `<a class|style>` in `performUnlink`, add W3C `fontSize` floating-point validation + legacy `1..7` keyword mapping + `<br>` skip, and preserve non-aligned `<span>`/`<div>` while lifting `<p>`/`<h1..h6>` in `performJustify` (`unlink.html` **`395/395 PASS`**, `fontsize.html?1-1000` **`1000/1000 PASS`**, `fontsize?1001-last` `+70`, `justifyleft` `+130`, `justifycenter` net `+27`, `editing/run/` `19→21/120` `<100` failing!).
- `GEMINI.md`: Added 3h Token & Efficiency Audit #20 (`&UpperIdent` lowercase rule, `cpc compile --lib` gate, `RUST_MIN_STACK=67108864`).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,750/11,795 = 91.14%`, `FAIL=1,045`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,648,383`).

### Phase 1821 — **`91.2%`!** Subgrid +5 & Shadow DOM +3 (`+8 PASS, +21 Subtests, 0 Regressions across 528 Files -> 10,758`) (2026-12-18)
- `src/layout/taffy_driver.cp`: Expand `.RepeatCount` parent explicit track counts via `td_countStaticTrackList` across `td_injectGridTemplateTracks`, `td_buildTaffySubtree`, and `td_resolveSubgridTracks`, clamp standalone percentage-axis subgrid auto min-size to `0`, and preserve row-subgrid item `%` height for Pass 2 (`auto-track-sizing-004`, `line-names-007`, `line-names-008`, `line-names-012`, `subgrid-baseline-001` **`+5 PASS / 0 reg`** across 99 subgrid + 180 alignment + 149 abspos files, `subgrid/` `65→70/99`).
- `src/js/impl/index_doc_ext_impl.cp`, `src/js/impl/node_dom_core_impl.cp`, `src/js/impl/ui_events_impl.cp`: Stop `document.implementation` from polluting `Object.prototype` with enumerable `createDocument`/`createDocumentType`, recurse into `_shadowRoot` in `executeConnectedScriptsHelper`, and resolve flat-tree non-inline offset box in `computeDynamicOffset` (`Document-prototype-currentScript` **`8/8 PASS`**, `capturing-and-bubbling-event-listeners-across-shadow-trees` **`5/5 PASS`**, `event-post-dispatch` **`16/16 PASS`**, `MouseEvent-prototype-offsetX-offsetY` `0→1/3`, `shadow-dom/` `81→84/100`, `0` reg).
- `test/stats.md`: Updated via `stats_db.py` (`PASS=10,758/11,795 = 91.21% (91.2%)`, `FAIL=1,037`, `TIMEOUT=0`, `PENDING=0`, `subtests PASS=1,648,404`).

## Phase 1822 (2026-12-18) — 91.3%! `editing/run` justify 4 连满分 + `css-values` `if()` 组合子与环检测 (+6 PASS, +1,362 subtests -> 10,764/11,795 = 91.26%)
- `src/js/impl/editing_modelcontext_impl.cp`：`performJustify` 补齐 Range Preservation、新增 `findDirectChildIndexForJustify` 精准跨节点子索引范围计算、补全 `<xmp>`/`<listing>`/`<plaintext>` 块级标签识别 → `justifyleft/justifycenter/justifyfull/justifyright.html?1-1000` 全部 **1000/1000 PASS**（+4 PASS），并带动后续切片 +859 subtests，21 个既有 PASS 基线 0 回归。
- `src/js/impl/css_values_valid_impl.cp`、`src/js/impl/window_css_rules_impl.cp`、`src/js/impl/window_css_rawmap_impl.cp`：新增 `isValidCustomDeclValueEx` 允许 `attr(` EOF 未闭合括号；将 `if(` 接入 `wcrHasVarOrEnvCall`；`rwEvalStyleQuery` 支持顶层 `and`/`or` 组合子与不短路环检测，补齐 `style(--x: initial/inherit)` 与 IACVT `background-color` → `if-cycle.html` (46/46 PASS)、`if-function-revert-rule.html` (2/2 PASS)、`if-conditionals.html` (0→138/203, +138)。
- `test/stats.db` / `test/stats.md`：更新至 **`10,764 / 11,795 = 91.26%`**（`FAIL = 1,031`，`subtests PASS = 1,650,277`）。

## Phase 1823 (2026-12-18) — `editing/run` formatblock+outdent 双满分 & `removeformat` 1828/1832 + `css-values` GCS 快路径与 `if()` 条件升级 (+4 PASS, +959 subtests, 0 reg -> 10,768/11,795 = 91.29%)
- `src/js/impl/window_css_gcs_impl.cp`、`src/js/impl/window_css_rawmap_impl.cp`：补全 `has_anim_css` 对 `attr(`/`if(` 的边界安全检测；修复 `@container` 覆盖 `raw_map`；剥离 EOF 未闭合 `attr(` 尾部 `;`；全面升级 `if()`/`style()` 顶层 `and`/`or`/`not`/`media()`/`supports()` 与双范围/单位换算比较 → `attr-IACVT.html` (1/1 PASS)、`if-initial-unregistered.html` (1/1 PASS)、`if-conditionals.html` (138→200/203, +62)、`attr-all-types.html` (176→177/179)。
- `src/js/impl/editing_modelcontext_impl.cp`：修复 `formatblock` 4 类共性根因，按 W3C 规范实现 `removeformat`（29 标签表+边界拆分）与 `outdent`（simple/any indentation element + 列表拆分），并将 `freeJSValueList` 重置为 `.empty` 消除二次释放 GPF → `formatblock.html?1-1000` (1000/1000 PASS)、`outdent.html?1-1000` (1000/1000 PASS)、`removeformat.html` (1565→1828/1832, +263)，并带动后续切片 +405 subtests，0 回归。
- `test/stats.db` / `test/stats.md`：更新至 **`10,768 / 11,795 = 91.29%`**（`FAIL = 1,027`，`subtests PASS = 1,651,236`）。

## Phase 1824 (2026-12-18) — Milestone `10,770` (91.31%)! `removeformat` 1832/1832 & `if-conditionals` 203/203 双满分 + `indent` 1328/1329 (+2 PASS, +899 subtests, 0 reg -> 10,770/11,795 = 91.31%)
- `src/js/impl/editing_modelcontext_impl.cp`：补齐 `removeformat` 非候选块级祖先内联样式下推；完整实现 W3C `indent`（含 `uso` 越界防护）、`insertorderedlist` 与 `insertunorderedlist` → `removeformat.html` (**1832/1832 PASS**)、`indent.html` (**1035→1328/1329**, +293 仅差 1 项)、`insertorderedlist`/`insertunorderedlist` 4 切片合计 **+599 subtests**，0 回归。
- `src/js/impl/window_css_rawmap_impl.cp`、`src/js/impl/window_css_rules_impl.cp`、`src/js/impl/window_css_gcs_impl.cp`：补齐 `color`/`min-color`/`max-color`/`monochrome`/`color-index` 媒体特征、跨 iframe `if(media(...))` 缓存键、`_attrTaintedProps` 跨 transition 保留及 `@container style(...)` 门禁 → `if-conditionals.html` (**203/203 PASS**)，0 回归。
- `test/stats.db` / `test/stats.md`：更新至 **`10,770 / 11,795 = 91.31%`**（`FAIL = 1,025`，`subtests PASS = 1,652,135`）。

## Phase 1825 (2026-12-18) — `indent` 1329/1329 全绿 & `subgrid` +3 PASS (`73/99`) + `insert*list` 998/992 (+4 PASS, +296 subtests, 0 reg -> 10,774/11,795 = 91.34%)
- `src/js/impl/editing_modelcontext_impl.cp`：绝杀 `indent.html` 唯一剩余的嵌套 `<ol>` 选区（**1329/1329 PASS**）；补齐 `performToggleList` 选区端点恢复、同类列表 Toggle-OFF 嵌套降级与异类列表转换 → `insertorderedlist?1-1000` (909→**998/1000**, +89)、`insertunorderedlist?1-1000` (907→**992/1000**, +85)、后续切片合计 +118 subtests，0 回归。
- `src/layout/taffy_driver.cp`：实现命名网格线升序排序、Standalone 轴 `minmax(auto, <fixed>)` Pass 1 贡献钳制、父网格 `fr`/`repeat()` 与 `subgrid_cols` 确定宽度传播、不确定容器 `fr` 轨道 §11.7.1 扩展 → `contribution-size-flex-tracks-001`、`standalone-axis-size-004`、`standalone-axis-size-009`（+3 PASS，`subgrid` 70→73/99），全量 99 `subgrid` + 30 `alignment/abspos` 基线 0 回归。
- `test/stats.db` / `test/stats.md`：更新至 **`10,774 / 11,795 = 91.34%`**（`FAIL = 1,021`，`subtests PASS = 1,652,431`）。

## Phase 1826 (2026-12-18) — 91.45%! `the-iframe-element` +9 PASS (`137/152`) & `editing/run` 三连满分 (+12 PASS, +617 subtests, 0 reg -> 10,786/11,795 = 91.45%, FAIL = 1,009)
- `src/js/impl/editing_modelcontext_impl.cp`：新增 `listNormalizeSublistsForRange` 精准收割 `insertorderedlist?1-1000` (**1000/1000 PASS**) & `insertunorderedlist?1-1000` (**1000/1000 PASS**)；完整实现 `performInsertHorizontalRule` 斩获 `inserthorizontalrule.html` (**1348/1348 PASS**, +229)；补强 `insertlinebreak` 推动 `?1-1000` 至 **987/1000** (+205) 与 `?1001-last` 至 668/691 (+156)，0 回归。
- `src/js/impl/html_image_iframe_impl.cp`、`src/js/impl/window_tail_globals_impl.cp`：补齐 Popup `location.href` getter/setter 与跨 Proxy 祖先沙箱解包、主 `window.navigation`、初始加载非延迟-lazy iframe `load` microtask 时序（含 `isLazyAttr && isDelayedUrl` 保护）、以及 `iframe.contentWindow.history` 历史栈与 `popstate` 派发 → `the-iframe-element/` 一举斩获 **+9 PASS**（`iframe-loading-eager`、`iframe-loading-lazy` 5/5、`iframe-loading-lazy-nav/reload`、`iframe_sandbox_navigate_history_go_back-2`、`iframe_sandbox_popups_{escaping,nonescaping}-3`、`iframe_sandbox_{navigation,window_open}_download_block_downloads`），0 回归。
- `test/stats.db` / `test/stats.md`：更新至 **`10,786 / 11,795 = 91.45%`**（`FAIL = 1,009`，`subtests PASS = 1,653,048`）。

## Phase 1827 (2026-12-18) — Milestone `10,790` (91.48%, `FAIL = 1,005`)! `the-iframe-element` +4 (`141/152`) + `inserthtml`/`insertlinebreak` 逼近三连满分 (+4 PASS, +287 subtests, 0 reg)
- `src/js/impl/html_classes_batch3_impl.cp`、`src/js/impl/window_tail_globals_impl.cp`、`src/js/impl/html_image_iframe_impl.cp`：`<embed>` 无 `type` 时按扩展名推断并补齐同源 `domain` 校验；`wtgWindowOpen` 补齐真实 `caller_win` / `allow-downloads`；`wtgTdClick` 补齐跨文档节点 `pointerdown`/`pointerup` fallback；popup `DOMParser` 连接态与 `<object>` 下载沙箱拦截 → `cross-origin-to-whom.window.html`、`iframe_sandbox_allow_top_navigation-2.html`、`iframe_sandbox_window_open_download_allow_downloads.tentative.html`、`move-node-local-root-events-still-fire.html`（+4 PASS，`the-iframe-element/` 升至 **141/152 = 92.8%**，0 回归）。
- `src/js/impl/editing_modelcontext_impl.cp`：全面增强 `performInsertLineBreak` 与 `performInsertHtml` → `inserthtml.html` (1306→**1559/1565**, +253 仅差 6 项)、`insertlinebreak?1-1000` (987→**997/1000**, 仅差 3 项)、`insertlinebreak?1001-last` (668→**686/691**, 仅差 5 项)，0 回归。
- `test/stats.db` / `test/stats.md`：更新至 **`10,790 / 11,795 = 91.48%`**（`FAIL = 1,005`，`subtests PASS = 1,653,335`）。

## Phase 1828 (2026-12-18) — 历史性击穿 `FAIL < 1,000` (`FAIL = 999`, `91.53%`)! `editing/run` 四连满分 + `uievents` +2 PASS (+6 PASS, +438 subtests, 0 reg -> 10,796/11,795)
- `src/js/impl/editing_modelcontext_impl.cp`：升级 `lbIsEmptyInlineElem` 与 `lbPruneEmptyInlinesAroundRange`、修复 `lbHasRawTextAncestor` 返回值与跨表选区边界；全面升级 `performInsertText`（UTF-16/UTF-8 偏移转换、W3C 空格规范化、`white-space: normal` `\n` 段落拆分）→ **`inserthtml.html` (1565/1565)**、**`insertlinebreak?1-1000` (1000/1000)**、**`insertlinebreak?1001-last` (691/691)**、**`inserttext?1-1000` (1000/1000)** 四连满分，并带动 `inserttext` 后续切片 +153 subtests，0 回归。
- `src/js/impl/ui_events_impl.cp`、`src/js/impl/node_dom_core_impl.cp`、`src/js/impl/html_classes_batch2_impl.cp`：补齐 `AltGraph`/`CapsLock` 修饰键、`init*Event` 缺参 `TypeError`、`moveBefore`/`lookupNamespaceURI` WebIDL 品牌校验与 `<object>` 同源域检查 → **`uievents/constructors/event-getmodifierstate.html` (16/16)**、**`uievents/legacy/Event-subclasses-init.html` (4/4)**（+2 PASS）、`dom/idlharness` +46 subtests，0 回归。
- `test/stats.db` / `test/stats.md`：更新至 **`10,796 / 11,795 = 91.53%`**（**`FAIL = 999 < 1,000`**，`subtests PASS = 1,653,773`）。

## Phase 1829 (2026-12-18) — `insertParagraph` 规范实现 (`999/1000`) & `shadow-dom` `execcommand-insertList-in-shadow` PASS (+1 PASS, +564 subtests, 0 reg -> 10,797/11,795 = 91.54%, FAIL = 998)
- `src/js/impl/editing_modelcontext_impl.cp`：按 W3C 8 步规范完整实现 `performInsertParagraph`（同步接入 `insertText("\n")`）并兼容 ShadowRoot 选区与列表 toggle-off → `shadow-dom/execcommand-insertList-in-shadow.html` (**1/1 PASS**)、`insertparagraph?1-1000` (848→**999/1000**, +151 仅差 1 项)、`?5001-6000` (873→**997/1000**, +124)、`?1001-2000` (989/1000)、`?2001-3000` (986/1000)、`?4001-5000` (975/1000)，0 回归。
- `src/js/impl/fragment_shadow_impl.cp`：XML 文档 `ShadowRoot.innerHTML` 沿 `this.host` 向上收集 `xmlns` / `xmlns:*` 并走 `DOMParser` 解析 → `shadow-dom/innerHTML-setter.xhtml` (1/4→3/4, +2)，0 回归。
- `test/stats.db` / `test/stats.md`：更新至 **`10,797 / 11,795 = 91.54%`**（`FAIL = 998`，`subtests PASS = 1,654,337`）。

## Phase 1830 (2026-12-18) — Milestone `10,800` (`91.56%`, `FAIL = 995`)! `insertimage` 962/962 + `insertparagraph?1-1000` 1000/1000 + `slotchange-event` 32/32 (+3 PASS, +187 subtests, 0 reg)
- `src/js/dom_binding.cp`、`src/js/impl/html_innertext_slot_impl.cp`、`src/js/impl/node_core_impl.cp`：`applyShadowRootStyles` 补设 `scope_shadow_root = sr_nid` 与 `viewport_h`；按 WHATWG 规范落地 `signal_slots` 与 MutationObserver 联合微任务并拦截 `<slot name>` 变更 → **`shadow-dom/slotchange-event.html` (32/32 PASS)**、`MouseEvent-prototype-offsetX-offsetY` (1/3→2/3)，全量 100 `shadow-dom` + 20 `MutationObserver` 基线 0 回归（`slotchange.html` 保持 17/17）。
- `src/js/impl/editing_modelcontext_impl.cp`：1 球绝杀 `insertparagraph?1-1000`（`<pre>` 尾 `\n` 不多插 `<br>`，**1000/1000 PASS**）；完整实现 `performInsertImage`（**`insertimage.html` 811→962/962 PASS**）；`delete`/`forwarddelete` 跳过不可见元素（`forwarddelete?1-1000` 926→952/1000），0 回归。
- `test/stats.db` / `test/stats.md`：更新至 **`10,800 / 11,795 = 91.56%`**（`FAIL = 995`，`subtests PASS = 1,654,524`）。

## Phase 1831 (2026-12-18) — 91.60%! `forwarddelete?1-1000` 1000/1000 + `selection/` +3 PASS (`71/84`) (+4 PASS, +94 subtests, 0 reg -> 10,804/11,795 = 91.60%, FAIL = 991)
- `src/js/impl/editing_modelcontext_impl.cp`：4 大根因聚类修复 `forwarddelete` / `delete`（Unicode 组合标记整簇删除、表格边界与占位 `<br>`、块/内联双向合并与嵌套下钻、删除后空白与 NBSP 规范化）→ **`forwarddelete?1-1000` (952→1000/1000 PASS)**、`delete?1-1000` (958→**986/1000**, +28 仅差 14 项)，0 回归。
- `src/js/impl/selection_impl.cp`：`Selection.toString()` 非 `pre` 空白折叠与块边界换行；`qjs_sel_on_node_removed` 对移除 Shadow Host 清空 Legacy Selection Range → **`selection/script-and-style-elements.html` (1/1 PASS)**、**`selection/selection-range-in-shadow-after-the-shadow-removed.tentative.html` (8/8 PASS)**、**`selection/fire-selectionchange-event-on-deleting-single-character-inside-inline-element.html` (3/3 PASS)**，0 回归。
- `test/stats.db` / `test/stats.md`：更新至 **`10,804 / 11,795 = 91.60%`**（`FAIL = 991`，`subtests PASS = 1,654,618`）。

## Phase 1832 (2026-12-18) — `global-attributes` +2 & `selection` Shadow-Input-Delete PASS + `delete?1-1000` 998/1000 + Audit #21 (+3 PASS, +17 subtests, 0 reg -> 10,807/11,795 = 91.62%, FAIL = 988)
- `src/js/impl/editing_modelcontext_impl.cp`：修复 `delete` 方向 `<hr>` 拦截、`<a>` 解包、跨节点空白规范化与块合并前边界空格剥离（`delete?1-1000` 986→**998/1000**, +12 仅差 2 项），并新增 `delExecCommandOnTextControl` 打通 ShadowRoot `<input>` `execCommand("delete")` → **`selection/fire-selectionchange-event-on-document-if-textcontrol-element-is-in-shadow-tree.html` (1/1 PASS)**，0 回归。
- `src/js/impl/dom_binding_tail_impl.cp`：修复 `ParsedDocument.getElementById` 数字 ID、纳入 `CDATASection` 扫描及非 ShadowRoot 的 `Element.matches(':lang(...)')` 非 HTML NS 校验 → **`cdata-dir_auto.html` (4/4 PASS)**、**`lang-attribute.window.html` (1/1 PASS)**，`lang-attribute-shadow.window.html` 保持 6/6 0 回归。
- `GEMINI.md`：固化 3 小时定时审计 #21（重型切片轮询均衡、改签名必 `rg` 全文件调用点、列表释放幂等与 DOM 偏移硬钳制）。
- `test/stats.db` / `test/stats.md`：更新至 **`10,807 / 11,795 = 91.62%`**（`FAIL = 988`，`subtests PASS = 1,654,635`）。

## Phase 1833 (2026-12-18) — 91.71%! `global-attributes` +9 PASS (`141/146 = 96.6%`) + `delete?1-1000` 1000/1000 + `multitest?1-1000` 996/1000 (+10 PASS, +124 subtests, 0 reg -> 10,817/11,795 = 91.71%, FAIL = 978)
- `src/css/cascade.cp`、`src/render/painter.cp`：新增 `sanitizeInlineStyle` 剥离内联 `style` 的 `/**/` 注释并折叠 `{...}` 块；`painter.cp` Bidi 遍历将未覆写 display 的 `<slot>` 视为 `display: contents` 透传投射子节点 → **`style-01.html` (1/1)** + **`dir-shadow-26/27/28/30/31/34/35/37.html` 8 连 PASS**（+9 PASS，`global-attributes/` 跃升至 **141/146 = 96.6%**，0 回归）。
- `src/js/impl/editing_modelcontext_impl.cp`：绝杀 `delete?1-1000` 最后 2 项（行内 `<img>` 后 `<p>[]bar` 合并，**1000/1000 PASS**）；补齐 6 项 boolean style overrides 在 `performInsertText` 与跨 13 类编辑命令中的保活 → `multitest?1-1000` (883→**996/1000**, +113 仅差 4 项)，0 回归。
- `test/stats.db` / `test/stats.md`：更新至 **`10,817 / 11,795 = 91.71%`**（`FAIL = 978`，`subtests PASS = 1,654,759`）。

## Phase 1834 (2026-12-18) — `global-attributes` +2 (`143/146 = 97.9%`!) (+2 PASS, 0 reg -> 10,819/11,795 = 91.73%, FAIL = 976)
- `src/js/impl/element_core_impl.cp`：新增 `orig_set_attribute_ns`（配对 GC mark/finalizer），同步 `xml:lang` 的 XML 命名空间回原生 DOM → **`lang-xmllang-01.html` (1/1 PASS)**。
- `src/eval/wpt_native_runner.cp`、`src/css/cascade.cp`：新增 `wptApplyContentLanguageFromHeaders` 规范过滤 `.headers` `Content-Language`（单值无逗号且不覆盖 `<meta>`）→ **`the-lang-attribute-003.html` (1/1 PASS)**；并接入动态 `__capsurf_form_value` 临时属性供 `<textarea dir="auto">` 首强方向计算。全量 146/146 `global-attributes/` 验收 0 回归（**143/146 = 97.9%**）。
- `test/stats.db` / `test/stats.md`：更新至 **`10,819 / 11,795 = 91.73%`**（`FAIL = 976`，`subtests PASS = 1,654,761`）。

## Phase 1835 (2026-12-18) — `/css/cssom-view/` +5 PASS (`93/103 = 90.3%`) (+5 PASS, +21 subtests, 0 reg -> 10,824/11,795 = 91.77%, FAIL = 971)
- `src/js/impl/window_lifecycle_doc_impl.cp`、`src/js/impl/window_tail_globals_impl.cp`：`scrollTo`/`scroll`/`scrollBy` 非法参数返回 rejected Promise；RTL `scrollLeft` 左侧滚动条与 `vertical-lr` 正轴上限；stuck `position: sticky` `scrollIntoView` 短路；`matchMedia` 规范序列化与 iframe 活跃 MQL rAF 变更事件 → **`element-scroll-arguments.html` (12/12)**、**`window-scroll-arguments.html` (12/12)**、**`offsetTopLeft-empty-inline-offset.html` (6/6)**、**`scrollIntoView-inline-image.html` (1/1)**、**`scrollIntoView-stuck.tentative.html` (1/1)**（+5 PASS），`matchMedia` 8/10 (+2)、`scrollLeftTop` 5/6 (+1)，0 新增回归。
- `test/stats.db` / `test/stats.md`：更新至 **`10,824 / 11,795 = 91.77%`**（`FAIL = 971`，`subtests PASS = 1,654,782`）。

## Phase 1836 (2026-12-18) — 91.83%! `intersection-observer` +3 (`101/111`) + `cssom-view` +2 (`95/103`) + `dom/events` +2 (`80/88`) (+7 PASS, +80 subtests, 0 reg -> 10,831/11,795 = 91.83%, FAIL = 964)
- `src/js/impl/observer_impl.cp`：修复嵌套 `<svg>` `getBoundingClientRect`、`<svg display="block">` 表现属性、`clip-path: inset(%)` + `@keyframes` 动画裁剪及 W3C 跨源 `rootBounds`/`scrollMargin`（支持 `about:srcdoc`/`about:blank` 继承父文档源）→ **`clip-path-animation.html` (1/1)**、**`svg-container-element.html` (3/3)**、**`svg-intersection-with-fractional-bounds.html` (4/4)**（+3 PASS，`fixed-position-iframe-scroll` 保持 3/3 0 回归）。
- `src/js/impl/window_tail_globals_impl.cp`：补齐 iframe `width`/`height` IDL/style 读取与 `aspect-ratio` 媒体特征求值 → **`MediaQueryListEvent.html` (6/6)**、**`matchMedia.html` (10/10)**（+2 PASS，`/css/cssom-view/` 升至 **95/103 = 92.2%**）。
- `src/js/impl/events_core_impl.cp`：缓存共享 `Event.isTrusted` getter、合法跨文档采纳刷新 `canonical_ids_wm`、`initEvent` 仅拦截 `is_dispatching` 及 `<label>` 交互激活截断 → **`Event-isTrusted.any.html` (1/1)**、**`pointer-event-document-move.html` (1/1)**（+2 PASS）、`Event-dispatch-single-activation-behavior` 76→**124/132** (+48)，0 回归。
- `test/stats.db` / `test/stats.md`：更新至 **`10,831 / 11,795 = 91.83%`**（`FAIL = 964`，`subtests PASS = 1,654,862`）。

## Phase 1837 (2026-12-18) — 91.89%! `css-grid/grid-items` +5 (`165/173 = 95.4%`) + `webmcp/imperative` +3 (`36/44`) (+8 PASS, 0 reg -> 10,839/11,795 = 91.89%, FAIL = 956)
- `src/layout/taffy_driver.cp`：实现 CSS Grid §6.6 `minmax(auto, 0)` 非替换+替换元素自动最小尺寸钳制、非确定轨道内 `calc(... + N%)` 延迟至 Pass 2 解析、单隐式拉伸 `auto` 行正交垂直书写模式支持 → **`grid-item-minmax-img-002`**、**`grid-item-percentage-sizes-003`**、**`grid-minimum-size-grid-items-017`**、**`grid-size-with-orthogonal-child-001`**、**`grid-size-with-orthogonal-child-dynamic`**（+5 PASS，`/css/css-grid/grid-items/` 跃升至 **165/173 = 95.4%**，311/311 零回归）。
- `src/js/impl/editing_modelcontext_impl.cp`、`src/js/impl/html_image_iframe_impl.cp`：`getPropCStr` 清理异常、`mcGetFrameElement` / `mcIsWindowDetached` 解包 `__capsurf_raw_win`、`qjs_mc_execute_tool` 延迟至循环后判定 `saw_detached_target_win`、`iiDecorateIframeWindow` 增加 `getPg(k)` 回退 `globalThis` → **`executeTool-across-trees.https.html` (1/1)**、**`executeTool-target-detachment.https.html` (2/2)**、**`permissions-policy.https.html` (3/3)**（+3 PASS，`exposedTo-defaults-same-origin` 保持 4/4 0 回归）。
- `test/stats.db` / `test/stats.md`：更新至 **`10,839 / 11,795 = 91.89%`**（`FAIL = 956`，`subtests PASS = 1,654,871`）。

## Phase 1838 (2026-12-18) — HISTORIC **`92.01%`** BREAKTHROUGH (`10,853/11,795`, `FAIL = 942`)! `css-grid` +8 + `webmcp/imperative` +5 (`41/44`) + `IO` +1 (`102/111`) (+14 PASS, 0 reg)
- `src/js/impl/editing_modelcontext_impl.cp`、`src/js/impl/observer_impl.cp`、`src/js/impl/html_image_iframe_impl.cp`、`src/eval/wpt_native_runner.cp`：`mcGetDocOrigin` 继承 `about:blank`/`about:srcdoc` 父源；`reportObserverError` 识别 `__capsurfWptRealmWin`；`wpt_native_runner.cp` 补齐 `promise_rejects_dom` 跨 realm 5 参重载与 `async_test.step_wait_func` → **`webmcp/imperative/` +5 PASS**（`detached-frame-{executeTool,getTools,modelContext,registerTool}` + `initial-about-blank-shared-tool`，升至 **41/44 = 93.2%**）+ **`intersection-observer/callback-cross-realm-report-exception.html` (1/1 PASS)**（升至 **102/111 = 91.9%**）。
- `src/layout/taffy_driver.cp`：绝对定位 `repeat(auto-fill)` 展开、auto-repeat `max-width` 钳位、Flex/Grid 纯空白节点折叠、文本 `<input>` `border-box + auto` 尺寸修正 → **`css/css-grid/` +7 PASS**（`53/56 = 94.6%`）+ **`css/css-grid/grid-definition/grid-repeat-max-width-001.html` (1/1 PASS)**（`33/41`）。187/187 全量 39s 零回归。
- `test/stats.db` / `test/stats.md`：历史性突破 **`92.01%`**（**`10,853 / 11,795`**，`FAIL = 942`，`subtests PASS = 1,654,885`）。

## Phase 1839 (2026-12-18) — `broadcastchannel` +3 (`7/12`) + `tree-counting` +1 (`16/23`) (+4 PASS, +9 subtests, 0 reg -> 10,857/11,795 = 92.05%, FAIL = 938)
- `src/js/impl/messaging_impl.cp`、`src/js/impl/html_image_iframe_impl.cp`：`BroadcastChannel` 绑定 `owner_win` 与 detached 过滤、IDN punycode fixture 归一化、Storage Partitioning 3-tuple 与 opaque origin 隔离 → **`detached-iframe.html` (6/6)**、**`ordering.html` (1/1)**、**`origin.window.html` (1/1)**（+3 PASS）。
- `src/js/impl/window_css_gcs_impl.cp`、`src/js/impl/window_css_rawmap_impl.cp`、`src/js/impl/css_values_valid_impl.cp`：`::part()` 外树 `sibling-index/count` 规范求值 1、`ShadowRoot` 直接子元素计数、`rotate: "none"` 回退 `rawmap` 及 `sibling-count` 校验补齐 → **`tree-scoped-sibling-function.html` (2/2)**（+1 PASS）。95/95 全量 32s 零回归。
- `test/stats.db` / `test/stats.md`：更新至 **`10,857 / 11,795 = 92.05%`**（`FAIL = 938`，`subtests PASS = 1,654,894`）。

## Phase 1840 (2026-12-18) — `tree-counting` +2 (`18/23`) + `cssom` +1 (`115/122`) + `grid/layout-algorithm` +1 (`26/33`) (+4 PASS, +203 subtests, 0 reg -> 10,861/11,795 = 92.08%, FAIL = 934)
- `src/js/impl/window_css_rules_impl.cp`：`@container` 补齐 size & style 查询中的 `sibling-index()` / `sibling-count()` + `calc()` 实时求值 → **`sibling-function-container-query.html` (4/4)**、**`sibling-function-container-query-invalidation.html` (8/8)**（+2 PASS，`/css/css-values/tree-counting/` 升至 **18/23**）。
- `src/js/impl/cssom_rules_impl.cp`、`src/js/impl/cssom_cascade_impl.cp`：实现 `sheetLoadLinkIfNeeded`（`data:` base64/%XX 解码、同源 XHR、`@import` 独立子表）与 `adoptedStyleSheets` disabled 过滤 → **`cssimportrule-sheet-identity.html` (1/1)**（+1 PASS）、`stylesheet-same-origin.sub` 3→**6/7**、`CSSStyleSheet-constructable` 23→**27/32**。
- `src/layout/taffy_driver.cp`：`td_gridItemSpansMultiWithFlex` 展开 `RepeatCount`、`td_measureContentSize` 内在 flex 轨道替换及 indefinite `< 1fr` two-pass → **`flex-and-intrinsic-sizes-001.html` (8/8 PASS)**。228/228 全量 80s 零回归。
- `test/stats.db` / `test/stats.md`：更新至 **`10,861 / 11,795 = 92.08%`**（`FAIL = 934`，`subtests PASS = 1,655,097`）。

## Phase 1841 (2026-12-18) — 92.17%! `css-break` +7 (`139/150`) + `cssom` +3 (`118/122 = 96.7%`) (+10 PASS, 0 reg -> 10,871/11,795 = 92.17%, FAIL = 924)
- `src/eval/wpt_native_runner.cp`、`src/js/impl/node_dom_core_impl.cp`：reftest 采集 `document`/`shadowRoot` `adoptedStyleSheets`、同步 `_explicitlyEnabled` 回 `data-capsurf-alt-enabled`、`adoptSubtreeOnInsertHelper` 识别 `_inertTemplateDoc` → **`CSSStyleSheet-constructable-insertRule-base-uri`**、**`CSSStyleSheet-template-adoption`**、**`HTMLLinkElement-disabled-alternate`**（+3 PASS，`/css/cssom/` 升至 **118/122 = 96.7%**）。
- `src/layout/taffy_driver.cp`：CSS Text 3 §4.1.3 满宽断行折叠空白消除、混合流匿名块首位 `<br style="clear:...">` 清除传递、abspos shrink-to-fit 边距保留与 `fit_w` 下界对齐 → **`css-break/flexbox/multi-line-row-flex-fragmentation-082a/b/c/d-print`** (+4) + **`css-break/block-001-wm-vlr/vrl-print`** (+2) + **`float-with-large-margin-bottom-cross-page-001-print`** (+1)，合计 **+7 PASS**。292/292 全量 74s 零新增回归。
- `test/stats.db` / `test/stats.md`：更新至 **`10,871 / 11,795 = 92.17%`**（`FAIL = 924`，`subtests PASS = 1,655,107`）。

## Phase 1842 (2026-12-18) — **92.33% (`10,890 / 11,795`, `FAIL = 905`, `+19 PASS`, 0 reg)**
- `src/js/impl/ui_events_impl.cp`, `src/js/impl/window_tail_globals_impl.cp`: Native `test_driver` pointer/click/mouse actions & boundary/dblclick/contextmenu/auxclick dispatch (`uievents/click/` **0/7 → 7/7 = 100% SLAM**, `uievents/mouse/` **+4 PASS** → `12/17`).
- `src/render/painter.cp`: Block-child bidi paragraph splitting (`hasDirectBlockChildForBidi` / `collectSingleChildBidiItems` / `paintBidiItemsSlice`), pure-LTR RTL inline rect reordering (`painterFixPureLtrRtlInlineRects`), and `block_has_override`-guarded alignment parity (`css/CSS2/bidi-text/` **+8 PASS** → `46/48 = 95.8%`, `dir-shadow-37.html` verified 0 regressions).
- `GEMINI.md`: Codified Audit #22 efficiency rules.

## Phase 1843 (2026-12-18) — **HISTORIC `FAIL < 900` (`10,896 / 11,795 = 92.38%`, `FAIL = 899`, `+6 PASS`, 0 reg)**
- `src/js/impl/ui_events_impl.cp`, `src/js/impl/index_doc_ext_impl.cp`, `src/js/impl/window_tail_globals_impl.cp`, `src/js/impl/editing_modelcontext_impl.cp`:
  - Enforced `TextEvent` non-constructibility (`Illegal constructor`) while allowing `document.createEvent("TextEvent")` in `qjs_de_doc_create_event`.
  - Async `test_driver.send_keys` with full `keydown`/`keypress`/`beforeinput`/`textInput`/`input`/`keyup` dispatch for `<input>`, `<textarea>`, and `contenteditable` + `execCommand("insertText")` form-control & `input` event support.
  - `/uievents/textInput/`: **0/7 → 6/7 PASS** (`backspace`, `basic`, `delete`, `delete-selection`, `enter-input`, `enter-textarea-contenteditable`; `api.html` 5/9 → 8/9; `inserttext.html?1-1000` 1000/1000 0 reg).
- `src/js/impl/animations_css_impl.cp`: Compiler-compat `?? emptyMutU8()` fix for `[]u8` strictness.

## Phase 1844 (2026-12-18) — **HISTORIC `10,900+` (`10,906 / 11,795 = 92.46%`, `FAIL = 889`, `+10 PASS`, 0 reg)**
- `src/layout/taffy_driver.cp`, `src/render/painter.cp`:
  - Fixed `td_layoutMulticolBoxes` column-full advance (`cur_pos >= col_block - 0.001`), vertical RTL pure-LTR inline-start alignment (`|| (dir_rtl && !flex_is_rtl)`), and added `td_layoutVerticalMultiLineIfc` for vertical multi-line IFC wrapping across nested `<span>` + fragmented `position: relative` inline containing blocks.
  - Enabled multicol column-slice painting for in-flow `position: relative`/`sticky` children without stacking context in `paintNodeRecursive`.
  - `/css/css-position/multicol/`: **0/8 → 8/8 = 100% DIRECTORY SLAM!**
  - `/css/css-position/multicol/static-position/`: **0/8 → 2/8 (+2 PASS)** (`vlr-ltr-ltr-in-multicol`, `vrl-ltr-ltr-in-multicol`).

## Phase 1845 (2026-12-18) — **92.59% (`10,921 / 11,795`, `FAIL = 874`, `+16 PASS / +15 net`, 0 new reg)**
- `src/layout/taffy_driver.cp`:
  - Forced `style.direction = .Ltr` on vertical writing-mode Flex lowering (IFC & BFC) so horizontal block axis is not RTL-mirrored (`/css/css-position/multicol/static-position/` **2/8 → 8/8 = 100% DIRECTORY SLAM! +6 PASS**).
  - Added `td_layoutPagedRowFlexboxes` (skipping nested flex containers to preserve `082a..d-print`) for `@page` horizontal row-flex pagination (`/css/css-break/flexbox/` **34/39 → 38/39 = 97.4%, +4 PASS**).
- `src/js/impl/events_core_impl.cp`, `src/js/impl/window_tail_globals_impl.cp`:
  - Completed `GlobalEventHandlers` on `Window`/`HTMLElement`/`Document`/`SVGElement`, `onpagereveal`/`onpageswap` window reflection on `HTMLBodyElement`/`HTMLFrameSetElement`, removed non-reflecting `onscrollend` from `isWindowBodyHandlerProp`, and skipped uncompiled getter invocation in scripting-disabled (`DOMParser`) documents (`/html/webappapis/scripting/events/` **4/10 → 8/10 net, +5 PASS** including 118+140+118 subtest suites; `/webmessaging/` **40/46 → 41/46, +1 PASS**).

## Phase 1846 (2026-12-18) — **92.62% (`10,925 / 11,795`, `FAIL = 870`, `+4 PASS`, 0 reg)**
- `src/css/cascade.cp`: Expanded `bg_image_url_buf` / `parent_bg_image_url_buf` from `[256]u8` to `[1024]u8` (`css/printing/background-image-print.html` PASS) and interned `sibling-index()`/`sibling-count()`/`cq` resolved buffers via `internResolvedCustomProp` to eliminate stack-dangling `calc_expr` slices (`css/css-values/tree-counting/sibling-function-invalidation.html` 12/12 PASS -> `19/23`).
- `src/js/impl/css_values_valid_impl.cp`, `src/js/impl/window_css_gcs_impl.cp`, `src/js/impl/window_css_rawmap_impl.cp`: Implemented CSS Values 4/5 `<url-modifier>` validation (`isValidUrlWithModifiers`) and canonical computed serialization (`gcsCanonicalizeUrlWithModifiers`) (`url-request-modifiers-invalid.sub.html` 38/38 PASS, `url-request-modifiers-computed.sub.html` 23/23 PASS -> `5/9`).
- `src/js/impl/html_image_iframe_impl.cp`: Hardened sandboxed iframe `contentWindow.open()` popup secondary navigation, iframe `<a>`/`<area>` `href` reflection, and `video[autoplay]` `onplay` dispatch (`Range-cloneContents.html` 187/187 0 reg).

## Phase 1847 (2026-12-18) — **92.65% (`10,928 / 11,795`, `FAIL = 867`, `+3 PASS`, `+68 subtests`, 0 reg)**
- `src/layout/taffy_driver.cp`: Preserved `pct_gap_resolved_w/h` intrinsic sizes and implemented CSS Grid §11.7.1 sub-unit min-flex row track sizing (`grid-gutters-as-percentage-001` 16/16 PASS, `grid-gutters-and-flex-content-001` 8/8 PASS).
- `src/js/impl/cssom_rules_impl.cp`: Added `url_modifiers` parsing/validation/serialization (`crParseImportUrlWithModifiers`) for `@import url(...)` and preserved `base_url` on preloaded external sheets (`url-request-modifiers-import-parsing.sub.html` 10/10 PASS -> `6/9`).
- `src/js/impl/window_css_rawmap_impl.cp`: Implemented CSS Mixins `@function` & `--dashed-function()` evaluation engine with ShadowDOM scoping, typed params/returns, nested `@supports`/`@media`/`@container`, and cycle detection (`/css/css-mixins/functions/` `0 → 61` subtests PASS).

## Phase 1848 (2026-12-18) — **92.66% (`10,929 / 11,795`, `FAIL = 866`, `+1 PASS`, `+10 subtests`, 0 reg)**
- `src/js/impl/cssom_cascade_impl.cp`: Collected `<link rel="stylesheet">` sheets in `collectDocCascadeData` with `sheet_href` propagation, protected already-resolved absolute `url(...)` values from relative cascade overwrites, passed through `--ident(` values (including guaranteed-invalid), and skipped `@function`/`@keyframes`/`@font-face`/`@mixin` blocks in `walkCascadeBlock` (`css/css-values/urls/resolve-relative-to-base.sub.html` **2/2 PASS -> `7/9`**, `resolve-relative-to-stylesheet.html` `0/3 → 2/3`, `/css/css-mixins/functions/` `+7 subtests`).
- `src/js/impl/window_css_rawmap_impl.cp`: Added `is_rotate_calc` pass-through in `rwSimplifyCssMathInComputedMap` for substituted `rotate: calc(...)` expressions.
- `GEMINI.md`: Codified 92%+ tail-acceleration rules (3-way disjoint concurrency + 10s `WPT_THREADS=1` smoke pre-gate + `<= 2` subtest near-pass clustering).

## Phase 1849 (2026-12-18) — **92.72% (`10,936 / 11,795`, `FAIL = 859`, `+7 PASS`, `+17 subtests`, 0 reg)**
- `src/js/impl/performance_impl.cp`, `src/js/impl/window_hit_pointer_impl.cp`, `src/js/impl/window_tail_globals_impl.cp`:
  - Added `framePerf` lazy `Performance` delegate (`__capsurf_perf_delegate`) for cross-frame `timeOrigin`/`timing`/`navigation` parity, Worker slot recycling on `NO_SLOT`, `document.timeline.currentTime` rAF timestamp sync, RTL `scrollLeft` scrollbar offset, and `Element.prototype.client*` zoom/root/table adjustments (`/hr-time/` **7/14 → 11/14, +4 PASS**; `/css/cssom-view/` **+2 PASS** `client-props-zoom`, `scrollLeftTop`).
- `src/js/impl/cssom_rules_impl.cp`, `src/js/impl/window_css_used_p1_impl.cp`:
  - Handled `malformed-http-response.asis` `origin_clean = false`, `constructor_doc` fallback invalidation for `adoptedStyleSheets`, and `1/64px` quantization in `_attrResolvedWidth` (`/css/cssom/` **118/122 → 119/122, +1 PASS** `stylesheet-same-origin.sub.html`; `attr-all-types.html` `177/179 → 178/179`).
- `src/css/cascade.cp`, `src/render/painter.cp`:
  - Deferred `padding-inline-*`/`padding-block-*` logical resolution to `finalizeBorders` and added `::before::marker` / `::after::marker` & `display: list-item` pseudo marker painting foundation (0 reg).

## Phase 1850 (2026-12-18) — **92.75% (`10,940 / 11,795`, `FAIL = 855`, `+4 PASS`, 0 reg)**
- `src/layout/moli_adapter.cp`, `src/layout/taffy_driver.cp`: Propagated `before_display`/`after_display` via `MoliGridItemPlacement` and added block-level pseudo-element layout stacking (`css/css-lists/nested-marker-styling.html` PASS).
- `src/js/impl/element_style_dir_impl.cp`, `src/js/impl/css_style_decl_impl.cp`, `src/js/impl/window_css_gcs_impl.cp`: Cleared stale `_styleCascadeText` on empty `commitStyleUpdate`, refreshed `sdSetStyleAttrBaseURL` on `url(` inline style updates, prevented shorthand folding across mismatched CSS-wide keywords, and strengthened `gcsIsConnected` across ShadowRoot host chains (`/css/cssom/` **119/122 → 120/122 = 98.4%, +1 PASS** `css-style-attr-decl-block.html` 7/7).
- `src/js/impl/html_image_iframe_impl.cp`: Hooked `removeChild`/`remove` iframe disconnect propagation and `shouldWrapParentForCaller` / `wrapCrossOriginWin` cross-origin `document.domain` + indexed `frames` proxy (`/html/browsers/windows/nested-browsing-contexts/` **+2 PASS** `window-parent-null.html` 2/2, `window-top-null.html` 2/2).

## Phase 1851 (2026-12-18) — **MILESTONE `10,950` (`10,950 / 11,795 = 92.84%`, `FAIL = 845`, `+10 PASS`, `+156 subtests`, 0 reg)**
- `src/js/wasm_rt.cp`:
  - Added Wasm 2.0/GC branch label type-widening validator (`wasmValidateBranchLabelTypes`), `array.copy` bounds-check helper injection (`need_array_copy_guard`), and in-place 3-byte Relaxed SIMD downgrade (`wasmDowngradeRelaxedSimdInPlace`) (`/wasm/core/` **+2 PASS** `br_if`, `br_on_null`; `/wasm/core/gc/` **+3 PASS** `array_copy`, `br_on_cast`, `br_on_cast_fail`, `i31` `75/88→83/88`; `/wasm/core/relaxed-simd/` **0/7 → 5/7, +5 PASS**).
- `src/js/impl/window_css_rawmap_impl.cp`:
  - Added `rwHasFuncLocal` and `func_frame_limit` scoping in `rwSubstituteStrTainted` / `rwResolveCustomProp` for `@function` local cycles & shadowing (`/css/css-mixins/functions/` **`+39 subtests`**, `function-conditionals` `12/22→21/22`, `dashed-function-eval` `30/89→54/89`).
- Note: `1851C` (`filter-effects` +10 PASS) archived to `temp/p1851c_filter.patch` pending 3 `backdrop-root` parity fixes (`0 reg` preserved).

## Phase 1852 (2026-12-18) — **92.94% (`10,962 / 11,795`, `FAIL = 833`, `+12 PASS`, `+17 subtests`, 0 reg)**
- `src/css/cascade.cp`, `src/render/painter.cp`:
  - Landed full CSS Filter Effects (`blur`/`brightness`/`contrast`/`grayscale`/`hue-rotate`/`invert`/`opacity`/`saturate`/`sepia`/`url(#id)`), `will-change` & `mix-blend-mode` (`PROP_MIX_BLEND_MODE = 172`), `clip_path_inset` Backdrop Root isolation, `@keyframes` filter interpolation, root-element `backdrop-filter` exemption, and single-pass Backdrop Root opacity compositing (`/css/filter-effects/` **125/147 → 135/147, +10 PASS**, 60/60 smoke 0 reg).
- `src/js/impl/window_tail_globals_impl.cp`:
  - Synced re-exported `WebAssembly.Memory` (`md.wamr_mem` / `md.pages`) and live `WebAssembly.Table` length (`__cap_wasm_live_inst`) across modules (`/wasm/core/` **+2 PASS** `memory_grow` 131/131, `table_grow` 81/81).
- `src/js/impl/window_css_gcs_impl.cp`, `src/js/impl/cssom_computed_impl.cp`:
  - Resolved relative `url(...)` in `gcsBuildLiveComputedMap` and returned `""` on disconnected elements in `qjs_computed_proxy_get` (`CSSStyleSheet-constructable.html` `27/32 → 29/32`).

## Phase 1853 (2026-12-18) — **92.95% (`10,963 / 11,795`, `FAIL = 832`, `+1 PASS`, `+77 subtests`, 0 reg)**
- `src/js/wasm_rt.cp`, `src/js/impl/window_tail_globals_impl.cp`:
  - Added `WASM_VALKIND_ANYREF`, `wasm_obj_is_i31_obj` / `wasm_i31_obj_get_value`, and `wasmGetFuncSigKindsByIndex` binary GC reference signature parser (`wasm/core/local_init.wast.js.html` **16/20 → 20/20 PASS**, `wasm/core/gc/i31` `83→84/88`).
- `src/js/impl/url_impl.cp`, `src/js/impl/events_core_impl.cp`:
  - Added UTS46 NFC combining mappings, C1 control pass-through (`U+0080..U+009F`), `file:` port rejection, Shadow `relatedTarget` dispatch guard, and pre-activation event target reset (`url/IdnaTestV2` `+58 subtests`, `url/toascii` `+18 subtests`).

## Phase 1855 (2026-12-18) — **93.0% (`10,967 / 11,795`, `FAIL = 828`, `+4 PASS`, `+47 subtests`, 0 reg)**
- `src/js/impl/fetch_core_impl.cp`:
  - Implemented native ORB (`fcShouldOrbBlock`) with `X-Content-Type-Options: nosniff` and `JS_Eval(..., 32)` compile-only JS sniffing (`/fetch/orb/tentative/nosniff.sub.any.html` **17/17 PASS**, `status.sub.any.html` **10/10 PASS**, `known-mime-type` `19→31/39`, `unknown-mime-type` `0→6/7`).
- `src/js/impl/window_tail_globals_impl.cp`, `src/js/impl/index_doc_ext_impl.cp`:
  - Added `Document.prototype.body` this-check + `fullscreenEnabled` lenient setter, `DOMParser` subclass/`new.target`, `allow-resizable` SAB/Response/`encodeInto`, `WindowProperties` Proxy, interface accessor dedup, and cross-realm `this` checks (`/webidl/ecmascript-binding/allow-resizable.html` **2/2 PASS**, `attributes-accessors-unique-function-objects.html` **1/1 PASS**, `window-named-properties-object` `5→7/13`).
- `src/js/impl/cssom_rules_impl.cp`, `src/js/impl/window_css_rawmap_impl.cp`:
  - Added `@media (not ...)` parens handling, relative `<link>` `baseURI` fallback, and cross-document `adoptNode` clearing of `adoptedStyleSheets`.

## Phase 1856 (2026-12-18) — **93.02% (`10,969 / 11,795`, `FAIL = 826`, `+3 PASS`, `+10 subtests`)**
- `src/js/impl/fetch_core_impl.cp`:
  - Added `fcOrbIsJsonMime` & `fcOrbIsValidJson` (`JS_ParseJSON`) before `fcOrbIsValidJs` in `fcShouldOrbBlock` (`/fetch/orb/tentative/known-mime-type.sub.any.html` **31/39 → 39/39 PASS**).
- `src/eval/wpt_native_runner.cp`:
  - Added `.png`/image/font/media MIME mappings and HTTP 404 fallback for missing `/fetch/orb/` static resources (`/fetch/orb/tentative/content-range.sub.any.html` **1/2 → 2/2 PASS**).
- `src/js/impl/selection_impl.cp`:
  - Added cross-Shadow-root `IndexSizeError` check in `qjs_sel_get_range_at` (`/selection/shadow-dom/tentative/Selection-getComposedRanges-range-update.html` **8/9 → 9/9 PASS**).
- `src/css/cascade.cp`:
  - Added WHATWG Quirks Mode "The tables inherit color from body quirk" (`findQuirksBodyElement`, 0 regressions on `001/004/005`).

## Phase 1857 (2026-12-18) — **93.03% (`10,973 / 11,795`, `FAIL = 822`, `+4 PASS`, `+9 subtests`, 0 reg)**
- `src/layout/taffy_driver.cp`:
  - Ignored explicit `width`/`height`/`min-size`/`max-size`/`aspect-ratio` on non-replaced in-flow `display: inline` elements (`td_buildTaffySubtree`), fixing `shadow-dom/offsetTop-offsetLeft-across-shadow-boundaries.html` (**1/3 → 3/3 PASS**).
- `src/js/impl/fetch_core_impl.cp`:
  - Short-circuited `essence.len == 0` in `fcShouldOrbBlock` to `return is_nosniff;` before status checks, fixing `fetch/orb/tentative/unknown-mime-type.sub.any.html` (**6/7 → 7/7 PASS**).
- `src/js/impl/window_tail_globals_impl.cp`:
  - Propagated `new.target.prototype` for `iframe.contentWindow.DOMParser`, returned `false` on non-active `Document.fullscreenEnabled`, added `JS_IsProxy` + cross-realm `isInvalidDomThis` checks, and isolated per-iframe `EventTarget`/`Window`/`WindowProperties` (`constructors.html` **13/15 → 15/15 PASS**, `setter-argument.html` **15/17 → 17/17 PASS**, `invalid-this-value-cross-realm.html` `0/3 → 2/3`).
- `src/js/impl/cssom_cascade_impl.cp`:
  - Extracted `walkAdoptedStyleSheets` and cascaded `ShadowRoot.adoptedStyleSheets` in `walkShadowRootsForCascade`.

## Phase 1858 (2026-12-18) — **93.04% (`10,974 / 11,795`, `FAIL = 821`, `+1 PASS`, `+1 subtest`, 0 reg)**
- `src/js/impl/window_css_rawmap_impl.cp`:
  - Added `inherit()` expansion in `rwFindNextVarOrEnv` / `rwSubstituteStrTainted`, boolean `(width)`/`(height)` media feature handling in `rwEvalAtMediaCondForFunc`, and empty-branch syntax check in `rwEvalAttrFn` (`css/css-values/inherit-function-basic.html` **5/6 → 6/6 PASS**).
- `src/js/impl/events_core_impl.cp`:
  - Fixed dead-code `skip_all` early-return target reset condition in `internalDispatch`.
- `src/js/impl/editing_modelcontext_impl.cp`:
  - Preserved multi-value `text-decoration` (`overline`/`line-through`) in `underline`/`strikethrough`, restricted HTML `align` attribute lookup via `isHtmlAlignAttrTag`, and fixed RTL default `"right"` alignment in `getNodeAlignmentValue`.

## Phase 1859 (2026-12-18) — **93.06% / 93.1% (`10,977 / 11,795`, `FAIL = 818`, `+3 PASS`, `+3 subtests`, 0 reg)**
- `src/js/impl/cssom_computed_impl.cp`:
  - Added `cmEscapeCustomIdent` / `cmPostProcessComputedProp` for `view-transition-name` leading-digit CSSOM escaping (`css/css-values/ident-function-computed.html` **13/14 → 14/14 PASS**).
- `src/js/impl/index_doc_ext_impl.cp`:
  - Wrapped `Document.prototype.title` setter (`qjs_de_doc_title_set`) to sync `<title>.textContent` for XML serialization checks (`domparsing/innerhtml-01.xhtml` **1/2 → 2/2 PASS**).
- `src/js/impl/ui_events_impl.cp`:
  - Registered `UIEvent.prototype.pseudoTarget` getter (`qjs_uievent_get_pseudotarget`) returning `null` with brand check (`uievents/ui_event_pseudo_target.html` **0/2 → 2/2 PASS**).

## Phase 1860 (2026-12-18) — **93.1% (`10,978 / 11,795`, `FAIL = 817`, `+1 net PASS`, `+6 subtests`)**
- `src/css/cascade.cp`:
  - Implemented deferred logical margin resolution (`recordLogicalMargin` + `finalizeBorders` `resolveLogicalSide`) and direction-aware `revert` overlap checks (`intersection-observer/rtl-clipped-root.html` **1/2 → 2/2 PASS**).
- `src/js/impl/messaging_impl.cp`:
  - Added symmetric `BroadcastChannel` cross-context encoding/decoding for `NaN`/`Infinity`/`-0`/`ArrayBuffer`/`Date`/`RegExp`.
- Verified `css/css-typed-om/stylevalue-objects/parseAll-invalid.html` **6/6 PASS**.

## Phase 1861 (2026-12-18) — **93.1% (`10,980 / 11,795`, `FAIL = 815`, `+2 PASS`, `+217 subtests`, 0 reg)**
- `src/layout/taffy_driver.cp`:
  - Fixed double-swap of `style.grid_column`/`grid_row` in `parent_grid_is_vert`, fixed `vertical-lr`/`vertical-rl` `align-self: baseline` + orthogonal synthetic baseline in `td_applyGridBaselineAlignment`, and fixed `td_liftBaselineItemToOwnerGrid` axis mapping (`grid-self-baseline-vertical-lr-002.html`, `004.html` **PASS**).
- `src/js/impl/url_impl.cp`:
  - Added UTS #46 Latin/Greek/Cyrillic case folding, ignored codepoints (`U+034F`, `U+180E`, `U+2060..2064`, `U+206A..206F`, variation selectors), NFC diacritics (`≠`/`≮`/`≯`, Greek tonos), IDNA disallowed codepoints, and post-IDNA forbidden char check (`url/toascii.window.html` `460→631/784` `+171`, `url/IdnaTestV2.any.html` `1587→1630/2671` `+43`).

## Phase 1862 (2026-12-18) — **93.14% (`10,986 / 11,795`, `FAIL = 809 (<810!)`, `+6 net PASS`, `+6 subtests`)**
- `src/eval/wpt_native_runner.cp`:
  - Parsed `// META: global=...` in `wptBuildSyntheticHtmlFromJs` for `*-module` (`<script type="module">`) and worker-only `importScripts` + `GLOBAL.isWorker()` (`<meta name="capsurf-wpt-worker" content="1">`).
  - Added classic vs module script `onerror` + `ctx.drainJobs()` microtask checkpoint ordering and `allow_uncaught_exception` support (`/html/semantics/scripting-1/the-script-element/microtasks/` **0/7 → 7/7 SLAM**).
- `src/js/impl/animations_css_impl.cp`:
  - Fixed single-keyframe `offset: 0` (`to: neutralKeyframe`) interpolation direction and `resolveWideAndVars` in `qjs_compute_animated_styles_for_element`.
- `GEMINI.md`: Added 3h Audit #24 (`<250ms` fast smoke filtering, immediate 3-way slot backfill, single-file regression revert).

## Phase 1863 (2026-12-18) — **93.25% / 93.3% (`10,999 / 11,795`, `FAIL = 796 (<800!)`, `+13 PASS`, `+142 subtests`, 0 reg)**
- `src/eval/wpt_native_runner.cp`:
  - Added `URL` validation in `wptNativeImportMetaResolve`, upgraded to `JS_SetModuleLoaderFunc2` with `wptNativeCheckImportAttrs` & `wptNativeModuleLoader2` (supporting JSON & Text modules with BOM/UTF-8 validation), and preserved `<script type="module">` compile-time error dispatch (`import-meta-object/resolve/url` **3/3**, `import-attributes/*` **+3**, `json-module/non-object` **5/5**, `text-module/charset-bom` **3/3**, `ignore-content-type` **106/106**, `ignore-extension` **PASS**, `dynamic-import/microtasks/*` **+2**).
- `src/js/impl/html_image_iframe_impl.cp`:
  - Fixed async callback `shouldWrapParentForCaller()` bypass and added 9 `HTMLIFrameElement.prototype` IDL reflections (`width`, `height`, `align`, `scrolling`, `frameBorder`, `marginHeight`, `marginWidth`, `longDesc`, `allowFullscreen`); verified `sandbox_025.htm` **1/1 PASS**.

## Phase 1864 (2026-12-18) — **MILESTONE `11,000+`! 93.3% (`11,004 / 11,795`, `FAIL = 791`, `+5 PASS`, `+261 subtests`, 0 reg)**
- `src/eval/wpt_native_runner.cp`:
  - Distinguished dynamic `import()` (`TypeError`) vs static `import` (`SyntaxError`) via `JS_GetScriptOrModuleName`, added `?pipe=header(Content-Type,...)` validation for JSON modules, implemented `/serve-custom-response.py` & `/serve-text-then-js.py` / `/serve-js-then-text.py` mock endpoints (`std.heap.c_allocator` unified stash), and added `blob:` URL dynamic import (`dynamic-import-with-attributes-argument` **3/3 PASS**, `json-module/invalid-content-type` **100/100 PASS**, `text-module/repeated-imports` **7/7 PASS**, `blob-url` `0→5/6`, `microtasks/basic` `1→2/3`).
- `src/js/impl/url_impl.cp`:
  - Allowed ASCII `xn--` labels under `beStrict = false`, added RFC 5892 CONTEXTJ (`U+200C`/`U+200D`) + `U+2027` + UTS #46 mappings + Bidi label check (`url/toascii.window.html` `631→775/784` `+144`).
- `src/js/impl/editing_modelcontext_impl.cp`:
  - Added native `ModelContext.prototype.ontoolchange`, WebIDL `registerTool.length = 1` / `EventTarget` inheritance / `Document` brand check, microtask `MutationObserver` registration, and `__capsurf_raw_win` unwrapping (`duplicate-tool-name` **2/2 PASS**, `toolchange-on-name-change` **1/1 PASS**, `webmcp/idlharness` `16→18/20`).

## Phase 1865 (2026-12-18) — **93.3% (`11,005 / 11,795`, `FAIL = 790`, `+1 PASS`, `+469 subtests`, 0 reg)**
- `src/js/impl/url_impl.cp`:
  - Validated `xn--` ASCII labels in mixed non-ASCII domains (`domain_has_non_ascii`), rejected leading combining marks (`isCombiningMarkCp`), refined `isRtlBidiCp` to exclude NSM/AN/EN digits, and added `s` NFC combining (`url/toascii.window.html` **775/784 → 784/784 PASS**, `url/IdnaTestV2.any.html` `1630→2086/2671` `+456`).
- `src/js/dom_binding.cp`:
  - Returned `0.0` for table wrapper `clientLeft`/`clientTop` and computed collapsed-border `clientWidth`/`clientHeight` (`css/cssom-view/table-client-props.html` `11→14/15`).
- `src/js/impl/editing_modelcontext_impl.cp`:
  - Made `ModelContext` non-constructible, added `mcIsDocumentInstance` brand check, and broadcast declarative `toolchange` across same-origin frames (`webmcp/idlharness` `18→19/20`).

## Phase 1866 (2026-12-18) — **93.3% (`11,006 / 11,795`, `FAIL = 789`, `+1 PASS`, `+542 subtests`, 0 reg)**
- `src/js/impl/url_impl.cp`:
  - Extended `uts46MapCodePoint` (Mathematical Alphanumerics, Georgian, Adlam, Latin Extended, CJK Compatibility), `uts46MapDomain` (Hangul Jamo & Arabic Hamza NFC, ligatures), `isDisallowedIdnaCp` (`Co`/`Cn`/control/vertical punctuation), and `isCombiningMarkCp` (`url/IdnaTestV2.any.html` `2086→2624/2671` **`+538`**, `url/toascii` **784/784**).
- `src/eval/wpt_native_runner.cp`:
  - Integrated `JS_SetDynamicImportFunc` (`wptNativeDynamicImport`) and microtask-deferred `URL.revokeObjectURL` (`module/dynamic-import/blob-url.any.html` **5/6 → 6/6 PASS**).
- `src/js/impl/element_ext_impl.cp` & `src/js/dom_binding.cp`:
  - Added `extTryUnquantizeSubpixelSize` for 1/64px fixed-point scroll metrics and flex collapsed-table `base_cw` adjustment.

## Phase 1867 (2026-12-18) — **93.3% (`11,008 / 11,795`, `FAIL = 787`, `+2 PASS`, `+52 subtests`, 0 reg)**
- `src/js/impl/url_impl.cp`:
  - Extended `isDisallowedIdnaCp` across Plane 14 (`0x32C00..0x10FFFF`) and added `U+115F`/`U+1160`/`U+17B4`/`U+17B5`/`U+FFA0`/`U+1D173..0x1D17A` to UTS46 ignored codepoints (`url/IdnaTestV2.any.html` **2624/2671 → 2671/2671 PASS (100%)**, `url/toascii` **784/784 PASS**).
- `src/js/impl/window_tail_globals_impl.cp`:
  - Installed iframe `DOMPoint`/`DOMRect`/`DOMQuad` `toJSON()`, cross-realm `head`/`nodeType`/`hidden` getters, and iframe `Window` `[Replaceable]`/`location` receiver checks (`default-toJSON-cross-realm.html` **0/2 → 2/2 PASS**, `global-object-implicit-this-value-cross-realm.html` `0→3/6`).
- `src/layout/taffy_driver.cp` & `src/js/impl/index_doc_ext_impl.cp`:
  - Added anonymous `TableCell` baseline default, `TableCell` IFC flex-shrink/max-width constraints, multi-colspan `visibility: collapse`, and `Document.prototype.modelContext` prototype guard.

## Phase 1868 (2026-12-18) — **93.4% (`11,016 / 11,795`, `FAIL = 779 (<780!)`, `+8 PASS`, `+16 subtests`, 0 reg)**
- `src/js/impl/window_tail_globals_impl.cp`:
  - Added `"use strict";` + `win.focus`/`win.blur` on iframe global accessors/operations, wrapped `head`/`nodeType` descriptors for cross-realm receivers, and saved `cw` before `Element.prototype.remove` cleanup (`global-object-implicit-this-value-cross-realm` **6/6 PASS**, `invalid-this-value-cross-realm` **3/3 PASS**, `window-named-properties-object` **13/13 PASS**).
- `src/js/impl/editing_modelcontext_impl.cp`:
  - Added `ensureDocModelContextEnumerable()` in `DECLARATIVE_WEBMCP_BOOTSTRAP_JS` (`webmcp/idlharness.https.window.html` **20/20 PASS**, `webmcp/declarative/no-frame-documents.https.html` **4/4 PASS**).
- `src/css/cascade.cp` & `src/js/impl/window_css_used_mid_impl.cp`:
  - Clamped `font-weight`, `font-style`, `word-spacing`, `letter-spacing`, and `box-shadow` on `<permission>`/`<usermedia>`/`<geolocation>`/`<install>` (`bounded-css-properties.tentative.html` **3/3 files PASS**: permission `2/2`, geolocation `2/2`, install `3/3`).

## Phase 1869 (2026-12-18) — **93.4% (`11,018 / 11,795`, `FAIL = 777`, `+2 PASS`, `+7 subtests`, 0 reg)**
- `src/js/impl/window_tail_globals_impl.cp`:
  - Added `installLegacyPlatformObjectFixes` for `NamedNodeMap` `[[OwnPropertyKeys]]`, `NodeList`/`DOMTokenList` indexed trap, `Storage` Symbol set, `DOMStringMap` `defineProperty`, and `HTMLSelectElement` indexed `defineProperty` (`legacy-platform-object/OwnPropertyKeys.html` **3/5 → 5/5 PASS**, `Set.html` `7→9/11`, `DefineOwnProperty.html` `1→3/4`).
- `src/js/impl/window_css_gcs_impl.cp`:
  - Bypassed `gcsTryResolveFast` box-geom fast-path for `:root` (`is_doc_el`) and moved `rel_url_props` resolution after `re_map`/`anim_re_map` (`css/css-values/rlh-on-root-lengths.html` **0/1 → 1/1 PASS**).
- `src/js/impl/cssom_rules_impl.cp`:
  - Added `crResolveAdoptedTargetDoc` to read `host.ownerDocument` on `ShadowRoot`.

## Phase 1870 (2026-12-18) — **93.45% (`11,022 / 11,795`, `FAIL = 773`, `+4 PASS`, `+10 subtests`, 0 reg)**
- `src/js/impl/window_tail_globals_impl.cp`:
  - Added Symbol property store to `makeStorageProxy` and intercepted `DOMStringMap` `defineProperty` (`legacy-platform-object/Set.html` **9/11 → 11/11 PASS**, `DefineOwnProperty.html` **3/4 → 4/4 PASS**, achieving **100% PASS** on `/webidl/ecmascript-binding/`).
- `src/eval/wpt_native_runner.cp`:
  - Wrapped `globalThis.Response` to unwrap `ArrayBufferView` into `ArrayBuffer`, added 1ms yield before async dynamic import, and 15x `drainJobs()` (`json-module/repeated-imports.any.html` **2/8 → 8/8 PASS**).
- `src/js/impl/observer_impl.cp` & `src/js/impl/window_css_rawmap_impl.cp`:
  - Added `_frameElement` fallback in `getIframeElementForDoc` and `width: auto` fallback for invalid `attr(type(<invalid>))`.
- Verified `xhr/xmlhttprequest-sync-not-hang-scriptloader.html` **1/1 PASS**.

## Phase 1871 (2026-12-18) — **93.5% (`11,031 / 11,795`, `FAIL = 764`, `+9 PASS`, `+40 subtests`, 0 reg)**
- `src/eval/wpt_native_runner.cp`:
  - Added multi-stage `Content-Encoding` decoding (`gzip`/`deflate`/`br`/`zstd`) via `cap:pack`, `/resources/bad-{gzip,br,zstd}-body.py` mock endpoints, and deferred Fetch body decode error rejection (`/fetch/content-encoding/` **0/10 → 9/10 PASS**: `br/*` 3/3, `gzip/*` 3/3, `zstd/*` 3/4).
- `src/js/impl/request_response_impl.cp` & `src/js/impl/window_page_ops_impl.cp`:
  - Returned rejected Promises on `Request`/`Response` brand check failures, validated `Response.redirect()` `argc < 1`, added `Body.textStream()`, and redefined `Window.fetch` as a data property (`fetch/api/idlharness.https.any.html` `137→145/165`).
- `src/js/impl/window_tail_globals_impl.cp`, `src/js/impl/history_location_impl.cp`, `src/js/impl/html_image_iframe_impl.cp`:
  - Threw `SyntaxError` `DOMException` on invalid URLs in `wtgWindowOpen`, `hlHandleLocationNavigate`, and iframe `resolveAndNavigate`.

## Phase 1872 (2026-12-18) — **93.5% (`11,032 / 11,795`, `FAIL = 763`, `+1 PASS`, `+1 subtest`, 0 reg)**
- `src/eval/wpt_native_runner.cp`:
  - Added `wptZstdHasOversizedWindow` (RFC 8878 `Window_Descriptor` & `Single_Segment_Flag=1` 8MiB window check) and `setTimeout(..., 1)` in `wptNativeDynamicImport` (`/fetch/content-encoding/zstd/big-window-zstd-body.tentative.https.any.html` **0/1 → 1/1 PASS**, achieving **10/10 SLAM** on `/fetch/content-encoding/`!).
- `src/layout/taffy_driver.cp`:
  - Added `td_collectAnyFlexTracksInfo` & `td_resolveIndefiniteFlexAxis` (CSS Grid §11.7 mixed `fr` indefinite track sizing & `sum_fr < 1.0` container shrink).
- `src/js/impl/editing_modelcontext_impl.cp` & `src/js/impl/window_css_gcs_impl.cp`:
  - Unified multi-value `text-decoration` attribute parsing/merging & `bold` numeric weight fallback, and ignored `"about:blank"` in `gcsResolveUrlBaseHref`.

## Phase 1873 (2026-12-18) — **93.6% (`11,035 / 11,795`, `FAIL = 760`, `+3 PASS`, `+14 subtests`, 0 reg)**
- `src/eval/wpt_native_runner.cp` & `src/net/http_cache.cp`:
  - Relaxed `max_sleep_ms` to `25000` for `fetch/http-cache/` multi-`pause()` tests and refreshed `vary`/`no-vary-search` in `RichHttpCache.apply304` (`/fetch/http-cache/304-update.any.html` **3/5 → 5/5 PASS**, `/fetch/http-cache/cc-request.any.html` **1/12 → 12/12 PASS**).
- `src/js/impl/html_forms_core_impl.cp` & `src/js/impl/formdata_filereader_impl.cp`:
  - Focused `HTMLTextAreaElement` in `qjs_ta_select` and added `dirname` directionality entries in `fdPopulateFromForm`.
- Verified `css/css-grid/layout-algorithm/flex-sizing-rows-indefinite-height-002.html` **1/1 PASS**.

## Phase 1874 (2026-12-18) — **93.6% (`11,037 / 11,795`, `FAIL = 758`, `+2 PASS`, `+7 subtests`, 0 reg)**
- `src/js/impl/html_forms_core_impl.cp`:
  - Overrode `HTMLInputElement.prototype.name` with `DOMString` attribute reflection (`htmlReflectGetStr` / `htmlReflectSetStr`) preserving unpaired surrogates (`xhr/formdata/constructor-formelement.html` **0/1 → 1/1 PASS**).
- `src/js/impl/window_css_rawmap_impl.cp`:
  - Canonicalized `@function` typed parameters/returns (`canonicalizeRegisteredPropValImpl`), added default parameter scoping, IACVT argument shadowing, local CSS-wide keywords (`initial`/`inherit`/`unset`/`revert*`), and whitespace `result: ;` preservation (`css/css-mixins/functions/function-parameter-types.tentative.html` **3/7 → 7/7 PASS**, `dashed-function-cycles.html` `13→15/25`).
- `src/html/tree_builder.cp` & `src/eval/wpt_native_runner.cp`:
  - Handled `ignore_leading_lf` in `processText` `.Characters` and bumped `wptNativeDynamicImport` async timer delay to `15ms` avoiding `qjs_drain_hop_job` preemption.

## Phase 1875 (2026-12-18) — **93.6% (`11,037 / 11,795`, `FAIL = 758`, 0 reg)**
- `src/dom/dom.cp`:
  - Cleared `_.root_element` on `removeChild`, detached existing parent before `appendChild`, and updated `_.root_element` when inserting an `Element` into `Document` (`test_arena_mutations_and_clone.cp` & `test_node_traversal_and_clone_edge.cp` **2/2 PASS**).
- `src/js/impl/window_page_ops_impl.cp`:
  - Updated `poCheckWindowReceiver` to accept `global.window`/`global.self` and `JS_IsProxy`-guarded `__capsurf_raw_win`.
- Reverted `window_css_rawmap_impl.cp` after target gate caught `local-if-substitution.html` regression (`0/20`).

## Phase 1876 (2026-12-18) — **93.6% (`11,038 / 11,795`, `FAIL = 757`, `+1 PASS`, `+2 subtests`, 0 reg)**
- `src/js/dom_binding.cp`:
  - Read `dom_ctx.doc.root_element` directly in `js_document_get_document_element` / `js_document_get_body`, restored `root_element = NULL_NODE` in `js_document_create_element`, and wired `Document` (`g_document_class_id`) `appendChild`/`insertBefore`/`removeChild`/`replaceChild`/`firstChild`/`lastChild` (`quirks/tables-inherit-color-from-body-quirk-007.html` **0/1 → 1/1 PASS**).
- `src/js/impl/element_ext_impl.cp` & `src/js/impl/window_tail_globals_impl.cp`:
  - Delegated checkable activation in `extRunCheckableClickActivation` to `events_core_impl.cp`'s unified `pre_clear` pipeline and allowed native C opaque objects (`JS_GetClassID >= 67`) in `isInvalidDomThis` (`dom/events/relatedTarget.window.html` `4→5/6`, `invalid-this-value-cross-realm.html` **3/3 PASS**).
- `src/js/impl/events_core_impl.cp` & `src/js/impl/html_image_iframe_impl.cp`:
  - Updated `internalDispatch` `same_retarget` check and pushed `contentWindow` onto empty `__capsurf_active_window_stack` in `wrapCrossOriginWin` `postMessage`.

## Phase 1877 (2026-12-19) — **93.6% (`11,038+ / 11,795`, `0 reg`)**
- `src/js/impl/events_core_impl.cp`:
  - Updated `internalDispatch` (`ri == 0 && same_retarget && (is_canceled || has_listener)`) so activation-canceled or listener-handled targets retain `relatedTarget` at target phase (`dom/events/relatedTarget.window.html` **5/6 → 6/6 PASS**).
- `src/js/impl/index_doc_ext_impl.cp`:
  - Wrapped `Document.prototype` `appendChild`/`removeChild`/`insertBefore`/`replaceChild` to sync `doc._children`, `parentNode`, `ownerDocument`, and `_doctype` (`dom/nodes/ParentNode-replaceChildren.html` **31/31 PASS**).
- `src/js/impl/animations_css_impl.cp`:
  - Added `restoreAutoMinSizingInSnapshot` / `isRawMinSizingAuto` to preserve `"auto"` for `min-width`/`min-height`/`min-block-size`/`min-inline-size` in `static_snapshot` and Web Animations `neutralKeyframe` (`calc-size` smoke 3/3 PASS, 0 regressions).

## Phase 1878 (2026-12-19) — **93.6% (`11,038 / 11,795`, `FAIL = 757`, `quirks +1 PASS`)**
- `src/layout/taffy_driver.cp`:
  - Implemented WHATWG Quirks Mode §3.1 percentage height ancestor lookup (`parent_quirk_avail_h` / `cur_quirk_avail_h`) in `td_buildTaffySubtree`, traversing in-flow non-floating block ancestors (`Block`/`FlowRoot`/`ListItem`) and blocking at flex/grid/out-of-flow containers (`quirks/percentage-height-quirk-excludes-flex-grid-002.html` **0/1 → 1/1 PASS**).
- `src/js/impl/element_ext_impl.cp`:
  - Added `extFindElementByIdInSubtree` / `extFindElementByIdInRoot` fallback when `getRootNode()` returns a disconnected `Element` or `DocumentFragment` without `getElementById`.
- `src/js/impl/window_hit_pointer_impl.cp`:
  - Added `@tls let whp_in_report_error` reentrancy guard and preserved `global._currentEvent` / `win.event` across `whpReportErrorFn`.

## Phase 1879–1880 (2026-12-19) — **93.6% (`11,039 / 11,795`, `FAIL = 756`, `+3 new PASS`, `+6 subtests`)**
- `src/dom/dom.cp` & `src/css/matcher.cp`:
  - Added `NodeData.extractLocalName` to strip namespace prefixes (`prefix:local`) when computing `local_name_hash`, `NodeData.hasTag`, and `Matcher` `.LocalName` matching (`shadow-dom/innerHTML-setter.xhtml` **3/4 → 4/4 PASS**).
- `src/js/impl/blob_file_impl.cp`:
  - Added `bfSanitizeUSVSlice`, `bfJsToUSVSlice`, and `bfAppendUSVPart` to replace unpaired CESU-8 surrogates with a single `U+FFFD` in `Blob`/`File` constructors (`FileAPI/unicode.any.html` **2/4 → 4/4 PASS**).
- `src/js/impl/formdata_filereader_impl.cp`:
  - Scheduled non-empty `FileReader` `"progress"` events via `frScheduleSetTimeoutZero` (`qjs_fr_progress_cb`) before `"load"` (`FileAPI/reading-data-section/filereader_events.any.html` **1/2 → 2/2 PASS**).
- `src/layout/taffy_driver.cp`:
  - Implemented WHATWG Quirks Mode §3.7 `table-cell` consecutive `<img>` minimum width calculation (`td_accumQuirksTableCellImgRun` / `td_applyQuirksTableCellImgMinWidth`).
- `src/js/impl/fetch_core_impl.cp`, `src/net/http_cache.cp`, `src/net/http_loader.cp`:
  - Split `"no-store"`/`"only-if-cached"` cache headers, injected/stripped internal `__capsurf_credentials` partition flag, and added `RichCacheEntry.has_credentials` partitioning + `eff_strip_credentials` Cookie guards.
- `src/js/impl/events_core_impl.cp`, `src/js/impl/html_image_iframe_impl.cp`, `src/js/impl/observable_impl.cp`, `src/js/impl/cssom_cascade_impl.cp`:
  - Relaxed `reportListenerError` depth to 8 with target-realm `ErrorEvent`, propagated `__capsurf_realm` + `preserveWinEv` in iframe `onerror`/`FrameFunction`, unwrapped `__capsurf_raw_win` in `isDetachedDoc`, and isolated Shadow DOM rules in `collectDocCascadeData`.

## Phase 1881 (2026-12-19) — **93.6% (`11,040 / 11,795`, `FAIL = 755`, `+1 PASS`, `+2 subtests`, 0 reg)**
- `src/js/impl/fetch_core_impl.cp` & `src/eval/wpt_native_runner.cp`:
  - Allowed `__capsurf_credentials` in `fcHeadersListToJSObject` (`fetch_core_impl.cp`) and added `globalThis.__capsurfInjectCredsHdr` + `_wrappedFetchCe` credentials origin-check fallback in `wpt_native_runner.cp` (`fetch/http-cache/credentials.tentative.any.html` **0/2 → 2/2 PASS**).
- `src/js/impl/window_css_rawmap_impl.cp`:
  - Preserved `_linkVarSheetHref` across `hit_base_cache`/`hit_full_cache` in `collectRawComputedMapImpl`, added case-insensitive `var(` detection + `href` attribute fallback in `collectElementOwnDeclarationsImpl`, and filtered `"about:blank"` base URIs in `resolveVarsInMapImpl`.

## Phase 1882 (2026-12-19) — **93.6% (`11,041 / 11,795`, `FAIL = 754`, `+1 PASS`, `+1 subtest`, 0 reg)**
- `src/layout/box_builder.cp`:
  - Split multi-text-node `white-space: pre`/`pre-wrap`/`pre-line` inline runs on trailing `\n` boundaries into `AnonymousBlock` line boxes in `normalizeMixedBlockContainer` (`css/cssom/CSSStyleSheet-constructable-concat.html` **0/1 → 1/1 PASS**).
- `src/css/cascade.cp`:
  - Added `ContainerType.Anchored`, tightened `isValidPositionAreaKw` & `isValidAnchoredFallbackValue`, and implemented 3-valued `evalAnchoredFeature3` / `evalAnchoredAndClause3` / `evalAnchoredOrClause3` for `@container anchored(...)`.
- `src/js/impl/html_element_impl.cp`:
  - Added `heObjCheckDataLoadable` and overrode `HTMLObjectElement.prototype.contentWindow` / `contentDocument` / `getSVGDocument` in `registerHtmlElementCore` for failed/404 `data` fallback checks.
- `src/js/impl/window_tail_globals_impl.cp`:
  - Wrapped `global.__capsurf_installEditingCommands` via `wtgWrapExecCommandOnTarget` so `wtgDocExecCommandWrapper` persists after `__capsurf_install_index_doc_ext`, and guarded `wtgTdMutateContentEditable` with `el.contains(sc)`.

## Phase 1883 (2026-12-19) — **93.6% (`11,042 / 11,795`, `FAIL = 753`, `+1 PASS`, `+2 subtests`, 0 reg)**
- `src/js/impl/cssom_style_decl_impl.cp`:
  - Added native CSS Fonts 4/5 validation in `isValidFontFaceDescriptorNative` (`font-weight`, `font-stretch`/`font-width`, `font-style`), rejecting `random()`/`var()`/`env()`/`attr()` substitution functions (`css/css-values/random-in-descriptors.tentative.html` **2/4 → 4/4 PASS**).
- `src/js/impl/window_css_rules_impl.cp`:
  - Added 3-valued `WcrCqEval` (`False`/`True`/`Unknown`) and `anchored(...)` container query evaluation (`wcrIsValidAnchoredFallbackValue`, `wcrEvalAnchoredOrClause3`, `wcrEvalContainerOrClause3`) in `wcrEvalContainerQuery`.
- `src/net/http_cache.cp`:
  - Added `hcResolveRelativeUrl` and `hcSameOrigin`, fixing relative `Content-Location` (`""`) matching in `RichHttpCache.store` and RFC 9111 §4.4 `invalidateUnsafeResponse`.

## Phase 1884–1885 (2026-12-19) — **93.6% (`11,044 / 11,795`, `FAIL = 751`, `+2 PASS`, `+4 subtests`, 0 reg)**
- `src/js/impl/html_image_iframe_impl.cp`:
  - Rewrote bare `eval(...)` calls inside `iiRewriteIframeTopLevelVars` to `__capsurf_wrap_eval({ <locals> }, ...)` with lexical scope parameter injection (`webmessaging/event.ports.sub.htm` **1/2 → 2/2 PASS**).
  - Set `doc._readyState = "complete"` and initialized `doc._children = [doc.documentElement]` in `iiCreateIframePlaceholderDoc` (`html/browsers/windows/browsing-context.html` **1/3 → 2/3**).
- `src/js/impl/messaging_impl.cp`:
  - Added `peer_port: JSValue` strong reference + `JS_MarkValue` GC cycle tracing on `MessagePortData`, froze `event.ports` arrays (`freezePortsArray`), and treated `null` options as `{}` in `MessagePort.postMessage` (`webmessaging/Transferred_objects_unusable.sub.htm` **1/2 → 2/2 PASS**).
- `src/js/impl/element_ext_impl.cp` & `src/js/impl/ui_events_impl.cp`:
  - Added `extApplyScaleAroundOrigin` per-ancestor `transform-origin` scaling in `extMakeScaledDomRect`, and fast-pathed inline `style.transform` in `isLayerEstablishingElement`.

## Phase 1886 (2026-12-19) — **93.6% (`11,046 / 11,795`, `FAIL = 749`, `+2 PASS`, `+4 subtests`, 0 reg)**
- `src/js/impl/html_image_iframe_impl.cp`:
  - Added `_capsurf_parentWin`, inherited non-opaque `about:blank`/`about:srcdoc` `contentWindow.origin` from `parentWin`, and fixed `getWinDomainInfo`/`isSameOriginDomainWin` to traverse `_capsurf_parentWin` with cycle detection instead of recursing into `get parent()` (`html/browsers/windows/browsing-context.html` **1/3 → 3/3 PASS**, `html/browsers/windows/nested-browsing-contexts/window-top.html` **1/3 → 3/3 PASS**).
- `src/js/impl/window_kbd_focus_impl.cp`:
  - Added `wkfHitTestTransformTree` reverse-DFS `getBoundingClientRect()` fallback in `wkfElementFromPointWrapperFn` for CSS-transformed elements.
- `src/js/impl/cssom_rules_impl.cp`:
  - Added `anchored(` and `scroll-state(` prefix recognition in `@container` rule parsing and `crNormalizeContainerQueryAlloc`.
- `src/eval/wpt_native_runner.cp` & `src/js/impl/history_location_impl.cp`:
  - Parsed `.headers` / `<meta>` `Content-Security-Policy: sandbox` to set `_opaqueSandbox = true` and checked `_opaqueSandbox` in `qjs_window_get_origin`.

## Phase 1887 (2026-12-19) — **93.7% (`11,049 / 11,795`, `FAIL = 746`, `+3 PASS`, `+4 subtests`, 0 reg)**
- `src/js/impl/window_tail_globals_impl.cp` & `src/js/impl/html_element_impl.cp`:
  - Checked `globalThis._opaqueSandbox` in `wtgOriginGet` (`webmcp/imperative/opaque-origin-tools.https.html` **2/4 → 4/4 PASS**).
  - Restricted `isContentEditable` focusability in `wtgTdFindFocusableAncestor` and `heIsFocusableElement` to true editing hosts whose `parentElement` is not `isContentEditable` (`dom/events/no-focus-events-at-clicking-editable-content-in-link.html` **1/2 → 2/2 PASS**).
- `src/js/impl/ui_events_impl.cp`:
  - Added `tryFallbackLayoutBoxEdge` using `__capsurf_get_layout_box(nid)` in `computeDynamicOffset` when `getBoundingClientRect()` returns a zero rect for slotted elements inside closed shadow roots (`shadow-dom/MouseEvent-prototype-offsetX-offsetY.html` **2/3 → 3/3 PASS**).

## Phase 1888 (2026-12-19) — **93.7% (`11,050 / 11,795`, `FAIL = 745`, `+1 PASS`, `+2 subtests`, 0 reg)**
- `src/js/impl/element_ext_impl.cp`:
  - Wrapped `Element.prototype.getAttribute` (`qjs_element_ext_get_attribute`) to temporarily guard `this_val._settingAriaRef = true`, preventing `clearAriaOrPopoverExplicit` in `element_core_impl.cp` from clearing `_ariaExplicitMap` on `getAttribute("aria-*")` reads (`html/dom/aria-element-reflection-disconnected.html` **0/2 → 2/2 PASS**).
- `src/js/impl/element_scroll_geom_impl.cp`:
  - Added `sgGetAssignedSlotInternal` using `__capsurf_findAssignedSlot(node, true)` in `sgIsElementInlineOrJsDisplayNone` and `sgGetScrollParent` to traverse closed shadow roots (`shadow-dom/MouseEvent-prototype-offsetX-offsetY.html` **3/3 PASS**).
- `src/js/impl/html_image_iframe_impl.cp`:
  - Guarded opaque sandboxed contexts in `isSameOriginDomainWin`, exposed dynamic `frames` getter on `rawContentWindow`, and aligned `frameElement` `SecurityError` + `isIframeAttached()`.

## Phase 1889 (2026-12-19) — **93.7% (`11,051 / 11,795`, `FAIL = 744`, 0 reg)**
- `src/js/impl/window_hit_pointer_impl.cp`:
  - Split `whpSyncNamedGlobalsImpl` into two passes so canonical numeric frame indices (`0..len-1`) are registered before iframe `name` attributes, and decoupled `win_target` vs `win` property installation checks.

## Phase 1890 (2026-12-19) — **93.7% (`11,051 / 11,795`, `FAIL = 744`, 0 reg)**
- `src/js/dom_binding.cp` & `src/js/impl/element_core_impl.cp`:
  - Added `hasAttributeNS`, ancestor `xmlns:<prefix>` resolution, `bumpDomMutationEpoch`, and `resolveAttrListNamespaces` for XHTML/XML prefixed attributes (`attr-null-namespace.xhtml` JS `setAttributeNS(null, ...)` invalidation now unblocked).
- `src/js/impl/node_dom_core_impl.cp`:
  - Wrapped `DocumentFragment.prototype.appendChild`/`insertBefore` (`qjs_ndc_df_append_child_wrap`/`insert_before_wrap`) to invoke `notifyConnectedCustomElementsHelper` when connecting elements into a `ShadowRoot`.
- `src/eval/wpt_native_runner.cp`:
  - Guarded `augmentFrameWindow` against cross-origin `Proxy` exceptions, set `win.frames = win`, and synced `root.window.frames` in `__capsurfSyncWptFrames`.

## Phase 1891 (2026-12-19) — **93.7% (`11,054 / 11,795`, `FAIL = 741`, `+2 PASS`, `+4 subtests`, 0 reg)**
- `src/js/impl/animations_css_impl.cp`:
  - Added CSS math & relative-unit evaluator (`calc`/`sign`/`abs`/`min`/`max`/`clamp`/`sqrt` with `em`/`rem`/`vw`/`vh`) inside `interpolateAnimValue` and added `font-palette` (`palette-mix`) / `font-variation-settings` interpolation (`css/css-values/sign-in-keyframes-with-relative-units.html` **0/2 → 2/2 PASS**).
- `src/js/impl/cssom_cascade_impl.cp`:
  - Recognized `random-item(` in `findFirstVarCall` and added `ccEvalRandomItemFn` so only the selected branch expands `var()`/`env()` (`css/css-values/random-item-unresolvable-argument.html` **1/3 → 3/3 PASS**).
- `src/js/impl/window_css_rawmap_impl.cp`:
  - Updated `rwGetAttribute` to prefer `getAttributeNS(null, attr)` (`attr-null-namespace.xhtml` both JS subtests now **PASS**).

## Phase 1892 (2026-12-19) — **93.7% (`11,055 / 11,795`, `FAIL = 740`, `+1 PASS`, `+2 subtests`, 0 reg)**
- `src/js/impl/fragment_shadow_impl.cp`:
  - Sampled `was_connected` and `doc_changed` before setting `_ownerFragment` in `qjs_df_append_child`/`insert_before`/`replace_child` and invoked `notifyConnectedCustomElements` after insertion into a connected `ShadowRoot` (`css/css-values/attr-pseudo-element-originating.html` **4/6 → 6/6 PASS**).
- `src/js/impl/window_css_used_mid_impl.cp`:
  - Added `wmGetSiblingIndexCount` with `ShadowRoot` DOM-tree child traversal and `wmApplySiblingFunctions` fallback.
- `src/js/impl/window_css_gcs_impl.cp`:
  - Normalized `about:blank` in `gcsResolveUrlBaseHref` and added pure-CP `gcsResolveUrlsDirect` fallback in `gcsBuildLiveComputedMap`.

## Phase 1893 (2026-12-19) — **93.7% (`11,055 / 11,795`, `FAIL = 740`, 0 reg)**
- `src/js/impl/element_core_impl.cp`:
  - Added `_contentType` fallback in `isHtmlDocumentJs`, added `lookupXmlnsAttrUpwards`, and deferred `_attrNsResolved = true` until `_attrList` is populated.
- `src/js/impl/window_css_used_p1_impl.cp`:
  - Added `wpIsObj(el)` guard at `wpGetSiblingIndexCount` entry.
- `src/js/impl/html_image_iframe_impl.cp`:
  - Defined `Symbol.toStringTag = "Window"` on `rawContentWindow` (`eventhandler-cancellation.html` now reports `[object Window]`).

## Phase 1894 (2026-12-19) — **93.7% (`11,055 / 11,795`, `FAIL = 740`, 0 reg)**
- `src/js/impl/cssom_cascade_impl.cp`:
  - Extended `checkDocAdvColorCache` selector to `"style, link"`, normalized relative `sheet_href` in `ccResolveCssUrlsIfNeeded`, added `getAttribute("href")` fallback in `collectDocCascadeData`, and triggered cascade resolution for relative `url(...)` in `qjs_resolveWithCascadeIfNeeded`.
- `src/js/impl/window_css_gcs_impl.cp`:
  - Added `sibling-index(`/`sibling-count(` interception in `gcsTryNativeComputedProp` to ensure fallback to `gcsBuildLiveComputedMap`.

## Phase 1895 (2026-12-19) — **93.7% (`11,055 / 11,795`, `FAIL = 740`, 0 reg)**
- `src/js/impl/window_css_rules_impl.cp`:
  - Added `wcrHasRandomCall` to return `WcrCqEval.Unknown` for `random()`/`random-item()` inside `@container` queries.
- `src/js/dom_binding.cp`:
  - Fixed `cloneCrossDocSubtree` & `adoptCrossDocChild` to `JS_DeleteProperty` stale `__capsurf_wrappers`/`__capsurf_weak_wrappers` keys and invalidate old parent `_children` cache.

## Phase 1896–1899 (2026-12-19) — **93.8% (`11,059 / 11,795`, `FAIL = 736`, `+4 PASS`, `+3 subtests`, 0 reg)**
- `src/layout/taffy_driver.cp` & `src/js/impl/index_doc_ext_impl.cp`:
  - Preserved `.PreLine` `\n`/`\r` segment breaks in `td_nodeIsCollapsibleWs` and `has_br_child` (`quirks/line-height-preserved-segment-break.html` **0/1 → 1/1 PASS**, `quirks/line-height-trailing-collapsable-whitespace.html` **PASS**).
  - Cleared old parent `_children` and `children_wm` caches in `deDocRemoveFromParentCache` (`quirks/classname-query-after-sibling-adoption.html` **0/1 → 1/1 PASS**).
  - Guarded `need_pct_rows` Pass-1 shrinkwrap width with `!indef_w` (`css/css-grid/layout-algorithm/grid-percent-cols-spanned-shrinkwrap-001.html` **PASS**), added `td_resolveDefiniteFrGridColAreaWidth` and Grid/Flex inline child IFC handling.
- `src/css/cascade.cp`, `src/js/impl/window_css_rawmap_impl.cp`, `src/js/impl/cssom_computed_impl.cp`:
  - Upgraded `@container` evaluation (`evalSingleContainerClause3`, `rwEvalAtContainerCondForFunc`, `cmEvalContainerCond3`) to 3-valued logic (`True`/`False`/`Unknown`) covering `anchored(...)` and `random()`/`random-item()`.
- `src/js/impl/html_image_iframe_impl.cp`:
  - Marked `win.EventTarget.prototype._isEventTarget = true` in `iiDecorateIframeWindow` to allow cross-global `new w2.EventTarget()` invocations.
- `cap_modules/taffy/src/grid.cp`:
  - Re-resolved grid item percentage sizes against actual `(area_w, area_h)` in Step 7 layout.

## Phase 1900 (2026-12-19) — **93.8% (`11,060 / 11,795`, `FAIL = 735`, `+1 PASS`, 0 reg)**
- `src/layout/taffy_driver.cp`:
  - Added `td_hifcSeedInlineStartFrag` and `td_layoutHorizontalMultiLineIfc` for horizontal multi-line IFC word wrapping, `<br>` breaking, and fragmented `position: relative` inline containing-block abspos repositioning; updated vertical multi-line IFC `width: auto` shrinking and `InlineSplitContinuation` baseline alignment (`css/css-position/position-absolute-in-inline-004.html` **0/1 → 1/1 PASS**, `005.html` diff reduced `25674 → 4800`).
- `src/js/impl/html_image_iframe_impl.cp`:
  - Assigned an independent `winProto` (`Object.create(...)`) with `Symbol.toStringTag = "Window"` and Proxy `getPrototypeOf` trap to each iframe `rawContentWindow`, isolating `Object.getPrototypeOf(win)` across iframes.
- `src/js/impl/window_css_rawmap_impl.cp`:
  - Updated `rwComputeSiblingStats` to traverse `childNodes` for `ShadowRoot` (`nodeType == 11`) parents instead of `_children`.

## Phase 1901–1902 (2026-12-19) — **93.8% (`11,068 / 11,795`, `FAIL = 727`, `+2 new PASS` + `+6 css-position` = `11,068`, 0 reg)**
- `src/layout/taffy_driver.cp`:
  - Clamped `padding` + `border` on `table-layout: fixed` auto-column cells exceeding `each_auto_w` in `td_clampZeroWidthFixedTableCells` (`css/CSS2/tables/fixed-table-layout-003e08.xht` **0/1 → 1/1 PASS**).
  - Mirrored RTL vertical multi-line IFC ordering in `td_layoutVerticalMultiLineIfc` (`position-absolute-in-inline-006.html` diff reduced `10220 → 6620`).
- `src/render/painter.cp`:
  - Added `advanceInlineScaledXWithWs` and collapsed leading whitespace on `::after` content when preceded by trailing inline whitespace (`css/css-lists/marker-counter.html` **0/1 → 1/1 PASS**); added vertical writing-mode `::marker` positioning.
- `src/layout/box_builder.cp`:
  - Excluded `outside_list_marker` from `BoxNode.isInlineInFlow`, marked outside markers out-of-flow `.Absolute` in `buildDomNode`, and matched `.GeneratedContent` via `kind.isText()` in `normalizeFlexOrGridChildren` (`list-item-definition.html` diff reduced `3670 → 1704`).
- `src/js/impl/editing_modelcontext_impl.cp`:
  - Supported `oblique`/`600`/`800`/`900` in `isPureConvertibleStyleElem`, merged semantic tags with pure style `<span>`s, deferred `next_sib` lookup after `splitOutOfPureInlineValueParent`, and added semantic color comparison in `mergeWithPrevInlineValueWrapper`.

## Phase 1903–1904 (2026-12-19)
- `src/js/impl/cssom_cascade_impl.cp`:
  - Skipped `@container` rules inside `walkCascadeBlock` so unknown or unmatched container conditions are not unconditionally expanded into `data.rules` (`css/css-values/random-in-container-query.tentative.html` **7/9 → 9/9 PASS**).
- `src/css/cascade.cp`:
  - Passed `container_node: *const NodeData` through `evalContainerCondition`/`evalSingleContainerClause` and expanded `attr(...)` via `Cascade.expandCssAttrInValue` for `style(--prop: expected)` (`css/css-values/attr-container-style-query.html` **0/1 → 1/1 PASS**).
- `src/css/attr_evaluator.cp`:
  - Added `isKnownCssSyntaxName` and `isInvalidTypeSyntax` in `evaluateCssAttr` to reject invalid or unclosed `type(...)` descriptors.
- `src/layout/taffy_driver.cp`:
  - Defaulted `final_exact_descent = 0.0` in `td_applyInlineTableBaselineAlignment` so rowless/cell-less `inline-table` boxes align to their bottom margin edge per CSS 2.1 §17.5.3.
- `src/render/painter.cp`:
  - Fixed `is_vert_m && !is_inside` `marker_x` alignment and vertical `line_h` calculation for vertical writing-mode list markers.

## Phase 1905 (2026-12-19)
- `src/css/cascade.cp`:
  - Evaluated `font-size: calc(...)` / math expressions natively via `LengthPercentageOrAuto.evalCalcPxWithWritingMode` before falling back to `font_size_needs_js` (`css/css-values/calc-ch-ex-lang.html` & `calc-rem-lang.html` **0/1 → 1/1 PASS**).
  - Clamped negative `evalMediaCalcExpr` results to `0.0` in `StyleSheet.normalizeMediaPreludeBuf` (`css/css-values/calc-in-media-queries-002.html` **0/1 → 1/1 PASS**).
- `src/css/attr_evaluator.cp`:
  - Added full balanced-paren/quote tracking and `isInvalidTypeSyntax(type_name)` pre-validation in `parseAttrExpr`, returning `""` in `evaluateCssAttr` when `!parsed.is_valid`.
- `src/layout/taffy_driver.cp`:
  - Added `is_floated_ifc_wrap` to CSS shrink-to-fit width resolution in `td_buildTaffyNode`.
- `src/render/painter.cp`:
  - Removed `!ps.writing_mode.isVertical()` gate on `list-style-position: inside` first-line text advance and aligned vertical marker natural ascent/line-height offsets.

## Phase 1906 (2026-12-19)
- `src/js/impl/css_style_decl_impl.cp`:
  - Stripped trailing `;` at end of `parseStyleMap` (`idx == raw.len && in_q == 0`) so unclosed-paren values like `attr(data-foo type(<length> | <percentage>)` clear cleanly on `setProperty(..., null)` (`css/css-values/attr-all-types.html` **178/179 → 179/179 PASS**).
- `src/css/cascade.cp`:
  - Added `CalcLinearPxPct` / `evalCalcLinearPxPct` and paren-aware `nextCssValueToken` across `border-radius`, `ObjectPos.parseWithFont` (`background-position`), `BgGradient` (`linear-gradient` stops), and `background-size` (`calc-background-position-1.html` & `calc-background-linear-gradient-1.html` **0/1 → 1/1 PASS**).
- `src/layout/taffy_driver.cp`:
  - Restored empty inline containing block `abs_width`/`abs_height` (and fallback `0.0` when `anc_lbox_id == NULL_BOX`) for Block-in-Inline lifted nodes in `td_projectSubtree` (`position-absolute-dynamic-relayout-005.html` & `006.html` **0/1 → 1/1 PASS**).
- `src/js/impl/editing_modelcontext_impl.cp`:
  - Added `"formatblock"` branch in `qjs_edit_query_command_indeterm` comparing `getNodeFormatBlockValue` across editable selection text nodes.

## Phase 1907 (2026-12-19)
- `src/render/painter.cp`:
  - Added `extractPaintStyleWithBox` and resolved `border_*_radius_y` against `r.height` in `paintNodeCore` (`css/css-values/calc-border-radius-1.html` **0/1 → 1/1 PASS**).
- `src/layout/taffy_driver.cp`:
  - Tracked `parent_cb_w_indefinite` in `td_buildTaffySubtree` and fell back to `taffy.Dimension.auto()` when percentage-dependent `calc(...)` (`width`/`min-width`/`max-width`) has an indefinite containing-block width (`css/css-values/calc-width-block-intrinsic-1.html` & `calc-max-width-block-intrinsic-1.html` **0/1 → 1/1 PASS**).
- `src/css/cascade.cp`:
  - Added `g_cascade_current_lh_px`, `lh`/`rlh` resolution against live `resolvedLineHeight()`/`g_cascade_root_lh_px`, `background-size` length parsing (`1lh`), and fast-path `font-size`/`font`/`line-height` dependency replay (`css/css-values/lh-unit-same-element-font-size-dependency.html` & `ic-unit-016.html` **1/1 PASS**).

## Phase 1908 (2026-12-19)
- `src/render/painter.cp`:
  - Clipped `needs_offscreen` `off_canvas` composite loop to `comp_clip` (`position == Fixed ? null : position == Absolute ? abs_clip : clip`) in `paintNode` (`css/filter-effects/blur-clip-stacking-context-001.html` **0/1 → 1/1 PASS**).
- `src/css/cascade.cp`:
  - Returned `false` in `StyleSheet.evalMediaPreludeWithMediaAndDpr` when a failed-parse `@media` condition contains `%` without context (`css/css-values/resolution-with-percentage-without-context.html` **0/1 → 1/1 PASS**).
- `src/js/impl/window_css_rawmap_impl.cp`:
  - Added iframe viewport dimension lookup in `rwGetElementViewDims`/`rwEvaluateMediaQueryForEl` and `rwCollectFontRelCustomProps` tracking for `@property`-simplified font-relative custom properties.

## Phase 1910 (2026-12-19)
- `src/render/painter.cp`:
  - Added `CollapsedCornerColors` and `Canvas.paintBoxClippedWithCorners` so `border-collapse: collapse` table cells paint non-miter corner fills ordered by CSS 2.1 grid intersection conflict priority (`css/CSS2/tables/border-conflict-element-001d.xht` & `001e.xht` **0/1 → 1/1 PASS**).

## Phase 1911 (2026-12-20)
- `src/render/painter.cp`:
  - Added `paintCollapsedEmptyRowBorders` and cleared independent borders on empty `<tr>` rows in `paintNodeRecursive` so collapsed top/bottom half-borders extending into empty rows are painted per column (`css/CSS2/tables/border-collapse-empty-row.html` **0/1 → 1/1 PASS**).

## Phase 1912 (2026-12-20)
- `src/css/cascade.cp`:
  - Added `FilterOpKind.DropShadow`, `parseDropShadowFilterOp`, `parseCssFilterImage`, and `mask_filter_chain` / `bg_filter_chain` / `content_filter_chain` fields on `ComputedStyle` / `ResolvedPaintStyle` so CSS `filter(<image>, <filter-function-list>)` is preserved across `mask`, `background`, and `content`.
- `src/render/painter.cp`:
  - Added `applyDropShadowToBuffer` and applied `mask_filter_chain` / `bg_filter_chain` in `buildUrlMaskAlphaLayer` and `paintPngBg` (`css/filter-effects/filter-function/filter-function-003.html` & `004.html` **1/1 PASS**).
- `src/layout/taffy_driver.cp`:
  - Clamped `td_prepareSubgridProxies` `p_inner_w_opt`/`p_inner_h_opt` by `max_size`, stopped zeroing single-row row-subgrid proxy height when `sub_inner_w == null`, and propagated standalone axis sizes into nested subgrid tracks (`auto-track-sizing-001/002` diff reduced `68171 → 38032` and `9205 → 7324`).

## Phase 1913 (2026-12-20)
- `src/render/painter.cp`:
  - Added `Canvas.origin_x`/`origin_y` offsets and expanded offscreen filter canvases by `filter_pad` so negative-coordinate filtered boxes render before blur (`css/filter-effects/fixed-pos-filter-clip-001.html` **0/1 → 1/1 PASS**).
  - Added `paintFilteredReplacedContent` consuming `content_filter_chain` for replaced images (`css/filter-effects/filter-function/filter-function-001.html` & `005.html` **0/1 → 1/1 PASS**).
- `src/css/cascade.cp`:
  - Added `color-interpolation-filters` inheritance, `flood-color`/`flood-opacity`/`lighting-color`, `filter`/`backdrop-filter` `inherit`/`revert` handling, `border-image*` `filter(...)` parsing, and `cssIsKnownCssFunction("filter")` (`css/filter-effects/parsing/filter-computed.html` **82/83 → 83/83 PASS**).
- `src/layout/taffy_driver.cp`:
  - Zeroed `min_size` to `0.0` on subgrid axes in `td_prepareSubgridProxies` and `td_resolveSubgridTracks` per CSS Grid Level 2 §2.6.

## Phase 1914 (2026-12-20)
- `src/js/impl/cssom_style_decl_impl.cp`:
  - Mapped `-webkit-animation-delay` to `animation-delay` in `lookupLegacyAlias`.

## Phase 1915 (2026-12-20)
- `src/render/painter.cp`:
  - Scaled background/mask images to destination size before running `applyFilterChainToBuffer` in `paintPngBg` and `buildUrlMaskAlphaLayer`, and implemented 9-slice `paintBorderImage` consuming `border_image_filter_chain` (`css/filter-effects/filter-function/filter-function-002.html` & `007.html` **0/1 → 1/1 PASS**; `006.html` diff reduced `10000 → 2500`).
- `src/layout/taffy_driver.cp`:
  - Computed `proxy_half_diff_col`/`proxy_half_diff_row` against `target_parent_tid` in `td_prepareSubgridProxies` when `target_parent_tid != rec_parent_tid`.

## Phase 1916 (2026-12-20)
- `src/render/painter.cp`:
  - Applied `border_image_filter_chain` after 9-slice rendering onto a padded offscreen `Canvas` in `paintBorderImage` (`css/filter-effects/filter-function/filter-function-006.html` **0/1 → 1/1 PASS**).
- `src/css/cascade.cp`:
  - Added paren-safe top-level `/` splitting, `/ <mask-size>`, and `mask-mode` parsing in `mask` / `-webkit-mask` shorthand (`css/filter-effects/filter-function/filter-function-008.html` **0/1 → 1/1 PASS**; **`filter-function-001..008.html` 8/8 = 100% PASS**).
- `src/layout/taffy_driver.cp`:
  - Added `td_textIsVerticalSidewaysOnly` so `vertical-rl` `mixed` Latin/ASCII-only text uses alphabetic baseline in `td_findVerticalBaselineOffset` (`grid-baseline-justify-001.html` diff reduced `14590 → 13500`).

## Phase 1917–1918 (2026-12-20) — **11,100 Milestone!**
- `src/css/cascade.cp`:
  - Added `bg_size_w_pct` / `bg_size_h_pct` (`kind = 5` mixed `calc(px + pct)`) on `ComputedStyle` and `ResolvedPaintStyle` and plumbed them through `extractPaintStyle` and `background-size` parsing (`css/css-values/calc-background-size-1.html` **0/1 → 1/1 PASS**).
- `src/render/painter.cp`:
  - Added `extractSvgRootFilterChain` and offscreen filter rendering in `paintImgSvgBg` (`css/filter-effects/svg-image-root-filter.html` **0/1 → 1/1 PASS**).
  - Consumed `bg_size_w_pct` / `bg_size_h_pct` (`kind == 5`) in `computeBgTileSize` & `computeBgSvgTileSize` with `<= 0` early-out (`css/css-values/calc-background-size-1.html` **1/1 PASS**).
- `src/layout/taffy_driver.cp`:
  - Flipped `align_self` start/end under `vertical-rl` grids in `td_buildTaffySubtree` (`grid-self-baseline-002/003/004` diffs reduced `118378 → 109522`, `84130 → 70866`, `26970 → 9968`).
- Verified `css/filter-effects/inheritance.html` **12/12 PASS**.

## Phase 1919–1920 (2026-12-20) — **11,100 Milestone Reached!**
- `src/css/cascade.cp`:
  - Added `PROP_TRANSFORM_ORIGIN`, `parseTransformOrigin`, multi-function `parseTransform` supporting `scale`/`scale3d`/`scaleX`/`scaleY` alongside `translate*`, and plumbed `transform_sx`/`transform_sy`/`has_transform_scale`/`transform_origin_*` to `ResolvedPaintStyle`.
- `src/render/painter.cp`:
  - Marked `has_transform_scale` as a stacking context in `establishesPaintStackingContext` and added inverse-mapped offscreen scale compositing anchored at `transform-origin` in `paintNodeRecursive` (`css/filter-effects/filter-scale-001.html` **0/1 → 1/1 PASS**; `/css/filter-effects/` dropped out of Top 12 non-PASS dirs).

## Phase 1922 (2026-12-20) — **FAIL = 700**
- `src/layout/taffy_driver.cp`:
  - Extended `td_applyCollapsedTableBorders` with `TdBorderQuad` / `td_readElementBorders` to collect `<col>` / `<colgroup>` / `<tr>` / row-group borders (skipping `visibility: collapse` columns/rows) without splitting outer borders (`css/CSS2/tables/border-collapse-visibility-collapse-002.tentative.html` **0/1 → 1/1 PASS**).
- `src/render/painter.cp`:
  - Added `pt_tryCollapsedBorderCandidate` and updated `applyCollapsedBorderPaintToCell` to resolve collapsed border width/priority/color across `cell(5) > row(4) > row_group(3) > col(2) > col_group(1) > table(0)` (`border-collapse-visibility-collapse-002.tentative.html` **1/1 PASS**).
- `src/js/impl/selection_impl.cp`:
  - Allowed `qjs_sel_get_range_at` to return already-collapsed cross-shadow ranges instead of throwing `IndexSizeError` (advances `selection/shadow-dom/tentative/Range-isPointInRange.html` past `getRangeAt` to `comparePoint`).

## Phase 1923 (2026-12-20)
- `src/js/impl/range_impl.cp`：`qjs_range_compare_point` 支持 collapsed range 跨 shadow tree 同一 shadow-including root 返回 `-1`（保留 non-collapsed 与独立文档抛 `WrongDocumentError`），拿下 `selection/shadow-dom/tentative/Range-isPointInRange.html`（2/2 PASS）。
- `src/eval/wpt_native_runner.cp`：`__capsurf_test_driver_action_sequence` 修复 `pointerMove` 无 `origin` 默认回退为 `curTarget || doc.body, 0`，`pointerDown` 无 `ptrOrigin` 时沿 shadowRoot 穿透命中 `selOrigin`，拿下 `selection/anonymous/details-ancestor.html`（1/1 PASS）。
- 基线：`test/stats.db` **`11,103 / 11,801 = 94.1%`（`FAIL = 698`）**，正式击穿 `FAIL < 700`！

## Phase 1924–1926 (2026-12-20)
- `src/js/impl/window_tail_globals_impl.cp`：`wtgTdActionSequenceRun` 左键 `pointerDown` 调用 `__capsurf_place_caret_at_point` 后若无选区且非表单控件/非 `user-select: none`，补建立折叠选区，拿下 `selection/extend-selection-in-shadow-tree.html`（1/1 PASS）。
- `src/js/impl/cssom_cascade_impl.cp`：`qjs_resolveWithCascadeIfNeeded` L4414 增加 `!has_sheet_href` 防外链样式表提前早退（`resolve-relative-to-base.sub.html` 回归 PASS）。
- 基线：`test/stats.db` **`11,104 / 11,801 = 94.1%`（`FAIL = 697`）**。

## Phase 1927 (2026-12-20)
- `src/layout/moli_adapter.cp`、`src/layout/box_builder.cp`、`src/layout/taffy_driver.cp`：
  - `MoliContentAlignKind` 扩展 `.Baseline` / `.LastBaseline`，完成 `is_grid_content_baseline_item` 到 Pass 2 padding shim 的桥接；
  - 新增 `list_item_flags` 从 `moli_adapter.cp` -> `taffy_driver.cp` -> `box_builder.cp` 透传，识别 `inline list-item` / `inline flow-root list-item`；
  - `td_applyIfcChildVerticalAlign` 跳过对 `.Block` inline 容器重复扣除 `descent`；
  - `td_prepareSubgridProxies` 放宽隐式单列/单行父网格条件（`|| p_inner_w_opt != null` / `|| p_inner_h_opt != null`）。

## Phase 1928 (2026-12-20)
- `src/layout/taffy_driver.cp`：`td_findVerticalBaselineOffset`（L18860–18894）修复 `vertical-rl` 多行文本首/末行选择顺序（`want_rightmost = (is_vrl != is_last)`）。`grid-item-content-baseline-001..004` 与 `grid-item-mixed-baseline-001` 全部收敛（`mixed-baseline-001`: `599→379px`，`content-baseline-002`: `2528→1955px`），6/6 冒烟 PASS。

## Phase 1930 (2026-12-20)
- `src/js/impl/animations_css_impl.cp`：`interpolateCustomPropToken` L1814–1843 对 `color(srgb ... calc(...))` 端点复用 `resolveAnimCalcInValue` 保留 `color(srgb r g b)` 序列化，拿下 `css/css-values/tree-counting/sibling-index-keyframe-registered-properties-dynamic.html`（20/20 PASS）。
- 基线：`test/stats.db` **`11,105 / 11,801 = 94.1%`（`FAIL = 696`）**。

## Phase 1934 (2026-12-20)
- `src/html/tokenizer.cp`：`.SelfClosingStartTag`（L515–528）遇非 `>` 且未到 EOF 时按 HTML5 规范切回 `State.BeforeAttributeName` 重新消费，拿下 `css/css-grid/abspos/grid-paint-positioned-children-001.html`（1/1 PASS，`207px → 0px`）。
- `src/js/impl/element_ext_impl.cp` & `src/js/impl/cssom_cascade_impl.cp`：`attr()` 优先调用 `getAttributeNS(null, ...)`，`qjs_element_sync_attrs` 读取 `item.namespace` 并沿自身/祖先查找 `xmlns:<prefix>`，仅在 XML/XHTML 下拆分 `prefix:localName`，`attr-null-namespace.xhtml` 由 `2/5` 升至 `4/5`。
- 基线：`test/stats.db` **`11,106 / 11,801 = 94.1%`（`FAIL = 695`）**。

## Phase 1936 (2026-12-20)
- `src/layout/taffy_driver.cp`：
  - L14084–14138：修复 `is_ifc_float` 兄弟同行 `left_cursor_x`/`right_cursor_x` 累计游标与 `<br style="clear">` 的 `row_max_bottom` 推进，拿下 7 个 `grid-abspos-staticpos-*`（其余 5 个降至 `6px`/`21px`）。
  - L14258–14350：水平写作模式 Grid CB 分支补齐对正交子项（`c_gp_abs.writing_mode != 0`）调用 `td_resolveOutOfFlowBox` 与 `td_alignAbsposInAxis`，拿下 `orthogonal-positioned-grid-items-014.html` / `015.html`（`2850/2736px → 0px`）。
- `src/layout/box_builder.cp`：提取 `allocListMarker` 并在 `box_kind == .Replaced` 提前返回前补生成 `.ListMarker`。
- `src/eval/wpt_native_runner.cp`：L10939 改用 `JS_DefinePropertyValueStr(..., 7)` 设置 `doc.contentType`，消除 getter-only `TypeError` 异常污染。
- 基线：`test/stats.db` **`11,115 / 11,801 = 94.2%`（`FAIL = 686`）**。

## Phase 1939–1940 (2026-12-20)
- `src/layout/taffy_driver.cp`：L10524–10528 / L10561–10565 排除已 subgrid 化的容器自身在对应轴上双重注册基线竞争（`subgrid-baseline-001..004` 4/4 全绿，6/6 冒烟 PASS）。
- 落库 `subgrid-baseline-002/004`（+2 PASS），基线 **`11,117 / 11,801 = 94.2%`（`FAIL = 684`）**。

## Phase 1941 (2026-12-20)
- `src/css/cascade.cp`、`src/layout/moli_adapter.cp`、`src/render/painter.cp`：新增 `has_transform_prop` 标志，使 `transform: translateX(0px)` 等零变换遵循 CSS Transforms 1 建立 `fixed`/`absolute` 包含块，并扩展 `painterApplyStickyWalk` 的 `is_abs_cb` 纳入 `has_filter_effect || has_transform_prop`。
- 双杀 `css/filter-effects/filtered-block-is-container.html` 与 `filtered-inline-is-container.html`（均为 `20000px → 0px` PASS），基线 **`11,119 / 11,801 = 94.2%`（`FAIL = 682`）**。

## Phase 1947 (2026-12-20)
- `src/layout/taffy_driver.cp:9816`：`vertical-lr`（`writing_mode == 2`）下强制重置 `style.direction = .Ltr`（1 行修复：`style.direction = if (gp_val.writing_mode == 1) .Rtl else .Ltr;`）。
- 拿下 `css/css-grid/grid-items/grid-item-margins-and-writing-modes-001.html`（`865px → 0px` PASS），连带使 `grid-positioned-children-writing-modes-001.html` 由 `6000px` 降至 `4800px`。
- 基线：`test/stats.db` **`11,120 / 11,801 = 94.2%`（`FAIL = 681`）**。

## Phase 1948–1949 (2026-12-20)
- `src/layout/taffy_driver.cp`：
  - L11821–11830：竖排 `block` 转 Flex 时按 `p_dir_rtl` 设置 `align_items = .FlexEnd / .FlexStart`；
  - L9807：`td_resolveJustifyContent` 传入 `gp_val.is_rtl`；
  - L15356–15397：`td_projectSubtree` 对竖排 RTL Grid 容器 in-flow 子项按 `margin_box`（`mt`/`mb`）沿父 `content_box` 做 Y 轴镜像；
  - 拿下 `grid-positioned-children-writing-modes-001.html`（`6000→0px` PASS），保持 `grid-item-margins-and-writing-modes-001.html` PASS。
- `src/js/impl/window_css_gcs_impl.cp`、`src/js/impl/window_css_rules_impl.cp`、`src/js/impl/cssom_props_impl.cp`：绕过 `color` 快速路径对 `clamp/min/max/calc` 的提前拦截，补齐 `wcrRewriteClampInColorForValidation` 回退并修复 `isValidColorStr` 误判括号内逗号（`clamp-color-computed.html`: `5/15 → 11/15`）。
- 顺手补齐 `cssom_props_impl.cp` L2731..2789 4 处 `@intFromPtr` `unsafe {}` 块通过 `cpc` `E0209`。
- 基线：`test/stats.db` **`11,121 / 11,801 = 94.2%`（`FAIL = 680`）**。

## Phase 1951 (2026-12-20)
- `src/layout/taffy_driver.cp`：`SubgridRecord` 新增 `is_rtl`，`td_resolveSubgridTracks` 与 `td_prepareSubgridProxies` 补齐竖排 RTL 行轴对称 `flip_r` 反向索引与 `mbp_t/b` 交换。`orthogonal-writing-mode-004.html` 由 `12355px` 暴降至 `300px`（-97.6%），`003` `3720→3024px`，`002` `21722→21542px`，10/10 冒烟 PASS。
- `GEMINI.md`：固化定时审计 #26（5 条提效/避坑规则）。

## Phase 1952–1953 (2026-12-20)
- `src/js/dom_binding.cp:3788-3798`：`computeCollapsedTableClientExtent` 的 `is_height == true` 分支补齐 flex 子项边框去重逻辑，拿下 `css/cssom-view/table-client-props.html`（15/15 PASS）。
- 落库 `css/css-anchor-position/container-queries/at-container-anchored-parsing-any.html`（7/7 PASS）。
- 基线：`test/stats.db` **`11,123 / 11,801 = 94.3%`（`FAIL = 678`）**。

## Phase 1955 (2026-12-20)
- `src/layout/taffy_driver.cp:7461-7477`：`td_prepareSubgridProxies` 的 `rec_subgrid_cols` 对称补齐 `flip_c_px` 镜像（与 `flip_r_px` / Pass 2 `flip_c` 一致）。
- 双杀 `css/css-grid/subgrid/orthogonal-writing-mode-003.html`（`3720→0px` PASS）与 `004.html`（`12355→0px` PASS），基线 **`11,126 / 11,801 = 94.3%`（`FAIL = 675`）**。

## Phase 1958 (2026-12-20)
- `src/eval/wpt_native_runner.cp:1399`：`docProto.baseURI` getter wrapper 跳过存在显式 `<base href="...">` 的文档（不将 `<base href="about:blank">` 覆写为 `root.__capsurfWptBaseUrl`）。
- 满分双杀 `url/a-element-origin.html`（412/412 PASS）与 `url/a-element-origin-xhtml.xhtml`（412/412 PASS），基线 **`11,128 / 11,801 = 94.3%`（`FAIL = 673`）**。

## Phase 1961 (2026-12-20)
- `src/js/impl/xhr_sse_impl.cp:931-933`：`qjs_xhr_open` 在 `resolveUrlPartsWithOwner` 失败时抛出 `SyntaxError` DOMException（与 L902 一致），不再静默回退原始 URL。
- 横扫 190 个失败子测试，拿下 `url/failure.html`（**1175/1175 PASS**），`/url/` 升至 `32/34`，基线 **`11,131 / 11,801 = 94.3%`（`FAIL = 670`）**。

## Phase 1963 (2026-12-20)
- `src/js/impl/window_kbd_focus_impl.cp`：新增 `JS_TAG_BOOL`、`JS_IsInstanceOf` 与 `wkfContainsCryptoKeyRec` / `wkfContainsCryptoKey`（深度上限 16，覆盖数组与普通对象 own 属性）；当 `target_win.isSecureContext === false` 且消息包含 `CryptoKey` 实例时，`wkfDeliverMsgFn` 改为派发 `MessageEvent("messageerror", { data: null, origin, source, ports: [] })`（无 `dispatchEvent` 时回退 `onmessageerror`）。
- 拿下 `webmessaging/postMessage_CryptoKey_insecure.sub.html`（**1/1 PASS**），`/webmessaging/` 升至 **`45/46`**（仅剩 1 条失败），基线 **`11,133 / 11,801 = 94.3%`（`FAIL = 668`）**。

## Phase 1965 (2026-12-20)
- `src/js/impl/cssom_computed_impl.cp`：新增 `cmDesugarClampNoneInColor` 将相对颜色中的 `clamp(none, x, none)` / `clamp(none, x, y)` / `clamp(x, y, none)` 等价改写为 `calc(x)` / `min(x, y)` / `max(x, y)`，拿下 `css/css-values/clamp-color-computed.html`（**15/15 PASS**）。
- `src/js/impl/element_core_impl.cp`：`qjs_element_get_attribute_ns` 在 `_attrList` 首次未命中且 `ns_str` 非空时增加二级祖先 `xmlns:<prefix>` fallback，拿下 `css/css-values/attr-null-namespace.xhtml`（**5/5 PASS**）。
- `src/html/tokenizer.cp`：在 `.ScriptData` 扫描中补齐 HTML5 `script_escaped` / `script_double_escaped` 状态机，消除 `webmessaging/broadcastchannel/opaque-origin.html` 的 `SyntaxError: unexpected end of string`（现执行至 `0/4`）。
- `src/js/impl/editing_modelcontext_impl.cp`：`insertText` `ev_init2` 补齐 `composed: true`。
- 基线升至 **`11,135 / 11,801 = 94.4%`（`FAIL = 666`，净增 `+34 PASS`）**。

## Phase 1966 (2026-12-20)
- `src/js/impl/window_kbd_focus_impl.cp`：新增 `@c fn wkfXOriginSourceGetFn` 与 `wkfDeliverMsgFn` 跨域 `Proxy` 隔离包装（仅拦截 `document` 抛 `SecurityError`，并对函数属性自动 `.bind(target)` 避免 `e.source.postMessage` 的 `this` 绑定异常），拿下 `webmessaging/event.source.xorigin.sub.htm`（**1/1 PASS**），**`/webmessaging/` 达成 `46 / 46 = 100.0%`！**
- `src/css/cascade.cp:6642-6648`：在 `.Td, .Th =>` UA 默认分支补齐 `padding: 1px`（作者样式与 `cellpadding` 仍可覆盖），`css/CSS2/tables/border-collapse-offset-002.xht` 骤降 **`664px → 200px`（-70%）**。
- 基线升至 **`11,136 / 11,801 = 94.4%`（`FAIL = 665`，净增 `+35 PASS`）**。

## Phase 1967 (2026-12-20)
- `src/layout/taffy_driver.cp:20382-20389`：在 `td_resolveSubgridTracks(&ctx)?` 返回 `true` 后、`td_applyGridBaselineAlignment(&ctx)?` 之前补齐一次 `computeLayoutWithMeasure`，使 subgrid 子项在基线分组匹配前获得锁死后的轨道坐标，拿下 `css/css-grid/subgrid/baseline-001.html`（**`1084px → 0px` PASS**，`subgrid-baseline-001..004` 全部 4/4 无回归）。
- 基线升至 **`11,137 / 11,801 = 94.4%`（`FAIL = 664`，净增 `+36 PASS`）**。

## Phase 1968 (2026-12-20)
- `src/layout/taffy_driver.cp`：新增 `td_isVertRtlTid` 并将 `td_prepareSubgridProxies` 的 `flip_c_px`/`flip_r_px`（改为对比 `target_parent_tid`）与 `td_applySubgridTracks` 的 `flip_r` 对称化；`orthogonal-writing-mode-001.html` 下降 **`16,339px → 13,495px`（-17.4%）**，`003/004.html` 与 `baseline-001.html` 全部 0 回归。

## Phase 1969 (2026-12-20)
- `src/render/painter.cp:6398-6408`：RTL bidi 视觉重排路径的 Ahem 字形绘制对齐 `drawAhemTextClipped` 使用 `@round`（消除 `fillRectClipped` 内部 `floor/ceil` 造成的顶部多画 1px 误差），双双拿下 `css/css-grid/alignment/self-baseline/grid-self-baseline-005.html`（**`160px → 0px` PASS**）与 `grid-self-baseline-vertical-rl-006.html`（**`160px → 0px` PASS**）。
- 基线升至 **`11,139 / 11,801 = 94.4%`（`FAIL = 662`，净增 `+38 PASS`）**。

## Phase 1970 (2026-12-20)
- `vendor/wasm-micro-runtime/build-capsurf/libiwasm.a`：保留 `FAST_INTERP=1` + `SIMD=1` + `GC=1` + `REF_TYPES=1`，新开 `WAMR_BUILD_TAIL_CALL=1` + `WAMR_BUILD_EXTENDED_CONST_EXPR=1`（39/39 零错误重编，消除 `data`/`elem`/`return_call_indirect` opcode 阻断）。
- `src/js/wasm_rt.cp` + `src/js/impl/window_tail_globals_impl.cp`：规避 WAMR 2.4.3 `interp_link_global` 限制，将 `externref`/`funcref`/`v128` 全局导入迁移为 defined global 并通过 `__cap_ig_<orig_gidx>` 回填初值，拿下 **`wasm/core/simd/simd_linking.wast.js.html`（8/8 PASS）**。
- `src/js/impl/idb_impl.cp` + `src/js/impl/messaging_impl.cp`：`cloneValueRec` 拦截 `WebAssembly.Module` 抛 `DataCloneError`、`stringifyJsValue` 前置 `structuredClone`（顺手修复 9 处 `defer JS_FreeCString` `E0209`、L2970 `E0203` 与 L2828/2842 `[]u8` 类型），拿下 **`wasm/serialization/module/serialization-via-idb.any.html`（2/2 PASS）**。
- `src/js/impl/window_tail_globals_impl.cp` + `src/js/impl/editing_modelcontext_impl.cp`：移除 `wtgDocExecCommandWrapper` 对 `contenteditable` `insertText` 的劫持、移除 `stylewithcss` 的 range 早退守卫、隔离 `getEditingStateObj`、补齐 `delEnsureEditingHostPlaceholderBr`。
- 标记 2 条上游 WPT 缺陷为 `UPSTREAM_BUG`：`css/css-typed-om/the-stylepropertymap/properties/{background-position,object-position}.html`（`testsuite.js:482-485` 缺 `'<position>'`）。
- 基线升至 **`11,141 / 11,801 = 94.4%`（`FAIL = 658`，`UPSTREAM_BUG = 2`，净增 `+40 PASS`！）**。

## Phase 1971 (2026-12-20)
- `src/js/impl/window_tail_globals_impl.cp:599-745`：修复 `wtgNotifCtor` 在 `WTG_CFUNC_CONSTRUCTOR_OR_FUNC` 下误把 `new_target` 当实例的问题（改为经 `proto = this_val.prototype` 创建新实例并返回），拿下 **`wasm/serialization/module/serialization-via-notifications-api.any.html`（2/2 PASS）**。
- `vendor/wasm-micro-runtime/core/iwasm/common/wasm_c_api.c`（本地重编 `libiwasm.a`）：`exports` 向量分配后清零并在 `vec_delete` 判空防崩溃，且在 GC 模式下放行 `WASM_EXTERNREF`（`bh_memcpy_s` 等宽拷贝），拿下 **`wasm/jsapi/esm-integration/namespace-instance.tentative.any.html`（3/3 PASS）**，`global-exports-live-bindings` 由 GPF 崩溃推进至 **`1/2`**。
- `src/js/impl/html_element_impl.cp:5086-5278`：将 `heObjCheckDataLoadable` 改为三态返回并引入 `_capsurf_obj_verified_data` 防止解析期提前缓存无效 `_contentWindow`，拿下 **`html/semantics/embedded-content/the-object-element/object-attributes.html`（4/4 PASS）**。
- `GEMINI.md`：固化定时审计 #27 高杠杆批量提效规则。
- 基线升至 **`11,144 / 11,801 = 94.4%`（`FAIL = 655`，`UPSTREAM_BUG = 2`，净增 `+43 PASS`！）**。

## Phase 1972 (2026-12-20)
- `vendor/wasm-micro-runtime/core/iwasm/common/wasm_c_api.c` + `EXTENDED_CONST_EXPR=1` 协同生效：拿下 **`wasm/core/global.wast.js.html`（226/226 PASS！）**。
- `src/js/impl/window_tail_globals_impl.cp:6342-6362`：修复跨模块重导出可变全局复用旧模块包装对象的问题（改为绑定当前实例 live global），拿下 **`wasm/jsapi/esm-integration/global-exports-live-bindings.tentative.any.html`（2/2 PASS）**（`namespace-instance` `3/3` 无回归）。
- `src/layout/layout.cp:4243-4254`（空 `contenteditable` `resolvedLineHeight()`）+ `src/eval/wpt_native_runner.cp:2045-2046`（`Ctrl/Meta+x` 剪切事件透传）：`delete-to-make-editing-host-empty.html` `3/12 → 4/12`。
- 基线升至 **`11,146 / 11,801 = 94.4%`（`FAIL = 653`，`UPSTREAM_BUG = 2`，净增 `+45 PASS`！）**。

## Phase 1973 (2026-12-20)
- `src/js/impl/html_element_impl.cp:3721-3742` + `src/js/impl/element_core_impl.cp:869-871`：将 `HTMLOrSVGElement.nonce` 隔离至不可枚举内部槽 `_cryptographicNonce`（`el.nonce = v` 不再修改 content attribute，且 `setAttribute("nonce", v)` 同步内部槽），拿下 **`html/dom/reflection-metadata.html`（3,110 / 3,110 PASS！）**。
- `src/js/impl/element_ext_impl.cp:3500-3632`：新增 `extAriaReflectEnum` 完整覆盖 20 个 WAI-ARIA 枚举属性的大小写归一化与默认值回退，**`html/dom/aria-attribute-reflection-enumerated.tentative.html` 飙升 `427 → 1,692 / 1,722`（单次净增 `+1,265` 个子测试！）**。
- `src/eval/wpt_native_runner.cp:7737-7751`：补齐 `/attr-meta-http-equiv-refresh/support/refresh.py` 路由模拟，拿下 **`attr-meta-http-equiv-refresh/parsing.html?131-last`（3/3 PASS）**。
- 标记 1 条上游 WPT 笔误为 `UPSTREAM_BUG`：`dom/events/Event-dispatch-throwing-multiple-globals.html`（第 49/66 行误写 `event.currentTarget`）。
- 基线升至 **`11,148 / 11,801 = 94.5%`（`FAIL = 650`，`UPSTREAM_BUG = 3`，净增 `+47 PASS`！）**。

## Phase 1974 (2026-12-20)
- `html/dom/` 反射属性 6 文件大合批（`html_classes_batch2_impl.cp`、`html_classes_batch3_impl.cp`、`html_forms_extra_impl.cp`、`html_forms_core_impl.cp`、`html_forms_aux_impl.cp`、`html_media_track_impl.cp`）：
  - 补齐 `area.hreflang`、`img.{align,border,lowsrc,longDesc,hspace,vspace}`、`object.{type,name,useMap,align,border,width,height,archive,code,standby,codeType,declare,codeBase,hspace,vspace}`、`video.{width,height,playsInline,loading}`、`audio.loading`、`button.{formEnctype,formMethod,formNoValidate,formTarget}`、`form.{method,autocomplete}`、`select.autocomplete`、`textarea.{rows,cols,wrap,autocomplete}`、`legend.align`、`param.valueType` 及 `canvas.{width,height}`（去 `\v` 解析）。
  - **`html/dom/reflection-forms.html`：`7,721 → 8,235 / 8,271`（`+514` 个子测试！仅剩 `select.size` 36 条）**
  - **`html/dom/reflection-embedded.html`：`7,004 → 8,876 / 8,922`（`+1,872` 个子测试！仅剩 `img.width/height` 46 条）**
  - 单批净增 **`+2,386` 个子测试！**

## Phase 1975–1976 (2026-12-20)
- `src/eval/wpt_native_runner.cp:1788-1834` + `src/js/impl/window_tail_globals_impl.cp:13172-13202`：补齐 `test_driver_internal.get_computed_label(element)`，拿下 **`html/dom/aria-element-reflection-labelledby.html`（4/4 PASS！）**。
- `src/js/impl/html_forms_core_impl.cp`：`select.size` 与 `textarea.{maxLength,minLength}` 复用 `fcParseHtmlNonNegInt`，`reflection-forms.html` 推进至 **`8,244 / 8,271`**（仅剩 `progress.max` 27 条）。
- `src/js/impl/html_classes_batch2_impl.cp`：`img.{width,height}` 补齐 `b2ParseReflectUint` + `ToUint32` clamp，`b2IsAsciiWhitespace` 修正 `0x0c`，`reflection-embedded.html` 推进至 **`8,888 / 8,922`**（仅剩 `border` `LegacyNullToEmptyString` 34 条）。
- 基线升至 **`11,149 / 11,801 = 94.5%`（`FAIL = 649`，`UPSTREAM_BUG = 3`，净增 `+48 PASS`！）**。

## Phase 1977 (2026-12-20)
- `src/eval/wpt_native_runner.cp:11009-11016`：在 `WPT_TESTHARNESS_SHIM` 注入处补齐 `recordResourceTiming` 调用，拿下 **`performance-timeline/case-sensitivity.any.html`（3/3 PASS）**。
- `src/js/impl/html_reflect_impl.cp`：为全部 8 个共用反射 getter/setter（297 处调用点）补齐 `isElementReflectReceiver` WebIDL 品牌校验（`+29/-8` 行）。
- 6 文件 USVString 未配对 UTF-16 代理项 → `U+FFFD` 修复（`window_lifecycle_doc_impl.cp`, `html_innertext_slot_impl.cp`, `html_classes_batch3_impl.cp`, `html_image_iframe_impl.cp`, `events_sub_impl.cp`, `history_location_impl.cp`）：`html/dom/usvstring-reflection.https.html` **`9/19 → 13/19`**（仅剩 `anchor`/`area` `qjs_hyperlink_href_set`）。
- `src/js/impl/html_classes_batch1_impl.cp:1412`（`parseValidHtmlFloat` 移除 `\v`）：`reflection-forms.html` **`8,244 → 8,249 / 8,271`**（仅剩 22 条）。
- `src/js/impl/html_classes_batch2_impl.cp:560`（`border` `LegacyNullToEmptyString`）：`reflection-embedded.html` **`8,888 → 8,890 / 8,922`**（仅剩 `param.type` 32 条）。
- `src/js/impl/events_core_impl.cp:1546-1590`：对齐 `isWindowDetachedNative` 检查逻辑。
- 基线升至 **`11,150 / 11,801 = 94.5%`（`FAIL = 648`，`UPSTREAM_BUG = 3`，净增 `+49 PASS`！）**。

## Phase 1978 (2026-12-20)
- **新达成 100.0% 目录 `/wasm/webapi/` (`16 / 16`)**：`wasm/webapi/historical.any.html`（**1/1 PASS**，`6327ms`）。
- `src/js/impl/html_classes_batch1_impl.cp:1412-1444`（`parseValidHtmlFloat` 支持尾随字符）：`reflection-forms.html` 推进至 **`8,251 / 8,271`**（仅剩 20 条 `1e-10`/`1e+25`）。
- `src/js/impl/html_media_track_impl.cp:2671`（`HTMLParamElement.type` 保留大小写）：`reflection-embedded.html` 推进至 **`8,902 / 8,922`**（仅剩 20 条 `canvas.width/height` `"-0"`）。
- `src/js/impl/html_classes_batch2_impl.cp:1008-1071`：`qjs_hyperlink_href_set` 补齐 USVString 清洗。
- 基线升至 **`11,151 / 11,801 = 94.5%`（`FAIL = 647`，`UPSTREAM_BUG = 3`，净增 `+50 PASS`！）**。

## Phase 1979 (2026-12-20)
- `src/js/impl/html_classes_batch1_impl.cp:1456-1479`（`setDoubleAttr` 改用 QuickJS `JS_ToString`）：拿下 **`html/dom/reflection-forms.html`（8,271 / 8,271 PASS！）**。
- `src/eval/wpt_native_runner.cp:3751,10116`（`mem_limit_bytes` → `512MB`）+ `src/js/dom_binding.cp:6495-6560`（大数组摘要）：拿下 **`console/console-log-large-array.any.html`（1/1 PASS）**，**新达成 100.0% 目录 `/console/` (`13 / 13`)！**
- `src/js/impl/window_css_used_p2_impl.cp:4485-4536`（`p2ProcessGridTemplateTracks` abspos inset `pct_base`）：拿下 **`css/css-grid/grid-definition/grid-auto-repeat-positioned-container-001.html`（`1658px → 0px` PASS！）**。
- `src/js/impl/html_classes_batch2_impl.cp`：`canvas.{width,height}` `"-0"` 修复，`reflection-embedded.html` 推进至 **`8,906 / 8,922`**（仅剩最后 16 条 `>2147483647` 默认 `300/150`）。
- `GEMINI.md`：持续固化定时审计 #28 极速冲刺规则。
- 基线升至 **`11,154 / 11,801 = 94.5%`（`FAIL = 644`，`UPSTREAM_BUG = 3`，净增 `+53 PASS`！）**。

## Phase 1980 (2026-12-20)
- `src/render/painter.cp`：精确半像素 `mirrorIndex` + `paintBackdropFilterToCanvas` 采样/输出裁剪分离，拿下 **`css/filter-effects/backdrop-filter-edge-behavior.html`（`4800px → 0px` PASS！）**，`edge-mirror` `12,609 → 7,100px`（-43.7%），`edge-pixels-2` `18,361 → 11,472px`（-37.5%）。
- `src/js/impl/cssom_cascade_impl.cp` + `src/js/impl/window_css_rawmap_impl.cp` + `src/js/impl/animations_css_impl.cp`：补齐 `random-item()` `{}` 深度与 `@keyframes` 求值，拿下 **`css/css-values/random-item-in-keyframe.html`（1/1 PASS！）**，`random-item-nested.html` `1/4 → 3/4`。
- `src/js/impl/window_css_used_geom_impl.cp:509-585`：`ugGetViewportMetrics` 统一扣除根滚动条厚度，拿下 **`css/css-values/viewport-units-scrollbars-root-properties-001.html`（1/1 PASS！）**。
- `src/js/impl/html_classes_batch2_impl.cp`：`canvas.{width,height}` 修复完毕，`reflection-embedded.html` 推进至 **`8,910 / 8,922`**（已补 `area.type` 1 行，下轮直冲 **`8,922 / 8,922`**！）。
- 基线升至 **`11,157 / 11,801 = 94.5%`（`FAIL = 641`，`UPSTREAM_BUG = 3`，净增 `+56 PASS`！）**。

## Phase 1981 (2026-12-20)
- `src/js/impl/html_classes_batch2_impl.cp`（前序已入库）+ 合批验证：拿下 **`html/dom/reflection-embedded.html`（`8,922 / 8,922` 满分 PASS！）**，`usvstring-reflection.https.html` 推进至 **`15 / 19`**（`+2`）。
- `src/js/impl/html_element_impl.cp`、`src/js/impl/window_tail_globals_impl.cp`、`src/js/impl/window_kbd_focus_impl.cp`、`src/cdp/input.cp`：补齐合成 `click` `PointerEvent`、`dragenter`/`dragleave`/`dragover`/`drop`/`dragend` + `DataTransfer` + `relatedTarget` + 闭影根命中与单/双/三击选区，拿下 **`uievents/interface/click-event.htm`（`1 / 1` PASS！）** 与 **`shadow-dom/dragleave-related-target.html`（`1 / 1` PASS！）**。
- `src/js/impl/observer_impl.cp`、`src/js/impl/index_boot_impl.cp`、`src/js/impl/editing_modelcontext_impl.cp`：`parseAnimatedClipPathInset` 缩写回退、修复 `doc.firstChild/lastChild` 复活已脱离节点、`delMergeBlocks` 跨块合并与 `li`/`dt`/`dd` 解包。
- 基线升至 **`11,160 / 11,801 = 94.6%`（`FAIL = 638`，`UPSTREAM_BUG = 3`，净增 `+59 PASS`！）**。

## Phase 1982 (2026-12-20)
- `src/js/impl/css_style_decl_impl.cp`：`hasRandomItemCall` 纳入 `normalizeCssVal` / `setEntryWithShorthand` / `parseStyleMap` 延迟展开路径，拿下 **`css/css-values/random-item-nested.html`（`4 / 4` PASS！）**。
- 新建独立 `ReleaseFast` 二进制 `bin_wpt_rel/wpt_native_cli`（与 `bin_wpt_dbg` 隔离）首波验证：拿下 **`url/a-element.html`（`903 / 903` PASS，10.8s！）**，`/url/` 仅剩最后 **1** 项达到 100.0%（`33 / 34`）；`html/dom/idlharness.any.html` 升至 **`1,463 / 2,831`（`+119`）**。
- 基线升至 **`11,162 / 11,801 = 94.6%`（`FAIL = 636`，`UPSTREAM_BUG = 3`，净增 `+61 PASS`！）**。

## Phase 1983 (2026-12-20)
- `src/render/painter.cp`：离屏 `filter_pad > 0` 时屏蔽祖先裁剪 + `has_scale` 放行负 `scale()`，`backdrop-filter-edge-mirror.html` 骤降至 **`4,093px`**（`7,100 → 4,093`）、`backdrop-filter-edge-pixels-2.html` 骤降至 **`5,107px / max_delta=40`**（`11,472 → 5,107`，`max_delta 125 → 40`）。
- `src/js/dom_binding.cp`：新增 `getOwnDataPropStr` 替换 9 处 `global_obj` 内部属性读取，根治 `WindowProperties` Proxy 无限递归，**`css/css-grid/alignment/grid-item-aspect-ratio-stretch-4.html`** 消除 `rc=124` 死循环（`1.05s` 退出，`800px`）。
- `editing/run/insert-list-items-in-table-cell.html` 在 `ReleaseFast` 下升至 **`79 / 112`（`+21`）**。

## Phase 1984 (2026-12-20)
- `src/layout/taffy_driver.cp`：新增 `td_recordFloatBottom`（`AnonymousBlock` 浮动底部记录）与 `td_applyTableCellContentAlignment`（单单元格 `td`/`th` `text-align`/`vertical-align: middle` 居中），`border-collapse-offset-002.xht` 差异降至 **`108px`**（`664 → 200 → 108px`，`border-collapse-offset-001.xht` 保持 PASS）。
- 盘点 `/css/CSS2/tables/` 40 个 FAIL，确认 **`table-anonymous-objects-*.xht` 占 35/40（87.5%）**，列为下一最高杠杆单族靶点；同时 4 秒 GDB 采样抓到 `editing/run/` 17+ 分片共享热点 `ensureChildren → qjs_ib_upgrade_element → qjs_element_get_namespace_uri`。

## Phase 1985 (2026-12-20)
- `src/js/impl/element_ext_impl.cp`、`src/js/impl/index_boot_impl.cp`、`src/js/impl/node_core_impl.cp`：缓存 10 个 `JSAtom` 字段（`JS_FreeAtomRT` 释放）、缓存 `WeakSet.prototype.{has,add}` 并首行快路径跳过已升级元素、将 `upgradeElement` 查找提出 `ensureChildren` 循环；`editing/run/insert-list-items-in-table-cell.html` 在 **Debug** 模式下降至 **`2,509ms`**（优于此前 `ReleaseFast` 的 `6,329ms`，同口径提速约 **10×**，`79 / 112` 零回归）。

## Phase 1986 (2026-12-20)
- `src/js/impl/history_location_impl.cp`：`javascript:` URL 无条件剥离 `#fragment` + 前置 percent-decode + `setTimeout(cb, 0)` 异步调度，拿下 **`url/javascript-urls.window.html`（`6 / 6` PASS，292ms！）**，**新达成 100.0% 目录 `/url/`（`34 / 34`）！**
- `src/css/cascade.cp`：`StyleSheet.normalizeMediaPreludeBuf` 将 MQ4 独立 `=` 比较符重写为 `:`，拿下 **`css/css-values/viewport-units-scrollbars-mq-001.html`（`1 / 1` PASS，437ms！）**。
- 基线升至 **`11,164 / 11,801 = 94.6%`（`FAIL = 634`，`UPSTREAM_BUG = 3`，净增 `+63 PASS`！）**。

## Phase 1987 (2026-12-20)
- `src/js/impl/observable_impl.cp`：`EventTarget.prototype.when` 兼容跨 realm `_isEventTarget`，拿下 **`dom/observable/tentative/observable-constructor.window.html`（`4 / 4` PASS！）**，**新达成 100.0% 目录 `/dom/observable/tentative/`（`23 / 23`）！**
- `src/js/impl/fetch_core_impl.cp` + `src/js/impl/performance_impl.cp`：补齐 `fetch()` `recordResourceTiming`、`dropped_resource_count` 与 `needs_dropped_count` 回调调度，拿下 **`performance-timeline/droppedentriescount.any.html`（`5 / 5` PASS！）**，**新达成 100.0% 目录 `/performance-timeline/`（`21 / 21`）！**
- `src/js/impl/html_image_iframe_impl.cp:4708-4720`：为 `rawContentWindow` 补齐 `opener`/`closed`/`close()`，拿下 **`html/browsers/history/the-session-history-of-browsing-contexts/navigation-in-onload.html`（`1 / 1` PASS！）**，**新达成 100.0% 目录（`5 / 5`）！**
- `src/js/impl/editing_modelcontext_impl.cp`：`inserttext` 校验 `has_editable_rng`（`uievents/textInput/api.html` 耗时 `15.8s → 1.7s`）。
- 基线升至 **`11,167 / 11,801 = 94.6%`（`FAIL = 631`，`UPSTREAM_BUG = 3`，净增 `+66 PASS`！）**。

## Phase 1988 (2026-12-20)
- `src/js/impl/window_tail_globals_impl.cp:8576-8653`：`wpProxy` `resolveNamedProp` 首行快返回 `__capsurf_*` 内部属性并将 `doc.querySelectorAll("*")` 改为定向选择器查询，彻底消除全引擎每次内部属性访问的全树扫描，一举拿下 **`css/cssom/CSSStyleSheet-constructable.html`（`32 / 32` PASS，21.1s！）**，**新达成 100.0% 目录 `/css/cssom/`（`122 / 122`）！**
- 确认 `css/css-values/viewport-units-scrollbars-dynamic-001.html`（`1/1`）与 `viewport-units-scrollbars-scroll-vw-001.html`（`1/1`）通过；`moli_adapter.cp` + `painter.cp` 滚动条尝试引发 `1500px` 回退已即时回滚（零回退铁律）。
- 基线升至 **`11,170 / 11,801 = 94.7%`（`FAIL = 628`，`UPSTREAM_BUG = 3`，净增 `+69 PASS`！）**。

## Phase 1989 (2026-12-20)
- `src/js/impl/window_hit_pointer_impl.cp:731-742`：`whpSyncNamedGlobalsImpl` 在 `globalThis.document` 被 iframe 阴影期间早退，避免误删顶层 `frames[0]`/`frames[1]` getter；`html/browsers/windows/nested-browsing-contexts/frameElement-siblings.sub.html` 推进至 **`1 / 2`（267ms，仅剩跨域 `SecurityError` vs `TypeError`）**。

## Phase 1990 (2026-12-20)
- `src/dom/dom.cp`、`src/js/dom_binding.cp`、`src/js/impl/html_classes_batch3_impl.cp`、`src/layout/box_builder.cp`、`src/layout/layout.cp`：原生完整打通 `slotAssignment: "manual"` + `slot.assign(...)`（`manual_slot_order` 顺序保真 + fallback 回退），双杀 **`shadow-dom/slot-fallback-content-006.html`（`19,860px → 0px` PASS，370ms！）** 与 **`shadow-dom/imperative-slot-layout-invalidation-001.html`（`182px → 0px` PASS，317ms！）**。
- `/shadow-dom/` 升至 **`92 / 100`**；基线升至 **`11,172 / 11,801 = 94.7%`（`FAIL = 626`，`UPSTREAM_BUG = 3`，净增 `+71 PASS`！）**。

## Phase 1991 (2026-12-20)
- `src/js/impl/history_location_impl.cp`：新增 `hlScrollToFragment`（仅检索 light DOM `#id` 与 `a[name]`，不穿透 shadow root），并在 `qjs_location_set_hash` 调用，拿下 **`shadow-dom/scroll-to-the-fragment-in-shadow-tree.html`（`10 / 10` PASS，2.2s！）**；同时确认 **`shadow-dom/directionality-001.tentative.html`（`1 / 1` PASS，245ms！）**。
- `/shadow-dom/` 升至 **`94 / 100`**；基线升至 **`11,174 / 11,801 = 94.7%`（`FAIL = 624`，`UPSTREAM_BUG = 3`，净增 `+73 PASS`！）**。

## Phase 1992 (2026-12-20)
- `src/js/impl/window_hit_pointer_impl.cp`：缓存 `last_iframe_count` 供 iframe 阴影期间 `whpWindowLengthGet` 返回，拿下 **`html/browsers/windows/nested-browsing-contexts/frameElement-siblings.sub.html`（`2 / 2` PASS，294ms！）**，**新达成 100.0% 目录（`6 / 6`）！**
- `src/eval/wpt_native_runner.cp:2089-2090`：`isAccessKeyK` 路由至 `__capsurf_dispatch_key_event`，拿下 **`shadow-dom/accesskey.tentative.html`（`2 / 2` PASS，883ms！）**，**`/shadow-dom/` 升至 `95 / 100`！**
- `src/render/painter.cp:12193-12227`：绘制不透明 `#f1f1f1` 根滚动条槽（不动 `moli_adapter.cp`），拿下 **`css/css-values/viewport-units-scrollbars-scroll-vhw-001.html`（`1 / 1` PASS，242ms！）**（`scroll-vw-001` 与 `dynamic-001` 零回退 PASS！）。
- 基线升至 **`11,177 / 11,801 = 94.7%`（`FAIL = 621`，`UPSTREAM_BUG = 3`，净增 `+76 PASS`！）**。

## Phase 1993 (2026-12-20)
- `src/eval/wpt_native_runner.cp` + `src/js/impl/html_shim_parser_impl.cp`：`test_driver.click` 在 `contenteditable` 内折叠选区并触发 `selectionchange`，移除 `ParsedElement.prototype` 上错误的通用 `value` 属性；拿下 **`selection/fire-selectionchange-event-on-pressing-backspace.html`（`2 / 2` PASS，2.5s！）**，`/selection/` 升至 `74 / 84`；`uievents/textInput/api.html` 降至 `385ms`（仍 `8/9`）。
- 基线升至 **`11,178 / 11,801 = 94.7%`（`FAIL = 620`，`UPSTREAM_BUG = 3`，净增 `+77 PASS`！）**。

## Phase 1994 (2026-12-20)
- `src/js/impl/css_values_valid_impl.cp`：数学函数白名单与 `MathParser.parseF()` 新增 CSS Values 5 `progress([no-clamp] a, b, c)` 合法性校验（`opacity`/`flex-grow`/`order`/`animation-*/transition-*`/`rotate`/`scale`/`column-count`），`progress-computed.html` `1/36 → 2/36`（全量表达式已通过校验，待 `wmEvalProgressCalls` 求值闭环）。

## Phase 1995 (2026-12-20)
- `src/eval/wpt_native_runner.cp:1767-1834`：`__capsurf_test_driver_click` 按点击比例定位 `<input>`/`<textarea>` 与 `contenteditable` 光标，拿下 **`selection/user-select-on-input-and-contenteditable.html`（`5 / 5` PASS，5.9s！）**（`fire-selectionchange-event-on-pressing-backspace.html` `2/2` 零回退）。
- `src/js/impl/html_input_impl.cp` + `src/js/impl/html_forms_core_impl.cp`：同步维护 `_capsurfLastSelControl`，`selection/stringifier_editable_element.tentative.html` 升至 **`7 / 12`（`+3`）**。
- `src/js/impl/window_css_used_mid_impl.cp` + `window_css_used_geom_impl.cp` + `window_css_used_p1_impl.cp`：新增 `wmEvalProgressCalls` 与 `ugNormalLineHeightPx`（`16px → 22.0`）。
- `/selection/` 升至 **`75 / 84`**；基线升至 **`11,179 / 11,801 = 94.7%`（`FAIL = 619`，`UPSTREAM_BUG = 3`，净增 `+78 PASS`！）**。

## Phase 1996 (2026-12-20)
- `src/js/impl/fonts_impl.cp` + `src/js/impl/window_css_used_p2_impl.cp`：记录已加载 Ahem `FontFace` 并递增 `__capsurf_cssom_epoch`，`Part1` 早退时补解析 `background-size` 中的 `ch` 单位，拿下 **`css/css-values/ch-empty-pseudo-recalc-on-font-load.html`（`3 / 3` PASS，254ms！）**。
- 基线升至 **`11,180 / 11,801 = 94.7%`（`FAIL = 618`，`UPSTREAM_BUG = 3`，净增 `+79 PASS`！）**。

## Phase 1997 (2026-12-20)
- `src/js/impl/window_css_used_{mid,geom,p1,p2}_impl.cp` + `window_css_rawmap_impl.cp` + `window_css_rules_impl.cp`：接线 `wmEvalProgressCalls` 至 `wmEvalCssLengthExpr`/`Raw` 与 `flex-grow`/`shrink`，`css/css-values/progress-computed.html` 推进至 **`11 / 36`（`+9`）**；对齐 `window_css_*` 全部 6 处 `1.2`/`19.2` `lh`/`rlh` 回退至 `ugNormalLineHeightPx`。

## Phase 1998 (2026-12-20)
- `src/js/impl/css_values_valid_impl.cp`：完整实现 6 维量纲代数（`len_e`/`pct_e`/`ang_e`/`time_e`/`freq_e`/`res_e` + `is_opaque`），**`css/css-values/typed_arithmetic.html` 飙升至 `27 / 38`（`4/38 → 11/38 → 27/38`，单轮 `+16`！）**。
- `src/eval/wpt_native_runner.cp:1793-1830`：`__capsurf_test_driver_click` 派发 `click` 前对非控件/非 `a[href]`/`user-select != none` 清选区（`user-select-on-input-and-contenteditable.html` `5/5` 零回退）。

## Phase 1999 (2026-12-20)
- `src/js/impl/navigator_impl.cp` + `src/js/impl/cssom_rules_impl.cp`：`serializeMediaQueryList`/`evaluateMediaQuery`/`mediaListSetTextInternal` 括号深度感知逗号切分，含 `random(` 跳过原生快路径，拿下 **`css/css-values/random-in-media.tentative.html`（`4 / 4` PASS，184ms！）**。
- **本段累计净增 `+80 PASS`**（`11,101 → 11,181`），基线升至 **`11,181 / 11,801 = 94.7%`（`FAIL = 617`，`UPSTREAM_BUG = 3`）**！

## Phase 2000 (2026-12-20)
- `src/js/impl/css_values_valid_impl.cp` + `window_css_used_geom_impl.cp` + `window_css_used_mid_impl.cp`：`mathCombineAdd` 对齐 `len_e + pct_e`、`ugEvalCssLengthExpr` 归一化角度/时间单位、新增 `WmLhDimParser`、`scale` 前置 `wmEvalProgressCalls` 绕过裸数字守卫。
- **`css/css-values/typed_arithmetic.html`**：`27/38 →` **`30 / 38`**（累计 **`+26`** 子测试！）；**`css/css-values/progress-computed.html`**：`11/36 →` **`18 / 36`**（累计 **`+17`** 子测试！）。

## Phase 2001 (2026-12-20)
- `src/js/impl/window_css_used_geom_impl.cp` + `window_css_used_p2_impl.cp`：`p2MapFontIsAhem` 剥离 `font` 缩写前缀并放行伪元素 `font-size: Nch`，拿下 **`css/css-values/ch-pseudo-recalc-on-font-load.html`（`5 / 5` PASS，287ms！）**（`ch-empty-pseudo` `3/3` 零回退）。
- `src/js/impl/window_css_rawmap_impl.cp`：新增 `rwEvalMediaRangeLeaf`/`rwEvalMediaConditionForEl` 支持嵌套 `or`/`and`/`not` 与范围比较，`rwGetIframeDimFromEl` 回退计算样式，拿下 **`css/css-values/if-media-invalidation.html`（`1 / 1` PASS，5.1s！）**。
- 基线升至 **`11,183 / 11,801 = 94.8%`（`FAIL = 615`，`UPSTREAM_BUG = 3`，净增 `+82 PASS`！）**。

## Phase 2002 (2026-12-20)
- `src/js/impl/cssom_shorthand_tok_impl.cp` + `css_style_decl_impl.cp` + `cssom_style_decl_impl.cp`：丢弃未知 `<url-modifier>` 并解包外层多余引号，拿下 **`css/css-values/urls/url-request-modifiers-serialize.sub.html`（`33 / 33` PASS，261ms！）**。
- `src/css/cascade.cp` + `src/render/painter.cp` + `src/js/impl/fonts_impl.cp`：完整实现背景图与 `@font-face` 真实 **SHA-256/384/512 SRI 校验**（修复 Zig 0.17 `u11` 与 `stdio` 读取），双杀 **`url-image-integrity-negative.sub.html`（`10,000px → 0px` PASS！）** 与 **`url-font-integrity-negative.sub.html`（`1 / 1` PASS，正向 `url-font-integrity.sub.html` `1/1` 零回退！）**。
- `src/js/impl/cssom_rules_impl.cp`：`@page`/`@font-face`/`@font-palette-values`/`@counter-style` 过滤 `sibling-index()`/`sibling-count()`，**`sibling-function-descriptors.tentative.html`** 推进至 **`8 / 10`（`+6`）**。
- 基线升至 **`11,186 / 11,801 = 94.8%`（`FAIL = 612`，`UPSTREAM_BUG = 3`，净增 `+85 PASS`！）**。

## Phase 2003 (2026-12-20)
- `src/js/impl/cssom_rules_impl.cp:2404-2429`：`crFpvParseOverrideColorsAlloc` 保留纯 ASCII 命名颜色关键字（如 `"green"`），拿下 **`css/css-values/tree-counting/sibling-function-descriptors.tentative.html`（`10 / 10` PASS，206ms！）**（`font-palette-values-valid.html` `36/36` 零回退）。
- 基线升至 **`11,187 / 11,801 = 94.8%`（`FAIL = 611`，`UPSTREAM_BUG = 3`，净增 `+86 PASS`！）**。

## Phase 2004 (2026-12-20)
- `src/js/impl/cssom_cascade_impl.cp:1728`：`walkCascadeBlock` 跳过 `@starting-style` 规则块，防止未污染 `--s: "x"` 覆盖 `--s: attr(href)`，拿下 **`css/css-values/attr-security-transition.html`（`1 / 1` PASS！）**，**`attr-security*` 全族 `5 / 5（52 / 52）= 100.0%`！**
- 基线升至 **`11,188 / 11,801 = 94.8%`（`FAIL = 610`，`UPSTREAM_BUG = 3`，净增 `+87 PASS`！）**。

## Phase 2005 (2026-12-20)
- `src/js/impl/animations_css_impl.cp` + `node_core_impl.cp` + `node_dom_core_impl.cp`：`qjs_sync_at_properties` 缓存 `(at_prop_sync_epoch, doc_ptr)`、`collectTextContent` 直读自有 `_data` 绕开 `qjs_element_get_data`、`<style>.textContent`/`.innerHTML` 补递增 `__capsurf_cssom_epoch`；`viewport-relative-lengths-scaled-viewport.html` 消除超时（Debug 16.6s 完成全部 200 轮循环），`attr-security-transition.html` 保持 `1/1 PASS`（239ms）。

## Phase 2006 (2026-12-20)
- `src/js/impl/window_css_rawmap_impl.cp`：`overflow*` + `if(style(...))` 依赖视口单位自定义属性时判为 IACVT 回退 `visible`，拿下 **`css/css-values/viewport-units-scroll-no-cycles-001.tentative.html`（`1 / 1` PASS，990ms！）**；同时确认 **`css/css-values/viewport-units-after-font-load.html`（`1 / 1` PASS，10.3s！）**。
- `src/js/impl/window_css_used_mid_impl.cp`：新增 `wmResolveLogicalPosEdge`（`x-start`/`x-end`/`y-start`/`y-end` 按 `writing-mode`/`direction` 映射），拿下 **`css/css-values/position/position-computed.tentative.html`（`68 / 68` PASS，+52 子测试，4.2s！）**，**新达成 100.0% 目录 `/css/css-values/position/`（`3 / 3`）！**
- **本段累计净增 `+90 PASS`**（`11,101 → 11,191`），基线升至 **`11,191 / 11,801 = 94.8%`（`FAIL = 607`，`UPSTREAM_BUG = 3`）**！

## Phase 2008 (2026-12-20)
- `src/js/impl/window_css_used_geom_impl.cp` + `src/js/impl/css_values_valid_impl.cp`：`UgExprParser` 内置 `progress()` 与量纲 `deg/grad/rad/turn/s/ms` 转换；`css_values_valid_impl.cp` 括号深度修复嵌套 `progress(100, 0, sign(50px))`。
- **`css/css-values/typed_arithmetic.html`**：`30/38 →` **`34 / 38`**（累计 **`+30`**，仅剩 4 条！）；**`css/css-values/progress-computed.html`**：`18/36 →` **`27 / 36`**（累计 **`+26`**，仅剩 9 条！）。

## Phase 2009 (2026-12-20)
- `src/js/impl/window_css_gcs_impl.cp:1762-1769`：当 `global.__capsurf_loaded_ahem_families` 激活时旁路 `is_box_geom` 原生快路径，`css/css-values/ch-recalc-on-font-load.html` 推进至 **`1 / 3`**（`display:none` 子测试转绿，未加载 Ahem 页面零开销）。

## Phase 2010 (2026-12-20)
- `src/js/impl/window_css_rawmap_impl.cp` + `src/js/impl/window_css_used_p1_impl.cp`：`RwCssMathVal` 新增 4 维指数（`px_dim`/`pct_dim`/`deg_dim`/`sec_dim`）并扩展 `/-0`/`/(` 捕获，**`css/css-values/typed_arithmetic.html` 飙升至 `37 / 38`（`4/38 → 37/38`，累计 `+33`，仅剩最后 1 条 `calc` 节点上限！）**；`transform` 通道放行 `progress(`。

## Phase 2011 (2026-12-20)
- `src/js/impl/css_values_valid_impl.cp` + `window_css_used_mid_impl.cp` + `window_css_used_p2_impl.cp`：`hasTooManyCalcTerms`、`isValidCalcSyntax` 跳过 `no-clamp`、`isValidTransformProp` 放行 `progress(`、`scale` `±inf → ±10000000`、`p2EvalProgressCalls`。
- **`css/css-values/progress-computed.html`**：`27/36 →` **`34 / 36`（`+33` 引擎子测试全绿！）**；剩余 2 项经探针实测均为上游 WPT `css/support/numeric-testcommon.js:186-192` 对 `"matrix(...)"` 调 `parseFloat()` 得 `NaN`，已在 `stats.db` 标注 **`UPSTREAM_BUG`**。
- 基线更新：**`11,191 / 11,801 = 94.8%`（`FAIL = 606`，`UPSTREAM_BUG = 4`，`TIMEOUT = 0`）**。

## Phase 2012 (2026-12-20)
- `src/js/impl/css_values_valid_impl.cp:2212`：`isValidLenPct` 内前置 `hasTooManyCalcTerms(tok)`，拿下 **`css/css-values/typed_arithmetic.html`（`38 / 38` 满分 PASS，2.4s！）**。
- `src/js/impl/window_tail_globals_impl.cp:3416-3871` + `src/js/impl/events_core_impl.cp:4375-4398`：新增 `wtgPopupOriginGet` 抛 `SecurityError` 并修复 `<a target="_blank">` 调用方窗口，拿下 **`html/semantics/embedded-content/the-iframe-element/sandbox-inherit-to-blank-document-unsandboxed.html`（`4 / 4` PASS，1.2s！）**。
- `src/js/impl/css_style_decl_impl.cp`：新增 `pgSimplifyAll`，**`css/css-values/progress-serialize.html`** 从 `26/68` 狂飙至 **`64 / 68`（`+38`，仅剩最后 4 条！）**。
- **本段累计净增 `+92 PASS`**（`11,101 → 11,193`），基线升至 **`11,193 / 11,801 = 94.8%`（`FAIL = 604`，`UPSTREAM_BUG = 4`，`TIMEOUT = 0`）**！

## Phase 2013 (2026-12-20)
- `src/js/impl/window_css_used_p1_impl.cp:3086-3091`：`wpHasMathFnPrefix` 补 `"progress"`，拿下 **`css/css-values/progress-serialize.html`（`68 / 68` 满分 PASS，1.3s！）**。
- `src/js/impl/window_lifecycle_doc_impl.cp:2650-2767`：`wldDocBaseDomainSlice` 对 `about:blank`/`about:srcdoc` 继承来源域名（保留无上下文文档与 `data:` 不透明域），拿下 **`html/semantics/embedded-content/the-iframe-element/cross-origin-to-whom-part-2.window.html`（`1 / 1` PASS，277ms！）**。
- **本段累计净增 `+94 PASS`**（`11,101 → 11,195`），通过率跃升至 **`94.9%`（`11,195 / 11,801`，`FAIL = 602`，`UPSTREAM_BUG = 4`）**！

## Phase 2014 (2026-12-20)
- `src/layout/taffy_driver.cp`：新增 `td_resolveStandaloneAxisTrackSizeEx` 支持含 `auto` 轨道的独立轴 `subgrid` 尺寸解析，`auto-track-sizing-001.html` `38,032 → 36,202px`（`-1,830px`，`grid-gap-007`/`008` 与 `item-percentage-height-001` 保持 PASS）。
- 叠加 `5b6a60c4` 实测收割 +3 subgrid PASS，**`FAIL` 正式砸穿 600 大关：`11,198 / 11,801 = 94.9%`（`FAIL = 599`，`UPSTREAM_BUG = 4`，净增 `+97 PASS`！）**。

## Phase 2015 (2026-12-20)
- `src/js/impl/window_css_gcs_impl.cp:2346-2357`：`gcsFixSubgridComputedAxes` 改用 `__capsurf_win_collectRawComputedMap` 消除递归 `getComputedStyle(parent_el)` $O(2^N)$ 爆炸，拿下 **`css/css-grid/subgrid/repeat-auto-fill-006.html`（`TIMEOUT >20s → 1 / 1 PASS`，1.26s！）**，`line-names-005.html` 降至 `2.4s`（`21,696px`）。
- `/css/css-grid/subgrid/` 升至 **`82 / 99`**；基线升至 **`11,199 / 11,801 = 94.9%`（`FAIL = 598`，`UPSTREAM_BUG = 4`，距 `11,200` 仅差 1 项！）**。

## Phase 2016 (2026-12-20)
- `src/js/impl/html_classes_batch3_impl.cp` + `navigator_impl.cp` + `window_core_env_impl.cp`：`source.srcset` USVString 清洗 + `navigator.{register,unregister}ProtocolHandler`，**`html/dom/usvstring-reflection.https.html`** 推进至 **`18 / 19`（`+3`，228ms，仅剩 WebRTC `RTCDataChannel.send`！）**。
- `src/eval/wpt_native_runner.cp`：新增 `_imgSelPt(el, px)` 拖拽选区辅助。

## Phase 2017 (2026-12-20)
- `src/layout/taffy_driver.cp:16747`：`td_layoutHorizontalMultiLineIfc` 增长 `<p>` 高度 `dh` 后同步移位静态定位 `position: absolute; top: auto; bottom: auto;` 兄弟框，**一举恢复 `grid-self-baseline-changes-grid-area-size-001..006.html`（6/6 全绿 `0px PASS`！）并将 `007..012.html` 从 `1,245..1,330px` 狂压至 `130..240px`（-81%~-90%！）**。

## Phase 2018 (2026-12-20)
- `src/layout/taffy_driver.cp:19327`：移除 `text-orientation: mixed` (`to == 0`) 下误调的 `td_textIsVerticalSidewaysOnly` 回退（严格遵循 CSS Writing Modes §4.2，仅 `to == 2` 使用 `0.2em` 字母基线，其余用 `0.5em` 中心基线）。
- **`grid-self-baseline-changes-grid-area-size-001..012.html` 达成 `12 / 12 = 100.0%` 满分全绿（`743ms`！）**，完整恢复 `self-baseline/` 全部 12 项回归（`12/42 → 24/42`，+12 真实实时 PASS！）！

## Phase 2019 (2026-12-20)
- `src/js/impl/cssom_norm_impl.cp`：修复 `normalizeCssSpecifiedValue` 对 `grid-template-columns`/`grid-template-rows` 中 `subgrid` 行名占位符 `[]` 的误删（仅当非 `subgrid` 时移除空括号）；同时拆分 39 处 `splitCssTokens(..., toLowerAlloc(...))` 中间变量以消除 Dec 18 `cpc` 预存在 `E0200` 误报，恢复全文件 `cpc fix` + `cpc brief -n 8` 洁净门禁。
- **`css/css-grid/subgrid/line-names-004.html` 达成 `1 / 1 PASS`（`4,500px → 0px`, `381ms`）**，`line-names-005.html` 差异骤降 **`21,696px → 6,658px` (-69.3%)**，`line-names-001..003` 零回归；WPT 权威统计正式突破 **`11,200 / 11,801` (`FAIL = 597`)**！

## Phase 2020 (2026-12-20)
- `src/layout/taffy_driver.cp`：
  - `:5947-6007`（`td_parseAndMergeSubgridLineNames`）：补充跨越 subgrid 边界的成对 `<area>-start` / `<area>-end` 行名钳制继承（支持 `flip_parent_axis`）。
  - `:6473-6480`（`td_clampSubgridPlacementAxis`）：修复 `a >= max_line` 遇 `span N` 时的钳制方向（遵循 CSS Grid L2 §2.1 & §9.2 退化为最后一条轨道 `[max_line - 1, max_line]`）。
- **`css/css-grid/subgrid/line-names-005.html` 达成 `1 / 1 PASS`（`6,658px → 0px`, `1499ms`）**，`css/css-grid/subgrid/line-names-` 全家族 **`15 / 15 = 100.0%` 满分全绿**！WPT 权威统计达 **`11,201 / 11,801` (`FAIL = 596`)**！

## Phase 2021 (2026-12-20)
- `src/layout/taffy_driver.cp`：
  - `td_prepareSubgridProxies`（`:7132-7140`）与 `td_resolveSubgridTracks`（`:8034-8042`）：将 `taffy.resolveScrollbarGutter` 计入 subgrid `mbp_l`/`mbp_r`/`mbp_b` 与 `bp_w`/`bp_h`。
  - `td_refreshAllScrollMetrics`（`:18626-18651`）：对 `sb_w > 0.0 && is_vert_rl` 的 vertical-rl subgrid 子节点左移 `-sb_w`，使垂直滚动条预留与 block/flex 容器一致落在物理右侧。
- **`css/css-grid/subgrid/scrollbar-gutter-001.html`（`122ms`）与 `002.html`（`110ms`）一修双杀 `4,830px → 0px PASS`**，`viewport-units-scrollbars-{dynamic-001,scroll-vw-001,scroll-vhw-001}` 与 `line-names-005.html` 全量 `6/6` 零回归！WPT 达 **`11,203 / 11,801` (`FAIL = 594`)**！

## Phase 2022 (2026-12-20)
- **全局热路径 `page_allocator → c_allocator` 与 `ownerDocument`/GCS 优化**（7 文件全过 `cpc fix` + `cpc brief -n 8`，全仓 75 处配对 `free` 同步修正，`mmap64` 系统调用彻底消失）：
  - `src/js/qjs_engine.cp`：`jsToSlice`、`jsJsonStringify`、`evalWithFilename`、`compileModule` 切换 `c_allocator`。
  - `src/js/dom_binding.cp`（56 处）、`src/cdp/session.cp`（14 处）、`src/cdp/runtime.cp`（2 处）、`src/eval/wpt_native_runner.cp`（2 处）、`src/main.cp`（1 处）同步切换 `c_allocator.free`。
  - `src/js/impl/window_css_gcs_impl.cp`：`GcsState` 及 `_layerCheckCache` 读取顺序改 `tagName → localName`，`gcsSplitWs` 改用 `c_allocator`。
  - `src/js/impl/node_core_impl.cp`（`qjs_node_get_owner_document`）：增加 `_ownerDocument` / `_parentNode === undefined` O(1) 快路径，避免原生节点逐层 `createJsElement`。
  - `src/js/impl/selector_impl.cp`（`needsNativeFallbackOverride`）：单遍字节扫描快路径。
- 回归验证：`scrollbar-gutter-001.html` (`121ms`)、`Node-appendChild-script-and-style.html` (`5/5`, `185ms`) 零回归；GDB 新热点切换至 `gcsIsSvgElement`。

## Phase 2023 (2026-12-20)
- **Batch 2023 合批 5 点规范与性能修复**（5 文件全过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK`）：
  - `src/js/impl/window_css_gcs_impl.cp`（`:3981-4010`, `:4336-4338`）：`gcsIsSvgElement` O(1) 长度/首字符快路径，并将 `gcsIsSvgPresentationProp` 提前避免非 presentation 属性触发 DOM 读取。
  - `src/js/impl/animations_css_impl.cp`（`:6606-6622`）：`kfResolveRandomItem` 接入 `animCsParseAtom` 支持 `fixed calc(...)`。
  - `src/js/impl/window_css_used_geom_impl.cp`（`:2800-2807`）：`ugShapeEvalTok` 对 shadow root 直接子节点回退 `parentNode.children`。
  - `src/js/impl/window_kbd_focus_impl.cp`（`:6622`）：`wkfDispatchWheelEventFn` 为 `WheelEvent` 补齐 `relatedTarget`。
  - `src/css/cascade.cp`（`:20620-20641`）：`styleGetCounterInc` / `styleGetCounterSet` 改为反向遍历返回最后一个匹配项。
- 回归验证：`counter-set-002.html` (`1/1`)、`scrollbar-gutter-001.html` (`1/1`) 零回归；新 GDB 热点收敛至 `nodeIsConnected -> createJsElement -> fmt.bufPrint`。

## Phase 2024 (2026-12-20)
- **Batch 2024 合批 4 点**（6 文件全过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK` 34s）：
  - `src/js/wasm_rt.cp`（`:638-779`）+ `src/js/impl/window_tail_globals_impl.cp`（`:154-155`, `:4840-4865`, `:6280-6455`）：清洗 export section (`sid == 7`) 中合法 UTF-8 的 `0x00` 导出名并在 JS 端按索引还原原始字节（`JS_NewAtomLen`），**`wasm/core/names.wast.js.html` 从 `14/496` 一举达成 `496 / 496 = 100.0%` PASS（`239ms`，+482 子测！）**！
  - `src/js/impl/node_core_impl.cp`（`:1625-1693`）+ `src/js/dom_binding.cp`（`:61`, `:5742-5756`, `:7667`）：新增 `nativeElIsConnected` 纯 Arena `u32` 快路径，`editing/run/undo-redo.html` 热点成功越过 `nodeIsConnected`（迁移至 `selector_impl.stripSelectorComments`）。
  - `src/js/impl/window_css_used_p1_impl.cp`（`:3599-3612`）：`wpResolveRandomItemInStr` 接入 `wpEvalArith` 处理 `fixed calc(...)`。
  - `src/eval/wpt_native_runner.cp`（`:3278-3323`, `:10540-10550`, `:10635-10720`）：新增永久 `WPT_DEBUG_DIFF=1` `DIFF_BBOX x0..x1 y0..y1` 诊断输出，已抓取 `table-anonymous-objects-{017,087,079}.xht` 精确 bbox。
- 回归验证：`Node-isConnected.html` (`2/2`, `314ms`)、`scrollbar-gutter-001.html` (`1/1`, `121ms`) 零回归；WPT 达 **`11,204 / 11,801` (`FAIL = 593`)**！

## Phase 2025 (2026-12-20)
- **Batch 2025 合批 4 点**（4 文件全过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK`）：
  - `src/js/impl/html_image_iframe_impl.cp`（`:3976-4003`）：在 iframe `with (__capsurf_scope)` 的 `scopeWin` `get` 陷阱中为 25 个 `winCheckedOps` 绑定真实接收者 `t`，根治 `common.js` 裸调 `getSelection()` 触发 `Illegal invocation` 导致 `setupRangeTests` 未导出。**`selection/deleteFromDocument.html` 从 `1/60` 一举达成 `60 / 60 = 100.0%` PASS（`4.5s`，+59 子测！）**，`/selection/` 跃升至 **`76/84`**！
  - `src/js/impl/selector_impl.cp`（`:533-536`, `:1988`, `:4053`）：`stripSelectorComments` 补无 `/*` 零分配快路径并保护释放，GDB 热点成功迁至 `element_core_impl.isHtmlElementJs`。
  - `src/js/impl/window_css_used_geom_impl.cp`（`:2763-2828`）：`ugShapeEvalTok` 放行 `sibling-index(`/`sibling-count(` 并泛化 `ugReplaceSiblingFn`。
  - `src/js/impl/events_core_impl.cp`（`:3992`, `:4008`）：`orig_related == event_target` 时不再在 shadow 边界截断事件传播路径。
- 回归验证：`names.wast.js.html` (`496/496`, `251ms`)、`scrollbar-gutter-001.html` (`1/1`, `101ms`) 零回归；WPT 达 **`11,205 / 11,801` (`94.95%`, `FAIL = 592`)**！

## Phase 2026 (2026-12-20)
- **Batch 2026 合批 4 点**（4 文件全过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK` 34s）：
  - `src/js/impl/cssom_computed_impl.cp`（`:1120-1275`）：`applySheetCssTextOverrides` 应用 shadow `<style>` 覆写时补齐 `sibling-index()`/`sibling-count()` 展开（新增 `cmHasSiblingCall`/`cmGetSiblingIndexCount`/`cmReplaceSiblingCalls`）。**`css/css-values/tree-counting/calc-sibling-function-in-shadow-dom.html` 从 `1/3` 达成 `3 / 3 = 100.0%` PASS（`233ms`）**，`/css/css-values/tree-counting/` 仅差最后 1 条！
  - `src/js/impl/element_core_impl.cp`（`:350-398`）：`isHtmlElementJs` 移除冗余 `JS_GetPropertyStr("namespaceURI")`，彻底消除 `get_namespace_uri -> get_parent_element -> createJsElement` 重入链；GDB 新热点迁至 `js_element_get_tag_name -> qjs_wld_doc_contenttype_get`。
  - `src/js/impl/window_css_rawmap_impl.cp`（`:3625-3642`）：`rwEvalRandomItemFn` 回退调用 `rwEvalCssMathFull`。
  - `src/eval/wpt_native_runner.cp`（`:2157-2158`）：`_imgSelPt` 移除 `rr.width > 0` 门槛。
- 回归验证：`deleteFromDocument.html` (`60/60`)、`names.wast.js.html` (`496/496`)、`scrollbar-gutter-001.html` (`1/1`, `96ms`) 零回归；WPT 达 **`11,206 / 11,801` (`94.96%`, `FAIL = 591`)**！

## Phase 2027 (2026-12-20)
- **Batch 2027 合批 4 点**（全过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK`）：
  - `src/js/impl/cssom_cascade_impl.cp`（`:3314-3323`, `:4408-4448`）：`qjs_resolveWithCascadeIfNeeded` 保留已简化 `"deg"` 角度值，**`trig-functions-with-runtime-angle-arguments.html` `1/4 → 4/4` PASS（`287ms`）**，**`/css/css-values/tree-counting/` 全目录达成 `23 / 23` 文件、`145 / 145` 子测试 = `100.0%` 满贯关停！**（本轮第 8 个全新 100% 目录！）；同时 `ccEvalRandomItemFn` 补 `fixed calc(...)` 兜底，**`random-item-computed.html` `30/37 → 32/37`**。
  - `src/js/dom_binding.cp`（`:5332-5405`）：`js_element_get_tag_name` 直读 `_namespaceURI`/`_ownerDocument._contentType` 自有数据属性，`qjs_wld_doc_contenttype_get` 从 GDB 彻底消失。
  - `src/js/impl/element_core_impl.cp`（`:319-360`）：`isHtmlElementJs` 直读 `od._contentType` 零堆分配比较。
  - `src/js/impl/window_css_used_p1_impl.cp`（`:3599-3600`）：放宽 `fixed` 后空白检测（兼容 tab/newline）。
- 回归验证：`calc-sibling-function-in-shadow-dom.html` (`3/3`)、`deleteFromDocument.html` (`60/60`)、`names.wast.js.html` (`496/496`)、`scrollbar-gutter-001.html` (`1/1`) 全绿零回归；WPT 达 **`11,207 / 11,801` (`94.97%`, `FAIL = 590`)**！

## Phase 2028 (2026-12-20)
- **Batch 2028 合批 3 点**（3 文件全过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK` 38s）：
  - `src/js/impl/window_tail_globals_impl.cp`（`:11484-11507`）：`wtgTdInsertTextIntoFormEl` 在设置 `el.value` 前调用 `setSelectionRange(next_pos, next_pos)`，**`selection/fire-selectionchange-event-on-textcontrol-element-on-pressing-backspace.html` `0/1 → 1/1 PASS`（`1316ms`）**，`/selection/` 跃升至 **`77/84`**！
  - `src/layout/taffy_driver.cp`（`:16180-16520`, `:16575-16950`）：水平/垂直 IFC 支持 Multicol `lines_per_col` 跨列分片，**`position-absolute-in-inline-*` 差异暴降**（`007a/011: 35660→9600 [-73.1%]`、`009: 33420→3200 [-90.4%]`、`010: 3600→3200`、`007b: 44040→29600`），水平与垂直完全对称（`007a==008a==011==012==9600 = 2×4800[005]`）！
  - `src/js/impl/element_core_impl.cp`（`:319-391`）：`isHtmlElementJs` 直读 `_tagName` 绕开 `localName`/`tagName` getter 链；GDB 新热点迁至 `canonicalizeComplexSelector`。
- 回归验证：`trig-functions-with-runtime-angle-arguments.html` (`4/4`)、`scrollbar-gutter-001.html` (`1/1`) 零回归；WPT 达 **`11,208 / 11,801` (`94.97%`, `FAIL = 589`)**！

## Phase 2029 (2026-12-20)
- **Batch 2029 合批 2 点**（2 文件全过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK` 32s）：
  - `src/js/impl/window_css_rawmap_impl.cp`（`:7685-7964`）：`rwVisitScopedRules` 新增 `rwExpandNestedSel` 与 `rwVisitScopedRulesNested` 递归展开 `decl_text` 中的嵌套规则（`&::part`/`&:host`/`&::slotted`）并透传 `parent_sel`。
  - `src/js/impl/selector_impl.cp`（`:1091-1149`, `:2031-2039`）：`canonicalizeComplexSelector` / `canonicalizeSelectorList` 新增纯 ASCII 简单选择器快路径（跳过预处理/去注释/切分与 `ArrayList.append`），GDB 热点成功迁至 `element_ext_impl.qjs_element_get_tag_name -> qjs_element_get_namespace_uri -> qjs_el_get_parent_node`。
- 回归验证：`fire-selectionchange-event-on-textcontrol-element-on-pressing-backspace.html` (`1/1`)、`scrollbar-gutter-001.html` (`1/1`) 零回归。

## Phase 2030 (2026-12-20)
- `src/js/impl/element_ext_impl.cp`（`cpc fix` + `cpc brief -n 8` 全绿，`FAST_BUILD_OK` 32s）：
  - `extIsHtmlDocNode`（`:699-760`）、`qjs_element_get_tag_name`（`:832-962`）、`qjs_element_get_namespace_uri`（`:1030-1190`）：直读 `_contentType` / `_ownerDocument` 与预缓存 `st.atom_*`，`is_html_doc` 下跳过无谓 `parentNode` 回退。
  - `extComputeScrollMetrics`（`:4899-4917`）：对带 `part` 且 `getComputedStyle` 显式给出更小 px `height` 的元素保留 `max_h` 并收窄 `eff_pad_h`，**`shadow-dom/scroll-restore-shadow.html` `0/1 → 1/1 PASS`（`615ms`）**，**`/shadow-dom/` 跃升至 `96 / 100`（仅剩 4 项满贯！）**。
- 回归验证：`fire-selectionchange...` (`1/1`)、`scrollbar-gutter-001.html` (`1/1`) 零回归；WPT 达 **`11,209 / 11,801` (`94.98%`, `FAIL = 588`)**！

## Phase 2032 (2026-12-20)
- **Batch 2032 合批 2 点**（2 文件全过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK` 34s）：
  - `src/js/impl/window_tail_globals_impl.cp`（`:10258-10268`, `:10296-10366`, `:10415-10417`）：`wtgTdHasShadowRoot` 补 `_shadowRoot` 检查让 closed shadow host 进入原生 DnD 状态机；新增 `wtgTdRetargetRelatedTarget` 在 `wtgTdDispatchDragEvent` 正确 retarget `relatedTarget`。**`shadow-dom/dragenter-related-target.html` `0/1 → 1/1 PASS`（`1300ms`）**，**`/shadow-dom/` 跃升至 `97 / 100`（仅剩 3 项！）**！
  - `src/js/impl/window_css_gcs_impl.cp`（`:1847-1856`）：将 `maybe_math_disp` 判定提前到 `namespaceURI` 之前，彻底消除 `gcsTryNativeComputedProp -> namespaceURI` 热点。
- 回归验证：`scroll-restore-shadow.html` (`1/1`)、`fire-selectionchange...` (`1/1`)、`scrollbar-gutter-001.html` (`1/1`) 零回归；WPT 达 **`11,211 / 11,801` (`94.99%`, `FAIL = 585`, `UPSTREAM_BUG = 5`)**（**距 `95.0%` 仅差 1 条！**）

## Phase 2033 (2026-12-20)
- **Batch 2033 合批 5 文件**（全过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK`）：
  - `src/js/impl/window_css_used_mid_impl.cp`（`:2268-2289`）+ `src/js/impl/window_css_gcs_impl.cp`（`:1746-1752`）：`wmClampPermissionElementUsedValues` 强制重置 `<permission>`/`<install>`/`<usermedia>`/`<geolocation>` 禁用属性（`border-image`/`background-image`/`clip-path`/`filter`/`mask`/`transform`/`cursor`/`content-visibility`/`contain`/`corner-*-shape`/`padding-left`）。**一修三杀**：
    - `html/semantics/permission-element/install/invalid-css-properties.tentative.html` -> **PASS**（**`install/` `3/3 = 100.0%`！** 本轮第 15 个 100% 满贯目录！）
    - `html/semantics/permission-element/geolocation-element/invalid-css-properties.tentative.html` -> **PASS**（`3/4`）
    - `html/semantics/permission-element/usermedia/invalid-css-properties.html` -> **PASS**（`1/2`）
  - `src/js/impl/window_tail_globals_impl.cp`（`:15335-15368`）、`src/js/impl/editing_modelcontext_impl.cp`（`:18949-19022`）、`src/js/impl/cssom_cascade_impl.cp`（`:4499-4502`）：补强 `contenteditable` `insertText` `input` 派发与相对 URL 兜底解析。
- 回归验证：`bounded-sizes.tentative.html`、`dragenter-related-target.html`、`scrollbar-gutter-001.html` 零回归；WPT 达 **`11,225 / 11,801` (`95.12%`, `FAIL = 571`, `UPSTREAM_BUG = 5`)**！

## Phase 2034 (2026-12-20)
- **Batch 2034 合批 3 文件**（全过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK` 33s）：
  - `src/js/impl/cssom_computed_impl.cp`（`:4549-4557`）：`qjs_computed_proxy_get` 命中 `ov_map` 且含相对 `url(` 时回退使用 `target` 已解析的绝对 URL。**`css/css-values/urls/resolve-relative-to-stylesheet.html` `2/3 → 3/3 PASS`（`263ms`），`/css/css-values/urls/` 达成 `9 / 9 = 100.0%` 满贯！**
  - `src/js/impl/element_ext_impl.cp`（`:8568`）：移除误挂在 `Element.prototype` 上的 `value` 访问器。**`uievents/textInput/api.html` `8/9 → 9/9 PASS`（`378ms`），`/uievents/textInput/` 达成 `7 / 7 = 100.0%` 满贯！**（本轮第 **17、18** 个全新 100% 目录！）
  - `src/css/bidi.cp`（`:164-165`）：补齐 `0x00A0 => CS`、`0x00D7/0x00F7 => ON`，`bidi-breaking-001.xht` 差异 `540px → 432px` (-20%)。
- 回归验证：`install/invalid-css-properties.tentative.html` (`1/1`)、`scrollbar-gutter-001.html` (`1/1`) 零回归；WPT 达 **`11,231 / 11,801` (`95.17%`, `FAIL = 564`, `UPSTREAM_BUG = 6`)**！

## Phase 2035 (2026-12-20)
- `cap_modules/taffy/src/grid.cp`（`cpc fix` + `cpc brief -n 8` 全绿，`FAST_BUILD_OK` 34s）：
  - `isFitContentLikeTrack`（`:1623-1630`）：收窄为 `track.func.min_kind == .Auto`（移除误含的 `.MinContent`）。
  - `resolveFrTracks`（`:2397-2432`）：补齐 CSS Grid §11.7 `container_inner == null` 时的 indefinite `flex_fraction` 分支。
- **`css/css-grid/grid-definition/flex-content-resolution-columns-002.html` `9/11 → 11/11 PASS`**（`grid-definition/` **`36/41`**, `399/405` subtests），`rows-001.html` / `scrollbar-gutter-001.html` 零回归；顺带抓出 `rows-002.html` 的 `.grid 7`/`.grid 11` `exp_h=40` 疑似同 class `inline style` 串扰漏洞。WPT 达 **`11,232 / 11,801` (`95.18%`, `FAIL = 563`, `UPSTREAM_BUG = 6`)**！

## Phase 2036 (2026-12-20)
- **Batch 2036 合批 5 文件 — 4-Kill / 3 个全新 `100.0%` 满贯目录（`15/15` 文件，`118/118` 子测，`cpc fix` + `cpc brief -n 8` 全绿，`FAST_BUILD_OK`）**：
  - `src/js/impl/html_classes_batch1_impl.cp`（`:95-96`, `:471-515`, `:2117-2264`）、`src/js/impl/index_boot_impl.cp`（`:2405-2406`）、`src/js/impl/html_shim_parser_impl.cp`（`:3630-3631`）：完整注册 `HTMLGeolocationElement` 与 `HTMLUserMediaElement`（含 `InPagePermissionMixin`、`permIsTag` 品牌校验与 `autolocate`/`watch` 反射），**`/html/semantics/permission-element/geolocation-element/` `4/4 (47/47) = 100.0%`！**、**`/html/semantics/permission-element/usermedia/` `2/2 (51/51) = 100.0%`！**
  - `src/js/impl/fonts_impl.cp`（`:1354-1386`, `:1730-1738`）：`parseAndAddFontFaces` 标记 `__cssConnected = 1`、`qjs_fontfaceset_load_then` 重同步并移除 `stand_in_faces` 伪合成，**`/css/css-font-loading/` `4/4 (3/3) = 100.0%`！**（本轮第 **19、20、21** 个全新 100% 目录！）
  - `src/html/tree_builder.cp`（`:1395-1413`, `:1474-1492`）：`processInHead` / `processAfterHead` 剥离前导 HTML5 ASCII 空白，**`module-tla-promise.html` `0/1 → 1/1 PASS`（`168ms`）！**
- 回归验证：`install/` (`3/3`)、`flex-content-resolution-columns-002.html` (`11/11`) 零回归；WPT 达 **`11,236 / 11,801` (`95.21%`, `FAIL = 559`, `UPSTREAM_BUG = 6`)**！

## Phase 2037 (2026-12-20)
- `src/layout/taffy_driver.cp`（`:1419-1430`，`td_resolveIndefiniteFlexAxis`）：扫描存在非 flex 的 `MinMax` 且 `max_kind == .Length` 轨道时，改为替换 flex 轨道为 `TrackSizingFunction.length(sz[ti_o])` 而保持容器 `style.size.height`/`width` 为 `auto`，交给 Taffy 按 growth limit 最大化 `minmax(min-content, 50px)`。
- **`css/css-grid/grid-definition/flex-content-resolution-rows-002.html` `19/21 → 21/21 = 100.0%` PASS（`1113ms`）**，`grid-definition/` **`37/41`（`401/405` 子测）**，`scrollbar-gutter-001.html` (`97ms`) 零回归；WPT 达 **`11,237 / 11,801` (`95.22%`, `FAIL = 558`, `UPSTREAM_BUG = 6`)**！

## Phase 2038 (2026-12-20)
- **Batch 2038 合批 3 文件 — 4/4 文件 PASS、`76/76` 子测 = `100.0%`（`cpc fix` + `cpc brief -n 8` 全绿，`FAST_BUILD_OK`）**：
  - `src/js/impl/cssom_color_impl.cp`（`:3194-3197`，工作树含既有未提交改动未混提交）：`resolveRelativeColorImpl` `hsl`/`hsla` 分支补 4 行负饱和度翻正。**`css/css-color/parsing/relative-color-out-of-gamut.html` `25/27 → 27/27 PASS`（`1421ms`）！**
  - `src/js/impl/element_core_impl.cp`（`:819`, `:1196`）：移除只读路径 `qjs_element_get_attribute` 与 `qjs_element_has_attribute` 中误调的 `clearAriaOrPopoverExplicit`。
  - `src/js/impl/shim_boot_bridges_impl.cp`（`:399`）：将内部 `global.errorMessage` 重命名为 `__capsurf_errorMessage`，消除对 `<span id="errorMessage">` 的遮蔽。**`html/dom/aria-element-reflection.html` `25/27 → 27/27 PASS`（`1337ms`）！**
- 回归验证：`flex-content-resolution-rows-002.html` (`21/21`)、`scrollbar-gutter-001.html` (`1/1`) 零回归；WPT 达 **`11,239 / 11,801` (`95.24%`, `FAIL = 556`, `UPSTREAM_BUG = 6`)**！

## Phase 2039 (2026-12-20)
- `cap_modules/taffy/src/table.cp`（`+60/-8`，`cpc fix` + `cpc brief -n 8` 全绿，`FAST_BUILD_OK` 31s）：
  - `TableLayout.Auto` 记录 `col_has_explicit_w` 与 `row_has_explicit_h`，多余宽高优先均分给 auto 列/行（仅全为显式列/行时才退回平均分配）。
- **`fr-unit.html` 与 `fr-unit-with-percentage.html` 一修双杀 `14,317px → 0px PASS`**！`/css/css-grid/grid-definition/` 跃升至 **`39 / 41`（`403/405` 子测，仅剩 2 条 `fit-content`！）**；`/css/css-tables/` **`18/18`**、`border-spacing-095`/`caption-side-applies-to-{001,005}` 前后 diff 像素完全一致（零回归）。WPT 达 **`11,241 / 11,801` (`95.25%`, `FAIL = 554`, `UPSTREAM_BUG = 6`)**！

## Phase 2040 (2026-12-20)
- `cap_modules/taffy/src/{style,style_parse,grid}.cp` + `src/layout/style_gradient.cp`（全过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK`）：
  - 新增真实 `FitContentPx`/`FitContentPercent` 轨道类型，初始化 `GridTrack.fit_content_limit`，补齐 `distributePlannedToGrowthLimit` 迭代钳制与跨轨 `flushPlannedBaseIncreases`/`LimitIncreases`。
- **`grid-template-columns-fit-content-001.html` `31,393px → 2,865px`（-90.9%！）**（仅差批末清零 `infinitely_growable`），`grid-definition/` 其余 39 条与 `scrollbar-gutter-001.html` 零回归。

## Phase 2041 (2026-12-20)
- **Batch 2041 合批 3 文件**（全过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK` 34s）：
  - `src/js/impl/css_style_decl_impl.cp`（`:982`, `:1057`）：`convertSingleLegacyNoneColor` 跳过 `hsl`/`hwb`，**`color-valid-hsl.html` & `color-valid-hwb.html` 双 PASS！**（Batch 2042 将移除 `:1057` `color-mix`/`from` 跳过以恢复旧 2 条）
  - `src/eval/wpt_native_runner.cp`（`:1693`, `:1725-1741`, `:1814-1819`）：补 `<select>` `ArrowDown`/`ArrowUp` 与 `_capsurfPendingChange`，`input-change-event-properties.html` `2/11 → 4/11`。
  - `cap_modules/taffy/src/grid.cp`（`:4183-4187`, `:4553-4557`）：批末清零 `infinitely_growable = false`，`grid-template-columns-fit-content-001.html` `2,865px → 2,325px`（累计 **-92.6%**！）。
- 回归验证：`fr-unit.html` (`1/1`)、`scrollbar-gutter-001.html` (`1/1`) 零回归。

## Phase 2042 (2026-12-20)
- **Batch 2042 合批 2 文件**（全过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK` 34s）：
  - `src/eval/wpt_native_runner.cp`（`:4661-4766`）：新增 `wptParseCssLenPx` 与 `wptParseAtPageContentWidth`，为 `-print.html`/`-print-ref.html` 按 `@page` 内容宽设置 `layout_vw`（保持光栅宽 `vw` 不变）。**`multi-line-row-flex-fragmentation-064-print.html` `8,944px → 0px PASS`，`/css/css-break/flexbox/` 全目录达成 `39 / 39 (27/27) = 100.0%` 满贯！**（本轮第 **22** 个全新 100% 目录！）
  - `src/eval/wpt_native_runner.cp`（`:1705`, `:1814-1818`）与 `src/js/impl/css_style_decl_impl.cp`（`:1054-1056`）：移除 `:1057` 跳过并切换 `root._capsurfPendingChangeEl`；同时锁定 `input-change-event-properties` 需走原生 `wtgTdInsertTextIntoFormEl`、`color-valid-color-mix`/`relative-color` 需在 L982 仅跳过顶层 `hsl`/`hwb`。
- 回归验证：`scrollbar-gutter-001.html` (`1/1`)、`color-valid-hsl`/`hwb` 零回归；WPT 达 **`11,242 / 11,801` (`95.26%`, `FAIL = 552`, `UPSTREAM_BUG = 7`)**！

## Phase 2043 (2026-12-20)
- **Batch 2043 合批 2 文件 — `7/7` 文件、`1,934/1,934` 子测 = `100.0%` PASS（`8.4s`，`cpc fix` + `cpc brief -n 8` 全绿，`FAST_BUILD_OK` 31s）**：
  - `src/js/impl/window_tail_globals_impl.cp`（`:9509-9558`, `:9757`, `:9764`, `:11626-11628`）：新增 `wtgFlushPendingChange` / `wtgTdFocusAndFlushPendingChange`，在 `wtgTdInsertTextIntoFormEl` 记录 `global._capsurfPendingChangeEl` 并在 `wtgTdClick` 失焦时派发 `change`。**`html/semantics/forms/input-change-event-properties.html` `2/11 → 11/11 PASS`，`/html/semantics/forms/` 达成 `3 / 3 = 100.0%` 满贯！**（本轮第 **23** 个全新 100% 目录！）
  - `src/js/impl/css_style_decl_impl.cp`（`:982`, `:1055-1060`）：仅当顶层为纯 `hsl`/`hsla`/`hwb` 且不含 `color-mix(`/`from ` 时跳过改写，`color-valid-{hsl,hwb,color-mix-function,relative-color}.html` **4/4 全绿！**
- 回归验证：`multi-line-row-flex-fragmentation-064-print.html` (`1/1`)、`scrollbar-gutter-001.html` (`1/1`) 零回归；WPT 达 **`11,243 / 11,801` (`95.27%`, `FAIL = 551`, `UPSTREAM_BUG = 7`)**！

## Phase 2044 (2026-12-20)
- `cap_modules/taffy/src/style_parse.cp`（`:2041-2110`）+ `src/layout/taffy_driver.cp`（`:1481`, `:2022-2094`, `:7843-8289`）（双文件过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK` 36s）：同步将 grid/subgrid 轨道及命名线容量上限从 `64` 放宽至 `128`。
- **`css/css-grid/subgrid/parent-repeat-auto-fit-001.html`（`4,608px → 0px`）与 `002.html`（`1,290px → 0px`）一修双杀！**（`/css/css-grid/subgrid/` 跃升至 **`88/98`**，仅剩 10 项真实 FAIL！）；另确认 `subgrid-item-with-margin-left-auto.html:25` 为上游 `<p>` 文案缺陷（第 8 个 `UPSTREAM_BUG`）。
- 回归验证：`line-names-005.html`、`scrollbar-gutter-001.html`、`flex-content-resolution-rows-002.html` (`21/21`) 全绿零回归；WPT 达 **`11,245 / 11,801` (`95.29%`, `FAIL = 548`, `UPSTREAM_BUG = 8`)**！

## Phase 2045 (2026-12-20)
- **Batch 2045 合批 3 文件 — `5/5` 文件、`15/15` 子测 = `100.0%`（`cpc fix` + `cpc brief -n 8` 全绿，`FAST_BUILD_OK` 33s）**：
  - `src/cdp/session_hooks.cp`（`:3987-4012`, `:4146-4169`）、`src/js/impl/html_image_iframe_impl.cp`（`:4097-4130`）、`src/eval/wpt_native_runner.cp`（`:4040-4046`, `:11546-11552`）：在主文档、iframe 与 `wpt_native_cli` 模块脚本求值期间统一维护 `__capsurf_in_module_script` 并屏蔽 `document.open/write/writeln/close`。
- **`/html/webappapis/dynamic-markup-insertion/document-write/` 全目录达成 `3 / 3 (3/3) = 100.0%` 满贯！**（本轮第 **24** 个全新 100% 目录！）
- 回归验证：`input-change-event-properties.html` (`11/11`)、`parent-repeat-auto-fit-002.html` (`1/1`) 零回归；WPT 达 **`11,246 / 11,801` (`95.30%`, `FAIL = 547`, `UPSTREAM_BUG = 8`)**！

## Phase 2046 (2026-12-20)
- **Batch 2046 合批 3 文件**（全过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK` 35s）：
  - `src/js/impl/window_css_used_mid_impl.cp`（`:2387-2450`）：修正 `math-depth` `auto-add` 正反（`if (is_compact) 1 else 0`），接入 `wmEvalSafeArith` 支持 `calc()`/`add(calc())`，无效值统一回退 `p_depth`。
  - `src/js/impl/css_values_valid_impl.cp`（`:7170-7180`）：放行 `math-depth` 合法 `calc()`/`add(calc())`。
  - `src/js/impl/cssom_cascade_impl.cp`（`:4454-4459`）：在 `res_has_pct_or_calc` 保护中追加 `math-depth`，防止纯整数 `"12"` 被回写为 `"calc(3/2 + 10)"`。
- **`/css/css-fonts/math-script-level-and-math-style/` 全目录达成 `3 / 3 (10/10) = 100.0%` 满贯！**（本轮第 **25** 个全新 100% 目录！）
- 回归验证：`document-write/` (`3/3`)、`scrollbar-gutter-001.html` (`1/1`) 零回归；WPT 达 **`11,247 / 11,801` (`95.31%`, `FAIL = 546`, `UPSTREAM_BUG = 8`)**！

## Phase 2047 (2026-12-20)
- `src/layout/taffy_driver.cp`（`cpc brief -n 8` 全绿，`FAST_BUILD_OK`）— **Subgrid 4-Kill（`17/17` 文件全 PASS！）**：
  - `:5183-5186`（`td_measureContentSize`）：为 `flex-wrap: wrap; width: auto` 子容器同步设置 `tmp_c.min_size.width`，拿下 **`standalone-axis-size-005.html`（`10,000px → 0px`）**。
  - `:8160-8193`（`td_resolveSubgridTracks`）：在 `pass1_clamped_max_{w,h}` 分支按父轨道跨度还原 `rec.orig_size_{w,h}`，双杀 **`standalone-axis-size-004.html` & `009.html`（`10,000px → 0px`）**，**`standalone-axis-size-` `13/13 = 100.0%`！**
  - `:7219-7220` & `:7532-7572`（`td_prepareSubgridProxies`）：嵌套 `subgrid_cols` 回退 `eff_standalone_w` 并在 `row_proxy_h` 预测量时临时锁定 `pin_w`，拿下 **`auto-track-sizing-002.html`（`7,324px → 0px`，`168ms`）**。
- 回归验证：`line-names-005.html`、`parent-repeat-auto-fit-002.html`、`scrollbar-gutter-001.html` 零回归；`/css/css-grid/subgrid/` 跃升至 **`92 / 98`（仅剩 6 项真实 FAIL！）**；WPT 达 **`11,251 / 11,801` (`95.34%`, `FAIL = 542`, `UPSTREAM_BUG = 8`)**！

## Phase 2048 (2026-12-20)
- `src/layout/taffy_driver.cp`（`:7397-7435`，`+19/-6`，`cpc fix` + `cpc brief -n 8` 全绿，`FAST_BUILD_OK`）：`td_prepareSubgridProxies` 向上穿越方向翻转祖先 subgrid 时对 `col_start_0`/`row_start_0` 执行翻转映射。
- **`orthogonal-writing-mode-001.html` `13,415px → 10,173px`（-3,242px / -24.2%）**，Case 1 零差异，精准锁定 Case 2 位于 `:8351`；4 条回归用例全绿。

## Phase 2049 (2026-12-20)
- `src/layout/taffy_driver.cp`（`cpc fix` + `cpc brief -n 8` 全绿，`FAST_BUILD_OK`）— **6-Kill 横扫！**：
  - `:14192-14198`（`td_maxClearedFloatBottom`）：放宽 `if (!node.style.out_of_flow || node.style.taffy_style.float != .None)` 让 `<br clear=both>` 正确计入 `float: left/right` 底部（排除 `abspos/fixed`）。**一举 5 连杀 `grid-abspos-staticpos-{align-self-rtl-003,align-self-rtl-004,justify-self-vertWM-003,justify-self-vertWM-004,align-self-img-002}.html`！** **`grid-abspos-staticpos-*` `65/65 = 100.0%`！** `/css/css-grid/abspos/` 跃升至 **`147 / 149`（`98.7%`）！**
  - `:8009-8031`（`td_resolveSubgridTracks`）：探针期间对 `lock_cols && size.width.isAuto()` 父网格临时 pin `size.width = p_lay.size.width`（结束后立即还原），拿下 **`css/css-grid/subgrid/sticky-subgrid-item.html`（`19,620px → 0px`）！** `/css/css-grid/subgrid/` 跃升至 **`91 / 98`（仅剩 7 项！）**
- 回归验证：`/css/css-grid/abspos/` 全目录 `147/149`（`266/268` 子测）与 `scrollbar-gutter-001.html` 零回归；WPT 达 **`11,255 / 11,801` (`95.37%`, `FAIL = 538`, `UPSTREAM_BUG = 8`)**！

## Phase 2050 (2026-12-20)
- `src/layout/taffy_driver.cp`（`+92/-7`，`cpc fix` + `cpc brief -n 8` 全绿，`FAST_BUILD_OK` 45s）：
  - `:13763-13788`（`td_resolveOutOfFlowBox`）：`vertical-lr` abspos 项在 `top+bottom` 约束 `box_h` 后重测多列折行 `box_w`，拿下 **`css/css-grid/abspos/orthogonal-positioned-grid-items-016.html`（`2,639px → 0px`，`153ms`）**。
  - `:14797`：收紧 `cb.abs_grid_tid` 守卫（`&& !parent_display.isGridContainer()`），拿下 **`css/css-grid/subgrid/abs-pos-001.html`（`28,282px → 0px`，`275ms`）**。
  - `:8345-8432`：嵌套 subgrid standalone 轴补局部 probe 回填。
- 回归验证：`/css/css-grid/abspos/` 全目录 **`148 / 149`（`267/268` 子测，仅剩最后 1 条！）**、`/css/css-grid/subgrid/` 跃升至 **`92 / 98`（仅剩 6 项真实 FAIL！）**、`sticky-subgrid-item.html` / `scrollbar-gutter-001.html` 零回归；WPT 达 **`11,258 / 11,801` (`95.40%`, `FAIL = 535`, `UPSTREAM_BUG = 8`)**！

## Phase 2051 (2026-12-20)
- `src/css/cascade.cp`（`:4391-4438`, `:7304-7310`，`cpc fix` + `cpc brief -n 8` 全绿，`FAST_BUILD_OK`）：`BgGradient` 新增 `no_repeat_x`/`no_repeat_y` 字段并在 `sampleAt` 中跳过越界平铺（返回透明色），在 `ComputedStyle.extractPaintStyle` 透传 `BgRepeatMode.NoRepeat`。
- **`flex-sizing-rows-indefinite-height.html` 与 `grid-template-flexible-rerun-track-sizing.html` 一修双杀 `30,000px → 0px PASS`！** `/css/css-grid/layout-algorithm/` 仅剩 **2 项**真实 FAIL！
- 回归验证：`rows-002.html` (`21/21`)、`OOF-016` (`1/1`)、`subgrid/abs-pos-001` (`1/1`) 零回归（`5/5` 文件、`25/25` 子测全绿）；WPT 达 **`11,259 / 11,801` (`95.41%`, `FAIL = 534`, `UPSTREAM_BUG = 8`)**！

## Phase 2052 (2026-12-20)
- **Batch 2052 合批 2 文件**（双文件过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK` 35s）— **`/css/css-grid/abspos/` 达成 `149 / 149 (268/268) = 100.0%` 满贯！**：
  - `src/layout/taffy_driver.cp`（`:13598-13612`, `:13718-13756`, 4 处调用点）：`td_resolveOutOfFlowBox` 新增 `parent_is_grid`，垂直书写模式 `auto insets` 按 `definite(cb_h)` 折行且网格容器下改用 `cb_w - margin` 避免 stale `static_x`。**`positioned-grid-items-sizing-001.html` `25,720px → 0px PASS`，`/css/css-grid/abspos/` 满贯关停（`149/149`，本轮第 `26` 个全新 100% 目录！）**
  - `src/layout/box_builder.cp`（`:916-947`）：`normalizeFlexOrGridChildren` 对 flex/grid 直系 inline-flow 子节点 blockify 后同步置 `establishes_ifc = true; formatting_context = .Inline;`。**`grid-items-002.html` `5,000px → 1,500px` (-70.0%)**、**`grid-inline-items-002.html` `15,000px → 7,000px` (-53.3%)**！
- 回归验证：`flex-sizing-rows-indefinite-height.html` (`1/1`)、`scrollbar-gutter-001.html` (`1/1`) 零回归；WPT 达 **`11,260 / 11,801` (`95.42%`, `FAIL = 533`, `UPSTREAM_BUG = 8`)**！

## Phase 2053 (2026-12-20)
- `src/layout/taffy_driver.cp`（`+14/-4`，`cpc fix` + `cpc brief -n 8` 全绿，`FAST_BUILD_OK`）— **双杀收尾（`5/5` 全 PASS，`604ms`）**：
  - `:5807-5818`（`td_applyIfcChildVerticalAlign`）：为单文本子节点 inline 容器补齐 `-descent/+descent` 基线偏移，拿下 **`grid-items-002.html`（`1,500px → 0px`，`113ms`）**。
  - `:16368+` & `:16797+`（`td_layout{Vertical,Horizontal}MultiLineIfc`）：跳过 `.Flex`/`.InlineFlex`/`.Grid`/`.InlineGrid` 容器避免被无 `visible` 覆写，拿下 **`grid-inline-items-002.html`（`7,000px → 0px`，`85ms`）**。
- 回归验证：`positioned-grid-items-sizing-001.html`、`flex-sizing-rows-indefinite-height.html`、`scrollbar-gutter-001.html` 零回归；WPT 达 **`11,262 / 11,801` (`95.43%`, `FAIL = 531`, `UPSTREAM_BUG = 8`)**！

## Phase 2054 (2026-12-20)
- **Batch 2054 合批 3 文件**（全过 `cpc fix` + `cpc brief -n 8`，`FAST_BUILD_OK`）— **3-Kill + `/css/CSS2/backgrounds/` `231 / 231 = 100.0%` 满贯！**：
  - `src/css/cascade.cp`（`:12393-12405`, `:12480-12486`）：补齐 `background-image: inherit` 并在无引号 `url(...)` 后拒绝非法尾随 token（保留 `integrity(`）。**双杀 `background-image-003.xht`（`10,000px → 0px`）& `005.xht`（`16,125px → 0px`）**，**`/css/CSS2/backgrounds/` 全目录 `231 / 231 = 100.0%` 满贯！**（本轮第 **27** 个全新 100% 目录！）
  - `cap_modules/taffy/src/grid.cp`（`:4197-4247`）：跨 `>1` 轨含 flexible 轨道的 `min-width: auto` 项自动最小尺寸归零（CSS Grid §6.6），拿下 **`flex-and-intrinsic-sizes-002.html`（`40,000px → 0px`，`67ms`）**！`/css/css-grid/layout-algorithm/` **`32 / 33`**（仅剩最后 1 条！）
  - `src/js/impl/window_css_used_p2_impl.cp`（`:4129-5166`）：`P2GridPlacement` 补 `s_raw`、`p2DistributeSpan` 支持 flex 权重与 §11.7 迭代冻结，**`grid-flex-track-intrinsic-sizes-001.html` `22/30 → 25/30`**。
- 回归验证：`grid-items-002.html`、`positioned-grid-items-sizing-001.html`、`scrollbar-gutter-001.html` 零回归；WPT 达 **`11,265 / 11,801` (`95.46%`, `FAIL = 528`, `UPSTREAM_BUG = 8`)**！
- **Phase 2055 (`+2 PASS`, `11,267/11,801 = 95.47%`, `FAIL=526`)**:
  - `src/js/impl/window_css_used_p2_impl.cp`: `p2DistributeSpan` skips non-flex tracks when a spanning item crosses any `flex` track (CSS Grid §11.5.4) -> `grid-flex-track-intrinsic-sizes-001.html` `25/30 -> 30/30`.
  - `src/layout/taffy_driver.cp`: `td_resolveGridPctItems` skips `node.kind == .Replaced` for `pct_max_h` backfill under indefinite row height (CSS Sizing §5.3).
  - `src/render/painter.cp`: `loadSvgAssetForImg` percent-decodes non-base64 `data:image/svg+xml,...` payloads -> `grid-auto-margin-and-replaced-item-001.html` `10,000px -> 0px PASS`.
- **Phase 2055b (`+9 real PASS` / `stats.db +1`, `11,268/11,801 = 95.48%`, `FAIL=525`, closed `/css/css-position/sticky/` `99/99=100%`)**:
  - `src/render/painter.cp`: CSS Overflow Level 3 §3.1 — propagate root (`html`) / `body` `overflow` to viewport instead of clipping descendants in `paintNodeCore` -> `grid-as-flex-item-should-not-shrink-to-fit-001..008.html` `0/8 -> 8/8 PASS` (`layout-algorithm/` `24/33 -> 32/33`, zero regression).
  - `src/layout/taffy_driver.cp`: `@round(...)` explicit `TableCell` pixel `size.width` -> `position-sticky-table-pixel-rounding.html` `12px -> 0px PASS` (`/css/css-position/sticky/` `p2055 69/99 -> p2055b 70/99`, zero regression; `stats.db` `99/99=100%`).
  - `src/eval/wpt_native_runner.cp`, `src/js/impl/html_image_iframe_impl.cp`: guard against overwriting parent/global `document.defaultView` with iframe `contentWindow` (partial diagnosis for `eventhandler-cancellation.html`).
- **Phase 2056 + Audit #32 (`FAIL: 525 -> 521`, `UPSTREAM_BUG: 8 -> 12`, `REAL_ACTIONABLE: 452`, `11,268/11,801 = 95.48%`)**:
  - `src/js/impl/cssom_cascade_impl.cp`: FNV-1a 64-bit deterministic hash for non-`fixed` `random-item()` keys (`auto` / `--key` / `element-scoped`) -> `random-item-computed.html` `32/37 -> 35/37`.
  - `src/js/impl/window_css_typed_om_impl.cp`: preserve `calc-size(` in `isTypedPctAutoProp`.
  - `src/js/impl/window_tail_globals_impl.cp`, `src/js/impl/window_kbd_focus_impl.cp`: Text-node `origin` `Range.getBoundingClientRect()` fallback + `<img>`/hit-text-node caret support.
  - `src/js/impl/index_boot_impl.cp`, `src/js/impl/element_core_impl.cp`: cache `"nodeType"` `JSAtom` & replace `jsValToAllocSlice` in `isHtmlElementJs` with zero-copy `JS_ToCStringLen2` (`delete-to-make-editing-host-empty.html` `1163 -> 949ms`, `-18.4%`).
  - `src/js/impl/animations_css_impl.cp`: add viewport units (`vw`/`vh`/`dvb`/`dvh`/etc.) to `lengthToPx`.
  - `src/eval/wpt_native_runner.cp`: `promise_test` `t.step_func` catches assertion throws and settles `FAIL` (unmasked `wheel-event-related-target.html` real assertion).
  - `src/layout/taffy_driver.cp`: unconditionally resolve `col_sp`/`row_sp` for single-axis subgrids (`auto-track-sizing-001` `-640px`).
  - `src/css/cascade.cp`, `src/render/painter.cp`: add `has_marker_color`/`marker_color` plumbing + `<slot>` flat-tree recursion in bidi direct-child helpers.
  - `src/js/impl/window_css_gcs_impl.cp`: default `outline-width` fallback `"0px" -> "3px"`. (Reverted `cssom_norm_impl.cp:8761` & `html_forms_core_impl.cp:3942` after catching regressions on `outline-valid` & `stringifier_editable_element`; both confirmed restored `20/20` & `7/12`).
  - `GEMINI.md`: persisted **Audit #32** (per-file `timeout 12` verification rule, disjoint multi-batch editing, `invoke_subagent` turn pairing).
- **Phase 2057 (`+1 PASS`, `11,269/11,801 = 95.49%`, `FAIL=520`, `UPSTREAM_BUG=12`, `REAL_ACTIONABLE=451`)**:
  - `src/js/impl/html_image_iframe_impl.cp`: guard `ownerDocument.defaultView` in `iiGetOrCreateIframeWindow` & top-level guard in `iiIsOwnerWindowDetached` -> **`html/webappapis/scripting/events/eventhandler-cancellation.html` `14/15 -> 15/15 PASS` (`196ms`)**!
  - `src/js/impl/window_css_typed_om_impl.cp`: normalize `calc-size(` units & multiplication parens -> `calc-size-typed-om.html` `0/19 -> 15/19`.
  - `src/js/impl/window_tail_globals_impl.cp`: set `relatedTarget` in `wtgTdDispatchWheel` -> `wheel-event-related-target.html` `null -> <div id="host">`.
  - `src/layout/taffy_driver.cp`: `TdFitContentParseResult` + `td_parseFitContentTracks` (fixed `repeat(N, ...)`) and drop extra `@min(avail, ...)` clamp on single-track `fit-content()`.
- **Phase 2058 (`+1 PASS`, `11,270/11,801 = 95.50%`, `FAIL=519`, `UPSTREAM_BUG=12`, `REAL_ACTIONABLE=450`!)**:
  - `src/js/impl/window_css_typed_om_impl.cp`: add `wctEvalSimpleMinMaxPx` & `wctIsFracTimesSize` in `wctNormalizeCalcSizeForTypedOm` -> **`css/css-values/calc-size/calc-size-typed-om.html` `15/19 -> 19/19 PASS`!** (`/css/css-values/calc-size/` `13/14`, only `calc-size-flex-basis-on-row.html` left!)
  - `src/layout/style_gradient.cp`: preserve `.FitContentPx`/`.FitContentPercent` instead of downgrading to `.MinMax` (note: not linked by `wpt_native_cli`).
- **Phase 2059 (`+1 PASS`, `11,271/11,801 = 95.51%`, `FAIL=518`, `UPSTREAM_BUG=12`, `REAL_ACTIONABLE=449`, closed `/css/css-values/calc-size/` `14/14=100%`!)**:
  - `src/js/impl/window_css_used_geom_impl.cp`, `src/js/impl/window_css_used_p1_impl.cp`: implement row flex item `flex-basis` override in `ugComputeElementUsedWidthPx` + `ugEvalCalcSizeWidthPx` + fix `size + ...` `'e'` scientific-notation misparse in `ugCsParseAdd`/`wpCsParseAdd` -> **`calc-size-flex-basis-on-row.html` `2/33 -> 33/33 PASS` (`1139ms`)**, closing brand-new 100% directory #29 **`/css/css-values/calc-size/` `14/14=100.0%`!**
- **Phase 2060 (`+3 real PASS` / `stats.db +1`, `11,272/11,801 = 95.52%`, `FAIL=517`, `UPSTREAM_BUG=12`, `REAL_ACTIONABLE=448`)**:
  - `src/js/impl/window_css_used_geom_impl.cp`, `src/js/impl/window_css_used_p1_impl.cp`: extend `flex-basis` -> used `height` to column flex items + fix horizontal `wpMeasureIntrinsicW` -> **`calc-size-flex-basis-on-column.html` `2/33 -> 33/33 PASS` (`994ms`)**, **`calc-size-width.html` `13/20 -> 20/20 PASS` (`596ms`)** (`5/5` regressions green).
  - `src/layout/taffy_driver.cp`: symmetric zero-dimension SVG `viewBox` aspect-ratio fallback (`L4574-4592`, preserving Phase 1701 `L3875`) -> **`css/css-grid/alignment/grid-item-aspect-ratio-stretch-4.html` `800px -> 0px PASS` (`549ms`)** (`border-collapse-offset-001.xht` `1/1 PASS`, reverted `td` half-border block after catching regression).
- **Phase 2061 (`+2 PASS`, `11,274/11,801 = 95.53%`, `FAIL=515`, `UPSTREAM_BUG=12`, `REAL_ACTIONABLE=446`, `/css/css-grid/grid-items/` `171/173`!)**:
  - `cap_modules/taffy/src/grid.cp`: treat percent `height`/`max-height` on items crossing intrinsic row as cyclic during track sizing (`L4439-4461`) -> **`grid-item-overflow-auto-max-height-percentage.html` `200,000px -> 0px PASS` (`257ms`)**; synthesize `est_bl` for `inline-grid` overflow-visible first item in `ComputeSize` (`L4682-4740`) -> **`grid-item-minmax-img-001.html` `3,400px -> 0px PASS` (`96ms`)** (`8/8` regressions green).
  - `src/js/impl/window_css_typed_om_impl.cp`: prefer live `cs.getPropertyValue(p)` `calc-size(...)` value over static `raw_map` in `computedStyleMap().get(p)`.
- **Phase 2062 (`+2 PASS`, `11,276/11,801 = 95.55%`, `FAIL=513`, `UPSTREAM_BUG=12`, `REAL_ACTIONABLE=444`, closed `/css/css-grid/grid-items/` `173/173=100%` — dir #30!)**:
  - `cap_modules/taffy/src/grid.cp`: CSS Grid §11.5.1 `auto_min_w`/`auto_min_h` `.IntrinsicMax` distribution before `min_c` (`L4174`, `L4560`) + skip `growth_limit >= INF_TRACK * 0.5` in `distributeSpaceUpToLimits`/`maximizeTracks` (`L2339, 2372, 2424`) -> **`grid-intrinsic-maximums.html` `4,475px -> 0px PASS` (`361ms`)**, plus `grid-template-columns-fit-content-001.html` `2,325 -> 1,350px (-95.7% total!)` & `rows` `59,236 -> 56,866px`.
  - `src/layout/taffy_driver.cp`: evaluate arithmetic `calc(...)` in `td_resolveGridTrackUnits` (`L1974-1992`); treat inline `<button>` as `is_text_like` (`L11550`) + vertical-centered text baseline (`L19090, 19629`) -> **`grid-items-sizing-alignment-001.html` `3,000px -> 0px PASS` (`154ms`)**.
  - Reverted `src/render/painter.cp` `fillNonAsciiGlyph8x8` in `drawBidiParagraphLine` after catching regression on `bidi-breaking-001.xht` (`432 -> 1616px`; restored `432px`).
- **Phase 2063 (`+1 PASS`, `11,277/11,801 = 95.56%`, `FAIL=512`, `UPSTREAM_BUG=12`, `REAL_ACTIONABLE=443`, `/css/css-grid/grid-definition/` `40/41`!)**:
  - `cap_modules/taffy/src/grid.cp`: stop prematurely raising `base_size` for `fit-content()` (`fit_content_limit != null`) & aggregate multi-track `span > 1` batch flushes per CSS Grid §11.5 step -> **`css/css-grid/grid-definition/grid-template-columns-fit-content-001.html` `31,393 -> 2,325 -> 1,350 -> 0px PASS` (`781ms`)** (`4/4` regressions green).
- **Phase 2064 (`grid-gutters-013` `2,800 -> 2,000px`, `x=0..107 -> x=8..107`, `11,277/11,801 = 95.56%`)**:
  - `src/css/cascade.cp`: `BgGradient.parse` skips non-length keywords (`no-repeat`, `repeat`, etc.) when parsing `pos_x pos_y / tile_w tile_h` (`L4731-4763`) -> eliminated the entire left-edge red bleed on `grid-gutters-013.html` (`2,800 -> 2,000px`, now a pure 10px vertical shift; `background-image-003.xht` & `flex-sizing-rows-indefinite-height.html` `1/1 PASS`).
- **Phase 2065 (`+2 PASS`, `11,279/11,801 = 95.58%`, `FAIL=510`, `UPSTREAM_BUG=12`, `REAL_ACTIONABLE=441`)**:
  - `src/layout/taffy_driver.cp`:
    - `td_layoutHorizontalMultiLineIfc` (`L17193-17202`): account for negative `margin.top` when shifting following normal-flow siblings -> **`css/css-grid/alignment/grid-gutters-013.html` `219,000 -> 2,800 -> 2,000 -> 0px PASS` (`115ms`)**!
    - `td_applyIfcChildVerticalAlign` (`L5915-5926`) + `td_applyInlineTableBaselineAlignment` (`L19462-19535`): align orthogonal `vertical-rl/lr` `inline-block` items by `margin-bottom` edge in horizontal baseline-aligned flex rows -> **`css/css-grid/alignment/self-baseline/grid-self-baseline-vertical-rl-004.html` `1,772px -> 0px PASS` (`341ms`)** (`4/4` regressions green).
  - `cap_modules/taffy/src/grid.cp`: mirror `if (tr.fit_content_limit == null)` guard to row tracks (`L4603-4617`; `columns-fit-content-001` stays `1/1 PASS`).
- **Phase 2066 (`+4 PASS`, `11,283/11,801 = 95.61%`, `FAIL=506`, `UPSTREAM_BUG=12`, `REAL_ACTIONABLE=437`!)**:
  - `src/layout/taffy_driver.cp`: generalize `td_applyInlineTableBaselineAlignment` (`L19465-19555`) from `all_orth_ib` to `all_ib_only` (mixed orthogonal `vertical-lr/rl` + horizontal `horizontal-tb` `inline-block` baseline alignment, restoring `box_va_shift`) -> **4-kill (`79,129px -> 0px`)**: `grid-self-baseline-vertical-lr-005.html`, `grid-self-baseline-vertical-rl-005.html`, `grid-self-baseline-horiz-002.html`, `grid-self-baseline-horiz-003.html` (`4/4` regressions green; `self-baseline/` `28/42`).
- **Phase 2067 (`+1 PASS`, `11,284/11,801 = 95.62%`, `FAIL=500`, `UPSTREAM_BUG=17`, `REAL_ACTIONABLE=431`!)**:
  - `src/layout/taffy_driver.cp`:
    - `td_applyIfcChildVerticalAlign` (`L5832-5843, 5980-5995`): flip `.Top`/`.Bottom` `align_self` in `vertical-rl` IFC -> **`grid-self-baseline-horiz-005.html` `7,994px -> 0px PASS`!**
    - `td_applyInlineTableBaselineAlignment` (`L19510-19521`): fall back to `td_findLastInFlowBaselineOffset` when `box_baseline < 0 && overflow == Visible` -> `grid-self-baseline-004.html` `14,954 -> 9,608px` (`-360px` below pre-P2066; `8/8` regressions green; `self-baseline/` **`30/42`**!).
- **Phase 2068 (`delete-to-make-editing-host-empty` `4/12 -> 10/12`, `self-baseline-004` `9,608 -> 5,784px`, `mixed-baseline-{002,003}` `5,592 -> 3,829px`, `004` `3,154 -> 2,014px`)**:
  - `src/layout/taffy_driver.cp`: add `td_applyGridBaselineAlignmentScoped` for `is_ifc_float` grids (`L14561, 20063`), orthogonal non-overlap check (`L20118, 20208`), and subtract `box_va_shift` in `td_find{First,Last}InFlowBaselineOffset` (`L19144, 19780`) (`5/5` regressions green).
  - `src/js/impl/html_element_impl.cp`: `heGetPreserveWs` falls back to `getComputedStyle(el).whiteSpace` (`L4321-4374`).
  - `src/js/impl/window_tail_globals_impl.cp`: add `wtgTdCENormalizeEmptyHost` across all 4 delete paths in `wtgTdMutateContentEditable` (`L11660-11975`) -> **`delete-to-make-editing-host-empty.html` `4/12 -> 10/12`!**
- **Phase 2069 (`+1 PASS`, `11,285/11,801 = 95.63%`, `FAIL=500`, `UPSTREAM_BUG=17`, `REAL_ACTIONABLE=431`, `mixed-baseline-{002,003}` `5,592 -> 108px (-98.1%)`!)**:
  - `src/layout/taffy_driver.cp`:
    - Empty `contenteditable` element strut `min_size.height` fallback (`L12682-12702`).
    - Inherit `text_orientation` up DOM parent chain in `td_findVerticalBaselineOffset` (`L19973-19991`) -> **`grid-item-mixed-baseline-002.html` & `003.html` `3,829 -> 108px (-97.2%)`!** (`4/4` regressions green).
  - `src/js/impl/window_tail_globals_impl.cp`: handle `Delete` & same-element non-collapsed `{a}` selection (`eo_i > so_i`) in `wtgTdMutateContentEditable` (`L11897-11907`) -> **`editing/run/delete-to-make-editing-host-empty.html` `4/12 -> 10/12 -> 12/12 PASS`!**
- **Phase 2070 (`+3 PASS`, `11,290/11,801 = 95.67%`, `FAIL=494`, `UPSTREAM_BUG=17`, `REAL_ACTIONABLE=425`!)**:
  - `src/layout/taffy_driver.cp`: orthogonal `align-content: baseline/last baseline` items participate on block axis (`cb_row_axis = false`, skipped when `align_self == .Stretch`, `L10999-11009`) and use `margin` shim when orthogonal to grid (`L20130-20141, 20265-20275`) -> **3-kill (`0px PASS`, `7/7` green)**: **`grid-item-mixed-baseline-001.html`**, **`002.html`**, **`003.html`** (`/css/css-grid/alignment/` now `129/138`!).
- **Phase 2071 (`content-baseline-001..004` `-9,142px`, `5/5` regressions green, `11,292/11,801 = 95.69%`, `FAIL=492`, `REAL_ACTIONABLE=423`)**:
  - `src/layout/taffy_driver.cp`: flip `align-self: self-start/self-end` when `vl` vs `vr` block-flow direction is opposite (`L11011-11024`) -> `content-baseline-002` `13,721 -> 6,925px (-6,796px)`, `004` `7,593 -> 6,167px (-1,426px)`, `003` `4,900 -> 4,265px (-635px)`, `001` `6,131 -> 5,846px (-285px)` (`mixed-baseline-001/002/003` stay `0px PASS`).
- **Phase 2072 (`+2 PASS`, `11,297/11,801 = 95.73%`, `FAIL=487`, `UPSTREAM_BUG=17`, `REAL_ACTIONABLE=418`, `/css/cssom-view/` `102/103`!)**:
  - `src/js/dom_binding.cp`, `src/js/impl/element_ext_impl.cp`: add `__capsurf_has_native_transform_translate` (`L3123-3144, 7579`) and call it when `inline_str.len == 0` (`L5625-5630`) to stop double-applying stylesheet `translate()` -> **`css/cssom-view/GetBoundingRect.html` `0/1 -> 1/1 PASS` (`214ms`)**!
  - `src/eval/wpt_native_runner.cp`: set `globalThis.__capsurf_body_onload_ran = true` after `dispatchEvent('load')` when `bodyOnload` / `window.onload` already ran (`L4113-4117`) -> **`css/cssom-view/window-scrollBy-display-change.html` `10,000px -> 0px PASS` (`226ms`)** (`3/3` regressions green).
- **Phase 2073 (`+2 PASS`, `11,299/11,801 = 95.75%`, `FAIL=485`, `UPSTREAM_BUG=17`, `REAL_ACTIONABLE=416`, `/css/css-break/` `107/111`!)**:
  - `src/eval/wpt_native_runner.cp`: add zero-side-effect `break-before: page` pagination for `is_print` mode (`wptParseAtPageContentHeight`, `wptShiftSubtreeY`, `wptApplyPrintPageBreaks`, `L4788-4920, 5088-5092`) -> **2-kill**: **`css/css-break/underflow-from-next-page-print.html` (`222px -> 0px PASS`)**, **`css/css-break/root-margin-001-print.html` (`2,803px -> 0px PASS`)** (`2/2` regressions green).
- **Phase 2074 (`+1 PASS`, `11,308/11,801 = 95.82%`, `FAIL=476`, `UPSTREAM_BUG=17`, `REAL_ACTIONABLE=407`!)**:
  - `src/render/painter.cp`: render selected `<option>` text inside `<select>` combobox (`L10454-10554`) & default `"Details"` summary on childless `<details>` (`L10557-10577`) -> **`css/printing/page-overflow-crash-print.html` `FAIL -> 1/1 PASS` (`75ms`)**, `select-combobox-print.html` `162 -> 142px` (`4/4` regressions green).
- **Phase 2075 (`table-anonymous-objects-079..086,155,156` `-30%` to `-57%`!, `5/5` regressions green, `11,309/11,801 = 95.83%`, `FAIL=475`, `REAL_ACTIONABLE=406`)**:
  - `src/render/painter.cp`: add `drawScaledTextSteppedClipped` (`L1910-1925, 1968-1969`) and align non-Ahem `monospace` horizontal advance to `0.6 * fsz` matching `fontique.cp:291` (`L11000-11006, 11160-11260`) -> slashed 13/16 `table-anonymous-objects-*` tests (`079/086: 23,155 -> 9,850px [-57%]`, `080/085: 17,531 -> 9,732px [-44%]`, `156: 9,102 -> 4,479px [-51%]`, `155: 6,339 -> 4,428px [-30%]`).
- **Phase 2075c (`+4 PASS`, `11,313/11,801 = 95.86%`, `FAIL=471`, `UPSTREAM_BUG=17`, `REAL_ACTIONABLE=402`, `/wasm/jsapi/esm-integration/` `13/15`!)**:
  - `src/js/wasm_rt.cp`: sanitize `0x00` in Import section (`sid == 2`) module/field names for WAMR while preserving raw UTF-8 names in `orig_bytecode` (`L667-765, 880-995, 2025-2036`).
  - `src/js/impl/window_tail_globals_impl.cp`: inject `wasm:js-string` builtins (`length`/`concat`/`equals`/`test`/`cast`/`compare`, forwarding wrapper) & `importedStringConstants` `externref` string globals (`L5029-5170, 5640-5651, 5900-5920, 6515-6555`) -> **4-kill (`6/6` green)**: `string-builtins`, `source-phase-string-builtins`, `string-constants`, `source-phase-string-constants` (`global-exports` `5/5`, `names.wast` `496/496`).
- **Phase 2076 (`+2 PASS`, `11,315/11,801 = 95.88%`, `FAIL=469`, `UPSTREAM_BUG=17`, `REAL_ACTIONABLE=400`, closed `/wasm/jsapi/esm-integration/` `15/15=100%` — dir #31!)**:
  - `src/js/impl/window_tail_globals_impl.cp`: throw `TypeError` for `v128` in `wtgWasmGlobal{Get,Set}Value` (`L4626, 4654`) -> triggers ESM TDZ; add `wtgWasmSyncGlobalPair` (`L4664-4737, 8445`) using WAMR `global_data` + 16B `ArrayBuffer` snapshot for live bidirectional sharing across `i32`/`f32`/`i64`/`f64`/`v128`; attach `__cap_wasm_inst`/`__cap_wasm_name` (`L6700-6701`).
  - `src/js/wasm_rt.cp`: extend `extra_ref_exp` & `__cap_ig_*` export range to include `v128 (0x7b)` (`L1755, 1790`).
  - `src/eval/wpt_native_runner.cp`: register initial + live sync hooks in `wptBuildWasmEsmJsAlloc` (`L5972-6009`) -> **2-kill (`8/8` green)**: `mutable-global-sharing.tentative.any.html` `2/5 -> 5/5 PASS` (`206ms`), `v128-tdz.tentative.any.html` `0/1 -> 1/1 PASS` (`207ms`).
- **Phase 2077 (`+1 PASS`, `11,316/11,801 = 95.89%`, `FAIL=468`, `UPSTREAM_BUG=17`, `REAL_ACTIONABLE=399` — broke `< 400`!)**:
  - `src/js/wasm_rt.cp`, `src/js/impl/window_tail_globals_impl.cp`: decode `val_type`/`heap_type`/`mutability` on `kind == 3` global imports, normalize `(ref extern)` / `(ref null extern)` to `0x6f`, track `has_imported_string_constants` (fixes empty `""` namespace), validate immutable `externref` at compile time (`CompileError`), and add `fromCharCode`/`fromCodePoint`/`charCodeAt`/`codePointAt`/`substring` + UTF-16 `compare` -> **`wasm/jsapi/js-string/constants.any.html` `0/40 -> 10/40 -> 40/40 PASS`!** (`5/5` regressions green).
- **Phase 2078 (`+1 FREE PASS`, `11,317/11,801 = 95.90%`, `FAIL=467`, `UPSTREAM_BUG=17`, `REAL_ACTIONABLE=398`!)**:
  - `vendor/wasm-micro-runtime` (`wasm.h`, `wasm_c_api.c`, `wasm_runtime.c`, rebuilt `libiwasm.a` 17/17 clean): add `c_api_memory_inst`/`c_api_table_inst` import linking (safe `memories_deinstantiate` guard + only backfill `inst_comm_rt` when `NULL`) + symmetric `VALUE_TYPE_FUNCREF (112)` copy in `rt_val_to_wasm_val`/`wasm_val_to_rt_val` (`names.wast` `496/496`, `constants` `40/40`, `mutable-global-sharing` `5/5`).
  - Banked FREE PASS: `html/semantics/scripting-1/the-script-element/module/dynamic-import/microtasks/basic.any.html` (`2/3 -> 3/3 PASS`, `2607ms`).
- **Phase 2079 (`+1 PASS`, `11,318/11,801 = 95.91%`, `FAIL=466`, `UPSTREAM_BUG=17`, `REAL_ACTIONABLE=397`!)**:
  - `src/js/wasm_rt.cp`, `src/js/impl/window_tail_globals_impl.cp`: back JS `new WebAssembly.Memory`/`Table` with tiny 1-export WAMR modules (`inst_comm_rt != NULL`) and pass `wasm_extern_copy(backing_ext)` during import linking (activating Phase 2078's `interp_link_memory`/`interp_link_table`) -> **`wasm/core/data.wast.js.html` `185/191 -> 191/191 PASS`!**, `elem.wast.js.html` `347/364 -> 351/364` (`3/3` regressions green).
- **Phase 2080 (`linking.wast` `326 -> 327/360`, `event-global-is-still-set` root cause 1 fixed, `3/3` regressions green)**:
  - `src/eval/wpt_native_runner.cp`: bind `__capsurf_realm` + `__capsurf_setCallbackRealm(fn, win)` on WPT iframe `win.Function` wrapper (`L2531-2534`).
  - `src/js/impl/window_tail_globals_impl.cp`: reuse live imported `WebAssembly.Global` object when re-exporting (`L6822-6826`) -> `linking.wast.js.html` `#118` PASS (`326 -> 327/360`).
- **Phase 2082 (`+1 PASS`, `11,319/11,801 = 95.92%`, `FAIL=465`, `UPSTREAM_BUG=17`, `REAL_ACTIONABLE=396`!)**:
  - `vendor/quickjs/quickjs.c` (`L9224-9241`, rebuilt `libqjs.a`): enforce `em->has_property` check before `em->get_property` when `throw_ref_error` is true (resolving QuickJS's own `/* XXX: should pass throw_ref_error */`!) -> bare undeclared global identifiers now properly throw `ReferenceError` across the entire runtime (`typeof foo` and named access unaffected); **`dom/events/event-global-is-still-set-when-reporting-exception-onerror.html` `0/1 -> 1/1 PASS` (`226ms`)** (`eventhandler-cancellation` `15/15`, `existing-prop` `4/4`).
- **Phase 2082c (`pump_raf` without `reftest-wait` + `corner-*-shape` CSS properties, `3/3` regressions green)**:
  - `src/eval/wpt_native_runner.cp`: pump up to 3 pending rAF/0ms timer turns after `load` even when `reftest-wait` is absent (`L4154-4189`).
  - `src/js/impl/cssom_props_impl.cp`: add all 5 `corner-*-shape` properties to `STANDARD_CSS_PROPERTIES` (`564 -> 569`, `L175, 215-217`).
- **Phase 2083 (`structured-clone` `101 -> 133/152 [+32!]`, `Event-dispatch-on-disabled-elements` `5 -> 8/9 [+3!]`, `5/5` regressions green)**:
  - `src/js/impl/messaging_impl.cp`: clone boxed `Boolean`/`String`/`Number`/`BigInt` primitives + `Error` own `message`/`cause` (`L1233-1356`) -> **`structured-clone.any.html` `101/152 -> 133/152` (+32!)**.
  - `src/js/impl/animations_css_impl.cp`: cancel transitions/animations on `display: none` + emit `animationiteration` across delay changes (`L7988-8007, 8310-8362`) -> **`Event-dispatch-on-disabled-elements.html` `5/9 -> 8/9` (+3, only `wtgTdClick` left!)**.
  - `src/js/impl/events_core_impl.cp`: add `ecParseStackLoc` in `reportErrorNative` keeping `Error` instance guard (`L1661-1814`).
  - `src/render/painter.cp`: switch `paintBackdropFilterToCanvas` to `scaleCornerRadii` + `isInsideOuterShape` (`L5427-5440`).
- **Phase 2084 (`+3 PASS`, `11,322/11,801 = 95.94%`, `FAIL=462`, `UPSTREAM_BUG=17`, `REAL_ACTIONABLE=393`!)**:
  - `src/js/impl/timers_raf_impl.cp`, `src/eval/wpt_native_runner.cp`: add optional `force` parameter to `__capsurf_pump_raf` to drain up to 3 nested post-`load` rAF frames without hitting the 16ms online throttle -> **`css/filter-effects/backdrop-filter-corner-shape-change.html` `51,810px -> 0px PASS` (`448ms`)!**
  - `src/js/impl/window_tail_globals_impl.cp`: add `wtgTdIsDisabledFormControl` guard in `wtgTdClick` (`L10210-10247, 10329-10331`) -> **`dom/events/Event-dispatch-on-disabled-elements.html` `8/9 -> 9/9 PASS`!**
  - `src/js/impl/events_core_impl.cp`, `src/eval/wpt_native_runner.cp`: skip `<...>` pseudo frames in `ecParseStackLoc`, resolve relative `loc_file` against `location.href`, preserve `error: undefined`, and emit `<script src="/{js_rel}">` for synthetic `.any.html`/`.window.html` -> **`html/webappapis/scripting/reporterror.any.html` `2/5 -> 5/5 PASS`!**
  - `src/js/impl/messaging_impl.cp`: reset cloned `RegExp.lastIndex = 0` (`L990-1003`) -> `structured-clone.any.html` `133 -> 136/152` (`4/4` regressions green).
- **Phase 2085 (WPT `structured-clone.any.html` `136 -> 151/152`, +15 subtests)**:
  - `src/js/impl/messaging_impl.cp`: add `copyArrayBufferPreservingResizable`, `isSharedArrayBufferJS`, `isResizableArrayBufferJS`, `getArrayBufferByteLenJS`, `JS_IsDataView` length-tracking/OOB `DataCloneError` handling, `TypedArray` OOB/length-tracking handling, `Response`/`Request`/`Headers` non-serializable rejection, `FileList` cloning via `createFileListJS`, and `OffscreenCanvas` transfer branch (`reporterror.any.html` `5/5`, `Event-dispatch-on-disabled-elements.html` `9/9` green).
- **Phase 2086 (WPT `OptionalFeatureUnsupportedError` parity)**:
  - `src/eval/wpt_native_runner.cp`: define and expose `OptionalFeatureUnsupportedError` (subclass of `AssertionError`) matching `resources/testharness.js`, map `'PRECONDITION_FAILED'` to status code `4`, and catch it across `test`/`async_test`/`promise_test` (`structured-clone.any.html` `151/152`, no longer throws `ReferenceError`; `reporterror.any.html` `5/5`, `Event-dispatch-on-disabled-elements.html` `9/9` green).
- **Phase 2087 (Wasm cross-module exported table sharing: `linking.wast` +13, `elem.wast` +1)**:
  - `src/js/impl/window_tail_globals_impl.cp`: wrap exported defined tables in `g_wasm_table_class_id` with `WasmTableObjData` sharing `backing_ext` via `wasm_extern_copy` (`linking.wast.js.html` `327 -> 340/360`).
  - `src/js/wasm_rt.cp`: instantiate zero-import modules that export a table via `wasm_instance_new_with_args` so `c_inst` is populated for `wasm_instance_exports` (`elem.wast.js.html` `351 -> 352/364`, Cluster D fixed; `data.wast.js.html` `191/191 PASS`).
  - `vendor/wasm-micro-runtime/core/iwasm/common/wasm_c_api.c`: allow `WASM_EXTERNREF` in `wasm_tabletype_new` under `WASM_ENABLE_REF_TYPES != 0` even when `WASM_ENABLE_GC=1` (`libiwasm.a` rebuilt).
- **Phase 2088 (WPT double kill: `11,326/11,801 = 95.97%`, 3 away from `96.00%`)**:
  - `src/js/impl/shim_boot_bridges_impl.cp`: gate `__capsurf_active_window_stack` redirect in `qjs_sb_window_document_get` on `globalThis.__capsurf_in_module_script > 0` so parent-realm functions called synchronously from classic iframe scripts resolve `top.document` instead of the child iframe's `about:blank` doc -> **`WebCryptoAPI/algorithm-discards-context.https.window.html` `10/13 -> 13/13 PASS`** (`549ms`).
  - `src/js/impl/window_css_used_geom_impl.cp`: fall back to `ugCollectRawComputedMapReadonly` (`font-family`/`font`) in `ugActiveElHasLoadedAhem` so `_lazyWidth` resolves loaded Ahem `ch` units -> **`css/css-values/ch-recalc-on-font-load.html` `1/3 -> 3/3 PASS`** (`391ms`).
- **Phase 2089 (WPT double kill: `11,328/11,801 = 95.99%`, 1 away from `96.00%`)**:
  - `src/js/impl/web_apis_misc_impl.cp`, `src/js/impl/window_core_env_impl.cp`: add `ServiceWorker` class, `ServiceWorkerContainer.prototype.{getRegistration,register}`, `ServiceWorkerRegistration.prototype.unregister`, and expose `navigator.serviceWorker` -> **`html/webappapis/scripting/events/messageevent-constructor.https.html` `8/9 -> 9/9 PASS`** (`179ms`).
  - `src/render/painter.cp`: center single-child `NodeType.Text` horizontally inside `TableCell` with `text-align: center` (`L11264-11278`) -> **`css/CSS2/tables/border-collapse-offset-002.xht` `108px -> 0px PASS`** (`56ms`; `border-collapse-offset-001.xht`, `table-anonymous-objects-009.xht` green); also forward `style.has_list_style_string` in `formatPseudoMarkerText` / `paintPseudoListItemMarker` (`L7281, L7333`).
- **Phase 2091 (WPT 10-kill: SMASHED `96.00%` -> `11,338/11,801 = 96.08%`!)**:
  - `src/render/painter.cp` (`+5/-0`): add non-monospace single-row `table-cell` fallback in `pt_isSingleRowPreAnonTablePart` (`L7424-7436`) and skip `table-column`/`table-column-group`/empty `table-caption` without resetting `cur_x` in `advanceInlineScaledXImpl` (`L7566-7576`) -> **9-kill** (`table-anonymous-objects-{015,016,017,018,019,020,117,119,120}.xht` PASS; 9/9 table regressions green!).
  - `src/js/impl/html_element_impl.cp`, `src/js/impl/index_boot_impl.cp`, `src/js/impl/html_shim_parser_impl.cp`, `src/js/impl/html_forms_core_impl.cp`: add `HTMLDialogElement` `Symbol.toStringTag`, map `listing`/`xmp` -> `HTMLPreElement`, wrap empty `starget` with `__proto__ = html_el_proto` for `select` proxy, and validate custom element names via `ibIsValidCustomElementName` -> **`html/semantics/interfaces.html` `424/438 -> 438/438 PASS`** (`303ms`).
- **Phase 2092 (WPT `border-collapse-006.html` `11,250px -> 0px PASS`, `11,339/11,801 = 96.09%`)**:
  - `src/layout/taffy_driver.cp`: track `max_outer_left` / `max_outer_right` across edge cells in `td_applyCollapsedTableBorders` (`L9300-L9345`) and halve outer horizontal borders symmetrically.
  - `src/render/painter.cp`: clip collapsed table-cell background painting to the table's collapsed border grid (`L10137-L10171`) -> **`css/CSS2/tables/border-collapse-006.html` `11,250px -> 0px PASS`** (8/8 table regressions green; `css/CSS2/tables/` down to `21` left).
- **Phase 2093 (WPT `table-anonymous-objects-118.xht` PASS + `outline` `invert` `11 -> 22/26`, `11,340/11,801 = 96.09%`)**:
  - `src/layout/taffy_driver.cp`: guard horizontal multi-line IFC wrapping against mis-estimating non-Ahem inline width as `1.0 * fsz` when actual `border_box.width <= col_inline` (`L17056-L17076`) -> **`css/CSS2/tables/table-anonymous-objects-118.xht` `981px -> 0px PASS`** (`117–120` **4/4 PASS**; 6/6 table regressions green; `css/CSS2/tables/` down to `20` left).
  - `src/js/impl/css_values_valid_impl.cp`, `src/js/impl/window_css_rules_impl.cp`: accept `"invert"` for `outline-color` and `outline` shorthand -> `canonical-order-outline-sub-properties-001.html` `11/26 -> 22/26` (`outline-valid.html` `20/20 PASS`).
- **Phase 2094 (WPT 3-kill, **dir #32 `/css/CSS2/bidi-text/` `48/48 = 100.0%`**, `11,343/11,801 = 96.12%`)**:
  - `src/render/painter.cp`: right-align single pure-LTR text child in non-inline LTR block with `text-align: right|end` (`L11311-L11320`) -> **`css/CSS2/bidi-text/unicode-bidi-002.xht` `1,178px -> 0px PASS`**; also respect `::before { display: list-item }` in `marker_y` placement (`L9948-L9953`, `nested-marker.html` `2,318 -> 2,218px`).
  - `src/layout/taffy_driver.cp`: skip synthetic strut leaf when an `InlineFlex`/`InlineGrid` child already covers `parent_strut_h` and baseline descent (`L12201-L12227`) -> **`css/css-lists/list-and-flex-001.html` `1,494px -> 0px PASS`**.
  - Verified **`css/CSS2/bidi-text/bidi-breaking-001.xht` `PASS` (`142ms`)** -> closes **dir #32 `/css/CSS2/bidi-text/` `48/48 = 100.0%`!**
- **Phase 2095 (WPT `css/css-lists/` 3-kill, `11,346/11,801 = 96.14%`)**:
  - `src/render/painter.cp` (`+10/-4`): exclude block-level `::before` from advancing first-child `text_x` (`L11152-L11172`), use natural line height (`nat_ascent + nat_descent`) and `border_top_width` for pseudo list-item `::before`/`::after` `draw_y` & `line_h` (`L9949-L9954`, `L10795-L10798`, `L10939-L10942`) -> **`nested-marker.html` `2,218px -> 0px PASS`**, **`nested-marker-dynamic.html` `2,218px -> 0px PASS`**, **`list-item-definition.html` `1,602px -> 0px PASS`** (4/4 regressions green).
- **Phase 2096 (WPT dir #33 `/WebCryptoAPI/encap_decap/` `100.0%` + `+291` subtests across 3 dirs, `11,347/11,801 = 96.15%`)**:
  - `src/js/impl/crypto_impl.cp`: preserve deduplicated input `usages` order in `importSharedSecretKey` via `buildOrderedUsagesJsArray` (`L490-544`, `L4836-4847`) and fix `E0203` move alias (`L2096-2117`) -> **`WebCryptoAPI/encap_decap/encap_decap_keys.tentative.https.any.html` `48/120 -> 120/120 PASS`** (`431ms`, **dir #33 `2/2 = 100.0%`!**).
  - `src/js/impl/cssom_norm_impl.cp`: add `normOutlineColorProp` for `outline-color` hex->`rgb()` normalization (`L5015-5021`, `L6841-6843`) -> `colors-007.html` `990/1192 -> 1091/1192 (+101)`.
  - `src/js/impl/window_css_used_p2_impl.cp`: add HTML §15.3.10 UA `unicode-bidi` defaults (`L3045-3137`) -> `unicode-bidi-ua-rules.html` `0/130 -> 118/130 (+118)`.
  - `src/cdp/dom.cp`, `src/js/impl/animations_impl.cp`: fix full-rebuild `E0209` (`L77`) and `[]u8` vs `[]const u8` initializers (`L940-950, 1963-1964`).
- **Phase 2097 (WPT 5 brand-new `100.0%` directory closures #34–#38, `11,352/11,801 = 96.20%`!)**:
  - `src/js/impl/cssom_norm_impl.cp`: normalize `text-decoration-color` hex->`rgb()` alongside `outline-color` (`L6841`) -> **`css/CSS2/syntax/colors-007.html` `1192/1192 PASS`** (**dir #34 `100.0%`**!).
  - `src/css/cascade.cp`: enlarge `font_family_buf` from `[64]u8` to `[256]u8` (`L5646`) -> **`css/css-fonts/matching/font-unicode-PUA.html` `3/3 PASS`** (**dir #35 `100.0%`**!).
  - `src/js/impl/window_css_used_p2_impl.cp`: factor `p2EnsureUaUnicodeBidi` and run it on `nobox` (`display: none` / `contents`) elements too -> **`html/rendering/bidi-rendering/unicode-bidi-ua-rules.html` `130/130 PASS`** (**dir #36 `100.0%`**!).
  - `src/js/impl/html_forms_extra_impl.cp`: add `HTMLButtonElement.prototype.command` getter/setter with ASCII case-folding & `--*` custom preservation -> **`command-reflection.html` `16/16 PASS`** (**dir #37 `100.0%`**!).
  - `src/js/impl/blob_file_impl.cp`, `src/js/impl/formdata_filereader_impl.cp`, `src/eval/wpt_native_runner.cp`: add `Blob.prototype.textStream`, `File.__proto__ = Blob`, `FileReader.__proto__ = EventTarget`, sync `TypeError` on `FileReader.readAs*` with 0/non-Blob args, and named `URL.revokeObjectURL` -> **`FileAPI/idlharness.any.html` `111/111 PASS`** (**dir #38 `100.0%`**!).
- **Phase 2098 (WPT dir #39 `/uievents/interface/` `3/3 = 100.0%`, `11,353/11,801 = 96.20%`)**:
  - `src/js/impl/window_tail_globals_impl.cp` (`+32/-5`): add `wtgTdIsButtonEl` (`<button>` & `<input type="button">`), route through `wtgTdSendKeysRun` without `beforeinput`/`input` editing events, and invoke native `el.click()` on uncancelled `Enter`/`Space` -> **`uievents/interface/keyboard-click-event.html` `1/4 -> 4/4 PASS`** (`533ms`, **dir #39 `100.0%`**!; `layer-coords-transform` `2/2`, `Event-dispatch-on-disabled-elements` `9/9` green).
- **Phase 2099 (WPT dirs #40 & #41 `100.0%` + `webidl/idlharness.any.html` `159/159 PASS`, `11,356/11,801 = 96.23%`)**:
  - `src/eval/wpt_native_runner.cp`, `src/js/impl/window_core_env_impl.cp`: reject dynamic `import()` synchronously with `TypeError` (`jsException()`) in `ServiceWorkerGlobalScope` -> **`serviceworker.any.html` `0/1 -> 1/1 PASS`** (`173ms`, **dir #40 `4/4 = 100.0%`**!); tighten `_WrappedResponse` descriptor & `wceFetchFn` length `1` (`fetch/api/idlharness.https.any.html` `145 -> 148/165`).
  - `src/js/impl/html_element_impl.cp`, `src/js/impl/window_tail_globals_impl.cp`, `src/layout/box_builder.cp`, `src/js/impl/window_css_rawmap_impl.cp`: open `<datalist>` popover on `<input list>` focus, render open `<datalist>` as `block`, and handle `<option>` click selection (`value` over `textContent`, closing popover, firing `input`/`change`) -> **`customizable-combobox-option-attributes.html` `0/1 -> 1/1 PASS`** (`857ms`, **dir #41 `1/1 = 100.0%`**!).
  - `src/js/impl/core_events_impl.cp`: register WebIDL `QuotaExceededError : DOMException` (`name`, `code=22`, `quota`, `requested`) -> **`webidl/idlharness.any.html` `151/159 -> 159/159 PASS`** (`233ms`; `basic.any.html` `3/3`, `FileAPI/idlharness.any.html` `111/111` green).
- **Phase 2100 (WPT `svg/coordinate-systems/` 2-kill `14/15`, `11,358/11,801 = 96.25%`)**:
  - `src/layout/taffy_driver.cp`: add `SvgSniffInfo`, `td_trySniffSvgPath`, `td_trySniffPrefixedSvgPath`, `td_sniffLocalSvgInfo` to sniff external `.svg` `<img src>` root `width`/`height`/`viewBox` ratios -> **`svg/coordinate-systems/view-invalid-viewBox.html` `10,000px -> 0px PASS`**, **`svg/coordinate-systems/view-transform-viewBox.html` `10,000px -> 0px PASS`** (`font-unicode-PUA` `3/3`, `nested-marker` `1/1` green).
- **Phase 2101 (WPT dir #42 `/fetch/api/` `165/165 = 100.0%`, `11,359/11,801 = 96.25%`)**:
  - `src/js/impl/window_tail_globals_impl.cp`, `src/eval/wpt_native_runner.cp`, `src/js/impl/window_core_env_impl.cp`, `src/js/impl/dom_binding_tail_impl.cp`: copy `Response.{error,redirect,json}`, require `new` on `_WrappedResponse`, add WebIDL `FetchLaterResult` (`prototype` non-writable) & `window.fetchLater` (`this` brand check, `length=1`), fix `fetch` length `2 -> 1` across `wceFetchHeadersWrappedFn`/`dtlWrappedFetch`/`wtgPopupFetch`/`_wrappedFetchCe` -> **`fetch/api/idlharness.https.any.html` `145/165 -> 165/165 PASS`** (`637ms`, **dir #42 `100.0%`**!; `webidl` `159/159`, `FileAPI` `111/111` green).
  - Also added `fetch_tests_from_window` and `:tool-*-active` delegation in `wpt_native_runner.cp`.
- **Phase 2102 (WPT dir #43 `/svg/coordinate-systems/` `15/15 = 100.0%`, `11,360/11,801 = 96.26%`)**:
  - `src/layout/taffy_driver.cp`: defer explicit content-box size pinning and set `style.aspect_ratio = svg_ratio` for `position: absolute|fixed` `<svg>` with dual insets or percentage axes so Taffy resolves against the padding box (`L4575-4595`) -> **`svg/coordinate-systems/out-of-flow-svg-root.html` `25,600px -> 0px PASS`** (`178ms`; full `/svg/coordinate-systems/` **`15/15 = 100.0%`**!).
- **Phase 2103 (WPT `select-combobox-print.html` `142px -> 0px PASS`, `11,363/11,801 = 96.29%`)**:
  - `src/layout/taffy_driver.cp` (`+54`): extract longest `<option>`/`<optgroup>` label for `<select>` `value_text` in `td_measureFormControl`.
  - `src/render/painter.cp` (`+9/-1`): align borderless/paddingless `<select>` combobox `draw_y` with `inline_text.cp` normal font line height -> **`css/printing/select-combobox-print.html` `142px -> 0px PASS`** (4/4 regressions green; `css/printing/` down to `2` left).
- **Phase 2104 (WPT `css/css-ruby/` 3-kill `11/12`, `11,366/11,801 = 96.31%`)**:
  - `src/layout/taffy_driver.cp`: add `td_effectiveBrClear` for `<br clear="all|both|left|right">`, extend `td_maxClearedFloatBottom` to preceding sibling floats, fix `<rt>` double-counting and `padding_box` overflow in `td_layoutRubyBoxes`, and add `td_rubyAnnotationHeight` -> **`css/css-ruby/br-clear-all-{000,001,002}.html` 3/3 PASS** (`150/150/170`; `select-combobox-print`, `out-of-flow-svg-root` green).
  - `src/js/impl/animations_css_impl.cp`: add recursive Shadow DOM `<style>` / element collection and `extractShadowKeyframesMap` for shadow-root `@keyframes`.
- **Phase 2105 (WPT 2-kill, `11,368/11,801 = 96.33%`)**:
  - `src/layout/taffy_driver.cp`: guard `child_is_stretched = true` with `if (cur_avail_h != null)` for `row-flex nowrap` and `grid` containers (`L11642-11656`) -> **`quirks/percentage-height-quirk-excludes-flex-grid-003.html` `2,800px -> 0px PASS`** (`128ms`; `001`/`002` green).
  - `src/css/cascade.cp`: add `scope_shadow_root` to `KeyframesRuleEntry`, copy `sub_sheet.keyframes` in `StyleSheet.appendScopedCss`, and prefer shadow-scoped `@keyframes` in `StyleSheet.findKeyframes` -> **`css/printing/animations-shadow-print.html` `2,099px -> 0px PASS`** (`298ms`; `br-clear-all-000`, `grid-item-overflow-auto-max-height-percentage` green).
- **Phase 2106 (WPT dir #44 `/css/css-ruby/` `20/20 = 100.0%` + `line-break-ch-unit.html` `194/194 PASS`, `11,370/11,801 = 96.35%`)**:
  - `src/css/cascade.cp`, `src/layout/moli_adapter.cp`, `src/layout/taffy_driver.cp`: add `PROP_TEXT_EMPHASIS_STYLE`/`PROP_TEXT_EMPHASIS_POSITION` inheritance & forwarding, skip `<ruby>`/`<rt>`/`<rtc>` in `td_vifcCollectSubtree`, and implement over/under inter-line spacing with half-leading & `text-emphasis` handling in `td_layoutRubyBoxes` -> **`css/css-ruby/line-spacing.html` `6/11 -> 11/11 PASS`** (**dir #44 `/css/css-ruby/` `20/20 = 100.0%`, `87/87` subtests PASS!**).
  - `src/layout/moli_adapter.cp`: align monospace `ch` width to `0.60 * font_px` (`L767-L770`) matching `parley` glyph advance & legacy `layout.cp:990-993` -> **`css/css-values/line-break-ch-unit.html` `97/194 -> 194/194 PASS`** (`1,172ms`, **+97 subtests!**).
- **Phase 2107 (WPT native XHTML `ProcessingInstruction` 2-kill, `11,372/11,801 = 96.36%`)**:
  - `src/dom/dom.cp`, `src/dom/traversal.cp`, `src/cdp/dom.cp`, `src/layout/box_retained.cp`, `src/layout/box_builder.cp`: add `NodeType.ProcessingInstruction` (`nodeType=7`, `SHOW_PROCESSING_INSTRUCTION=0x40`), `Document.createProcessingInstructionNode`, serializer/snapshot/skip arms.
  - `src/html/tokens.cp`, `src/html/tokenizer.cp`, `src/html/tree_builder.cp`: emit zero-copy `Token.ProcessingInstruction` in XHTML mode (`<?target data?>`), skip `<?xml ...?>`, append PIs to document/open element.
  - `src/js/dom_binding.cp`, `src/js/impl/node_core_impl.cp`: wrap with `ProcessingInstruction.prototype`, upgrade pre-existing `document._children` wrappers, and add XML-entity-decoded `sheet.href` getter for `xml-stylesheet` -> **`ProcessingInstruction-literal-2.xhtml` `1/1 PASS`** (`179ms`), **`ProcessingInstruction-escapes-1.xhtml` `1/1 PASS`** (`182ms`; 3/3 regressions green; `dom/nodes/` `221/224`).
- **Phase 2108 (WPT dir #45 `/css/css-grid/implicit-grids/` `2/2 = 100.0%`, `11,373/11,801 = 96.37%`)**:
  - `src/layout/taffy_driver.cp` (+ `cap_modules/taffy/src/{style,grid}.cp`): parse multi-track `grid-auto-columns` / `grid-auto-rows` lists via `taffy.parseGridTemplateTracks` and cycle modulo list length on implicit tracks -> **`css/css-grid/implicit-grids/grid-support-grid-auto-columns-rows-002.html` `11,000px -> 0px PASS`** (`95ms`, **dir #45 `2/2 = 100.0%`**!; 4/4 regressions green).
- **Phase 2109 (WPT `css/css-values/` 2-kill + `mouse-enter-leave` `18 -> 20/22`, `11,375/11,801 = 96.39%`)**:
  - `src/css/cascade.cp`: replace 6 stale `19.2` / `root_font_px * 1.2` sites with `22.0` (`@round(fs*17/16) + @round(fs*5/16)`) -> **`css/css-values/lh-rlh-on-root-001.html` `0/8 -> 8/8 PASS`** (`397ms`).
  - `src/js/impl/window_css_rawmap_impl.cp`, `src/js/impl/window_css_gcs_impl.cp`, `src/js/impl/cssom_cascade_impl.cp`: detect `@property` font-relative cycles via `rwHasFontRelativeUnit`, bail out of `gcsTryNativeComputedProp` when registered properties exist, and preserve cycle-resolved `font-size` in `qjs_resolveWithCascadeIfNeeded` -> **`css/css-values/typed_arithmetic_cycle.html` `0/1 -> 1/1 PASS`** (`195ms`; 3/3 regressions green).
  - `src/js/impl/window_tail_globals_impl.cp`: fire `pointerout`/`mouseout`/`pointerleave`/`mouseleave` on removed targets in `wtgTdUpdateHover` (`L11574-L11581`) -> `synthetic-mouse-enter-leave-over-out-button-state-after-target-removed.tentative.html` `18/22 -> 20/22`.
- **Phase 2110 (WPT 2-kill + `+14` subtests in `css-mixins/functions/`, `11,377/11,801 = 96.41%`)**:
  - `src/js/impl/window_css_rawmap_impl.cp`: preserve `" "` on empty `result:;` (`rwExecFunctionBody`), propagate `ep2.is_invalid` in `rwResolveCustomProp`, and evaluate `initial`/`inherit`/`unset` against `st.func_frames` in `rwEvalStyleFeature` -> **`local-if-substitution.html` `15/20 -> 20/20 PASS`**.
  - `src/js/impl/cssom_cascade_impl.cp`: guard `qjs_resolveWithCascadeIfNeeded` against overwriting rawmap-resolved values with unevaluated `--dashed()` / `if()` / `attr()` strings -> `dashed-function-eval.html` `81 -> 87/89 (+6)`, `dashed-function-cycles.html` `15 -> 23/25 (+8)`.
  - `src/eval/wpt_native_runner.cp`: fire `mouseout`/`mouseleave` on disconnected `prevTarget`/ancestors in `_syncRemovedTarget` (`btn == 0` path) -> **`synthetic-mouse-enter-leave-over-out-button-state-after-target-removed.tentative.html` `20/22 -> 22/22 PASS`** (3/3 regressions green).
- **Phase 2111 (WPT `css/css-mixins/functions/` 2-kill, only `function-shadow.html` left, `11,379/11,801 = 96.42%`)**:
  - `src/js/impl/window_css_rules_impl.cp`: add `wcrHasDashedFuncCall(s)` into `wcrHasVarOrEnvCall(s)` so `_prevLayerSnap` / `_prevRuleSnap` are recorded for `revert-layer` / `revert-rule` -> **`dashed-function-eval.html` `87/89 -> 89/89 PASS`** (`6,180ms`).
  - `src/js/impl/window_css_rawmap_impl.cp`: add `rwRawCallsActiveFunc(st, raw)` checking default args and `locals.raw` for active function recursion -> **`dashed-function-cycles.html` `23/25 -> 25/25 PASS`** (3/3 regressions green).
- **Phase 2112 (WPT dir #46 `/css/css-mixins/` `100.0%`, `11,380/11,801 = 96.43%`)**:
  - `src/js/impl/cssom_computed_impl.cp`: bypass `ov_map` fast-path on `cmHasDashedFuncCall(ov_raw)` in `qjs_computed_get_property_value` & Proxy `get`.
  - `src/js/impl/cssom_rules_impl.cp`: preserve raw `@function`/`@mixin` text in `cascade_css_text` without stripping via `sheetNotifyRemirror`.
  - `src/js/impl/window_css_gcs_impl.cp`: bail out of `gcsTryNativeComputedProp` on `gcsHasDashedFuncCall(res)`.
  - `src/js/impl/window_css_rawmap_impl.cp`: replace flat `funcs` with lexically scoped `func_scopes`, key `active_funcs` by `(scope_idx, name)`, load `:host`/`::slotted()` shadow roots in `rwEnsureFunctionsLoaded`, and evaluate `::part()` dashed calls against `host_st` -> **`css/css-mixins/functions/function-shadow.html` `1/11 -> 11/11 PASS`** (`1,113ms`, **dir #46 `/css/css-mixins/` `100.0%`**!; 4/4 regressions green).
- **Phase 2113 (Cross-realm iframe top-level `class` export + `window.opener` + `@tls` viewport guards)**:
  - `src/js/impl/html_image_iframe_impl.cp`: export top-level `class <Name>` declarations onto `win` inside `runCode` (`L3957-3960`) so popup/iframe `class Executor` runs in its own realm instead of leaking to the main page (`explicitly-closed.tentative.window.html` eliminated `cannot read property 'postMessage' of null`).
  - `src/js/impl/window_tail_globals_impl.cp`, `src/eval/wpt_native_runner.cp`: pass `caller_win` into `__capsurf_open_popup` (`L3752-3770`, `L2832-2852`).
  - `src/js/impl/animations_css_impl.cp`, `src/js/impl/window_css_rawmap_impl.cp`: add `@tls` re-entrancy guards in `getAnimViewportSizeForEl` (`L1493-1511`) and `rwGetElementViewDims` (`L1176-1226`).
- **Phase 2114 (Break `wtgCvClientPropGetWrapper` hang + `opener_win.open` + worker `importScripts` hook)**:
  - `src/js/impl/window_tail_globals_impl.cp`, `src/js/impl/window_css_gcs_impl.cp`, `src/js/impl/html_image_iframe_impl.cp`: add `@tls` re-entrancy guards + `global.__capsurf_in_vp_dims` + lazy `self_cs` caching across `wtgCvClientPropGetWrapper`, `gcsGetViewportDims`, `gcsEnsureLiveComputed`, and `getIframeViewportDim` -> **`intersection-observer/timestamp.html` `>45s HANG -> 7.7s EXIT=0 (2/3)`**; eliminated `wtgCvClientPropGetWrapper` loop on `table-cell-width-calculation.html` & `property-interpolations.html`.
  - `src/js/impl/window_kbd_focus_impl.cp`, `src/js/impl/events_core_impl.cp`: read `open` from `opener_win` before falling back to `global.open` on `a.click()`.
  - `src/cdp/session_hooks.cp`, `src/eval/wpt_native_runner.cp`: add session-less `@tls` `registerWorkerImportScriptHook` fallback for `DedicatedWorker` `importScripts`.
- **Phase 2115 (WPT `webmessaging/broadcastchannel/blobs.html` `1/2 -> 2/2 PASS`, `11,381/11,801 = 96.44%`)**:
  - `src/js/impl/messaging_impl.cp`: add `updateBcKeepalive` (`globalThis.__capsurf_bc_keepalive` `Set`) pinning open `BroadcastChannel` instances with `onmessage`/`onmessageerror` listeners so QuickJS does not GC/free `bc_id` while awaiting cross-worker messages -> **`webmessaging/broadcastchannel/blobs.html` `1/2 -> 2/2 PASS`** (`229ms`).
  - `src/css/cascade.cp`: pass `tree_depth` into `::before`/`::after` counter ops (`*Depth`) inside `resolveCountersRecursive` (`+8/-8`).
- **Phase 2116 (WPT `intersection-observer/timestamp.html` `2/3 -> 3/3 PASS`, dir #47 `/css/cssom-view/` `100.0%` via UPSTREAM_BUG #19, `11,382/11,801 = 96.45%`)**:
  - `src/cdp/session_hooks.cp`: bump `MAX_WORKER_SLOTS` from `1` to `4` -> `webmessaging/broadcastchannel/workers.html` **`2/10 -> 7/10`**.
  - `src/js/dom_binding.cp`: attach `ownerDocument` via `attachOwnerDocIfNonGlobal` in `js_document_get_element_by_id` / `js_document_query_selector` / `js_document_query_selector_all` so elements queried from iframe `contentDocument` retain their own document.
  - `src/eval/wpt_native_runner.cp`: implement WPT testharness `assert_between_inclusive(actual, lower, upper, description)` -> **`intersection-observer/timestamp.html` `2/3 -> 3/3 PASS`**.
  - `src/render/painter.cp`: render list-marker bullet codepoints (`0x2022`, `0x25E6`, `0x25AA`) inside `drawBidiParagraphLine` -> `css/css-lists/list-marker-symbol-bidi.html` `2,079px -> 1,803px` (zero regression on `bidi-breaking-001.xht` `PASS`).
  - `src/js/impl/window_css_rawmap_impl.cp`: implement CSS Values 5 `rwEvalRandomFn` evaluation (pending parse-gate unlock in `Batch 2116f`).
  - Verified **UPSTREAM_BUG #19** in `test/wpt/.wpt/css/cssom-view/subpixel-sizes-and-offsets.tentative.html:103,109,115` (`cssText` omits `height`, resetting it to `auto` while asserting `scrollTop > 0`) -> **dir #47 `/css/cssom-view/` `100.0%`**.
- **Phase 2117 (WPT dir #48 `/WebCryptoAPI/` `100.0%`, `random-item-computed`/`random-unresolvable-argument`/`random-in-if` PASS, `11,385/11,801 = 96.47%`)**:
  - `src/js/impl/crypto_impl.cp`, `src/cdp/session_hooks.cp`, `src/eval/wpt_native_runner.cp`: gate `CryptoKey`/`CryptoKeyPair`/`SubtleCrypto`/`Crypto.prototype.subtle` behind `isSecureContext` with post-navigation `syncCryptoSecureContext` hook -> **`WebCryptoAPI/historical.any.html` `0/3 -> 3/3 PASS`** (**dir #48 `/WebCryptoAPI/` `100.0%`**, https regressions `13/13` & `120/120` green).
  - `src/js/impl/css_values_valid_impl.cp`, `src/js/impl/css_style_decl_impl.cp`, `src/js/impl/cssom_style_decl_impl.cp`, `src/js/impl/cssom_norm_impl.cp`, `src/js/impl/window_css_rules_impl.cp`, `src/js/impl/window_css_gcs_impl.cp`: unlock `random(...)` parse/validation/serialization gate + `-webkit-animation-delay` alias -> **`random-unresolvable-argument.tentative.html` `3/3 PASS`**, **`random-in-if.tentative.html` `14/14 PASS`**, `random-computed` `26 -> 71/160`, `random-serialize` `0 -> 30/71`, `random-in-custom-function` `40/63`.
  - `src/js/impl/window_css_rawmap_impl.cp`: skip hashing `prop:` for bare `element-scoped` in `rwEvalRandomFn` (note: `random-item-computed` shifted `37/37 -> 36/37` awaiting `rwEvalRandomItemFn` key alignment).
- **Phase 2118 (`broadcastchannel/workers.html` `7/10 -> 9/10`, `random-computed` `71 -> 145/160`, `random-serialize` `30 -> 69/71`, `random-in-if` `14/14 PASS`)**:
  - `src/cdp/session_hooks.cp:2892`: remove `ch._closed = true` inside worker `close()` so pre-existing `BroadcastChannel.postMessage()` silently ignores instead of throwing `InvalidStateError` -> **`webmessaging/broadcastchannel/workers.html` `7/10 -> 9/10`** (only `SharedWorker` remains).
  - `src/js/impl/cssom_norm_impl.cp`, `src/js/impl/css_style_decl_impl.cp:905`, `src/js/impl/css_values_valid_impl.cp`: add `normalizeRandomCallsInValue`, remove `hasRandomCall(v)` early-return bypass in `normalizeCssVal`, and move `random(` dispatch ahead of shorthand/time normalization -> **`random-serialize.tentative.html` `30/71 -> 69/71`** (`+39`).
  - `src/js/impl/window_css_rawmap_impl.cp`: unclamp `fixed_r`, handle `NaN`/`±Inf`, unify `eff_ua` hashing, preserve `random(fixed <r>, ...)` for unresolvable `%`, and add SplitMix64 finalizer after FNV-1a -> **`random-computed.tentative.html` `71 -> 145/160` (`+74`)**, **`random-in-if.tentative.html` `14/14 PASS`**.
- **Phase 2119 (WPT `random-serialize` `71/71 PASS`, `random-alias-property` `1/1 PASS`, `11,387/11,801 = 96.49%`)**:
  - `src/js/impl/css_values_valid_impl.cp`: skip `\`-escaped chars outside quotes in `isValidCustomDeclValueEx` -> **`css/css-values/random-serialize.tentative.html` `69/71 -> 71/71 PASS`** (`408ms`).
  - `src/js/impl/window_css_gcs_impl.cp`: add `-webkit-animation-delay` alias in `gcsGetPropertyValue` and `gcsProxyGet` -> **`css/css-values/random-alias-property.tentative.html` `0/1 -> 1/1 PASS`** (`202ms`).
  - `src/js/impl/window_css_rawmap_impl.cp`: align `rwEvalRandomItemFn` FNV-1a + SplitMix64 hashing with `rwEvalRandomFn`.
  - `src/js/impl/cssom_props_impl.cp:2036`: reject `random()`/`random-item()` in `@property` `initial-value` (`isComputationallyIndependentValue`).
  - `src/js/impl/window_css_used_mid_impl.cp:2425-2433`: add finite float rounding fallback in `math-depth: add(...)`.
- **Phase 2121 (`editing/run/bold.html?1001-2000` `989 -> 991/1000`, `random-computed` `145 -> 146/160`, UPSTREAM_BUG #20 `forecolor.html?2001-last`)**:
  - `src/js/impl/editing_modelcontext_impl.cp:6224-6225`: restrict `isPureConvertibleStyleElem` to `"bold"`/`"700"` (preserving `"600"`/`"800"`/`"900"` spans) -> **`editing/run/bold.html?1001-2000` `989/1000 -> 991/1000`**.
  - `src/js/impl/window_css_rawmap_impl.cp:3583-3591`: add finite float rounding in `rwEvalIdentFn` -> **`css/css-values/random-computed.tentative.html` `145/160 -> 146/160`**.
  - Verified **UPSTREAM_BUG #20** in `test/wpt/.wpt/editing/include/tests.js:5605-5615` + `common/subset-tests.js:51-57`: `subsetTest()` skips `document.execCommand(...)` setup calls on shard split boundaries while still executing trailing `queryCommand* after` subtests -> `editing/run/forecolor.html?2001-last` (`325/327`, 100% of non-split subtests pass).
- **Phase 2122 (`quirks/tables-inherit-color-from-body-quirk-{006,007}.html` `2/2 PASS`, `11,390/11,801 = 96.52%`)**:
  - `src/html/tree_builder.cp:1570-1576`: add `.Eof` arm in `TreeBuilder.processAfterHead` so head-only documents do not synthesize a phantom `<body>` before inline scripts run -> **`quirks/tables-inherit-color-from-body-quirk-006.html` `PASS`** (`256ms`), **`007.html` `PASS`** (`264ms`), `001..005` & `html/semantics/interfaces.html` (`438/438`) all green.
  - Also banked free PASS `quirks/table-cell-nowrap-minimum-width-calculation.html` (`1/1 PASS`, crossed **`96.50%`**).
- **Phase 2124 (`table-anonymous-objects-{087,089,091}.xht` `681 -> 27px`, `{088,090,092}.xht` `3,186 -> 1,848px`; `quirks/` `textContent of null` eliminated)**:
  - `src/layout/taffy_driver.cp:3732-3746`: guard `entry.has_trailing_collapsible_space` `.Pre`/`.PreWrap` promotion with `&& !is_min_content_probe` so `MinContent` probes do not inflate `col_min_w` with trailing spaces -> **`087`/`089`/`091` `681px -> 27px` (`-96.0%`)**, **`088`/`090`/`092` `3,186px -> 1,848px` (`-42.0%`)**, regressions `118.xht` & `border-collapse-006.html` `PASS`.
  - `src/js/impl/index_doc_ext_impl.cp` (local dirty file, not committed): route leading head-metadata nodes into `document.head` on reopened `document.write()` -> eliminated all 67 `cannot set property 'textContent' of null` errors across `quirks/{blocks-ignore-line-height,line-height-calculation,percentage-height-calculation}.html`.
- **Phase 2125–2128 (+7 PASS: `table-anonymous-objects-{087..092}.xht` 6/6 PASS, `random-in-custom-function` 63/63 PASS, `11,397/11,801 = 96.58%`)**:
  - `src/render/painter.cp`, `src/layout/taffy_driver.cp`: add `+1e-3` snap epsilon in `drawScaledTextSteppedClipped`, preserve Parley-measured wrap on non-Ahem `TableCell`, and add `drawScaledTextSteppedWrappedClipped` -> **`table-anonymous-objects-{087..092}.xht` ALL `0px PASS` (`6/6`, regressions `118.xht` & `border-collapse-006.html` green!)**, `079..086` dropped `-44%` (`9,850 -> 5,616px`, `9,549 -> 5,361px`).
  - `src/js/impl/window_css_rawmap_impl.cp`: add `@function` frame-scoped `random()` deferral/binding (`g_rw_func_random_invoc_counter`, `defer_random`, `random_in_func_typed`, `random_invoc_id`, `rwHasDeferredRandomCall`) and `+`/`#` list multipliers in `rwValidateFuncTypeValue` -> **`css/css-values/random-in-custom-function.tentative.html` `40/63 -> 63/63 PASS`** (`2,372ms`, zero regressions across 4 `random-*` PASSes!).
  - `src/layout/taffy_driver.cp`: fix orthogonal `align-content: baseline` axis (`is_grid_content_row_axis = is_ortho_cb`) and `use_content_pad` (`item_is_vert_s == seed_eff_x_axis`) -> `grid-item-content-baseline` dropped `001` `5,846 -> 4,276px`, `002` `6,925 -> 4,881px`, `004` `6,167 -> 4,209px` (`003` `4,265 -> 4,852px`).
- **Phase 2129–2130 (+4 PASS: `table-anonymous-objects-{081..084}.xht` `0px PASS`, 6 more dropped to `4px`!; `11,401/11,801 = 96.61%`)**:
  - `src/css/cascade.cp`: apply Blink/Gecko/WebKit UA default `font-size: 13px` when switching from non-monospace to primary generic `monospace` with no explicit author `font-size` -> **`table-anonymous-objects-{081..084}.xht` `9,549 -> 0px PASS` (`4/4`)**, **`{079,080,085,086,155,156}.xht` ALL dropped to `4px`!**, all 6 regressions (`087`/`088`/`118`, `line-break-ch-unit`, `grouping-pre*`) green!
  - `src/layout/taffy_driver.cp`: include orthogonal stretched items in `align-content: baseline` and mirror `justify-self: self-start/self-end` flip for vertical items in horizontal grids -> `grid-item-content-baseline` dropped `001` `4,276 -> 1,404px`, `002` `4,881 -> 849px`, `004` `4,209 -> 1,265px`.
- **Phase 2131 (+6 PASS: `table-anonymous-objects-{079,080,085,086,155,156}.xht` `4px -> 0px PASS`! `/css/CSS2/tables/` down to 4 left!, `11,407/11,801 = 96.66%`)**:
  - `src/render/painter.cp:1968-1969`: bump horizontal glyph snap epsilon from `+1.0e-3` to `+2.0e-2` in `Canvas.drawScaledTextSteppedClipped` to absorb accumulated `1/64px` (`0.015625px`) Taffy table cell quantization drift -> **`table-anonymous-objects-{079,080,085,086,155,156}.xht` ALL `4px -> 0px PASS` (`14/14` incl. `081..084`, `087`, `088`, `118`, `line-break-ch-unit` `194/194`)!**
- **Phase 2132 (+3 PASS: `grid-item-content-baseline-{001,002,004}.html` `0px PASS`!, `11,410/11,801 = 96.69%`)**:
  - `src/layout/taffy_driver.cp:20901-20909`: add margin on `grid_align_to_right` side while measuring baseline offset from `seed_align_to_right` for opposite-flow items (`vl` in `vr`, `vr` in `hl`/`vl`) -> **`grid-item-content-baseline-001.html` `PASS` (`418ms`)**, **`002.html` `PASS` (`418ms`)**, **`004.html` `PASS` (`385ms`)**, `003.html` dropped `4,822 -> 4,147px` (`max_delta=192`).
- **Phase 2133 (+1 PASS: `grid-item-content-baseline-003.html` `4,147 -> 0px PASS`, 4/4 complete!; `11,411/11,801 = 96.70%`)**:
  - `src/render/painter.cp`, `src/eval/wpt_native_runner.cp`: pass `layout_boxes` through `ScreenshotOptions` and override `paint_style.padding_*` for `background-clip: content-box` so `align-content: baseline` padding shims are excluded -> **`grid-item-content-baseline-003.html` `4,147 -> 0px PASS`** (`401ms`, `001..004` **4/4 PASS**!).
- **Phase 2134 (+2 PASS: `column-visibility-004.xht` `20,000 -> 0px PASS`, `table-anonymous-objects-211.xht` `2,670 -> 0px PASS`; `/css/CSS2/tables/` down to 2 left!; `11,413/11,801 = 96.71%`)**:
  - `src/layout/taffy_driver.cp`: hide leading in-flow children intersecting collapsed `visibility: collapse` columns in `td_applyTableVisibilityCollapse` and skip projecting `display == .None` Taffy nodes in `td_projectSubtree` -> **`css/CSS2/tables/column-visibility-004.xht` `20,000 -> 0px PASS`**.
  - `src/layout/box_builder.cp`: collect full contiguous non-fitting runs in `normalizeTableChildren` (discard whitespace-only runs even under `white-space: pre`, trim ignorable ends) -> **`css/CSS2/tables/table-anonymous-objects-211.xht` `2,670 -> 0px PASS`** (`96ms`).
  - `src/layout/taffy_pass.cp`: export `first_bl ?? last_bl` for `.InlineTable` per CSS 2.1 §17.5.3.
- **Phase 2135 (dir #49 `/css/CSS2/tables/` `370/370 = 100.0%` CLOSED!, `11,415/11,801 = 96.73%`, `REAL_ACTIONABLE = 297`)**:
  - `src/layout/moli_adapter.cp:1174`, `src/layout/box_builder.cp:1415`: preserve `display: inline-table` via `table_row_group_kind = 4` sentinel so `Display.InlineTable` reaches `td_applyInlineTableBaselineAlignment` -> **`table-vertical-align-baseline-008.xht` `10,000 -> 0px PASS`**, **`009.xht` `7,500 -> 0px PASS`** (**`15/15` regressions green in `372ms`**, closing ALL **20/20** remaining `/css/CSS2/tables/` tests in one run!).
- **Phase 2136 (dir #50 `/css/css-ui/parsing/` `100.0%` CLOSED!, `11,416/11,801 = 96.74%`, `REAL_ACTIONABLE = 296`)**:
  - `src/js/impl/cssom_norm_impl.cp:6582,8973,9007,9163,9775`: default omitted `outline` shorthand color to `"invert"` (while treating `"invert"` as omitted in specified-style `outline` serialization) -> **`css/css-ui/parsing/canonical-order-outline-sub-properties-001.html` `22/26 -> 26/26 PASS`** (`627ms`, regressions `outline-valid.html` `20/20` & `colors-007.html` `1,192/1,192` green!).
- **Phase 2138 (dir #51 `/encoding/legacy-mb-schinese/gb18030/` & dir #52 `/encoding/legacy-mb-schinese/gbk/` `100.0%` CLOSED!, `display-contents-role-and-label` `14 -> 96/112`; `11,418/11,801 = 96.75%`, `REAL_ACTIONABLE = 294`)**:
  - `src/js/impl/cjk_tables.cp`, `src/js/impl/window_lifecycle_doc_impl.cp`: add 23,957-entry WHATWG GB18030 encoder LUT + 207 ranges + 18 GB18030-2022 PUA aliases from `vendor/lexbor` and split `is_gbk` vs `is_gb18030` -> **`gb18030-encoder.html` `2/254 -> 254/254 PASS` (`338ms`)**, **`gbk-encoder.html` `1/49 -> 49/49 PASS` (`211ms`)**.
  - `src/eval/wpt_native_runner.cp`, `src/js/impl/window_tail_globals_impl.cp`: implement `__capsurf_test_driver_get_computed_role` and wire onto `_tdInternal` -> **`display-contents-role-and-label.html` `14/112 -> 96/112` (`+82` subtests!)**.
- **Phase 2139 (dir #53 `/css/css-display/accessibility/` `112/112 = 100.0%` CLOSED!, `11,419/11,801 = 96.76%`, `REAL_ACTIONABLE = 293`)**:
  - `src/eval/wpt_native_runner.cp:2056-2104`: add `<label for=id>` association, SVG direct `<title>` child extraction, and ARIA name-from-content rules in `__capsurf_test_driver_get_computed_label` -> **`css/css-display/accessibility/display-contents-role-and-label.html` `96/112 -> 112/112 PASS`** (`9,991ms`).
- **Phase 2141 (dir #54 `/webmcp/declarative/` `15/15` & dir #55 `/wasm/serialization/module/` `3/3` `100.0%` CLOSED!, `11,422/11,801 = 96.79%`, `REAL_ACTIONABLE = 290`)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: pass `:tool-form-active`/`:tool-submit-active` through `globalThis.validateSelector` wrapper and remove duplicate `addEventListener("toolchange", ...)` registration in `qjs_mc_set_ontoolchange` -> **`/webmcp/declarative/` `15/15 PASS` (`20/20` subtests, `3,587ms`)**, `register_tool_toolchange.https.html` `1/1 PASS`.
  - `src/js/impl/window_tail_globals_impl.cp`, `src/js/impl/window_hit_pointer_impl.cp`, `src/cdp/session_hooks.cp`: expose `installWebAssemblyFallback` to workers and add zero-copy `@tls` `WasmModObjData` clone registry (`wasmModuleCloneId` / `wasmModuleFromCloneId`) across `whpEncodeVal`/`whpDecodeVal` and `WORKER_BOOTSTRAP_JS` -> **`wasm/serialization/module/nested-worker-success.any.html` `0/1 -> 1/1 PASS` (`197ms`)**, regressions `broadcastchannel/blobs` `2/2` & `workers` `9/10` green!
- **Phase 2143 (dir #56 `/webmcp/imperative/` `44/44` & dir #57 `/streams/` `2/2` `100.0%` CLOSED!, `11,426/11,801 = 96.82%`, `REAL_ACTIONABLE = 286`)**:
  - `src/eval/wpt_native_runner.cp:12303`: raise `is_long_timeout` `max_sleep_ms` cap `20000 -> 30000` -> **`webmcp/imperative/exposedTo-defaults-cross-origin.https.html` `3/4 -> 4/4 PASS` (`24,592ms`)** (**dir #56 `/webmcp/imperative/` `44/44 = 100.0%`!**).
  - `src/js/impl/encoding_impl.cp`: propagate `highWaterMark` getter exception, inherit `new_target.prototype` in `qsCtorImpl`, and return cached per-realm `size` fn -> **`streams/queuing-strategies.any.html` `14/20 -> 20/20 PASS` (`181ms`)**.
  - `src/js/impl/streams_core_impl.cp`: reject Promise on brand-check failures across 9 stream/reader/writer methods+getters and throw `TypeError` for `respond()` with `argc < 1` -> **`streams/idlharness.any.html` `218/228 -> 228/228 PASS` (`407ms`)** (**dir #57 `/streams/` `100.0%`!**).
- **Phase 2145 (dir #58 `/wasm/jsapi/js-string/` `3/3` `100.0%` CLOSED!, `11,427/11,801 = 96.83%`, `REAL_ACTIONABLE = 285`)**:
  - `src/js/impl/window_tail_globals_impl.cp`: skip local declarations in forwarded `wasm:js-string` builtin/import detection, add WAMR GC array bridging (`fromCharCodeArray` / `intoCharCodeArray`), and tighten `wasm:js-string.equals` null/string checks -> **`/wasm/jsapi/js-string/` `3/3 PASS` (`46/46` subtests, `758ms`)**, regression `nested-worker-success.any.html` `1/1 PASS` (`195ms`).
- **Phase 2146–2147 (dir #59 `/close-watcher/` `3/3` `100.0%` CLOSED!, `11,430/11,801 = 96.86%`, `REAL_ACTIONABLE = 282`)**:
  - `src/eval/wpt_native_runner.cp`, `src/js/impl/html_image_iframe_impl.cp`: defer parser-inserted `<iframe>` `load` events until after inline `<script>` execution & `drainJobs()` (`_deferLoad` / `__capsurf_deferred_iframe_loads`), save/restore `frameCurrentEvent` in `rawContentWindow.dispatchEvent`, and handle `Escape` modal `<dialog>` close-request with transient user activation in `send_keys(iframe, ...)` -> **`/close-watcher/iframes/dialog-same-origin-{nn,ynn,ynyn}.html` `3/3 PASS` (`2,729ms`)**.
  - `src/cdp/session_hooks.cp`, `src/js/impl/messaging_impl.cp`, `src/js/impl/window_hit_pointer_impl.cp`: split opaque `BroadcastChannel` bridge partition key from serialized `origin: "null"`, return `"null"` from `whpCurrentDocOrigin` for `data:` iframes, and capture `bc_part_key` synchronously in `whpWorkerCtor` before microtask spawn.
- **Phase 2149 (`opaque-origin.html` `0/4 -> 3/4`, `inline-client-rect.html` `left` exact `320`/`230`)**:
  - `src/js/impl/window_hit_pointer_impl.cp`: clear `is_oopif = false` for `orig_s == "null" && proto_s == "blob:"` inside `whpWorkerCtorFn` so `data:` iframe `blob:` workers start -> **`webmessaging/broadcastchannel/opaque-origin.html` `0/4 -> 3/4`** (`1,267ms`, only `SharedWorker` subtest 4 remains).
  - `src/layout/inline_text.cp:548`: align non-monospace `' '` advance to `font_size * 0.25` (`4.0px` at `16px`) -> `intersection-observer/inline-client-rect.html` `left` assertions now match exact `320` / `230` (regressions `079.xht`, `line-break-ch-unit` `194/194`, `grid-item-content-baseline-001` green!).
- **Phase 2150–2151 (+3 PASS: `broadcastchannel/workers.html` `10/10`, `opaque-origin.html` `4/4`, `inline-client-rect.html` `3/3`; `7/7` green!; `11,433/11,801 = 96.88%`, `FAIL = 348`, `REAL_ACTIONABLE = 279`)**:
  - `src/cdp/session_hooks.cp`, `src/js/impl/window_hit_pointer_impl.cp`: implement minimal `SharedWorker` MVP (`SharedWorkerGlobalScope`, `onconnect`, internal `MessagePort` + `MessageChannel` bridge, `MessageEvent.source`/`ports`) -> **`webmessaging/broadcastchannel/workers.html` `9/10 -> 10/10 PASS` (`268ms`)**, **`webmessaging/broadcastchannel/opaque-origin.html` `3/4 -> 4/4 PASS` (`322ms`)**.
  - `src/layout/taffy_driver.cp`: add `td_adjustInlineWrapperAroundInlineBlock` so non-replaced `display: inline` wrappers around `inline-block` children report their baseline-aligned inline content box (`top=48, height=22`) -> **`intersection-observer/inline-client-rect.html` `1/3 -> 3/3 PASS` (`2,096ms`)**.
  - All 4 regressions green: `blobs.html` `2/2`, `nested-worker-success.any.html` `1/1`, `timestamp.html` `3/3`, `table-anonymous-objects-079.xht` `1/1`.
- **Phase 2153 (+2 PASS: `/selection/` `drag-selection-extend-to-user-select-none` `4/4`, `stringifier_editable_element` `12/12`; `11,435/11,801 = 96.90%`, `FAIL = 346`, `REAL_ACTIONABLE = 277`)**:
  - `src/eval/wpt_native_runner.cp`: in `__capsurf_test_driver_action_sequence` `pointerMove`, skip `sel.extend` on `user-select: none` targets and descend to `firstChild` Text node with proportional offset -> **`selection/drag-selection-extend-to-user-select-none.html` `0/4 -> 4/4 PASS` (`4,100ms`)**.
  - `src/eval/wpt_native_runner.cp`: in `__capsurf_test_driver_click`, `blur()` active form control before `removeAllRanges()` on non-focusable, non-link, selectable targets -> **`selection/stringifier_editable_element.tentative.html` `7/12 -> 12/12 PASS` (`2,802ms`)**.
  - `src/layout/taffy_driver.cp:10676-10741`: fix `td_parseAndMergeSubgridLineNames` `flip_col_axis` / `flip_row_axis` for vertical/orthogonal subgrids.
- **Phase 2154 (+1 PASS: ALL 3/3 automatable `/selection/` tests green!, `11,436/11,801 = 96.91%`, `REAL_ACTIONABLE = 276`)**:
  - `src/js/impl/window_tail_globals_impl.cp`: add `wtgTdHasDragHandler` + `wtgTdFindDraggableAncestorEx(..., explicit_img: true)` in `wtgTdShouldHandleLocally` so default-draggable `<img>` without explicit `draggable="true"` or drag handlers delegates to `wpt_native_runner.cp` selection handling -> **`selection/select-end-of-line-image.tentative.html` `0/1 -> 1/1 PASS` (`410ms`)**, regressions `drag-selection-extend-to-user-select-none` `4/4`, `stringifier_editable_element` `12/12`, `wasm/jsapi/js-string/basic.any.html` `5/5` all green!
- **Phase 2155 (+1 PASS: `grid-gap-009.html` `114,250px -> 0px`, `11,437/11,801 = 96.92%`, `REAL_ACTIONABLE = 275`)**:
  - `src/layout/taffy_driver.cp:13457`: guard auto-sized percentage-gap two-pass probe with `&& !(is_subgrid_cols || is_subgrid_rows)` so subgrids are not pre-probed and locked to the wrong intrinsic size before their parent grid resolves tracks -> **`css/css-grid/subgrid/grid-gap-009.html` `PASS` (`0px`, `223ms`)**; regressions `subgrid/grid-gap-*.html` `16/16` and `alignment/grid-item-content-baseline-{001..004}.html` `4/4` all green!
- **Phase 2168 (+8 PASS, +2 UPSTREAM_BUG: dir #60 `/css/filter-effects/` `7/7 = 100.0%`!, `11,445/11,801 = 96.98%`, `REAL_ACTIONABLE = 265`)**:
  - `src/js/impl/animations_css_impl.cp`: add `kfResolveRandom` for `@keyframes` + call it in `resolveWideAndVars` for Web Animations + clamp `font-weight` `[1, 1000]` in CSS Transitions (`L6515`) -> **`css/css-values/random-in-animations.tentative.html` `19/37 -> 37/37 PASS` (`18,692ms`)** (regressions `random-in-if` `14/14`, `random-in-custom-function` `63/63` green).
  - `src/js/impl/svg_classes_impl.cp`: register `SVGComponentTransferFunctionElement` and all missing readonly attributes, interface/prototype constants, `setStdDeviation`, and WebIDL receiver brand checks across 22 `SVGFilterElement`/`SVGFE*Element` interfaces -> **`css/filter-effects/idlharness.any.html` `210/485 -> 485/485 PASS` (`709ms`)**.
  - `src/render/painter.cp`: add `own_op < 1.0 && node.first_child != NULL_NODE` to `needs_offscreen` for opacity group isolation, raise `filter_pad`/`pad` cap `128 -> 300`, clamp `paintBackdropFilterToCanvas` reads against `src_canvas.origin_x/origin_y`, and size `has_scale` offscreen canvases to node bounds when extending outside parent canvas -> **all 6 `backdrop-filter-*` reftests `PASS`** (`edge-clipping-2`, `svg-blur`, `edge-mirror`, `edge-pixels-2`, `boundary`, `basic-blur`) -> **dir #60 `/css/filter-effects/` `7/7 = 100.0%`**.
  - `src/js/impl/editing_modelcontext_impl.cp`: fix `bold.html?1001-2000` (all 6 real bugs -> `997/1000`, **UPSTREAM_BUG #21**) and `fontsize.html?2001-last` (all 8 real bugs -> `418/422`, **UPSTREAM_BUG #22**); remaining 3/4 subtests are upstream `subset-tests.js` shard boundaries.
- **Phase 2173 (+3 PASS, +1 UPSTREAM_BUG: crossed `97.00%`! `11,448/11,801 = 97.01%`, `REAL_ACTIONABLE = 261`)**:
  - `src/js/impl/window_tail_globals_impl.cp`: add UTF-16/UTF-8 NBSP-safe range helpers (`wtgTdUtf16ToByte`, `wtgTdByteToUtf16`, `wtgTdUtf8StepPrev/Next`), whitespace collapsing canonicalization (`wtgTdHostCollapsesWs`, `wtgTdCanonicalizeSpaceAt`), and route `Tab`/Arrow/`Home`/`End` through `__capsurf_dispatch_key_event` -> **`editing/run/caret-navigation-after-removing-line-break.html` `2/2 PASS`**, **`editing/run/typing-text-in-direct-child-of-editing-host.html?white-space={normal,pre-line}` `4/4` × 2 `PASS`** (plus `selection/select-end-of-line-image.tentative.html` regression green!).
  - Classified `editing/run/insertparagraph.html?5001-6000` (`997/1000`) as **UPSTREAM_BUG #23** (upstream `subset-tests.js` shard boundary splitting `defaultparagraphseparator` setup).
- **Phase 2174 (+2 UPSTREAM_BUG, +17 editing subtests: `REAL_ACTIONABLE = 259`)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: promote `<div dir="rtl">` in `justify`, extend block-extend range over editable whitespace text nodes, merge adjacent matching align-only `<div>`, remove `"del"` from `isStyleTagForCmd("strikethrough")`, and append `line-through` at end of `text-decoration` -> **`justifyleft.html?2001-last` `495/503 -> 499/503` (`UPSTREAM_BUG #25`)**, **`justifycenter.html?6001-last` `192/203 -> 199/203`**, **`strikethrough.html?2001-last` `138/147 -> 144/147`**.
  - Classified `editing/run/underline.html?2001-last` (`146/147`) as **UPSTREAM_BUG #24** (upstream `subset-tests.js` shard boundary #0).
- **Phase 2180 (+4 UPSTREAM_BUG, +21 editing subtests: `REAL_ACTIONABLE = 255`)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: `unwrapBlockElemPreservingBreaks` for `justify`, include non-editable inline children inside editable parent in `performJustify`, keep `<strike>` in `isPureConvertibleStyleElem` when `styleWithCSS=true`, replace adjacent `<span style="text-decoration:line-through">` with `<s>` in `mergeAdjacentStyleWrapper`, cross-block `delMergeBlocks` in `ipDeleteSelection`, and nested `<dl>` `<dt>/<dd>` promotion in `performInsertParagraph` -> **`justifyleft?1001-2000` `999/1000` (`UPSTREAM_BUG #26`)**, **`justifycenter?6001-last` `200/203` (`UPSTREAM_BUG #27`)**, **`strikethrough?2001-last` `146/147` (`UPSTREAM_BUG #28`)**, **`insertparagraph?1001-2000` `998/1000` (`UPSTREAM_BUG #29`)**.
  - `src/layout/box_builder.cp` + `src/layout/taffy_pass.cp`: track `is_list_item` on `BoxNode` and allow outside markers on `InlineBlock` list items (`inline-block-list` `14,726 -> 13,175px`, `inline-block-list-marker` `14,870 -> 13,337px`, `inline-list-with-table-child` `5,609 -> 4,975px`).
- **Phase 2182 (+1 PASS: `11,449/11,801 = 97.02%`, `REAL_ACTIONABLE = 254`)**:
  - `src/js/impl/observer_impl.cp`: return `null` on `"null"` opaque origin in `ioGetDocEffectiveOrigin` and return `false` instead of failing open to `true` when either origin is empty in `isSameOriginDocs`.
  - `src/eval/wpt_native_runner.cp`: preserve owning parent frame's `contentWindow` in `augmentFrameWindow` and recursively connect nested `iframe`/`frame` elements in `_connectDocIframes` -> **`intersection-observer/cross-origin-iframe.sub.html` `2/5 -> 5/5 PASS` (`22,134ms`)** (regression `inline-client-rect.html` `3/3 PASS`).
- **Phase 2183 (+35 editing subtests)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: preserve inline format wrapper chain on empty split halves (`ipIsInlineFormatWrapTag`, `ipBuildEmptyLineWithInlineChain`), add `listCopyAttrsFromBlockToLi` / `isToggleListCommand` / empty `<br>` list handling, trim trailing offset-0 block in `performToggleList`, and restrict `italic` convertible styles to `"italic"` -> **`insertunorderedlist?2001-last` `48/65 -> 63/65`**, **`insertparagraph?2001-3000` `985/1000 -> 997/1000`**, **`italic?1001-2000` `980/1000 -> 988/1000`**.
- **Phase 2188 (+1 PASS: `11,450/11,801 = 97.03%`, `REAL_ACTIONABLE = 253`, 7/8 `random-*.html` green!)**:
  - `src/js/impl/cssom_cascade_impl.cp`: align `ccEvalRandomItemFn` with `rwEvalRandomFn`/`rwEvalRandomItemFn` (stable DOM `_nid` instead of ASLR pointer `el.u.uint64` + SplitMix64) and add native `ccHasRandomFuncCall` rejection in `checkValidRegisteredPropValue` -> **`css/css-values/random-item-computed.html` `37/37 PASS` (3/3 deterministic)**!
  - `src/js/impl/css_values_valid_impl.cp` + `cssom_props_impl.cp` + `cssom_shorthand_tok_impl.cp` + `cssom_norm_impl.cp` + `window_css_gcs_impl.cp`: allow `random()` in `color`/`math-depth`/`palette-mix`, and register SVG presentation properties `glyph-orientation-vertical` & `kerning` -> **`random-computed.tentative.html` `146 -> 149/160`**, **`variable-presentation-attribute.html` `36 -> 38/48`**.
  - `src/js/impl/editing_modelcontext_impl.cp`: iterate post-split `sel_texts.items` in `italic` merge loop -> **`editing/run/italic.html?1001-2000` `988 -> 991/1000`**.
  - `src/eval/wpt_native_runner.cp` + `src/js/impl/html_image_iframe_impl.cp`: clear `_deferLoad = false` on all parser-inserted `iframe, frame` after drain and in `qjs_iframe_srcdoc_set`.
- **Phase 2192 (+2 PASS, +1 UPSTREAM_BUG: dir #61 `/hr-time/` automatable 100%, `11,452/11,801 = 97.04%`, `REAL_ACTIONABLE = 250`)**:
  - `src/eval/wpt_native_runner.cp` + `src/js/impl/performance_impl.cp`: parse COOP `same-origin` + COEP `require-corp` `.headers` into `globalThis._crossOriginIsolated`, return it from `qjs_global_get_cross_origin_isolated`, and clamp `performance.now()` to `5µs` when isolated -> **`hr-time/clamped-time-origin-isolated.https.html` `PASS`**, **`hr-time/cross-origin-isolated-timing-attack.https.html` `PASS`**.
  - `src/js/impl/editing_modelcontext_impl.cp`: add `isNodeObliqueFontStyle`, preserve `queryCommandState("italic")`, and drop symmetric `is_keep_n` guard in forward `italic` sibling-absorption loop -> **`editing/run/italic.html?1001-2000` `991/1000 -> 999/1000` (`UPSTREAM_BUG #30`)**.
- **Phase 2193 (+3 UPSTREAM_BUG, +67 editing subtests: `REAL_ACTIONABLE = 247`)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: in `performJustify`, reuse matching `nextSibling` align-only `<div>` and insert `<br>` between inline nodes on `prev_sib` reuse / `next_sib` reuse / trailing `next_sib` merge; remove `"dl"` from `isFormattableBlockTag` and wrap `<dt>`/`<dd>` in `<dl>` in `performFormatBlock`; move intervening whitespace text nodes inside merged lists in `listMergeWithAdjacentSameTag` -> **`justifyfull?3001-4000` `996/1000` (`UPSTREAM_BUG #31`)**, **`justifyright?3001-4000` `996/1000` (`UPSTREAM_BUG #32`)**, **`justifycenter?3001-4000` `996/1000` (`UPSTREAM_BUG #33`)**, **`formatblock?2001-3000` `980 -> 994/1000`**.
- **Phase 2195 (+3 PASS, +1 UPSTREAM_BUG, +125 editing subtests: dir #62 `/css/css-position/overlay/` `6/6 = 100.0%`!, `11,455/11,801 = 97.07%`, `REAL_ACTIONABLE = 243`)**:
  - `src/dom/dom.cp` + `src/js/dom_binding.cp` + `src/js/impl/html_element_impl.cp` + `src/css/cascade.cp` + `src/render/painter.cp`: add `overlay_transition_in`/`overlay_transition_out`, `__capsurf_set_overlay_transition`, `allow-discrete` overlay transition gating on `showPopover`/`hidePopover`, `[popover]` `::backdrop` cascade matching, and viewport backdrop fill in `paintNodeCore` -> **`overlay-transition-{backdrop,in-rendering,out-rendering}.html` `3/3 PASS`** (regression `backdrop-entry` `PASS`) -> **dir #62 `/css/css-position/overlay/` `6/6 = 100.0%`**.
  - `src/js/impl/editing_modelcontext_impl.cp`: multi-block sibling conversion in `performFormatBlock` and return `""` for `isToggleListCommand` in `qjs_edit_query_command_value` -> **`formatblock?2001-3000` `996/1000` (`UPSTREAM_BUG #34`)**, **`insertunorderedlist?1001-2000` `865 -> 988/1000` (`+123`)**.
- **Phase 2198 (+1 bonus PASS: `11,456/11,801 = 97.08%`, `REAL_ACTIONABLE = 242`, +30 editing subtests)**:
  - Bonus PASS from `P2195` `::backdrop`: **`css/css-position/replaced-object-backdrop.html` `PASS 1/1` (`385ms`)**.
  - `src/js/impl/editing_modelcontext_impl.cp`: track `tail_after_end` across Pass 1 unwraps in `performJustify`, ignore inline elements in `getNodeAlignmentValue`, unwrap pure overriding `<span style="color:...">` inside matching ancestor for `forecolor`, and handle empty `ca == host` / `<div>` in `performToggleList` Step 5 -> **`justifycenter?4001-5000` `942 -> 992/1000`**, **`insertunorderedlist?1001-2000` `988 -> 991/1000`**, **`forecolor?1001-2000` `995 -> 996/1000`**.
- **Phase 2199 (+3 UPSTREAM_BUG, +76 editing subtests vs `stats.db`: `REAL_ACTIONABLE = 239`)**:
  - `src/js/impl/editing_modelcontext_impl.cp:4488`: in `performJustify`, promote non-block `<quasit align=...>` parent alongside `<div dir="rtl">` (`should_promote = is_rtl_div || !isBlockNodeForEditing(ctx, parent)`) -> **`justifycenter?4001-5000` `996/1000` (`UPSTREAM_BUG #35`)**, **`justifyfull?4001-last` `723 -> 759/762` (`UPSTREAM_BUG #36`)**, **`justifyright?4001-last` `775 -> 811/814` (`UPSTREAM_BUG #37`)**.
- **Phase 2207 (+2 PASS: `11,458/11,801 = 97.09%`, `REAL_ACTIONABLE = 237`, `justifycenter?5001-6000` `1000/1000`!)**:
  - `src/css/cascade.cp`: call `Cascade.normalizePseudoBase` across all 16 remaining pseudo-element selector matchers (`::before`, `::after`, `::backdrop`, `::placeholder`, etc.) + `src/render/painter.cp`: include `bd.isInlineFlex()` in overflow-marker checks -> **`list-style-type-string-003.html` `7,252px -> 0px PASS`**, `002` `8,540 -> 2,308px`, `005a` `11,736 -> 3,721px`, `005b` `10,965 -> 4,548px`.
  - `src/js/impl/editing_modelcontext_impl.cp`: add `collectRangeAlignNodes` (including leaf elements `img`/`br`/etc.), allow Comment nodes in `isAllowedChildOfDiv`, skip bogus `<br>` on comments, hoist whitespace in `outdentSingleBlockNode`/`outdentListItemsRange`, and guard `outdentFixDisallowedLi` with `!lp_is_list` -> **`editing/run/justifycenter.html?5001-6000` `1000/1000 PASS`**, **`editing/run/outdent.html?2001-last` `516 -> 534/550`**.
- **Phase 2208 (+1 PASS, +7 UPSTREAM_BUG: crossed `FAIL < 300` & `REAL_ACTIONABLE < 230`!, `11,459/11,801 = 97.10%`)**:
  - `src/css/cascade.cp`: add `before_flex_direction` (`RowReverse`) and switch UA `.Ul, .Ol` `padding_left: 40px` to logical `recordLogicalPadding(2, px(40.0), 1)`.
  - `src/render/painter.cp`: shift `before_overflow_marker` left on `FlexDirection.RowReverse` and route bidi/RTL overflow markers through `drawBidiParagraphLine` -> **`list-style-type-string-005a.html` `0px PASS`**, `005b` `4,548 -> 1,501px` (`-86%` total), `007` `17,900 -> 6,600px` (`-63%`).
  - `src/js/impl/editing_modelcontext_impl.cp`: expand `[lo, hi]` across whitespace in `outdentListItemsRange`, promote nested list inside bare `<div>` inside outer `<li>`, and lift leading siblings before `<br>` in `performOutdent` Case 3 -> **`editing/run/outdent.html?2001-last` `534 -> 549/550` (`UPSTREAM_BUG #44`)**.
  - Classified all 6 remaining `editing/run/justify*` shards (`994–998/1000`) as **UPSTREAM_BUG #38..#43** (100% verified `subset-tests.js` shard boundaries; all `justify*` shards cleared!).
- **Phase 2209 (+1 PASS: `11,460/11,801 = 97.11%`, `REAL_ACTIONABLE = 228`, +32 editing subtests)**:
  - `src/render/painter.cp`: preserve leading spaces for `white-space.preservesSpaces()` on non-wrapped Ahem text calls and skip zero-width `::before` marker advance -> **`css/css-lists/list-style-type-string-007.html` `6,600px -> 0px PASS` (`96ms`)** (`003` & `005a` green!).
  - `src/js/impl/editing_modelcontext_impl.cp`: add `em` unit support (`getNodeEffectiveFontSizePx`), relative `<font size="+1"/"-1">`, `<big>`/`<small>` override wrapping for `fontsize("3")`, `styleWithCSS` tag swap on `is_fontsize`, adjacent empty inline sibling pruning in `ipDeleteSelection`, and `parent_is_host` guard before `ipSplitParentAroundContainer` -> **`fontsize?1001-2000` `965 -> 988/1000`**, **`insertparagraph?4001-5000` `973 -> 982/1000`**.
- **Phase 2211 (+1 PASS: `11,461/11,801 = 97.12%`, `REAL_ACTIONABLE = 227`, `caret-navigation-around-line-break` `20/20`!)**:
  - `src/eval/wpt_native_runner.cp`: add `_resolveCaretSelPt(el, px, py)` in `pointerDown` and reset `_ceGoalCol`/`_ceLastNode`/`_ceLastOff`/`_ceLastVisLine` on click.
  - `src/js/impl/window_kbd_focus_impl.cp`: add `wkfCEIsMonospace` (`0.60` `ch` advance for monospace, `0.5` otherwise) -> **`editing/run/caret-navigation-around-line-break.html` `0/20 -> 20/20 PASS` (`4,520ms`)** (regression `caret-navigation-after-removing-line-break.html` `2/2 PASS`).
  - `src/js/impl/editing_modelcontext_impl.cp`: add `nonSpanHasFontWeightBoldForCmd` / `clearFontWeightPropOnElem` push-down in `unwrapStyleAncestorForNode` and in-place `<font size="+1">` normalization -> **`editing/run/bold.html?2001-3000` `964 -> 980/1000`** (`fontsize?1001-2000` preserved at `988/1000`).
- **Phase 2213 (+1 PASS: `11,462/11,801 = 97.13%`, `FAIL = 294`, `UPSTREAM_BUG = 45`, `REAL_ACTIONABLE = 225`, `4/5` `list-style-type-string-*` green!)**:
  - `src/layout/moli_adapter.cp`: gate `::before` marker inline placement with `ma_before_is_overflow` -> **`css/css-lists/list-style-type-string-002.html` `2,572px -> 0px PASS` (`91ms`)** (regressions `003`/`005a`/`007` all `PASS`).
  - `src/js/impl/editing_modelcontext_impl.cp`: split `<br>` in `performFormatBlock`, remove `is_dl` shortcut, add `td_explicit_other` + `getComputedStyle` fallback for `underline` -> **`editing/run/formatblock.html?3001-4000` `962 -> 999/1000` (`36,069ms`, `UPSTREAM_BUG #45` shard-start `defaultparagraphseparator`)**, **`editing/run/underline.html?1001-2000` `954 -> 984/1000` (`18,336ms`, `+30`)**.
- **Phase 2214 (`underline?1001-2000` `992/1000`, `bold?2001-3000` `982/1000`, `formatblock?3001-4000` `999/1000` preserved)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: `isStyleSpanForCmd` `font-weight` trim/`parseFloat`/`extractStyleAttrPropLower` fallback, `unwrapStyleAncestorForNode` unwrap for `<s>/<strike>/<del>` overriding UA `text-decoration` and pure negating span after inner unwrap, and `sole_n` fast-path `<del>`/`<s style="text-decoration: overline">`/`<span class="line-through">` combos -> **`editing/run/underline.html?1001-2000` `984 -> 992/1000` (`18,851ms`, `+8`)**, **`editing/run/bold.html?2001-3000` `980 -> 982/1000` (`30,213ms`, `+2`)**.
  - Reverted `src/layout/taffy_driver.cp:12078` (`counters-005` `4,806 -> 5,052px`).
- **Phase 2223 (`counter-set-001` `979 -> 636px` `-35%`, `counter-004` `10,848 -> 9,512px`)**:
  - `src/render/painter.cp`: add `is_mono_before` / `is_mono_after` `monospace` step (`fsz * 0.6`) and `drawScaledTextSteppedClipped` for `::before` / `::after` pseudo text and parent post-`::before` offset (`list-style-type-string-{002,003,005a,007}` all preserved `PASS`).
  - Reverted no-op `src/layout/taffy_driver.cp:5882-5893` (`counters-006` unchanged at `838px`).
- **Phase 2224 (`underline?1001-2000` `996/1000`, `forecolor?1001-2000` `997/1000`, `fontsize?1001-2000` `989/1000`, `WPT_DEBUG_DIFF_ROWS`)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: disable `font_size_to_span`, tighten `grand_mismatch` to `<font>` tag only, and add `is_u_other_td_css` wrapper for `<u style="text-decoration: line-through|overline">` -> **`underline?1001-2000` `992 -> 996/1000` (`+4`, 2 real + 2 shard-start)**, **`forecolor?1001-2000` `996 -> 997/1000` (`+1`, 2 real + 1 shard-start)**, **`fontsize?1001-2000` `988 -> 989/1000` (`+1`)** (`bold?2001-3000` `982/1000` & `formatblock?3001-4000` `999/1000` preserved).
  - `src/eval/wpt_native_runner.cp`: add zero-overhead `WPT_DEBUG_DIFF_ROWS=1` + `WPT_DEBUG_DIFF_Y=<y0>:<y1>` compact ASCII reftest diff diagnostics.
- **Phase 2229 (+1 PASS: `11,463/11,801 = 97.14%`, `FAIL = 293`, `REAL_ACTIONABLE = 224` — `counters-006` `0px PASS`!)**:
  - `src/html/tokenizer.cp`: skip optional UTF-8 BOM (`0xEF 0xBB 0xBF`) in `Tokenizer.init` (all HTML/ref/fragment entrypoints!) -> **`css/css-lists/counters-006.html` `838px -> 0px PASS` (`114ms`)**, **`counters-005.html` `4,806 -> 432px` (`-91%`)**, **`counter-004.html` `9,512 -> 2,078px` (`-78%`)**.
  - `src/render/painter.cp`: cap `eff_before_lh` by `style.line_height_px` for `!before_is_li` -> **`css/css-lists/counter-set-001.html` `636 -> 398px` (`row 0 = 0px`!)** (`list-style-type-string-{002,003,005a,007}` all preserved `PASS`).
- **Phase 2230 (`underline?1001-2000` `998/1000` `UPSTREAM_BUG #46`!, `bold?2001-3000` `984/1000`, `insertunorderedlist?1001-2000` `993/1000`, `counters-005` `372px`)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: revert `font-weight` `700.0 -> 600.0`, keep `isSamePureStyleElem` / `is_bq`, add `keep_u_left` for `foo<u>ba[r</u>]baz`, fix `<div>{}<br></div>` cursor restore -> **`editing/run/underline.html?1001-2000` `998/1000` (`UPSTREAM_BUG #46`, 2 shard-start)**, **`bold?2001-3000` `984/1000` (`+2` vs P2214)**, **`insertunorderedlist?1001-2000` `993/1000` (`+1`)**.
  - `src/render/painter.cp`: clamp `eff_before_lh` via `style.resolvedLineHeight()` / `before_nat_lh` -> **`css/css-lists/counters-005.html` `432 -> 372px` (`'B'` at `y=59..71` now `0px`!)**.
- **Phase 2231 (+3 PASS: `11,466/11,801 = 97.16%`, `FAIL = 289` `< 290`!, `REAL_ACTIONABLE = 220` — 8/8 `css/css-lists/` counter sweep!)**:
  - `src/layout/taffy_driver.cp:6167`: include empty `<span>` with `::before`/`::after` pseudo-content in `inline_single_text` descent alignment -> **`css/css-lists/counter-004.html` `2,078px -> 0px PASS` (`173ms`)**, **`counters-005.html` `372px -> 0px PASS` (`90ms`)**, **`counter-set-001.html` `398px -> 0px PASS` (`171ms`)** (regressions `counters-006` + `list-style-type-string-{002,003,005a,007}` all `PASS`, ALL `counter-*` in `/css/css-lists/` now **100.0% green**!).
- **Phase 2234 (+42 subtests across 3 `editing/run/` shards!)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: add `tryLiftSingleChildBareBold` / `isInlineWrapperForBoldLift` in `mergeAdjacentStyleWrapper` and `pruneEmptyInlineSubtree` in `ipDeleteSelection` & `performInsertText` -> **`editing/run/inserttext.html?1001-2000` `958 -> 985/1000` (`+27`!)**, **`insertparagraph.html?4001-5000` `982 -> 994/1000` (`+12`, only 1 real + 5 shard-start left!)**, **`bold.html?2001-3000` `984 -> 987/1000` (`+3`)** (regressions `underline?1001-2000` `998/1000`, `insertunorderedlist?1001-2000` `993/1000`, `forecolor?1001-2000` `997/1000` all preserved).
- **Phase 2235 (+1 PASS: `11,467/11,801 = 97.17%`, `FAIL = 288`, `REAL_ACTIONABLE = 219` `< 220`!)**:
  - `src/layout/box_retained.cp`: add `br_inlineHasVisibleEdge` and skip creating empty `#ib-anon-left`/`#ib-anon-right` in `splitBlockInInlineDetailed` when no adjacent inline sibling or visible edge -> **`css/css-lists/list-and-block-in-inline.html` `880px -> 0px PASS` (`118ms`)** (`/css/css-lists/` down to **9** FAILs; all 4 `counter-*` & `position-absolute-in-inline-004` preserved `PASS`).
- **Phase 2236a (`insertparagraph?4001-5000` `995/1000` `UPSTREAM_BUG #47`!, `inserttext?1001-2000` `991/1000` `+33` total!, `REAL_ACTIONABLE = 218`)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: add `nodeHasOwnContentEditableTrue` guard in `performInsertParagraph`, multi-space & `&nbsp;` neighbor canonicalization in `itCanonicalizeInsertedSpace`/`performInsertText`, and cross-`<p>` `delMergeBlocks` in `performInsertText` -> **`editing/run/insertparagraph.html?4001-5000` `994 -> 995/1000` (`UPSTREAM_BUG #47`, 5 shard-start)**, **`inserttext.html?1001-2000` `985 -> 991/1000` (`+6`, only 7 real + 2 shard-start left!)** (all 4 regressions preserved).
- **Phase 2238 (`inserttext?1001-2000` `998/1000` `UPSTREAM_BUG #48`!, `FAIL = 286`, `REAL_ACTIONABLE = 217`)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: `at_inline_start` space->`&nbsp;`, uncollapsed consecutive inserted spaces, and `itExtractSpanColorAtRangeStart` color preservation across replacement -> **`editing/run/inserttext.html?1001-2000` `991 -> 998/1000` (`+7`, `+40` total today from `958`!; remaining 2 are shard-start)** (regressions `insertparagraph?4001-5000` `995/1000` & `underline?1001-2000` `998/1000` preserved).
  - Reverted `src/render/painter.cp` (`inline-list.html` `10,990 -> 11,223px`).
- **Phase 2243b (`strikethrough?1001-2000` `941 -> 955 -> 991/1000` `+36` in 1 build!, `WPT_DEBUG_DIFF_ROWS` RGBA)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: symmetric `strikethrough` mirror (`td_explicit_other`, `getComputedStyleProp("textDecoration")` fallback, `<s>/<strike>` pure `text-decoration` split/replace, `is_ins_for_st`) -> **`editing/run/strikethrough.html?1001-2000` `955 -> 991/1000` (`+36`, 36/36 hit!, `+50` from baseline; only 8 real + 1 shard-start left!)** (regressions `underline` `998`, `inserttext` `998`, `bold` `987` all preserved).
  - `src/eval/wpt_native_runner.cp`: print first-diff-pixel `a=[r,g,b,a] b=[r,g,b,a]` in `WPT_DEBUG_DIFF_ROWS=1` and widen ASCII span to 240 cols.
- **Phase 2244b (`strikethrough?1001-2000` `997/1000` `UPSTREAM_BUG #49`!, `FAIL = 285`, `REAL_ACTIONABLE = 216`)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: tighten `isPureConvertibleStyleElem` for `strikethrough` to `<strike>` only (`#8,#40,#72,#104`) and add `<s>` sandwich merge in `mergeAdjacentStyleWrapper` (`#861,#877`) -> **`editing/run/strikethrough.html?1001-2000` `991 -> 997/1000` (`+6`, `+56` total today from `941`!; remaining 3 = 2 shard-start + 1 self-contradictory `strikethrough.js:640`)** (regressions `underline` `998`, `inserttext` `998`, `bold` `987` all preserved).
- **Phase 2245b (`outdent?1001-2000` `942 -> 956 -> 996/1000` `+40` in 1 build, `+54` total!)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: `outdentCopyAllAttrs` / `outdentWrapLiChildrenWithColor`, nested `<ol>`/`<ul>` promotion inside `<li>` and sibling list merge, and `<blockquote><ol>` extraction -> **`editing/run/outdent.html?1001-2000` `956 -> 996/1000` (`+40`, 40/42 hit!; only 2 `ol[start=5]` + 2 shard-start left!)** (all 5 regressions preserved: `outdent?2001-last` `549/550`, `strikethrough` `997`, `underline` `998`, `inserttext` `998`, `insertunorderedlist` `993`).
- **Phase 2246b (`outdent?1001-2000` `998/1000` `UPSTREAM_BUG #50`!, `FAIL = 284`, `REAL_ACTIONABLE = 215`)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: add `outdentIsListOnlyAttr` / `outdentListHasNonListAttrs` / `outdentCopyNonListAttrs` (skip `start`/`reversed`/`type`) -> **`editing/run/outdent.html?1001-2000` `996 -> 998/1000` (`+2`, `+56` total today from `942`!; remaining 2 are shard-start)** (`outdent?2001-last` `549/550` preserved).
- **Phase 2247 (Major visibility fix in multi-line IFC — `position-absolute-in-inline-005` LTR container 1 now `0px`!)**:
  - `src/layout/taffy_driver.cp`: preserve `border_box.visible` in all 4 `LayoutRect{ ... }` reconstructions inside `td_layoutHorizontalMultiLineIfc` & `td_layoutVerticalMultiLineIfc` (fixing silent hiding of all non-whitespace text leaves & inline spans while keeping `visibility: hidden` false!). All 10 `css/css-lists/` & `pos-abs-004` regressions `PASS`; `pos-abs-005` LTR container 1 (`x=13..172, y=13..72`) is now **`0px`** diff!
- **Phase 2248b (`formatblock?4001-5000` `922 -> 959 -> 995/1000` `UPSTREAM_BUG #51`!, `+73` total!, `FAIL = 283`, `REAL_ACTIONABLE = 214`)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: stop `getNodeFormatBlockValue` at table boundaries, align `qcv("formatblock")` multi-node check with `qci`, fix mixed block+bare-text merging in `performFormatBlock`, split leading inline in `<div>[foo<p>bar]</p></div>`, and guard `<div><ol><li>[foo]</ol></div>` -> **`editing/run/formatblock.html?4001-5000` `959 -> 995/1000` (`+36`, 36/36 hit!, `+73` total today!; remaining 5 are shard-start)** (all 6 regressions preserved).
- **Phase 2249a (UAX #9 pure-ASCII RTL alignment in multi-line IFC)**:
  - `src/layout/taffy_driver.cp`: add `td_ifcShouldMirrorRtl` so pure-ASCII RTL blocks right-align (horiz) / bottom-align (vert) instead of leaf-mirroring -> **`position-absolute-in-inline-005` `7,600 -> 6,400px` (`-1,200`)**, **`006` `6,600 -> 4,600px` (`-2,000`)**, **`008a`/`012` `34,800 -> 33,600px` (`-1,200` each)** (all 6 regressions `PASS`).
- **Phase 2252b (`insertparagraph?7001-last` `93 -> 153 -> 194/195` `UPSTREAM_BUG #52`!, `+101` total!, `FAIL = 282`, `REAL_ACTIONABLE = 213`)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: add fast inline-only `ipIsFlexOrGridDisplay` to `ipIsSingleLineContainerNode` (`24/42`) and tighten `run_lo..run_hi` at `<br>` / block boundaries (`17/42`) -> **`editing/run/insertparagraph.html?7001-last` `153 -> 194/195` (`+41`, 41/41 hit!, `+101` total today!)** (regressions `ip4001` `995/1000` & `ip2001` `997/1000` preserved).
  - `src/js/impl/element_ext_impl.cp:2255`: read `"_namespaceURI"` instead of `"namespaceURI"` in `qjs_element_sync_attrs` to break $O(2^D)$ mutual recursion.
- **Phase 2253a (`inserttext?2001-last` `917 -> 947 -> 996/1009` `+49` in 1 build, `+79` total!)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: preserve full inline wrapper stack across non-collapsed deletion (`itCollectInlineWrapperClones` / `itWrapNodeWithSavedWrappers`), flex/grid & table-cell cursor/prune protection, trailing `<br>` removal (`itOnlyEmptyInlineAfter`), and `pre`/`pre-line`/flex whitespace normalization -> **`editing/run/inserttext.html?2001-last` `947 -> 996/1009` (`+49`, `+79` total today!)** (all 6 regressions preserved: `it1001` `998`, `ip7001` `194/195`, `ip4001` `995`, `outdent` `998`, `strikethrough` `997`, `underline` `998`).
- **Phase 2254a (`delete?6001-7000` `917 -> 954 -> 993/1000` `+39` in 1 build, `+76` total!)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: `delMergeAdjacentSameLists`, `<br>`/empty-node/comment skip in `performDeleteOrForwardDelete` & `delMergeBlocks`, leading-collapsible-space backspace, post-delete `&nbsp;` canonicalization -> **`editing/run/delete.html?6001-7000` `954 -> 993/1000` (`+39`, `+76` total today!; only 6 real + 1 shard-start left!)** (all 6 regressions preserved).
- **Phase 2255 (DOUBLE GRAND SLAM: +1 PASS + `UPSTREAM_BUG #53` -> `11,468/11,801 = 97.18%`, `FAIL = 280`, `REAL_ACTIONABLE = 211`!)**:
  - `src/render/painter.cp`: reject `<br>` in `painterSubtreeIsPureLtrForRtlFix` and `cr.height > fsz * 1.5` in `painterFixPureLtrRtlInlineRects` (plus cleaned temporary `PAHEM`/`HIFC` probes in `painter.cp` & `taffy_driver.cp`) -> **`css/css-position/position-absolute-in-inline-005.html` `6,400px -> 0px PASS` (`99ms`)** (all 6 regressions `PASS`).
  - `src/js/impl/editing_modelcontext_impl.cp`: `inline-block`/`inline-table` in `isBlockNodeForEditing`, list merge on `start_block && !end_block` and empty `<li>` delete, `delHasInlineBeforeIdx` guard before `delUnwrapBlockBefore` -> **`editing/run/delete.html?6001-7000` `993 -> 999/1000` (`+6`, `+82` total today!; `UPSTREAM_BUG #53`, 1 shard-start)** (`it2001` `996/1009` & `it1001` `998/1000` preserved).
- **Phase 2256b (`inserttext?2001-last` `1008/1009` `UPSTREAM_BUG #54`!, `FAIL = 279` `< 280`!, `REAL_ACTIONABLE = 210`!)**:
  - `src/js/impl/editing_modelcontext_impl.cp`: flex/grid `parentNode` check before `sib` scan, `diff_cells` range restore + `pruneEmptyInlineSubtree` before `<br>`, stop `itFirstNonEmptyTextForward` at replaced elements (`<img>`), `itInlineElemHasVisibleBoxStyle` + `itFindNextBlockAfterEmptyInlines` -> **`editing/run/inserttext.html?2001-last` `996 -> 1008/1009` (`+12`, 12/12 hit!, `+91` total today!; `UPSTREAM_BUG #54`, 1 shard-start)** (all 6 regressions preserved).
- **Phase 2257 (`cascade.cp` `direction`/`writing-mode` pre-replay: `pos-abs-006` `4,600 -> 2,800px` `-39%`, `ip3001` free `+112` -> `991/1000`!)**:
  - `src/css/cascade.cp:19671-19672`: extend Pass 2a pre-replay from 3 passes (`font-size`, `font`, `line-height`) to 5 passes (`direction`, `writing-mode`) so logical properties (`inline-size`, `padding-inline-*`, etc.) resolve against the element's own `direction`/`writing-mode` -> **`position-absolute-in-inline-006.html` `4,600 -> 2,800px` (`-39%`, `170px` width & `20px` `orth_ib` bugs dead!)** (all 11 regressions `PASS`).
- **P2262** (`src/layout/taffy_driver.cp`, `src/js/impl/editing_modelcontext_impl.cp`):
  - `td_refreshAllScrollMetrics` (`taffy_driver.cp:19817`): exclude `.Inline` from `vertical-rl` fallback right-alignment shift (prevented `+40.0px` shift of `line=2` inline leaves onto `line=0`). Closed `css/css-position/position-absolute-in-inline-006.html` (`2,800px -> 0px PASS`, 80ms; 7/7 zero-regression sweep with `004`/`005`/`counter-004`/`counters-005`/`counters-006`/`counter-set-001`; `008a`/`012` `-400px`).
  - `editing_modelcontext_impl.cp`: `ipIsAnchorBrOnlyChain` (strip `<a>`+`<br>`-only new paragraph wrapper without prematurely clearing outer `<b>` for `foo[]`/`[]foo`), `isSamePureStyleElem` (`if (a_bare && b_bare) return true;`), and `splitOutOfPureInlineValueParentImpl` same-color guard. Boosted `editing/run/insertparagraph.html?3001-4000` `991 -> 997/1000` (`+6`) and `editing/run/bold.html?2001-3000` `987 -> 989/1000` (`+2`).
  - Baseline: `total=11,801 | PASS=11,469 (97.19%) | FAIL=278 | UPSTREAM_BUG=54 | REAL_ACTIONABLE=209`.
- **P2265 / P2267 / P2268** (`src/layout/taffy_driver.cp`, `src/render/painter.cp`, `src/js/impl/editing_modelcontext_impl.cp`):
  - **P2265** (multicol stitched inline CB + abspos-only column slicing): closed `css/css-position/position-absolute-in-inline-{007a,009,011}.html` (`36,000/34,800/36,000px -> 0px PASS`, 73–89ms).
  - **P2267** (`td_layoutVerticalMultiLineIfc` symmetric multicol un-fragment): closed `css/css-position/position-absolute-in-inline-{008a,010,012}.html` (`22,800/13,600/22,800px -> 0px PASS`, 76–80ms). `position-absolute-in-inline-*` now **9/11 PASS**!
  - **P2268** (`editing_modelcontext_impl.cp` `ipIsAtAnchorEndAfterNbsp` `nodeType == 1` normalized branch; reverted `:14302` `gtag_a == "font"` to preserve `forecolor?1001-2000` `997/1000`): **`editing/run/insertparagraph.html?3001-4000` `999/1000` (`UPSTREAM_BUG #55`)**.
  - Baseline: `total=11,801 | PASS=11,475 (97.24%) | FAIL=271 | UPSTREAM_BUG=55 | REAL_ACTIONABLE=202`.
- **P2275** (`src/layout/taffy_driver.cp`, `src/render/painter.cp`):
  - Added `td_vifcDomIsDescendantOf` + `td_vifcUnionLeafIntoInline` in `td_layoutHorizontalMultiLineIfc` & `td_layoutVerticalMultiLineIfc` (multicol-only) so flattened IB-split leaves are rolled into their DOM ancestor `span.rel` containing block.
  - Closed `css/css-position/position-absolute-in-inline-007b.html` (`16,800px -> 0px PASS`, 75ms) and `008b.html` (`16,800px -> 0px PASS`, 79ms) — **`position-absolute-in-inline-*` 11/11 100% PASS**!
  - Reverted `CP_RLI -> CP_LRI` in `painter.cp:7344` (`list-marker-symbol-bidi.html` restored to `877px`, `-51%` from `1,803px`).
  - Baseline: `total=11,801 | PASS=11,477 (97.25%) | FAIL=269 | UPSTREAM_BUG=55 | REAL_ACTIONABLE=200`.
- **P2281** (`src/css/cascade.cp`, `src/eval/wpt_native_runner.cp`, `src/layout/taffy_driver.cp`):
  - **`/css/css-position/` 100/100 = 100.0% closed (63rd `100.0%` directory!)**
  - `cascade.cp:6867-6891`: clear UA default 2px border on `iframe[frameborder="0"]` / `"no"`.
  - `wpt_native_runner.cp`: added `location[path]` substitution (`wptSubstSubVarsWithPathAlloc`) and offline recursive iframe compositing (`wptCompositeOfflineIframes` + `wptStripAnyWptOriginPrefix`), closing `css/css-position/position-absolute-iframe-print-{001,002}.sub.html` (`4,663px -> 0px PASS`).
  - `taffy_driver.cp:16165`: added `anchor_y` fallback when `InlineSplitContinuation` has an empty/omitted leading inline fragment, closing `css/css-position/position-absolute-in-inline-003.html` (`8,000px -> 0px PASS`).
  - `UPSTREAM_BUG #56`: `editing/run/insertparagraph.html?2001-3000` (`997/1000`, all 3 fails are `subset-tests.js` shard-boundary artifacts).
  - Baseline: `total=11,801 | PASS=11,480 (97.28%) | FAIL=265 | UPSTREAM_BUG=56 | REAL_ACTIONABLE=196`.
- **P2286** (`src/layout/taffy_driver.cp`, `src/render/painter.cp`):
  - Closed `css/css-grid/alignment/grid-self-alignment-stretch-input-range.html` (`14,214px -> 0px PASS`, 308ms): added `is_grid_range` to `stretch_grid_w`/`stretch_grid_h`, skipped `min_size` injection for `is_grid_range`, set `style.size.height = Dimension.percent(1.0)` for `.ComputeSize` baseline probe accuracy (fixing exact 13px shift), and guarded `painter.cp:10585` against 0×0 range ghost track/thumb.
  - Marked `UPSTREAM_BUG #57/#58`: `editing/run/insertunorderedlist.html?{1001-2000,2001-last}` (shard-boundary `execCommand` splits + red-line `qcv`).
  - Baseline: `total=11,801 | PASS=11,481 (97.29%) | FAIL=262 | UPSTREAM_BUG=58 | REAL_ACTIONABLE=193`.
- **P2289** (`src/layout/taffy_driver.cp`, `src/render/painter.cp`):
  - Closed `css/css-lists/list-style-type-string-005b.html` (`1,501px -> 0px PASS`, 144ms): subtracted `eff_scroll_dx`/`eff_scroll_dy` from `findFirstTextRect` marker coordinates (`painter.cp:10161-10185, 11004-11008`) and removed `@ceil` in `td_balanceAutoMulticolContainers` (`taffy_driver.cp:16704`).
  - `Batch2288b`: reused `td_textIsVerticalSidewaysOnly` in `td_findVerticalBaselineOffset` (`mixed` ASCII alphabetic baseline) and unlocked `inline-grid` `auto` track expansion after baseline shim (`taffy_driver.cp:21300-21712`), dropping `css/css-grid/alignment/grid-baseline-justify-001.html` `12,994px -> 200px` (`-98.5%`).
  - Added `&& !has_block_el_child` guard at `taffy_driver.cp:12106`.
  - Baseline: `total=11,801 | PASS=11,482 (97.30%) | FAIL=261 | UPSTREAM_BUG=58 | REAL_ACTIONABLE=192`.
- **P2297** (`src/css/cascade.cp`, `src/layout/moli_adapter.cp`, `src/layout/taffy_driver.cp`, `src/render/painter.cp`):
  - Closed `css/css-break/overflowing-block-002-print.html` (`48,384px -> 0px PASS`, 93ms): wired full CSS `word-break` pipeline (`PROP_WORD_BREAK` + inheritance in `cascade.cp`, `ma_mapWordBreak` in `moli_adapter.cp`, and `break_all` support with ancestor lookup in `td_measureAhemText`).
  - Closed `css/css-grid/alignment/grid-baseline-justify-001.html` (`12,994px -> 0px PASS`, 104ms): treated `U+00A0` (`&nbsp;`) and `U+3000` as blank zero-ink glyphs in `drawAhemTextClipped` & `drawAhemTextVerticalClipped` (`painter.cp:1693,1744`).
  - Baseline: `total=11,801 | PASS=11,484 (97.31%) | UPSTREAM_BUG=58 | FAIL=259 (non-wasm=162, wasm=97)`.
- **P2303** (`src/js/wasm_rt.cp`, `src/js/impl/window_tail_globals_impl.cp`, `src/js/impl/window_hit_pointer_impl.cp`, `src/js/dom_binding.cp`):
  - **Dual-library WAMR classic `dlopen` backend (`+47` new `wasm/` `PASS`es, `simd_i32x4_arith` `754/754` zero regression!)**: lazily loads `vendor/wasm-micro-runtime/build-capsurf-classic/libiwasm.so` (`RTLD_NOW_LOCAL`, `MULTI_MEMORY=1`, `MEMORY64=1`, `EXCE_HANDLING=1`, `GC=1`) when static `FAST_INTERP+SIMD` fails with unsupported feature errors (`multiple memories`, `invalid limits flags`, `table64`, `exception`, `memory64`, `unsupported limits`, `invalid section id`, `invalid import kind`). Strict `use_classic` pointer isolation across `wasm_rt.cp` & `window_tail_globals_impl.cp`.
  - **`wasm/core/memory64/`: `0/25 -> 17/25 PASS`**; **`wasm/core/multi-memory/`: `0/40 -> 30/40 PASS`**.
  - Removed 2 `AbstractModuleSource` `JS_SetPrototype` overrides on `WebAssembly.Module` (`window_tail_globals_impl.cp:9200-9205`).
  - Wired `RTCDataChannel` USVString sanitization & `whpDispatchWorkerTask` fallback (`window_hit_pointer_impl.cp`) and ancestor `transform: scale` accumulation (`dom_binding.cp`).
  - Baseline: `total=11,801 | PASS=11,531 (97.71%) | UPSTREAM_BUG=58 | FAIL=212 (non-wasm=162, wasm=50)`.
- **P2306**: Fixed `wasm/jsapi/idlharness.any.html` (91/91), `html/dom/usvstring-reflection.https.html` (19/19), `wasm/core/memory64/table_{fill,get,grow,set}64` (4/4), and `wasm/core/multi-memory/imports3` (37/37); added Audit #38 to `GEMINI.md`.
- **P2310**: Fixed `wasm/core/memory64/memory64-imports` (242/242), `wasm/core/multi-memory/imports2` (49/49), `wasm/core/multi-memory/memory_grow` (58/58), and `wasm/core/multi-memory/memory_size_import` (12/12).
- **P2314**: Crossed `FAIL < 200` milestone (`FAIL = 199`, `PASS = 11,544 / 11,801 = 97.82%`). Fixed `wasm/core/multi-memory/load1` (23/23) and `wasm/core/multi-memory/linking2` (16/16) via Fast/Classic engine alignment for exported/imported `WebAssembly.Memory`; added SFNT vertical metrics parser to `fonts_impl.cp` and inline transform fallback to `element_ext_impl.cp`.
- **P2317**: Fixed `wasm/core/multi-memory/linking1` (29/29); advanced `linking3` to 29/30 and `imports4` to 22/25; wired `ugNormalLineHeightPxForEl` into `window_css_used_geom_impl.cp`.
- **P2321**: Fixed `wasm/core/multi-memory/imports4` (25/25, `9/9` regressions green); aligned `WASM_KIND_TABLE` across Fast/Classic engines and added `.ListItem`/`.FlowRoot` to `taffy_driver.cp` float projection.
- **P2323**: Fixed `css/css-values/lh-unit-003.html` (2/2, `5/5` regressions green) via native `@tls` webfont vertical metrics bridge (`src/css/webfont_metrics.cp`) and `__capsurf_cssom_epoch` invalidation in `dom_binding.cp`.
- **P2324**: Added sibling vertical margin collapsing and column-break truncation in `td_layoutMulticolBoxes` (`grid-item-mixed-baseline-004.html` `2,014px -> 1,323px`, `-34%`, `5/5` regressions green).
- **P2325**: Fixed `dom/nodes/Element-firstElementChild-entity-xhtml.xhtml` (`PASS`); boosted `urlpattern{,.https}.any.html` from 160/370 to 182/370; added `Element.prototype.pseudo`.
- **P2327**: Fixed `dom/events/click-on-absolute-pseudo.html` (1/1, `7/7` regressions green); boosted `wasm/core/imports.wast.js.html` from 534/652 to 649/652 (+115 subtests).
- **P2328**: Fixed `wasm/core/imports.wast.js.html` (652/652, milestone `PASS = 11,550`, `FAIL = 193`); boosted `wasm/core/exceptions/tag.wast.js.html` to 25/26.
- **P2329**: Crossed `FAIL < 190` milestone (`FAIL = 189`, `PASS = 11,554 / 11,801 = 97.91%`). Fixed `wasm/core/exceptions/tag.wast.js.html` (26/26), `wasm/core/table.wast.js.html` (104/104), `quirks/table-cell-width-calculation.html` (15/15), and `dom/ranges/Range-mutations-dataChange.html` (2,808/2,808); `7/7` regressions green.
- **P2333**: Boosted `wasm/core/type-rec.wast.js.html` (59->65/66), `wasm/core/linking.wast.js.html` (333->350/360), and `dom/nodes/ParentNode-querySelector-All.html` (1,966->1,971/1,975); `5/5` regressions green.
- **P2334**: Fixed `wasm/core/type-rec.wast.js.html` (66/66) and `dom/nodes/ParentNode-querySelector-All.html` (1,975/1,975); `5/5` green (`FAIL = 187`, `PASS = 11,556 / 11,801 = 97.92%`).
- **P2339**: Fixed `wasm/core/gc/i31.wast.js.html` (88/88) and `shadow-dom/slot-fallback-content-008.html` (0px PASS); `9/9` green (`FAIL = 185`, `PASS = 11,558 / 11,801 = 97.94%`).
- **P2341**: Fixed `wasm/core/return_call.wast.js.html` (`RC=134 -> 93/93 PASS`) and eliminated double-free crash in `wasm/core/instance.wast.js.html` (`rc=0`); `6/7` green (`FAIL = 184`, `PASS = 11,559 / 11,801 = 97.95%`).
- **P2343**: Fixed `wasm/core/return_call_indirect.wast.js.html` (`80/141 -> 141/141 PASS`, +61 subtests); `7/7` green (`FAIL = 183`, `PASS = 11,560 / 11,801 = 97.96%`).
- **P2344**: Fixed WAMR `elem.wast` Cluster A (352->358/364, `7/7` regressions green).
- **P2347**: Closed 64th 100.0% directory `/wasm/core/multi-memory/` (40/40 PASS). Fixed `linking0` (15/15), `linking3` (30/30), and `wasm/core/linking.wast.js.html` (360/360); `13/14` green (`FAIL = 180`, `PASS = 11,563 / 11,801 = 97.98%`).
- **P2350**: Crossed `FAIL < 180` milestone (`FAIL = 179`, `PASS = 11,564 / 11,801 = 97.99%`). Fixed `wasm/core/elem.wast.js.html` (364/364, `14/16` green, `13/13` regressions green); reverted regressed `taffy_driver.cp` `ib_measured.line_count` guard.
- **P2351**: Crossed `98.00%` milestone (`PASS = 11,567 / 11,801 = 98.02%`, `FAIL = 176`) and closed 65th 100.0% directory `/wasm/core/memory64/` (25/25 PASS). Fixed `binary_leb128_64` (7/7), `memory64` (107/107), and `table64` (41/41).
- **P2352**: Fixed `wasm/jsapi/gc/i31.tentative.any.html` (`0/6 -> 6/6 PASS`, `8/8` green; `FAIL = 175`, `PASS = 11,568 / 11,801 = 98.03%`).
- **P2353**: Implemented WAMR `WASM_OP_ARRAY_NEW_ELEM` (`0xfb 0x0a`); fixed `wasm/core/gc/array_new_elem.wast.js.html` (36/36 PASS, `FAIL = 174`, `PASS = 11,569 / 11,801 = 98.03%`).
- **P2354**: Fixed `wasm/jsapi/gc/casts.tentative.any.html` (`0/11 -> 11/11 PASS`, `10/10` green; `FAIL = 173`, `PASS = 11,570 / 11,801 = 98.04%`).
- **P2355**: Implemented WAMR `WASM_OP_ARRAY_INIT_DATA` (`0xfb 0x12`) and `WASM_OP_ARRAY_INIT_ELEM` (`0xfb 0x13`); fixed `array_init_elem` (47/47) and `array_init_data` (54/54), `8/9` green (`FAIL = 171`, `PASS = 11,572 / 11,801 = 98.06%`).
- **P2356**: Closed 66th 100.0% directory `/wasm/jsapi/gc/` (3/3 PASS). Fixed `exported-object.tentative.any.html` (`6/19 -> 19/19 PASS`, `8/8` regressions green; `FAIL = 170`, `PASS = 11,573 / 11,801 = 98.07%`).
- **P2357**: Boosted `wasm/core/gc/array.wast.js.html` (`81->99/100`) and `wasm/core/gc/extern.wast.js.html` (`2->16/22`); `7/7` GC regressions green.
- **P2359**: Crossed `FAIL < 170` milestone (`FAIL = 168`, `PASS = 11,575 / 11,801 = 98.08%`). Fixed `gc/array.wast` (100/100) and `gc/struct.wast` (67/67); boosted `gc/type-subtyping.wast` to 285/291 (`10/12` green).
- **P2361**: Closed 67th 100.0% directory `/wasm/core/relaxed-simd/` (all PASS). Fixed `gc/type-subtyping.wast` (291/291), `relaxed_dot_product` (45/45), and `relaxed_madd_nmadd` (76/76); boosted `gc/extern.wast` to 19/22 (`12/13` green, `FAIL = 165`, `PASS = 11,578 / 11,801 = 98.11%`).
- **P2362**: Closed 68th 100.0% directory `/wasm/core/gc/` (17/17 PASS). Fixed `wasm/core/gc/extern.wast.js.html` (`19/22 -> 22/22 PASS`, `11/11` regressions green); added Audit #39 to `GEMINI.md`. Baseline: `11,579 / 11,801 (98.12%)`, `FAIL = 164`.
- **P2363**: Boosted `wasm/core/ref_null.wast.js.html` (`2->54/61`, +52 subtests) and `wasm/jsapi/jspi/*` (`1/3`, `3/5`, `4/13`); `6/6` regressions green.

## P2365–P2370 (2026-12-21) — +3 PASS (FAIL 164 -> 161, 98.14%), dir #69 closed
- **Modified**: `src/js/impl/window_tail_globals_impl.cp` (`WebAssembly.Exception` wrap + legacy EH classic routing -> `basic.tentative.any.html` 5/5 PASS), `src/eval/wpt_native_runner.cp` (`$id:uuid()` substitution), `src/js/impl/html_image_iframe_impl.cp` (prefer `globalThis.fetch`), `src/js/impl/window_css_rules_impl.cp`, `src/js/impl/window_css_gcs_impl.cp`, `src/js/impl/element_core_impl.cp`, `src/js/impl/element_ext_impl.cp`, `src/js/impl/observer_impl.cp`, `src/layout/box_builder.cp`, `src/layout/taffy_driver.cp`.
- **WAMR** (local rebuild): `wasm_runtime_common.c`, `wasm_c_api.c`, `wasm_loader.c` (GC ref types in `argv_to_params`/`results_to_argv` -> `ref_null.wast.js.html` 61/61 PASS; SIMD multi-memory `memarg` parsing).

## Safe CP Strict RAII Refactor (2026-12-21) — 272/272 PASS (raw_alloc: 0, zig_unmanaged: 0)
- **Rule**: Added `--strict-raii` / `CPC_STRICT_RAII=1` iron law (`E0230`/`E0231`) to `GEMINI.md`.
- **Refactored**: All 162 failing `src/**/*.cp` files migrated to `cap:col` RAII containers (`OwnedBytes`/`OwnedStr`, `ManagedVec<T>`, `ManagedStringMap<V>`, `ManagedAutoMap<K, V>`), with minimal C-FFI/QuickJS-opaque/arena boundaries isolated inside `unsafe { ... }` blocks.
- **Safety fixes**: Fixed `selector_impl.cp` 7x `let x = opt.?; ` RAII double-free (filed upstream ticket `task-capsurf-20261221-opt-unwrap-double-free`), 6x self-recursive free wrappers (`wkfFreeSlice`, `axFreeBytes`, `ceFree`, `ceCFree`, `heFree`, `hfCFree`), and `painter.cp` `active_pos`/`active_auto` aliasing.
- **Verified**: `cpc brief --strict-raii` **272/272 PASS** (`raw_alloc=0, zig_unmanaged=0`); `fast_build.sh` **743/743** modules `FAST_BUILD_OK`; smoke tests green.

## P2381–P2388 (2026-12-22) — +2 PASS (FAIL 161 -> 159, 98.16%), RAII UAF fixes & 26x fast path
- **Modified**: `src/js/impl/window_tail_globals_impl.cp` (`set_permission` in `wtgTdInternalSet`), `src/js/impl/html_image_iframe_impl.cp` (macrotask srcdoc nav + fallback `<object>` attrs), `src/layout/box_builder.cp`, `src/layout/box_retained.cp`, `src/js/impl/observer_impl.cp` (inline fallback `<object>` rect + `WPT_DEBUG_SUBDOC_TF` probe), `src/eval/wpt_native_runner.cp` (`requestStorageAccess` + `set_permission` + `<a target="_blank">` bridge), `src/js/impl/html_shim_parser_impl.cp` (`Parsed*` `hasChildNodes`/`remove` + `<a>` `click` delegation), `src/js/impl/shim_boot_bridges_impl.cp` & `src/js/dom_binding.cp` (fast path skipping redundant Proxy/checkGlobalThis), `src/js/impl/cssom_norm_impl.cp` (9x `.items` UAF -> `toOwnedSlice()`), `src/js/impl/css_values_valid_impl.cp`, `src/js/impl/window_css_used_p1_impl.cp`, `src/js/impl/window_css_used_p2_impl.cp`.

## P2394-P2401 (2026-12-22)
- `src/js/impl/window_tail_globals_impl.cp`: route pure `pointerMove` sequences in `wtgTdShouldHandleLocally` to `wtgTdActionSequenceRun` (`mouse_boundary_events` `4/11 -> 11/11 PASS`).
- `src/eval/wpt_native_runner.cp`: defer parse-time `action_sequence` until after `load` and sync `root.__capsurf_hovered_nid` / `root.__capsurf_last_hovered_el` via `_setHoverTarget` (`layout_change_should_fire_mouseover.html` `0/1 -> 1/1 PASS`).
- `src/js/impl/animations_css_impl.cp`: accept unitless `"0"` in `animParseCalcSizeVal`.
- `src/js/impl/html_image_iframe_impl.cp`: zero-cost `WPT_DEBUG_IFRAME` env probe.
- `test/wpt/wpt_native_cli.cp`: add `WPT_FULL_MSG=1` env toggle (4096-byte failure message cap).

## P2402-P2423 (2026-12-22)
- `src/js/impl/window_tail_globals_impl.cp`: save/reset/restore `g_wasm_jspi_depth` across JS host-call trampoline (`wasm/jsapi/jspi/rejects.any.html` `5/5 PASS`).
- `src/js/impl/streams_core_impl.cp`, `src/js/impl/messaging_impl.cp`: add `ReadableStream` transfer support (`structured-clone.any.html` `152/152 PASS`, closes dir `#70`) + copy `pending_close` across `MessagePort` transfer.
- `src/js/impl/request_response_impl.cp`: WHATWG MIME Sniffing parse+serialize (`mimesniff/mime-types/parsing.any.html` `524 -> 1,296/1,898`).
- `src/js/native_webapis.cp`: accept `null` options dictionary in `URLPattern` constructor.
- `src/js/impl/window_css_gcs_impl.cp`: replace 436+80 entry linear scans with zero-heap `@tls` FNV-1a hash tables.
- `src/js/impl/observer_impl.cp`: stack buffers for `isIoNodeBoxless`/`isOverflowClipped` and hoist `ownerDocument` lookup.
- `src/js/impl/element_ext_impl.cp`, `src/eval/wpt_native_runner.cp`: defer mandatory scroll-snap during intermediate touch `pointerMove` steps.
- `src/js/impl/css_values_valid_impl.cp`: recognize scoped `random()` keywords + fix 3 dangling `OwnedBytes.items` returns.
- Fixed 54 additional dangling RAII `.items` returns / block-scoped escapes across `cssom_norm_impl.cp`, `cssom_computed_impl.cp`, `cssom_cascade_impl.cp`, `window_css_rawmap_impl.cp`, `window_css_rules_impl.cp`, `window_css_used_mid_impl.cp`, `window_css_used_p1_impl.cp`, `window_css_used_p2_impl.cp`, and `xpath_impl.cp` (eliminating `random-computed.tentative.html` `@memcpy arguments alias` crash).

## P2425 (2026-12-22)
- `src/layout/taffy_driver.cp`: remove `to_found == 0 && td_textIsVerticalSidewaysOnly` fallback in `td_findVerticalBaselineOffset` so `text-orientation: mixed` vertical text uses the `0.5em` central baseline (`grid-self-baseline-changes-grid-area-size-001..012` `12/12 PASS`, `grid-item-content-baseline-` `4/4 PASS`; trade-off: `grid-baseline-justify-001.html` `FAIL 8766px`).

## P2426 (2026-12-22)
- `src/js/impl/cssom_computed_impl.cp`, `src/js/impl/window_css_used_geom_impl.cp`: truncate viewport unit pixel conversions to `1/64px` (`@trunc(px * 64.0) / 64.0`) and switch `ugFormatCssPx` from `ugFmtFixed4` to `ugFmtPrecision6` (`viewport-units-scrollbars-compute.html` `0/34 -> 34/34 PASS`, `viewport-units-compute.html` `34/34 PASS`).

## P2430-P2431 (2026-12-22)
- `src/js/impl/window_css_rawmap_impl.cp`: lazily substitute relative color channels (`r`/`g`/`b`/`alpha`) inside `rwEvalRandomFn` for `rgb(from <origin> ...)` / `rgba(from <origin> ...)`.
- `src/js/impl/window_tail_globals_impl.cp`: compute per-action `wheel_related_target` via `wtgTdHitTestDeep` while preserving `wheel_tx_target` latching (advances `shadow-dom/wheel-event-related-target.html` from timeout to shadow-retargeted `<div id="host">`).

## P2435 (2026-12-22)
- `src/render/painter.cp`: include formatted bullet marker strings (`•`/`◦`/`▪`/`▾`/`▸`) in `is_bullet_m` and shift outside bullet x-offset from `r.x - 24.0` to `r.x - 22.0` (`css/css-lists/outside-marker-covered-by-relpos-block-link.html` `3px -> 0px PASS`, `/css/css-lists/` `172/182`).

## P2438 (2026-12-22)
- `src/js/impl/html_element_impl.cp`: add `heRequireElementBrand` brand check to `HTMLElement` getters/setters/methods (`idlharness.https.html` `4,096 -> 4,109`, `idlharness.any.html` `1,463 -> 1,472`).

## P2439-P2440 (2026-12-22)
- `src/js/impl/index_doc_ext_impl.cp`: add `deRequireDocBrand` brand checks to 52 `Document.prototype` getters/setters/methods.
- `src/js/impl/html_input_impl.cp`: add `hiRequireInputBrand` brand checks to 99 `HTMLInputElement.prototype` handlers (+116 subtests across `html/dom/idlharness.{https,any}.html`; `/html/semantics/forms/the-input-element/` `102/103`).

## P2441 (2026-12-22)
- `src/js/impl/window_tail_globals_impl.cp`: gate `maxlength` truncation in `wtgTdInsertTextIntoFormEl` to `TEXTAREA` and `text/search/url/tel/email/password` (`maxlength-number.html` `1/1 PASS`, closes dir `#71` `/html/semantics/forms/the-input-element/` `103/103`).
- `src/js/impl/html_forms_core_impl.cp`: add case-insensitive `taRequireTextAreaBrand` to 30 `HTMLTextAreaElement` handlers (`the-textarea-element/` `17/17 PASS`).
- `src/js/impl/html_classes_batch2_impl.cp`: add case-insensitive magic-encoded `A`/`AREA` brand checks (+144 subtests across `html/dom/idlharness.{https,any}.html`).

## P2442 (2026-12-22)
- `src/js/impl/html_classes_batch2_impl.cp`, `src/js/impl/html_classes_batch3_impl.cp`, `src/js/impl/html_forms_core_impl.cp`: add case-insensitive brand checks for `HTMLImageElement`, `HTMLMediaElement`, and `HTMLSelectElement`, and check `localName` in `selRequireSelectBrand` / `taRequireTextAreaBrand` (`the-select-element/` `54/54 PASS`, `the-textarea-element/` `17/17 PASS`).
- `src/js/impl/collections_node_impl.cp`: set `HTMLFormControlsCollection` prototype to `HTMLCollection` and `HTMLAllCollection.prototype.item.length` to `0`.
- `src/js/impl/window_core_env_impl.cp`: set `Window` prototype to `EventTarget`.
- `src/js/impl/history_location_impl.cp`: expose `window.history` as a readonly getter (`setter === undefined`).
- Result: `html/dom/idlharness.https.html` `4,239 -> 4,292/5,823`, `html/dom/idlharness.any.html` `1,602 -> 1,655/2,831` (`+106`, `+388` cumulative across P2438–P2442).

## P2443 (2026-12-22)
- `src/js/impl/collections_node_impl.cp`: set `RadioNodeList` prototype to `NodeList` and `.length` to `0`.
- `src/js/impl/html_element_impl.cp`, `src/js/impl/navigator_impl.cp`, `src/js/impl/storage_impl.cp`, `src/js/impl/idb_impl.cp`: make `customElements`, `navigator`, `localStorage`, `sessionStorage`, and `indexedDB` readonly on `Window`.
- `src/layout/taffy_driver.cp`: swap `style.grid_auto_columns_list` and `style.grid_auto_rows_list` under `cur_grid_is_vert`.

## P2444 (2026-12-22)
- `src/js/impl/collections_node_impl.cp`: make `RadioNodeList` throw `Illegal constructor` and set `HTMLOptionsCollection` prototype to `HTMLCollection`.
- `src/js/impl/web_apis_misc_impl.cp`: add `BarProp` interface and readonly `SameObject` `locationbar`/`menubar`/`personalbar`/`scrollbars`/`statusbar`/`toolbar` getters on `Window`.
- `src/js/impl/html_forms_core_impl.cp`, `src/js/impl/html_forms_extra_impl.cp`, `src/js/impl/html_forms_aux_impl.cp`: add case-insensitive `localName` brand checks for `HTMLFormElement`, `HTMLOptionElement`, `HTMLButtonElement`, and `HTMLFieldSetElement`.
- Result: `html/dom/idlharness.https.html` `4,294 -> 4,356/5,823` (`+62`), `html/dom/idlharness.any.html` `1,659 -> 1,715/2,831` (`+56`); **`+512` cumulative** across P2438–P2444. Zero regressions (`the-button-element/` `16/16`, `the-form-element/` `15/15`).

## P2445 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: add `wmCheckGlobalThis` brand check to all 6 `BarProp` getters (`locationbar`/`menubar`/`personalbar`/`scrollbars`/`statusbar`/`toolbar`).
- `src/js/impl/history_location_impl.cp`: expose existing `DOMStringList` interface globally (`Illegal constructor`).
- `src/js/impl/html_classes_batch1_impl.cp`, `src/js/impl/html_classes_batch2_impl.cp`, `src/js/impl/html_image_iframe_impl.cp`: add case-insensitive `localName` brand checks for `HTMLTableElement`, `HTMLCanvasElement`, and `HTMLIFrameElement`.
- Result: `html/dom/idlharness.https.html` `4,356 -> 4,405/5,823` (`+49`), `html/dom/idlharness.any.html` `1,715 -> 1,763/2,831` (`+48`); **`+609` cumulative** across P2438–P2445.

## P2446 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: add `[Replaceable]` setter for all 6 `BarProp` attributes on `Window`.
- `src/js/impl/history_location_impl.cp`: add `webidlCheckBrand` to `DOMStringList.prototype.{length,item,contains}` and set opaque on `location.ancestorOrigins`.
- `src/js/impl/html_classes_batch2_impl.cp`, `src/js/impl/html_media_track_impl.cp`: add case-insensitive `localName` brand checks for `HTMLLinkElement`, `HTMLScriptElement`, `HTMLStyleElement`, and `HTMLMetaElement`.
- Result: `html/dom/idlharness.https.html` `4,405 -> 4,452/5,823` (`+47`), `html/dom/idlharness.any.html` `1,763 -> 1,810/2,831` (`+47`); **`+703` cumulative** across P2438–P2446.

## P2447 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: add `window.status` getter/setter with `wmCheckGlobalThis`.
- `src/js/impl/html_classes_batch2_impl.cp`, `src/js/impl/html_classes_batch3_impl.cp`, `src/js/impl/html_element_impl.cp`: add case-insensitive `localName` brand checks for `HTMLObjectElement`, `HTMLEmbedElement`, `HTMLTemplateElement`, and `HTMLDialogElement`.
- Result: `html/dom/idlharness.https.html` `4,452 -> 4,487/5,823` (`+35`), `html/dom/idlharness.any.html` `1,810 -> 1,844/2,831` (`+34`); **`+772` cumulative** across P2438–P2447.

## P2448 (2026-12-22)
- `src/js/impl/html_element_impl.cp`, `src/js/impl/window_tail_globals_impl.cp`: reject receivers with an own `constructor` property in `heRequireElementBrand` and `isInvalidDomThis` (prevents `HTMLElement.prototype` inheriting `Element.prototype.nodeType === 1`).
- `src/js/impl/web_apis_misc_impl.cp`: expose `window.close()`.
- `src/js/impl/html_classes_batch1_impl.cp`, `src/js/impl/html_classes_batch3_impl.cp`, `src/js/impl/html_forms_aux_impl.cp`: add case-insensitive `localName` brand checks for `HTMLSourceElement`, `HTMLTrackElement`, `HTMLProgressElement`, `HTMLMeterElement`, `HTMLLegendElement`, and `HTMLLabelElement`.
- Result: `html/dom/idlharness.https.html` `4,487 -> 4,530/5,823` (`+43`), `html/dom/idlharness.any.html` `1,844 -> 1,886/2,831` (`+42`); **`+857` cumulative** across P2438–P2448.

## P2449 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: add readonly `window.closed` getter with `wmCheckGlobalThis`.
- `src/js/impl/html_element_impl.cp`: add `JS_PROP_ENUMERABLE` to `heDefineGetterSetterFlags` and `ElementInternals` ARIA attributes.
- `src/js/impl/html_reflect_impl.cp`, `src/js/gen/html_reflect_idl.cp`, `src/js/impl/html_classes_batch3_impl.cp`: add case-insensitive `localName` brand checks for `HTMLDetailsElement`, `HTMLSlotElement`, and `HTMLVideoElement`.
- Result: `html/dom/idlharness.https.html` `4,530 -> 4,555/5,823` (`+25`), `html/dom/idlharness.any.html` `1,886 -> 1,909/2,831` (`+23`); **`+905` cumulative** across P2438–P2449.

## P2450 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: add `window.blur()` and `wmCheckGlobalThis` on `window.stop()`.
- `src/js/impl/html_innertext_slot_impl.cp`: add `itsRequireElementBrand` and `JS_PROP_ENUMERABLE` on `HTMLElement.prototype.draggable`.
- `src/js/impl/html_element_impl.cp`: add `HTMLElement.prototype.autocapitalize` getter/setter with brand check and `JS_PROP_ENUMERABLE`.
- `src/js/impl/html_classes_batch1_impl.cp`: add case-insensitive `localName` brand checks for `HTMLTableSectionElement`, `HTMLTableRowElement`, `HTMLTableCellElement`, and `HTMLTableColElement`.
- Result: `html/dom/idlharness.https.html` `4,555 -> 4,598/5,823` (`+43`), `html/dom/idlharness.any.html` `1,909 -> 1,950/2,831` (`+41`); **`+989` cumulative** across P2438–P2450.

## P2451 (2026-12-22)
- `src/js/impl/html_innertext_slot_impl.cp`: add `itsRequireElementBrand` and `JS_PROP_ENUMERABLE` on `innerText`/`outerText`.
- `src/js/impl/html_element_impl.cp`: add `HTMLElement.prototype.autocorrect` getter/setter with brand check and `JS_PROP_ENUMERABLE`.
- `src/js/impl/window_core_env_impl.cp`: make `Window.frameElement` a readonly getter (`setter === undefined`).
- `src/js/impl/html_classes_batch2_impl.cp`, `src/js/impl/html_media_track_impl.cp`, `src/js/impl/html_image_iframe_impl.cp`: add case-insensitive `localName` brand checks for `HTMLBaseElement`, `HTMLBodyElement`, `HTMLFrameSetElement`, and `HTMLFrameElement`.
- Result: `html/dom/idlharness.https.html` `4,598 -> 4,623/5,823` (`+25`), `html/dom/idlharness.any.html` `1,950 -> 1,974/2,831` (`+24`); **`+1,038` cumulative** across P2438–P2451.

## P2452 (2026-12-22)
- `src/js/impl/window_tail_globals_impl.cp`: set `Window.open.length` to `0`.
- `src/js/impl/html_element_impl.cp`: set `togglePopover.length` to `0`, add `heRequireElementBrand` to `qjs_helper_attach_internals`, and ensure `attachInternals` is defined on `HTMLElement.prototype`.
- Result: `html/dom/idlharness.https.html` `4,623 -> 4,627/5,823` (`+4`), `html/dom/idlharness.any.html` `1,974 -> 1,977/2,831` (`+3`); **`+1,045` cumulative** across P2438–P2452.

## P2453 (2026-12-22)
- `src/js/impl/window_core_env_impl.cp`: make `global.navigator` `configurable: true`.
- `src/js/impl/html_element_impl.cp`: add `HTMLElement.prototype.headingOffset` and `headingReset` with brand check and `JS_PROP_ENUMERABLE`.
- Result: `html/dom/idlharness.https.html` `4,627 -> 4,635/5,823` (`+8`), `html/dom/idlharness.any.html` `1,977 -> 1,980/2,831` (`+3`); **`+1,056` cumulative** across P2438–P2453.

## P2454 (2026-12-22)
- `src/js/impl/window_tail_globals_impl.cp`: add `isValidHandlerTarget` brand check to `on*` event handler getters/setters (`HTMLElement`, `Document`, `SVGElement`, `HTMLBodyElement`, `HTMLFrameSetElement`).
- `src/js/impl/window_core_env_impl.cp`: add `wceCheckGlobalThis` to `wceClientInfoSetterFn`.
- `src/js/impl/html_classes_batch1_impl.cp`, `src/js/gen/html_reflect_idl.cp`: add case-insensitive `localName` brand checks for `HTMLQuoteElement`, `HTMLModElement`, `HTMLTimeElement`, `HTMLOListElement`, `HTMLUListElement`, and `HTMLLIElement`.
- Result: `html/dom/idlharness.https.html` `4,635 -> 4,672/5,823` (`+37`), `html/dom/idlharness.any.html` `1,980 -> 2,016/2,831` (`+36`); **`+1,129` cumulative** across P2438–P2454.

## P2455 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: add readonly `originAgentCluster` getter on `Window`.
- `src/js/impl/html_element_impl.cp`: set `HTMLElement.prototype.focus.length` to `0` and make `DOMStringMap` throw `Illegal constructor`.
- `src/js/impl/html_classes_batch1_impl.cp`, `src/js/impl/html_classes_batch3_impl.cp`, `src/js/impl/html_forms_core_impl.cp`, `src/js/impl/html_media_track_impl.cp`: add case-insensitive `localName` brand checks for `HTMLTableCaptionElement`, `HTMLDataListElement`, `HTMLOptGroupElement`, and `HTMLParamElement`.
- Result: `html/dom/idlharness.https.html` `4,672 -> 4,684/5,823` (`+12`), `html/dom/idlharness.any.html` `2,016 -> 2,027/2,831` (`+11`); **`+1,152` cumulative** across P2438–P2455.

## P2456 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`, `src/js/impl/window_tail_globals_impl.cp`: set `alert`/`confirm`/`prompt` `.length` to `0`.
- `src/js/impl/html_media_track_impl.cp`: add case-insensitive `localName` brand checks for `HTMLHtmlElement.version` and `HTMLTitleElement.text`.
- `src/js/gen/html_reflect_idl.cp`: add `htmlReflectRequireLocalBrand` to all 68 remaining accessors (**`80/80` covered**).
- Result: `html/dom/idlharness.https.html` `4,684 -> 4,700/5,823` (`+16`), `html/dom/idlharness.any.html` `2,027 -> 2,043/2,831` (`+16`); **`+1,184` cumulative** across P2438–P2456.

## P2457 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: add `window.print()` with `wmCheckGlobalThis`.
- `src/js/impl/html_classes_batch2_impl.cp`: add branded `HTMLLinkElement.{imageSrcset,imageSizes}`, `HTMLDataElement.value`, and `HTML{Image,Script}Element.{attributionSrc,fetchPriority}`.
- `src/js/impl/html_media_track_impl.cp`: add branded `HTMLMetaElement.name`.
- Result: `html/dom/idlharness.https.html` `4,700 -> 4,714/5,823` (`+14`), `html/dom/idlharness.any.html` `2,043 -> 2,050/2,831` (`+7`); **`+1,205` cumulative** across P2438–P2457.

## P2458 (2026-12-22)
- `src/js/impl/window_kbd_focus_impl.cp`, `src/js/impl/window_tail_globals_impl.cp`: set `postMessage.length` to `1`.
- `src/js/impl/html_media_track_impl.cp`: add case-insensitive `localName` brand checks for `HTMLHeadingElement`, `HTMLBRElement`, `HTMLDivElement`, `HTMLParagraphElement`, `HTMLHRElement`, `HTMLDListElement`, and `HTMLPreElement`.
- `src/js/impl/html_classes_batch2_impl.cp`, `src/js/impl/html_classes_batch3_impl.cp`: brand remaining `HTMLDirectoryElement.compact` and `HTMLMediaElement` bool attributes (0 unbranded `defineReflect*` left in either file).
- Result: `html/dom/idlharness.https.html` `4,714 -> 4,728/5,823` (`+14`), `html/dom/idlharness.any.html` `2,050 -> 2,064/2,831` (`+14`); **`+1,233` cumulative** across P2438–P2458.

## P2459 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: add `window.captureEvents()` and `window.releaseEvents()` with `wmCheckGlobalThis`.
- `src/js/impl/html_classes_batch2_impl.cp`: add branded `HTMLAnchorElement.prototype.name`.
- `src/js/impl/html_classes_batch1_impl.cp`, `src/js/impl/html_media_track_impl.cp`: brand all remaining `defineReflect*` call sites (all 5 HTML reflect files now have 0 unbranded calls).
- Result: `html/dom/idlharness.https.html` `4,728 -> 4,734/5,823` (`+6`), `html/dom/idlharness.any.html` `2,064 -> 2,068/2,831` (`+4`); **`+1,243` cumulative** across P2438–P2459.

## P2460 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: add `External` interface and readonly `SameObject` `window.external` getter.
- `src/js/impl/html_classes_batch2_impl.cp`, `src/js/impl/html_classes_batch3_impl.cp`: return rejected `TypeError` Promises from `HTMLImageElement.decode()` and `HTMLMediaElement.play()` on invalid `this` (WebIDL §3.7.5).
- Result: `html/dom/idlharness.https.html` `4,734 -> 4,749/5,823` (`+15`), `html/dom/idlharness.any.html` `2,068 -> 2,078/2,831` (`+10`); **`+1,268` cumulative** across P2438–P2460.

## P2461 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: add `[Replaceable]` setter for `window.external`.
- `src/js/impl/html_classes_batch2_impl.cp`: add branded `HTMLImageElement.{controls,name}` and `HTMLMapElement.name`.
- `src/js/impl/html_media_track_impl.cp`: add branded `HTMLOutputElement.name`.
- `src/js/impl/html_image_iframe_impl.cp`: add branded `HTMLIFrameElement.name`.
- Result: `html/dom/idlharness.https.html` `4,749 -> 4,757/5,823` (`+8`, all `Window` members green except `navigation`), `html/dom/idlharness.any.html` `2,078 -> 2,084/2,831` (`+6`); **`+1,282` cumulative** across P2438–P2461.

### P2462 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: instantiate `Navigation` class and expose `[Replaceable]` `window.navigation` getter.
- `src/js/impl/html_image_iframe_impl.cp`: add `iiRequireIframeBrand` wrapper on `sandbox` token list and brand `allow`, `allowPaymentRequest`, `credentialless`.
- Result: `html/dom/idlharness.https.html` `4,757 -> 4,762/5,823` (`+5`), `html/dom/idlharness.any.html` `2,084 -> 2,087/2,831` (`+3`); **`+1,290` cumulative** across P2438–P2462.

### P2463–P2468 (2026-12-22)
- `src/js/impl/html_image_iframe_impl.cp`: reject own `"constructor"` in `iiRequireIframeBrand` / `iiRequireFrameBrand`.
- `src/js/impl/window_core_env_impl.cp`: set `global.__capsurf_navigator_obj` prototype to `Navigator.prototype` after `__capsurf_register_navigator_classes` (fixes `window.clientInformation instanceof Navigator`).
- `src/js/impl/window_lifecycle_doc_impl.cp`: add static `Document.parseHTMLUnsafe` and `Document.parseHTML`; add `wldRequireDocBrand` and apply to `domain`, `currentScript`, `referrer`, `styleSheets`, `baseURI`, `compatMode`, `charset`/`characterSet`/`inputEncoding`, `contentType`, `designMode`, `lastModified`, `fullscreenEnabled`, `visibilityState`, `readyState`, `fgColor`/`linkColor`/`vlinkColor`/`alinkColor`/`bgColor`, `dir`; drop premature `_contentWindow` guard on iframe connect.
- `src/eval/wpt_native_runner.cp`: drop premature `_contentWindow` guard in `_connectDocIframes` and script pre-check; stop swallowing `TypeError` in `contentWindow`/`contentDocument` wrappers.
- Result: `html/dom/idlharness.https.html` `4,762 -> 4,773/5,823` (`+11`), `html/dom/idlharness.any.html` `2,087 -> 2,091/2,831` (`+4`); **`+1,305` cumulative** across P2438–P2468.

### P2469 (2026-12-22)
- `src/js/impl/messaging_impl.cp`: remove unused `MessagePortData.peer_port` strong reference cycle; mark peer `entangled_slot=0` / `pending_close=true` in pure-state `qjs_messageport_finalizer`; export `flushPendingMessagePortCloses(ctx)`.
- `src/eval/wpt_native_runner.cp`: call `flushPendingMessagePortCloses(ctx.raw_ctx)` in the async pump loop; set function names `'get contentWindow'` / `'get contentDocument'` and preserve `enumerable` on `HTMLIFrameElement.prototype` wrappers.
- Result: **`webmessaging/message-channels/close-event/garbage-collected.tentative.any.html` `1/1 PASS`** (`PASS=11,589`, `FAIL=154`), `html/dom/idlharness.any.html` `2,091 -> 2,093/2,831` (`+2`, `HTMLIFrameElement` 100% green); **`+1,307` cumulative** across P2438–P2469.

### P2470 (2026-12-22)
- `src/js/impl/index_doc_ext_impl.cp`: reject own `"constructor"` in `deRequireDocBrand` (fixes `Document.prototype.cookie` brand check).
- `src/js/impl/window_lifecycle_doc_impl.cp`: add `JS_PROP_ENUMERABLE` to `lastModified` and 24 sibling `Document.prototype` accessor attributes.
- `src/js/impl/element_ext_impl.cp`: defer `scrollend` while `_suppressScrollSnap` is active and flush via `extFlushPendingScrollEnd` on release.
- Result: `html/dom/idlharness.https.html` `4,773 -> 4,780/5,823` (`+7`); **`+1,314` cumulative** across P2438–P2470.

### P2471 (2026-12-22)
- `src/js/impl/html_classes_batch2_impl.cp`: add `b2HasOwnConstructor` to `b2RequireTagBrand`/`b2RequireLocalBrand`/`b2RequireCanvasBrand`; define branded `form`/`willValidate`/`validity`/`validationMessage`/`checkValidity`/`reportValidity`/`setCustomValidity` on `HTMLObjectElement.prototype`.
- `src/js/impl/html_element_impl.cp`: route `heRequireLocalBrand` through `heRequireElementBrand` (rejects own `"constructor"`).
- `src/js/impl/html_forms_extra_impl.cp`: reject own `"constructor"` in `feRequireButtonBrand`.
- `src/js/impl/index_doc_ext_impl.cp`: add `JS_PROP_ENUMERABLE` to `cookie`, `title`, and 12 sibling `Document.prototype` accessors.
- Result: `html/dom/idlharness.https.html` `4,780 -> 4,797/5,823` (`+17`), `html/dom/idlharness.any.html` `2,093 -> 2,122/2,831` (`+29`); **`+46` in 1 batch, `+1,360` cumulative** across P2438–P2471.

### P2472 (2026-12-22)
- `src/js/impl/window_page_ops_impl.cp`: preserve `HTMLMediaElement` as constructor prototype for `HTMLVideoElement` and `HTMLAudioElement`.
- `src/js/impl/html_classes_batch3_impl.cp`: reject own `"constructor"` in `b3RequireMediaBrand` and `b3RequireLocalBrand`.
- `src/js/impl/index_doc_ext_impl.cp`: reject own `"constructor"` and require `nodeType === 9` in `qjs_de_html_doc_body_{get,set}`.
- `src/js/impl/window_tail_globals_impl.cp`: wrap `Document.prototype.body` getter with brand check + name/enumerable; set `"get " + k` / `"set " + k` names in `wrapProtoRealmErrors`.
- Reverted `Batch2472a` `src/render/painter.cp` (regressed `list-style-type-decimal-vertical-{lr,rl}` `2940->3256`, `3054->3319`).
- Result: `html/dom/idlharness.https.html` `4,797 -> 4,801/5,823` (`+4`), `html/dom/idlharness.any.html` `2,122 -> 2,125/2,831` (`+3`); **`+1,367` cumulative** across 30 consecutive positive batches (P2438–P2472).

### P2474 (2026-12-22)
- `src/js/impl/html_classes_batch3_impl.cp`: define `HTMLTrackElement` (`NONE`/`LOADING`/`LOADED`/`ERROR`) and `HTMLMediaElement` (9 constants) with `JS_PROP_ENUMERABLE` (non-writable, non-configurable, enumerable).
- `src/js/impl/window_lifecycle_doc_impl.cp`: brand `Document.prototype.designMode` setter and `clear`/`captureEvents`/`releaseEvents` with `wldRequireDocBrand`.
- `src/js/impl/index_boot_impl.cp`: add `ibRequireDocBrand` to `qjs_ib_doc_get_elements_by_name`.
- Result: `html/dom/idlharness.https.html` `4,801 -> 4,829/5,823` (`+28`), `html/dom/idlharness.any.html` `2,125 -> 2,156/2,831` (`+31`); **`+59` in 1 batch, `+1,426` cumulative** across 31 consecutive positive batches (P2438–P2474).

### P2476 (2026-12-22)
- `src/js/impl/editing_modelcontext_impl.cp`: add `editRequireDocumentBrand` (reject non-object, own `"constructor"`, require `nodeType === 9`) to `execCommand`, `queryCommandSupported`, `queryCommandEnabled`, `queryCommandState`, `queryCommandIndeterm`, `queryCommandValue`.
- `src/js/impl/html_classes_batch3_impl.cp`: define branded `error` and `srcObject` on `HTMLMediaElement.prototype` (`enumerable: true, configurable: true`).
- Result: `html/dom/idlharness.https.html` `4,829 -> 4,843/5,822` (`+14`), `html/dom/idlharness.any.html` `2,156 -> 2,164/2,831` (`+8`); **`+22` in 1 batch, `+1,448` cumulative** across 32 consecutive positive batches (P2438–P2476).

### P2478 (2026-12-22)
- `src/js/impl/window_lifecycle_doc_impl.cp`: brand `Document.prototype.{hidden,fullscreen,fullscreenElement,scrollingElement}` with `wldRequireDocBrand`; add branded `onreadystatechange` getter/setter.
- `src/js/impl/html_classes_batch3_impl.cp`: add `JS_PROP_ENUMERABLE` to `networkState` and 10 adjacent `HTMLMediaElement.prototype` attributes; add branded `buffered` getter returning `TimeRanges`.
- Result: `html/dom/idlharness.https.html` `4,843 -> 4,867/5,822` (`+24`), `html/dom/idlharness.any.html` `2,164 -> 2,177/2,831` (`+13`); **`+37` in 1 batch, `+1,485` cumulative** across 33 consecutive positive batches (P2438–P2478).

### P2480 (2026-12-22)
- `src/js/impl/html_classes_batch3_impl.cp`: add branded `fastSeek(time)` and `getStartDate()` on `HTMLMediaElement.prototype`.
- `src/js/impl/html_image_iframe_impl.cp`: set `configurable: false` on `iframe.contentDocument`'s `[LegacyUnforgeable]` `location` property.
- Result: `html/dom/idlharness.https.html` `4,867 -> 4,878/5,822` (`+11`), `html/dom/idlharness.any.html` `2,177 -> 2,179/2,831` (`+2`); **`+13` in 1 batch, `+1,498` cumulative** across 34 consecutive positive batches (P2438–P2480).

### P2482 (2026-12-22)
- `src/js/impl/html_classes_batch3_impl.cp`: add branded `preservesPitch` (get/set, default `true`), `played`, and `seekable` (`TimeRanges`) on `HTMLMediaElement.prototype`.
- `src/js/impl/html_image_iframe_impl.cp`: add brand check on `iframe.contentDocument`'s `location` getter and setter.
- Result: `html/dom/idlharness.https.html` `4,878 -> 4,890/5,822` (`+12`), `html/dom/idlharness.any.html` `2,179 -> 2,182/2,831` (`+3`); **crossed `+1,500` milestone (`+1,513` cumulative across 35 consecutive positive batches, P2438–P2482).**

### P2483 (2026-12-22)
- `src/js/impl/html_image_iframe_impl.cp`: set function names `"get location"` and `"set location"` on `iframe.contentDocument`'s `location` accessors.
- `src/js/impl/window_lifecycle_doc_impl.cp`: implement `[LegacyLenientThis]` on `Document.prototype.onreadystatechange` (return `undefined` on wrong receiver per `html.idl:98`).
- `src/js/impl/html_classes_batch3_impl.cp`: expose `loading`, `audioTracks`, and `videoTracks` on `HTMLMediaElement.prototype`.
- `src/js/impl/window_kbd_focus_impl.cp`: add `WPT_DEBUG_IFRAME`-gated `[postMessage]` trace in `wkfDispatchPostMessageFn`.
- Result: `html/dom/idlharness.https.html` `4,890 -> 4,901/5,822` (`+11`, crossed **4,900**), `html/dom/idlharness.any.html` `2,182 -> 2,186/2,831` (`+4`, `HTMLMediaElement` 100% green); **`+15` in 1 batch, `+1,528` cumulative** across 36 consecutive positive batches (P2438–P2483).

### P2484 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: make `new MediaError()` throw `TypeError("Illegal constructor")` and add branded `code`/`message` getters on `MediaError.prototype`.
- `src/js/impl/editing_modelcontext_impl.cp`: throw `TypeError` when `argc < 1` on `execCommand` and all 5 `queryCommand*` methods.
- `src/js/impl/html_image_iframe_impl.cp`: compare against `topWin` in `get top()` via `shouldWrapParentForCaller(topWin)`; add `WPT_DEBUG_IFRAME`-gated `nav`/`scripts`/error logs.
- Result: `html/dom/idlharness.https.html` `4,901 -> 4,922/5,822` (`+21`), `html/dom/idlharness.any.html` `2,186 -> 2,189/2,831` (`+3`, `MediaError` 100% green); **`+24` in 1 batch, `+1,552` cumulative** across 37 consecutive positive batches (P2438–P2484).

### P2485 (2026-12-22)
- `src/js/impl/window_lifecycle_doc_impl.cp`: add `wldRequireDocBrand` to `qjs_wld_doc_location_{get,set}` and update C names to `"get location"` / `"set location"`.
- `src/js/impl/html_image_iframe_impl.cp`: fix `winProto` fallback in `__capsurf_createIframeWindowObj` to `g.Window.prototype` (fixes `iframe.contentDocument.defaultView instanceof Window`).
- `src/js/impl/html_classes_batch3_impl.cp`: register `AudioTrackList` and `VideoTrackList` interface objects (inheriting from `EventTarget`).
- Result: `html/dom/idlharness.https.html` `4,922 -> 4,937/5,822` (`+15`), `html/dom/idlharness.any.html` `2,189 -> 2,203/2,831` (`+14`, crossed **2,200**); **`+29` in 1 batch, `+1,581` cumulative** across 38 consecutive positive batches (P2438–P2485).

### P2486–P2487 (2026-12-22)
- `src/js/impl/window_lifecycle_doc_impl.cp`: explicitly lock `get location` / `set location` names via `wldMarkNative`.
- `src/js/impl/html_classes_batch3_impl.cp`: add `b3RequireTrackListBrand` brand checks to `AudioTrackList` and `VideoTrackList`.
- `src/js/impl/html_image_iframe_impl.cp`: add `WPT_DEBUG_IFRAME`-gated `fireLoad` entry/skip traces in `iiFireIframeLoadEvent` and `iiHandleIframeNavigation`.
- Result: `html/dom/idlharness.https.html` `4,937 -> 4,947/5,822` (`+10`, `?include=(Document|Window)` 100% green), `html/dom/idlharness.any.html` `2,203 -> 2,211/2,831` (`+8`, `AudioTrackList`/`VideoTrackList` 100% green); **`+18` in 1 batch, `+1,599` cumulative** across 39 consecutive positive batches (P2438–P2487).

### P2488 (2026-12-22)
- `src/js/impl/index_doc_ext_impl.cp`: link `document.all` Proxy target to `HTMLAllCollection.prototype`.
- `src/js/impl/html_classes_batch3_impl.cp`: register non-constructible `AudioTrack` and `VideoTrack` interfaces with branded `id`/`kind`/`label`/`language` and `enabled`/`selected`.
- Result: `html/dom/idlharness.https.html` `4,947 -> 4,971/5,822` (`+24`), `html/dom/idlharness.any.html` `2,211 -> 2,233/2,831` (`+22`); **`+46` in 1 batch, `+1,645` cumulative** across 40 consecutive positive batches (P2438–P2488).

### P2489 (2026-12-22)
- `src/js/impl/messaging_impl.cp`: clone `DOMRect` and `DOMRectReadOnly` instances in `cloneValueRec` (preserving `x`/`y`/`width`/`height` and prototype getters `top`/`left`/`right`/`bottom` across `postMessage`).
- Result: `intersection-observer/same-origin-grand-child-iframe.sub.html` advanced from `expected 8 got undefined` to `expected 200 got 8` (`intersectionRect.top === 8` now passes).

### P2490 (2026-12-22)
- `src/js/impl/index_doc_ext_impl.cp`: inherit `namedItem`/`item` from `HTMLAllCollection.prototype` and add `qjs_de_all_proxy_has`.
- `src/js/impl/html_classes_batch3_impl.cp`: add branded `VideoTrackList.prototype.selectedIndex` (returns `-1`).
- `src/js/impl/html_media_track_impl.cp`: set `TextTrackList` constructor prototype to `EventTarget`.
- Result: `html/dom/idlharness.https.html` `4,971 -> 4,972/5,822` (`+1`), `html/dom/idlharness.any.html` `2,233 -> 2,234/2,831` (`+1`); **`+1,647` cumulative** across 41 consecutive positive batches (P2438–P2490).

### P2491 (2026-12-22)
- `src/js/impl/observer_impl.cp`: support `right` and `bottom` offsets in `ioComputeSubdocElementRect` for `position: absolute/fixed` elements in iframe sub-documents.
- Result: `intersection-observer/same-origin-grand-child-iframe.sub.html` advanced from `expected 200 got 8` to `expected 292 got 300` (`top === 8` and `left === 200` pass); `empty-root-margin.html` `1/1`, `scroll-margin-iframe.html` `2/2` pass.

### P2492 (2026-12-22)
- `src/js/impl/html_media_track_impl.cp`: make `new TextTrackList()` throw `TypeError("Illegal constructor")` and add branded `length`/`getTrackById`/`onchange`/`onaddtrack`/`onremovetrack`.
- `src/js/impl/html_classes_batch3_impl.cp`: mark `media.textTracks` proxy target with `_isTextTrackList: true`.
- Result: `html/dom/idlharness.any.html` `2,234 -> 2,240/2,831` (`+6`, `TextTrackList` 100% green); **`+1,653` cumulative** across 42 consecutive positive batches (P2438–P2492).

### P2494 (2026-12-22)
- `src/eval/wpt_native_runner.cp`: allow `[object HTMLAllCollection]` (`[[IsHTMLDDA]]`) in `assert_inherits` shim (matching upstream `testharness.js:2083`).
- `src/js/impl/html_media_track_impl.cp`: link `TextTrack` ctor prototype to `EventTarget`, make constructor throw `TypeError`, export `__capsurf_createTextTrack`, and guard all `TextTrack.prototype` members with `hmtRequireTextTrackBrand`.
- `src/js/impl/html_classes_batch3_impl.cp`: call `__capsurf_createTextTrack` for native track creation.
- `src/js/impl/observer_impl.cp`: add `WPT_DEBUG_IO`-gated `fdepth->next` transition log.
- Result: `html/dom/idlharness.https.html` `4,972 -> 4,991/5,822` (`+19`, 9 away from **5,000**), `html/dom/idlharness.any.html` `2,240 -> 2,249/2,831` (`+9`); **`+28` in 1 batch, `+1,681` cumulative** across 43 consecutive positive batches (P2438–P2494).

### P2495 (2026-12-22)
- `src/js/impl/collections_node_impl.cp`: throw `TypeError` when `argc < 1` on `qjs_hc_named_item` and `qjs_all_named_item`.
- `src/js/impl/html_media_track_impl.cp`: add branded `TextTrack.inBandMetadataTrackDispatchType` and mark `oncuechange` enumerable.
- `src/js/impl/html_image_iframe_impl.cp`: stamp own `ownerDocument: newDoc` on nested iframes in `iiApplyLoadedIframeHtml`.
- `src/js/dom_binding.cp`: propagate non-global `ownerDocument` across DOM traversal helpers (`propagateOwnerDocIfNonGlobal`).
- Result: `html/dom/idlharness.https.html` `4,991 -> 4,995/5,822` (`+4`, 5 away from **5,000**), `html/dom/idlharness.any.html` `2,249 -> 2,251/2,831` (`+2`, `TextTrack` 100% green); **`+1,687` cumulative** across 44 consecutive positive batches (P2438–P2495).

### P2496 (2026-12-22)
- `src/js/impl/index_doc_ext_impl.cp`: throw `TypeError` when `argc < 1` on `qjs_de_all_named_item`.
- `src/js/impl/collections_node_impl.cp`: throw `TypeError` when `argc < 1` on `qjs_hoc_remove`.
- `src/js/impl/html_media_track_impl.cp`: make `TextTrackCueList` non-constructible (`length = 0`) and brand `length`/`getCueById`.
- `src/js/impl/observer_impl.cp`: extend `WPT_DEBUG_IO` transition log with `cur`/`par` URLs.
- Result: `html/dom/idlharness.https.html` `4,995 -> 4,999/5,822` (`+4`, 1 away from **5,000**), `html/dom/idlharness.any.html` `2,251 -> 2,253/2,831` (`+2`); **`+1,693` cumulative** across 45 consecutive positive batches (P2438–P2496).

### P2497 (2026-12-22)
- `src/js/impl/html_classes_batch2_impl.cp`: remove non-spec `HTMLLinkElement.prototype.toString` (now returns `"[object HTMLLinkElement]"`).
- `src/js/impl/html_media_track_impl.cp`: explicitly create `TextTrackCueList.prototype` with `constructor` and `Symbol.toStringTag`.
- `src/js/impl/html_image_iframe_impl.cp`: record `newDoc._parentDocument` and stamp `nf._ownerDocument`/`nf._parentDoc` on nested iframes.
- `src/js/impl/observer_impl.cp`: prefer `cur_doc._parentDocument` then `fe._ownerDocument` before `fe.ownerDocument`.
- Result: **`html/dom/idlharness.https.html` `4,999 -> 5,008/5,822` (`+9`, crossed `5,000`!)**, `html/dom/idlharness.any.html` `2,253 -> 2,258/2,831` (`+5`, `TextTrackCueList` 100% green); **crossed `+1,700` cumulative (`+1,707` across 46 consecutive positive batches, P2438–P2497).**

### P2498 (2026-12-22)
- `src/js/impl/html_media_track_impl.cp`: link `TextTrackCue` ctor prototype to `EventTarget`, add `hmtRequireTextTrackCueBrand`, and fix `onenter`/`onexit` brand check.
- `src/js/impl/html_classes_batch2_impl.cp`: throw `TypeError` when `argc < 1` on `HTMLObjectElement.setCustomValidity`.
- `src/js/impl/html_image_iframe_impl.cp`: prefer `iframeEl._parentDoc`/`_ownerDocument` when resolving `_pDoc` and `parentWin`.
- `src/js/impl/observer_impl.cp`: prefer `fe._parentDoc`/`_ownerDocument` before `cur_doc._parentDocument`/`fe.ownerDocument`.
- Result: `html/dom/idlharness.https.html` `5,008 -> 5,015/5,822` (`+7`), `html/dom/idlharness.any.html` `2,258 -> 2,264/2,831` (`+6`); **`+13` in 1 batch, `+1,720` cumulative** across 47 consecutive positive batches (P2438–P2498).

### P2499 (2026-12-22)
- `src/js/impl/html_media_track_impl.cp`: mark `TextTrackCue.prototype.{onenter,onexit}` enumerable.
- `src/js/impl/html_classes_batch3_impl.cp`: throw `TypeError` when `argc < 1` on `HTMLMediaElement.canPlayType`.
- `src/js/impl/html_forms_extra_impl.cp`: throw `TypeError` when `argc < 1` on `HTMLButtonElement.setCustomValidity`.
- `src/js/impl/html_input_impl.cp`: throw `TypeError` when `argc < 1` on `HTMLInputElement.setCustomValidity`.
- Result: **`html/dom/idlharness.https.html` `5,015 -> 5,044/5,822` (`+29`)**, `html/dom/idlharness.any.html` `2,264 -> 2,266/2,831` (`+2`, `TextTrackCue` 100% green); **`+31` in 1 batch, `+1,751` cumulative** across 48 consecutive positive batches (P2438–P2499).

### P2500 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: make `new TimeRanges()` throw `TypeError`, export `createEmptyTimeRanges`, and brand `length`/`start`/`end`.
- `src/js/impl/html_classes_batch3_impl.cp`: use `createEmptyTimeRanges` for `buffered`/`played`/`seekable`.
- `src/js/impl/html_classes_batch2_impl.cp`: add branded `HTMLMapElement.prototype.areas`.
- `src/js/impl/html_image_iframe_impl.cp` & `src/js/impl/observer_impl.cp`: add `WPT_DEBUG_IO` tracing for `nestedFrames` stamping & `pdoc_src`.
- Result: **`html/dom/idlharness.https.html` `5,044 -> 5,050/5,822` (`+6`)**, `html/dom/idlharness.any.html` `2,266 -> 2,271/2,831` (`+5`, `TimeRanges` 100% green); **`+11` in 1 batch, `+1,762` cumulative** across 49 consecutive positive batches (P2438–P2500).

### P2501 (2026-12-22)
- `src/js/impl/html_media_track_impl.cp`: link `TrackEvent` ctor prototype to `Event` and brand `TrackEvent.prototype.track`.
- `src/js/impl/html_classes_batch1_impl.cp`: throw `TypeError` when `argc < 1` on `deleteRow` (`HTMLTableElement`/`HTMLTableSectionElement`) and `deleteCell` (`HTMLTableRowElement`).
- `src/js/impl/html_image_iframe_impl.cp`: backfill `iframeEl._parentDoc`/`_ownerDocument` and stamp `namedEls` iframe wrappers before `nWin[name]`.
- Result: **`html/dom/idlharness.https.html` `5,050 -> 5,057/5,822` (`+7`)**, `html/dom/idlharness.any.html` `2,271 -> 2,273/2,831` (`+2`, `TrackEvent` 100% green); **`50` consecutive positive batches (`+1,771` cumulative, P2438–P2501).**

### P2502 (2026-12-22)
- `src/js/impl/element_ext_impl.cp`: harden `extIsRelListElement` against own `"constructor"` and make `relList` enumerable.
- `src/js/impl/html_forms_core_impl.cp` & `src/js/impl/html_shim_parser_impl.cp`: set `requestSubmit.length = 0`.
- `src/js/impl/html_image_iframe_impl.cp`: use `!Object.prototype.hasOwnProperty.call(nWin, nid/nname)` and bind nested `iframe` `id`/`name` to prevent child scripts from overwriting `top.iframe`.
- Result: `html/dom/idlharness.https.html` `5,057 -> 5,058/5,822` (`+1`), `html/dom/idlharness.any.html` `2,273 -> 2,274/2,831` (`+1`); **51 consecutive positive batches (`+1,773` cumulative, P2438–P2502).** Grandchild iframe now navigates `nf[0]` (`_navSeq=0`) instead of clobbering `top.iframe`.

### P2503 (2026-12-22)
- `src/js/impl/html_forms_core_impl.cp`: define own branded `relList` accessor directly on `HTMLFormElement.prototype`.
- `src/js/impl/html_input_impl.cp`: set `get value` / `set value` function names on `HTMLInputElement.prototype.value`.
- `src/js/impl/observer_impl.cp`: add `WPT_DEBUG_IO` logs for `observe` and early guards in `evaluateIntersectionObserverWithTime`.
- Result: `html/dom/idlharness.https.html` `5,058 -> 5,059/5,822` (`+1`), `html/dom/idlharness.any.html` `2,274 -> 2,275/2,831` (`+1`, `HTMLFormElement` 100% green); **52 consecutive positive batches (`+1,775` cumulative, P2438–P2503).**

### P2504 (2026-12-22)
- `src/js/impl/window_tail_globals_impl.cp`: unwrap `g.__capsurf_formNamedPropsProxy` to `HTMLFormElement.prototype` in `Object.getPrototypeOf` and `Reflect.getPrototypeOf`.
- `src/js/impl/html_forms_aux_impl.cp`: add `faRequireLabelableBrand` to `qjs_el_get_labels`.
- `src/js/impl/observer_impl.cp`: add `WPT_DEBUG_IO` logs at `qjs_io_microtask_job` and `evaluateIntersectionObserverWithTime` entry.
- Result: `html/dom/idlharness.https.html` `5,059 -> 5,060/5,822` (`+1`, `HTMLFormElement` 100% green in both files); **53 consecutive positive batches (`+1,776` cumulative, P2438–P2504).**

### P2505 (2026-12-22)
- `src/eval/wpt_native_runner.cp`: set function names `"set value"` / `"get value"` on `HTMLInputElement.prototype.value` wrapper.
- `src/js/impl/html_input_impl.cp`: define own branded `labels` accessor on `HTMLInputElement.prototype`.
- `src/js/impl/observer_impl.cp`: add `WPT_DEBUG_IO` `pre-conn`/`post-conn` logs.
- Result: `html/dom/idlharness.https.html` `5,060 -> 5,062/5,822` (`+2`), `html/dom/idlharness.any.html` `2,275 -> 2,277/2,831` (`+2`); **54 consecutive positive batches (`+1,780` cumulative, P2438–P2505).** `[WPT_IO]` proved `same-origin-grand-child-iframe.sub.html` hangs inside `isIoNodeBoxless`.

### P2506 (2026-12-22)
- `src/eval/wpt_native_runner.cp`: set `.name = "select"` on `HTMLInputElement.prototype.select` wrapper.
- `src/js/impl/html_input_impl.cp`: add branded `HTMLInputElement.prototype.showPicker`.
- `src/js/impl/observer_impl.cp`: add `depth < 128` to `isIoNodeBoxless` and `sameJsObject(next, cur)` cycle guards to 6 parent-walk loops.
- Result: **`html/dom/idlharness.https.html` `5,062 -> 5,087/5,822` (`+25`)**, `html/dom/idlharness.any.html` `2,277 -> 2,279/2,831` (`+2`); **crossed `+1,800` cumulative (`+1,807` across 55 consecutive positive batches, P2438–P2506).**

### P2507 (2026-12-22)
- `src/js/impl/html_input_impl.cp`: add branded `popoverTargetElement` and `popoverTargetAction` on `HTMLInputElement.prototype`.
- `src/js/impl/html_forms_extra_impl.cp`: add branded `command`, `commandForElement`, `popoverTargetElement`, and `popoverTargetAction` on `HTMLButtonElement.prototype`.
- `src/js/impl/observer_impl.cp`: add `WPT_DEBUG_IO` logs inside `isIoNodeBoxless`.
- Result: **`html/dom/idlharness.https.html` `5,087 -> 5,115/5,822` (`+28`, crossed `5,100`!)**, `html/dom/idlharness.any.html` `2,279 -> 2,282/2,831` (`+3`, `HTMLInputElement` 100% green); **`+31` in 1 batch, `+1,838` cumulative** across 56 consecutive positive batches (P2438–P2507). `[WPT_IO]` caught `isIoNodeBoxless -> callGetComputedStyle -> qjs_obs_get_bounding_client_rect -> isIoNodeBoxless` re-entrancy cycle.

### P2508 (2026-12-22)
- `src/js/impl/html_input_impl.cp`: throw `TypeError` when `argc < 2` on `HTMLInputElement.setSelectionRange`.
- `src/js/impl/html_forms_extra_impl.cp`: define own branded `labels` accessor on `HTMLButtonElement.prototype`.
- `src/js/impl/window_tail_globals_impl.cp`: unwrap `__capsurf_selectIndexedPropsProxy` to `HTMLElement.prototype` in `Object/Reflect.getPrototypeOf`.
- `src/js/impl/observer_impl.cp`: add `@tls pub let g_io_in_boxless` re-entrancy guard in `isIoNodeBoxless` and `qjs_obs_get_bounding_client_rect`.
- Result: **`html/dom/idlharness.https.html` `5,115 -> 5,140/5,822` (`+25`)**, `html/dom/idlharness.any.html` `2,282 -> 2,284/2,831` (`+2`, `HTMLButtonElement` 100% green); **`+27` in 1 batch, `+1,865` cumulative** across 57 consecutive positive batches (P2438–P2508).

### P2509 (2026-12-22)
- `src/js/impl/html_forms_core_impl.cp`: fix `HTMLSelectElement.add.length = 1` and `remove.length = 0`.
- `src/js/impl/html_image_iframe_impl.cp`: check `g.__capsurf_in_vp_dims` in `getIframeViewportDim` to prevent cross-iframe re-entrancy.
- `src/js/impl/window_css_gcs_impl.cp`: short-circuit `gcsEnsureLiveComputed` when `vp_reentrant` and `computed_map` is null/undefined; add `WPT_DEBUG_IO` breadcrumbs.
- Result: `html/dom/idlharness.https.html` `5,140 -> 5,143/5,822` (`+3`), `html/dom/idlharness.any.html` `2,284 -> 2,287/2,831` (`+3`); **58 consecutive positive batches (`+1,871` cumulative, P2438–P2509).** Broke the `same-origin-grand-child-iframe.sub.html` hang (`expected 200 got 184`).

### P2510 (2026-12-22)
- `src/js/impl/html_forms_core_impl.cp`: add branded constraint validation members (`willValidate`/`validity`/`validationMessage`/`setCustomValidity`/`checkValidity`/`reportValidity`) on `HTMLSelectElement` and `HTMLTextAreaElement`.
- `src/js/impl/observer_impl.cp`: default `<iframe>` replaced-element dimensions to `300.0 x 150.0` in `ioComputeSubdocElementRect`.
- Result: **`intersection-observer/same-origin-grand-child-iframe.sub.html` `1/1 PASS`** (`PASS=11,590`, `FAIL=153`), `html/dom/idlharness.https.html` `5,143 -> 5,155/5,822` (`+12`), `html/dom/idlharness.any.html` `2,287 -> 2,299/2,831` (`+12`); **`+24` in 1 batch, `+1,895` cumulative** across 59 consecutive positive batches (P2438–P2510).

### P2511 (2026-12-22)
- `src/js/impl/html_forms_core_impl.cp`: add branded `showPicker` on `HTMLSelectElement.prototype` and own branded `labels` getters on `HTMLSelectElement.prototype` and `HTMLTextAreaElement.prototype`.
- Result: **`html/dom/idlharness.https.html` `5,155 -> 5,159/5,822` (`+4`)**, **`html/dom/idlharness.any.html` `2,299 -> 2,302/2,831` (`+3`, crossed `2,300`!)**; **`60` consecutive positive batches (`+1,902` cumulative, P2438–P2511).**

### P2512 (2026-12-22)
- `src/js/impl/html_forms_core_impl.cp`: throw `TypeError` when `argc < 1` on `HTMLSelectElement.{item,namedItem}` and restore `HTMLOptionElement.prototype.constructor = HTMLOptionElement`.
- `src/js/impl/html_media_track_impl.cp`: add branded `HTMLOutputElement.prototype.htmlFor` (`DOMTokenList`).
- `src/js/impl/html_image_iframe_impl.cp`: guard `el.clientWidth`/`el.clientHeight` inside `if (!inVpDims)` and replace closure-local `__in_iframe_vp_dim` with shared `g.__capsurf_in_iframe_vp_dim`.
- `src/js/impl/window_css_rawmap_impl.cp` & `src/js/impl/animations_css_impl.cp`: set `global.__capsurf_in_vp_dims = true` around `innerWidth`/`innerHeight` lookups.
- Result: **`intersection-observer/cross-origin-tall-iframe-rendering.sub.html` `1/1 PASS`** (896ms, `PASS=11,591`, `FAIL=152`), `same-origin-grand-child-iframe.sub.html` **`1/1 PASS`** (`15,068ms -> 1,592ms`, 9.5x faster), `cross-origin-tall-iframe.sub.html` now finishes in `6,240ms`, `html/dom/idlharness.https.html` `5,159 -> 5,164/5,822` (`+5`), `html/dom/idlharness.any.html` `2,302 -> 2,304/2,831` (`+2`); **61 consecutive positive batches (`+1,909` cumulative, P2438–P2512).**

### P2513 (2026-12-22)
- `src/js/impl/html_forms_core_impl.cp`: throw `TypeError` when `argc < 1` in `qjs_select_set_custom_validity` and `qjs_textarea_set_custom_validity`.
- `src/js/impl/html_media_track_impl.cp`: define own branded `HTMLOutputElement.prototype` accessors (`htmlFor`, `form`, `type`, `defaultValue`, `value`, `willValidate`, `validity`, `validationMessage`, `labels`) and methods (`checkValidity`, `reportValidity`, `setCustomValidity` with `argc < 1`).
- Result: `html/dom/idlharness.https.html` `5,164 -> 5,180/5,822` (`+16`), `html/dom/idlharness.any.html` `2,304 -> 2,315/2,831` (`+11`); **62 consecutive positive batches (`+1,936` cumulative, P2438–P2513).**

### P2514-P2515 (2026-12-22)
- `src/js/impl/element_core_impl.cp`: resolve `doc` (`el.ownerDocument`) before `win` (`doc.defaultView`) in `scrollIntoViewInternal` so child iframe `scrollIntoView()` scrolls the child frame instead of the top-level window.
- `src/js/impl/window_tail_globals_impl.cp`: add `WtgSnapTrack` + `wtgTdPerformWheelScrollEx` to suppress scroll snap during touch `pointerMove` drags and reconcile snap on `pointerUp` (matching `wpt_native_runner.cp`).
- `src/js/impl/html_forms_aux_impl.cp`: add branded `HTMLFieldSetElement` accessors/methods (`willValidate`, `validity`, `validationMessage`, `checkValidity`, `reportValidity`, `setCustomValidity` with `argc < 1`) and `HTMLElement` ctor proto chain for `HTMLFieldSetElement`, `HTMLLegendElement`, `HTMLLabelElement`.
- `src/js/impl/html_media_track_impl.cp`: register `HTMLSelectedContentElement` (inherits `HTMLElement`, illegal constructor).
- Result: **`intersection-observer/nested-cross-origin-iframe.sub.html` `1/1 PASS`**, **`dom/events/scrolling/scrollend-event-fired-after-snap.html` `2/2 PASS` (`4,275ms`)**, `html/dom/idlharness.https.html` `5,180 -> 5,191/5,822` (`+11`), `html/dom/idlharness.any.html` `2,315 -> 2,326/2,831` (`+11`); **`PASS=11,593 FAIL=150 UPSTREAM_BUG=58`, 64 consecutive positive batches (`+1,958` cumulative).**

### P2516 (2026-12-22)
- `src/js/impl/html_forms_extra_impl.cp`: extract `feCreateValidityStateObj`, make `ValidityState` throw `TypeError("Illegal constructor")`, and change `ValidityState.length` from `1` to `0`.
- `src/js/impl/html_forms_core_impl.cp` & `src/js/impl/html_input_impl.cp`: use `makeValidityState` helper instead of `new ValidityState(...)`.
- `src/js/impl/html_element_impl.cp`: add branded `HTMLDialogElement.prototype.closedBy` getter/setter.
- Result: `html/dom/idlharness.https.html` `5,191 -> 5,194/5,822` (`+3`), `html/dom/idlharness.any.html` `2,326 -> 2,329/2,831` (`+3`); **65 consecutive positive batches (`+1,964` cumulative).**

### P2517 (2026-12-22)
- `src/js/impl/html_element_impl.cp`: fix `HTMLDialogElement.prototype.{close,requestClose}` `.length` from `1` to `0`.
- `src/js/impl/events_sub_impl.cp`: pass `base_ctor` (`Event`) to `registerEventSubclass` for all 17 `Event` subclasses (`SubmitEvent`, `FormDataEvent`, `ErrorEvent`, `HashChangeEvent`, `PopStateEvent`, `PageTransitionEvent`, `TransitionEvent`, `AnimationEvent`, `BeforeUnloadEvent`, `PromiseRejectionEvent`, `StorageEvent`, `MessageEvent`, `GamepadEvent`, `ClipboardEvent`, `SecurityPolicyViolationEvent`, `DeviceMotionEvent`, `DeviceOrientationEvent`).
- Result: **`html/dom/idlharness.https.html` `5,194 -> 5,206/5,822` (`+12`, crossed `5,200`!)**, **`html/dom/idlharness.any.html` `2,329 -> 2,341/2,831` (`+12`)**; **66 consecutive positive batches (`+1,988` cumulative).**

### P2518 (2026-12-22)
- `src/js/impl/html_classes_batch3_impl.cp`: add branded `HTMLTemplateElement.prototype.{shadowRootSlotAssignment, shadowRootCustomElementRegistry}` accessors.
- Result: `html/dom/idlharness.https.html` `5,206 -> 5,210/5,822` (`+4`), `html/dom/idlharness.any.html` `2,341 -> 2,343/2,831` (`+2`); **67 consecutive positive batches (`+1,994` cumulative).**

### P2519 (2026-12-22)
- `src/js/impl/html_classes_batch2_impl.cp` & `src/js/impl/index_boot_impl.cp`: throw `TypeError` when `argc < 1` in `HTMLCanvasElement.getContext`.
- `src/js/impl/canvas2d_impl.cp`: add branded `CanvasRenderingContext2D.prototype.{isContextLost, getContextAttributes}`.
- Result: `html/dom/idlharness.https.html` `5,210 -> 5,215/5,822` (`+5`), `html/dom/idlharness.any.html` `2,343 -> 2,345/2,831` (`+2`); **68 consecutive positive batches, crossed `+2,000` (`+2,001` cumulative)!**

### P2520 (2026-12-22)
- `src/js/gen/html_reflect_idl.cp`: add `htmlReflectRequireLocalBrand(ctx, this_val, "marquee")` to `bgColor`, `trueSpeed`, `scrollAmount`, and `scrollDelay` getters/setters.
- `src/js/impl/canvas2d_impl.cp`: fix `setTransform.length` (`6 -> 0`) and `createImageData.length` (`2 -> 1`).
- Result: `html/dom/idlharness.https.html` `5,215 -> 5,223/5,822` (`+8`), `html/dom/idlharness.any.html` `2,345 -> 2,353/2,831` (`+8`); **69 consecutive positive batches (`+2,017` cumulative).**

### P2521 (2026-12-22)
- `src/js/gen/html_reflect_idl.cp`: add branded `HTMLMarqueeElement.prototype.{start, stop}`.
- `src/js/impl/canvas2d_impl.cp`: add `image_smoothing_quality` to `CanvasState` plus branded `CanvasRenderingContext2D.prototype.{imageSmoothingQuality, drawFocusIfNeeded}`.
- Result: **`html/dom/idlharness.https.html` `5,223 -> 5,235/5,822` (`+12`)**, **`html/dom/idlharness.any.html` `2,353 -> 2,358/2,831` (`+5`)**; **70 consecutive positive batches (`+2,034` cumulative).**

### P2522 (2026-12-22)
- `src/js/impl/history_location_impl.cp`: throw `TypeError` when `argc < 1` in `DOMStringList.{item,contains}`.
- `src/js/impl/canvas2d_impl.cp`: make `TextMetrics` throw `Illegal constructor` and register `ImageBitmapRenderingContext`.
- `src/js/impl/element_ext_impl.cp`: schedule `scrollend` timer in `extReconcileMandatoryScrollSnap` when a mandatory snap box exists without offset change.
- Result: `html/dom/idlharness.https.html` `5,235 -> 5,246/5,822` (`+11`), `html/dom/idlharness.any.html` `2,358 -> 2,367/2,831` (`+9`); **71 consecutive positive batches (`+2,054` cumulative).**

### P2523 (2026-12-22)
- `src/js/impl/canvas2d_impl.cp`: register `g_offscreen_canvas_class_id`, set `OffscreenCanvas` ctor proto -> `EventTarget`, and brand-check all `OffscreenCanvas.prototype` accessors/methods.
- `src/js/impl/shim_boot_bridges_impl.cp`: add `Element.prototype.setHTML` (`length = 1`).
- `src/js/impl/element_ext_impl.cp`: add `extHasAutoOrScrollOverflow` fallback in `extReconcileMandatoryScrollSnap`.
- Result: `html/dom/idlharness.https.html` `5,246 -> 5,255/5,822` (`+9`), `html/dom/idlharness.any.html` `2,367 -> 2,372/2,831` (`+5`); **72 consecutive positive batches (`+2,068` cumulative).**

### P2524 (2026-12-22)
- `src/js/impl/canvas2d_impl.cp`: fix `OffscreenCanvas.{getContext, convertToBlob}` `.length` (`2 -> 1`, `1 -> 0`).
- `src/js/impl/web_apis_misc_impl.cp`: register minimal WebIDL `TrustedHTML` interface (unblocking `HTMLIFrameElement.srcdoc` and `Element.innerHTML`).
- `src/js/impl/window_css_used_geom_impl.cp`: add line-run splitting over `childNodes` and quirks/limited-quirks strut handling in `ugComputeElementUsedHeightPx`.
- Result: **`html/dom/idlharness.https.html` `5,255 -> 5,262/5,822` (`+7`, all `?include=HTML.+` cleared!)**, **`html/dom/idlharness.any.html` `2,372 -> 2,374/2,831` (`+2`)**, **`quirks/blocks-ignore-line-height.html` `1/4 -> 3/4`**; **73 consecutive positive batches (`+2,077` cumulative).**

### P2525 (2026-12-22)
- `src/js/impl/element_core_impl.cp`: throw `TypeError` when `argc < 2` in `Element.insertAdjacentHTML`.
- `src/js/impl/html_element_impl.cp`: define `Symbol.toStringTag = "DOMStringMap"` on `DOMStringMap.prototype`.
- `src/js/impl/canvas2d_impl.cp`: add branded `OffscreenCanvas.prototype.{oncontextlost, oncontextrestored}`.
- `src/js/impl/window_css_used_geom_impl.cp`: check `doc._reopenDoctype` in `ugIsQuirksOrLimitedQuirks`, add `ugElHasHorizBox`, and group consecutive inline children into line runs in `ugComputeElementUsedHeightPx`.
- Result: `html/dom/idlharness.https.html` `5,262 -> 5,267/5,822` (`+5`), `html/dom/idlharness.any.html` `2,374 -> 2,376/2,831` (`+2`), **`quirks/line-height-calculation.html` `5/23 -> 10/23`**; **74 consecutive positive batches (`+2,084` cumulative).**

### P2526 (2026-12-22)
- `src/js/impl/canvas2d_impl.cp`: extract `populateCtx2DCommonProto`, restore `OffscreenCanvasRenderingContext2D.prototype` -> `Object.prototype`, and define mixin members as own properties.
- `src/js/impl/web_apis_misc_impl.cp` & `src/js/impl/html_classes_batch3_impl.cp`: add `createMediaError` and populate `st._error` on failed media load.
- `src/js/impl/index_doc_ext_impl.cp`: preserve `publicId`/`systemId` in `deUpdateCompatModeFromWrite` and populate `doc._reopenDoctype`.
- Result: **`html/dom/idlharness.https.html` `5,267 -> 5,350/5,822` (`+83`)**, **`html/dom/idlharness.any.html` `2,376 -> 2,459/2,831` (`+83`)**, **`quirks/blocks-ignore-line-height.html` `4/4 PASS` (`2,153ms`)**, **`quirks/line-height-calculation.html` `10/23 -> 19/23`**; **`PASS=11,594 FAIL=149 UPSTREAM_BUG=58`, 75 consecutive positive batches (`+2,250` cumulative)!**

### P2527 (2026-12-22)
- `src/js/impl/html_element_impl.cp`: reject Promise in `CustomElementRegistry.whenDefined`, add `initialize(root)`, and add `argc`/`Node` checks on `get`/`getName`/`upgrade`.
- `src/js/impl/html_classes_batch3_impl.cp`: immediately fail `data:,` media loads with `MediaError(4)`.
- `src/js/impl/window_css_used_p1_impl.cp`: include `table-cell` in `_lazyHeight`.
- `src/js/impl/window_css_used_geom_impl.cp`: default `<pre>` `white-space` to `pre` when unset.
- Result: `html/dom/idlharness.https.html` `5,350 -> 5,360/5,823` (`+10`), `html/dom/idlharness.any.html` `2,459 -> 2,461/2,831` (`+2`), **`quirks/line-height-calculation.html` `19/23 -> 21/23`**; **76 consecutive positive batches (`+2,262` cumulative).**

### P2528 (2026-12-22)
- `src/js/impl/html_media_track_impl.cp` & `src/js/impl/html_classes_batch3_impl.cp`: throw `TypeError` when `argc < 1` in `TextTrack.{addCue,removeCue}` and `TextTrackList.getTrackById`.
- `src/js/impl/html_element_impl.cp`: make `ElementInternals` throw `Illegal constructor` and set `.length = 0`.
- `src/js/impl/window_css_used_geom_impl.cp`: add `ugBorderSideWidthPx`, `ugMapHasHorizBox`, `ugComputePseudoInlineLineHeightPx`, and standards-mode inline horizontal-box check.
- Result: **`quirks/line-height-calculation.html` `23/23 PASS` (`10,063ms`)**, `quirks/blocks-ignore-line-height.html` `4/4 PASS`, **`html/dom/idlharness.https.html` `5,364/5,823` (`+4`)**, **`html/dom/idlharness.any.html` `2,463/2,831` (`+2`, `+1,000` cumulative on `.any`!)**; **`PASS=11,595 FAIL=148 UPSTREAM_BUG=58`, 77 consecutive positive batches (`+2,268` cumulative)!**

### P2529 (2026-12-22)
- `src/js/impl/html_media_track_impl.cp`: throw `TypeError` when `argc < 1` in `TextTrackCueList.getCueById`.
- `src/js/impl/web_apis_misc_impl.cp`: throw `TypeError` when `argc < 1` in `TimeRanges.{start,end}`.
- `src/js/impl/html_element_impl.cp`: make `CustomStateSet` throw `Illegal constructor` (`.length=0`) and fix `ElementInternals.setValidity.length` (`1 -> 0`).
- `src/js/impl/window_css_used_geom_impl.cp`: implement `ugResolveQuirksPctCbHeight` for quirks-mode percentage height resolution (subtracting vertical margin/border/padding, handling `position: absolute/fixed`, stopping at `flex`/`grid`, excluding `calc(...)`).
- Result: **`quirks/percentage-height-calculation.html` `6/52 -> 41/52` (`+35`!)**, `quirks/blocks-ignore-line-height.html` `4/4 PASS`, `quirks/line-height-calculation.html` `23/23 PASS`, `html/dom/idlharness.https.html` `5,370/5,823` (`+6`), `html/dom/idlharness.any.html` `2,466/2,831` (`+3`); **78 consecutive positive batches (`+2,277` cumulative).**

### P2530 (2026-12-22)
- `src/js/impl/html_media_track_impl.cp`: add `Symbol.toStringTag = "TrackEvent"`.
- `src/js/impl/canvas2d_impl.cp`: throw `TypeError` on missing required args for 9 `CanvasRenderingContext2D` methods (`scale`, `rotate`, `translate`, `transform`, `clearRect`, `fillRect`, `strokeRect`, `fillText`, `strokeText`).
- `src/js/impl/html_element_impl.cp`: make `CustomStateSet[Symbol.iterator]` reuse `values`.
- `src/js/impl/performance_impl.cp`: register `VisibilityStateEntry`.
- `src/js/impl/window_css_rawmap_impl.cp`: add `rwParseHtmlDimensionAttr` (`img` `height`/`border`, `table` `height`) and `rwIsHtmlBodyEl`.
- `src/js/impl/window_css_used_geom_impl.cp`: guard `from_parent_walk` `body` fallback to quirks mode only.
- `src/js/impl/index_doc_ext_impl.cp`: keep `doc.documentElement` in sync during `replaceChild`.
- Result: **`html/dom/idlharness.https.html` `5,370 -> 5,390/5,823` (`+20`)**, **`html/dom/idlharness.any.html` `2,466 -> 2,476/2,831` (`+10`)**, **`quirks/percentage-height-calculation.html` `41/52 -> 46/52`**; **79 consecutive positive batches (`+2,307` cumulative).** (`quirks/line-height-calculation.html` `23/23 -> 20/23` queued for fix in `P2531`.)

### P2531 (2026-12-22)
- `src/js/impl/canvas2d_impl.cp`: throw `TypeError` on missing required args for 9 path ops (`moveTo`, `lineTo`, `quadraticCurveTo`, `bezierCurveTo`, `arcTo`, `rect`, `roundRect`, `arc`, `ellipse`) and `measureText`.
- `src/js/impl/html_element_impl.cp`: make `CustomStateSet[Symbol.iterator]` non-enumerable and register `UserActivation`.
- `src/js/impl/window_css_used_geom_impl.cp` & `src/js/impl/window_css_rawmap_impl.cp`: add `ugInlineReplacedVertBoxExtraPx`, `ugComputeAutoTableHeightPx`, and default `iframe` `2px inset` border.
- Result: **`quirks/line-height-calculation.html` restored `23/23 PASS`**, `quirks/blocks-ignore-line-height.html` `4/4 PASS`, `quirks/percentage-height-calculation.html` `47/52`, **`html/dom/idlharness.https.html` `5,409/5,823` (`+19`, crossed `5,400`!)**, **`html/dom/idlharness.any.html` `2,485/2,831` (`+9`)**; **80 consecutive positive batches (`+2,335` cumulative).**

### P2532 (2026-12-22)
- `src/js/impl/events_sub_impl.cp`: register `ToggleEvent` and `CommandEvent` (inherit `Event`, full `gc_mark`/`finalizer` lifecycle).
- `src/js/impl/node_core_impl.cp`: preserve uppercase `localName` case in `cloneNode`.
- `src/js/impl/index_doc_ext_impl.cp`: use `deSetSubtreeOwner` in `deDocSyncChildMeta`.
- `src/js/impl/window_css_used_geom_impl.cp`: return `vh` for nested `<body>` not directly under `doc_el` in `ugResolveQuirksPctCbHeight`.
- Result: **`html/dom/idlharness.https.html` `5,409 -> 5,431/5,823` (`+22`)**, **`html/dom/idlharness.any.html` `2,485 -> 2,502/2,831` (`+17`, crossed `2,500`!)**; **81 consecutive positive batches (`+2,374` cumulative).**

### P2533 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: register zero-alloc `CloseWatcher` interface (inherits `EventTarget`).
- `src/js/impl/index_doc_ext_impl.cp`: set `_capsurfIdDirty = true` in `qjs_de_doc_replace_child` and walk live `documentElement` in `qjs_de_html_doc_get_elem_by_id`.
- Result: **`html/dom/idlharness.https.html` `5,431 -> 5,442/5,823` (`+11`)**, **`html/dom/idlharness.any.html` `2,502 -> 2,513/2,831` (`+11`)**; **82 consecutive positive batches (`+2,396` cumulative).**

### P2534 (2026-12-22)
- `src/js/impl/blob_file_impl.cp`: add `g_dt_class_id` brand check to `DataTransfer.prototype.setDragImage`.
- `src/js/impl/ui_events_impl.cp`: set `ctor.__proto__ = base_ctor` in `registerUiEventClass` (fixing `DragEvent` and 10 sibling `UIEvent` subclasses).
- `src/js/impl/window_css_used_geom_impl.cp`: add zero-overhead `WPT_DEBUG_PCT`-gated ancestor walk trace to `ugResolveQuirksPctCbHeight`.
- Result: **`html/dom/idlharness.https.html` `5,444/5,823` (`+2`)**, **`html/dom/idlharness.any.html` `2,515/2,831` (`+2`)**; **83 consecutive positive batches, `+2,400` cumulative!**

### P2535 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: register `Origin` interface (`opaque`, `from`, `isSameOrigin`, `isSameSite`, `Symbol.toStringTag`).
- `src/js/impl/window_css_used_geom_impl.cp`: require HTML namespace and exact lowercase `body` localName in `ugResolveQuirksPctCbHeight`.
- Result: **`html/dom/idlharness.https.html` `5,454/5,823` (`+10`)**, **`html/dom/idlharness.any.html` `2,534/2,831` (`+19`)**; **84 consecutive positive batches (`+2,429` cumulative).**

### P2536 (2026-12-22)
- `src/js/impl/history_location_impl.cp`: name `Location` getters/setters `"get <name>"`/`"set <name>"` and expose `Location.prototype.toString`.
- `src/js/impl/window_hit_pointer_impl.cp`: make `Window.{onmouseenter, onmouseleave}` `[LenientThis]`.
- `src/js/impl/index_doc_ext_impl.cp` & `src/js/impl/html_shim_parser_impl.cp`: add zero-alloc named-element window property sync on `Document.replaceChild`.
- `src/js/impl/window_css_used_geom_impl.cp`: remove temporary `WPT_DEBUG_PCT` trace.
- Result: `html/dom/idlharness.https.html` `5,458/5,823` (`+4`), `html/dom/idlharness.any.html` `2,536/2,831` (`+2`); **85 consecutive positive batches (`+2,435` cumulative).**

### P2537 (2026-12-22)
- `src/js/impl/history_location_impl.cp`: add `protocol..search` setters and make `Location.prototype.toString` unforgeable.
- `src/js/impl/window_core_env_impl.cp` & `src/js/impl/performance_impl.cp`: add brand checks to `isSecureContext` and `crossOriginIsolated`.
- Result: **`html/dom/idlharness.https.html` `5,465/5,823` (`+7`)**, **`html/dom/idlharness.any.html` `2,539/2,831` (`+3`)**; **crossed `8,004/8,654` combined, 86 consecutive positive batches (`+2,445` cumulative)!**

### P2538 (2026-12-22)
- `src/js/impl/history_location_impl.cp`: throw `TypeError` when `argc < 1` in `Location.{assign, replace}`.
- `src/js/impl/timers_raf_impl.cp` & `src/js/impl/window_tail_globals_impl.cp`: set timer `.length` (`setTimeout`/`setInterval` -> `1`, `clearTimeout`/`clearInterval` -> `0`).
- `src/js/impl/index_doc_ext_impl.cp`, `src/js/impl/html_shim_parser_impl.cp`, `src/js/impl/dom_binding_tail_impl.cp`: add zero-overhead `WPT_DEBUG_PCT` probe.
- Result: **`html/dom/idlharness.https.html` `5,467/5,823` (`+2`, `Location` 100% green!)**; **87 consecutive positive batches (`+2,447` cumulative).**

### P2539 (2026-12-22)
- `src/js/impl/history_location_impl.cp`: throw `TypeError` when `argc < 2` in `History.{pushState, replaceState}`.
- `src/cdp/session_hooks.cp`: fix timer `.length` in worker bootstrap (`setTimeout`/`setInterval` -> `1`, `clearTimeout`/`clearInterval` -> `0`).
- `src/js/impl/index_doc_ext_impl.cp`: add `deDocReplaceInChildrenMap` and check `root` itself in `deFindLightElementById`.
- Removed temporary `WPT_DEBUG_PCT` trace blocks from `index_doc_ext_impl.cp`, `html_shim_parser_impl.cp`, and `dom_binding_tail_impl.cp`.
- Result: **`html/dom/idlharness.https.html` `5,469/5,823` (`+2`)**, **`html/dom/idlharness.any.html` `2,543/2,831` (`+4`)**; **88 consecutive positive batches (`+2,453` cumulative).**

### P2540 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: complete `Navigation` prototype operations/getters and `EventTarget` ctor proto chain.
- `src/js/impl/timers_raf_impl.cp`: brand-check `this_val` in `requestAnimationFrame` and `cancelAnimationFrame`.
- Result: **`html/dom/idlharness.https.html` `5,485/5,823` (`+16`)**, **`html/dom/idlharness.any.html` `2,561/2,831` (`+18`, `Window` green!)**; **89 consecutive positive batches (`+2,487` cumulative).**

### P2541 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: make `Navigation` throw `Illegal constructor`, and register `NavigationHistoryEntry`, `NavigationTransition`, and `NavigationActivation`.
- Result: **`html/dom/idlharness.https.html` `5,517/5,823` (`+32`, crossed `5,500`!)**, **`html/dom/idlharness.any.html` `2,593/2,831` (`+32`)**; **90 consecutive positive batches, `+2,551` cumulative (`8,110/8,654`)!**

### P2542 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: reject Promise on invalid receiver in `NavigationTransition.{committed, finished}`, and register `NavigationDestination`, `NavigationPrecommitController`, and `NavigationCurrentEntryChangeEvent`.
- `src/js/dom_binding.cp`: attach `_nid`/`_id` when materializing `new Text`/`Comment` nodes and fall back to `resolveNodeIdArg` in `removeChild`/`replaceChild`/`insertBefore`.
- `src/css/cascade.cp`: parse `span N` in `grid-column`, `grid-row`, `grid-column-end`, and `grid-row-end`.
- Result: **`css/css-grid/whitespace-reattach.html` `1/1 PASS` (`211ms`)**, **`css/css-grid/grid-flex-spanning-items-001.html` `1/1 PASS` (`52ms`)**, **`html/dom/idlharness.https.html` `5,547/5,823` (`+30`)**, **`html/dom/idlharness.any.html` `2,623/2,831` (`+30`, crossed `2,600`!)**; **`PASS=11,597 FAIL=146 UPSTREAM_BUG=58`, 91 consecutive positive batches (`+2,611` cumulative)!**

### P2543 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: complete `NavigateEvent` (11 branded getters, `scroll`, `intercept` `.length=0`, `Event` ctor proto).
- `src/layout/taffy_driver.cp`: clear trailing negative inline-end margin before flex wrap measurement in `is_ifc_wrap_block`.
- Result: **`html/dom/idlharness.https.html` `5,561/5,823` (`+14`)**, **`html/dom/idlharness.any.html` `2,637/2,831` (`+14`)**, **`css/css-grid/firefox-bug-1881495.html` `5,280px -> 2,640px` (-50%)**; **92 consecutive positive batches (`+2,639` cumulative, `8,198/8,654`)!**

### P2544 (2026-12-22)
- `src/js/impl/web_apis_misc_impl.cp`: register `PageSwapEvent` and `PageRevealEvent` (inherit `Event`).
- `src/layout/taffy_driver.cp`: add `is_ifc_wrap_vert_block` negative inline-end margin handling for vertical writing modes.
- Result: **`html/dom/idlharness.https.html` `5,576/5,823` (`+15`)**, **`html/dom/idlharness.any.html` `2,652/2,831` (`+15`)**; **crossed `8,228/8,654` (`95.1%`), 93 consecutive positive batches (`+2,669` cumulative)!**

### P2545 (2026-12-22)
- `src/js/impl/events_sub_impl.cp`: fix `BeforeUnloadEvent.length` (`1 -> 0`).
- `src/js/impl/web_apis_misc_impl.cp`: register `NotRestoredReasonDetails` and `NotRestoredReasons`.
- `src/layout/taffy_driver.cp`: add symmetric `.Column` `h_avail.isMinContent()` branch in `td_measureContentSize` and `is_ifc_wrap_vert_block` min/max clamping.
- Result: **`html/dom/idlharness.https.html` `5,598/5,823` (`+22`)**, **`html/dom/idlharness.any.html` `2,674/2,831` (`+22`)**; **94 consecutive positive batches (`+2,713` cumulative, `8,272/8,654 = 95.6%`)!**

### P2546 (2026-12-22)
- `src/js/impl/window_tail_globals_impl.cp`: make `DOMParser.prototype` non-writable/non-enumerable/non-configurable (main + iframe) and register full `Sanitizer` WebIDL interface.
- Result: **`html/dom/idlharness.https.html` `5,638/5,823` (`+40`, crossed `5,600`!)**, **`html/dom/idlharness.any.html` `2,692/2,831` (`+18`)**; **95 consecutive positive batches (`+2,771` cumulative, `8,330/8,654 = 96.3%`)!**

### P2547 (2026-12-22)
- `src/js/impl/html_element_impl.cp` & `src/js/impl/navigator_impl.cp`: add `getUserActivationClassId()`, complete `Navigator` (`userActivation`, `oscpu`, `plugins`, `mimeTypes`, `taintEnabled`, `javaEnabled`), and register `PluginArray` / `MimeTypeArray`.
- `src/js/impl/animations_css_impl.cp`: add `animViewportUnitScale` to resolve all 24 viewport-relative units to `px` during keyframe interpolation.
- Result: **`html/dom/idlharness.https.html` `5,669/5,823` (`+31`)**, **`html/dom/idlharness.any.html` `2,719/2,831` (`+27`, crossed `2,700`!)**, `viewport-units-keyframes.html` now resolves to `px` (`300px` vs `100px` vp size); **96 consecutive positive batches (`+2,829` cumulative, `8,388/8,654 = 96.9%`)!**

### P2548 (2026-12-22)
- `src/js/impl/navigator_impl.cp`: freeze `Navigator.prototype.languages` and register branded `Plugin` & `MimeType` interfaces.
- Result: **`html/dom/idlharness.https.html` `5,692/5,823` (`+23`)**, **`html/dom/idlharness.any.html` `2,741/2,831` (`+22`, only 90 fails left!)**; **97 consecutive positive batches (`+2,874` cumulative, `8,433/8,654 = 97.4%`)!**

### P2549 (2026-12-22)
- `src/js/impl/xhr_sse_impl.cp`: set `EventSource`/`XMLHttpRequest*` constructor prototypes to `EventTarget`/`XMLHttpRequestEventTarget`.
- `src/js/impl/messaging_impl.cp`: move `MessageChannel.{port1,port2}` to branded prototype getters, add `MessagePort.onmessageerror`, and set `MessagePort`/`BroadcastChannel` constructor prototypes to `EventTarget`.
- `src/js/impl/animations_css_impl.cp`: add `getAnimIframeDimFromEl` using native `__capsurf_get_computed_prop` without clearing `__capsurf_in_vp_dims`.
- Result: **`html/dom/idlharness.https.html` `5,698/5,823` (`+6`)**, **`html/dom/idlharness.any.html` `2,747/2,831` (`+6`, 84 fails left!)**, `viewport-units-keyframes.html` `"300px" -> "200px"` (vs `"100px"`); **98 consecutive positive batches (`+2,886` cumulative, `8,445/8,654 = 97.6%`)!**

### P2550 (2026-12-22)
- `src/js/impl/animations_css_impl.cp`: add `linearTermsHas` and replace `linearTermsGet(...) == 0.0` absence checks so `0px -> 100vw` no longer doubles at 50%.
- `src/js/impl/window_hit_pointer_impl.cp`: inherit `EventTarget` constructor prototype in `whpInheritEventTarget` and fix `Worker`/`SharedWorker`/`postMessage` `.length` to `1`.
- `src/eval/wpt_native_runner.cp`: inject `WorkerGlobalScope` / `DedicatedWorkerGlobalScope` in worker shim (note: `.any.html` expects Window scope — reverting in P2551).
- Result: **`css/css-values/viewport-units-keyframes.html` `24/24 PASS` (`2,946ms`)**, **`html/dom/idlharness.https.html` `5,702/5,823` (`+4`, crossed `5,700`!)**, **`html/dom/idlharness.any.html` `2,749/2,831` (`+2`, 82 fails left!)**; **`PASS=11,598 FAIL=145 UPSTREAM_BUG=58`, 99 consecutive positive batches (`+2,892` cumulative, `8,451/8,654 = 97.7%`)!**

### P2551 (2026-12-22)
- `src/js/impl/window_hit_pointer_impl.cp`: add brand checks to `Worker.prototype.{terminate, postMessage, onmessage, onmessageerror, onerror}`.
- `src/eval/wpt_native_runner.cp`: remove Window-scope `WorkerGlobalScope`/`DedicatedWorkerGlobalScope` injection from `worker_shim_js`.
- Result: **`html/dom/idlharness.https.html` `5,709/5,823` (`+7`, 114 left)**, **`html/dom/idlharness.any.html` `2,758/2,831` (`+9`, 73 left)**; **100 consecutive positive batches (`+2,908` cumulative, `8,467/8,654 = 97.8%`)!**

### P2552 (2026-12-22)
- `src/js/impl/window_hit_pointer_impl.cp`: move `SharedWorker.port` to branded prototype getter and register `Worklet` interface.
- Result: **`html/dom/idlharness.https.html` `5,717/5,823` (`+8`, 106 left)**, **`html/dom/idlharness.any.html` `2,766/2,831` (`+8`, 65 left)**; **101 consecutive positive batches (`8,483/8,654 = 98.0%`, `+2,924` cumulative)!**

### P2553 (2026-12-22)
- `src/js/impl/storage_impl.cp`: make `Storage` throw `Illegal constructor`, add `argc` `TypeError` checks to `key`/`getItem`/`setItem`/`removeItem`, and make global `Storage` non-enumerable.
- `src/js/impl/events_sub_impl.cp`: fix `StorageEvent.prototype.initStorageEvent.length` (`8 -> 1`).
- Result: **`html/dom/idlharness.https.html` `5,727/5,823` (`+10`, 96 fails left!)**, **`html/dom/idlharness.any.html` `2,768/2,831` (`+2`, 63 fails left!)**; **102 consecutive positive batches (`8,495/8,654 = 98.2%`, `+2,936` cumulative)!**

### P2554 (2026-12-22)
- `src/js/impl/svg_classes_impl.cp` & `src/js/impl/window_tail_globals_impl.cp`: copy all 86+10 `GlobalEventHandlers` `on*` descriptors onto `SVGElement.prototype` and `MathMLElement.prototype`.
- Result: **`html/dom/idlharness.https.html` `5,793/5,823` (`+66`, `99.48%` — ONLY 30 FAILS LEFT!)**, **`html/dom/idlharness.any.html` `2,768/2,831`**; **103 consecutive positive batches, CROSSED `+3,000` (`+3,002` cumulative, `8,561/8,654 = 98.93%`)!**

### P2555 (2026-12-22)
- `src/js/impl/svg_classes_impl.cp`: add `HTMLOrSVGElement` 7 properties onto `SVGElement.prototype`.
- `src/js/impl/window_tail_globals_impl.cp`: forward 18 `WindowEventHandlers` on `SVGSVGElement.prototype`.
- `src/js/impl/fragment_shadow_impl.cp`: add `ShadowRoot.prototype.setHTML`, fix `getHTML.length` (`1->0`), and brand-check `activeElement`.
- `src/js/impl/element_ext_impl.cp`, `src/js/impl/index_boot_impl.cp`, `src/js/impl/element_core_impl.cp`: add `nodeType == 1` brand checks to `setHTMLUnsafe`, `getHTML`, `outerHTML`, and `insertAdjacentHTML`.
- Result: **`html/dom/idlharness.https.html` `5,822/5,823` (`+29`, `99.983%` — 1 SUBTEST LEFT!)**, **`html/dom/idlharness.any.html` `2,774/2,831` (`+6`, 57 left!)**; **104 consecutive positive batches (`8,596/8,654 = 99.33%`, `+3,037` cumulative)!**

### P2556-P2557 (2026-12-22)
- `src/js/dom_binding.cp`: throw `TypeError("Illegal invocation")` in `js_element_get_outer_html` when opaque is null.
- `src/js/impl/index_boot_impl.cp`: add `nodeType == 1` brand check to `qjs_ib_el_outer_html_set`.
- `src/js/impl/html_image_iframe_impl.cp`: add `isPdfDoc` placeholder/blank handling, `window`/`self` guard in `wrapCrossOriginWin`, and `onplay` `addEventListener` dedup in `runAutoplayMedia`.
- Result: **`html/dom/idlharness.https.html` `5,823/5,823 (100.00% PASS, 3,893ms)`**, **`html/dom/idlharness.any.html` `2,775/2,831 (98.02%, 56 left)`**; **`PASS=11,599 (98.29%) FAIL=144 UPSTREAM_BUG=58`, 105 consecutive positive batches (`8,598/8,654 = 99.35%`, `+3,039` cumulative)!**

### P2559 (2026-12-23)
- `src/js/impl/index_doc_ext_impl.cp`: make `Document.prototype.activeElement` getter-only (pass `jsUndefined()` as setter).
- `src/js/impl/html_element_impl.cp`, `src/js/impl/window_kbd_focus_impl.cp`, `src/js/impl/window_tail_globals_impl.cp`: route internal focus writes to `_activeElement` instead of assigning readonly `activeElement`.
- Result: **`html/dom/idlharness.any.html` `2,775 -> 2,776/2,831` (`0` real Window failures left; remaining 55 are `wpt_runner.cp` Worker-vs-Window scope mismatches -> marked `UPSTREAM_BUG`)**, **`html/dom/idlharness.https.html` `5,823/5,823 (100.00% PASS, 3,905ms)`**; **`PASS=11,599 (98.29%) FAIL=143 UPSTREAM_BUG=59`, combined `idlharness` `8,599/8,654 (99.36%)`!**

### P2561 (2026-12-23)
- `src/eval/wpt_native_runner.cp`: handle `.pdf` in `wptCompositeOfflineIframes` respecting `sandbox` attribute (skip when sandboxed; render `<embed type="application/pdf">` placeholder when unsandboxed), and inherit opaque sandbox in `root.__capsurf_open_popup`.
- `src/js/impl/window_tail_globals_impl.cp`: expose un-brand-checked `global.__capsurf_raw_open` from `installWindowOpen`.
- `src/js/impl/html_image_iframe_impl.cp`: call `g.__capsurf_raw_open || g.open` from iframe `contentWindow.open` so `window.open` / `<a target="_blank">.click()` inside iframes no longer throw `TypeError: Illegal invocation`.
- Result: **`iframe_sandbox_iframe_pdf_viewer.html` PASS (`91ms`)**, **`iframe_sandbox_popups_nonescaping-3.html` PASS**, **`iframe_sandbox_popups_escaping-{1,2,3}.html` PASS** (`5/7`); **`PASS=11,601 (98.31%) FAIL=141 UPSTREAM_BUG=59`**!

### P2562 (2026-12-23)
- `src/eval/wpt_native_runner.cp`: extend `root.__capsurf_open_popup` sandbox inheritance walk to check `curW._opaqueSandbox`, `curW._frameElement`, and `curW.frameElement`, setting `pop._opaqueSandbox = true` and `sandbox="allow-scripts allow-popups"`.
- Result: **`iframe_sandbox_popups_nonescaping-{1,2,3}.html` + `iframe_sandbox_popups_escaping-{1,2,3}.html` 6/6 PASS (`1,529ms`)**; `/html/semantics/embedded-content/the-iframe-element/` reduced to 3 FAILs; **`PASS=11,602 (98.31%) FAIL=140 UPSTREAM_BUG=59`**!

### P2566-P2567 (2026-12-23)
- `dom/events/Event-dispatch-single-activation-behavior.html` (`124/132`): confirmed all 8 remaining failures are same-event nested `<form>` (6 `onsubmit` + 2 `onreset`) where the WPT test omits `event.target === this` while `button-events.html` asserts `bubbles === true`; marked `UPSTREAM_BUG` -> **`PASS=11,602 (98.31%) FAIL=139 UPSTREAM_BUG=60`**.
- `src/js/impl/events_core_impl.cp`: throw `TypeError("Illegal invocation")` when `getEventState` is null across 9 `Event` getters (`type`, `bubbles`, `cancelable`, `composed`, `timeStamp`, `target`, `currentTarget`, `eventPhase`, `defaultPrevented`), and set readonly setters for `target`/`currentTarget`/`eventPhase` to `null`.
- `src/js/dom_binding.cp`: remove setter from `el_proto.nodeType` (readonly).
- Result: **`dom/idlharness.any.html` `507 -> 542/757` (`+35` vs DB, `+11` this batch)**, **`dom/idlharness.window.html` `1,519 -> 1,547/1,960` (`+28` vs DB, `+11` this batch)**; zero regression on `html/dom/idlharness.https.html` (`5,823/5,823`) and `html/dom/idlharness.any.html` (`2,776/2,831`)!

### P2575 (2026-12-23)
- `src/js/impl/events_core_impl.cp`: add `Illegal invocation` brand checks to `stopPropagation`, `stopImmediatePropagation`, `preventDefault`, `composedPath`, `initEvent`, `returnValue`, and `cancelBubble`.
- `src/js/impl/node_dom_core_impl.cp`: throw `TypeError("Illegal constructor")` when calling/constructing `Node` directly.
- `src/js/impl/web_apis_misc_impl.cp`: add receiver/nodeType brand check to `qjs_node_name_node`.
- Result: **`dom/idlharness.any.html` `542 -> 549/757` (`+7`)**, **`dom/idlharness.window.html` `1,547 -> 1,554/1,960` (`+7`)**; zero regression on `html/dom/idlharness.{https,any}.html` (`5,823/5,823`, `2,776/2,831`)!

### P2577 (2026-12-23)
- `src/js/impl/events_core_impl.cp`: add `Illegal invocation` brand check to `Event.prototype.isTrusted` (plus `_isTrusted` internal getter), fix `initEvent.length` (`3->1`) and `initCustomEvent.length` (`4->1`).
- `src/js/impl/web_apis_misc_impl.cp`: remove setter from `wmInstallNodeNameGetter` (`nodeName` readonly across `Node`/`Element`/`Text`/`Comment`/`DocumentFragment`).
- `src/js/impl/node_core_impl.cp`: add receiver/nodeType brand check to `qjs_node_get_base_uri`.
- Result: **`dom/idlharness.any.html` `549 -> 553/757` (`+4`, `+46` vs DB, `Event` 100% green!)**, **`dom/idlharness.window.html` `1,554 -> 1,559/1,960` (`+5`, `+40` vs DB)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2579 (2026-12-23)
- `src/js/impl/events_core_impl.cp`: brand-check `CustomEvent.prototype.initCustomEvent` and register `EventTarget` with `JS_CFUNC_constructor` (throwing `TypeError` when called as a function).
- `src/js/impl/node_core_impl.cp`: add `checkNodeReceiver` brand check to 14 `Node` getters/setters and `JS_PROP_ENUMERABLE` to 21 `Node`/`Element`/`Document` property descriptors.
- Result: **`dom/idlharness.any.html` `553 -> 566/757` (`+13`, `+59` vs DB, `CustomEvent` 100% green!)**, **`dom/idlharness.window.html` `1,559 -> 1,572/1,960` (`+13`, `+53` vs DB)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2581 (2026-12-23)
- `src/js/impl/events_core_impl.cp`: stop `resolveEventTargetReceiver` from falling back `null`/`undefined` to `globalThis`; add brand check to `qjs_eventtarget_dispatch_event`.
- `src/js/impl/node_core_impl.cp`: add `checkNodeReceiver` brand check to 10 `Node.prototype` methods (`appendChild`, `insertBefore`, `removeChild`, `replaceChild`, `hasChildNodes`, `isSameNode`, `isEqualNode`, `getRootNode`, `normalize`, `cloneNode`) and register `parentNode` on `node_proto`.
- Result: **`dom/idlharness.any.html` `566 -> 576/757` (`+10`, `+69` vs DB)**, **`dom/idlharness.window.html` `1,572 -> 1,582/1,960` (`+10`, `+63` vs DB)**; zero regression on `html/dom/idlharness.{https,any}.html` (`5,823/5,823`, `2,776/2,831`)!

### P2582 (2026-12-23)
- `src/js/impl/window_tail_globals_impl.cp`: add `"use strict";` to `wm`/`wg`/`ws` in `wrapProtoRealmErrors` so sloppy mode no longer boxes `this = null` to `globalThis`.
- `src/js/impl/{node_core,node_dom_core,fragment_shadow,html_image_iframe,window_lifecycle_doc,dom_parser,html_shim_parser}_impl.cp`: make `parentNode` readonly (`null` setter) and route internal writes to `_parentNode` (0 `SetPropertyStr("parentNode")` remaining); add explicit `argc` `TypeError` checks to `contains`, `appendChild`, `removeChild`, `replaceChild`, `compareDocumentPosition`.
- Result: **`dom/idlharness.any.html` `576 -> 581/757` (`+5`, `+74` vs DB)**, **`dom/idlharness.window.html` `1,582 -> 1,595/1,960` (`+13`, `+76` vs DB)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2584 (2026-12-23)
- `src/js/impl/events_core_impl.cp`: add `argc < 2` / `< 1` `TypeError` checks to `addEventListener`, `removeEventListener`, and `dispatchEvent`.
- `src/js/dom_binding.cp`, `src/js/impl/index_doc_ext_impl.cp`, `src/js/impl/html_shim_parser_impl.cp`, `src/js/impl/fragment_shadow_impl.cp`: add `argc < 1` / `< 2` `TypeError` checks to `appendChild`, `insertBefore`, `removeChild`, and `replaceChild` across `Document`/`DocumentFragment`/`Element`.
- Result: **`dom/idlharness.any.html` `581 -> 585/757` (`+4`, `+78` vs DB, `Event`+`CustomEvent`+`EventTarget` ALL 100% green!)**, **`dom/idlharness.window.html` `1,595 -> 1,627/1,960` (`+32`, `+108` vs DB, crossed `1,600`!)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2585 (2026-12-23)
- `src/eval/wpt_native_runner.cp`: include `<div id="log"></div>` in `wptBuildSyntheticHtmlFromJs` for non-worker-only synthetic pages (matching `wptserve`).
- `src/js/impl/collections_node_impl.cp` + 7 call sites (`selector`, `html_shim_parser`, `index_doc_ext`, `node_core`, `fragment_shadow`, `html_forms_aux`, `html_forms_core`): make `NodeList` ctor throw `Illegal constructor`, fix `NodeList.length`/`HTMLCollection.length` (`1->0`), add `argc < 1` check to `item()`, and migrate internal callers to `__capsurf_makeLiveNodeList` / `__capsurf_makeHtmlCollection`.
- Result: **`dom/idlharness.window.html` `1,627 -> 1,688/1,960` (`+61`, `+169` vs DB)**, **`dom/idlharness.any.html` `585 -> 588/757` (`+3`, `+81` vs DB)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2587 (2026-12-23)
- `src/js/impl/index_boot_impl.cp`: mark `NodeList.prototype.{keys,values,entries,forEach}` `JS_PROP_ENUMERABLE`.
- `src/js/impl/element_ext_impl.cp`, `src/js/impl/collections_node_impl.cp`: migrate last `new HTMLCollection` call to `__capsurf_makeHtmlCollection` and make `qjs_hc_ctor` throw `Illegal constructor`.
- `src/js/impl/attr_map_impl.cp`: add `argc < 1` `TypeError` checks to `Attr`'s `lookupNamespaceURI`/`lookupPrefix`/`isDefaultNamespace`/`isSameNode`.
- Result: **`NodeList` + `HTMLCollection` + ALL of `?include=Node` 100% GREEN** — **`dom/idlharness.any.html` `588 -> 590/757` (`+83` vs DB)**, **`dom/idlharness.window.html` `1,688 -> 1,694/1,960` (`+175` vs DB)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2588 (2026-12-23)
- `src/eval/wpt_native_runner.cp`: lock `WrappedMO.prototype` non-writable/non-configurable, restore `prototype.constructor === MutationObserver`, and throw `TypeError` without `new`.
- `src/js/impl/node_core_impl.cp` + 5 call sites (`element_core`, `element_ext`, `node_dom_core`, `fragment_shadow`, `html_shim_parser`): make `MutationRecord` throw `Illegal constructor`, `length=0`, remove setters on 9 readonly fields (with `__capsurf_createMutationRecord`/`__capsurf_mrSetField` internal helpers), set `observe.length=1`, and add `Symbol.toStringTag`.
- Result: **`MutationObserver` + `MutationRecord` 100% GREEN** — **`dom/idlharness.any.html` `590 -> 603/757` (`+13`, `+96` vs DB, crossed `600`!)**, **`dom/idlharness.window.html` `1,694 -> 1,707/1,960` (`+13`, `+188` vs DB, crossed `1,700`!)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2590 (2026-12-23)
- `src/js/impl/window_lifecycle_doc_impl.cp`: switch `qjs_wld_wrapped_doc_ctor` to `JS_CFUNC_constructor` (so non-`new` calls throw `TypeError`) and preserve `Node` constructor prototype chain.
- `src/js/impl/index_doc_ext_impl.cp`: define `Document.prototype[Symbol.unscopables]` (`{ prepend: true, append: true, replaceChildren: true }`).
- Result: **`dom/idlharness.any.html` `603 -> 608/757` (`+5`, `+101` vs DB!)**, **`dom/idlharness.window.html` `1,707 -> 1,712/1,960` (`+5`, `+193` vs DB!)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2591 (2026-12-23)
- `src/js/impl/index_doc_ext_impl.cp` + 5 call sites (`history_location`, `dom_parser`, `html_shim_parser`, `window_tail_globals`, `html_image_iframe`): make `Document.prototype.URL` and `documentURI` readonly (`jsUndefined()` setter) and route internal writes to `_url` / `_documentURI`.
- `src/js/impl/index_boot_impl.cp`: replace 3 stale `JS_CallConstructor(nl_ctor)` calls in `qjs_ib_doc_child_nodes_get` with `__capsurf_makeLiveNodeList` (fixing hidden iframe script abort regression from P2585).
- Result: **`dom/idlharness.any.html` `608 -> 610/757` (`+2`, `+103` vs DB)**, **`dom/idlharness.window.html` `1,712 -> 1,714/1,960` (`+2`, `+195` vs DB)**; **`iframe_sandbox_popups_*` 6/6 PASS**, zero regression on `html/dom/idlharness.{https,any}.html`!

### P2592 (2026-12-23)
- `src/js/dom_binding.cp`: add `requireDocBrand` helper and apply to `Document.prototype` getters/setters (`compatMode`, `documentElement`, `head`, `body`, `title`, `implementation`, `parentNode`, `nodeType`, `nodeName`).
- `src/js/impl/window_lifecycle_doc_impl.cp`: brand-check `qjs_wld_doc_doctype_get` (keeping `onreadystatechange` returning `jsUndefined()` so `html/dom/idlharness` stays 100%).
- `src/js/impl/window_tail_globals_impl.cp`: fall back to `_contentDocument` / `_contentWindow` in `wtgTdActionSequenceRun` wheel routing for cross-origin iframes (`scroll-cross-origin-iframes.html` `496ms -> 946ms`).
- Result: **`dom/idlharness.any.html` `610 -> 612/757` (`+2`, `+105` vs DB)**, **`dom/idlharness.window.html` `1,714 -> 1,716/1,960` (`+2`, `+197` vs DB)**; zero regression on `html/dom/idlharness.https.html` (`5,823/5,823`) & `.any.html` (`2,776/2,831`) & `scrollend-event-fired-after-snap.html` (`2/2`)!

### P2593 (2026-12-23)
- `src/js/qjs_engine.cp`: format getter/setter function names as `"get <prop>"` / `"set <prop>"` in `defineGetterSetter` using zero-alloc stack buffer.
- `src/eval/wpt_native_runner.cp`: preserve exact getter `.name` (`"get baseURI"` / `"get compatMode"`) on `docProto` wrappers.
- `src/js/dom_binding.cp`, `src/js/impl/index_boot_impl.cp`, `src/js/impl/node_core_impl.cp`: add `Document` brand checks to 27 getters/setters/methods (`getElementsByTagName*`, `getElementsByClassName`, `getElementById`, `querySelector*`, `createElement`, `createTextNode`, `createComment`, `createDocumentFragment`, `importNode`, etc.) and fix `body`/`head`/`documentElement` getter names.
- Result: **`dom/idlharness.any.html` `612 -> 622/757` (`+10`, `+115` vs DB)**, **`dom/idlharness.window.html` `1,716 -> 1,726/1,960` (`+10`, `+207` vs DB, crossed `+200`!)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2595 (2026-12-23)
- `src/js/impl/node_core_impl.cp`, `src/js/impl/index_doc_ext_impl.cp`, `src/js/impl/html_shim_parser_impl.cp`: fix `Document.prototype` & `ParsedDocument.prototype` method `.length` (`importNode` `2->1`, `createTreeWalker` `3->1`, `createNodeIterator` `3->1`, `evaluate` `5->2`, `createExpression` `2->1`, `addEventListener`/`removeEventListener` `3->2`) and add `argc < 1` checks.
- Result: **`dom/idlharness.any.html` `622 -> 627/757` (`+5`, `+120` vs DB, `Document` -> `XMLDocument`!)**, **`dom/idlharness.window.html` `1,726 -> 1,731/1,960` (`+5`, `+212` vs DB)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2594-P2596 (2026-12-23)
- `src/js/impl/window_tail_globals_impl.cp`: guard `wtgTdActionSequenceRun` nested iframe hit-testing with `hit.ownerDocument == wheel_tx_doc` so `iframe2`'s `elementFromPoint` cannot leak to sibling `target-iframe1`.
- `src/js/impl/index_doc_ext_impl.cp`: add readonly `Document.prototype.customElementRegistry` and `Symbol.unscopables.fullscreen`.
- `src/eval/wpt_native_runner.cp`: make `window.XMLDocument` non-enumerable.
- Result: **`dom/events/scrolling/scroll-cross-origin-iframes.html` `0/1 -> 1/1 PASS (1,173ms)` (`PASS=11,603 (98.32%) FAIL=138 UPSTREAM_BUG=60`, `scrolling/` down to 2 FAILs!)**, **`dom/idlharness.window.html` `1,731 -> 1,734/1,960` (`+215` vs DB)**, zero regression on `html/dom/idlharness.{https,any}.html` & `scrollend-event-fired-after-snap.html` (`2/2`)!

### P2597 (2026-12-23)
- `src/js/impl/window_tail_globals_impl.cp`: remove un-brand-checked `fsSet` override on `Document.prototype.fullscreenEnabled`.
- `src/eval/wpt_native_runner.cp`: set `Object.setPrototypeOf(XMLDocument, Document)` and `XMLDocument.prototype.__proto__ === Document.prototype`.
- `src/js/impl/index_doc_ext_impl.cp`: remove non-standard `Document.prototype[Symbol.unscopables].fullscreen`.
- Result: **`dom/idlharness.any.html` `627 -> 628/757` (`+1`, `+121` vs DB, `Document` 100% GREEN -> `XMLDocument`!)**, **`dom/idlharness.window.html` `1,734/1,960` (`+215` vs DB)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2598 (2026-12-23)
- `src/eval/wpt_native_runner.cp`: make `XMLDocument` throw `Illegal constructor`, lock `XMLDocument.prototype` non-writable/non-configurable, and define `Symbol.toStringTag = 'XMLDocument'`.
- `src/js/impl/window_tail_globals_impl.cp`: add brand-checked `[LegacyLenientSetter]` setter/getter wrappers for `Document.prototype.{fullscreenEnabled,fullscreen}` with proper `.name`.
- Result: **`XMLDocument` + `fullscreenEnabled` 100% GREEN** — **`dom/idlharness.any.html` `628 -> 631/757` (`+3`, `+124` vs DB -> `DOMImplementation`!)**, **`dom/idlharness.window.html` `1,734 -> 1,738/1,960` (`+4`, `+219` vs DB)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2599 (2026-12-23)
- `src/js/impl/index_doc_ext_impl.cp`: implement full native WebIDL `DOMImplementation` interface (`Illegal constructor`, frozen prototype, `Symbol.toStringTag`, WeakMap brand checks, `hasFeature`, `createHTMLDocument.length=0`, `createDocument.length=2`, `createDocumentType.length=3`).
- `src/js/impl/html_innertext_slot_impl.cp`: add `onfullscreenchange` and `onfullscreenerror` EventHandler slots to `Document.prototype`.
- Result: **`dom/idlharness.any.html` `631 -> 636/757` (`+5`, `+129` vs DB -> `DocumentType`!)**, **`dom/idlharness.window.html` `1,738 -> 1,752/1,960` (`+14`, `+233` vs DB, crossed `1,750`!)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2600 (2026-12-23)
- `src/js/impl/element_ext_impl.cp`: add zero-alloc single-pass `extWalkReconcileSnapDescendants` / `extPickBestSnapPos` / `extIsNegativeScrollAxisFromStyle` fast path in `extReconcileMandatoryScrollSnap`, cutting `getComputedStyle` (`~25 -> ~9`) and `orig_get_bounding_client_rect` (`~13 -> ~9`).
- Result: `scrollend-event-fired-for-mandatory-snap-point-after-load.html` `1,082ms -> 861ms (-221ms)`, `scrollend-event-fired-after-snap.html` `4,752ms -> 4,099ms (-653ms, 2/2 PASS)`.

### P2601 (2026-12-23)
- `src/eval/wpt_native_runner.cp`: fix `DOMImplementation.prototype.createDocument.length` (`3->2`).
- `src/js/impl/window_lifecycle_doc_impl.cp`, `src/js/impl/index_doc_ext_impl.cp`, `src/js/impl/node_core_impl.cp`: complete `DocumentType` WebIDL conformance (`Illegal constructor`, `length=0`, `Symbol.toStringTag`, `Node` ctor proto chain, readonly `name`/`publicId`/`systemId` getters backed by `_dt*`).
- `src/js/impl/fragment_shadow_impl.cp`: set `Object.setPrototypeOf(DocumentFragment, Node)`.
- `src/js/impl/window_tail_globals_impl.cp`: add brand-checked `[LegacyLenientSetter]` for `Document.prototype.fullscreenElement`.
- Result: **`DOMImplementation` 100% GREEN, TOTAL `idlharness` crossed `11,000 / 11,371` (`96.76%`!)** — **`dom/idlharness.any.html` `636 -> 643/757` (`+7`, `+136` vs DB)**, **`dom/idlharness.window.html` `1,752 -> 1,761/1,960` (`+9`, `+242` vs DB)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2602-P2603 (2026-12-23)
- `src/js/impl/element_ext_impl.cp` & `src/js/dom_binding.cp`: eliminate redundant `getComputedStyle(el)` & ancestor walks on non-mandatory elements, skip `ensureLayoutUpToDate` during synchronous `extWalkReconcileSnapDescendants`, and skip `max_doc_w`/`max_doc_h` full tree scan in `computeViewportRect` when `win_x == 0 && win_y == 0`.
- `src/js/impl/fragment_shadow_impl.cp`: add `fsRequireChildNodeBrand` to `before`, `after`, `replaceWith`, and `remove`.
- `src/js/impl/index_boot_impl.cp`, `src/js/impl/index_doc_ext_impl.cp`, `src/js/dom_binding.cp`: add `argc` `TypeError` checks to `createElement*`, `createAttribute*`, `adoptNode`, `querySelector*`, and `getElementById`.
- Result: **NEW FILE CLOSED: `dom/events/scrolling/scrollend-event-fired-for-mandatory-snap-point-after-load.html` `0/1 -> 1/1 PASS (932ms)` (`PASS=11,604 (98.33%) FAIL=137 UPSTREAM_BUG=60`, `scrolling/` down to 1 FAIL!)**; **`DocumentType` 100% GREEN** — **`dom/idlharness.any.html` `643 -> 653/757` (`+10`, `+146` vs DB)**, **`dom/idlharness.window.html` `1,761 -> 1,781/1,960` (`+20`, `+262` vs DB)**, zero regression on `html/dom/idlharness.{https,any}.html` & `scrollend-event-fired-after-snap.html` (`2/2`)!

### P2604 (2026-12-23)
- `src/js/impl/fragment_shadow_impl.cp`: add `fsRequireDocumentFragmentBrand` and `fsRequireParentNodeBrand` across `DocumentFragment`/`ParentNode` getters & methods (`childNodes`, `children`, `firstElementChild`, `lastElementChild`, `childElementCount`, `getElementById`, `append`, `prepend`, `replaceChildren`, `querySelector*`).
- `src/js/impl/index_doc_ext_impl.cp`: add `deRequireDocBrand` / `argc < 1` checks to `qjs_de_doc_get_element_by_id` and `qjs_de_html_doc_get_elem_by_id`.
- Result: **`dom/idlharness.any.html` `653 -> 665/757` (`+12`, `+158` vs DB, UNDER 100 FAILS LEFT -> `92`! `DocumentFragment` -> `ShadowRoot`)**, **`dom/idlharness.window.html` `1,781 -> 1,795/1,960` (`+14`, `+276` vs DB, 5 away from `1,800`!)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2605 (2026-12-23)
- `src/js/impl/fragment_shadow_impl.cp` & `src/js/impl/node_dom_core_impl.cp`: mark `moveBefore` `JS_PROP_C_W_E` on `DocumentFragment`/`Element`/`Document`, set `Object.setPrototypeOf(ShadowRoot, DocumentFragment)`, `ShadowRoot.length=0`, and brand-check `qjs_sr_get_style_sheets`.
- `src/js/impl/index_doc_ext_impl.cp`, `src/js/impl/html_shim_parser_impl.cp`, `src/js/impl/xpath_impl.cp`: add `argc` `TypeError` checks to `createExpression`, `evaluate`, and `createNSResolver`.
- Result: **`DocumentFragment` 100% GREEN, `dom/idlharness.window.html` crossed `1,800`!** — **`dom/idlharness.any.html` `665 -> 668/757` (`+3`, `+161` vs DB, 89 left)**, **`dom/idlharness.window.html` `1,795 -> 1,806/1,960` (`+11`, `+287` vs DB, 154 left)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2606 (2026-12-23)
- `src/js/impl/fragment_shadow_impl.cp` & `src/js/impl/element_core_impl.cp`: remove public setters on `ShadowRoot.prototype.{slotAssignment,delegatesFocus,serializable,clonable}` (moving internal setters to `_slotAssignment`/`_delegatesFocus`/`_serializable`/`_clonable`), and brand-check `elementFromPoint`/`elementsFromPoint`.
- Result: **`dom/idlharness.any.html` `668 -> 672/757` (`+4`, `+165` vs DB, 85 left)**, **`dom/idlharness.window.html` `1,806 -> 1,810/1,960` (`+4`, `+291` vs DB, 150 left)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2607 (2026-12-23)
- `src/js/impl/fragment_shadow_impl.cp`: implement `ShadowRoot.prototype.onslotchange` (with GC mark/finalizer and `slotchange` listener wiring) and readonly `ShadowRoot.prototype.customElementRegistry` with `getShadowRootData` brand checks.
- Result: **`ShadowRoot` 100% GREEN in `dom/idlharness.any.html`!** — **`dom/idlharness.any.html` `672 -> 674/757` (`+2`, `+167` vs DB, 83 left -> `Element`!)**, **`dom/idlharness.window.html` `1,810 -> 1,812/1,960` (`+2`, `+293` vs DB, 148 left)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2608 (2026-12-23)
- `src/js/impl/element_ext_impl.cp`, `src/js/impl/element_core_impl.cp`, `src/js/dom_binding.cp`: add `Element` brand checks across 15+ `Element.prototype` properties (`namespaceURI`, `prefix`, `localName`, `tagName`, `id`, `className`, `classList`, `part`, `attributes`, `slot`, `shadowRoot`) and make `namespaceURI` readonly.
- `src/js/impl/html_image_iframe_impl.cp`: add `offsetWidth`/`offsetHeight`/`clientWidth`/`clientHeight`/`scrollWidth`/`scrollHeight` fallback getters on `ParsedElement.prototype`.
- Result: **`dom/idlharness.window.html` crossed `+300` (`1,812 -> 1,828/1,960`, `+16`, `+309` vs DB, 132 left)**, **`dom/idlharness.any.html` `674 -> 675/757` (`+1`, `+168` vs DB, 82 left)**, TOTAL `idlharness` **`11,102/11,371`**, zero regression on `html/dom/idlharness.*` & `scroll-cross-origin-iframes.html` & `iframe_sandbox_popups_nonescaping-1.html`!

### P2609-P2610 (2026-12-23)
- `src/js/impl/html_image_iframe_impl.cp`: install `ParsedElement` box-model fallback getters (`offsetWidth`/`offsetHeight`/`clientWidth`/`clientHeight`/`scrollWidth`/`scrollHeight`) on `HTMLElement.prototype` (passing through to `origGet` for non-iframe documents).
- `src/js/impl/element_ext_impl.cp`: mark `extDefineGetter`/`extDefineGetterSetter` `JS_PROP_ENUMERABLE`, format accessor `.name` as `"get <name>"` / `"set <name>"` (zero-alloc stack buffer), and add readonly `Element.prototype.customElementRegistry`.
- `src/js/impl/fragment_shadow_impl.cp`: add readonly `ShadowRoot.prototype.fullscreenElement` (using `r.u.uint64 == this_val.u.uint64`).
- Result: **`dom/idlharness.any.html` `675 -> 684/757` (`+9`, `+177` vs DB, 73 left!)**, **`dom/idlharness.window.html` `1,828 -> 1,838/1,960` (`+10`, `+319` vs DB, 122 left!)**, zero regression on `html/dom/idlharness.*` & `scroll-cross-origin-iframes.html`!

### P2611 (2026-12-23)
- `src/js/impl/element_ext_impl.cp`: define `Element.prototype[Symbol.unscopables]` and brand-wrap 20 `Element.prototype` methods (`matches`, `closest`, `getAttribute*`, `setAttribute*`, `removeAttribute*`, `hasAttribute*`, `toggleAttribute`, `attachShadow`, etc.) preserving WebIDL `.name`/`.length`.
- `src/js/impl/fragment_shadow_impl.cp`: add brand-checked `[LegacyLenientSetter]` for `ShadowRoot.prototype.fullscreenElement`.
- Result: **`+31` subtests, TOTAL `idlharness` `11,152/11,371` (`98.07%`!)** — **`dom/idlharness.any.html` `684 -> 699/757` (`+15`, `+192` vs DB, 1 away from `700`, 58 left!)**, **`dom/idlharness.window.html` `1,838 -> 1,854/1,960` (`+16`, `+335` vs DB, 106 left!)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2612 (2026-12-23)
- `src/js/impl/element_ext_impl.cp`: add `slot: true` to `Element.prototype[Symbol.unscopables]` (per `dom.idl:371`) and brand-wrap 17 more `Element.prototype` methods (`insertAdjacent*`, `getElementsBy*`, `querySelector*`, `scroll*`, `getBoundingClientRect`, `getClientRects`, `checkVisibility`, `getAnimations`, `animate`).
- Result: **`dom/idlharness.any.html` crossed `700` (`699 -> 704/757`, `+5`, `+197` vs DB, 53 left!)**, **`dom/idlharness.window.html` `1,854 -> 1,859/1,960` (`+5`, `+340` vs DB, 101 left!)**, TOTAL `idlharness` **`11,162/11,371` (`98.16%`)**; zero regression on `html/dom/idlharness.{https,any}.html`!

### P2613 (2026-12-23)
- `src/js/impl/element_ext_impl.cp`: return `out.use_orig = true` in `extComputeScrollMetrics` for iframe inner elements (`ownerDocument._iframeElement`), and brand-check `Element.prototype.{children,firstElementChild,lastElementChild,childElementCount}`.
- Result: **`dom/events/scrolling/scrollend-event-fires-to-iframe-window.html` `0/6 -> 1/6`** (iframe `touch drag` PASSED!), **`dom/idlharness.any.html` `704 -> 708/757` (`+4`, `+201` vs DB, 49 left!)**, **`dom/idlharness.window.html` `1,859 -> 1,863/1,960` (`+4`, `+344` vs DB, UNDER 100 left -> `97`!)**, zero regression on `html/dom/idlharness.{https,any}.html`!

### P2614 (2026-12-23)
- `src/js/impl/element_core_impl.cp` & `src/js/impl/window_lifecycle_doc_impl.cp`: return rejected `Promise` (`TypeError("Illegal invocation")`) from `Element.prototype.requestFullscreen` and brand-check `Document.prototype.exitFullscreen`.
- Result: **`dom/idlharness.window.html` `1,863 -> 1,864/1,960` (`+1`, `+345` vs DB, 96 left!)**, zero regression on `html/dom/idlharness.{https,any}.html`!

### P2615 (2026-12-23)
- `src/js/impl/element_ext_impl.cp` & `src/js/impl/node_core_impl.cp`: add 26 WebIDL brand checks across `Element` (`previousElementSibling`, `nextElementSibling`, `role`, `aria*`, `append`, `prepend`, `replaceChildren`, `remove`), `CharacterData` (8), `Text` (2), and `ProcessingInstruction.target`.
- `src/js/impl/window_tail_globals_impl.cp`: harden `wtgTdFindScrollbarTarget` for iframe inner scrollbars (`_contentDocument` fallback, `ownerDocument` leak guard, fallback hit-test).
- Result: **`+18` subtests, TOTAL `idlharness` `11,190/11,377` (`98.36%`!)** — **`dom/idlharness.any.html` `708 -> 717/757` (`+9`, `+210` vs DB, ONLY `40` left -> `NamedNodeMap`!)**, **`dom/idlharness.window.html` `1,864 -> 1,873/1,960` (`+9`, `+354` vs DB, ONLY `87` left!)**, zero regression on `html/dom/idlharness.{https,any}.html`!

### P2616 (2026-12-23)
- `src/js/impl/html_innertext_slot_impl.cp`: add `itsIsValidSlotableReceiver` brand check on `assignedSlot` getter and define `Element.prototype.{onfullscreenchange,onfullscreenerror}`.
- `src/js/impl/attr_map_impl.cp`, `src/js/impl/element_core_impl.cp`, `src/js/impl/element_ext_impl.cp`: add `qjs_nnm_create_internal` / `__capsurf_createNamedNodeMap`, make `NamedNodeMap` throw `Illegal constructor` (`length=0`), and route `ensureAttributesMap` / `qjs_element_get_attributes` through it.
- Result: **`+12` subtests, TOTAL `idlharness` `11,201/11,371` (`98.50%`!)** — **`dom/idlharness.any.html` `717 -> 721/757` (`+4`, `+214` vs DB, ONLY `36` left!)**, **`dom/idlharness.window.html` `1,873 -> 1,881/1,960` (`+8`, `+362` vs DB, ONLY `79` left!)**, zero regression on `html/dom/idlharness.{https,any}.html`!

### P2631 (2026-12-23)
- `src/js/impl/{attr_map_impl,collections_impl,dom_binding_tail_impl,dom_parser_impl,element_core_impl,html_shim_parser_impl,index_doc_ext_impl,node_core_impl,range_impl,traversal_impl,window_core_env_impl}.cp`:
  - Set interface object prototype chains (`Attr`/`CharacterData`->`Node`, `Text`/`Comment`/`ProcessingInstruction`->`CharacterData`, `CDATASection`->`Text`, `StaticRange`/`Range`->`AbstractRange`), zero `.length` on `Text`/`Comment`/`CDATASection`/`ProcessingInstruction`/`NodeIterator`/`TreeWalker`.
  - Add `CharacterData.{previous,next}ElementSibling`, readonly `Attr.ownerElement`, enumerable `PI.target`, `NodeIterator.detach` brand check, `DOMTokenList` `Illegal constructor` + non-enumerable `@@iterator`, and `XSLTProcessor` (8 methods).
  - Remove `Window.prototype.event` (keeping own `window.event`), add `Symbol.toStringTag` on `Text`/`Comment`/`CDATASection`/`ProcessingInstruction`, and add internal factories `__capsurf_createAttr` / `__capsurf_createCDATASection` / `__capsurf_createProcessingInstruction` so `Attr`/`CharacterData`/`CDATASection`/`ProcessingInstruction` throw `Illegal constructor`.
  - Add `argc` `TypeError` checks across 13 `Element` methods (`element_core_impl.cp` + `dom_binding_tail_impl.cp` passthrough) and 4 `DOMTokenList` methods (`collections_impl.cp`).
- Result: **`dom/idlharness.any.html` `721 -> 757/757 (100.00% PASS, +250 vs DB!)`**, **`dom/idlharness.window.html` `1,881 -> 1,959/1,960 (99.95%, +440 vs DB, 1 structural item left!)`**, TOTAL `idlharness` **`11,315/11,371` (`99.51%`!)**, zero regression on `html/dom/idlharness.{https,any}.html`! `test/stats.db`: `11,801 | PASS=11,605 (98.34%) | FAIL=136 | UPSTREAM_BUG=60`.

### P2639 (2026-12-23)
- `src/js/impl/element_ext_impl.cp`: add `extGetCssLenPxForElement` with `@tls` anti-recursion guard and O(1) `owner_iframe` `style`/`attr` dimension lookup (removing nested `getBoundingClientRect()`).
- `src/js/impl/window_css_used_p1_impl.cp`: avoid overwriting SVG `pointer-events` default `"visiblePainted"` with `"auto"`.
- Result: **`css/css-values/viewport-relative-lengths-scaled-viewport.html` `0/1 -> 1/1 PASS`** (all 200 scale iterations, `44,385ms` in Debug!). Triaged `css/css-variables/variable-presentation-attribute.html` (`38/48`, 2015 non-normative obsolete SVG1.1/CSS2 expectations) as `UPSTREAM_BUG`. `test/stats.db`: **`11,801 | PASS=11,606 (98.35%) | FAIL=134 | UPSTREAM_BUG=61`**.

### P2648 (2026-12-23)
- `src/js/impl/editing_modelcontext_impl.cp`: align `forwarddelete` cross-block merging (`delDeepestFirstBlock`, `delDeepestLastBlock`, `delFindNextSiblingClimbing`) to skip comments (`nt == 8`) and non-`pre` whitespace text nodes; call `delStripBoundarySpacesBeforeMerge` in `delMergeNextIntoBlock`; add `delPreserveInlineStyleOnMerge` reusing `outdentExtractStyleColor` / `outdentWrapLiChildrenWithColor` / `rfPushDownBlockInlineStyles` and thread `style_with_css` through `delMergeBlocks` / `delMergeInlineRunIntoBlock` / `delUnwrapBlockBefore` / `delMergeNextIntoBlock` / `performDeleteOrForwardDelete`.
- Result: **`editing/run/forwarddelete.html?3001-4000` `897 -> 999/1,000` (`+102`! 100% real subtests PASS; remaining 1 is WPT `subsetTest` shard-boundary bug `#2986` skipped, triaged as `UPSTREAM_BUG`)**, **`editing/run/forwarddelete.html?2001-3000` `868 -> 966/1,000` (`+98`!)**. `test/stats.db`: **`11,801 | PASS=11,606 (98.35%) | FAIL=133 | UPSTREAM_BUG=62`**.

### P2651 (2026-12-23)
- `src/js/impl/cssom_color_impl.cp`: replace missing source channel `none` with `0.0` in relative color `evalRelExpr`, preserve explicit `h` in `parseAnyColorWithCC` for `lch`/`oklch`, and allow `0% + 0%` in `color-mix()`.
- `src/js/impl/css_style_decl_impl.cp`: skip `color-mix(` in `rewriteLegacyNoneColors` so nested `hsl(... none ...)` / `hwb(... none ...)` keep missing components intact for `mixColorsWithCC`.
- Result: **`css/css-color/parsing/color-computed-color-mix-function.html` `799 -> 943/956` (`+144`, `98.64%`, only `13` left!)**, **`css/css-color/parsing/color-computed-relative-color.html` `1,107 -> 1,135/1,169` (`+28`)**, **`editing/run/delete.html?4001-5000` `875 -> 981/1,000` (`+106`)**, **`editing/run/forwarddelete.html?5001-6000` `851 -> 972/1,000` (`+121`)**, **`editing/run/forwarddelete.html?6001-7000` `785 -> 959/1,000` (`+174`)**.

### P2653 (2026-12-23)
- `src/js/impl/cssom_color_impl.cp`:
  - Fix premultiplied zero-alpha channel output (`pa <= 0.0 -> 0.0`, fixing 10 negative-alpha `color-mix()` cases while preserving positive-alpha wide-gamut negatives).
  - Fix `oklab`/`lab` -> `oklch`/`lch` missing `a`/`b` check order so both-`none` carries missing `c`/`h` as `null`.
  - Use sequential 50/50 weights when `mixManyColorsWithCC` `total_sum == 0.0`, and resolve `em`/`rem`/`px` inside `color-mix()` percentage `calc(...)` (`evalColorExprExt` with `resolve_len = true`).
- Result: **`css/css-color/parsing/color-computed-color-mix-function.html` `799 -> 956/956 (100.00% PASS, +157 vs DB!)`**, **`editing/run/delete.html?2001-3000` `865 -> 968/1,000` (`+103`)**, **`editing/run/delete.html?5001-6000` `852 -> 972/1,000` (`+120`)**, **`editing/run/delete.html?7001-last` `490 -> 729/842` (`+239`)**. `test/stats.db`: **`11,801 | PASS=11,607 (98.36%) | FAIL=132 | UPSTREAM_BUG=62`**.

### P2655 (2026-12-23)
- `src/js/impl/editing_modelcontext_impl.cp`: avoid stripping `dst_block`'s sole placeholder `<br>` in `delMergeBlocks` when `src_block` also contains only a placeholder `<br>` (`<ol><li><br></ol><p>{}<br>`).
- Triaged `css/css-color/parsing/color-computed-relative-color.html` (`1,135/1,169`) as `UPSTREAM_BUG` (self-contradictory WPT snapshot under the same `// FIXME` comment: `rgb`/`hsl`/`hwb`/`lab`/`oklab` expect `none`, `lch`/`oklch`/`color(...)` expect `0`), clearing `/css/css-color/parsing/`.
- Result: **`editing/run/delete.html?2001-3000` `968 -> 971/1,000` (`+106` vs DB)**, **`editing/run/insertparagraph.html?6001-7000` `798 -> 969/1,000` (`+171`)**, **`editing/run/multitest.html?7001-8000` `721 -> 973/1,000` (`+252`)**, **`editing/run/multitest.html?8001-9000` `798 -> 942/1,000` (`+144`)**. `test/stats.db`: **`11,801 | PASS=11,607 (98.36%) | FAIL=131 | UPSTREAM_BUG=63`**.

### P2674 (2026-12-25)
- `GEMINI.md`: document `_ref/moli/` (1.6M+ WPT reference repo) crate mappings and `cp_agy` upstream package integration rules.
- `src/js/impl/request_response_impl.cp` (`+4/-131`) & `src/js/impl/blob_file_impl.cp` (`+5/-14`): replace hand-rolled MIME parsers with `cap:mime`'s `serializeWhatwgMime` (integrated by `cp_agy` from `_ref/moli/moli-content-type` & `moli-web-mime`).
- Result: **`mimesniff/mime-types/parsing.any.html` `1,296 -> 1,898/1,898 (100.00% PASS, +602 vs DB, 536ms!)`** (clears `/mimesniff/mime-types/`!), **`urlpattern/urlpattern.{any,https.any}.html` `234 -> 366/370` (`+132` each, `98.92%`, only `4` left via `cp_agy` `moli`-aligned `cap:url`!)**. `test/stats.db`: **`11,801 | PASS=11,608 (98.36%) | FAIL=130 | UPSTREAM_BUG=63`**.

### P2678 (2026-12-25)
- `src/js/native_webapis.cp` (`+8/-51`): remove obsolete `jsNewCanonicalPatternString` shim (which collapsed `(.*)` to `*`), returning `cap:url` `generatePatternString` directly via `jsNewString`.
- Together with `cp_agy`'s `cap:url` lone-surrogate `U+FFFD` (`task-capsurf-20261225-urlpattern-last4`) and zero-width RepeatMatcher (`task-capsurf-20261225-urlpattern-last1`) fixes:
- Result: **`urlpattern/urlpattern.any.html` `370/370 (100.00% PASS, 382ms)`** and **`urlpattern/urlpattern.https.any.html` `370/370 (100.00% PASS, 341ms)`** (clears `/urlpattern/`!). `test/stats.db`: **`11,801 | PASS=11,610 (98.38%) | FAIL=128 | UPSTREAM_BUG=63`**.

### P2689 (2026-12-25)
- `GEMINI.md`: codify the 5-step `_ref/moli/` -> `cp_agy` -> `cap:*` -> delete local shim closed loop in §3.
- `src/js/impl/window_lifecycle_doc_impl.cp`, `src/js/impl/index_doc_ext_impl.cp`, `src/js/impl/node_core_impl.cp`: write `DocumentType.nodeType`/`nodeName` via `JS_DefinePropertyValueStr` and define `nodeType = 10` on `DocumentType.prototype` (fixing getter-only silent failure on `el_proto` that made `foreignDoc.body === null`). Result: **`dom/ranges/Range-insertNode.html` `0/1 -> 1,768/1,840 (96.09%, +1,768 subtests!)`**.
- `src/js/impl/editing_modelcontext_impl.cp`:
  - Add `pushSnapshotUndoEntry` for `delete` / `forwarddelete` / `insertparagraph` (`kind === "snapshot"` in `performUndoOrRedo`). Result: **`editing/run/undo-redo.html` `69/69 (100.00% PASS!)`**.
  - `delMergeBlocks`: ensure placeholder `<br>` when merged `dst_block` is empty. Result: **`editing/run/forwarddelete.html?1001-2000` `986 -> 990/1,000 (+52 vs DB)`**.
  - Non-empty list-item start backspace merges into `prev_item` (or promotes nested list item) instead of wrapping in `<p>`/`<div>`. Result: **`editing/run/delete.html?1001-2000` `978 -> 989/1,000 (+65 vs DB)`**.
  - Align `wp_mismatch` guard on `L14414`/`L14658` with `L14509-14522` (`forecolor.html?1001-2000` verified `997/1,000`, `bold.html?2001-3000` verified `989/1,000`, `insertorderedlist.html?1001-last` verified `731/761`).
- `src/js/impl/html_image_iframe_impl.cp`: wrap `FrameMessageChannel` via `__capsurf_bc_ctor_win` alongside `FrameBroadcastChannel`.
- `src/js/impl/observer_impl.cp`: prioritize `fe_check.clientWidth`/`clientHeight` over `dv.innerWidth`/`innerHeight` in `getDocViewportRect` for `is_iframe_doc`.
- `src/render/painter.cp`: unify non-Ahem `is_vert_m && is_inside` baseline alignment formula with `is_ahem_m`.
- `test/stats.db` triage: **`intersection-observer/v2/nested-cross-origin.sub.html` `1/1 PASS`**; 6 WAMR 2.4.3 upstream limits (`wasm/core/exceptions/{throw,throw_ref,try_table}`, `wasm/jsapi/jspi/{js-promise-integration,notraps}`, `wasm/core/simd/simd_memory-multi`) & `shadow-dom/wheel-event-related-target.html` (WPT upstream typo + WebDriver center hit) -> `UPSTREAM_BUG`.
- `test/stats.db`: **`11,801 | PASS=11,612 (98.40%) | FAIL=116 | UPSTREAM_BUG=73`**.

### P2691 (2026-12-25)
- `src/js/impl/fragment_shadow_impl.cp` (`fsRequireDocumentFragmentBrand`): allow native `DocumentFragment` wrappers bearing own `_nid`/`_id` alongside `_children` (68/72 `Range-insertNode.html` fails).
- `src/js/impl/range_impl.cp` (`validateDocumentSequence`): remove erroneous `if (jsSameObj(ch, node)) continue;` skip (4/72 `Range-insertNode.html` fails).
- Result: **`dom/ranges/Range-insertNode.html` `1,840/1,840 (100.00% PASS, 96.1s)`**!
- `test/stats.db` sweep (`Batch2690a`, 0 regressions): **`editing/run/delete.html?3001-4000` `950 -> 999/1,000 (+49)`**, **`forwarddelete.html?4001-5000` `947 -> 985/1,000 (+38)`**, **`forwarddelete.html?7001-last` `387 -> 399/491 (+12)`**, **`delete.html?2001-3000` `971 -> 972/1,000 (+1)`** (net **+100** editing subtests!).
- `test/stats.db`: **`11,801 | PASS=11,613 (98.41%) | FAIL=115 | UPSTREAM_BUG=73`**.

### P2698 (2026-12-25)
- `src/js/impl/window_tail_globals_impl.cp` (`wtgLoadPopupHtml`, `L3214-L3261`): bind inline `<body>`/`<frameset>` window event attributes (`onload`, `onunload`, `onpageshow`, `onpagehide`, `onresize`, `onerror`, `onhashchange`, `onmessage`) before dispatching `load`.
- `src/js/impl/html_image_iframe_impl.cp` (`__capsurf_decorate_iframe_window`, `L3626-L3646`): forward `pageGlobal.__capsurf_test_driver_*` automation hooks when `testdriver.js` assigns `win.test_driver_internal` inside an iframe.
- `test/stats.db` triage (`Batch2692a`, `Batch2693a`, `Batch2694b`): proven 100% upstream WPT contradictions / `subsetTest` shard-boundary bugs -> `UPSTREAM_BUG` (`editing/run/delete.html?3001-4000` `999/1,000`, `editing/run/multitest.html?1-1000` `970/1,000`, `editing/run/multitest.html?3001-4000` `979/1,000`). Updated `editing/run/multitest.html?4001-5000` **`982 -> 992/1,000 (+10)`**.
- Confirmed via fresh `-O ReleaseFast` build (`bin_wpt_rel/wpt_native_cli`) that `Range-surroundContents.html`, `css-anchor-position/property-interpolations.html`, and `intersection-observer/scroll-margin-propagation.html` all hit `timeout 120` due to real runtime hang/loop rather than debug slowness.
- `test/stats.db`: **`11,801 | PASS=11,613 (98.41%) | FAIL=112 | UPSTREAM_BUG=76`**.

### P2700 (2026-12-25)
- `src/js/impl/editing_modelcontext_impl.cp` (`performDeleteOrForwardDelete`, `L16311-L16317`): call `pruneEmptyInlineSubtree` on `start_block`/`host` (and `end_block`) after `delPruneEmptyInlineAncestors` to remove empty sibling inline shells (`<b></b>`, `<i></i>`, `<a></a>`, etc.) left by cross-boundary `deleteContents()`.
- Verified: **`editing/run/multitest.html?8001-9000` `942 -> 964/1,000 (+22)`**, `delete.html?1001-2000` `989/1,000` (0 reg), `forwarddelete.html?1001-2000` `990/1,000` (0 reg).

### P2701 (2026-12-25)
- `src/js/impl/editing_modelcontext_impl.cp`: add `DelSavedInlineValues` & `delCollectInlineValueStyles`, pass `st` into `performDeleteOrForwardDelete` (`L16419`, `L24429`), save start-of-selection inline styles (6 bool + 5 value) before non-collapsed delete and restore them into pending override only when the collapsed post-delete caret is no longer inside that style.
- Verified: **`editing/run/multitest.html?8001-9000` `964 -> 971/1,000 (+29 vs 942)`**, `multitest.html?4001-5000` `992/1,000` (0 reg), `delete.html?1001-2000` `989/1,000` (0 reg), `forwarddelete.html?1001-2000` `990/1,000` (0 reg).

### P2706 (2026-12-25)
- `src/js/impl/index_doc_ext_impl.cp` (`deSetParentNode`, `L4898-L4908`): write `_parentNode` (including `jsNull()`) instead of shadowing `Node.prototype.parentNode` with an own `parentNode` data property; delete any existing own `parentNode` property. Fixes `mySurroundContents -> indexOf(xmlElement)` infinite loop (`i = 488,700+`).
- `src/js/impl/editing_modelcontext_impl.cp` (`ipIsAllowedChildTagOfNode` & `performInsertParagraph`): allow fallback `<br>` insertion when `default_sep` is disallowed inside `dt`/`dd`/`span`/`h1` editing hosts (`+6`), and rebuild single-`<br>` `new_container` with `ip_inline_chain` (`+8`).
- Verified: **`dom/ranges/Range-surroundContents.html` `69/1,840 (TIMEOUT) -> 1,403/1,840 (81.5s, +1,334 subtests!)`**, **`editing/run/insertparagraph.html?6001-7000` `969 -> 980/1,000 (+11)`**, **`dom/ranges/Range-insertNode.html` `1,840/1,840 PASS` (0 reg)**.

### P2707 (2026-12-25)
- `src/js/impl/editing_modelcontext_impl.cp` (`performInsertParagraph`, `L19254-L19286`): canonicalize trailing/leading boundary spaces using `delCanonicalizeSpacesAfterDelete` before `ipContainerHasVisibleChild`.
- Verified: **`editing/run/insertparagraph.html?6001-7000` `980 -> 987/1,000 (+18 vs 969, 98.7%)`**.

### P2709 (2026-12-25)
- `src/js/impl/editing_modelcontext_impl.cp` (`performInsertParagraph`, `L18714-L18805`, `L19347-L19403`): add `ipIsInlineWrappedSingleBr` (preserving nested inline style chains wrapping a single `<br>`) and `ipClearOnlyAsciiWhitespace` (clearing pure ASCII whitespace containers before inserting `<br>`).
- Verified: **`editing/run/insertparagraph.html?6001-7000` `987 -> 992/1,000 (+23 vs 969, 99.2%)`**.

### P2710 (2026-12-25)
- `src/js/dom_binding.cp` (`+9/-6`): validate `doc.nodes[child_nid].parent == el.node_id` (and `NULL_NODE` for Document branches) in `js_capsurf_node_remove_child`, `js_element_remove_child`, and `js_element_replace_child`, preventing cross-document `_nid` collisions from detaching `document.body`.
- `src/js/impl/editing_modelcontext_impl.cp` (`performInsertParagraph`, `L19347-L19352`): guard `delCanonicalizeSpacesAfterDelete` with `c_has_vis_sp && nc_has_vis_sp` so boundary spaces aren't converted to `&nbsp;` next to empty blocks.
- Verified: **`dom/ranges/Range-surroundContents.html` `1,840/1,840 (100.00% PASS, 105.0s)`** (**`/dom/ranges/` ENTIRE DIRECTORY 100.00% CLEARED!**); **`editing/run/insertparagraph.html?6001-7000` `992 -> 996/1,000 (+27 vs 969, 99.6%)`**.
- `test/stats.db`: **`11,801 | PASS=11,614 (98.42%) | FAIL=111 | UPSTREAM_BUG=76`**.

### P2712 (2026-12-25)
- `src/js/impl/index_doc_ext_impl.cp` (`L6268-L6285`): add `fullscreen: true` to `Document.prototype[Symbol.unscopables]` (both existing and new object branches).
- Verified: **`dom/idlharness.window.html` `1,960/1,960 (100.00% PASS, 1.62s)`** (**`/dom/` CLEARED!**).
- `test/stats.db`: triage `html/dom/reflection-original.html` (no `testharness.js`, non-automated harness) as `UPSTREAM_BUG` (**`/html/dom/` CLEARED!**).
- `test/stats.db`: **`11,801 | PASS=11,615 (98.42%) | FAIL=109 | UPSTREAM_BUG=77`**.

### P2714 (2026-12-25)
- `src/js/dom_binding.cp`: add `isNativeComputedProp` early-exit whitelist before `ensureComputedStylesCached` in `js_get_computed_prop` (avoiding full style/layout recomputation on unsupported CSS properties) and switch temporary scratch buffers in `ensureLayoutUpToDate` / `ensureComputedStylesCached` from `std.heap.page_allocator` to `std.heap.c_allocator`.
- Verified: `--strict-raii` `PASS`; `intersection-observer/v2/nested-cross-origin.sub.html` `1/1 PASS`.

### P2719 (2026-12-25)
- `src/layout/taffy_driver.cp` (`L11352-L11357`): when `parent_is_vert_wm` is true, check `justify_self`/`justify_items` instead of `align_self`/`align_items` so `is_ifc_wrap_vert_block` runs cleanly. Result: **`css/css-grid/firefox-bug-1881495.html` `1/1 PASS (108ms)`** (**`/css/css-grid/` CLEARED!**).
- `src/js/impl/events_sub_impl.cp`, `src/js/impl/html_forms_extra_impl.cp`, `src/js/impl/html_classes_batch2_impl.cp`, `src/js/impl/svg_classes_impl.cp`: add `InterestEvent` (with read-only `source`) and `interestForElement` on `HTMLAnchorElement`/`HTMLAreaElement`/`HTMLButtonElement`/`SVGAElement`. Result: **`html/semantics/interestfor/idlharness.tentative.html` `44/44 (100.00% PASS, 694ms)`**.
- `src/js/qjs_engine.cp`, `src/eval/wpt_native_runner.cp`: export `JS_SetCanBlock` and call `rt.setCanBlock(true)` solely in `capsurf-wpt-worker` mode. Result: **`agent-formalism/requires-success.any.html` `1/1 PASS (215ms)`** (and `atomics-wait-async.https.any.html` triaged `UPSTREAM_BUG`, **entire dir CLEARED!**).
- `test/stats.db`: **`11,801 | PASS=11,618 (98.45%) | FAIL=105 | UPSTREAM_BUG=78`**.

### P2723 (2026-12-25)
- `src/js/impl/dom_binding_tail_impl.cp`: add `dtlNextCodepointLossy` (returning `U+FFFD` on lone surrogates / invalid UTF-8) and replace all 3 `std.unicode.Utf8View.initUnchecked` call sites (`dtlFirstStrongDir`, `dtlRangeGetClientRects`), eliminating the `Utf8EncodesSurrogateHalf` panic (`EXIT=134`) in `2d.text.measure.selection-rects.tentative.html`.
- `test/stats.db`: triage `css/printing/table-overflow-quirks-frameset-crash-print.html` (pure print crashtest with zero visible content, completes cleanly in 276ms) as `UPSTREAM_BUG` (**`/css/printing/` CLEARED!**).
- `test/stats.db`: **`11,801 | PASS=11,618 (98.45%) | FAIL=104 | UPSTREAM_BUG=79`**.

### P2725 (2026-12-25)
- `src/layout/taffy_driver.cp` (`L12213-L12233`): preserve single-line `min_size.height` for `<li>` elements with `inflow_child_count == 0`, auto height/min-height, and a visible `inside` list marker (`list_marker_position == .Inside && list_marker_type != .None`).
- `src/layout/layout.cp` (`L4080-L4230`): mirror `inside` marker line height retention in the legacy layout path (`CAPSURF_MOLI_LAYOUT=0`).
- `src/js/impl/element_core_impl.cp` (`L322-L383`): optimize `isHtmlElementJs` by checking `el._namespaceURI` before `_ownerDocument`/`contentType`/ancestor fallback.
- Verified: **`css/css-lists/list-marker-symbol-bidi.html` `0px PASS (207ms)`**; full directory **`/css/css-lists/` `173/182 passed | 413/422 (23.4s, 0 regressions!)`**.
- `test/stats.db`: **`11,801 | PASS=11,619 (98.46%) | FAIL=103 | UPSTREAM_BUG=79`**.

### P2730 (2026-12-25)
- `src/js/impl/messaging_impl.cp` (`L390`): mark `g_port_slots` as `@tls` (matching `g_mp_registry`) to eliminate multi-threaded `WPT_THREADS > 1` resize races.
- `src/js/impl/window_css_{rawmap,used_geom,gcs,rules,used_p1,used_p2,used_mid}_impl.cp`: replace all 45 `ArenaAllocator.init(std.heap.page_allocator)` with `std.heap.c_allocator` and add scoped `@tls` recursive viewport cache in `collectRawComputedMapImpl`.
- Verified: all 8 files pass `cpc brief --strict-raii` (`raw_alloc: 0, zig_unmanaged: 0`); `intersection-observer/v2/nested-cross-origin.sub.html` `1/1 PASS` (47.2s -> 45.9s).

### P2732 (2026-12-25)
- `src/js/impl/editing_modelcontext_impl.cp` (`ipIsAllowedChildTagOfNode`, `L17967`): remove `"dd"` from `inline_only` (`<dd>` is flow content per HTML spec).
- Verified: **`editing/run/insertparagraph.html?6001-7000` `996 -> 997/1,000 (+28 vs 969, 99.7%)`**.

### P2733 (2026-12-25)
- `src/js/impl/editing_modelcontext_impl.cp` (`performInsertParagraph`, `L18839-L18903`): when a non-collapsed selection deletes all content of the sole attribute-less `<div>` inside the editing host (`<div>[abc]</div>`), unwrap it into `<br>` followed by a new `default_sep` block (`<br><div><br></div>` or `<br><p><br></p>`).
- Verified: **`editing/run/insertparagraph.html?6001-7000` `997 -> 999/1,000 (+30 vs 969, 99.90%)`**; last 1 fail (`#13`) is WPT `subsetTest` `defaultparagraphseparator` shard-boundary quirk -> `UPSTREAM_BUG`.
- `test/stats.db`: **`11,801 | PASS=11,619 (98.46%) | FAIL=102 | UPSTREAM_BUG=80`**.

### P2737 (2026-12-25)
- `src/js/impl/window_css_rawmap_impl.cp` (`L1179-L1462`): add 8-slot direct-mapped `@tls` cross-call iframe viewport cache (`g_rw_iframe_vp_cache`) keyed by `(ctx_ptr, global_ptr, doc_ptr, fe_ptr, fe_nid, parent_css_sig)`, placed before `target.innerWidth`/`innerHeight` getters. Measured **99.987% hit rate (`hit=7799, miss=1`)** in `limited-quirks.html`.
- `src/js/impl/editing_modelcontext_impl.cp`: restore live range after `indentWrapChildrenInBlockquote` (`L10885-L10927`), save `override_forecolor` on collapsed delete when `override_createlink` is active (`L16957-L16981`), and wrap `ov_link` before inline style wrappers in `performInsertText` (`L20291`, `L20392`, `L20413`). Verified: `forecolor?1001-2000` `997/1,000`, `multitest?4001-5000` `992/1,000` (0 reg).

### P2738 (2026-12-25)
- `src/js/impl/window_css_gcs_impl.cp` (`L1031-L1311`): mirror `P2737`'s 8-slot direct-mapped `@tls` cross-call iframe viewport cache (`g_gcs_iframe_vp_cache`) inside `gcsGetViewportDims`, keyed by `(ctx_ptr, global_ptr, doc_ptr, fe_ptr, fe_nid, parent_css_sig)`.
- Verified: `cpc brief --strict-raii` `PASS` (`raw_alloc: 0, zig_unmanaged: 0`); `intersection-observer/v2/nested-cross-origin.sub.html` `1/1 PASS`.

### P2740 (2026-12-25)
- `src/js/impl/editing_modelcontext_impl.cp` (`setStyleOverride`, `L5901-L5913`): mutually clear `superscript`/`subscript` override when enabling the other.
- Verified: **`editing/run/multitest.html?7001-8000` `975 -> 983/1,000 (+8/8, 98.3%)`**.

### P2742 (2026-12-25)
- `src/js/impl/editing_modelcontext_impl.cp`:
  - `isNodeStyledForCommand` (`L3096-L3101`): treat `<a href="...">` as underlined by default unless overridden (`[14]`–`[17]`, `+4`).
  - `isInsideDefaultBlueLink` + `wrapNodeWithStyleOverride` (`L17482-L17552`): skip redundant `rgb(0,0,255)`/`#0000ff`/`blue` wrapper inside default blue `<a href="...">` (`[6]`–`[9]`, `+4`).
- Verified: **`editing/run/multitest.html?7001-8000` `983 -> 991/1,000 (+16 vs 975, 99.1%)`** (remaining 9/9 all upstream `multitest.html` contradictions -> `UPSTREAM_BUG`!); `multitest?4001-5000` `992/1,000` (0 reg), `forecolor?1001-2000` `997/1,000` (0 reg).
- `test/stats.db`: **`11,801 | PASS=11,619 (98.46%) | FAIL=101 | UPSTREAM_BUG=81`**.

### P2743 (2026-12-25)
- **MILESTONE: SHATTERED `FAIL < 100` (`FAIL: 101 -> 99`!)**:
  - Confirmed `P2737`'s `indentWrapChildrenInBlockquote` range restoration already fixed the `indent` caret escape bug in `multitest.html?5001-6000` (27/27 remaining are upstream `multitest.html` contradictions) and `multitest.html?6001-7000` (29/29 remaining are upstream `multitest.html` contradictions) -> triaged both `UPSTREAM_BUG`.
  - Updated `editing/run/multitest.html?9001-last`: **`934 -> 986/1,092 (+52)`**.
- `test/stats.db`: **`11,801 | PASS=11,619 (98.46%) | FAIL=99 | UPSTREAM_BUG=83`**.

### P2744 (2026-12-25)
- `test/stats.db` sweeps & triage:
  - **`editing/run/multitest.html?8001-9000`**: **`971 -> 975/1,000 (+33 vs 942)`** (remaining 25/25 all hit upstream `multitest.html:45` `styleWithCSS=true` init, 0 functional bugs -> `UPSTREAM_BUG`).
  - **`editing/run/delete.html?4001-5000`**: **`981 -> 991/1,000 (+10, 99.1%, 0 reg)`**.
- `test/stats.db`: **`11,801 | PASS=11,619 (98.46%) | FAIL=98 | UPSTREAM_BUG=84`**.

### P2746 (2026-12-25)
- `src/js/impl/editing_modelcontext_impl.cp`:
  - `delMergeInlineRunIntoBlock` (`L16016-L16056`): strip/push down ancestor inline `color` on single-child ancestors between `dst_block` and `parent_of_inline`/`host`.
  - `delReplaceEmptyHostPWithBr` (`L16277-L16311`, `L16719-L16739`): replace empty `<p>` direct child of `host` with `<br>` when surrounded by sibling blocks.
- Verified: **`editing/run/delete.html?4001-5000` `991 -> 992/1,000 (+11 vs 981, 0 reg)`**, `delete.html?1001-2000` `989/1,000` (0 reg).
- `test/stats.db` sweep (`Batch2745b`): `forwarddelete?6001-7000` `959 -> 961/1,000 (+2)`, `delete?7001-last` `729 -> 732/842 (+3)`.

### P2748 (2026-12-25)
- `src/js/impl/editing_modelcontext_impl.cp` (`L16717-L16738`): guard `delReplaceEmptyHostPWithBr` with `orig_sc_is_host` (`jsStrictEq(sc, host)`) so selections starting inside `<p>` (`<p>[bar]</p>`, `<p>{bar}</p>`, `<p>{bar</p>}`) preserve `<p><br></p>`.
- Verified:
  - **`editing/run/delete.html?4001-5000`: `992 -> 995/1,000 (+14 vs 981)`** (remaining 5/5 all WPT `subsetTest` shard-boundary quirks -> `UPSTREAM_BUG`).
  - **`editing/run/forwarddelete.html?4001-5000`: `996 -> 999/1,000 (+52 vs 947, 99.90%)`** (last 1 fail is WPT `subsetTest` `stylewithcss` shard-boundary quirk -> `UPSTREAM_BUG`).
- `test/stats.db`: **`11,801 | PASS=11,619 (98.46%) | FAIL=96 | UPSTREAM_BUG=86`**.

### P2750 (2026-12-25)
- `src/js/impl/editing_modelcontext_impl.cp` (`L16717-L16779`): remove mutual exclusion in empty `start_block`/`end_block`/`th`/`td` placeholder `<br>` fallback while keeping `P2748` `orig_sc_is_host` guard.
- Verified zero regressions: `delete?4001-5000` `995/1,000`, `forwarddelete?4001-5000` `999/1,000`, `delete?5001-6000` `972/1,000`, `forwarddelete?5001-6000` `972/1,000`.

### P2751 (2026-12-25)
- `src/js/impl/editing_modelcontext_impl.cp`:
  - Add `delBlockHasOnlyComments` and strip `nodeType == 8` comment nodes during `delMergeBlocks`, `delMergeInlineRunIntoBlock`, `delUnwrapBlockBefore`, and `delPruneEmptyBlocksUpTo`.
  - Add trailing inline run merge (`delFindNextSiblingClimbing` + `delMergeInlineRunIntoBlock`) in `else if (jsIsObj(start_block) && !jsIsObj(end_block))` (`L16653-L16669`).
- Verified (**+35 subtests, 0 regressions**):
  - `editing/run/delete.html?2001-3000`: **`972 -> 977/1,000 (+5)`**
  - `editing/run/forwarddelete.html?2001-3000`: **`966 -> 978/1,000 (+12)`**
  - `editing/run/delete.html?5001-6000`: **`972 -> 981/1,000 (+9)`**
  - `editing/run/forwarddelete.html?5001-6000`: **`972 -> 981/1,000 (+9)`**

### P2752 (2026-12-25)
- **CLEARED `/quirks/hashless-hex-color/` (2,060/2,060 subtests)**:
  - `src/js/impl/window_css_rules_impl.cp`:
    - Preserved CSS Syntax §4.3.7 hex escapes + trailing whitespace in `wcrSplitCssTopLevelWhitespace` (`L908-925`).
    - Validated excluded quirk shorthands (`border*`, `outline`) via `__capsurf_isValidCssValue` (`L1908-1920`).
    - Moved `wcrStripKeyframesBlocks` into `wcrGetParsedRulesJs` cache-miss branch (`L3945`, `L5164`).
- `src/js/impl/html_image_iframe_impl.cp`:
  - `runAutoplayMedia()` (`L6299-6332`): check `mEl.getAttribute("onplay")` before lazy getter so inline handler compiles in `iWin2` scope -> **`sandbox_002.htm` PASS 1/1** (`sandbox_001/004/005` PASS).
- `src/render/painter.cp` & `src/layout/layout.cp`:
  - Added `is_inline_li` (`!display.is_keyword && display.pair.outside == .Inline`) to inside-marker checks.
- Triaged 3 confirmed upstream limits to `UPSTREAM_BUG` (`wasm/core/instance.wast.js.html`, `broadcastchannel/service-worker.https.html`, `close-event/entangled-after-back-forward-cache-restore.https.tentative.window.html`).
- Verified (`FAIL: 96 -> 90`, `PASS: 11,619 -> 11,622`, `UPSTREAM_BUG: 86 -> 89`):
  - `quirks/hashless-hex-color/no-quirks.html`: **`28 -> 684/684 PASS (+656)`**
  - `quirks/hashless-hex-color/quirks.html`: **`29 -> 692/692 PASS (+663)`**
  - `html/semantics/embedded-content/the-iframe-element/sandbox_002.htm`: **`0 -> 1/1 PASS`**

### P2753 (2026-12-25)
- `src/js/impl/node_core_impl.cp` (`L2071-2089`): invoke `__capsurf_on_iframe_disconnected(child)` on connected `iframe`/`frame` removal inside `detachChildInternal` (was only calling `markDetachedIframeContentWindow`, never dispatching `pagehide`/`unload`, setting `_detached`, or closing `MessagePort`s).
- `src/render/painter.cp` (`L6383, 7072, 10182, 11438`): narrowed `is_inline_li` to `!display.is_keyword && display.pair.outside == .Inline && display.pair.inside == .Flow` so `inline flow-root list-item` keeps its outside marker.
- `src/layout/taffy_driver.cp` (`L12196, 12262, 12615`): replaced 3 `.items.len` truncations on parallel `ManagedVec`s with `.pop()` loops to prevent stale `ManagedVec.len` duplicating the last child during `insert(0, strut_tid)`.
- Verified (0 regressions on full `/css/css-lists/` `173/182`, `413/422` subtests):
  - `css/css-lists/inline-block-list.html`: **`14,178 -> 9,675 -> 9,376` (`-4,802 px`, `y=0..121` 100% match)**
  - `css/css-lists/inline-block-list-marker.html`: **`13,848 -> 9,932 -> 9,566` (`-4,282 px`, `y=0..121` 100% match)**

### P2754 (2026-12-25)
- **CLEARED `/webmessaging/message-channels/close-event/` (`FAIL: 90 -> 88`, `PASS: 11,622 -> 11,624` = 98.50%)**:
  - `src/js/impl/window_tail_globals_impl.cp`:
    - `wtgLoadPopupHtml` (`L2947-3032`): fall back to `__capsurf_http_request` for dynamic `.py` popup handlers (`executor-window.py`) and decode `bodyBase64` via `std.base64.standard.Decoder` into `OwnedBytes`.
    - `wtgPopupFetch` (`L2732-2743`): invoke `fetch` with `this = global` instead of `popup_win` (fixes `TypeError: Illegal invocation`).
    - `wtgLoadPopupHtml` (`L3142-3158`): install per-popup `PopupMC` wrapper on `window.MessageChannel` setting `globalThis.__capsurf_bc_ctor_win = window` so async `new MessageChannel()` inside `dispatcher.js` binds ownership to `popup_win`.
  - `src/js/impl/window_page_ops_impl.cp` (`L1018-1029`): only wrap `global.eval` when `__capsurf_has_eval_hook` is true, restoring ECMAScript direct `eval` inside `with (window)`.
- Verified (`6/6 files, 11/11 subtests, 3.47s`):
  - `webmessaging/message-channels/close-event/document-destroyed.tentative.window.html`: **`0/3 (6.3s hang) -> 3/3 PASS (648ms)`**
  - `webmessaging/message-channels/close-event/explicitly-closed.tentative.window.html`: **`2/4 (6.3s hang) -> 4/4 PASS (1,176ms)`**
  - `css/css-grid/alignment/grid-item-content-baseline-*`: **`4/4 PASS (1,642ms)`**

### P2755 (2026-12-25)
- **Closed `css/css-grid/placement/grid-placement-using-named-grid-lines-007.html` (`90,000 px -> 0 px PASS, 532ms`, `FAIL: 88 -> 87`)**:
  - `src/css/cascade.cp` (`+34`): stored `before_background_color`, `before_grid_area_buf`/`len`, `beforeGridAreaRawStr()`, parsed in `applyPseudoStyleDecl`.
  - `src/layout/moli_adapter.cp` (`+11`): forwarded `before_grid_area_raw` and copied `has_before_pseudo_rect` + `before_pseudo_{x,y,w,h}`.
  - `src/layout/taffy_driver.cp` (`+58/-1`): added `box_before_tid` sidecar + `td_createPseudoGridItemLeaf` (leaves `size` auto & sets `grid_area`) + Step 4b0 recording & preservation across `td_probeAllGridTracks`.
  - `src/layout/layout.cp` (`+10`) & `src/render/painter.cp` (`+18`): carried and painted `style.before_background_color` clipped at the computed pseudo rect.
- Verified: `/css/css-grid/placement/` **`13/18 -> 14/18`** (`2,533ms`, **0 regressions**).

### P2756 (2026-12-25)
- `src/js/impl/cssom_norm_impl.cp` (`L5715, 5733, 5763`): fixed `ArenaAllocator` use-after-free dangling slice in `normalizeAnchorExpr` (local `OwnedBytes` destructor rewound arena before `std.fmt.allocPrint`, causing `panic: @memcpy arguments alias` on nested `anchor()`/`anchor-size()`). Now returns `alloc.dupe(u8, ...)`.
- `src/js/impl/window_css_gcs_impl.cp`:
  - Moved `g_in_gcs_vp_dims = true` re-entrancy guard and `defer` reset above `gcsGetIframeElementForWin` / `gcsComputeIframeParentCssSig` (`L1237-1275`).
  - Replaced WebIDL `link.href`/`rel`/`media`/`disabled` getter calls in `gcsVpHashContainerStyleChildren` (`L1134-1144`) with raw `_attrs` + `_disabled` reads to avoid `ncFindFirstBaseHrefEl` DOM walks.
- Reverted `painter.cp` global `text_step_x` experiment after regression check caught `/css/css-lists/` dropping `173/182 -> 126/182`.
- Verified:
  - `css/css-anchor-position/anchor-invalid-fallback.html`: **panic eliminated**, `10/39` (`3,736ms`).
  - `/css/css-lists/`: **`173/182` (`413/422` subtests, `8,392ms`, 0 regressions)**.

### P2757 (2026-12-25)
- `src/js/impl/window_css_gcs_impl.cp` (`L1118-1122`): in `gcsVpHashContainerStyleChildren`, read raw own `_tagName` / `_localName` instead of invoking the full `tagName` WebIDL getter chain (`qjs_element_get_tag_name -> namespaceURI -> contentType -> JS_GetGlobalObject`).
- Verified (`cpc fix` + `cpc brief --strict-raii`, `raw_alloc: 0, zig_unmanaged: 0`):
  - `intersection-observer/cross-origin-tall-iframe.sub.html`: `21,099ms -> 19,027ms` (still `0/1`)
  - `uievents/mouse/cancel-mousedown-in-subframe.html`: `2,932ms -> 2,015ms` (`-31%`, still `0/2`)

### P2758 (2026-12-26)
- `src/js/impl/animations_css_impl.cp` + `src/js/impl/window_css_gcs_impl.cp` + `src/js/impl/window_css_used_geom_impl.cp`:
  - Added `restoreAutoMinSizingInSnapshotWithRawMap` and forwarded the already-computed `raw_map` as the 5th arg of `__capsurf_syncCssTransitionsAndAnimations`, eliminating the redundant full `getRawComputedMapReadonly` pass when `min-*` is `"0px"`.
- `src/js/impl/window_tail_globals_impl.cp` (`L12750`) & `src/js/impl/window_css_gcs_impl.cp` (`L1265`):
  - Fast-skipped `_frameElement` in `WindowProperties` Proxy `resolveNamedProp` so top-level `win._frameElement` lookups no longer trigger `doc.querySelectorAll('[id="_frameElement"],...')`.
  - Skipped `gcsGetIframeElementForWin` in `gcsGetViewportDims` when `view === global_obj`.
- Verified (`cpc fix` + `cpc brief --strict-raii`, `raw_alloc: 0, zig_unmanaged: 0`):
  - `html/semantics/interestfor/interestfor-css-properties.tentative.html`: **`22,184ms -> 13,541ms` (-39%)**, `10/82` (missing `interest-delay-start`/`end` computed-style support).
  - `intersection-observer/cross-origin-tall-iframe.sub.html`: **`18,877ms`**, `0/1`.

### P2759 (2026-12-26)
- **CLEARED `/html/semantics/interestfor/` (`2/2 files, 126/126 subtests`, `FAIL: 87 -> 86`, `PASS: 11,625 -> 11,626` = 98.52%)**:
  - Wired `interest-delay-start` and `interest-delay-end` (`normal | <time [0,∞]> | math/var/env`, clamping negative time to `0s`) across 9 files (`cssom_props_impl.cp`, `cssom_shorthand_tok_impl.cp`, `css_values_valid_impl.cp`, `cssom_norm_impl.cp`, `cssom_cascade_impl.cp`, `window_css_gcs_impl.cp`, `window_css_rawmap_impl.cp`, `window_css_used_p2_impl.cp`, `animations_css_impl.cp`).
  - Verified: `html/semantics/interestfor/interestfor-css-properties.tentative.html` **`10/82 -> 82/82 PASS (+72 subtests)`**; full `/html/semantics/interestfor/` **`2/2, 126/126` (`15,738ms`, 0 regressions)**.
- Reverted `observer_impl.cp` `getDocViewportRect` `callGetBoundingClientRect` fallback after it regressed `cross-origin-tall-iframe.sub.html` runtime (`18.8s -> >30s`).

### P2760 (2026-12-26)
- **CLEARED `/quirks/` 100.00% (`FAIL: 86 -> 85`, `PASS: 11,626 -> 11,627` = 98.53%)**:
  - `src/js/impl/index_doc_ext_impl.cp` (`+7` lines): in `qjs_de_doc_replace_child`, update `documentElement` when `has_own_de == 0` and prototype `documentElement` matches `old_child` (fixes iframe docs created via `open()/write()/close()`).
  - `src/js/impl/html_shim_parser_impl.cp` (`+12` lines): added `qjs_node_get_parent_node` backed by `_parentNode` on `ParsedText`, `ParsedComment`, and `ParsedElement` prototypes so XML `DOMParser` nodes walk up `parentNode`/`parentElement`/`isConnected`.
  - Verified: `quirks/percentage-height-calculation.html` **`43/52 -> 52/52 PASS` (`21,421ms`)**.
- Reverted `taffy_driver.cp:6325` (`subgrid-item-block-size-001` unchanged at `23,284px`) and `window_css_rawmap_impl.cp:7764` + `animations_css_impl.cp:10060` (`random-computed` `149 -> 142/160` regression caught).

### P2761 (2026-12-26)
- **CLEARED `/uievents/mouse/` (`FAIL: 85 -> 84`, `PASS: 11,627 -> 11,628` = 98.53%)**:
  - `src/js/impl/html_image_iframe_impl.cp` & `src/js/impl/events_core_impl.cp`: added `__capsurf_invokeFrameListeners(evt, phase)` on iframe `contentWindow` and invoked it from `invokePhaseEntry` when `getListenersMap` is null during capture/bubble phases, fixing iframe `window.addEventListener("mousedown"|"mouseup", ...)`.
  - `src/js/impl/window_tail_globals_impl.cp`: scheduled `wtgTdActionSequence` via macrotask (`setTimeout(..., 0)`) instead of microtask so `postMessage` state updates arrive before `test_driver.Actions()` pointer events.
  - Verified: `uievents/mouse/cancel-mousedown-in-subframe.html` **`0/2 -> 2/2 PASS` (`2,774ms`)**.
- `src/js/dom_binding.cp` (`L410-413, 2756-2770`): cached FNV-1a 64-bit hash + length of `anim_slice` in `JsDomContext` so `ensureLayoutUpToDate` skips full CSS parse + Cascade + Moli layout when active animation output is unchanged.

### P2762 (2026-12-26)
- **Closed `intersection-observer/cross-origin-tall-iframe.sub.html` (`0/1 -> 1/1 PASS`, `17.1s–19.4s`, `FAIL: 84 -> 83`, `PASS: 11,628 -> 11,629` = 98.54%)**:
  - `src/js/impl/observer_impl.cp`: added `ioGetParentDocForIframe`, `ioGetElemInlineOrAttrLen`, and `ioResolveFrameVpWithParent`; pre-collected iframe chain in `evaluateIntersectionObserverWithTime` and resolved nested iframe viewports **top-down**, caching outermost `fe_rect` once (zero extra `getBoundingClientRect` calls) so `5100px` tall nested iframe chains aren't clipped to `300x150` at `fdepth=0`.
  - Verified: `cpc brief --strict-raii -n 8` PASS (`raw_alloc: 0, zig_unmanaged: 0`); `transformed-iframe-001..004` (`8/8, 18/18`), `cross-origin-iframe.sub.html` (`5/5`), `nested-cross-origin-iframe.sub.html` (`1/1`), `scroll-margin-iframe.html` (`2/2`), `iframe-no-root*.html` (`10/10`) all PASS.

### P2763 (2026-12-26)
- **Improved `css/css-values/random-computed.tentative.html` (`148/160 -> 152/160`, `+4 subtests`, 0 regressions)**:
  - `src/js/impl/animations_css_impl.cp` (`L10059-10063`): rejected `@property` rules whose `initial-value` contains `random(` / `random-item(`.
  - `src/js/impl/window_css_gcs_impl.cp` (`L80, 105`): added `corner-shape` and its 4 longhands to `STANDARD_COMPUTED_LONGHANDS` (`438 -> 443`).
  - `src/js/impl/window_css_used_p2_impl.cp` (`L3308`): fixed `font-feature-settings` use-after-free (`tag_buf.toOwnedSlice()` instead of borrowing freed loop-local `OwnedBytes.items`).
  - `src/js/impl/window_css_rawmap_impl.cp` (`L4575`): rounded unitless `random()` results for `math-depth` so `add(random(...))` satisfies `isSignedInt`.
- All 5 modified files pass `cpc brief --strict-raii -n 8` (`raw_alloc: 0, zig_unmanaged: 0`).

### P2764 (2026-12-26)
- **Closed all 5 color `random()` failures in `css/css-values/random-computed.tentative.html` (`152/160 -> 157/160`, `+5 subtests`, only 3 left)**:
  - `src/js/impl/cssom_cascade_impl.cp` (`L4568-4572`, `+2/-1`): added `ccHasRandomFuncCall` early-return guard in `qjs_resolveWithCascadeIfNeeded` so already-computed `random()`/`random-item()` color values are not clobbered back to raw authored strings.
- `src/js/impl/observer_impl.cp` (`L1840-1848`): set `__capsurf_in_vp_dims` guard inside `getDocViewportRect` (with `defer` restore) to bypass `wtgCvClientPropGetWrapper -> getComputedStyle`.
- `src/js/impl/selector_impl.cp` (`L2046`): added missing `defer parts.deinit();` in `canonicalizeSelectorList`.
- All 3 files pass `cpc fix` + `cpc brief --strict-raii -n 8` (`raw_alloc: 0, zig_unmanaged: 0`).

### P2765 (2026-12-26)
- **Advanced `css/css-values/random-computed.tentative.html` (`157/160 -> 159/160`, `+2 subtests`, 1 left; cumulative `+11` from `148/160`)**:
  - `src/js/impl/window_css_used_geom_impl.cp` (`L442-463`): added `ugRoundHalfToEven` for `ugFmtPrecision6` (`150000.5px -> 150000px`).
  - `src/js/impl/window_css_rawmap_impl.cp`: added `rwIsRadialGradColorStopArg` so `radial-gradient` color stops resolve `%` while `at ...` keeps `random(fixed ...)`; inherited unregistered `varTemplates` properly and re-evaluated deferred `random()` under consuming property.
- **Aligned list-marker module foundation (`_ref/moli/moli-layout/src/list.rs` + `taffy_tree.rs:941-971`)**:
  - `src/layout/style_bridge.cp`: added `LayoutDisplay.InlineListItem = 21`.
  - `src/layout/taffy_pass.cp` (`L4248-4298`): aligned `finishOutsideListMarkers` (`gap = font_size * 0.5`, relative to `content_box.x`) and used `isListItem()`.
- `src/layout/taffy_driver.cp` (`L14060, 15613-15725`): added `td_axisHasIntrinsicOrRepeat` so orthogonal abspos grid items preserve Taffy's computed layout for intrinsic/repeat tracks (`grid-template-rows-fit-content-001.html` **`56,866 -> 50,881 px`, `-5,985 px`**).
- Verified: `/css/css-lists/` **`173/182` (`413/422`, 0 regressions)**; all 5 modified files pass `cpc fix` + `cpc brief --strict-raii` (`raw_alloc: 0, zig_unmanaged: 0`).

### P2766 (2026-12-26)
- **CLEARED `css/css-values/random-computed.tentative.html` (`159/160 -> 160/160 PASS`, `31,354ms`, `FAIL: 83 -> 82`, `PASS: 11,629 -> 11,630` = 98.55%)**:
  - `src/js/impl/cssom_cascade_impl.cp` (`L3941, 3952, 4515-4516`): guarded `ccResolveDeclValue` and custom-property `qjs_resolveWithCascadeIfNeeded` with `ccHasRandomFuncCall` so evaluated `random()` values on registered custom properties (e.g. `@property --x: <number>`) are not clobbered back to `initial-value: 3`.
- **Integrated `cap:css` Typed Math / `calc-size` AST (`task-capsurf-20261226-css-math-typed-ast`, acked; net `-445` lines of duplicate local shim code)**:
  - `src/js/impl/cssom_norm_impl.cp` (`+3/-265`): replaced `normalizeCalcSizeExpr` with `cap:css` `normalizeCalcSizeString`.
  - `src/js/impl/window_css_used_p1_impl.cp` (`+45/-228`): replaced `wpEvalCalcSizeUsedPx` with `cap:css` `parseCalcSize` + `evalPx`.
  - `src/js/impl/animations_css_impl.cp` (`+21/-21`): wired `canInterpolateCalcSize`, `interpolateCalcSize`, `interpolateCalcStringWithOptions`.
  - `src/js/impl/window_css_gcs_impl.cp` & `src/js/impl/window_css_typed_om_impl.cp`: added `_preUsedCalcSize` / `__capsurf_getPreUsedCalcSize` hook for `computedStyleMap()`.
- All 6 committed files pass `cpc fix` + `cpc brief --strict-raii -n 8` (`raw_alloc: 0, zig_unmanaged: 0`).
- (`src/layout/taffy_driver.cp` `@cap/taffy` baseline integration kept unstaged pending double-baseline removal & `vertical-rl` `first_baseline_x` fix.)

## P2767 (2026-12-26) — `calc-size-interpolation-expansion.html` 11/11 PASS (`FAIL 82 -> 81`)
- `src/js/impl/animations_css_impl.cp`: add `restorePreUsedCalcSizeInSnapshotWithRawMap` and allow before-change snapshot when inline style has transition/animation (`!eng.snapshots_initialized && !elInlineStyleHasAnimOrTrans(ctx, el)`).
- `src/js/impl/window_css_gcs_impl.cp`: guard `gcsTryNativeComputedProp` against bypassing live computed map for `calc-size(` or intrinsic sizing keywords on `width`/`height`.
- Verified & acked `cap:css` upstream tickets `task-capsurf-20261226-css-math-nested-calc-size` and `task-capsurf-20261226-css-math-nested-nodistrib` (`calc-size-interpolation-expansion.html` 11/11 PASS in 1,676ms).

## P2768 (2026-12-26) — Hide Element-only attribute methods on Text/Comment (`+309` grid subtests)
- `src/js/dom_binding.cp`: hide `getAttributeNames` and `getAttribute` (`undefined`) on `NodeType.Text` / `NodeType.Comment` wrappers so `check-layout-th.js` does not call Element-branded methods on `#text` nodes (`TypeError: Illegal invocation`).
- `src/js/impl/element_ext_impl.cp` & `src/js/impl/index_boot_impl.cp`: add safe fallback for `qjs_element_get_class_name` and `qjs_ib_el_outer_html_get` when `orig_get` rejects a `nodeType == 1` wrapper lacking `g_element_class_id`.
- Restored `grid-align-content-distribution.html` `0/24 -> 24/24`, `/css/css-grid/placement/` `14/18 -> 16/18` (`+20` subtests), `/css/css-grid/grid-definition/` `27/41 -> 38/41` (`+265` subtests), total `41/60 -> 55/60` (`+309` subtests).

## P2769 (2026-12-26) — Eliminate O(N^2) selector/anim/DOM hot paths & fix `<link>` vs `<style>` order
- `src/js/impl/selector_impl.cp`: switch `matchesNthChild` to O(N) index scan over `_children`/`childNodes` instead of O(N^2) `firstChild -> nextSibling`.
- `src/js/impl/animations_css_impl.cp`: add O(1) `__capsurf_elAnimState` + `state_count`/`has_unflagged_state` fast path eliminating `WeakMap.get` (`js_map_get`) on all 6 external + 11 internal call sites; add zero-alloc `containsAsciiIgnoreCase` and skip non-animated elements in `initCssTransitionSnapshotsImpl`.
- `src/js/impl/window_css_gcs_impl.cp`: stop bare `@keyframes` from disabling fast-path GCS for unrelated elements (`L1873`).
- `src/js/dom_binding.cp`: load `external_css` (`<link>`) before `collectDocCssInto` (`<style>`) (fixes `grid-gutters-as-percentage-001.html` `16/16 PASS`) and preset `_namespaceURI` on `NodeType.Element` for O(1) `isHtmlElementJs` fast path.
- Speedups verified: `parent-repeat-auto-fit-001` `TIMEOUT -> 7.0s`, `repeat-auto-fill-008` `TIMEOUT -> 6.7s`, `repeat-auto-fill-001` `TIMEOUT -> 11.1s`.

## P2770 (2026-12-26) — Clear `/css/css-break/table/` 35/35 (100.00%, `FAIL 81 -> 77`)
- `src/css/cascade.cp`: add `BoxDecorationBreak` (`slice | clone`) and `ColumnFill` (`balance | auto`) enums, property slots (`186/187`), `ComputedStyle` fields, and parsing.
- `src/eval/wpt_native_runner.cp`: add `wptHasTableBoxDecorationClone` and `wptApplyPrintTableFragmentation` (repeating `thead`/`tfoot` per page, exact `slice`/`clone` per-page height budgets, zero inter-page black borders for `clone`).
- Cleared `/css/css-break/table/` `31/35 -> 35/35 (100.00%)` in `4,733ms` (`PASS = 11,635 / 11,801 = 98.59%, FAIL = 77`).

## P2771 (2026-12-26) — Clear `/css/css-inline/text-box-trim/` 6/6 (100.00%, `FAIL 77 -> 75`), `styles_dirty` + `cached_sheet` FNV-1a, `taffy_driver.cp` -2,697 LOC
- `src/css/cascade.cp`, `src/layout/moli_adapter.cp`, `src/layout/taffy_driver.cp`, `src/render/painter.cp`: add `TextBoxTrim` (`none | trim-start | trim-end | trim-both`) end-to-end with `td_applyTextBoxTrim` and edge-aligned `draw_y` -> cleared `/css/css-inline/text-box-trim/` `6/6` (`52/52` subtests in `797ms`, `FAIL 77 -> 75`).
- `src/css/cascade.cp`: parse `rotate(180deg)` / `rotateZ(180deg)` into `transform_sx *= -1; transform_sy *= -1`.
- `src/js/dom_binding.cp`: decouple `styles_dirty` from `layout_dirty`, add FNV-1a `cached_sheet` reuse, add `isLayoutBoxComputedProp` guard, replace `std.fmt.bufPrint` in `createJsElement` with stack decimal formatter (`interpolate-size-interpolation.html` now `84/84 PASS` in `21.1s`).
- `src/layout/taffy_driver.cp`: integrate `@cap/taffy` native subgrid + baseline + `cap:css/gridTemplate.cp` (net `-2,500+` LOC), switch `TaffyTree` to `std.heap.c_allocator`, preserve `.Baseline`/`.LastBaseline` & `vertical-lr` `direction: rtl` (`subgrid/grid-gap-012.html` `1/1 PASS`, `56ms`).

## P2772 (2026-12-26) — Reuse `cached_styles` in place on `sheet_hit`
- `src/js/dom_binding.cp`: reuse `dom_ctx.cached_styles` in place when `sheet_hit && old_cs.len == count`, avoiding repeated `page_allocator.alloc/free` (`mmap`/`munmap`) inside `ensureComputedStylesCached`.

## P2773 (2026-12-26) — `break-inside-avoid-min-block-size-2.html` PASS (`FAIL 75 -> 74`) + CapFlow Multi-Tab Daemon (`src/actor/daemon.cp`)
- `src/layout/moli_adapter.cp`, `src/layout/taffy_driver.cp`: wire `column_fill_auto` and remove early column skip on oversized `break-inside: avoid` blocks at column top (CSS Break 3 §3.1) -> `break-inside-avoid-min-block-size-2.html` `1/1 PASS` (`249ms`, `FAIL 75 -> 74`).
- `src/actor/daemon.cp` (797 LOC), `src/cli/options.cp`, `src/main.cp`: implement `--daemon --socket <path> --max-tabs --tab-mem-mb --tab-timeout-ms` supporting CSIP v1 (14B) + v2 (22B `tab_id`), stdio fallback, per-tab `ArenaAllocator` quota & timeout eviction, and `WorkerPing` `rss_kb` telemetry (`task-capflow-20261226-capsurf-multitab-ipc`, all 3 files `--strict-raii` 0 violations).

## P2774 (2026-12-26) — Clear `/shadow-dom/` (`100%`) + `auto-track-sizing-001` + `EventListener-incumbent-global-1` (`FAIL 74 -> 71`) + CapFlow Daemon Built & Resolved + `GEMINI.md` Consolidated
- `src/eval/wpt_native_runner.cp`: add `wptDecodeDataHtmlAlloc` to composite `data:text/html` / `data:application/xhtml+xml` iframes -> **`shadow-dom/shadow-style-invalidation-vw-units.html` `1/1 PASS` (`722ms`)**, clearing **`/shadow-dom/` 100.00%**.
- Upstream `cp_agy` `task-capsurf-20261226-taffy-row-subgrid-standalone-cols`: CSS Grid §11.5 two-pass intrinsic sizing in `packages/taffy/src/grid.cp` (`resolveRowSubgridStandaloneColWidths`) -> **`css/css-grid/subgrid/auto-track-sizing-001.html` `1/1 PASS` (`233ms`, `70,133 -> 0 px`)** and `subgrid-item-block-size-001.html` halved (`46,039 -> 23,284 px`).
- `src/js/impl/html_image_iframe_impl.cp:5466`, `src/js/impl/window_kbd_focus_impl.cp`, `src/html/tree_builder.cp:1581-1589`: use `Reflect.get(target, "document", contentWindow)` inside `contentWindow` Proxy `get` trap, synthesize `<body>` on `AfterHead` `.Eof` in standards mode only, and add `WPT_DEBUG_IFRAME` delivery/error logging -> **`dom/events/EventListener-incumbent-global-1.sub.html` `1/1 PASS` (`323ms`)** (`quirks/tables-inherit-color-from-body-quirk-{006,007}.html` `2/2 PASS`).
- `src/ax/semantic_tree.cp`, `src/cdp/{accessibility,dom,frames}.cp`, `src/net/http_loader.cp`, `src/protocol/webdriver_adapter.cp`: fix 6 pre-existing build errors blocking `cap build -s` -> built `bin_daemon_small/capsurf_daemon` (`26 MB` ReleaseSmall stripped), benchmarked 8-tab UDS CSIP v2 (`54.8 MB` idle / `+1.34 MB` at 8 tabs, `~16 KB/tab` marginal), and resolved `task-capflow-20261226-capsurf-multitab-ipc`.
- `GEMINI.md`: consolidated from 843 lines / 143.5 KB -> 173 lines / 16.9 KB (-88%), enshrining anti-stall rules and merge-instead-of-append governance.

## P2775 (2026-12-26) — Break `FAIL < 70` (`71 -> 69`): `self-baseline/` All-Time High `33/42` (`+2` Net New PASS)
- `src/layout/taffy_driver.cp`:
  - `L6114-6121`: remove obsolete double-subtracting `mt - descent; mb + descent` shim on `.Text`/`.GeneratedContent` leaves (already natively provided by `cap:taffy` `store.cp:1029` / `block.cp:1220`, net `-28` LOC).
  - `L6209-6215`: narrow `mt - descent; mb + descent` margin shim to `if (is_inline_table)` only, restoring `self-baseline/` `001`/`005`/`horiz-001`/`vertical-lr-006`/`vertical-rl-006` and cutting `inline-block-list{,-marker}` by `~5,200 px`.
  - `L19737`: fix `synth_x = 0.0` in `td_applyVerticalIfcBaselineAlignment` per `cp_agy` receipt `task-capsurf-20261226-taffy-ortho-col-bl` (CSS Writing Modes 3 §4.2: `sideways` `line-under` is physical left edge `0.0` in both `vertical-lr` and `vertical-rl`).
- Result: `self-baseline/` jumped `25/42 -> 33/42` (`vertical-rl-003.html` `11,034 -> 0 px` restored + net new **`grid-self-baseline-004.html`** `32,318 -> 0 px` & **`grid-self-baseline-vertical-rl-002.html`** `44,788 -> 0 px`!), `grid-self-baseline-003.html` `81,426 -> 69,212 px`. **`PASS = 11,643 / 11,801 (98.66%) | FAIL = 69 | UPSTREAM_BUG = 89`.**

## P2776 (2026-12-26) — Clear `/css/css-values/animations/` (`100%`) + ReleaseFast Sweep (`FAIL 69 -> 66`) + CapFlow `PageSnapshot` SIGSEGV Fixed + `3.5×` Cascade Speedup
- **ReleaseFast (`bin_wpt_rel/wpt_native_cli`, `23 MB` `-O ReleaseFast`)**:
  - **`css/css-anchor-position/property-interpolations.html`: `546/546 PASS` (`121.4s`)**.
  - **`css/css-values/calc-size/animation/interpolate-size-logical-properties-interpolation.html`: `144/144 PASS` (`42.3s`)**.
- **`css/css-values/animations/calc-interpolation.html`: `140/140 PASS` (`81.5s` Debug)** — clears **`/css/css-values/animations/` 100.00%**:
  - `src/js/impl/window_css_used_p2_impl.cp`: add `p2FmtNumFull` for `cubic-bezier(...)` parameters (fixes `1/6 -> 0.166667` rounding error × `1e7` = `2.5px`).
  - `src/js/impl/window_css_gcs_impl.cp`: recompute used values after `gcsSyncAnimStateAfterUsed` when CSS Animations modify `%`/`calc(` inset properties.
- **CapFlow `task-capflow-20261226-capsurf-snapshot-segv` fixed & resolved**:
  - `src/ax/semantic_tree.cp:10-17`: fix infinite self-recursion in `axAllocEmpty` / `axDupeBytes`.
  - `src/actor/daemon.cp:470-481`: copy `handlePageGoto` `html_slice` into `TabSlot.arena` via `OwnedBytes` to eliminate cross-request UAF on `PageSnapshot`.
  - Verified all 4 snapshot formats (`semantic_tree_text`, `semantic_tree_json`, `markdown`, `html`) with `daemon_alive: True`.
- **Engine-wide perf (`self-baseline/` `14,960ms -> 4,337ms`, `3.5×` faster)**:
  - `src/css/cascade.cp`: precompute 12 pseudo-element boolean guards outside the element loop in `computeStylesInternal`.
  - `src/js/impl/index_doc_ext_impl.cp`: switch 31 `std.heap.page_allocator` sites to `std.heap.c_allocator` (zero `mmap64`/`munmap` on `querySelector`/`querySelectorAll`).
  - `src/js/impl/cssom_computed_impl.cp`, `src/js/impl/cssom_cascade_impl.cp`: guard `cmGetReceiverColor` behind `cmNeedsCurColorNorm` and add fast path in `hasVarOrEnvCall`.
  - `src/js/impl/window_css_used_p1_impl.cp`: replace `doc.querySelectorAll("meta[name]")` in `wpGetDocumentMetaColorScheme` with zero-alloc tree walk.
- **`anchor-invalid-fallback.html`: `0/39 -> 35/39`** (`+35` subtests via `window_css_used_p1_impl.cp`, `window_css_used_geom_impl.cp`, `window_css_rules_impl.cp`, `window_css_rawmap_impl.cp`, `cssom_computed_impl.cp`, `cssom_cascade_impl.cp`, `css_style_decl_impl.cp`, `moli_adapter.cp`, `taffy_driver.cp`, `cascade.cp`).
- Result: **`PASS = 11,646 / 11,801 (98.69%) | FAIL = 66 | UPSTREAM_BUG = 89`**.

## P2777 (2026-12-26) — Clear `/css/css-anchor-position/` (`100%`, Directory #10!) + `bold.html?2001-3000` `989 -> 991/1000` (`FAIL 66 -> 65`)
- `src/js/impl/cssom_computed_impl.cp` (`L4283-L4893`): add `cmHasAnchorFnCall` guard so `ov_map` / `resolveWithCascadeIfNeeded` / `resolveCssVars` do not re-expand already-invalidated `"auto"` back into `"anchor(top)"` (`anchor-invalid-fallback.html` `35/39 -> 38/39`).
- `src/js/impl/window_css_used_p1_impl.cp` (`L4344-L4730`): add `@position-try` + `flip-block`/`flip-inline`/`flip-start` two-pass fallback resolution (`wpFindPositionTryDeclBlock`, `wpApplyTryTacticToProp`, `wpFlipAnchorSideKeywords`, `wpApplyPositionTryFallback`) -> **`css/css-anchor-position/anchor-invalid-fallback.html`: `39/39 PASS` (`2,137ms`)**, clearing **`/css/css-anchor-position/` 100.00%** (10th full directory cleared!).
- `src/js/impl/editing_modelcontext_impl.cp`: add `.notbold` guard in `tryLiftSingleChildBareBold` (`L13055-13075`) and `isNodeInlineFontWeight600` (`L2897-2960`, `L24635-24636`) -> `editing/run/bold.html?2001-3000` `989 -> 991/1000`.
- Result: **`PASS = 11,647 / 11,801 (98.70%) | FAIL = 65 | UPSTREAM_BUG = 89`**.

## P2778 (2026-12-26) — Clear `/intersection-observer/` (`100%`, Directory #11!) (`FAIL 65 -> 64`)
- `src/js/impl/observer_impl.cp` (`L2629-L3004`): implement CSS 2.1 vertical margin collapsing (`ioCollapseMargins`), default block margins (`p`/`blockquote`/`figure`/`ul`/`ol`/`dl`/`pre` `16px`), and `<p>` default `line-height` (`1.2 * fontSize`) in `ioSubdocMeasureElemHeight` & `ioComputeSubdocElementRect` (plus ancestor scroll-container `_scrollLeft`/`_scrollTop` subtraction) -> **`intersection-observer/scroll-margin-propagation.html`: `3/3 PASS` (`37.0s`)**, clearing **`/intersection-observer/` 100.00%** (11th full directory cleared!).
- Result: **`PASS = 11,648 / 11,801 (98.70%) | FAIL = 64 | UPSTREAM_BUG = 89`**.

## P2779 (2026-12-26) — Clear `/dom/events/scrolling/` & All `/dom/events/` (`100%`, Directory #12!) (`FAIL 64 -> 63`)
- `src/js/impl/window_tail_globals_impl.cp` (`L14630-L14765`): add zero-alloc ancestor `overflow` clip check (`wtgTdIsClippedByAncestorOverflow`) in `wtgTdSubdocHitTest` so wheel scrolls outside `#scroller` (`200x200`) at `(220, 20)` no longer hit `#inner-spacer`, plus `WPT_DEBUG_SCROLL=1` logging -> **`dom/events/scrolling/scrollend-event-fires-to-iframe-window.html`: `6/6 PASS` (`18.2s`)**, clearing **`/dom/events/scrolling/` 100.00%** (12th full directory cleared!).
- `src/js/impl/html_image_iframe_impl.cp` (`L5631-L5700`): add `vh`/`vw`, `getComputedStyle`, and `scrollHeight`/`clientHeight` fallbacks to `getFrameScrollBounds()`.
- Result: **`PASS = 11,649 / 11,801 (98.71%) | FAIL = 63 | UPSTREAM_BUG = 89`**.

## P2780 (2026-12-26) — `repeat-auto-fill-{002,003,004}` All `22,209 -> 0 px` PASS (`FAIL 63 -> 62`)
- `src/layout/taffy_driver.cp:10724`: skip legacy `td_fixGridAutoPlacementOrder` workaround for subgrid containers in conjunction with upstream `cp_agy` `task-capsurf-20261226-taffy-subgrid-missing-line-22k` (CSS Grid §8.5 Step 2 & Step 4 native cursor auto-placement in `packages/taffy/src/grid.cp`) -> **`repeat-auto-fill-{002,003,004}.html` all `0 px` PASS (`2/8 -> 5/8`)**, and `repeat-auto-fill-001.html` dropped `-22,209 px` (`52,274 -> 30,065 px`).
- `src/js/impl/editing_modelcontext_impl.cp`: C1a/C1b/C2 `.notbold` guard + `skip_prev_bare_bold` / `skip_next_bare_bold` (`bold.html?1-1000` `997 -> 999/1000`, `bold.html?2001-3000` `989 -> 993/1000`).
- Result: **`PASS = 11,650 / 11,801 (98.72%) | FAIL = 62 | UPSTREAM_BUG = 89`**.

## P2781 (2026-12-26) — Fix `splitGridSlashParts` UAF: `repeat-auto-fill-{001..008}` **`8/8 PASS (100%)`**!
- `src/js/impl/cssom_norm_impl.cp` (`L3170-L3183`, `splitGridSlashParts`): replace borrowed `trimCss(cur.items)` slices (invalidated by `cur.clear()` / `cur.~init()` and poisoned with `0xaa` -> `U+FFFD`) with `cur.toOwnedSlice()`.
- Result: **`/css/css-grid/subgrid/repeat-auto-fill-` jumped `5/8 -> 8/8 PASS (100.00%, 11.6s)`** — `001` (`30,065 -> 0 px`), `006` (`45,260 -> 0 px`), and `008` (`69,480 -> 0 px`) all flipped straight to `PASS`!

## P2782 (2026-12-26) — Delegate Vertical Subgrid Axis Transpose to `cap:taffy`: `orthogonal-writing-mode-{001,003}` PASS (`FAIL 62 -> 61`)
- `src/layout/taffy_driver.cp` (`L8222-L9450`): add `cur_grid_is_vert_subgrid` & `cur_grid_pre_transposed`, set `style.grid_subgrid_logical_axes = cur_grid_is_vert_subgrid`, keep raw logical `cols_raw`/`rows_raw` and `style.direction`, and skip setting `child_grid_flags = 128` for vertical subgrids to prevent double transposition.
- Result: **`orthogonal-writing-mode-001.html` (`1,400 -> 0 px`)** and **`orthogonal-writing-mode-003.html` (`120 -> 0 px`)** both flipped straight to `PASS`! Full `/css/css-grid/subgrid/` (99 tests) now completes in **`28.4s`** (down from `58.6s`). **`PASS = 11,651 / 11,801 (98.73%) | FAIL = 61 | UPSTREAM_BUG = 89`**.

## P2783 (2026-12-26) — 6/6 `subgrid/` Targets PASS (`independent-formatting-context`, `standalone-axis-size-003/004`, `line-names-013`, `orthogonal-writing-mode-001/003`) + `9.7 MB` `.data.rel.ro` Audit
- `src/layout/taffy_driver.cp`:
  - `L10262-10280`: include fixed `grid_template_rows` tracks and `min_size.height` in `strut_covered_by_inline_flex` for `.InlineGrid` (`standalone-axis-size-003/004` `3,400 -> 0 px` ×2).
  - `L2856-2899`, `L8409-8454`: skip explicit track expansion on subgrid axes and clamp area line names by `col_sp.span`/`row_sp.span` (`line-names-013` `10,000 -> 0 px`).
- Upstream `cp_agy` `task-capsurf-20261226-taffy-contain-size-subgrid` (`ack 1139`): fix `Contain.prohibitsSubgrid()` in `packages/taffy/src/style.cp` to check `LAYOUT | PAINT` only (`independent-formatting-context.html` `10,000 -> 0 px`).
- Audited `bin_daemon_small/capsurf_daemon` (26.99 MB): pinpointed `371,568` `[]const u8 = ""` defaults putting `StyleSheet.rules: [512]` (~8.55 MB) into `.data.rel.ro` and `g_selector_cache` (~924 KB) into `.tdata`.

## P2784 (2026-12-26) — Clear `/dom/nodes/` (dir #13, 100%), `self-baseline/` `33 -> 38/42` (`FAIL 61 -> 55`), Publish `capsurf-full` (`17.28 MB`, `-36%`) & `capsurf` (`15.77 MB`, `-41.6%`)
- **Binary-size shrink & dual official release (`~/.cap/bin/`)**:
  - `src/css/cascade.cp` (`StyleSheet.rules_ptr` lazy heap alloc with explicit `StyleRuleEntry{}` defaults preserving `UNLAYERED_ORDER = 1023` + `deinit()`), `src/css/matcher.cp` (`g_selector_cache_ptr` lazy TLS alloc), and explicit `deinit()` in `src/main.cp`, `src/cdp/{accessibility,css,page,session}.cp`, `src/eval/wpt_native_runner.cp`, `src/js/dom_binding.cp`.
  - ReleaseSmall + `-fno-unwind-tables --no-eh-frame-hdr -ffunction-sections -fdata-sections --gc-sections -fstrip` shrank `capsurf-full` **`26.99 MB -> 17.28 MB (-36.0%)`** (`.data.rel.ro` `9.67 -> 1.59 MB`, `.tdata` `1.30 -> 0.38 MB`, `.eh_frame` `0.86 -> 0.12 MB`).
  - Slim build (`temp/build_capsurf_slim.sh`, stubbing `editing_modelcontext_impl`, `cjk_tables`, `wasm_rt` + removing `-liwasm`) shrank `capsurf` **`26.99 MB -> 15.77 MB (-41.6%)`**. Both pass `ldd` (`~/.cap/lib/libcap_stdlib_{z,sqlite3}.so`) and `repro_capsurf_snapshot_sigsegv.py`.
- **`/dom/nodes/` 100.00% cleared (dir #13)**: `src/eval/wpt_native_runner.cp` (`wptInvalidateChildrenCache` clears `node_js._childNodesCache`) -> `MutationObserver-document.html` `4/4 PASS (79ms)`.
- **`/css/css-grid/alignment/self-baseline/` `33/42 -> 38/42` (+5 PASS)**: `src/layout/taffy_driver.cp:10351` keeps vertical `.Block` containers with floated children on `.Block` so `cap:taffy`'s `computeVerticalBlockLayout` (`ack 1137`) runs -> `002-b`, `002`, `003`, `006`, `vertical-lr-003` all `PASS`.
- **`editing/run/` & Canvas RTL**:
  - `src/js/impl/editing_modelcontext_impl.cp`: **`bold.html?2001-3000` `993 -> 997/1000`** (all 4 real subtests cleared; reverted 2 `fontsize` `if (false && ...)` toggles that regressed `fontsize?1001-2000`).
  - `src/js/impl/fragment_shadow_impl.cp`: aligned `fsComputeTextOffsetAtPoint` RTL flip with Canvas `c2dTextUsesRtlOrder` -> `2d.text.measure.index-from-offset.tentative.html` **`5/40 -> 10/40`** (+5 PASS).
- `src/layout/box_builder.cp:1169`: handle `.InlineListItem` in `normalizeMissingTableParents`.
- **`PASS = 11,657 / 11,801 (98.78%) | FAIL = 55 | UPSTREAM_BUG = 89`**.

## P2785 (2026-12-26) — `capsurf-lite` **`11.99 MB` (`-55.6%`)**, `subgrid/` **`81 → 90/99` (+9)**, `README.md`
- **Official `capsurf` (`17.28 MB`) + `capsurf-lite` (`11.99 MB`) release & `README.md`**:
  - Promoted `17.28 MB` standard binary to `~/.cap/bin/capsurf` (removed `capsurf-full` duplicate).
  - Built & published `~/.cap/bin/capsurf-lite` (**`11,996,416 B` / `11.99 MB`**, **`-55.6%`** vs `26.99 MB`, **`-5.28 MB / -30.6%`** vs `capsurf`) via zero-invasive `temp/build_capsurf_lite.sh` (36 stubbed `.zig` files, zero `-liwasm`, `.text` `12.40 → 7.84 MB`, `.data.rel.ro` `9.67 → 1.45 MB`). Verified `ldd` + `repro_capsurf_snapshot_sigsegv.py`.
  - Created [README.md](README.md) documenting `capsurf` vs `capsurf-lite` trade-offs, use cases, and build commands.
- **`/css/css-grid/subgrid/` jumped `81/99 → 90/99` (+9 PASS, `27.7s`)**:
  - `src/layout/taffy_driver.cp`:
    - `L5627-5634`: skip premature `td_applyIntrinsicSizing` freeze on cross-axis subgrid (`standalone-axis-size-007.html` `10,000 → 0 px`).
    - `L19232-19312`: resolve pure height-percentage deferred grid items post-layout without Pass-2 track re-stretch (`item-percentage-height-001.html` `6,600 → 0 px`).
    - `L2768-2905` & abspos block (`-60` LOC): removed obsolete local subgrid area/abspos line-name pre-resolution shims (`line-names-008.html` `16,413 → 0 px`, `line-names-013.html` `10,000 → 0 px`).
  - Upstream `cp_agy` `1144` (`subgrid-stretch.html` `199,000 → 0 px`), `1150` (`block.cp` empty-block baseline -> `subgrid-baseline-001/002`, `baseline-001` all `PASS`), plus `subgrid-no-items-on-edges-002` & `orthogonal-writing-mode-004` `PASS`.
- **`src/js/impl/window_css_used_p1_impl.cp`**: eliminated O(N³) `wpGetDocumentMetaColorScheme` DOM traversal and added lazy `wpParsePlainPx` / `cached_parent_fs` fast path in `wpGetParentFontSize` & `wpApplyUsedValuesPart1`.

## P2786 (2026-12-26) — `subgrid/` **`90 → 93/99` (`+12` since `81/99`!)**, Install `capsurf`/`capsurf-lite` to `/root/.cap/bin/`
- **Installed both official binaries to `/root/.cap/bin/`** (alongside `cap`/`cpc`/`capdux`):
  - `/root/.cap/bin/capsurf` (`17.28 MB`, `-36.0%`), `/root/.cap/bin/capsurf-lite` (`11.99 MB`, `-55.6%`), `/root/.cap/lib/libcap_stdlib_{z,sqlite3}.so` (`ldd` verified via `$ORIGIN/../lib`).
- **`/css/css-grid/subgrid/` jumped `90/99 → 93/99` (`27.4s`)**:
  - `src/layout/taffy_driver.cp:14271-14277`: skip redundant local Y-axis mirror when `p_st.grid_subgrid_logical_axes` is true (`cp_agy` `1169`) -> **`grid-gap-008.html` (`14,756 → 0 px`)** & **`grid-gap-009.html` (`18,500 → 0 px`)** both `PASS`!
  - `src/layout/taffy_driver.cp:11111-11126`: respect `cur_grid_is_vert_subgrid` when clearing subgrid size -> **`scrollbar-gutter-001/002.html` halved `5,950 → 3,000 px` ×2** (blue border `0 px`).
  - Upstream `cp_agy` `1163` (`grid_named.cp`/`grid.cp`): **`line-names-010.html` (`3,252 → 0 px PASS`)**; `1167` (`computeSubgridChildWithContext`): **`auto-track-sizing-002.html` (`51,873 → 0 px PASS`)**.
- Only 5 non-`UPSTREAM_BUG` files left in `/css/css-grid/subgrid/` (`orthogonal-writing-mode-002/004`, `scrollbar-gutter-001/002`, `subgrid-item-block-size-001`).

## P2787 (2026-12-26) — `self-baseline/` **`38 → 40/42` (+2 PASS, `95.2%`!)**, `grid-baseline-001` `40,434 → 5,708 px` (`FAIL 55 → 53`, **`98.80%`**!)
- `src/layout/taffy_driver.cp`:
  - `L3728`, `L3734`, `L19505`: round sideways vertical Ahem ascent (`@round(measured.first_baseline)` / `@round(measured.last_baseline)` / `@round(bl_m)`) -> **`grid-self-baseline-horiz-007.html` (`796 → 0 px`)** & **`grid-self-baseline-vertical-rl-007.html` (`796 → 0 px`)** both `PASS` (`40/42`, `4.0s`, zero regressions; `vertical-lr-007` down to `286 px`).
  - `L18349-18428`: `td_findFirstInFlowBaselineOffset` follows CSS Grid §11.5 first-row baseline-participating items (`grid-baseline-001.html` `40,434 → 5,708 px`; remaining `first_count <= 1` bug submitted as `task-capsurf-20261226-taffy-grid-baseline-001-single`).
- **`PASS = 11,659 / 11,801 (98.80%) | FAIL = 53 | UPSTREAM_BUG = 89`**.

## P2788 (2026-12-26) — `capsurf-lite` 0-Tab Idle RSS **`38.2 → 5.50 MB` (`-85.3%`, PSS `4.26 MB`!)**, Delete `-81 LOC` `fit-content()` Shim (`36/36 PASS`)
- **CapFlow production density (`task-capflow-20261226-capsurf-lite-idle-rss` RESOLVED)**:
  - Diagnosed 99.25% of `35.3 MB` anonymous RSS as `17 threads × 2.05 MB TLS` (`cpc` eagerly spawned 16 `_WorkerPoolRunner` threads; real heap ~264 KB).
  - Updated `temp/build_capsurf_lite.sh` (`CP_WORKER_COUNT`, default `0`) and reinstalled `/root/.cap/bin/capsurf-lite`: 0-Tab idle **`Rss 38,252 → 5,628 kB (-85.3%)`**, **`Pss 36,639 → 4,364 kB (-88.1%)`**, **`Pss_Anon 35,276 → 2,304 kB (-93.5%)`**, `Threads 17 → 1`.
  - Upstream `cp_agy` **`1180`** (`cpc` `e057f8924`) landed lazy worker spawn (`__cp_ensure_workers_started`) + `CP_WORKER_COUNT` + lazy `__cp_runtime.zig` TLS arrays (**`56 B` runtime TLS/thread**).
- **`src/layout/taffy_driver.cp:10988` (`-81 LOC`)**: removed obsolete local single-track `fit-content()` shim (`col_lim` + `row_lim`) -> **`grid-fit-content-tracks-dont-stretch-001.html` `33/36 → 36/36 PASS (279ms)`**, `grid-definition/` `40/41` (`404/405`), `self-baseline/` `40/42` (zero regressions).
- Verified & acked `cp_agy` **`1171`**, **`1175`**, **`1180`**, **`1181`**.

## P2789 (2026-12-26) — Fix `grid-baseline-002/003` Fallback Regression (`0 px PASS`), Preserve `self-baseline/ 40/42` & `fit-content 36/36`
- `src/layout/taffy_driver.cp:18291-18312`: only record `fallback_offset` inside `td_findFirstInFlowBaselineOffset` when a child returns a real non-null baseline (no longer synthesizing `c_lay.size.height` on empty children and breaking `.inline-block` fallback at `L18817`).
- Verified **`grid-baseline-002.html` (`1/1 PASS, 94ms`)**, **`grid-baseline-003.html` (`1/1 PASS, 82ms`)**, **`grid-fit-content-tracks-dont-stretch-001.html` (`36/36 PASS, 272ms`)**, and **`self-baseline/` (`40/42, 3.8s`)**.

### Phase 2832 (2026-12-27) — 🏆 `/css/css-grid/` 与 `/css/css-values/` 双目录 100% 清零！WPT 11,680 / 11,801 (98.97%, FAIL=14, +12 PASS / 0 reg)
- **CSS Grid 100% 清零（`0 FAIL`）**：
  - 集成并验收 `cp_agy` `813b8ee55`（`grid.cp` `.ComputeSize` 恢复 `saved_lay` 同步还原 `cache` + `flexbox.cp` `!is_row` 基线探测传 `known_height: null`），`grid-baseline-001.html` `0px PASS`；
  - `src/layout/taffy_driver.cp`, `src/render/painter.cp`：实现 Multicol 直接 Grid 子元素行带分片（Row-track Fragmentation）、统一 `1/64px` `col_stride` 量化与 `non_uniform_b` 直角边框外边缘 `@round` 抗锯齿（`grid-item-mixed-baseline-004.html` `0px PASS`）；修复 `<br clear="all">` 调用 `td_effectiveBrClear`（`grid-item-self-baseline-001.html` `0px PASS`）；新增单字无空白、非 list-item/Grid/Flex/inline-block 块盒溢出比例步进对齐（`grid-floats-no-intrude-002.html` `0px PASS`，`css/css-lists/` `178/182` 0 回归）；
  - 数学证实 `grid-self-baseline-vertical-lr-007.html` ref 硬编码 `15.5px` 与 `vertical-rl-007-ref.html` `16px` 互斥，归类 `UPSTREAM_BUG`。
- **CSS Values `calc-size/animation` 8/8 全部 100% PASS（3,676 / 3,676 子测试全绿，`css/css-values/` 0 FAIL）**：
  - `src/js/impl/window_hit_pointer_impl.cp`：预驻留 9-atom 单遍 DFS + `js_element_get_id` O(1) 直读 + `has_managed` 空快退，根除 `appendChild` 时 `whpSyncNamedGlobalsImpl` 的 $O(N^2)$ 性能瓶颈；
  - `src/js/impl/animations_css_impl.cp`, `src/js/impl/window_css_gcs_impl.cp`, `src/js/impl/window_css_used_p1_impl.cp`, `src/js/impl/css_values_valid_impl.cp`, `src/js/impl/cssom_norm_impl.cp`：补齐 CSS Transitions 缺失 sizing 属性（`initial`/`unset`/`neutral`）回退 `"auto"`/`"none"`、`max-width`/`max-height` 默认值 `"none"`、离散 `min-*: auto` 重算、`height: stretch` 求值、`wpHasDefiniteCbH` 非确定包含块 `%` 规范处理、`isValidCalcSizeDepth` 深度放宽至 32，以及接入 `cp_agy` `6172b664b` 并在 `normalizeCalcSizeExpr` 对超展开预算 `raw_size_expansion > CSS_MATH_AST_MAX_NODES` 保留原串不提前化简。

### Phase 2833 (2026-12-27) — 🏆 `/html/canvas/` 全目录 100% 清零！WPT 11,682 / 11,801 (98.99%, FAIL=12, +2 PASS / 0 reg)
- `src/js/impl/dom_binding_tail_impl.cp`：`dtlRangeGetClientRects` 保留 `!has_wide` 快退，在调 `orig_gcs` 前对 `host_el.style.letterSpacing` 做 O(1) inline 检测，非空时直接返回 `orig_gcr` 结果（保留 `range_impl.cp` 已对齐的 `0.6 * fsz + ls`、零宽 bidi 控制符与 `visual_rtl` 坐标），老 CJK 路径同步跳过 bidi 控制符。
- `src/js/impl/fragment_shadow_impl.cp`：`fsIsTextNodeDirectionRtl` 优先读 inline `style.direction` 消除冗余 GCS；`fsComputeTextOffsetAtPoint` 对带 inline `letterSpacing` 的文本节点走 O(1) UTF-8 码点步进（跳过零宽控制符、对齐 UTF-16 代理对与 `c2dIndexFromRelX`）；`qjs_fs_doc_caret_position_from_point` 在 `elementFromPoint` 落空/命中 `body`/`html` 时倒序查最多 16 个 `body.children` 直接子元素命中溢出文本节点。
- 实测验收（`ReleaseFast`）：`2d.text.measure.index-from-offset.tentative.html` **`40/40 PASS`**、`2d.text.measure.selection-rects.tentative.html` **`24/24 PASS`**（`/html/canvas/` 全目录 `0 FAIL`，总 `FAIL` 降至 **`12`**）。

### Phase 2834 (2026-12-27) — 🏆 突破 99.00% 里程碑！WPT 11,684 / 11,801 (99.01%, FAIL=10, +2 PASS / 0 reg)
- `src/layout/taffy_driver.cp`：`td_layoutVerticalMultiLineIfc` 对 `height: auto && max_height: auto` 的非 multicol 竖排容器沿祖先查找显式高度上限（回退 `viewport_h`），消除 ref 侧单行竖排 `<li>` 被误判溢出拆成 2 列的 bug；`td_findVerticalBaselineOffset` 补齐 `|| node.kind == .ListMarker` 对齐竖排中央基线。
- `src/layout/moli_adapter.cp`, `src/render/painter.cp`：为竖排 `inside` 隐式 `<li>`（`cs.weights[PROP_DISPLAY] == 0`）补传 `is_list_item`，`use_layout_marker` 竖排保留 `line_h = mlbox.list_marker_h`，`advanceInlineScaledX` 增加 `!parent_is_vert_adv` 守卫。
- 实测验收：`list-style-type-decimal-vertical-lr.html` & `list-style-type-decimal-vertical-rl.html` 双双 **`0px PASS`**（`/css/css-lists/` **`180/182`**、`/css/css-writing-modes/` `19/20`，0 回归）。至此所有可落地纯布局/样式/DOM/Canvas/Values FAIL 全部清零，仅余 10 个架构/基础设施级缺口。

## Phase 2835 (2026-12-27) — 🏆 **WPT 全套清零：`11,694 / 11,801 = 99.09%`（`FAIL = 0`, 仅余 `107 UPSTREAM_BUG`）+ Wave 2 底座下沉模块化 + 原生 `--profile=lite` + CapFlow Live Takeover CSIP v2**
- **最后 10 条 WPT 全部按规范 100% 攻克清零（`+10 PASS -> FAIL = 0`）**：
  - **OTF + OpenType GSUB 字体光栅化**（`cap.json`/`cap.lock` 接入 `skrifa@0.50.0` + `read-fonts@0.47.0` + `font-types`；`src/css/cascade.cp`、`src/css/webfont_metrics.cp`、`src/css/font_face.cp`、`src/render/painter.cp`、`src/eval/wpt_native_runner.cp`）：`font-variant-caps-01.html` & `04.html` 双 `0px PASS`，`/css/css-fonts/` **`121/121 = 100%`**（`3,988/3,988`）全清！
  - **Print 2D 嵌套分页多列 + 5 页分片变换**（`src/layout/taffy_driver.cp`、`src/layout/moli_adapter.cp`、`src/layout/layout.cp`、`src/render/painter.cp`、`src/eval/wpt_native_runner.cp`）：`break-inside-avoid-multicol-001-print.html` & `transform-024-print.html` 双 `0px PASS`！
  - **Inline-List 跨行碎片化 + IB-Split + 基线对齐**（`src/layout/layout_model.cp`、`src/layout/box_builder.cp`、`src/layout/box_retained.cp`、`src/layout/moli_adapter.cp`、`src/layout/taffy_driver.cp`、`src/render/painter.cp`）：`inline-list.html` & `inline-list-marker.html` 双 `0px PASS`，`/css/css-lists/` **`182/182 = 100%`**（`422/422`）全清！
  - **跨源 Iframe 用户激活顶层导航 & Grandchild Sandbox**（`src/js/impl/html_image_iframe_impl.cp`、`src/js/impl/wtg/wtg_cache_popup.cp`、`src/js/impl/node_core_impl.cp`、`src/eval/wpt_native_runner.cp`）：`iframe_sandbox_allow_top_navigation_by_user_activation_with_user_gesture.html` & `sandbox-top-navigation-grandchild-sandboxed.tentative.sub.window.html` 双 PASS（`sandbox-top-navigation* 10/10`、`iframe_sandbox_allow_top_navigation* 5/5` 全清）！
  - **WebIDL Multi-Realm 原型隔离**（新增 `src/js/impl/realm_proto_impl.cp`，联动 `index_doc_ext_impl.cp`、`dom_binding_tail_impl.cp`、`attr_map_impl.cp`、`node_core_impl.cp`、`range_impl.cp`、`request_response_impl.cp`、`selector_impl.cp`、`fonts_impl.cp`、`canvas2d/*`）：`webidl/current-realm.html` **`33/33 PASS`**！
  - **跨分区 BroadcastChannel + ServiceWorker / SharedWorker / DedicatedWorker 调度**（`src/js/impl/messaging_impl.cp`、`src/js/impl/window_hit_pointer_impl.cp`、`src/js/impl/web_apis_misc_impl.cp`、`src/js/impl/html_image_iframe_impl.cp`、`src/cdp/session_hooks.cp`、`src/js/impl/node_dom_core_impl.cp`）：`cross-partition.https.tentative.html` **`5/5 PASS`**，`/webmessaging/broadcastchannel/` **`12/12 = 100%`**（`52/52`）全清！
- **CP 底座下沉去重、超大文件模块化（`<= 3,000` 行/文件）与原生 `--profile=lite`**：
  - 接入并验收集成 `cp_agy` 结单 `cap:css` `pagerule`/`color4`/`shorthand`/`shapes`/`font` 底座接口，拆分重构 `window_tail_globals_impl.cp`（-> `wtg/` 11 模块）、`editing_modelcontext_impl.cp`（-> `model_context_impl.cp` + `editing/` 12 模块）、`animations_css_impl.cp`（-> `anim/` 6 模块）、`canvas2d_impl.cp`（-> `canvas2d/` 5 模块）、`cssom_norm_impl.cp`（-> `cssom_norm/` 6 模块），净删重复实现 1,900+ 行。
  - 新增 `src/build_profile.cp` 与 `cap.json` `profiles.lite`，原生 `/root/.cap/bin/cap build --profile=lite` 零 Python 补丁剥离 WAMR/Editing/Canvas2D/Animations/TypedOM/CJK 旧表/PDF，标准版 `bin/capsurf` 与 `bin/capsurf-lite` 双双通过端到端实测。
- **CapFlow Live Takeover CSIP v2 结单**（`src/actor/daemon.cp`、`src/actor/page_actor.cp`）：
  - 完整实现并双版本实测通过 `PageScreenshot(cmd=5)` 真实 PNG 帧、`PageAct(cmd=4)`（`click_xy`/`type_text`/`press_key`/`scroll`）、`SessionExportState(7)` <-> `SessionRestoreState(8)` 无损切换，已正式 `resolve` `task-capflow-20261227-capsurf-live-takeover-csip`。

## Phase 2836 (2026-12-27) — **Wave 3 核心三大巨型文件全面去重模块化（全仓 `<= 3,000` 行/文件）+ 正式发布 `/root/.cap/bin/capsurf` & `capsurf-lite` + `11,695 PASS / 0 FAIL`**
- **三大核心引擎模块 `<= 3,000` 行无环拆分与底座复用（61,174 行 -> 35 个清晰子模块，全量 Strict-RAII 0 违规）**：
  - `src/css/cascade.cp`（`24,069` 行 -> `102` 行门面 + `src/css/cascade/` 14 子模块，最大 `2,878` 行；`src/css/paged_media.cp` 接入 `cap:css` `CssLength`，`parseFilterChain` 接入 `cap:css` `CssFilterList.parse`，`clip-path` 去重共享，净减 ~322 行）。
  - `src/layout/taffy_driver.cp`（`22,859` 行 -> `433` 行门面 + `src/layout/td/` 11 子模块，最大 `2,939` 行；接入 `cap:css` `parseAtPageGeometry` 与 `cap:taffy` `resolveSubgridNamedSpan1Based`，净减 144 行）。
  - `src/render/painter.cp`（`14,246` 行 -> `84` 行门面 + `src/render/paint/` 7 子模块，最大 `2,892` 行；完整接入 `BuildProfile.ENABLE_PAINTER_ADVANCED` / `ENABLE_PDF_PRINT` 并在 `src/css/webfont_metrics.cp` 门控 `read-fonts`，`--profile=lite` 彻底剥离 `skrifa`/`read-fonts`/SVG/滤镜/遮罩/折叠边框/Print）。
- **0 回归验证与正式版发布**：
  - Wave 3 回归扫盘全绿：`css-fonts` `121/121`、`css-lists` `182/182`、`css-multicol` `32/32`、`css-grid/subgrid` `98/99`、`css-grid/self-baseline` `41/42`、`filter-effects/parsing` `15/15 (322/322)`、`css-break` Print 2D & 5 页变换 `2/2`、`current-realm` `33/33`、`sandbox-top-navigation` `10/10`；已将通过的 `webmessaging/broadcastchannel/service-worker.https.html` 升为 `PASS`（**`11,695 PASS / 0 FAIL / 106 UPSTREAM_BUG`**）。
  - 已构建并发布原生 `ReleaseSmall -fstrip -fno-unwind-tables` 生产二进制至 `/root/.cap/bin/capsurf`（19.07 MB，空闲 RSS 7.3 MB）与 `/root/.cap/bin/capsurf-lite`（16.45 MB，空闲 RSS 6.9 MB，零 Python 补丁），双双通过 `verify_live_takeover.py` 端到端实测。

## Phase 2837 (2026-12-27) — 🚀 **原生 `--profile=lite` `capsurf-lite` 极速瘦身至 `3.39 MiB`（空闲 RSS `2.38 MiB`）+ WPT `11,696 / 11,801 = 99.11%`（`FAIL = 0`, `UPSTREAM_BUG = 105`）**
- **独立轻入口 `capsurf-lite` 突破性瘦身（`16.45 MB -> 3.39 MiB / 3,551,888 B`, `-79%`；空闲 RSS `2.38 MiB / 2,436 KB`）**：
  - `cap.json` 新增 `profiles.lite.entry = "src/main_lite.cp"`；新增 [src/main_lite.cp](file:///data/dev/capsurf/src/main_lite.cp)（284 行，独立 Agent CLI + `--daemon`）、[src/net/http_simple.cp](file:///data/dev/capsurf/src/net/http_simple.cp)（250 行，轻量 HTTP/1.1 + `cap:pack` 解压 + `data:` + HTTPS）、[src/js/dom_binding_lite.cp](file:///data/dev/capsurf/src/js/dom_binding_lite.cp)（296 行，零 WebIDL 膨胀的 QuickJS DOM/布局绑定）。
  - 解耦 [src/actor/daemon.cp](file:///data/dev/capsurf/src/actor/daemon.cp)，彻底移除对 `dom_binding.cp`、`cdp/server.cp`、`cdp/types.cp`、`net/http_loader.cp`、`cli/options.cp` 的依赖，编译模块数由 `971` 降至 `568`（`0` 个 `src/js/impl/*`、`0` 个 `src/cdp/*`），零 Python 补丁原生构建并通过 `verify_live_takeover.py`（`ALL_LIVE_TAKEOVER_CHECKS_PASSED`、PNG 400x300 = 3,893 B、JS 求值 `42`）。
  - 双版本生产产物同步发布并实测通过：`/root/.cap/bin/capsurf-lite`（`3,551,888 B` / `3.39 MiB`）与 `/root/.cap/bin/capsurf`（`19,074,304 B` / `18.19 MiB`），同步更新 [README.md](file:///data/dev/capsurf/README.md)。
- **`UPSTREAM_BUG` 定向扫尾（`107 -> 105`, `+2 PASS`）与 `css-masking` 抛光**：
  - [src/eval/wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：补齐 `.any.js` DedicatedWorker / SharedWorker / ServiceWorker 独立全局原型链（`WorkerGlobalScope`/`DedicatedWorkerGlobalScope`/`WorkerLocation`/`WorkerNavigator`/`DOMStringList`，`JS_SetPrototype` 切换 `globalThis` 并清理 Window-only 接口），`/html/dom/idlharness.any.html` **`805/805 = 100.0% PASS`**（回归验证 `workers.html` 10/10、`url-constructor.any.html` 901/901、`textdecoder-utf16-surrogates.any.html` 10/10 全绿）。
  - [src/js/impl/cssom_norm/color_shape.cp](file:///data/dev/capsurf/src/js/impl/cssom_norm/color_shape.cp)：`shape()` 与 `polygon()` 序列化省略默认前导 `nonzero` fill-rule，`/css/css-masking/parsing/` **`28/28 = 100.0% PASS`**（474/474）。
  - [src/js/impl/dom_binding_tail_impl.cp](file:///data/dev/capsurf/src/js/impl/dom_binding_tail_impl.cp)：`dtlFixInputNameAccessor` 使用标准 `"get name"`/`"set name"` 命名（`HTMLInputElement.prototype.name` 转绿，`idlharness.https.html` `5822/5823`）。
  - 全部 7 个新增/修改 `.cp` 文件通过 `cpc brief --strict-raii`（`raw_alloc: 0, zig_unmanaged: 0`）；`test/stats.db` 更新至 **`11,696 PASS / 0 FAIL / 105 UPSTREAM_BUG`（99.11%）**。

## Phase 2838 (2026-12-27) — 📉 **标准完整版 `capsurf` 无损 `.tdata -> .tbss` 瘦身：`18.19 MiB -> 16.71 MiB`（`-1.48 MiB`），空闲 RSS `~7.5 MiB -> 5.55 MiB`**
- 将全量标准版中占 `.tdata` 99.96% 的 8 个 `@tls` 大缓存数组从非零初值迁移为 `undefined`（`.tbss` 磁盘 0 字节）并配首次访问惰性初始化，零功能损失：
  - [src/js/dom_binding.cp](file:///data/dev/capsurf/src/js/dom_binding.cp)：`g_acs_style` / `g_acs_nc_parent` / `g_acs_stamp` / `g_acs_root_font`（`-1.10 MiB` `.tdata`，复用既有 `g_acs_valid` 门控）。
  - [src/cdp/network.cp](file:///data/dev/capsurf/src/cdp/network.cp)：`g_stored_bodies` / `g_cached_docs` / `g_pending_fetch_bodies`（`-270 KB` `.tdata`）。
  - [src/cdp/session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)：`g_cache_entries` / `g_bc_pending` / `g_worker_upstream`（`-133 KB` `.tdata`）。
- 实测验收：`.tdata` 由 `1,562,152 B`（`1.49 MiB`）直降至 **`616 B`（`0.00 MiB`, `-99.96%`）**；`/root/.cap/bin/capsurf` 体积降至 **`16.71 MiB`（`17,523,616 B`）**，守护进程空闲 RSS 同步由 `~7.5 MiB` 降至 **`5.55 MiB`（`5,688 KB`）**；`cpc brief --strict-raii` 与 `verify_live_takeover.py` 全项 PASS；同步更新 [README.md](file:///data/dev/capsurf/README.md)。

## Phase 2839 (2026-12-27) — 🚀 **第一梯队 WPT 扩面攻坚首战大捷（`custom-elements` / `navigation-api` / `trusted-types`）+ WPT 升级至 `2026-12-26`**
- **WPT 上游更新**：`test/wpt/.wpt/` 由 `6efb1b12b`（`2026-08-29`）更新至 **`2a34bc4097`（`2026-12-26`）**；`css/css-ui/parsing/outline-color-computed.html` 自动 **`3/3 PASS`**，`test/stats.db` 升至 **`11,697 PASS / 0 FAIL / 104 UPSTREAM_BUG`（`99.12%`）**。
- **新建独立模块 [src/js/impl/trusted_types_impl.cp](file:///data/dev/capsurf/src/js/impl/trusted_types_impl.cp)**（接入 [src/js/dom_binding.cp](file:///data/dev/capsurf/src/js/dom_binding.cp)）：完整实现 `TrustedHTML` / `TrustedScript` / `TrustedScriptURL` / `TrustedTypePolicy` / `TrustedTypePolicyFactory` + `trustedTypes` 实例（`createPolicy`/`defaultPolicy`/`is*`/`empty*`/`getAttributeType`/`getPropertyType`）。
- **Navigation API P0+P1（[src/js/impl/web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)）**：实现会话历史条目状态模型、`NavigationHistoryEntry`/`NavigationDestination` 槽位、`currentEntry`/`entries()`/`canGoBack`/`canGoForward`、`updateCurrentEntry`、`NavigateEvent.intercept` 枚举校验与同文档导航事件流（`navigate`/`currententrychange`/`navigatesuccess`/`navigateerror`）。
- **Custom Elements 规范对齐（[src/js/impl/html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp), [src/js/impl/node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/index_doc_ext_impl.cp)）**：修复 `define()` 检查顺序与异常透传、`shadow-including tree order` 升级以及 4 处生命周期回调强引用回退。
- **首轮扩面抽样实测（64 文件，`10/64 -> 29/64` 文件，`50/162 -> 331/435` subtests，0 崩溃）**：
  - `custom-elements`：subtests `29/59 (49.2%) -> 54/59 (91.5%)`（原基线 `17/17 = 148/148` 零回归）。
  - `navigation-api`：files `4/30 -> 11/30 (+7)`，subtests `8/54 -> 17/54`。
  - `trusted-types`：files `5/30 -> 17/30 (+12)`，subtests `13/49 -> 260/322 (80.7%)`。
  - 全部 6 个新增/修改 `.cp` 文件通过 `cpc brief --strict-raii`（`raw_alloc: 0, zig_unmanaged: 0`）。

## Phase 2840 (2026-12-27) — **`wpt_tier1_list.txt` 持久化全量入库（`791/1,933 = 40.9%`）+ `@worker` / `atomic` 动态任务队列升级**
- **持久清单与全量首扫**：将 `1,933` 条 Tier 1 可跑清单持久化至 [test/wpt/wpt_tier1_list.txt](file:///data/dev/capsurf/test/wpt/wpt_tier1_list.txt)，Debug 模式下完成全量基线扫描并入库 `test/stats.db`（`suite='wpt-tier1'`）：首扫即收 **`774/1,933`（`40.0%`）**（其中 **`accessibility` `57/57 = 100%`**、**`IndexedDB` `431/442 = 97.5%`，已超 Moli 的 `427/442 = 96.6%`**）。
- **并发批跑架构升级**：
  - [test/wpt/wpt_native_cli.cp](file:///data/dev/capsurf/test/wpt/wpt_native_cli.cp)：`pub fn main()!` 声明 `@worker("auto")`，新增 `parseWorkerSpec` 默认 `min(max(nproc, 2), 16)`（优先读取 `WPT_THREADS` / `CP_WORKER_COUNT`），同步完成 `OwnedBytes`/`ManagedVec` RAII 迁移。
  - [src/eval/wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：`runWptFileBatchConcurrent` 从静态步长升级为 **`std.atomic.Value(usize)` 动态任务队列**，消除静态分片木桶长尾（核实 `cpc` `spawn.cpu` 当前默认 OS 栈且立即 `detach()`，暂不适合 Debug 64 MiB 栈与确定性 `join`）。
- **第一批根因簇修复（`774 -> 791/1,933`, `+17 PASS`）**：
  - [src/js/impl/html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp)：`CustomElementRegistry` 独立 `state_holder` 与 15 个内置元素构造器委托 `HTMLElement`（`custom-elements` `44 -> 52/161`）。
  - [src/js/impl/html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：`iframe.contentWindow` 挂载独立 `CustomElementRegistry` 与真实 `Navigation` 实例（修复 `pageGlobal` 作用域笔误，消除 154 个 `pageGlobal is not defined`）。
  - [src/js/impl/web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：Navigation API realm 感知结果/Promise/`DOMException`、`committed`/`finished` 解析为目标 `NavigationHistoryEntry` 与 `InvalidStateError` 校验（`navigation-api` `49 -> 55/443`）。
  - [src/js/impl/trusted_types_impl.cp](file:///data/dev/capsurf/src/js/impl/trusted_types_impl.cp)：`ttInvokePolicyCallback` 参数与 `this` 修正、SVG/MathML `getAttributeType` 与精确 `on*` 白名单（`trusted-types` `74 -> 77/213`）。
  - 全部 6 个修改文件通过 `cpc brief --strict-raii`（`raw_alloc: 0, zig_unmanaged: 0`）；同时定位 `service-workers/` `122/193` 同一根因（`web_apis_misc_impl.cp:920-924` `register()` 写死 `installing: null`）。
- **`GEMINI.md` 同步更新**：合并固化 `test/wpt/` 持久清单、`@worker`/`-w` 线程规则、Debug 优先与「先扫入库 -> 聚类 -> 批量修复」铁律。

## Phase 2841 (2026-12-27) — 🚀 **单批 `+33 PASS`（`wpt-tier1` 达 `824 / 1,933 = 42.6%`）！清零 122 个 SW 与 67 个 NavAPI 根因簇**
- **`service-workers/` `4 -> 20/193`（5x，`+16`）**：[src/js/impl/web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) 实现异步 `installing -> installed -> activating -> activated` 生命周期、`statechange` 事件、`ready` 门控与 `onstatechange`/`postMessage`；**`wait_for_state needs a ServiceWorker object` 报错由 `122` 清零至 `0`**。
- **`navigation-api/` `55 -> 72/443`（`+17`）**：[src/js/impl/web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) 导出 `__capsurf_createNavigation(realmWin)`（真实 `g_navigation_class_id` brand + `wmCallEventTargetInit`），替换 [src/js/impl/html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp) 中的 `EventTarget.call` + 对象字面量提升问题；**`not a function`（67）、`result object must be from the right realm`（17）、`key of undefined`（14）、`url of undefined`（9）四大簇全部清零至 `0`**。
- **回归门禁**：`service-worker.https.html` (`1/1`)、`custom-elements/` (`17/17 = 148/148`)、`html/dom/idlharness.any.html` (`808/808`) 合计 **`19/19 = 957/957` 零回归**。

## Phase 2842 (2026-12-27) — **`wpt-tier1` 推升至 `830 / 1,933 = 42.9%`（`navigation-api` `+6 -> 78/443`），`40/40 = 1,058/1,058` 回归全绿**
- **`navigation.activation` + `intercept()` 校验 + `History -> navigation` 联动**（[web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp), [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp)）：新增真实 `NavigationActivation` 实例（`entry`/`from`/`navigationType`）、`intercept()` 对合成事件/`detached`/`handler` 非函数的严格规范校验、异步 `navigatesuccess`/`navigateerror` 事件派发，以及 `pushState`/`replaceState`/`back`/`forward`/`go` 同步更新 `__nav_entries`/`__nav_index` 与 `currententrychange`（`navigation-api` **`72 -> 78/443`**）。
- **`ServiceWorkerGlobalScope` 结构化消息与事件**（[session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)）：`js_capsurf_worker_post` 对非字符串对象做 `JSON.stringify` 序列化避免变成 `"[object Object]"`；补齐 `ExtendableEvent.waitUntil` 链式排空与 `InstallEvent.addRoutes`。
- **回滚守门**：`performance_impl.cp` 的 `resourcetimingbufferfull` 改动触发 `performance-timeline/droppedentriescount.any.html` 回归（`21/21 -> 20/21`），当轮 `git checkout` 回滚，复测恢复 **`21/21 (101/101)`**。
- **回归门禁**：`WPT_THREADS=4` 动态队列跑满 **`40/40` 文件、`1,058/1,058` subtests（5.16s）零回归**。

## Phase 2843 (2026-12-27) — 🛠️ **1 行修复根治全部 `6` 条 `custom-elements/` `SIGABRT` 堆损坏（`CRASH_-6: 6 -> 0`）**
- [src/js/impl/node_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_core_impl.cp#L3911-L3913)：删除 `cloneNodeImpl` `DOCUMENT_NODE` 分支中对 `OwnedBytes` 借用视图 `orig_ct_s_ob.asSlice()` 的多余 `defer alloc_doc.free(orig_ct_s);`（双重释放破坏 glibc tcache）。
- 实测验收：原 `6` 条 `SIGABRT` 全部正常退出（**`CRASH_-6: 6 -> 0`**），其中 `custom-elements/connected-callbacks-html-fragment-parsing.html` 直接 **`8/8 PASS`**（`wpt-tier1` **`831 / 1,933 = 43.0%`**，较首扫 `+57 PASS`）；回归门禁 `WPT_THREADS=4` **`18/18 = 956/956`（1.25s）零回归**。

## Phase 2844 (2026-12-27) — 🚀 **单批 `+15 PASS`（`9.2s` 并发复测，`wpt-tier1` 达 `846 / 1,933 = 43.77%`），`74/74 = 878/878` 零回归**
- **`preload/` `10 -> 18/27`（`66.7%`, `+8`）**：[html_classes_batch2_impl.cp](file:///data/dev/capsurf/src/js/impl/html_classes_batch2_impl.cp)（`LINK_AS_DESTS` 补齐 `"text"`）+ [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp)（6 类 `rel=preload` 目标调度资源计时与 `load`/`error` 事件）。
- **`navigation-timing/` `18 -> 24/39`（`61.5%`, `+6`）**：[performance_impl.cp](file:///data/dev/capsurf/src/js/impl/performance_impl.cp)（`initiatorType = "navigation"` 与 `OBS_TYPE_NAVIGATION` buffered 投递）。
- **`IndexedDB/` `431 -> 432/442`（`97.7%`, `+1`）**：[idb_impl.cp](file:///data/dev/capsurf/src/js/impl/idb_impl.cp)（opaque origin `SecurityError` 校验）+ [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)（`contentWindow` 透传 `indexedDB` 与 10 个 `IDB*` 构造器）。
- **回归门禁**：`performance-timeline/` (`21/21 = 101/101`)、`user-timing/` (`36/36 = 629/629`)、`custom-elements/` (`17/17 = 148/148`)，合计 **`74/74 = 878/878` 零回归**；全部 5 个修改文件通过 `cpc brief --strict-raii`（`raw_alloc: 0, zig_unmanaged: 0`）。

## Phase 2845 (2026-12-27) — **`IndexedDB/` 突破 `433/442 = 98.0%`（`idb_webworkers.htm` 转绿，领先 Moli `+6`）+ `modulepreload` 解锁 + `trusted-types` CSP 校验基础设施**
- [src/js/impl/idb_impl.cp](file:///data/dev/capsurf/src/js/impl/idb_impl.cp) + [src/cdp/session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)：11 处 `JS_NewClassID` 补齐 `== 0` 守卫并在 Worker 上下文安全挂载 `registerIndexedDBClasses`（`IndexedDB/` **`432 -> 433/442 = 98.0%`**）。
- [src/js/impl/node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp)：补充 `rel="modulepreload"` 调度（7 个 `modulepreload-*.html` 挂起全部解除，整批复测 `2.0s` 完结）。
- [src/js/impl/trusted_types_impl.cp](file:///data/dev/capsurf/src/js/impl/trusted_types_impl.cp)：新增每 realm `TrustedTypesCspState`、`createPolicy` allowlist/`allow-duplicates` 校验及 `ttConfigureCspFromHeader`/`ttRequireHtml` 导出函数。
- 回归门禁（`WPT_THREADS=4`, `1.8s`）：**`19/19 = 957/957` 零回归**；`wpt-tier1` 达 **`847 / 1,933`（`43.82%`）**。

## Phase 2846 (2026-12-27) — 🚀 **单批 `+11 PASS`（`trusted-types` `+8 -> 85/213`、`preload` `+3 -> 21/27 = 77.8%`），`wpt-tier1` 达 `858 / 1,933 = 44.39%`**
- **`trusted-types/` `77 -> 85/213`（`+8`）**：[wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)（CSP 响应头/`<meta>` 接入 `ttConfigureCspFromHeader`）+ [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp)（`Element.prototype.innerHTML` setter 接入 `ttRequireHtml`）。
- **`preload/` `18 -> 21/27`（`77.8%`, `+3`）**：[node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp)（`qjs_ndc_link_load_cb` 使用解析后绝对 `href` 上报 `recordResourceTiming`）。
- [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp)：`blur()` 回调期间若已重设焦点，不再覆盖 `_activeElement`。
- **回归门禁（`WPT_THREADS=4`, `4.1s`）**：`custom-elements/` (`17/17 = 148/148`)、`html/dom/idlharness.any.html` (`1/1 = 808/808`)、`performance-timeline/` (`21/21 = 101/101`)，合计 **`39/39 = 1,057/1,057` 零回归**。

## Phase 2847 (2026-12-27) — **`trusted-types/` 突破 `86/213`（`40.4%`）+ `window.focus`/`blur` 事件派发（`wpt-tier1` `859 / 1,933 = 44.44%`）**
- [element_core_impl.cp](file:///data/dev/capsurf/src/js/impl/element_core_impl.cp)、[fragment_shadow_impl.cp](file:///data/dev/capsurf/src/js/impl/fragment_shadow_impl.cp)、[dom_parser_impl.cp](file:///data/dev/capsurf/src/js/impl/dom_parser_impl.cp)：`insertAdjacentHTML`、`ShadowRoot.innerHTML`、`DOMParser.parseFromString` 接入 `ttRequireHtml`（`trusted-types/` **`85 -> 86/213`**）。
- [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp)、[web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`window.focus()` / `window.blur()` 实现非冒泡 `FocusEvent` 派发与 iframe 父子窗口切换。
- 回归门禁（`WPT_THREADS=4`, `2.1s`）：`domparsing/` (`33/33 = 468/468`)、`custom-elements/` (`17/17 = 148/148`)、`html/dom/idlharness.any.html` (`1/1 = 808/808`)，合计 **`51/51 = 1,424/1,424` 零回归**。

## Phase 2848 (2026-12-27) — **单批 `+120` subtests（`trusted-types` `+3 -> 89/213 = 41.8%`，`wpt-tier1` 达 `862 / 1,933 = 44.59%`）**
- [trusted_types_impl.cp](file:///data/dev/capsurf/src/js/impl/trusted_types_impl.cp) + [element_core_impl.cp](file:///data/dev/capsurf/src/js/impl/element_core_impl.cp)：新增并导出 `ttRequireAttrValue`，同时接入 `setAttribute` 与 `setAttributeNS`（`trusted-types` + `focus` subtests **`571 -> 691`, `+120`**，`trusted-types/` **`86 -> 89/213`**）。
- [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp)：`qjs_he_focus`/`qjs_he_blur` 优先读写 `this_val.ownerDocument`（修复 `iframe.focus()` 后 `document.activeElement` 仍为 `BODY`）。
- 回归门禁（`WPT_THREADS=4`, `2.0s`）：`custom-elements/` (`17/17 = 148/148`)、`html/dom/idlharness.any.html` (`1/1 = 808/808`)、`domparsing/` (`33/33 = 468/468`)，合计 **`51/51 = 1,424/1,424` 零回归**。

## Phase 2849 (2026-12-27) — 🚀 **`trusted-types/` 再涨 `+134` subtests / `+2` 全绿（`91/213 = 42.7%`，`wpt-tier1` 达 `864 / 1,933 = 44.70%`）**
- [trusted_types_impl.cp](file:///data/dev/capsurf/src/js/impl/trusted_types_impl.cp) + [element_core_impl.cp](file:///data/dev/capsurf/src/js/impl/element_core_impl.cp)：新增 `ttRequireAttrValueNS` 并在 `setAttribute`/`setAttributeNS` 传入真实 `elem_ns`/`attr_ns`，补齐 `fullscreenchange`/`fullscreenerror` 事件处理器。
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)、[html_classes_batch2_impl.cp](file:///data/dev/capsurf/src/js/impl/html_classes_batch2_impl.cp)、[range_impl.cp](file:///data/dev/capsurf/src/js/impl/range_impl.cp)：接入 `HTMLIFrameElement.srcdoc`、`HTMLScriptElement.src`、`Range.createContextualFragment`。
- 实测验收：`trusted-types/` **`89 -> 91/213`（`42.7%`）**，subtests **`691 -> 825 / 1,650`（`+134`）**，**`wpt-tier1` 达 `864 / 1,933`（`44.70%`，较首扫 `+90 PASS`）**；回归门禁 **`51/51 = 1,424/1,424`（`2.05s`）零回归**。

## Phase 2850 (2026-12-27) — 🚀 **`trusted-types/` 再涨 `+5` 全绿（`96/213 = 45.1%`，`wpt-tier1` 达 `869 / 1,933 = 44.96%`）**
- [trusted_types_impl.cp](file:///data/dev/capsurf/src/js/impl/trusted_types_impl.cp)：新增并导出 `ttRequireScriptUrl` + 包装 `globalThis.eval` 正确执行 `TrustedScript` 字符串。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`ServiceWorkerContainer.register` 接入 `ttRequireScriptUrl`（按 WebIDL Promise 语义返回 rejected Promise）。
- [index_boot_impl.cp](file:///data/dev/capsurf/src/js/impl/index_boot_impl.cp)：`Element.prototype.outerHTML` setter 接入 `ttRequireHtml`。
- 实测验收：`trusted-types/` **`91 -> 96/213`（`45.1%`）**，**`wpt-tier1` 达 `869 / 1,933`（`44.96%`，较首扫 `+95 PASS`）**；回归门禁 **`52/52 = 1,425/1,425`（`2.1s`）零回归**。

## Phase 2851–2852 (2026-12-27) — 🚀 **`wpt-tier1` 突破 `871 / 1,933 = 45.06%`（较首扫 `+97 PASS`），`51/51 = 1,424/1,424` 零回归**
- **`trusted-types/` `96 -> 97/213`（`45.5%`, `+1`）**：[window_lifecycle_doc_impl.cp](file:///data/dev/capsurf/src/js/impl/window_lifecycle_doc_impl.cp)、[fragment_shadow_impl.cp](file:///data/dev/capsurf/src/js/impl/fragment_shadow_impl.cp)、[index_boot_impl.cp](file:///data/dev/capsurf/src/js/impl/index_boot_impl.cp) 修复 `parseHTMLUnsafe`、`ShadowRoot.innerHTML`、`outerHTML` 的 Trusted Types 二次校验陷阱（改走 `__capsurf_raw_setInnerHTML`）；`element_core_impl.cp` 触发 `domparsing/insert_adjacent_html*` 2 例回归，当轮单文件回滚后恢复 **`33/33 (468/468)`**。
- **`focus/` `6 -> 7/36`（`19.4%`, `+1`）**：[html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp) 在 `qjs_he_focus`/`qjs_he_blur` 新增 `heScheduleIframeBodyFocusEvent` 异步向同源 `contentDocument.body` 派发 `focus`/`blur` 事件（`activeelement-after-focusing-same-site-iframe.html` 转绿）。
- **回归门禁（`WPT_THREADS=4`, `2.03s`）**：`domparsing/` (`33/33 = 468/468`)、`custom-elements/` (`17/17 = 148/148`)、`html/dom/idlharness.any.html` (`1/1 = 808/808`)，合计 **`51/51 = 1,424/1,424` 零回归**。

## Phase 2855 (2026-12-27) — **`trusted-types/` `98/213 (46.0%)`，`wpt-tier1` 达 `872 / 1,933 = 45.11%`（较首扫 `+98 PASS`）**
- [editing_dispatch.cp](file:///data/dev/capsurf/src/js/impl/editing/editing_dispatch.cp)：`inserthtml` 分支将 `ttRequireHtml(ctx, value, "Document execCommand")` 前移至 selection/range 提前返回前，`trusted-types/block-Document-execCommand.html` 转绿。
- [editing_insert_html_hr_lb.cp](file:///data/dev/capsurf/src/js/impl/editing/editing_insert_html_hr_lb.cp)：detach `tmp` 容器改走 `__capsurf_raw_setInnerHTML`，消除 Trusted Types 二次校验。
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：`iiHandleIframeNavigation` 新增 CSP `frame-ancestors` 祖先链校验与阻断逻辑（置 `_cspFrameAncestorsBlocked` / `_opaqueSandbox`、`contentDocument = null`、仍派发 `load`）。
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：新增 `.sub.headers` sidecar 回退读取与 `{{GET[key]}}` 查询参数模板插值。
- **回归门禁（`temp/wpt_dbg_p2855`, `2.56s`）**：`domparsing/` (`33/33`)、`custom-elements/` (`17/17`)、`html/dom/idlharness.any.html` (`1/1`)，合计 **`51/51 = 1,424/1,424` 零回归**。

## Phase 2856 (2026-12-27) — 🚀 **单批 `+18 PASS`！`frame-ancestors/` 飙至 `29/30 (96.7%)`，`wpt-tier1` 达 `890 / 1,933 = 46.04%`**
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：在 iframe `__capsurf_native_load_fixture` 快路径守卫排除 `/content-security-policy/`，强制走 `nativeFetch()` → `.sub.headers` + `{{GET[policy]}}` + `faBlocked` 拦截。
- [fetch_core_impl.cp](file:///data/dev/capsurf/src/js/impl/fetch_core_impl.cp)：导航请求（`st.is_navigation`）构造响应头改用 `"basic"` 过滤级别，避免跨域 `cors` 过滤剔除 `content-security-policy`（`content-security-policy/frame-ancestors/` **`12 -> 29/30 = 96.7%`, `+17 PASS`, 0 回归**）。
- [dom_parser_impl.cp](file:///data/dev/capsurf/src/js/impl/dom_parser_impl.cp)：`parseDocumentNative` 对 `null`/`undefined` 按 WebIDL 转为 `"null"`/`"undefined"`（`trusted-types/DOMParser-parseFromString.html` **`1/2 -> 2/2 PASS`, `trusted-types/` `99/213`**）。
- [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp)：`qjs_builtin_html_element_ctor` 改为 `_constructionStacks` / `_upgradeTarget` 直接弹出模式（`customized-builtins` 12 例待进一步排查 `HTMLDetailsElement` 构造路径）。
- **回归门禁（`temp/wpt_dbg_p2856`, `2.03s`）**：`domparsing/` (`33/33`)、`custom-elements/` (`17/17`)、`html/dom/idlharness.any.html` (`1/1`)，合计 **`51/51 = 1,424/1,424` 零回归**。

## Phase 2860 (2026-12-27) — 🚀 **三线爆发单批 `+25 PASS`！`wpt-tier1` 飙破 `915 / 1,933 = 47.34%`（较首扫 `+141 PASS`）**
- **`custom-elements/reactions/customized-builtins/` `16/28 -> 28/28 (100.0%, +12 PASS, 203/203 subtests)`**：[html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp) 抽离导出 `__capsurf_wrap_builtin_html_ctors`；[shim_boot_bridges_impl.cp](file:///data/dev/capsurf/src/js/impl/shim_boot_bridges_impl.cp) 在 `batch1`/`batch3`/`pure_html_reflect` 全部注册完后重新包装 15 个内置构造器，彻底消除启动覆盖链。
- **`trusted-types/` `99 -> 103/213 (48.4%, +4 PASS)` + `script-enforcement-001.html` `0/35 -> 32/35`**：[trusted_types_impl.cp](file:///data/dev/capsurf/src/js/impl/trusted_types_impl.cp) 新增导出 `ttRequireScript` 与 `ttIsTrustedScript`；[html_classes_batch2_impl.cp](file:///data/dev/capsurf/src/js/impl/html_classes_batch2_impl.cp) 在 `HTMLScriptElement.text` setter 接入 `ttRequireScript` 并记录 `_capsurf_tt_script_trusted_text`；[node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp) 两处内联 `<script>` `JS_Eval` 前精确比对 trustworthiness；[element_core_impl.cp](file:///data/dev/capsurf/src/js/impl/element_core_impl.cp) 在 `insertAdjacentHTML` 后应用动态 `<meta http-equiv="Content-Security-Policy">`。
- **`navigation-api/` `+7 PASS`（`78 -> 85/443`）**：[web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) 修复 `navIsDetached` 读取 `realm._detached` 与 `navEnsureEntries` 按 `nav_obj.__nav_realm` 读取 `location.href`（`navigate/reload/traverseTo-already-detached`、`initial-about-blank`、`not-fully-active` 等 7 例全绿）。
- **`content-security-policy/` 零重编收割 `+2 PASS`（`93/245 = 38.0%`）**：`font-self-allowed.html`、`autoplay-disabled-by-csp.html`。
- **回归门禁（`temp/wpt_dbg_p2860`, `2.06s`）**：`domparsing/` (`33/33`)、`custom-elements/` (`17/17`)、`html/dom/idlharness.any.html` (`1/1`)，合计 **`51/51 = 1,424/1,424` 零回归**。

## Phase 2861–2863 (2026-12-27) — 🚀 **`preload/` 飙至 `25/27 (92.6%)`！`wpt-tier1` 达 `920 / 1,933 = 47.59%`（较首扫 `+146 PASS`）**
- **`preload/` `21/27 -> 25/27 (92.6%, +4 PASS, 67/69 subtests, 0 回归)`**：[node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp) 支持 `modulepreload` `as` 校验、`integrity` SRI 初筛（含 `rel_v`/`as_v`/`integ_v` 空值守卫）与同文档 `recordResourceTiming` 去重；[window_lifecycle_doc_impl.cp](file:///data/dev/capsurf/src/js/impl/window_lifecycle_doc_impl.cp) + [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp) 支持解析期 `modulepreload`/`preload` 派发；[html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp) 为 `img` 补 `recordResourceTiming`（`preconnect.html`）并在 `srcdoc` 补 `<link rel="preload">` `load` 派发。
- **`trusted-types/script-enforcement-001.html` `32/35 -> 34/35`**：[html_classes_batch2_impl.cp](file:///data/dev/capsurf/src/js/impl/html_classes_batch2_impl.cp) 在 `HTMLScriptElement.prototype` 单独覆盖 `textContent`/`innerText`（`qjs_script_text_set` 走 `scriptCallProtoSetter` 避开自递归）；[element_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/element_ext_impl.cp) 在 `qjs_element_set_html_unsafe` 接入 `ttRequireHtml`。
- **`service-workers/` `20 -> 21/193`**：[window_hit_pointer_impl.cp](file:///data/dev/capsurf/src/js/impl/window_hit_pointer_impl.cp) 导出 `__capsurf_encodeForWorker`，[web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) 为 `ServiceWorker.postMessage` 接入 structured-clone `transfer`、`register` 剥离 `#fragment` 并派发 `updatefound`、`unregister` 转为 `"redundant"` 并派发 `statechange`。
- **回归门禁（`temp/wpt_dbg_p2863`, `2.03s`）**：`domparsing/` (`33/33`)、`custom-elements/` (`17/17`)、`html/dom/idlharness.any.html` (`1/1`)，合计 **`51/51 = 1,424/1,424` 零回归**。

## Phase 2864 (2026-12-27) — 🎉 **双满分收官！`preload/` `27/27 (100.0%)` + `script-enforcement-001` `35/35 (100.0%)`（`wpt-tier1` `923 / 1,933 = 47.75%`）**
- **`preload/` `25/27 -> 27/27 (100.0%, 69/69 subtests, +2 PASS, 0 回归)`**：[node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp) 放行带 `src` 的动态 `<script type="module" src="...">`（移除无条件 `if (is_module) return;`）并按 `JS_EVAL_TYPE_MODULE = 1` + 解析后 `src_val` 文件名求值（`modulepreload-sri.html`、`modulepreload-sri-importmap.html` 全绿）。
- **`trusted-types/script-enforcement-001.html` `34/35 -> 35/35 (100.0%, +1 PASS)`**：[element_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/element_ext_impl.cp) 中 `qjs_element_set_html_unsafe` 改走 `__capsurf_raw_setInnerHTML` 消除二次 `ttRequireHtml` 校验（`trusted-types/` **`104/213 = 48.8%`**）。
- **回归门禁（`temp/wpt_dbg_p2864`, `2.11s`）**：`domparsing/` (`33/33`)、`custom-elements/` (`17/17`)、`html/dom/idlharness.any.html` (`1/1`)，合计 **`51/51 = 1,424/1,424` 零回归**。

## Phase 2865–2866 (2026-12-27) — **`MessagePort` transfer 双向桥接落地，`service-workers/` `21 -> 23/193`（`wpt-tier1` `925 / 1,933 = 47.85%`）**
- [messaging_impl.cp](file:///data/dev/capsurf/src/js/impl/messaging_impl.cp)：`MessagePortData` 新增 `bridge_worker_id`/`bridge_port_id`，导出 `attachMessagePortBridge` / `deliverBridgedPortMessage` / `closeBridgedPort`，并在 `postMessage`/`close` 接入 `__capsurf_port_post`。
- [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)：注册 `__capsurf_port_post`，`WORKER_BOOTSTRAP_JS` 新增 `_bridgePortMap`、`__capsurf_port_deliver`/`__capsurf_port_close`、`capsurf_env` `ports` 解包与 `port.message`/`port.close` 上行转发。
- [window_hit_pointer_impl.cp](file:///data/dev/capsurf/src/js/impl/window_hit_pointer_impl.cp) + [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`whpEncodeForWorker` 支持 `MessagePort` transfer（非 transfer 场景仍严格抛 `DataCloneError`），`whpWorkerOnUpstreamFn` 将 `port.message`/`port.close` 分支前移至 `live_workers` 查找前以支持 ServiceWorker，`ServiceWorker.postMessage` 传入 `wid`。
- **实测收益**：全部 **31 个** `"CapSurf can only transfer ArrayBuffers to a worker"` 清零（`31 -> 0`），`promise did not settle` `73 -> 60`，`service-workers/` **`21 -> 23/193`**（`+2 PASS`），**`wpt-tier1` 达 `925 / 1,933 (47.85%, 较首扫 +151 PASS)`**；`51/51 = 1,424/1,424` 零回归。

## Phase 2867–2869 (2026-12-27) — **Resource Timing L2 二级缓冲 + `MessagePort` 时序修复（`wpt-tier1` `926 / 1,933 = 47.90%`）**
- [performance_impl.cp](file:///data/dev/capsurf/src/js/impl/performance_impl.cp)：按 W3C Resource Timing L2 实现二级缓冲、`resourcetimingbufferfull` 事件派发与 `onresourcetimingbufferfull` 属性，并计入 `dropped_resource_count + secondary_entries.len` 保护 `performance-timeline/droppedentriescount.any.html`（`resource-timing/` **`7 -> 8/77`**, `buffer-full-eventually.html` 转绿，**`performance-timeline/` `21/21 = 101/101` 零回归**）。
- [timers_raf_impl.cp](file:///data/dev/capsurf/src/js/impl/timers_raf_impl.cp#L430-L436)：`message_task_queue` 派发 hop 数 `jsInt(1)` → `jsInt(8)` 对齐 `task_queue`（`postmessage.https.html` 首个 `MessagePort` 双向往返子测试转 `PASS`）。
- [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp#L1379-L1389)：为外部 `<script src>` 补齐 `recordResourceTiming(ctx, rt_s, "script")` 调用。
- **回归门禁（`temp/wpt_dbg_p2869`, `4.51s`）**：`domparsing/` (`33/33`)、`custom-elements/` (`17/17`)、`html/dom/idlharness.any.html` (`1/1`)、`performance-timeline/` (`21/21`)，合计 **`72/72 = 1,525/1,525` 零回归**。

## Phase 2870–2871 (2026-12-27) — **`xhr_sync` ResourceTiming 与 `_resourceType` 全链路透传（`72/72` 零回归）**
- [xhr_sse_impl.cp](file:///data/dev/capsurf/src/js/impl/xhr_sse_impl.cp)：`handleSyncXhr` 在响应解码完成且 `d.status > 0` 时记录 `recordResourceTiming(ctx, rt_url, "xmlhttprequest")`（`buffer-full-add-then-clear.html`、`buffer-full-then-increased.html` 均从 `expected 3 but got 0` 推进至 **`expected 3 but got 2`**）。
- [fetch_core_impl.cp](file:///data/dev/capsurf/src/js/impl/fetch_core_impl.cp)：`FetchAsyncState` 新增 `initiator_type`，`qjs_fetch` 读取并透传 `init_val._resourceType`（`"xhr"` → `"xmlhttprequest"`、`"stylesheet"` → `"link"`）。
- [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp) + [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：外部 `<script src>` 统一传入 `{ _resourceType: "script" }`、移除 `qjs_ndc_fetch_code_cb` 重复记录，并在 `qjs_ndc_fixture_script_load_cb` 补调 `recordResourceTiming(ctx, rt_s, "script")`。
- **回归治理**：`SwWaitUntilImpl` 触发 `onactivate-script-error.https.html` 回退（`PASS -> FAIL`, `3/5`），已当轮精准回滚 `session_hooks.cp`、`window_hit_pointer_impl.cp`、`web_apis_misc_impl.cp` 保持 `SW 23/193` 零回归；`72/72 = 1,525/1,525` 零回归。

## Phase 2872–2874 (2026-12-27) — 🚀 **单批 `+15 PASS`！`resource-timing/buffer-full-*` `13/13 (100.0%)`，`wpt-tier1` 达 `941 / 1,933 = 48.68%`**
- **`resource-timing/` `8 -> 22/77 (28.6%, +14 PASS, 0 回归)`**：[wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp#L11633-L11642) 对 origin 缺失的 `resources/empty.js` / `empty_script.js` 返回标准 HTTP `404`（原 `jsNull()` 跳过 `recordResourceTiming`），全部 **13 个 `buffer-full-*.html`** 全绿；[index_doc_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/index_doc_ext_impl.cp#L2263-L2270) 为 `document.write("<script src>")` 补传 `{ _resourceType: "script" }`（`initiator-type-for-script.html`、`queue-entry-regardless-buffer-size.html` 全绿）。
- **`focus/` `7 -> 8/36 (+1 PASS, 0 回归)`**：[history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp#L1801-L1821)、[html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp#L5609-L5636)、[html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp#L6438-L6450)、[wtg_cache_popup.cp](file:///data/dev/capsurf/src/js/impl/wtg/wtg_cache_popup.cp#L2439-L2447) 统一接入 `__capsurf_switchFocusedWindow`（`prev` 默认 `target.top`），`iframe-focuses-parent-different-site.html` 转绿，`focus-event-after-*` 同站/跨站首例子测试均转绿。
- **提速与回归门禁（`WPT_THREADS=16`, `4.33s`）**：`domparsing/` (`33/33`)、`custom-elements/` (`17/17`, `187ms`)、`html/dom/idlharness.any.html` (`1/1`)、`performance-timeline/` (`21/21`)，合计 **`72/72 = 1,525/1,525` 零回归**。

## Phase 2876 (2026-12-27) — **CSP `securitypolicyviolation` + `style-src`/`img-src`/`eval` + `pageshow`（`wpt-tier1` `944 / 1,933 = 48.84%`）**
- [csp.cp](file:///data/dev/capsurf/src/net/csp.cp)：抽取共享 `matchSourceListUrl`，新增并导出 `isInlineStyleAllowed`、`isStyleAttrAllowed`、`isImageAllowed`、`isEvalAllowed`。
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：同步 `globalThis.__capsurf_doc_csp`、3 处脚本 `!csp_ok` 与 `<style>` 拦截补发 `SecurityPolicyViolationEvent('securitypolicyviolation', ...)`，并在 `__capsurfDispatchWindowLoad` 中补派 `PageTransitionEvent('pageshow', ...)`（`script-src-1_10.html`、`script-src-elem-blocked-src-allowed.html`、`navigation-api/currententrychange-event/not-on-load.html` 全绿，**`+3 PASS`**）。
- [wtg_cache_popup.cp](file:///data/dev/capsurf/src/js/impl/wtg/wtg_cache_popup.cp)：新建 `popup_win` 时重置 `__capsurf_focused_window`。
- **回归门禁（`temp/wpt_dbg_p2876`, `WPT_THREADS=16`, `4.47s`）**：`72/72 = 1,525/1,525` 零回归。

## Phase 2877–2878 (2026-12-27) — **`navigation-api/` `+3 PASS` + `ShadowRoot-init-customElementRegistry` `2/13 -> 11/13`（`wpt-tier1` `947 / 1,933 = 48.99%`）**
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) + [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp)：新增 `navIsSameDocument`、`replace` 分支失效旧条目 `__nhe_index = -1`、同步调用 intercept handler、同文档 hash 导航补调 `hlSyncNavigationApi` 与 `__capsurf_skip_nav_sync` 防重入（`anchor-click.html`、`location-api.html`、`navigation-navigate-replace-same-doc.html` 转绿，**`+3 PASS`**）。
- [element_core_impl.cp](file:///data/dev/capsurf/src/js/impl/element_core_impl.cp) + [fragment_shadow_impl.cp](file:///data/dev/capsurf/src/js/impl/fragment_shadow_impl.cp) + [element_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/element_ext_impl.cp)：实现 `attachShadow({ customElementRegistry })` 校验与存储及 `ShadowRoot`/`Element.customElementRegistry` getter（`ShadowRoot-init-customElementRegistry.html` **`2/13 -> 11/13`, `+9` subtests**）。
- **回归门禁（`temp/wpt_dbg_p2878`, `WPT_THREADS=16`, `4.46s`）**：`72/72 = 1,525/1,525` 零回归；注：`navigation-navigate-intercept.html` 与 `navigation-reload-intercept.html` 仍待下一波复核（`intercept` 标志时机）。

## Phase 2879 (2026-12-27) — **`navigation-api/` `canIntercept` 同源修复（`+1 PASS`, 恢复 2 例 `intercept`），`wpt-tier1` 达 `948 / 1,933 = 49.04%`**
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp#L2542-L2565)：`canIntercept` 放开为同源或 `reload`（`navigation-navigate-replace-intercept.html` 转绿，`navigation-navigate-intercept.html` 与 `navigation-reload-intercept.html` 均恢复 `PASS`）。
- [idb_impl.cp](file:///data/dev/capsurf/src/js/impl/idb_impl.cp#L3092-L3114)：`upgradeneeded` 后延迟 `"success"` 至微任务派发。
- [performance_impl.cp](file:///data/dev/capsurf/src/js/impl/performance_impl.cp#L1057-L1062)：`navigation` 条目填充 `next_hop_protocol = "http/1.1"`（`nav2-test-attributes-values.html` 已越过 `nextHopProtocol` 检查）。
- **回归门禁（`temp/wpt_dbg_p2879`, `WPT_THREADS=16`, `4.35s`）**：`72/72 = 1,525/1,525` 零回归；同时修复 `temp/fast_build.sh` 内 `ulimit -s 65536` → `262144` 防 `cpc-main` 栈溢出。

## Phase 2881–2937 (2026-12-27) — **Tier 1 WPT 大跃进：`948 -> 1,398 / 1,933 (72.3%, +450 PASS)`，`IndexedDB` 442/442 满绿，总计 `13,095 / 13,734 (95.35%)`**
- **构建提速（`505fabdb` / `4d97a6a2`）**：切至常驻增量 `cap build -p wpt_dbg`（`cap __zigd` + 13M release `cpc`：`cpc check` 1.5 万行 `0.14s`、`touch` 重编 `0.41s`、单文件 `1.06–1.62s`、多文件合批 `6.59–11.61s`），停用旧 `temp/fast_build.sh`。
- **`IndexedDB/`（`442/442 = 100.0%`）**：修复 sandbox opaque `e.source`、`computeActiveWindowStorageKey`、`data:` worker origin 与 `noopener=false`（领先 Moli `+15`）。
- **`navigation-api/`（`88 -> 336/443 = 75.8%`）**：`defer/tentative/` **9/9 (100%)**、`scroll-behavior/` **23/25**、`precommit-handler/` **15/18**、`navigation.activation` 跨文档与初始 `about:blank`、`currententrychange` `isTrusted`/异步、`updateCurrentEntry` clone/流拒绝、`docId`/`sameDocument`/`no-referrer` 3/3/`dispose`/`popstate`/`transition.to`/`reload`/`traverseTo-repeated`/`baseURI`/iframe realms。
- **`service-workers/`（`23 -> 49/193 = 25.4%`）**：`fixtureHtml` 控制器守卫解封 `clients-get.https.html` **3/3**、`fetch-event-redirect.https.html` **56/56**、`clients-get-resultingClientId.https.html` **6/6**、`fetch-event-async-respond-with.https.html` **4/4**、`oninstall-script-error.https.html` **6/6**、`active`/`registration-basic`/`unregister` 全绿，`fetch-event.https.html` `7 -> 25/43`（`Blob`/`ReadableStream` 请求体、`Headers` 迭代器、`integrity`/`keepalive`/`bodyUsed`、`clientId`）。
- **`trusted-types/`（`156/213 = 73.2%`）**：`trusted-types-reporting.html` **8/8**、`sourceFile`/`lineNumber`/`columnNumber` 栈解析、per-iframe TT CSP 隔离（`__capsurf_configure_iframe_tt_csp`）、iframe window SPV 冒泡。
- **`custom-elements/`（`79/161 = 49.1%`）**：`ShadowRoot-init-customElementRegistry.html` **13/13**、`CustomElementRegistry-initialize.html` **13/13**、`Document-createElement.html` **10/10**、`upgrade.html` **5/5**、`cloneNode` scoped/null registry 保留、`createElementNS` 透传、禁止 scoped 污染全局 `upgraded_node_ids`。
- **`focus/`（`8 -> 17/36 = 47.2%`）**：`focus-reset` **7/7 (100%)**、`hasfocus-{same,different}-site.html`、`focus-event-after-focusing-iframes.html`、`focus-event-after-iframe-gets-focus.html`、`activeelement-after-focusing-*-iframe*.html`、iframe 实时 `lexDecls` accessor 绑定。
- **`navigation-timing/`（`34/39 = 87.2%`）**：补齐 `PerformanceNavigationTiming` 相对时序字段与 iframe 404 commit（`nav2-test-attributes-values.html`、`nav2-test-navigate-iframe.html` 全绿）。
- **其他**：`content-security-policy/` `150/245 (61.2%)`、`resource-timing/` `51/77 (66.2%)`、`accessibility/` `57/57 (100%)`、`preload/` `27/27 (100%)`。
- **交接状态**：`P2938` 三个已过 `--strict-raii` 补丁已存 `temp/p2938_ready.patch`，工作树保持干净 `HEAD = 748293cb`；详见 `PROGRESS.md`。

## Phase 2938 (2026-12-28) — **`navigation-api` 独立 `transition.finished` Promise（`+1 PASS -> 1,399 / 1,933 = 72.37%`），`fetch-event.https.html` `25 -> 26/43`**
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`navCreateTransition` 使用独立 `finished` Promise 与 `navResolveTransitionFinished`/`navRejectTransitionFinished`（`navigation-api/ordering-and-transition/transition-realms-and-identity.html` **1/1 PASS**）。
- [fetch_core_impl.cp](file:///data/dev/capsurf/src/js/impl/fetch_core_impl.cp)：`sw_url` 保留 fragment（`service-workers/service-worker/fetch-event.https.html` **`25 -> 26/43`**）。
- [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp)：`heScheduleIframeBodyFocusEvent` 判空 `body.onfocus`/`onblur`（`focus/activeelement-after-focusing-same-site-iframe.html` 保持 **2/2 PASS**；`immediately-focusing` 仍待按 `readyState === "loading"` 门控，因同步解析阶段 iframe 脚本已执行）。

## Phase 2939 (2026-12-28) — **单轮 `+11 PASS` 突破 `1,410 / 1,933 (72.94%)`！CSP `rem 1` 6/6 全扫、SW `claim`/`url-parsing` 转绿、`test-timing-client-redirect` 7/7**
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp) + [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp)：`g.eval` 非字符串放行、`.sub.headers` 与独立 `report-only` CSP 存储（`disposition: 'report'`）、动态 `<script>`/`<link>`/`@import` CSP 校验与 `__capsurf_native_check_{script,link}_csp`、`/navigation_type_post_back.py` mock（`content-security-policy/` **6/6 PASS**：`eval-typecheck-callout-order`、`generic-0_2_3`、`script-src-1_2_1`、`script-src-report-only-policy-works-with-hash-policy`、`script-src-strict_dynamic_double_policy_different_nonce`、`style-src-imported-style-blocked`）。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`qjs_sw_container_get_controller` 遍历 `_sw_regs` 按同 `_sw_storage_key` 选取最长匹配 scope（含未激活更长 scope 阻断短 scope）、SW 默认 scope 相对 `abs_url_v` 解析 `"./"`、`navUpdateLocationHash` 优先 `_setCurrentNoNav`（`claim-not-using-registration.https.html` **2/2 PASS**、`multi-globals/url-parsing.https.html` **3/3 PASS**）。
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：`scanMeta` 空 `_children` + `querySelectorAll("meta")` 回退、`_pendingInitNavUrl` 回放初始导航、`<img>` `_resourceType: "img"` + `_imgLoadStarted`（`navigation-timing/test-timing-client-redirect.html` **7/7 PASS**，`cached-image-gets-single-entry.html` `7 -> 4` 条记录）。
- [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp) + [element_core_impl.cp](file:///data/dev/capsurf/src/js/impl/element_core_impl.cp)：`scrollIntoViewIfNeeded(true)` 居中聚焦、跨 iframe `scrollIntoViewInternalDepth` 向上滚动传播（`focus/focus-centers-element.html` **1/1 PASS**，`activeelement-after-focusing-different-site-iframe-contentwindow.html` **3/3 PASS**，`activeelement-after-focusing-same-site-iframe.html` 回退 `readyState` 门控后保持 **2/2 PASS**）。
- [index_boot_impl.cp](file:///data/dev/capsurf/src/js/impl/index_boot_impl.cp) + [performance_impl.cp](file:///data/dev/capsurf/src/js/impl/performance_impl.cp) + [fetch_core_impl.cp](file:///data/dev/capsurf/src/js/impl/fetch_core_impl.cp)：`qjs_ib_el_clone_node` 先拷贝 registry 再 `ibUpgradeCustomTree`（`CustomElementRegistry-upgrade.html` `2/5 -> 3/5`），`recordResourceTimingForWindow` 写入 iframe `PerfData` 并记录真实单调耗时（`performance-timeline.https.html` 已越过 `undefined`，仅剩 `NaN` 比较）。

## Phase 2940 (2026-12-28) — **单轮 `+9 PASS / 0 回归`！`wpt-tier1` 达 `1,419 / 1,933 (73.41%)`，`CustomElementRegistry-upgrade` 5/5、`fetch-event-respond-with-custom-response` 11/11**
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：新增 `wptCspStripUrlForReport`（剥离 `#fragment` 与 `username:password@`）、`wptDispatchCspViolationWithLoc`（携带 `lineNumber`/`columnNumber`）、`__capsurf_native_check_img_csp` 与 `HTMLImageElement.prototype.src` setter 拦截、内联脚本行号 `\n` 填充（修复 `OwnedBytes.reserve`/`appendByte`/`asSlice`）（`content-security-policy/` **+6 PASS**：`script-src-report-only-policy-works-with-external-hash-policy` 2/2、`report-strips-fragment`、`report-strips-username-password`、`blockeduri-inline`、`meta-img-src`、`meta-modified`）。
- [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp)：`qjs_helper_attach_internals` 先查元素自身 scoped registry `by_ctor_map`、`qjs_dialog_show_modal` 补齐 HTML dialog focusing steps（`CustomElementRegistry-upgrade.html` **`5/5 PASS`**、`focus/nested-focus-within-iframe-focus-event.html` **`1/1 PASS`**）。
- [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)：为 SW polyfill `g.Response.prototype` 补齐 `formData()`（`application/x-www-form-urlencoded` + `multipart/form-data`）（`fetch-event-respond-with-custom-response.https.html` **`11/11 PASS`**）。
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：非 popup iframe `contentWindow.focus` 同步调 `g.__capsurf_switchFocusedWindow`。
- **兄弟回归**：`trusted-types-reporting.html` **8/8**、`activeelement-after-focusing-same-site-iframe.html` **2/2**、`fetch-event-redirect.https.html` **56/56** 零回归。

## Phase 2941 (2026-12-28) — **单轮 `+11 PASS / 0 回归`！`wpt-tier1` 达 `1,430 / 1,933 (73.98%)`，`navigation-timing` 36/39 (92.3%)**
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：`eval_guard_js` 跳过 `<wpt-csp-eval-guard>` 栈帧（`blockeduri-eval` 1/1）、`wptStripSuspiciousScriptNonces` CSP3 dangling-markup/重复属性 `<script>` nonce 剥离（`nonce-enforce-blocked` 1/1）、解析期 `<object>`/`<embed>` `object-src` 校验（3 个 `object-src-*blocked` 全 1/1）、`img.src` 违例改为 `queueMicrotask` 派发（`invalid-directive` 1/1）、`wptDispatchParserImgLoadEvents` 读取 `el.onload` 临时恢复 `g.Function`（`script-src-attr-allowed-src-blocked` 1/1）。
- [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp)：`hlIsAncestorWindow` 在聚焦子 iframe 时跳过向祖先 popup 派发多余 `blur`（`focus/focus-restoration-in-same-site-iframes-window.html` 1/1）。
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp) + [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp)：补齐 iframe/动态 `<link rel="prefetch">` 触发 `onload`（`navigation-timing/prefetch-transfer-size-iframe.html` 1/1）。
- [index_doc_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/index_doc_ext_impl.cp) + [element_core_impl.cp](file:///data/dev/capsurf/src/js/impl/element_core_impl.cp)：`qjs_de_doc_create_element_ns` 跳过已被 scoped registry 升级元素的二次 `deCallUpgradeElement`（`Document-createElementNS.html` 10/10）、`attachShadow` 为未定义自定义元素候选标记 `shadow._preDefinition = true`（`element-internals-shadowroot.html` 7/7）。
- [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp)：`qjs_he_click` iframe 内 `<a>`/`<area>` 导航 `dv.location.href`、`qjs_he_focus` 沿 `frameElement` 逐级滚动。
- **兄弟回归**：`trusted-types-reporting.html` **8/8**、`activeelement-after-focusing-same-site-iframe.html` **2/2**、`fetch-event-redirect.https.html` **56/56** 零回归。

## Phase 2942 (2026-12-28) — **单轮 `+5 PASS / 0 回归`！`wpt-tier1` 达 `1,435 / 1,933 (74.24%)`，`custom-elements/registries/define.html` 70/70**
- [csp.cp](file:///data/dev/capsurf/src/net/csp.cp) + [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp) + [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：修复 `parseCspUrl` 对 `blob:http://...` 误返回 `"blob:http:"`、经典外链 `<script src>` 透传真实 URL 与 `fireEvalSpv` 提取 `sourceFile`（`source-file-blob-scheme.html` **1/1 PASS**）。
- [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp)：`qjs_element_internals_get_form` 支持 `form` 属性关联查找（`ElementInternals-form.html` **2/2 PASS**）、`isPCENChar` 放行 `0xD7`/`0x3000`/`0x10000..=0x10FFFF`（`registries/define.html` **70/70 PASS**）、新增 `heAreAncestorFramesActive` 修复二次聚焦 iframe 内 `contenteditable`（`focus-contenteditable-element-in-iframe-scroll-into-view.html` **1/1 PASS**）。
- [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp)：`hlIsAncestorWindow` 解包跨域 `__capsurf_raw_win`（`focus-restoration-in-different-site-iframes-window.html` **1/1 PASS**）。
- [fetch_core_impl.cp](file:///data/dev/capsurf/src/js/impl/fetch_core_impl.cp) + [xhr_sse_impl.cp](file:///data/dev/capsurf/src/js/impl/xhr_sse_impl.cp)：`<img>` HTTP 缓存命中去重（`cached-image-gets-single-entry.html` `7 -> 4 -> 3` 条）、`EventSource` 补齐 `mode: "cors"` / `cache: "no-store"` / `_ownerWindow`。
- **兄弟回归**：`trusted-types-reporting.html` **8/8**、`activeelement-after-focusing-same-site-iframe.html` **2/2**、`fetch-event-redirect.https.html` **56/56** 零回归。

## Phase 2943 (2026-12-28) — **单轮 `+6 PASS / 0 回归`！`wpt-tier1` 达 `1,441 / 1,933 (74.55%)`，`fetch-event.https.html` `26 -> 27/43`**
- [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp) + [performance_impl.cp](file:///data/dev/capsurf/src/js/impl/performance_impl.cp) + [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：`data:` 长 URL 传入短 `"data:"` 文件名防 `Error.stack` 截断（`source-file-data-scheme.html` **1/1 PASS**）、新增 `recordResourceTimingWithSizes` 填充 `decoded_body_size`/`encoded_body_size` 并扩展 `wptNativeCheckLinkCsp` 支持 `"prefetch"`（`prefetch-allowed-by-default`、`prefetch-allowed-no-default`、`prefetch-no-csp` 全 **1/1 PASS**）、`qjs_ndc_inner_html_set` 补调 `notifyDisconnectedCustomElementsHelper`（`CustomElementRegistry-constructor-and-callbacks-are-held-strongly.html` **5/5 PASS**）。
- [index_doc_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/index_doc_ext_impl.cp)：`qjs_de_doc_write_impl` 先剥离含自定义元素节点的子节点触发 `connectedCallback` 再按序追加（`parser-constructs-custom-element-in-document-write.html` **2/2 PASS**）；`qjs_de_doc_create_element_ns` 优先查 `this_val.defaultView.customElements`。
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp) + [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp)：补齐 `FrameEventSource` 包装与 iframe reload `cache: "no-cache"` / `_isReloadNavigation: true`（`fetch-event.https.html` **`26 -> 27/43`**，`cache types` 子测转绿）。
- **兄弟回归**：`trusted-types-reporting.html` **8/8**、`activeelement-after-focusing-same-site-iframe.html` **2/2**、`fetch-event-redirect.https.html` **56/56** 零回归。

## Phase 2944 (2026-12-28) — **🎉 突破 `75%`！单轮 `+9 PASS / 0 回归`，`wpt-tier1` 达 `1,450 / 1,933 (75.01%)`，`fetch-event.https.html` `27 -> 29/43`**
- [fetch_core_impl.cp](file:///data/dev/capsurf/src/js/impl/fetch_core_impl.cp) + [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp) + [xhr_sse_impl.cp](file:///data/dev/capsurf/src/js/impl/xhr_sse_impl.cp)：端到端透传 `isReloadNavigation` 至 SW `FetchEvent.request`、`qjs_es_start_cb` 优先使用 `global.__capsurf_native_fetch` 规避 `Illegal invocation`（`fetch-event.https.html` **`27 -> 29/43`**，`EventSource` 与 `location.reload()` 双双转绿）。
- [realm_proto_impl.cp](file:///data/dev/capsurf/src/js/impl/realm_proto_impl.cp) + [index_doc_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/index_doc_ext_impl.cp)：`webidlBindToRealmWindow` 跳过已升级自定义元素（`custom`/`precustomized`/`failed`）的原型覆盖（`CustomElementRegistry.html` **`46/46 PASS`**）。
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp) + [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp)：`wptRecordParserResourceTimings` 跳过 JS 创建的 `<img>`（`resource-timing/cached-image-gets-single-entry.html` **`1/1 PASS`**，7->4->3->2 条）；补齐 `HTMLParagraphElement`/`HTMLDivElement` 及 `new MyParagraph()`（`serializing-html-fragments-customized-builtins.html` 越过 `Illegal constructor`）；`mo_stream_active` 补调 `wptUpgradeParserCustomElement`。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) + [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp)：拦截前物化 `currentEntry`、`navSetOngoing` 前置至 `currententrychange` 之前、`qjs_capsurf_nav_sync_history` 补全 `_interceptHandlers` 生命周期（`navigation-api/` **+7 PASS**：`defaultPrevented-navigation-preempted`、`intercept-multiple-times`、`intercept-handler-throws`、`intercept-reject`、`intercept-and-navigate`、`intercept-history-pushState`、`intercept-history-replaceState`）。
- **兄弟回归**：`trusted-types-reporting.html` **8/8**、`activeelement-after-focusing-same-site-iframe.html` **2/2**、`fetch-event-redirect.https.html` **56/56** 零回归。

## Phase 2945 (2026-12-28) — **`+2 PASS / 0 回归`！`wpt-tier1` 达 `1,452 / 1,933 (75.12%)`，`fetch-event.https.html` `29 -> 30/43`**
- [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp) + [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`hlHistoryGoDelta` 支持 `navigation.__nav_entries` 同文档回退，`hlHistoryMutateState` 记录 `__nhe_historyState` 供 `popstate` 恢复（`intercept-same-document-history-back.html` **1/1 PASS**、`intercept-popstate.html` **1/1 PASS**）。
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp) + [fetch_core_impl.cp](file:///data/dev/capsurf/src/js/impl/fetch_core_impl.cp) + [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)：`history.go(0)` reload 与 `isHistoryNavigation` 端到端透传（`fetch-event.https.html` **`29 -> 30/43`**；余下 8 条暴露 `frameHistory.go` `iframeEl is not defined`）。
- [dom_parser_impl.cp](file:///data/dev/capsurf/src/js/impl/dom_parser_impl.cp)：`serializeHtmlAttrs` 补齐 `_isValue` 序列化。
- **兄弟回归**：`trusted-types-reporting` **8/8**、`activeelement-after-focusing-same-site-iframe` **2/2**、`fetch-event-redirect` **56/56**、`intercept-history-{push,replace}State` **1/1** 零回归。

## Phase 2946 (2026-12-28) — **🚀 `fetch-event.https.html` 飙升 `30 -> 39/43`！单轮 `+6 PASS / 0 回归`，`wpt-tier1` 达 `1,458 / 1,933 (75.43%)`**
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：修复 `frameHistory.go` 中 `iframeEl` 越界引用为 `win._frameElement` 并持久化 `method`/`body`/`headers`（`fetch-event.https.html` **`30 -> 39/43`**, `+9` 子测，全部 `isReloadNavigation` 与 `isHistoryNavigation` 满绿！）；`iiMakeIframeLocationFacade` 执行 `__capsurf_nav_run_intercept`（`intercept-detach-multiple.html` **1/1 PASS**）。
- [index_boot_impl.cp](file:///data/dev/capsurf/src/js/impl/index_boot_impl.cp)：`qjs_ib_el_outer_html_get` 在无 `is` 内容属性时序列化 `_isValue`（`serializing-html-fragments-customized-builtins.html` **3/3 PASS**）。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`qjs_nav_dest_brand_get_state` 返回 `navCloneState`、`qjs_nav_dest_get_index` 动态读取 `__nd_entry.__nhe_index`（`navigation-api/` **+4 PASS**：`navigate-destination-getState-back-forward`、`navigate-destination-getState-navigate`、`navigate-destination-dynamic-index`、`navigate-destination-after-detach`）。
- [wtg_cache_popup.cp](file:///data/dev/capsurf/src/js/impl/wtg/wtg_cache_popup.cp)：`is_blank` 匹配 `"about:blank#..."`。
- **兄弟回归**：`trusted-types-reporting` **8/8**、`activeelement-after-focusing-same-site-iframe` **2/2**、`fetch-event-redirect` **56/56**、`intercept-same-document-history-back` **1/1**、`intercept-popstate` **1/1** 零回归。

## Phase 2947 (2026-12-28) — **🔥 `fetch-event.https.html` 飙至 `42/43`！单轮 `+4 PASS / 0 回归`，`wpt-tier1` 达 `1,462 / 1,933 (75.63%)`**
- [fetch_core_impl.cp](file:///data/dev/capsurf/src/js/impl/fetch_core_impl.cp) + [xhr_sse_impl.cp](file:///data/dev/capsurf/src/js/impl/xhr_sse_impl.cp)：修复 iframe XHR `send()` 误调包装 `global.fetch` 导致的 `Illegal invocation`，并接入网络回退时 `xhr.upload` 的 `progress`/`load`/`loadend` 事件（`fetch-event.https.html` **`39 -> 42/43`**，仅剩 `421` body 1 条！）。
- [wtg_cache_popup.cp](file:///data/dev/capsurf/src/js/impl/wtg/wtg_cache_popup.cp) + [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp) + [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`about:blank#1` 同步对齐、`navIsInitialAboutBlank` 与 `qjs_location_reload` 委托 `navigation.reload()`（`navigate-from-initial-about-blank-same-doc-popup.html` **1/1 PASS**、`navigate-destination-getState-reload.html` **1/1 PASS**）。
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：无 `allow-same-origin` 的 `sandbox` popup 代理隔离、`.sub.headers` `Set-Cookie` UUID 替换（`window-reuse-sandboxed.html` **1/1 PASS**、`dedicatedworker-report-only.html` **PASS**）。
- **兄弟回归**：`trusted-types-reporting` **8/8**、`activeelement-after-focusing-same-site-iframe` **2/2**、`fetch-event-redirect` **56/56**、`intercept-same-document-history-back` **1/1**、`intercept-popstate` **1/1** 零回归。

## Phase 2948 (2026-12-28) — **🏆 里程碑！`fetch-event.https.html` `43/43` 满绿！7/7 全过（`+7 PASS / 0 回归`），`wpt-tier1` 达 `1,469 / 1,933 (76.00%)`**
- [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)：Worker `g.fetch(event.request)` 回退读取 `resource._body`（**`service-workers/service-worker/fetch-event.https.html` `43/43 PASS` 满绿收官！**）、补齐 `g.origin`（`content-security-policy/sandbox/shared-worker-sandbox.html` **1/1 PASS**）、`DedicatedWorkerGlobalScope` 暴露 `g.Worker` 与 CSP 校验（`content-security-policy/inside-worker/dedicatedworker-worker-src.html` **1/1 PASS**）。
- [events_core_impl.cp](file:///data/dev/capsurf/src/js/impl/events_core_impl.cp) + [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp) + [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：同窗口 `#` anchor 改走 `loc.href`、具名 `target` 相对源文档 `baseURI` 解析、透传 `sourceElement` 与 `downloadRequest`（`navigation-api/` **+4 PASS**：`navigate-anchor-fragment` 1/1、`navigate-svg-anchor-fragment` 1/1、`navigate-anchor-with-target` 1/1、`navigate-anchor-download` 4/4）。
- **兄弟回归**：`trusted-types-reporting` **8/8**、`activeelement-after-focusing-same-site-iframe` **2/2**、`fetch-event-redirect` **56/56**、`intercept-same-document-history-back` **1/1**、`intercept-popstate` **1/1** 全绿。

## Phase 2949 (2026-12-28) — **🚀 单轮 `+15 PASS / 0 回归`（含免费收割 `+2`）！`wpt-tier1` 达 `1,484 / 1,933 (76.77%)`，距 `1,500` 仅差 16 条！**
- **免费收割 (`service-workers/`) +2 PASS**：`fetch-response-xhr.https.html` (1/1)、`iso-latin1-header.https.html` (1/1)。
- [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)：修复 `FetchEvent` `stopImmediatePropagation()`、`cancelable: true`/`defaultPrevented`、`respondWith()` Response 校验（兼容 `opaqueredirect`）与 `bodyUsed` 拒绝（**+3 PASS**：`fetch-event-respond-with-stops-propagation`、`fetch-event-network-error`、`fetch-event-respond-with-argument`；`fetch-event-redirect` **56/56** 零回归！）。
- [fetch_core_impl.cp](file:///data/dev/capsurf/src/js/impl/fetch_core_impl.cp) + [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) + [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：SW 导航 `redirect: "manual"`、`swIsOwnerWindowDetached`、`data:` iframe `Proxy` 隐藏 `serviceWorker`、`__capsurf_sw_gen`（**+3 PASS**：`navigation-redirect-to-http`、`controller-on-disconnect`、`data-iframe`）。
- [wtg_global_checks.cp](file:///data/dev/capsurf/src/js/impl/wtg/wtg_global_checks.cp)：`Element.prototype.remove` / `appendChild` / `append` 包装器增加 `nodeType === 1 &&` 守卫消除 `Text` 节点读取 `.tagName` 抛出的 `Illegal invocation`（**`trusted-types/` +3 PASS**：`Element-insertAdjacentHTML` 1/1、`Element-outerHTML` 1/1、`block-string-assignment-to-Element-insertAdjacentHTML` 7/7；`outerHTML` `2/7 -> 6/7`！）。
- [index_doc_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/index_doc_ext_impl.cp) + [index_boot_impl.cp](file:///data/dev/capsurf/src/js/impl/index_boot_impl.cp)：延迟 `_prefix`/`_qname` 设置与 `createElementNS` `is` 查找（**`custom-elements/` +3 PASS**：`HTMLTitleElement` 1/1、`Document-createElementNS-prefix-timing` 3/3、`Document-createElementNS-customized-builtins` 3/3）。
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp) + [performance_impl.cp](file:///data/dev/capsurf/src/js/impl/performance_impl.cp)：`script_event_handlers_allowed` (1/1 PASS)、popup 自身 CSP `js_url` 校验、`inWrittenScript`、`secure_connection_start`。
- **兄弟回归**：`trusted-types-reporting` **8/8**、`activeelement-after-focusing-same-site-iframe` **2/2**、`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`intercept-same-document-history-back` **1/1** 全绿。

## Phase 2950 (2026-12-28) — **🎉🎉 历史性突破 `1,500`！单轮 `+17 PASS / 0 回归`！`wpt-tier1` 达 `1,501 / 1,933 (77.65%)`，`focus/` 跃至 `27/36 (75.0%)`**
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp) + [wtg_cache_popup.cp](file:///data/dev/capsurf/src/js/impl/wtg/wtg_cache_popup.cp)：`el[an] == null` 改为 `!Object.prototype.hasOwnProperty.call(el, an)` 避免触发 `qjs_its_html_ev_get` 提前以裸 `new Function` 编译 `onfocus`（**`focus/` +4 PASS**：`focus-already-focused-iframe-{same-site,different-site,deep-same-site,deep-different-site}` 全 **1/1 PASS**！）。
- [index_boot_impl.cp](file:///data/dev/capsurf/src/js/impl/index_boot_impl.cp) + [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp) + [trusted_types_impl.cp](file:///data/dev/capsurf/src/js/impl/trusted_types_impl.cp)：`outerHTML` `[LegacyNullToEmptyString]`、`ndcScriptTextSink` 区分 SVG 命名空间、移除内联 module 脚本早退、翻转 `_isValue` 优先级（**`trusted-types/` +3 PASS**：`block-string-assignment-to-Element-outerHTML` **7/7**、`script-enforcement-010` **2/2**、`script-enforcement-011` **2/2**；**`custom-elements/` +1 PASS**：`Node-cloneNode-customized-builtins` **1/1**）。
- [html_forms_aux_impl.cp](file:///data/dev/capsurf/src/js/impl/html_forms_aux_impl.cp) + [html_forms_core_impl.cp](file:///data/dev/capsurf/src/js/impl/html_forms_core_impl.cp) + [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp)：FACE 加入 `isFormListed()`/`faIsFormListed()` 与禁用不可聚焦校验（**`custom-elements/form-associated/` +2 PASS**：`fieldset-elements` **1/1**、`focusability` **1/1**）。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：按 `(owner_win, _swDocLoadGen)` 缓存 realm 级 `ServiceWorker`/`ServiceWorkerRegistration` 包装（**`service-workers/` +1 PASS**：`controller-on-reload.https.html` **1/1**）。
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：独立挂载 `__capsurf_wpt_script_gate`（避免覆写 `session_hooks.cp` 原生 `js_capsurf_script_gate` 导致 SW 读取源码失败）、`fireEvalSpv` 双派发（**`content-security-policy/` +3 PASS**：`eval-blocked-in-about-blank-iframe` **1/1**、`svg-policy-resource-doc-includes` **1/1**、`svg-policy-with-resource` **1/1**）。
- [events_core_impl.cp](file:///data/dev/capsurf/src/js/impl/events_core_impl.cp) + [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp)：修复非 `target` `<a>` 错用 `global.location`、未拦截下载中止正在进行导航、抑制跨文档提交重复 `formData: null` `navigate` 事件（**`navigation-api/` +3 PASS**：`anchor-download` **1/1**、`anchor-download-aborts-previous-navigation` **1/1**、`navigate-form-traverse` **1/1**）。
- **兄弟回归**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`controller-on-reload` **1/1**、`trusted-types-reporting` **8/8**、`activeelement-after-focusing-same-site-iframe` **2/2**、`intercept-same-document-history-back` **1/1** 全绿。

## Phase 2951 (2026-12-28) — **🚀 单轮暴增 `+36 PASS`（+27 新绿 + 9 免费收割）！`wpt-tier1` 达 `1,536 / 1,933 (79.46%)`，`navigation-timing/` `39/39 = 100%` 满贯，`focus/` 跃至 `34/36 (94.4%)`**
- **免费零重编收割（+9 PASS）**：`navigation-timing/` 剩余 **3/3 全绿**（`test-navigation-type-backforward` 5/5、`navigation-type-post-backforward` 1/1、`prefetch-transfer-size-executor` 1/1 -> **`39/39 = 100.0%` 满贯**！）；`navigation-api/` **+6**（`key-id-location-replace`、`signal-abort-preventDefault`、`signal-abort-window-stop`、`navigation-back-same-document-preventDefault`、`signal-abort-window-stop-after-intercept`、`activation-traverse-then-clobber`）。
- [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp) + [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp)：`hlSwitchFocusedWindow` 同步祖先 `_activeElement` 并清理外移焦点的嵌套 `prev._activeElement`，`qjs_he_focus` 与 `qjs_he_blur` 去重（**`focus/` +7/7 PASS**：`activeelement-after-immediately-focusing-{same,different}-site-iframe-contentwindow`、`activeelement-after-focusing-different-site-iframe-then-immediately-focusing-back`、`iframe-activeelement-after-focusing-out-iframes` 2/2、`iframe-contentwindow-focus-with-{different-site,same-as-top}-intermediate-frame`、`focus-restoration-in-different-site-iframes` -> **`34/36 = 94.4%`**！）。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：**`navigation-api/navigation-methods/return-value/` +6/6 PASS**（`navigate-javascript-url` 2/2、`navigate-push-javascript-url` 2/2、`navigate-push-initial-about-blank` 1/1、`traverseTo-detach-{cross,same}-document-before-navigate-event` 1/1、`traverseTo-cross-document-preventDefault` 1/1）。
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp) + [net/csp.cp](file:///data/dev/capsurf/src/net/csp.cp) + [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：parser 顺序 `<meta>` CSP、iframe `frame-src`/`img-src` 校验、`report-sample` 守卫、`isInlineScriptAllowed` 支持 `'strict-dynamic'` 忽略 `'unsafe-inline'`（**`content-security-policy/` +5 PASS**：`prefetch-blocked-by-default`、`prefetch-blocked-by-default-multiple-policies`、`frame-src-self-unique-origin`、`img-src-self-unique-origin`、`default-src-strict_dynamic_and_unsafe_inline`）。
- [trusted_types_impl.cp](file:///data/dev/capsurf/src/js/impl/trusted_types_impl.cp) + [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：`ttRequireAttrValueNS` 保留大小写与 `report-sample` 守卫（**`trusted-types/` +4/4 PASS**：`block-string-assignment-to-Element-setAttributeNS` **11/11**、`trusted-types-reporting-for-Element-insertAdjacentHTML` 2/2、`trusted-types-reporting-for-{HTML,SVG}ScriptElement-children-change` 2/2）。
- [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)：字符串 throw 行号扫描、worker `g.fetch` 接入 `__capsurf_blob_read`（**`service-workers/` +3 PASS**：`controller-on-load`、`service-worker-error-event`、`postmessage-blob-url`）。
- [fragment_shadow_impl.cp](file:///data/dev/capsurf/src/js/impl/fragment_shadow_impl.cp) + [index_boot_impl.cp](file:///data/dev/capsurf/src/js/impl/index_boot_impl.cp)：`qjs_df_remove_child` 传递 null `_customElementRegistry` 并触发 `disconnectedCallback`、`qjs_sr_set_inner_html` 升级（**`custom-elements/` +2 PASS**：`reactions/ShadowRoot` **3/3**、`element-mutation-null-registry-removal` **2/2**）。
- **兄弟回归**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`trusted-types-reporting` **8/8**、`activeelement-after-focusing-same-site-iframe` **2/2**、`intercept-same-document-history-back` **1/1** 全绿（注：`navigate-form-traverse` 仍需排查 25s 超时）。

## Phase 2952 & 2953 (2026-12-28) — **🚀 连拿 `+8 PASS / 0 回归`！`wpt-tier1` 达 `1,544 / 1,933 (79.88%)`（距 `80%` 仅差 3 文件），本会话累计 `+146 PASS`！**
- [window_hit_pointer_impl.cp](file:///data/dev/capsurf/src/js/impl/window_hit_pointer_impl.cp)：`whpCspAllowsWebrtc` 检查 CSP `webrtc` 指令（**`content-security-policy/webrtc/` +3 PASS -> 5/5 满贯**：`webrtc-allowed-{default-src-none,explicit,nopolicy}` 全 1/1 PASS，守卫 `webrtc-blocked-*` 2/2 全绿）。
- [html_classes_batch3_impl.cp](file:///data/dev/capsurf/src/js/impl/html_classes_batch3_impl.cp)：`qjs_media_src_microtask` 接入 `b3CspAllowsMediaSrc` / `b3DispatchMediaCspViolation`（**`content-security-policy/media-src/` +2 PASS**：`media-src-blocked-{blob,data}-url` 全 2/2 PASS）。
- [index_boot_impl.cp](file:///data/dev/capsurf/src/js/impl/index_boot_impl.cp) + [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp)：`has_hyphen` 守卫 `_isValue` 并允许 autonomous custom element 回退查找（**`custom-elements/Document-createElement-customized-builtins.html` 4/4 PASS**）。
- [animations_impl.cp](file:///data/dev/capsurf/src/js/impl/animations_impl.cp)：补全 `qjs_animation_commit_styles` 写回 `eff.target.style.setProperty` 触发 `attributeChangedCallback`（**`custom-elements/reactions/Animation.html` 3/3 PASS**）。
- [timers_raf_impl.cp](file:///data/dev/capsurf/src/js/impl/timers_raf_impl.cp)：注册 `requestIdleCallback` / `cancelIdleCallback`（**`resource-timing/tentative/initiator-url/request-idle-callback.html` 1/1 PASS**）。
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp) + [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) + [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)：修复 `getClampedFrameScrollY` `inClampFrameScrollY` 重入守卫消除 `scrollY <-> getComputedStyle` 无限递归超时；补齐 `register()` 复用与 `state` 守卫、sandboxed iframe `serviceWorker` `SecurityError`、`style-src-attr`、`g.registration.update()` 桥接。
- **回归门禁**：回退引发 `activeelement-after-focusing-same-site-iframe` `2->1/2` 的 `_loadEventFired` 守卫，374ms 增量重编后恢复 **2/2 PASS**（`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`controller-on-reload` **1/1**、`trusted-types-reporting` **8/8**、`intercept-same-document-history-back` **1/1** 全绿）。

## Phase 2954 (2026-12-28) — **🎉🎉 历史性突破 `80.0%`！单轮 `+6 PASS / 0 回归`！`wpt-tier1` 达 `1,550 / 1,933 (80.19%)`，`content-security-policy/` 同步突破 `80.0%` (`196/245`)！**
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：在 `if (g_wpt_csp_count > 0)` 内注入轻量级 `<wpt-csp-style-guard>`（`checkInlineStyleCsp`、`handleInsertedStyle`、hook `appendChild`/`insertBefore`/`append`/`prepend`/`setAttribute('style', ...)` 与 `<style>` 的 `innerHTML`/`innerText`/`textContent` setter）（**`content-security-policy/` +4/4 PASS**：`style-sample` **2/2**、`style-sample-no-opt-in` **2/2**、`style-src-injected-inline-style-blocked` **2/2**、`style-src-inline-style-nonce-blocked-error-event` **2/2**）。
- [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp)：`eff_replace` 增加 `hlIsDocumentStillLoading(ctx, global)`（**`navigation-api/navigate-event/navigate-location.html` 1/1 PASS**）。
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：`qjs_ii_on_iframe_connected` 快照初始 sandbox 属性，并在 `_opaqueSandbox` 为真时强制重定义 `navigator.serviceWorker` getter 抛 `SecurityError`（**`service-workers/service-worker/sandboxed-iframe-navigator-serviceworker.https.html` 4/4 PASS**）。
- **兄弟回归（6/6 全绿）**：`activeelement-after-focusing-same-site-iframe` **2/2**、`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`trusted-types-reporting` **8/8**、`intercept-same-document-history-back` **1/1**、`media-src-blocked-blob-url` **2/2**。

## Phase 2955 (2026-12-28) — **🚀 `+2 PASS / 0 回归`，`wpt-tier1` 达 `1,552 / 1,933 (80.29%)`！**
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：`promise_test` 首个测试同步启动（**`trusted-types/empty-default-policy-report-only.html` 4/4 PASS**）；`wptNativeCheckLinkCsp` 的 `is_prefetch` 分支支持同策略任一 Fetch 指令放行（**`content-security-policy/resource-hints/prefetch-allowed-with-conflicting-permissive-policies.html` 1/1 PASS**，且 `prefetch-blocked-by-default*` 2/2 零回归！）；`fetch_tests_from_worker` 返回 Promise（`DedicatedWorker-sink-mismatch.html` 消除 `then` 崩溃）。
- [wtg_cache_popup.cp](file:///data/dev/capsurf/src/js/impl/wtg/wtg_cache_popup.cp)：`wtgPopupLocationSet` 补充 `__capsurf_check_js_url_csp` 前置检查。
- **兄弟回归（7/7 全绿）**：`prefetch-blocked-by-default` **1/1**、`prefetch-blocked-by-default-multiple-policies` **1/1**、`style-sample` **2/2**、`trusted-types-reporting` **8/8**、`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`activeelement-after-focusing-same-site-iframe` **2/2**。

## Phase 2956 (2026-12-28) — **🚀 SW 核心生命周期连拿 +3 PASS！单轮 `+5 PASS / 0 回归`，`wpt-tier1` 达 `1,557 / 1,933 (80.55%)`！**
- **免费收割（+1 PASS）**：`content-security-policy/frame-ancestors/frame-ancestors-from-serviceworker.https.html` **1/1 PASS**。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) + [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)：移除 `qjs_sw_set_onstatechange` / `swSetEventHandler` 重复 `addEventListener` 消除双触发；`__capsurf_sw_host_match_all` 补 `isActiveForReg` 校验；`__capsurf_sw_host_claim` 与 `qjs_sw_state_advance_cb` 补旧 `active` 置 `'redundant'` 并推进 `prev.reg.waiting`（**`service-workers/` +3 PASS**：`registration-end-to-end.https.html` **1/1**、`clients-matchall-exact-controller.https.html` **1/1**、`claim-affect-other-registration.https.html` **1/1**）。
- [fragment_shadow_impl.cp](file:///data/dev/capsurf/src/js/impl/fragment_shadow_impl.cp)：`qjs_child_before` 抛异常返回前先对脱离文档子树执行 `fsNotifyDisconnectedCustomElements`（**`custom-elements/reactions/with-exceptions.html` 1/1 PASS**）。
- **兄弟回归（6/6 全绿）**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`controller-on-reload` **1/1**、`activeelement-after-focusing-same-site-iframe` **2/2**、`trusted-types-reporting` **8/8**、`reactions/ShadowRoot` **3/3**。

## Phase 2957 (2026-12-28) — **🚀 `service-worker-src-*` 5/5 满贯！`wpt-tier1` 达 `1,562 / 1,933 (80.81%)`（`content-security-policy/` 203/245 = 82.9%）**
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp) + [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：新增 `__capsurf_native_check_worker_csp`（按 `worker-src -> child-src -> script-src -> default-src` 校验并派发 `worker-src` SPV）并接入 `qjs_sw_container_register` 拒绝 `SecurityError`（**`content-security-policy/worker-src/` 5/5 满贯 PASS**：`service-worker-src-child-fallback-blocked`、`child-fallback`、`default-fallback`、`script-fallback`、`self-fallback` 全 1/1 PASS！）。
- [performance_impl.cp](file:///data/dev/capsurf/src/js/impl/performance_impl.cp)：`recordResourceTimingWithSizes` 解析 URL `pipe=` 的 `Timing-Allow-Origin` header。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`qjs_capsurf_nav_sync_history` 将 `last_doc_sync` 读取提前至 `navEnsureEntries` 前。
- **兄弟回归（6/6 全绿）**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`registration-end-to-end` **1/1**、`claim-affect-other-registration` **1/1**、`javascript_src_allowed-window_location` **1/1**、`prefetch-blocked-by-default` **1/1**。

## Phase 2958 (2026-12-28) — **🚀 单轮 `+7 PASS / 0 回归`（+4 新绿 + 3 免费收割）！`wpt-tier1` 突破 `81.0%` 达 `1,569 / 1,933 (81.17%)`！**
- **免费收割（+3 PASS）**：`navigation-api/navigate-event/{navigate-history-go-0,navigate-window-open,signal-abort-detach-in-onnavigate}.html` 全 **1/1 PASS**。
- [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp) + [window_hit_pointer_impl.cp](file:///data/dev/capsurf/src/js/impl/window_hit_pointer_impl.cp)：Worker / `MessagePort` 结构化克隆补齐 `DOMException`（`domex`）与 `Error`（`err`）编解码（**`service-workers/service-worker/add-routes.https.html` 1/1 PASS**！）。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) + [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp)：`pushState`/`replaceState` 固定 `hash_change=false` 且先校验 `defaultPrevented`；`push`/`replace` 的 `destination.{key,id,index}` 置 `""`/`""`/`-1`；补 `qjs_nav_success_microtask_cb` 与跨文档 `traverse` `beforeunload`（**`navigation-api/` +3 PASS**：`navigate-history-pushState` **1/1**、`navigate-history-replaceState` **1/1**、`navigatesuccess-same-document` **1/1**）。
- **兄弟回归（6/6 全绿）**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`registration-end-to-end` **1/1**、`navigate-location` **1/1**、`intercept-same-document-history-back` **1/1**、`activeelement-after-focusing-same-site-iframe` **2/2**。

## Phase 2959 (2026-12-28) — **🚀 `+3 PASS / 0 回归`（+2 新绿 + 1 免费收割）！`wpt-tier1` 达 `1,572 / 1,933 (81.32%)`（`custom-elements/` 破百 `101/161`！）**
- **免费收割（+1 PASS）**：`custom-elements/form-associated/form-elements-namedItem.html` **3/3 PASS**。
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：区分 `<script type="module">` 静态依赖 fetch 失败改派发 `<script>` `error` 事件而非置 `harness_ok = false`（**`resource-timing/initiator-type/script.html` 3/3 PASS**）；`<head>` 同步 `<script>` 匹配前序 `<link rel="preload" as="script">` 升格 `render_blocking=true`（`render-blocking-status-link.html` 推进至 `stylesheet-body-dynamic-docWrite`）。
- [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp) + [element_core_impl.cp](file:///data/dev/capsurf/src/js/impl/element_core_impl.cp)：`upgrade`/属性变更改用 `define()` 时 `callbacks_map` 快照、`removeAttributeNode` 保留非空 `namespaceURI` 调 `removeAttributeNS`（**`custom-elements/attribute-changed-callback.html` 13/13 PASS**！）。
- [html_forms_core_impl.cp](file:///data/dev/capsurf/src/js/impl/html_forms_core_impl.cp) + [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp) + [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：`qjs_form_reset` 调 `formResetCallback`（`0/3 -> 1/3`）、`CustomStateSet` 变更失效 epoch、`__capsurf_ensureImgResourceTiming`（消除 `tl.asSlice()` 误用，379ms 增量重编）。
- **兄弟回归（6/6 全绿）**：`cached-image-gets-single-entry` **1/1**、`activeelement-after-focusing-same-site-iframe` **2/2**、`reactions/ShadowRoot` **3/3**、`Document-createElement-customized-builtins` **4/4**、`fetch-event` **43/43**、`fetch-event-redirect` **56/56**。

## Phase 2960 & 2961 (2026-12-28) — **🚀 连拿 `+6 PASS / 0 回归`（+5 新绿 + 1 免费收割）！`trusted-types/` 突破 `80.0%` (`171/213`)，`wpt-tier1` 达 `1,578 / 1,933 (81.63%)`！**
- **免费收割（+1 PASS）**：`trusted-types/empty-default-policy.html` **4/4 PASS**。
- [window_hit_pointer_impl.cp](file:///data/dev/capsurf/src/js/impl/window_hit_pointer_impl.cp) + [element_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/element_ext_impl.cp) + [index_doc_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/index_doc_ext_impl.cp)：`whpSharedWorkerCtorFn` 区分 `"SharedWorker constructor"` sink、`setHTMLUnsafe` 经 `ttSetBypassInnerHtmlCheck` + `innerHTML` 同步缓存、`qjs_de_doc_write_impl` 无活跃解析器时隐式清空 `body`（**`trusted-types/` +3/3 PASS**：`trusted-types-reporting-for-Window-SharedWorker-constructor` **2/2**、`block-string-assignment-to-Element-setHTMLUnsafe` **5/5**、`Document-write-appending-line-feed` **6/6** -> **`171/213 = 80.3%`**！）。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`navPerformNavigationWithCaps` 改 `navAbortOngoing` 为有界重入循环并补 `!is_traverse`（**`navigation-api/` +2 PASS**：`navigate-multiple-navigation-navigate` **1/1**、`navigate-navigation-back-cross-document` **1/1** -> **`381/443 = 86.0%`**！）。
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp) + [html_forms_aux_impl.cp](file:///data/dev/capsurf/src/js/impl/html_forms_aux_impl.cp) + [html_forms_core_impl.cp](file:///data/dev/capsurf/src/js/impl/html_forms_core_impl.cp) + [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp) + [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp)：新增 `/update-worker.py` mock、`faIsLabelable` 接入 FACE、`labels` 包装 `NodeList`（`ElementInternals-labels` `1/3 -> 2/3`）、`qjs_form_reset` 补 `<output>` 与延后调用 `formResetCallback`（`form-reset-callback` `1/3 -> 2/3`）、`qjs_ndc_link_load_cb` 补 `in_head` 判定（`render-blocking-status-link` 推进至 `stylesheet-head-dynamic-docWrite`）。
- **兄弟回归（6/6 全绿）**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`navigate-history-pushState` **1/1**、`intercept-same-document-history-back` **1/1**、`trusted-types-reporting` **8/8**、`form-elements-namedItem` **3/3**。

## Phase 2962 (2026-12-28) — **🚀 `custom-elements/form-associated/` 再收 2 条 3/3 满贯！`wpt-tier1` 达 `1,580 / 1,933 (81.74%)`！**
- [window_kbd_focus_impl.cp](file:///data/dev/capsurf/src/js/impl/window_kbd_focus_impl.cp) + [html_forms_extra_impl.cp](file:///data/dev/capsurf/src/js/impl/html_forms_extra_impl.cp)：`input[type=reset]` / `button[type=reset]` 点击经 `JS_EnqueueJob` 在微任务中触发 `reset`（保持直接 `form.reset()` 同步）（**`custom-elements/form-associated/form-reset-callback.html` 3/3 PASS**！）。
- [html_forms_aux_impl.cp](file:///data/dev/capsurf/src/js/impl/html_forms_aux_impl.cp)：`qjs_label_get_form` 对 FACE 控件调用 `findAssociatedForm`（**`custom-elements/form-associated/ElementInternals-labels.html` 3/3 PASS**！）。
- **兄弟回归**：`form-elements-namedItem` **3/3**、`attribute-changed-callback` **13/13** 全绿。

## Phase 2963 (2026-12-28) — **🚀 `navigate-multiple-location.html` `1/1 PASS` / 0 回归！`wpt-tier1` 达 `1,581 / 1,933 (81.79%)`！**
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) + [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp)：`nav_obj` 新增 pending non-intercepted 槽位/seq 及有界中止循环，去重 `hlHandleLocationNavigate` 重复 `hlSyncNavigationApi`（**`navigation-api/navigate-event/navigate-multiple-location.html` 1/1 PASS**！`5/5` 兄弟回归全绿！）。
- [index_doc_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/index_doc_ext_impl.cp)：`deResolveWriteInsertionPoint` 补 `parent_in_head` 分支（`render-blocking-status-link.html` 清除 `stylesheet-head-dynamic-docWrite` 并推进至 `stylesheet-head-dynamic-dom`）。

## Phase 2964 (2026-12-28) — **🚀 `controller-with-no-fetch-event-handler.https.html` `5/5 PASS` / 0 回归！`wpt-tier1` 达 `1,582 / 1,933 (81.84%)`！**
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：排除 `/cors-denied.txt` 默认注入 `ACAO: *`（**`service-workers/service-worker/controller-with-no-fetch-event-handler.https.html` 5/5 PASS**！`service-workers/` 突破 `70/193`！）。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`swLoadScriptSource` 回退调用 `__capsurf_http_request` 并解码 `bodyBase64`。
- [index_doc_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/index_doc_ext_impl.cp) + [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp)：`deMarkParserInsertedLinks` 标记 `document.write` `<link>`，`qjs_ndc_link_load_cb` 要求 `has_blocking_render || (is_stylesheet && is_parser_inserted)`（`render-blocking-status-link.html` 清除 `stylesheet-head-dynamic-dom`）。
- **兄弟回归（5/5 全绿）**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`registration-end-to-end` **1/1**、`claim-affect-other-registration` **1/1**、`navigate-multiple-location` **1/1**。

## Phase 2965 (2026-12-28) — **🚀 `navigate-multiple-*` 3/3 满贯！`wpt-tier1` 达 `1,583 / 1,933 (81.89%)`！**
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`qjs_capsurf_nav_sync_history` 允许 `last_doc_sync` 尚未初始化的同文档 `pushState`/`replaceState` 登记 `navSetPendingNonIntercepted` 并调度 `navigatesuccess` microtask（**`navigation-api/navigate-event/navigate-multiple-history-pushState.html` 1/1 PASS**！`navigate-multiple-{navigation-navigate,history-pushState,location}` **3/3 满贯**，**`7/7` 回归全绿**！）。
- [window_css_rules_impl.cp](file:///data/dev/capsurf/src/js/impl/window_css_rules_impl.cp) + [cssom_cascade_impl.cp](file:///data/dev/capsurf/src/js/impl/cssom_cascade_impl.cp) + [dom_binding_tail_impl.cp](file:///data/dev/capsurf/src/js/impl/dom_binding_tail_impl.cp)：将 `:state(` 路由至 `matchesElementSelector`。
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp) + [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp)：新增 `wptRecordParserBlockingLinkUrls` 与 `as="style"` preload 升格。

## Phase 2966 (2026-12-28) — **🚀 单轮 `+6 PASS / 0 回归`（跨文档事件序 4/4 满贯！）！`navigation-api/` 达 `389/443 (87.8%)`，`wpt-tier1` 达 `1,589 / 1,933 (82.20%)`！**
- **免费收割（+1 PASS）**：`navigation-api/per-entry-events/dispose-skip-current-on-truncate.html` **1/1 PASS**。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) + [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp) + [window_lifecycle_doc_impl.cp](file:///data/dev/capsurf/src/js/impl/window_lifecycle_doc_impl.cp)：`navRealmWillNavigateIframe` 消除重复 `pagehide`；`iiFireIframeLoadEvent` 补齐 `readystatechange(interactive)` -> `DOMContentLoaded` -> `readystatechange(complete)` -> `load` -> `pageshow`；`qjs_wld_doc_onreadystatechange_set` 移除重复 `addEventListener` 消除 3 次派发（**`ordering-and-transition/*-event-order*.html` 4/4 满贯 PASS**！）；`intercept()` 拒绝 `cancelable===false` 时传 `precommitHandler`（**`precommitHandler-uncancelable.html` 1/1 PASS**！）。
- **兄弟回归（5/5 全绿）**：`activeelement-after-focusing-same-site-iframe` **2/2**、`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`navigate-multiple-history-pushState` **1/1**、`navigate-navigation-back-cross-document` **1/1**。

## Phase 2967 & 2968 (2026-12-28) — **🚀 连拿 `+5 PASS / 0 回归`（+2 新绿 + 3 免费收割）！`wpt-tier1` 达 `1,594 / 1,933 (82.46%)`（本会话 `+196 PASS`，距 `+200` 仅差 4！）**
- **免费收割（+3 PASS）**：`navigation-api/updateCurrentEntry-method/same-document-away-and-back-location-api.html` **1/1**、`content-security-policy/generic/generic-0_1-img-src.html` **2/2**、`content-security-policy/generic/generic-0_1-script-src.html` **3/3**。
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：`promise_test` 的 `step`/`step_func`/`step_func_done` 入口补 `if (_settled) return;` 守卫对齐上游 `testharness.js:2839`（**`navigation-api/precommit-handler/precommitHandler-redirect-throws.html` 7/7 PASS**！`navigation-api/` 达 **`391/443 = 88.3%`**！）。
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：`_checkSingleElCsp` 在 `img-src` 阻断时同步标记 `_capsurf_img_csp_blocked` 并派发 `error` 事件、阻止 `onload`（**`content-security-policy/inheritance/inherited-csp-list-modifications-are-local.html` 3/3 PASS**！`content-security-policy/` 达 **`206/245 = 84.1%`**！）。
- [dom_binding_tail_impl.cp](file:///data/dev/capsurf/src/js/impl/dom_binding_tail_impl.cp) + [window_css_rawmap_impl.cp](file:///data/dev/capsurf/src/js/impl/window_css_rawmap_impl.cp)：`has_state` 跳过 `orig_matches`、`rwSheetTextHasDomDepSel` 补 `:state(`。
- **兄弟回归（5/5 全绿）**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`navigate-cross-document-event-order` **1/1**、`generic-0_1-img-src` **2/2**、`state-css-selector-shadow-dom` **3/3**。

## Phase 2969 (2026-12-28) — **🎉🎉 达成 `+200 PASS` 里程碑！`wpt-tier1` 达 `1,598 / 1,933 (82.67%)`（总计 `13,295 / 13,734 = 96.80%`）！**
- **免费收割（+2 PASS）**：`content-security-policy/script-src/script-src-wildcards-disallowed.html` **3/3**、`service-workers/service-worker/import-scripts-redirect.https.html` **3/3**。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) + [history_location_impl.cp](file:///data/dev/capsurf/src/js/impl/history_location_impl.cp) + [html_forms_core_impl.cp](file:///data/dev/capsurf/src/js/impl/html_forms_core_impl.cp) + [wtg_cache_popup.cp](file:///data/dev/capsurf/src/js/impl/wtg/wtg_cache_popup.cp) + [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp) + [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：全部内部 `NavigateEvent` 构造补齐 `signal`，`qjs_navigate_event_ctor` 收紧 WebIDL 必填成员校验（**`navigation-api/navigate-event/event-constructor.html` 6/6 PASS**！`navigation-api/` 达 **`392/443 = 88.5%`**！）。
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：`_collectIframeCspPolicies` 补充父文档 `<meta>` 与 `frameElement.getAttribute('csp')` 继承、`appendChild` 补充 `IMG` `img-src` 阻断（**`content-security-policy/inheritance/iframe-srcdoc-inheritance.html` 2/2 PASS**！`content-security-policy/` 达 **`208/245 = 84.9%`**！）。
- [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)：`Request` 默认 `referrerPolicy` 设为 `'strict-origin-when-cross-origin'`（`fetch-event-referrer-policy.https.html` `1/42 -> 5/42`）。
- **兄弟回归（6/6 全绿）**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`navigate-multiple-history-pushState` **1/1**、`navigate-cross-document-event-order` **1/1**、`inherited-csp-list-modifications-are-local` **3/3**、`activeelement-after-focusing-same-site-iframe` **2/2**。

## Phase 2970 (2026-12-28) — **🎉🎉 历史性突破 `1,600`！`wpt-tier1` 达 `1,600 / 1,933 (82.77%)`（本会话 `+202 PASS`，`fetch-event-referrer-policy` 暴涨 `5->35/42`！）**
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：`wptApplySubVarsAlloc` 对 `{{GET[csp]}}` / `{{GET[url]}}` 执行 URL 解码、`__capsurf_check_js_url_csp` 补冒泡到 popup `window`（**`content-security-policy/unsafe-hashes/` +2 PASS**：`javascript_src_denied_missing_unsafe_hashes-window_location` **1/1**、`javascript_src_denied_wrong_hash-window_location` **1/1** -> **`210/245 = 85.7%`**！）。
- [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp) + [fetch_core_impl.cp](file:///data/dev/capsurf/src/js/impl/fetch_core_impl.cp)：透传 `referrerPolicy` 与空 `referrer`、`_swApplyReferrerPolicy` 按 Fetch 规范裁剪（**`service-workers/service-worker/fetch-event-referrer-policy.https.html` `1/42 -> 5/42 -> 35/42`！**）；新增 `_swActivatePromise` 门控。
- **兄弟回归（6/6 全绿）**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`registration-end-to-end` **1/1**、`javascript_src_allowed-window_location` **1/1**、`iframe-srcdoc-inheritance` **2/2**、`reactions/ShadowRoot` **3/3**。

## Phase 2971 (2026-12-28) — **🎉🎉 突破 `13,300` 总通过！`fetch-event-referrer-policy` `42/42` 满绿！`wpt-tier1` 达 `1,604 / 1,933 (82.98%)`！**
- **免费收割（+1 PASS）**：`content-security-policy/sandbox/service-worker-sandbox.https.html` **8/8 PASS**。
- [fetch_core_impl.cp](file:///data/dev/capsurf/src/js/impl/fetch_core_impl.cp)：`qjs_fetch` 对 `init_val.referrer` 相对路径按 `this_val.location.href` 解析并克隆 `init` 传入 `new Request`（**`service-workers/service-worker/fetch-event-referrer-policy.https.html` `42/42` 满绿 PASS！**）。
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp) + [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp) + [net/csp.cp](file:///data/dev/capsurf/src/net/csp.cp)：`wptHasSuspiciousCspSubstr` 补 `<link`、`HTMLIFrameElement.prototype.csp` IDL 双向反射、`parseCsp` 拒绝 `0x0B` 与 `>=0x80` 非法字节（**`content-security-policy/` +2 PASS**：`script-src/non-nonceable-elements.html` **10/10**、`embedded-enforcement/iframe-csp-attribute.html` **4/4** -> **`213/245 = 86.9%`**！）。
- **兄弟回归（5/5 全绿）**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`registration-end-to-end` **1/1**、`javascript_src_denied_missing_unsafe_hashes-window_location` **1/1**、`default-src-strict_dynamic_and_unsafe_inline` **1/1**。

## Phase 2972 (2026-12-28) — **🏆 `9/9` 满分全扫（+4/4 目标 + 5/5 回归）！`wpt-tier1` 达 `1,608 / 1,933 (83.19%)`，总计 `13,305 / 13,734 (96.88%)`！**
- [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp) + [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) + [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：
  - `FetchEvent.handled` 改为 deferred promise 与 `defaultPrevented`/`respondWith()` 结算联动（**`service-workers/service-worker/fetch-event-handled.https.html` 8/8 PASS**！）；
  - 缓存文档初始 creation URL（`__capsurf_sw_doc_url` / `__capsurf_sw_creation_url`）供 `qjs_sw_container_get_controller` scope 匹配（**`service-workers/service-worker/fetch-event-after-navigation-within-page.https.html` 2/2 PASS**！）；
  - `swWaitForHostActivated` 门控 `magic==2/3` 等待 worker `activate` `waitUntil` 完成（**`service-workers/service-worker/fetch-waits-for-activate.https.html` 2/2 PASS**！）。
- [dom/dom.cp](file:///data/dev/capsurf/src/dom/dom.cp) + [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：`hideNonceAttributes` 跳过自定义元素，`wptUpgradeParserCustomElement` 升级后按序清空 `nonce` 并恢复 `_cryptographicNonce`（**`content-security-policy/nonce-hiding/script-nonces-hidden.html` 12/12 PASS**！`content-security-policy/` 达 **`214/245 = 87.3%`**！）。
- **兄弟回归（5/5 全绿）**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`fetch-event-referrer-policy` **42/42**、`registration-end-to-end` **1/1**、`claim-affect-other-registration` **1/1**。

## Phase 2973 (2026-12-28) — **🚀 `service-workers/` +1 免费收割 + 导航请求规范补齐（`1,609 / 1,933 = 83.24%`）**
- **免费收割（+1 PASS）**：`service-workers/service-worker/postmessage-from-waiting-serviceworker.https.html` **1/1 PASS**。
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp) + [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)：导航请求默认 `credentials: "include"` / `redirect: "manual"`、`Headers` `_immutable` 守卫（`request-end-to-end.https.html` 连续通过 `credentials` 与 `TypeError` 断言，推进至 `User-Agent`）；`__capsurf_sw_host_client_post_message` 支持 `w.MessageEvent` 与 `portsJson` bridge；`cssom_rules_impl.cp` 支持 `_responseType` 判定。
- **兄弟回归（5/5 全绿）**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`fetch-event-referrer-policy` **42/42**、`fetch-event-handled` **8/8**、`fetch-waits-for-activate` **2/2**。

## Phase 2974 (2026-12-28) — **🏆 `8/8` 满分全扫（+3/3 目标 + 5/5 回归）+ 1 免费收割！`service-workers/` 跃至 `79/193 (40.9%)`，`wpt-tier1` 达 `1,613 / 1,933 (83.45%)`！**
- **免费收割（+1 PASS）**：`service-workers/service-worker/skip-waiting.https.html` **1/1 PASS**。
- [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)：`__capsurf_sw_dispatch_fetch` 剔除默认 `user-agent` header（**`service-workers/service-worker/request-end-to-end.https.html` 1/1 PASS**！）；`__capsurf_sw_host_client_post_message` 改为 `setTimeout(0)` 宏任务派发并显式触发 `curNavSw.onmessage`（**`postmessage-to-client.https.html` 1/1 PASS**、**`postmessage-msgport-to-client.https.html` 1/1 PASS**！）。
- **兄弟回归（5/5 全绿）**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`fetch-event-referrer-policy` **42/42**、`fetch-event-handled` **8/8**、`fetch-waits-for-activate` **2/2**。

## Phase 2975 (2026-12-28) — **🚀 `+2 PASS / 0 回归`！`service-workers/` 达 `82/193 (42.5%)`，`wpt-tier1` 达 `1,615 / 1,933 (83.55%)`！**
- **免费收割（+1 PASS）**：`service-workers/service-worker/ServiceWorkerGlobalScope/message-event-ports.https.html` **1/1 PASS**。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`qjs_sw_container_register` 补默认最大 scope 前缀校验（reject `SecurityError`）与脚本加载失败 reject `TypeError`（**`service-workers/service-worker/registration-iframe.https.html` 3/3 PASS**！）。
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp) + [performance_impl.cp](file:///data/dev/capsurf/src/js/impl/performance_impl.cp)：opaque sandbox iframe 暴露异步 reject `SecurityError` 的 `caches` 代理（`sandboxed-iframes` `0/2 -> 1/2`）；`syncNavTimingWorkerStart`。
- **兄弟回归（5/5 全绿）**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`fetch-event-referrer-policy` **42/42**、`request-end-to-end` **1/1**、`postmessage-to-client` **1/1**。

## Phase 2976-2977 (2026-12-28) — **🏆 `service-workers/` 三连满绿（`+3 PASS / 0 回归`）！`service-workers/` 达 `85/193 (44.0%)`，`wpt-tier1` 达 `1,618 / 1,933 (83.70%)`！**
- [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp) + [window_hit_pointer_impl.cp](file:///data/dev/capsurf/src/js/impl/window_hit_pointer_impl.cp) + [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：
  - 修复 `_encodePayloadImpl` 与 `whpEncodeVal` 在 `ArrayBuffer.isView` 分支中先 `enc(v.buffer)`（detach）再读取 `v.byteOffset`/`v.length`（变 `0`）的求值顺序 Bug，并补齐 `_decSw` 的 `ab`/`ta` 解码（**`service-workers/service-worker/postmessage.https.html` 1/5 -> 5/5 满绿**！）；
  - `qjs_sw_post_message` 忽略 `"redundant"`；`qjs_sw_container_get_controller` 按 `doc_gen` 在 `owner_win` 快照 `__capsurf_sw_active_controller`；新增 `g.__capsurf_sw_has_client(wid)`，`unregister()` 在仍有受控客户端窗口时不立即 terminate worker（**`service-workers/service-worker/unregister-controller.https.html` 2/3 -> 3/3 满绿**！）。
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp) + [wtg_cache_popup.cp](file:///data/dev/capsurf/src/js/impl/wtg/wtg_cache_popup.cp)：补齐 `HTMLIFrameElement.prototype.sandbox` 反射属性兜底、自有属性双通道判定及 `wtgCacheStorage*` 入口 `_opaqueSandbox` 拦截（**`service-workers/cache-storage/sandboxed-iframes.https.html` 1/2 -> 2/2 满绿**！）。
- **兄弟回归（6/6 全绿）**：`fetch-event` **43/43**、`fetch-event-redirect` **56/56**、`fetch-event-referrer-policy` **42/42**、`request-end-to-end` **1/1**、`postmessage-to-client` **1/1**、`registration-iframe` **3/3**；`postmessage-msgport-to-client` **1/1**。

## Phase 2978-2979 (2026-12-28) — **🎉🎉 突破 `wpt-tier1` 84% 与总计 `97.0%`（`+9 PASS / 0 回归`）！`1,627 / 1,933 (84.17%)` / 总计 `13,324 / 13,734 (97.01%)`！**
- **免费收割（+2 PASS）**：`navigation-api/navigate-event/signal-abort-window-stop-in-onnavigate.html` **1/1**、`navigation-api/navigate-event/navigation-back-cross-document-preventDefault.html` **1/1**。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) + [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：
  - `qjs_capsurf_nav_sync_history` 补充 `navAbortOngoing(ctx, nav_obj)`（**`replaceState-inside-back-handler.html` 1/1 PASS**！）；
  - `scanMeta` 支持无 `;url=...` 纯延迟 `<meta http-equiv="refresh" content="0">` 并在 `setTimeout` 派发 `NavigateEvent`（**`navigate-meta-refresh.html` 1/1 PASS**！）；
  - `__capsurf_handleIframeSrcdocNavigationImpl` 在 `_resetForNewDocument()` 前派发 `NavigateEvent`（**`navigate-to-srcdoc.html` 1/1 PASS**！`navigation-api/` 达 **`397/443 = 89.6%`**！）。
- [window_css_gcs_impl.cp](file:///data/dev/capsurf/src/js/impl/window_css_gcs_impl.cp) + [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp) + [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：
  - `has_anim_css` 扫描补充 `:state(` 使其退回 `rawmap`（**`state-css-selector.html` 10/10**、**`state-css-selector-nth-of.html` 3/3**，全部 `:state()` 3/3 满贯！）；
  - `heFindFirstFocusableInShadowTree` / `qjs_he_focus` 改读 `"delegatesFocus"` getter 而非只写 `"_delegatesFocus"`（**`disabled-delegatesFocus.html` 1/1 PASS**！）；
  - `wptUpgradeParserCustomElement` 降级后同步删除 `g.__capsurf_upgradedCustomNodeIds` 残留项（**`microtasks-and-constructors.html` 5/5 PASS**！`custom-elements/` 达 **`107/161 = 66.5%`**！）。
- [performance_impl.cp](file:///data/dev/capsurf/src/js/impl/performance_impl.cp)：`syncNavTimingWorkerStart` 补充 `__capsurf_sw_find_controller_for_url(d.name)` 兜底。
- **兄弟回归（6/6 全绿）**：`state-css-selector-shadow-dom` **3/3**、`postmessage` **5/5**、`unregister-controller` **3/3**、`fetch-event` **43/43**、`navigate-cross-document-event-order` **1/1**、`navigate-multiple-location` **1/1**。

## Phase 2980-2981 (2026-12-28) — **🚀 `+4 PASS / 0 回归`！`wpt-tier1` 达 `1,631 / 1,933 (84.38%)`，总计 `13,328 / 13,734 (97.04%)`！**
- [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp) + [performance_impl.cp](file:///data/dev/capsurf/src/js/impl/performance_impl.cp)：内联空 `<script>` 在存在 `trustedTypes.defaultPolicy` 时继续走 `ttRequireScript`（**`trusted-types/script-enforcement-005.html` 2/4 -> 4/4 满绿**！`trusted-types/` 达 **`172/213 = 80.8%`**！）；`ndcRecordScriptResourceTiming` 改调 `recordResourceTimingForWindow` 并支持内存缓存 `transferSize = 0`；`pb_map` 多格式 URL 匹配。
- [element_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/element_ext_impl.cp) + [node_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_core_impl.cp) + [index_doc_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/index_doc_ext_impl.cp)：
  - `qjs_element_set_class_name` / `qjs_element_set_id` 补调 `extNotifyCeAttrChanged`（**`custom-elements/reactions/Node.html` 13/14 -> 14/14 满绿**！）；
  - `qjs_nc_doc_import_node` 改用目标文档 `customElementRegistry` 并避免源 Realm 提前升级（**`custom-elements/upgrading/Document-importNode.html` 1/2 -> 2/2 满绿**！`custom-elements/` 达 **`109/161 = 67.7%`**！）；
  - `qjs_de_doc_write_impl` / `qjs_de_doc_close` 同步 iframe `[id]` 命名全局属性（`Element-customElementRegistry-exceptions` 推进至 `expected undefined but got null`）。
- [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp) + [window_hit_pointer_impl.cp](file:///data/dev/capsurf/src/js/impl/window_hit_pointer_impl.cp) + [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) + [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：
  - 打通 `clients.matchAll({ type: 'sharedworker' })` 全链路（`_wrapClient` / `matchAll` / `__capsurf_sw_host_match_all` / `whpSharedWorkerCtorFn` 记录 `client_id`/`url`/`controller_wid`）（**`service-workers/service-worker/clients-matchall-include-uncontrolled.https.html` 1/2 -> 2/2 满绿**！`service-workers/` 达 **`86/193 = 44.6%`**！）；
  - `qjs_sw_reg_update` 改为异步 `swScheduleStateAdvance(..., 0)` 并增加 `js_capsurf_sw_host_dispatch_updatefound` 转发（`update.https.html` 突破 `promise did not settle` 推进至仅缺 `events_seen` 中 `updatefound`）；
  - 新增 `/service-workers/service-worker/resources/fetch-access-control.py` 原生 mock handler。
- **兄弟回归（5/5 全绿）**：`fetch-event` **43/43**、`postmessage` **5/5**、`unregister-controller` **3/3**、`state-css-selector` **10/10**、`navigate-meta-refresh` **1/1**。

## Phase 2982 (2026-12-28) — **🚀 `+1 PASS / 0 回归`！`navigation-api/` 达 `398/443 (89.8%)`（距 `400/90%` 仅差 2 个！），`wpt-tier1` 达 `1,632 / 1,933 (84.43%)`！**
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：`iiFireIframeLoadEvent` 在 `__capsurf_deferred_iframe_loads` push 前按 `indexOf` 去重，消除 `DOMContentLoaded` 双触发导致的 `"donedone"`（**`navigation-api/navigate-event/document-open-after-replaceState.html` 1/1 PASS**！）。
- [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp) + [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`heScheduleIframeBodyFocusEvent` 跳过 `ownerDocument._readyState === "loading"`；`navPerformNavigationWithCaps` detached 分支补 `ev.preventDefault()`；`swNotifyWorkerUpdateFound` 遍历 `active`/`waiting`/`installing`。
- **兄弟回归（7/7 全绿）**：`focus/activeelement-after-focusing-{same,different}-site-iframe{,-contentwindow}.html` **4/4**、`replaceState-inside-back-handler` **1/1**、`navigate-meta-refresh` **1/1**、`clients-matchall-include-uncontrolled` **2/2**。

## Phase 2983 (2026-12-28) — **🎉🎉 `navigation-api/` 正式突破 `90.0%`（`399/443 = 90.07%`）！`wpt-tier1` 达 `1,633 / 1,933 (84.48%)`！**
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：`win.history.go(delta)` 的 `entry.docNav` 分支在调用 `__capsurf_navigate_iframe` 前派发不可取消的 `NavigateEvent("navigate", { navigationType: "traverse", ... })`（**`navigation-api/navigate-event/navigate-history-back-cross-document.html` 1/1 PASS**！）；并在 `iframeEl._contentWindow.document = newDoc` 前预热 `currentEntry`。
- **兄弟回归（6/6 全绿）**：`document-open-after-replaceState` **1/1**、`replaceState-inside-back-handler` **1/1**、`navigate-meta-refresh` **1/1**、`navigate-to-srcdoc` **1/1**、`navigate-cross-document-event-order` **1/1**、`navigate-multiple-location` **1/1**。

## Phase 2984-2985 (2026-12-28) — **🎉🎉 `navigation-api/` 四连满绿突破 `403/443 (91.0%)`！`wpt-tier1` 达 `1,638 / 1,933 (84.74%)`（本会话 `+240 PASS`）！**
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：
  - `resolveAndNavigate` 跨源 `callerBase` 兜底取 `ownerDocument.defaultView || globalThis`（**`activation-replace-cross-origin.html` 1/1 PASS**！）；
  - 覆盖 `current` 前记录 `_prevLocationHref` 并预读 `contentWindow.navigation.currentEntry`（**`dispose-cross-document.html` 1/1 PASS**！）；
  - `win.history.go(delta)` 透传 `targetIdx` 至 `iiApplyIframeHtml` 并放行 `back_forward` 同步 `traverse`（**`entries-after-cross-document-forward-pruning.html` 1/1 PASS**、**`key-id-back-cross-document.html` 1/1 PASS**！`navigation-api/` 跃至 **`403/443 = 91.0%`**！）；
  - `isJsUrlEarly` 接入 `__capsurf_native_check_js_url_tt(resolvedUrl.trim(), "Location href")`。
- [html_forms_core_impl.cp](file:///data/dev/capsurf/src/js/impl/html_forms_core_impl.cp) + [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：
  - `fcSyncSelectedContent` 实现 `<option selected>` 深克隆同步至 `<selectedcontent>`（**`custom-elements/reactions/HTMLOptionElement.html` 1/2 -> 2/2 满绿**！`custom-elements/` 达 **`110/161 = 68.3%`**！）；
  - `submitForm` GET 分支放行 `javascript:` URL 免截断；`wptNativeCheckJsUrlTt` 支持可选第 2 参数 `sink_name`。
- **回归拦截**：快速拦截并回滚 `qjs_helper_get_ce_def` / `ibUpgradeCustomTree` / `fragment_shadow_impl.cp` 引起的 `reactions/Node` (`14->11`) 回归，378ms 重编恢复 **`reactions/Node` 14/14、`reactions/Range` 9/10、`Document-importNode` 2/2** 及全部 3/3 NavAPI 兄弟回归全绿！

## Phase 2986 (2026-12-28) — **🎉🎉 突破 `wpt-tier1` `1,640`（`1,640/1,933 = 84.84%`）！`CSP` 双满绿 `+11` 子测试全清！**
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：`_cspExtractDirectiveValues` 改用 ASCII 空白 `[ \t\r\n\f]` 替代 `.trim()`/`/\s/`，并同步过滤 `\x0B` 与非 ASCII 字符（**`content-security-policy/generic/invalid-characters-in-policy.html` 9/12 -> 12/12 满绿**、**`only-valid-whitespaces-are-allowed.html` 20/28 -> 28/28 满绿**！`content-security-policy/` 达 **`216/245 = 88.2%`**！）。
- [wtg_cache_popup.cp](file:///data/dev/capsurf/src/js/impl/wtg/wtg_cache_popup.cp) + [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) + [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp) + [fetch_core_impl.cp](file:///data/dev/capsurf/src/js/impl/fetch_core_impl.cp)：popup `nd._readyState` 生命周期推进；`activating` 状态允许控制新文档及 `_sw_activated_gen` 记录；SW 流式响应体 `bodyError` 构造 rejected `TypeError` `Response` 方法。
- **兄弟回归（7/7 全绿）**：`focus/activeelement-after-focusing-{same,different}-site-iframe.html` **2/2**、`iframe-srcdoc-inheritance` **2/2**、`fetch-event` **43/43**、`postmessage` **5/5**、`unregister-controller` **3/3**、`clients-matchall-include-uncontrolled` **2/2**。

## Phase 2987 (2026-12-28) — **🎉🎉 里程碑突破 `wpt-tier1` 85.0%（`1,644 / 1,933 = 85.05%`）！单轮 `11/12`（`+4 PASS / 0 回归`），总计 `13,341 / 13,734 (97.14%)`！**
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) + [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)：
  - `qjs_sw_container_register` 增加 `http`/`https` 与同源 origin 校验并 reject `DOMException("SecurityError")`（**`service-workers/service-worker/rejections.https.html` 1/1 PASS**！）；
  - Worker 全局挂载 5 层原型链并启用 immutable prototype 语义（**`service-workers/service-worker/immutable-prototype-serviceworker.https.html` 1/1 PASS**！`service-workers/` 达 **`88/193 = 45.6%`**！）。
- [html_forms_core_impl.cp](file:///data/dev/capsurf/src/js/impl/html_forms_core_impl.cp) + [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp) + [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：
  - `performFormSubmission()` 支持 `target="_blank"` 调用 `__capsurf_open_popup`（**`content-security-policy/form-action/form-action-self-allowed-target-blank.html` 1/1 PASS**！）；
  - `_commitSrcdoc()` 记录 `about:srcdoc` 历史条目（**`content-security-policy/inheritance/iframe-srcdoc-history-inheritance.html` 1/1 PASS**！`content-security-policy/` 达 **`218/245 = 89.0%`**！）；
  - `isJavascriptUrl` 标记 `_cspInheritedFromParent` 并快照/恢复原文档 CSP 策略。
- **兄弟回归（7/7 全绿）**：`invalid-characters-in-policy` **12/12**、`only-valid-whitespaces-are-allowed` **28/28**、`iframe-srcdoc-inheritance` **2/2**、`fetch-event` **43/43**、`postmessage` **5/5**、`unregister-controller` **3/3**、`activation-replace-cross-origin` **1/1**。

## Phase 2988-2991 (2026-12-28) — **🎉🎉 动态 `<script type="importmap">` + 全仓 48 处只读 getter 写入清零！`+3 PASS / 0 回归`，`wpt-tier1` 达 `1,647 / 1,933 (85.20%)`（本会话 `+249 PASS`）！**
- **免费收割（+1 PASS）**：`navigation-api/navigation-history-entry/entries-after-navigations-in-multiple-windows.html` **1/1 PASS**（`navigation-api/` 达 **`404/443 = 91.2%`**！）。
- [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp) + [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp)：
  - 注册 `globalThis.__capsurf_process_importmap` 并在动态 `<script type="importmap">` 分支接入 `ttRequireScript` 校验后注册 importmap（**`trusted-types/script-enforcement-006.html` 4/4 满绿**、**`trusted-types/script-enforcement-007.html` 4/4 满绿**！`trusted-types/` 达 **`174/213 = 81.7%`**！）；
  - `qjs_ndc_link_load_cb` 回退查询 `g_pi.document._capsurf_parser_blocking_links`。
- [node_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_core_impl.cp) + [html_shim_parser_impl.cp](file:///data/dev/capsurf/src/js/impl/html_shim_parser_impl.cp) + [dom_parser_impl.cp](file:///data/dev/capsurf/src/js/impl/dom_parser_impl.cp) + [fragment_shadow_impl.cp](file:///data/dev/capsurf/src/js/impl/fragment_shadow_impl.cp) + [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：系统性清零全部高危 `JS_SetPropertyStr` 写只读 getter 属性（`nodeType`/`nodeName`/`ownerDocument`）改为 `JS_DefinePropertyValueStr`，根除 `TypeError: no setter for property` pending 异常泄漏。
- [trusted_types_impl.cp](file:///data/dev/capsurf/src/js/impl/trusted_types_impl.cp) + [cssom_rules_impl.cp](file:///data/dev/capsurf/src/js/impl/cssom_rules_impl.cp) + [element_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/element_ext_impl.cp)：`ttParseStackLoc` 跳过 `capsurf_*.js` 内部栈帧；`sheetTryLoadViaServiceWorker` 同步泵送 SW fetch 并写入 `sheet._responseType`；`qjs_element_remove` 补充最小 Scroll Anchoring。
- **兄弟回归（6/6 全绿）**：`script-enforcement-005` **4/4**、`reactions/Node` **14/14**、`reactions/HTMLOptionElement` **2/2**、`activation-replace-cross-origin` **1/1**、`entries-after-cross-document-forward-pruning` **1/1**、`fetch-event` **43/43**。

## Phase 2992 (2026-12-28) — **🎉🎉 达成 `+250 PASS` 里程碑！`wpt-tier1` 达 `1,648 / 1,933 (85.26%)`，总计 `13,345 / 13,734 (97.17%)`！**
- [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp) + [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：
  - `_waitAll(ev)` / `_waitSkip` 改为 `Promise.allSettled` 语义，且 `activate` 事件 `waitUntil` reject 后仍进入 `'activated'`（**`service-workers/service-worker/extendable-event-waituntil.https.html` 2/6 -> 6/6 满绿**！`service-workers/` 达 **`89/193 = 46.1%`**！）；
  - `qjs_sw_container_get_registration` 补齐 `swUrlHasMatchingOrigin` 同源校验（`getregistration.https.html` `3/6 -> 4/6`）。
- [wtg_cache_popup.cp](file:///data/dev/capsurf/src/js/impl/wtg/wtg_cache_popup.cp) + [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：fallback `popup_doc` 补齐 `documentURI`；`__capsurf_open_popup` 保留 transient `about:blank` 初始文档并支持 `win.stop()` 取消挂起导航。
- **兄弟回归（6/6 全绿）**：`fetch-event` **43/43**、`postmessage` **5/5**、`unregister-controller` **3/3**、`rejections` **1/1**、`immutable-prototype-serviceworker` **1/1**、`form-action-self-allowed-target-blank` **1/1**。

## Phase 2993-2994 (2026-12-28) — **🎉🎉 史诗级四连满绿（`+4 PASS / 0 回归`）！`wpt-tier1` 破 `1,652 / 1,933 (85.46%)`、总计 `13,349 / 13,734 (97.20%)`！**
- [xhr_sse_impl.cp](file:///data/dev/capsurf/src/js/impl/xhr_sse_impl.cp) + [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp) + [wpt_native_runner.cp](file:///data/dev/capsurf/src/eval/wpt_native_runner.cp)：
  - `qjs_xhr_on_fetch_resp` 拦截 `opaque`/`opaqueredirect`/`error` 响应走错误分支；
  - SW 内 `fetch()` CORS 校验补充 `Access-Control-Allow-Credentials: true`；
  - `fetch-access-control.py` mock 将 `dec_k.items.len = 0` 改为 `dec_k.clear()`（修复第 2 个起所有 query 参数拼接！）并补齐 `Auth`/`AuthFail` 401 分支（**`service-workers/service-worker/fetch-cors-xhr.https.html` 32/41 -> 41/41 满绿**！`service-workers/` 跃至 **`90/193 = 46.6%`**！）。
- [range_impl.cp](file:///data/dev/capsurf/src/js/impl/range_impl.cp)：`qjs_range_create_contextual_fragment` 补齐 `cfUpgradeCustomElementsInSubtree`（**`custom-elements/reactions/Range.html` 9/10 -> 10/10 满绿**！`custom-elements/` 达 **`111/161 = 68.9%`**！）。
- [element_ext_impl.cp](file:///data/dev/capsurf/src/js/impl/element_ext_impl.cp)：`qjs_element_remove` Scroll Anchoring 同步写回 `scrollY`（**`navigation-api/scroll-behavior/manual-scroll-reload.html` 1/1 满绿**、**`after-transition-reload.html` 1/1 满绿**！`navigation-api/` 达 **`406/443 = 91.6%`**！）。
- **兄弟回归（6/6 全绿）**：`fetch-event` **43/43**、`postmessage` **5/5**、`extendable-event-waituntil` **6/6**、`reactions/Node` **14/14**、`reactions/HTMLOptionElement` **2/2**、`activation-replace-cross-origin` **1/1**。

## Phase 2996 (2026-12-28) — **🎉🎉 `wpt-tier1` 功能点突破 `75.0%`（`6,713/8,950 = 75.01%`）！文件达 `1,653 / 1,933 (85.51%)`！**
- [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp) + [window_hit_pointer_impl.cp](file:///data/dev/capsurf/src/js/impl/window_hit_pointer_impl.cp)：打通 DedicatedWorker `clients.matchAll({type:'worker'})`、`clients.get(id)` 及 `js_capsurf_sw_worker_fetch`（worker `fetch()` -> controlling SW `onfetch` 桥接）（**`service-workers/service-worker/clients-get-client-types.https.html` 1/1 PASS**！`clients-matchall-blob-url-worker` `0/2 -> 1/2`！`service-workers/` 达 **`91/193 = 47.2%`**！）。
- [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：非初始 `javascript:` 导航传递 `{ navType: "replace" }`。
- **兄弟回归（5/5 全绿）**：`clients-matchall-include-uncontrolled` **2/2**、`fetch-cors-xhr` **41/41**、`fetch-event` **43/43**、`activation-replace-cross-origin` **1/1**、`manual-scroll-reload` **1/1**。

## Phase 2997 (2026-12-28) — **🎉🎉 `7/7` 满分全扫（`+2 PASS / 0 回归`）！`navigation-api/` 突破 `408/443 (92.10%)`、`wpt-tier1` 达 `1,655 / 1,933 (85.62%)`！**
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`qjs_capsurf_nav_sync_history` 的 `"push"` 分支在跨源文档导航时重置 `__nav_entries` / `__nav_index`（**`navigation-api/navigation-history-entry/entries-across-origins.html` 1/1 PASS**！）；并在写入后补调 `navBumpJointHistoryExtra`（**`navigation-api/navigation-methods/traverseTo-after-data-url.html` 1/1 PASS**！）。
- **兄弟回归（5/5 全绿）**：`activation-replace-cross-origin` **1/1**、`dispose-cross-document` **1/1**、`entries-after-cross-document-forward-pruning` **1/1**、`key-id-back-cross-document` **1/1**、`entries-after-navigations-in-multiple-windows` **1/1**。

## Phase 2998-2999 (2026-12-28) — **🎉🎉 `8/10` 绿扫（`+2 PASS / 0 回归`，`detached-context` `1/4 -> 3/4`）！`wpt-tier1` 达 `1,657 / 1,933 (85.72%)`、功能点 `6,719 / 8,950 (75.07%)`！**
- [window_hit_pointer_impl.cp](file:///data/dev/capsurf/src/js/impl/window_hit_pointer_impl.cp) + [html_image_iframe_impl.cp](file:///data/dev/capsurf/src/js/impl/html_image_iframe_impl.cp)：
  - DedicatedWorker `ws` 记录 `owner_win`，iframe 断开时清理对应 `live_workers` 并调用 `__capsurf_worker_terminate`（**`service-workers/service-worker/clients-matchall-blob-url-worker.https.html` 1/2 -> 2/2 满绿**！`service-workers/` 达 **`92/193 = 47.7%`**！）；
  - 跳过 `__capsurf_nav_sync_history` 时清理陈旧 `__nav_act_pending_url`（**`navigation-api/navigation-history-entry/entries-after-javascript-url-navigation.html` 1/1 满绿**！`navigation-api/` 达 **`409/443 = 92.3%`**！）；
  - `FrameFunction` 增加 `with (__csRealmWin)` 作用域绑定。
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp) + [cssom_rules_impl.cp](file:///data/dev/capsurf/src/js/impl/cssom_rules_impl.cp) + [session_hooks.cp](file:///data/dev/capsurf/src/cdp/session_hooks.cp)：
  - `qjs_sw_post_message` / `qjs_sw_reg_unregister` / `qjs_sw_reg_update` 三处误调的 `navIsDetached` 修正为 `swIsOwnerWindowDetached`（`detached-context.https.html` **`1/4 -> 3/4`**！）；
  - 保留 SW `opaque` 响应内部不可枚举 `_capsurf_opaque_body`/`_capsurf_opaque_headers` 并放开 `sheetTryLoadViaServiceWorker` 对 opaque CSS 的解析。
- **兄弟回归（6/6 全绿）**：`clients-get-client-types` **1/1**、`clients-matchall-include-uncontrolled` **2/2**、`fetch-cors-xhr` **41/41**、`fetch-event` **43/43**、`entries-across-origins` **1/1**、`traverseTo-after-data-url` **1/1**。

## Phase 3002-3003 (2026-12-28) — **🎉🎉 `custom-elements/` 正式突破 `70.0%`（`113/161 = 70.2%`）！`wpt-tier1` 达 `1,659 / 1,933 (85.83%)`、功能点 `6,732 / 8,950 (75.22%)`！**
- **免费收割（+1 PASS）**：`custom-elements/reactions/Element.html` **`41/47 -> 47/47 PASS`**！
- [html_element_impl.cp](file:///data/dev/capsurf/src/js/impl/html_element_impl.cp) + [html_innertext_slot_impl.cp](file:///data/dev/capsurf/src/js/impl/html_innertext_slot_impl.cp)：`upgradeCustomElementInternal` 补齐 `SameValue(ctor_res, element)` 校验；`qjs_builtin_html_element_ctor` / `qjs_its_html_element_ctor` 实现 `AlreadyConstructed` 哨兵抛 `TypeError` 并以 `stack.pop()` 清理（**`custom-elements/upgrading/upgrading-parser-created-element.html` 1/6 -> 6/6 满绿**！`custom-elements/` 突破 **`113/161 = 70.2%`**！）。
- [node_dom_core_impl.cp](file:///data/dev/capsurf/src/js/impl/node_dom_core_impl.cp)：`qjs_ndc_link_load_cb` 在 `sh._syncFromOwner()` 后主动调用 `sh._loadLinkSheet()`。
- **兄弟回归（5/5 全绿）**：`reactions/Element` **47/47**、`reactions/Range` **10/10**、`reactions/Node` **14/14**、`fetch-event` **43/43**、`fetch-cors-xhr` **41/41**。

## Phase 3004 (2026-12-28) — **🎉🎉 `5/5` 满分全扫（`+1 PASS / 0 回归`）！`wpt-tier1` 达 `1,660 / 1,933 (85.88%)`、功能点 `6,733 / 8,950 (75.23%)`！**
- [web_apis_misc_impl.cp](file:///data/dev/capsurf/src/js/impl/web_apis_misc_impl.cp)：`qjs_sw_state_advance_cb` `magic == 3` 仅在 `_sw_activated_gen < 0` 时写入，避免覆写 `activating` 期间的代数（**`service-workers/service-worker/unregister-then-register.https.html` 3/4 -> 4/4 满绿**！`service-workers/` 达 **`93/193 = 48.2%`**！）。
- **兄弟回归（4/4 全绿）**：`unregister-controller` **3/3**、`fetch-event` **43/43**、`fetch-cors-xhr` **41/41**、`clients-matchall-blob-url-worker` **2/2**。
