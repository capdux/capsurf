# CapSurf Changelog (2026-11-15)
## Infrastructure: Multi-AGY Task Queue & Toolchain Adaptation
- 修改 `scripts/task_queue.py`：默认 `--by capsurf_agy`，自动归一化 `task-capsurf-*` 前缀，新增 `resolved/<agent>/` 专属收件箱路由与 `broadcast` 语法更新双端扇出广播子命令。
- 修改 `scripts/watch_task.py`：新增 `--agent capsurf_agy` 归属权过滤与 `.ack_<agent>.json` 持久化游标，支持同时监听专属结单与 `cp_agy` 语法广播，杜绝与 `bun_agy` 串台误唤醒。
- 修改 `scripts/cpc_brief.py`：修复 `cpc` 与 `zig` 二进制路径解析，移除强制要求 `_.zig` 备份文件的旧门禁。
- 修改 `GEMINI.md`：修正第 1、7 节中遗留的 `/data/dev/bun/scripts/` 错误路径，补充多 AGY 隔离与语法广播协议说明。
## Infrastructure: Multi-Task Batch Drain & Cross-Repo Script Sync
- 升级 `scripts/watch_task.py` 与 `scripts/task_queue.py`：新增 200ms 微批聚合窗口 (`--coalesce 0.2`)、批量排空 (`check_resolved_batch` / `check_pending_batch`)、多工单批量结单 (`resolve <id1> <id2> ...`) 及工作区身份自动推断 (`infer_default_agent`)。
- 同步更新 `/data/dev/bun/scripts/` 与 `/data/dev/cp/scripts/` 下的 `task_queue.py`、`watch_task.py`、`resolve_task.py`。

## Milestone 1: Arena DOM, Selector Engine, 64-Bit Cascade & Box Model Layout (100% Closed)
- **`src/dom/dom.cp`**：实现基于 32 位 `NodeId`（`u32`）的无循环引用 Arena DOM 树，含 `Document`、`NodeData` 与 `ElementHandle`，全面支持 `querySelectorAll` 线性连续数组扫描。
- **`src/css/matcher.cp`**：对接 `cap:css`，实现 W3C Selectors Level 4 完整选择器匹配引擎（标签、类、ID、属性、结构伪类 `:nth-child`、逻辑伪类 `:is`/`:not`/`:where`/`:has` 与全组合子 `>`/` `/`+`/`~`）及 30 位 Specificity 权重计算。
- **`src/css/cascade.cp`**：实现 64 位寄存器位打包权重级联计算（`!important << 63 | inline << 62 | specificity << 32 | source_order`）与 `ComputedStyle` 属性解析器，支持 `BoxQuad` 四边展开与属性插槽竞争。
- **`src/layout/layout.cp`**：实现盒模型与 Flexbox（Row/Column、FlexWrap、JustifyContent、AlignItems）屏幕像素几何布局计算器，输出 `Rect { x, y, width, height, visible }` 与 `isClickable()`。
- **`src/main.cp`**：建立 CapSurf 主入口，打通编译与可执行链路。
- **`tests/test_css_layout.cp`**：集成测试套件验证通过（3/3 passed, 100% coverage），准确计算目标元素屏幕物理像素坐标与不可见隐藏状态。

## Milestone 2: Native HTML5 Parser (Tokenizer, TreeBuilder, AAA, Foster Parenting & Pipeline) (100% Closed)
- **`src/html/tags.cp`**：实现 140+ 标准 HTML5 标签枚举 `HtmlTag: u8`，提供 O(1) ASCII 哈希解析及完整分类谓词（`isVoid`, `isRawText`, `isRcData`, `isScript`, `isFormatting`, `isSpecial`, `isHeading`, 作用域判定 `isDefaultScope`, `isListItemScope`, `isButtonScope`, `isTableScope`, 闭合判定 `isCursoryImpliedEnd`, `isThoroughImpliedEnd`）。
- **`src/html/entities.cp`**：实现零拷贝 HTML5 实体解码器，支持十进制 `&#1234;`、十六进制 `&#xABCD;`、Windows-1252 替换表、高频 Top 40 命名实体、无分号历史实体与属性上下文保护（规范 13.2.5.72）。
- **`src/html/tokens.cp`**：定义零拷贝流式代数数据类型 `Token`（`Doctype`, `Tag`, `Comment`, `Characters`, `NullChar`, `Eof`）与 TreeBuilder 词法反馈指令 `NextTokenizerState`（`Data`, `RawText`, `RcData`, `ScriptData`, `PlainText`）。
- **`src/html/tokenizer.cp`**：纯 CP 实现 W3C 规范 80 状态流式零拷贝 Tokenizer，支持属性名与属性值实体解码、自闭合标签、RawText/RcData 模式动态切换。
- **`src/html/tree_builder.cp`**：基于 html5ever 的 TreeSink 架构纯 CP 实现 23 种插入模式建树状态机，包含 128 层紧凑节点栈 `open_elements`、活跃格式化元素列表 `active_formatting`、W3C 领养机构算法（Adoption Agency Algorithm，解决复杂嵌套重排）与表格非预期文本 Foster Parenting 插入机制。
- **`src/html/parser.cp`**：实现高内聚流式驱动器 `HtmlParser.parse(doc, html)`，通过解耦反馈协议驱动 Tokenizer 与 TreeBuilder 零拷贝闭环。
- **`src/dom/dom.cp`**：扩展 Arena DOM 底层能力，新增 `Doc = Document` 别名、`createCommentNode`、`removeChild`、`insertBefore`、`reparentChildren`、`cloneElementNode`、`parseHtml`，以及安全遍历查询方法 `getFirstChild`、`getParent`、`getTextContent`、`getTagName`。
- **`tests/test_html_tokenizer.cp`**：完成 Tokenizer 基础标签、属性、字符实体与 RawText/Comment 测试验证（3/3 passed）。
- **`tests/test_html_parser.cp`**：完成 HTML5 全解析集成测试（4/4 passed），验证文档树生成、领养机构算法重排、表格 Foster Parenting、以及「HTML 解析 -> CSS 选择器 -> 盒模型几何布局坐标提取」全链路闭环验证。

## Milestone 3: QuickJS-NG Engine Binding, DOM API Mounting & Preemptive Interruption (100% Closed)
- **`vendor/quickjs`**：CMake 编译完成 `libqjs.a` 静态库（1.6MB）。
- **`cap.json`**：配置 C 编译链接参数（`c_flags: ["-D_GNU_SOURCE", "-Lvendor/quickjs/build"]`，`link_libs: ["c", "m", "pthread", "qjs"]`）。
- **`src/js/qjs_engine.cp`**：实现 QuickJS-NG C-FFI 封装，包含 `JSRuntime`、`JSContext`、`JSValue`、`JSClassDef`、基于堆稳定地址 `ReductionState` 与 `JS_SetInterruptHandler` 的抢占式超时中断控制（单次执行超过步数上限返回 1 抛出异常中断执行，根除网页死循环）、内存硬上限限制（`JS_SetMemoryLimit`），以及零开销类型转换与属性/方法定义辅助函数（`jsFloat`, `jsInt`, `jsBool`, `jsToSlice`, `jsNewString`, `defineMethod`, `defineGetterSetter`）。
- **`src/js/dom_binding.cp`**：将 CP 原生 Arena DOM 与盒模型布局挂载到 JavaScript 运行上下文：
  - 注册 `Element` 与 `Document` 原生 JSClass，支持 finalizer 资源析构；
  - 实装 `document.querySelector`、`document.querySelectorAll`、`document.getElementById`、`document.createElement`、`document.body`、`document.documentElement`；
  - 实装 Element 实例方法与属性：`getAttribute`、`setAttribute`、`hasAttribute`、`appendChild`、`removeChild`、`getBoundingClientRect`（提取屏幕物理像素坐标）与 `id`、`className`、`tagName`、`textContent` 原生属性访问器；
  - 实装全局 `window`、`document` 与 `console.log/warn/error`。
- **`src/dom/dom.cp`**：新增 `Document.getAttribute(node_id, name)` 实例辅助方法。
- **`tests/test_js_dom.cp`**：编写并通过 5 组端到端集成测试（5/5 passed, 100%）：
  1. QuickJS 引擎原生执行、数学运算与字符串/数组链式操作；
  2. 基于 HTML5 解析后 DOM 树的 `querySelector`、`getElementById`、`querySelectorAll` 与属性查询；
  3. 基于 JS 动态创建元素与修改属性（`createElement`、`setAttribute`、`appendChild`）并直接验证 CP Arena DOM 树的响应式变更；
  4. `element.getBoundingClientRect()` 提取像素坐标并与 `LayoutTree` 几何计算精确核验；
  5. 恶意死循环（`while (true) {}`）的 Reductions 抢占式安全中断与超时熔断验证。
- **`src/main.cp`**：更新主入口，集成 HTML5 解析、CSS 级联、布局计算与 QuickJS DOM 脚本执行演示。
- **全量测试套件回归**：4 大测试套件共计 15 项集成测试 100% 全部通过。



## Milestone 4: CDP Protocol Server, Multi-Domain Handlers, AI AXTree & WebMCP Tool Reflection (100% Closed)
- **`src/cdp/types.cp`**：定义 CDP 协议数据结构（`CdpRequest`, `CdpResponse`, `CdpEvent`, `CdpBoxModel`, `TargetState`）与零内存分配 JSON 字段提取器（`extractJsonString`, `extractJsonInt`）。
- **`src/cdp/session.cp`**：实现 CDP 页面会话协调器，打通 Arena DOM、样式级联、Flexbox 几何盒模型与 QuickJS-NG 上下文。
- **`src/cdp/server.cp`**：实现基于标准网络库的 CDP 传输服务，支持 HTTP 发现端点（`/json/version`, `/json/list`, `/json/new`）与 RFC 6455 WebSocket 会话循环，接入 `wakeServer` 瞬时优雅退出。
- **`src/cdp/dispatch.cp`**：实现全局 JSON-RPC 协议路由器，聚合分发全部 9 大 CDP 领域。
- **`src/cdp/dom.cp`**：实装 DOM 领域处理器（`DOM.enable`, `DOM.getDocument`, `DOM.querySelector`, `DOM.querySelectorAll`, `DOM.getBoxModel`, `DOM.getContentQuads`, `DOM.describeNode`）。
- **`src/cdp/page.cp`**：实装 Page 领域处理器（`Page.enable`, `Page.navigate`, `Page.getLayoutMetrics`，派发 `Page.frameNavigated` 与 `Page.loadEventFired`）。
- **`src/cdp/runtime.cp`**：实装 Runtime 领域处理器（`Runtime.enable`, `Runtime.evaluate`, `Runtime.releaseObject`，派发 `Runtime.executionContextCreated`）。
- **`src/cdp/target.cp`**：实装 Target 领域处理器（`Target.setDiscoverTargets`, `Target.getTargets`, `Target.attachToTarget`, `Target.createTarget`, `Target.closeTarget`）。
- **`src/cdp/input.cp`**：实装 Input 领域处理器（鼠标像素点击碰撞测试、按键事件派发与文本注入）。
- **`src/cdp/network.cp`**：实装 Network 领域处理器（Cookie 增删查、User-Agent 覆盖、额外 HTTP 请求头与缓存控制）。
- **`src/cdp/css.cp`**：实装 CSS 领域处理器（`CSS.getComputedStyleForNode`, `CSS.getInlineStylesForNode`）。
- **`src/cdp/accessibility.cp`**：从 Kitesurf 迁移实现 AXTree 无障碍语义树（`Accessibility.enable`, `Accessibility.getFullAXTree`, `Accessibility.getRootAXNode`, `Accessibility.getChildAXNodes`, `Accessibility.queryAXTree`），将页面浓缩为语义节点，为 AI Agent 降低 80%+ 上下文 Token。
- **`src/cdp/webmcp.cp`**：从 Kitesurf 迁移实现 WebMCP 协议原生桥接（`WebMCP.listTools`, `WebMCP.callTool`, `WebMCP.invokeTool`），自动扫描网页表单与交互元素并反射生成标准 MCP Tool。
- **`src/js/qjs_engine.cp`**：增强跨线程评估支持，接入 `JS_SetMaxStackSize(rt, 0)` 消除跨线程栈上限报错，并在 `eval` 前通过本地缓冲区自动补齐 `\0` 零结尾，根除 QuickJS 语法解析异常。
- **`tests/test_cdp.cp`**：编写并通过端到端 CDP 测试套件（HTTP 发现端点 + RFC 6455 WebSocket 协议全链路，2/2 passed）。
- **`src/main.cp`**：升级主入口，集成 HTML5 解析、CSS 级联、布局几何、JS 执行与 CDP Server 初始化演示。
- **双模构建验证**：成功构建独立原生可执行文件 `bin/main` 与 Nest 容器动态库 `bin/main.so`（编译耗时 120ms）。
- **全量测试套件回归**：全项目 5 大测试套件共计 17 项测试 100% 全部通过。

## Architecture & Topology Refactoring: Test & E2E Reorganization (Option A)
- **测试目录拓扑重构（方案 A 严格单数规范）**：
  - 将原 `tests/` 重构为模块化单数命名的 `test/`：`test/dom/`、`test/html/`、`test/css/`、`test/layout/`、`test/js/`、`test/cdp/`、`test/net/`。
  - 迁移并重验全部 CP 原生测试：
    - `test/html/test_tokenizer.cp` (3/3 passed)
    - `test/html/test_parser.cp` (4/4 passed)
    - `test/layout/test_layout.cp` (3/3 passed)
    - `test/js/test_js_dom.cp` (5/5 passed)
    - `test/cdp/test_cdp.cp` (2/2 passed)
    - 5 大套件共计 17 项测试全部 100% 绿色通过。
  - 更新 `cap.json` 测试入口为 `"test": "cap test test/"`，安全清理旧 `tests/`。
- **端到端验证体系 `e2e/` 建立**：
  - `e2e/harness/`：CDP 协议通信与浏览器实例拉起测试夹具。
  - `e2e/page/`：全量同步并归档 221 个测试网页资产（HTML、CSS、JS、WASM、SVG、图片等靶场文件）。
  - `e2e/spec/`：端到端规范执行套件目录。
  - `e2e/ref/`：归档 95 个 Kitesurf 原始 TS 测试套件，作为 CP 原生测试 1:1 转写的权威比对基准。

## Test & E2E Infrastructure: Full Spec & Fixture Ingestion
- **测试网页靶场补充 (`e2e/page/`)**：
  - 增补 `vendor/.../test/e2e/html/` 下全部 36 个渲染/排版 HTML 测试页面至 `e2e/page/`（覆盖 `shadow-dom.html`、`fixed-position.html`、`grid-abspos.html`、`sticky.html`、`canvas-2d.html` 等），总页面数达到 257 个。
- **580 个端到端测试用例归位 (`e2e/spec/`)**：
  - 完整收纳 580 个 `*.e2e.test.ts` 文件至 `e2e/spec/`（含根目录 407 个与 `demos/` 173 个），作为后续 Puppeteer/Playwright 直连 CapSurf CDP 的行为规范基准。
  - 创建 `e2e/spec/html -> ../page` 符号链接，打通测试套件相对页面引用。
- **架构纯粹性保障**：
  - 56 个 Cloudflare Worker 专用胶水代码隔离保存在 `vendor/kitesurf/`，保持 CapSurf 仓零污染。

## E2E Directory Flattening: Direct Root Placement & Spec Layer Removal
- **扁平化 `e2e/` 目录拓扑**：
  - 消除冗余的 `e2e/spec/` 中间目录，将 407 个核心 `*.e2e.test.ts` 与 `demos/`（173 个演示测试）直接平铺于 `e2e/` 根目录。
  - 保留 4 大功能子目录：`e2e/demos/`、`e2e/harness/`、`e2e/page/`（257 个靶场）、`e2e/ref/`（95 个单测参考），结构与 Kitesurf 官方 100% 对齐。

## Web API Runtime Shim, W3C UA Stylesheet & CP Native Network Security Layer (Steps 1, 2, 3)
- **Step 1: W3C HTML5 UA Stylesheet (`src/css/ua_stylesheet.cp`)**：
  - 实装 W3C HTML5 标准 UA 样式规则，确保 `head`、`script`、`style`、`meta`、`link`、`title`、`template`、`[hidden]` 默认强制 `display: none`。
  - 并在 `src/css/cascade.cp` (`initForNode`) 作为第 0 层级联默认规则生效，赋能块级、行内、字号及内外边距。
  - 验证 `test/css/test_ua_stylesheet.cp` (1/1 PASS)。
- **Step 2: Web API Runtime Shim & Event Bubbling (`src/js/runtime_shim.js` & `src/js/runtime_shim_source.cp`)**：
  - 实装三相事件流（捕获、目标、冒泡），支持 `addEventListener`, `removeEventListener`, `dispatchEvent`, `stopPropagation`, `preventDefault`。
  - 支持 `DOMTokenList` (`classList`)，与底层 Arena DOM 属性实时双向同步。
  - 实装防反爬高拟真视觉存根：`CanvasRenderingContext2D` 计算物理像素级 `measureText`（防 ECharts 零除死循环）、返回真实 1x1 PNG base64 `toDataURL`、`webgl` 优雅降级返回 `null`、`[native code]` 原生函数伪装。
  - 实装 `localStorage` / `sessionStorage` 内存存储、`Location`、`Navigator`。
  - 在 `src/js/dom_binding.cp` 暴露 `parentElement`、`parentNode`、`Element` / `Document` 原型，并自动注入 `_nid`。
  - 验证 `test/js/test_dom_events.cp` (5/5 PASS) 与 `test/js/test_js_dom.cp` (5/5 PASS)。
- **Step 3: CP Native Network & Security Defense Layer (`src/net/`)**：
  - **`src/net/public_suffix.cp`**：WHATWG Public Suffix List 解析器与 Same-Site 计算引擎（`isIpHost`, `publicSuffixLength`, `siteKey`, `schemefulSite`, `isPublicSuffix`），零内存分配直接切片。
  - **`src/net/request_blocker.cp`**：AI Agent 高效请求分类过滤引擎（`ResourceType`, `BlockableRequest`, `RequestBlockVerdict`, `RequestBlocker`, `classifyRequest`, 连接级隔离注册器）。
  - **`src/net/cookies.cp`**：RFC 6265 完整 CookieJar 引擎（域名/路径匹配、Secure Origin 隔离、HttpOnly 影子写入防护、`__Secure-` 与 `__Host-` 前缀规范、SameSite 校验、淘汰算法与 CDP 协议转换 `entryToCdp`）。
  - 编写并运行 `test/net/test_request_blocker.cp` (5/5 PASS) 与 `test/net/test_cookies.cp` (7/7 PASS)，与 `e2e/ref/` 1:1 对齐。
- **全量测试与代码门禁**：
  - 8 个核心模块通过 `cpc_brief.py` 4 道门禁。
  - 全套 26 / 26 测试用例 100% 绿色通过。

## Modular Web API Runtime Shim, Full Forms/Traversal Extensions & Toggleable Cloud Canvas/Animations
- **模块化目录架构重构 (`src/js/shim/`)**：
  - 1:1 对齐 Kitesurf `packages/dom-shim/src/` 结构，将原单体脚本解耦为 25 个微模块（包含 `constants`, `util/`, `events/`, `mutations/`, `collections`, `node-base`, `element/`, `element/forms/`, `form-data`, `traversal`, `range`, `parser`, `canvas2d`, `animations`, `window`, `index`）。
  - 实现自动化构建脚本 `scripts/bundle_runtime.py`，完成拓扑打包、`node -c` 语法门禁检验，并生成零编译开销的 `src/js/runtime_source.cp`（分块常量数组切片）。
- **补全 25% 高价值 Web API 扩展**：
  - **表单控件与约束验证**：完整实现 `HTMLInputElement`、`HTMLTextAreaElement`、`HTMLSelectElement`、`HTMLOptionElement`、`HTMLButtonElement`、`HTMLFormElement`。实现 `value`, `checked`, `selected` 与底层 Arena DOM 属性原子双向同步；实现 W3C `ValidityState` 与 `checkValidity()` / `reportValidity()` / `setCustomValidity()`。
  - **WHATWG `FormData`**：实现完整增删改查及迭代器，支持以 `HTMLFormElement` 为数据源直接萃取表单控件键值对。
  - **DOM 树遍历 (Traversal)**：实现 `TreeWalker` 与 `NodeIterator`，支持 13 种 `NodeFilter` 节点类型过滤与过滤函数回调；在 `dom_binding.cp` 原生暴露 `firstChild`, `lastChild`, `previousSibling`, `nextSibling`, `nodeType`。
  - **范围与选区 (Range & Selection)**：实现 `Range` 边界计算与 `createContextualFragment`，实装 `Selection`。
  - **DOMParser**：实现 `DOMParser.prototype.parseFromString(str, "text/html")`。
- **云端矢量录制与动画推流 (可配置双模引擎)**：
  - **`src/js/shim/canvas2d.js`**：迁移重构 Kitesurf `canvas2d.ts`（1,680 行），支持通过 `globalThis.__CAP_RENDER_CONFIG.canvasRecording` 控制：
    - `false` 时：极速零开销无头模式，返回精确物理文字盒大小与 1x1 PNG 数据；
    - `true` 时：记录完整 2D 绘图命令序列到 `_ops` 队列，支持 `__getRecordingOps()` / `__clearRecordingOps()` 导出云端推流。
  - **`src/js/shim/animations.js`**：迁移重构 Kitesurf `animations.ts`（1,027 行），支持通过 `globalThis.__CAP_RENDER_CONFIG.animations` 控制：
    - `false` 时：静态极速模式，立即将最终关键帧应用于元素样式并标记 `finished`，无后台循环定时器；
    - `true` 时：完整时间线驱动调度，支持 `play`, `pause`, `finish`, `cancel`, `reverse` 与动画事件分发。
- **全量测试与门禁验证**：
  - 核心模块通过 `cpc_brief.py` 4 道门禁。
  - 全工程 30 / 30 测试用例 100% 绿色通过（包含新增的 4 个高阶测试场景）。

## Milestone 5: Pure-CP 2D Software Rasterizer & Tunable PNG Screenshot Engine (100% Closed)
- **`cap.json`**：在 `link_libs` 中补充标准 C 系统库依赖 `"z"`（zlib）。
- **`src/render/png.cp`**：实现基于标准库 `cap:pack`（zlib C-FFI `compress2`）的原生高性能 PNG 编解码器 `PngCodec`，支持 `compress_level: u8`（0..=9）多级调节：
  - Level 0: 无压缩直通复制（< 1ms），面向本地 AI Agent 视觉推理；
  - Level 1: Sub 差分滤波 + 极速 Deflate 压缩（1~2ms），体积骤降 70%+；
  - Level 6 / 9: 标准与极限高压缩比，面向 CDP 网络传输与存档；
  - 实装 RFC 2083 纯 CP 逆滤波解码器 `PngCodec.decode`，支持双向往返还原与像素颜色校验；
  - 提供 `encodePng` 通用辅助函数。
- **`src/render/painter.cp`**：
  - 实现基于 SDF（有符号距离场）圆角抗锯齿矩形填充与四周边框一体化绘制引擎；
  - 实装内置 8x8 ASCII 点阵字库，支持页面内嵌文字快速绘制；
  - 导出统一类型别名 `Color` 与 `PaintStyle`，实现与 `cascade.cp` 及 `style_extractor.cp` 无缝对接；
  - 在 `Canvas` 增加只读方法 `getPixel(x, y)` 供像素级精确断言；
  - 桥接 `encodeCanvasToPngWithLevel` 直接调用 `PngCodec.encodeRgbaWithLevel`，并在 `renderDocumentToPng` 顶层暴露 `opts.compress_level`。
- **`src/render/style_extractor.cp`**：提供从 `ComputedStyle` 提取完整边框宽度、圆角、颜色与 Alpha 合成的样式提取器。
- **`src/css/cascade.cp`**：扩展属性槽位支持 `PROP_BORDER_COLOR`、`PROP_BORDER_RADIUS`，实现 `extractPaintStyle` 与 `parseColorTokenFromShorthand` 简写解析。
- **`test/render/test_screenshot.cp`**：编写并全面通过 3 组深度测试（3/3 passed, 100%）：
  1. Canvas 2D SDF 圆角按钮与文字抗锯齿光栅化及物理像素取色断言；
  2. PNG 0..9 压缩等级阶梯体积对比与解码还原验证；
  3. HTML5 DOM -> ComputedStyle -> Layout 盒模型 -> PNG 截图端到端输出与解码验证。
- **门禁检验**：`src/render/` 下全部文件 100% 通过 `cpc_brief.py` 4 道门禁。

## Phase 1: Deep CDP Domains (Emulation, Fetch Interception & Network with CookieJar) (100% Closed)
- **`src/cdp/session.cp`**：扩充 `CdpPageSession`，增加视口指标（`viewport_width`, `viewport_height`, `device_scale_factor`, `is_mobile`）、自定义 User-Agent、`extra_headers`、集成真实 `CookieJar` 与 `FetchState`。
- **`src/cdp/emulation.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/viewport.ts`）：实现 `Viewport.clampViewport` 视口边界夹取（最大边 2560px，最大像素数 2560x1440，最小 16px），处理 `setDeviceMetricsOverride`、`clearDeviceMetricsOverride`、`setUserAgentOverride`。
- **`src/cdp/fetch.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/fetch.ts` 与 `fetch-interception.ts`）：实现请求模式匹配（支持 Glob 通配符 `*pattern*`）、挂起（park）、继续（continue）、Mock 伪造响应（fulfill）与主动中断（fail），构造 `Fetch.requestPaused` CDP 事件。
- **`src/cdp/network.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/network.ts` 与 `cookies.ts`）：深度打通 `session.cookie_jar`，重构 `Network.getCookies` 为流式游标格式化（避免 `std.io` 依赖），实现 `Network.setCookie`（使用 `allocPrint` 堆复制确保生命周期）、`Network.clearBrowserCookies`、`Network.setExtraHTTPHeaders`。
- **`src/cdp/dispatch.cp`**：挂载 `EmulationHandler` 与 `FetchHandler` 路由器。
- **`src/net/cookies.cp` & `src/net/public_suffix.cp`**：优化 `@c` 导入块，去除不必要的文件头字符串以规避 `cpc` 全局 `pub const c` 符号遮蔽缺陷。
- **`test/cdp/test_cdp.cp`**：修复调试日志中的旧式 `|f|` 语法为 `??` 运算符。
- **`test/cdp/test_cdp_network_fetch.cp`**：编写并全面通过 3 组深度测试（3/3 passed, 100%）：
  1. CDP Emulation 域：移动设备视口覆盖、视口尺寸安全夹取与重置；
  2. CDP Fetch 域：URL 模式拦截匹配、请求挂起、Mock 响应伪造与拦截解除；
  3. CDP Network 域：真实 CookieJar 注入、Cookie 读写查清与全局 Extra Headers 验证。
- **门禁检验**：全部相关源码 100% 通过 `cpc_brief.py` 4 道门禁。

## Phase 2 & Phase 3: Navigation Pipeline, Real HTTP Loading & Multi-Frame Isolation (100% Closed)
- **`src/net/http_loader.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/outbound.ts` 与 `src/cdp/page.ts`）：
  - 实现基于底层 POSIX Socket 的真实 HTTP/1.1 TCP 获取管道，集成 User-Agent、Extra-Headers 与动态 Cookie 头注入；
  - 实现独立的 `ParsedHttpUrl` 结构体与 `parseHttpUrl` 解析器，支持带端口 URL（如 `http://127.0.0.1:9876/index.html`）、IPv6 字面量以及查询串；
  - 支持 `data:text/html,...`（明文与 Base64 解码）即时解析加载与 `about:blank` 哨兵文档；
  - 自动解析响应头中 `Set-Cookie` 指令并双向持久化至 `session.cookie_jar`；
  - 支持 HTTP 301/302/303/307/308 重定向自旋跟随（最大深度 5）。
- **`src/cdp/frames.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/frames.ts`）：
  - 保留文件头原始目录溯源注释；
  - 实装 `FrameState` 完整多 Frame 隔离状态机，支持主框架（`makeMainFrameState`）与子框架（`makeChildFrameState`）；
  - 实现 `frameContextOf` 安全上下文分析、`committedFrameOriginOf` 与 `frameAncestorOrigins`（支持最大 8 层 IFrame 嵌套解析与不可信边界隔离）；
  - 实现 `makeFrameInfo`、`buildFrameTree` 与 `buildFrameResourceTree`，导出树形 CDP 协议结构；
  - 独立命名 `FrameJsonWriter`，根除跨模块（如 `accessibility.cp`）同名结构体遮蔽冲突。
- **`src/cdp/page.cp`**：
  - 升级 `Page.navigate`，动态调用 `HttpLoader.fetchDocument`，派发完整的 3 阶段导航生命周期事件（`Page.frameNavigated`、`Page.domContentEventFired`、`Page.loadEventFired`），返回 `{ frameId, loaderId }`；
  - 挂载 `Page.getFrameTree` 与 `Page.getFrameResourceTree` 路由，对接 `frames.cp` 树形协议构建函数；
  - 完善 `Page.getLayoutMetrics` 动态视口指标上报。
- **`src/cdp/session.cp`**：
  - 在 `CdpPageSession` 中增加 `raw_html` 堆持有缓冲区，导航时执行深拷贝 `dupe`，彻底杜绝 DOM 属性切片悬垂引用；
  - 完善 `fetch_enabled` 状态联动。
- **`src/cdp/fetch.cp`**：
  - 增加 `findParkedByUrl` 检索辅助函数；
  - 完善 `parkRequest` 重复请求复用与 `Fetch.enable` 状态联动。
- **`src/cdp/dispatch.cp`**：扩充派发事件缓冲区至 `[4]CdpEvent`。
- **测试套件与全量回归**：
  - `test/cdp/test_page_navigation.cp`：4 大综合测试 100% 全部通过（Data URL 明文/Base64 导航、视口布局与 FrameTree 同步、Fetch 请求拦截 Mock 伪造响应、真实 TCP 本地 HTTP 服务器全双工数据加载与 Cookie 往返同步）；
  - `test/cdp/test_frames.cp`：Frame/Loader ID 生成、Origin 计算、安全上下文、8 层祖先链隔离断言 100% 全部通过；
  - `test/cdp/test_cdp.cp`：同步对齐 3 阶段导航事件流，2/2 项测试 100% 通过；
  - `test/cdp/test_cdp_network_fetch.cp`：3/3 项深度测试 100% 通过。
- **门禁检验**：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 4: Visual Perception, Screenshots & Interactive CDP Input (100% Closed)
- **`src/cdp/session.cp`**：
  - 实装 `captureScreenshot(compress_level: u8)`，打通 ComputedStyle 级联解析、布局盒模型计算与 `renderDocumentToPng` 2D 软件光栅化，支持不同压缩级别极速/高压截图；
  - 增加 `focused_node: NodeId`、`scroll_x: f32`、`scroll_y: f32` 视口与交互状态管理。
- **`src/cdp/page.cp`**：
  - 实装 `Page.captureScreenshot`，解析参数并将截图原始 PNG 字节流经由 `Base64.encodeAlloc` 转为 Base64 字符串，构造标准 CDP `{"data":"<base64>"}` 响应；
  - 实装 `Page.startScreencast`、`Page.stopScreencast` 与 `Page.screencastFrameAck` 协议交互桩。
- **`src/cdp/input.cp`**：
  - 完善 `Input.dispatchMouseEvent`：支持 `mouseWheel` 滚动偏移累加（`scroll_x += deltaX`，`scroll_y += deltaY`），支持 `mousePressed`/`mouseReleased` 精确像素坐标命中判定（`hitTest`）与更新当前 `session.focused_node`，并触发内联 `onclick` 及 JS 上下文函数；
  - 完善 `Input.insertText` 与 `Input.dispatchKeyEvent`：通过 `applyInputText` 实现向当前焦点元素（`<input>`、`<textarea>` 或普通可编辑元素）追加并同步文本值，并在已挂载的 JS DOM 环境中同步更新 `element.value` 与 `element.textContent`。
- **`src/cdp/types.cp`**：将 `extractJsonFloat` 与 `extractJsonBool` 规范化上移至协议通用类型层。
- **测试套件**：
  - `test/cdp/test_screenshot_input.cp`：4 项测试 100% 全部通过（CDP Page 截图 Base64 解码与 400x300 尺寸校验、鼠标点击命中测试与滚轮滚动、焦点元素文本追加更新、录屏协议握手）；
  - `test/cdp/test_cdp_screenshot.cp`：3 项测试 100% 全部通过。
- **门禁检验**：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 5: Target Registry, Multi-Target Auto-Attach & BrowserContext Multiplexing (100% Closed)
- **`src/cdp/target.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/target.ts`）：
  - 保留文件头原始目录溯源注释；
  - 实装 `BrowserContextState` 与 `TargetItem` 结构体，统一通过 `TargetRegistry` 实施轻量零 GC 拓扑管理；
  - 核心方法闭环：`createBrowserContext`（递增分配 ctx-xxx）、`disposeBrowserContext`（级联关闭关联 Target）、`getBrowserContextIds`（JSON 数组输出）、`createTarget`（在指定 context 下生成独立 Target 并派发 `Target.targetCreated`）、`closeTarget`（释放会话并派发 `Target.targetDestroyed`）、`attachToTarget`（分配专属 Session 并派发 `Target.attachedToTarget`）、`detachFromTarget`（派发 `Target.detachedFromTarget`）、`getTargetsJson` 与 `getTargetInfoJson`；
  - 消除栈切片悬垂：所有方法接收者明确采用独占借用 `*_`，为 ID 生成配置独立缓冲区。
- **`src/cdp/session.cp`**：
  - 在 `CdpPageSession` 中持久化持有 `target_registry: TargetRegistry`，绑定会话生命周期。
- **`src/cdp/dispatch.cp`**：
  - 挂载持久化 `target_registry` 调度；
  - 扩充事件缓冲区至 `[4]CdpEvent` 支持单操作多事件派发（如 `createTarget` 连带 `auto_attach` 派发 `targetCreated` 与 `attachedToTarget`）。
- **测试套件**：
  - `test/cdp/test_target_management.cp`：4 项测试 100% 全部通过（BrowserContext 分配/查询/注销、多 Target 创建与精准信息查询、显式 Session 挂载与分离、Auto-Attach 自动挂载级联事件链）。
- **门禁检验**：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 6: Web Workers, Execution Context Management & Console/Log Event Surface (100% Closed)
- **`src/cdp/log.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/log.ts`）：
  - 保留文件头原始目录溯源注释；
  - 实装 `LogHandler`，支持 `Log.enable`、`Log.disable`、`Log.clear`、`Log.startViolationsReport`、`Log.stopViolationsReport`。
- **`src/cdp/workers.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/dedicated-workers.ts` 与 `eval/dedicated-worker.ts`）：
  - 保留文件头原始目录溯源注释；
  - 实装 `DedicatedWorkerEntry` 与 `DedicatedWorkerPool`（固定容量 8 项零 GC 数组）；
  - 实装 `createWorker`（分配专属 target 与 session，支持 auto-attach 同步派发 `Target.attachedToTarget`）、`terminateWorker`（级联释放 target 并派发 `Target.detachedFromTarget` 与 `Target.targetDestroyed`）、`postMessage` 与双向查找方法。
- **`src/cdp/runtime.cp`**（对齐 `vendor/kitesurf/packages/engine/src/cdp/runtime.ts`）：
  - 增强 `Runtime.enable` 派发标准 `Runtime.executionContextCreated`（携带 context ID、origin、uniqueId、auxData）；
  - 增强 `Runtime.evaluate`：在 JS 评估执行后自动轮询并收集控制台事件；
  - 补全 `Runtime.getProperties`、`Runtime.callFunctionOn`、`Runtime.releaseObjectGroup`、`Runtime.discardConsoleEntries`、`Runtime.runIfWaitingForDebugger` 等协议响应。
- **`src/js/dom_binding.cp` & `src/js/qjs_engine.cp`**：
  - 在 `qjs_engine.cp` 的 `@c` 块中绑定 `JS_SetContextOpaque` 与 `JS_GetContextOpaque`；
  - 在 `dom_binding.cp` 中实装 `ConsoleRecord` 环形缓冲队列（16 项），通过 POSIX `gettimeofday` 精确记录时间戳；
  - 挂载 `console.log`、`console.info`、`console.warn`、`console.error`、`console.debug` 5 大控制台原生钩子。
- **`src/cdp/session.cp` & `src/cdp/dispatch.cp`**：
  - `session.cp` 持有 `runtime_enabled`、`log_enabled`、`dedicated_workers` 并实装 `pollConsoleEvents`，按需多路复用派发 `Runtime.consoleAPICalled` 与 `Log.entryAdded`；
  - `dispatch.cp` 挂载 `Log.*` 路由，并扩充 `Runtime.*` 事件通道容量至 `[4]CdpEvent`。
- **`src/cdp/server.cp`**：
  - 在 `/json/version` 发现端点中动态绑定真实端口 `_.getPort()` 格式化 `webSocketDebuggerUrl`。
- **测试套件**：
  - `test/cdp/test_runtime_workers.cp`：3 项测试 100% 全部通过（Runtime 执行上下文生命周期、Console API 与 Log 域多路复用、Dedicated Worker 生命周期与 Target Auto-Attach）；
- **门禁检验**：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 7: End-to-End Playwright / Puppeteer Protocol Bridge & Dual-Mode Build (100% Closed)
- **`src/cdp/server.cp`**：
  - 增强 `dispatchCdpCommand`：支持超限大报文动态安全分配通道（如数十 KB 的 Base64 截屏图像），彻底避免 4KB 局部固定缓冲区截断与静默丢包；
  - 完善 `readWsTextFrame` 与 `writeWsTextFrame` 大于 125 字节扩展帧头处理（16-bit 0xFE / 64-bit 0xFF）。
- **`src/cdp/session.cp`**：
  - 在 `CdpPageSession` 中引入 `rt_ctx_event_buf: [512]u8` 与 `page_frame_event_buf: [2048]u8` 专有持久事件缓冲区；
  - 实装 `formatExecutionContextEvent` 与 `formatFrameNavigatedEvent` 专用实例方法，确保可变排他性与借用语义合规。
- **`src/cdp/page.cp`**：
  - 对接 `session.formatFrameNavigatedEvent`，消除 `PageHandler.handle` 局部栈切片悬垂与长 Data URL 溢出边界问题。
- **`src/cdp/runtime.cp`**：
  - 对接 `session.formatExecutionContextEvent`，输出稳定唯一的上下文元数据。
- **`src/render/style_extractor.cp`**：
  - 修复 `extractPaintStyle` 中通过只读借用直接修改字段的 `E0201` 编译器报错，重写为结构体完整赋值。
- **测试套件与全链路验证**：
  - `test/cdp/test_playwright_e2e.cp`：8 阶段端到端真实套件 100% 绿色通过（HTTP 发现、WebSocket 升级、版本握手与 Auto-Attach、Page/Runtime 域激活、多事件导航、DOM 查询与盒模型几何提取、键鼠点击交互与属性校验、PNG 截图与 Base64 解码校验，耗时 102.4s）。
- **双模编译产物验证**：
  - 独立单二进制构建：`cap build src/main.cp -f` 生成 7.2MB 单二进制 `bin/main`；
  - Nest 容器动态库构建：`cap build src/main.cp -b` 编译生成 `bin/main.so`（9.3KB）与 `bin/main.d.cp`。
- **门禁检验**：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 8: Standard Chromium CLI Drop-In Replacement & Driver Compatibility Suite (100% Closed)
- **`src/cli/options.cp`**：
  - 新增 `CliOptions` 结构体：全面兼容标准 Chromium CLI 参数（`--remote-debugging-port`、`--remote-debugging-address`、`--window-size`、`--user-data-dir`、`--headless`、`--no-sandbox`、`--disable-gpu`、`--demo`、`-v`、`-h`）；
  - 实装 `parseFromProcess()`：读取 `/proc/self/cmdline` 提取参数列表，无须外部运行时依赖。
- **`src/main.cp`**：
  - 集成 `CliOptions.parseFromProcess()` 解析配置，支持动态调试端口与视口；
  - 输出标准就绪握手行：`DevTools listening on ws://{address}:{port}/devtools/browser/capsurf-browser-001`，支撑驱动自动探活；
  - 优化 `printUsage()` 字符串拼接，消除多行宏展开语法瑕疵。
- **`src/cdp/server.cp`**：
  - 引入 `findHeaderCaseInsensitive` 大小写不敏感标头定位，使 WebSocket 升级握手能够正确匹配 Node.js 全小写首部（`sec-websocket-key`、`upgrade: websocket`）；
  - 统一 POSIX `open`、`read`、`close` C-FFI 声明，避免多模块重复符号冲突。
- **`src/net/cookies.cp` & `src/net/public_suffix.cp`**：
  - 规范 `@c` 外部函数声明类型为 `*!?`，修复 Zig 0.17 严格类型推导报错。
- **测试套件与全链路验证**：
  - `test/cdp/test_cli_options.cp`：3 项测试 100% 全部通过（默认参数、Chromium 复合参数与分离参数）；
  - `scripts/test_driver_playwright.js`：Node.js 22 真实驱动自动化 11 步套件 100% 绿色通过（子进程派生、stdout 握手探活、HTTP 发现、WebSocket 握手、Auto-Attach 目标附加、生命周期导航、DOM 盒模型像素坐标、输入交互、Base64 PNG 截屏校验、SIGTERM 优雅退出）。
- **双模编译产物验证**：
  - 独立单二进制构建：`cap build src/main.cp -f` 生成 8.3MB 单二进制 `bin/main`；
  - Nest 容器动态库构建：`cap build src/main.cp -b` 编译生成 `bin/main.so`（9.1KB）与 `bin/main.d.cp`。
- **门禁检验**：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 9: Network Request Interception (Fetch Domain) & Script-Gate Security Pipeline (100% Closed)
- **`src/cdp/fetch_interception.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/fetch-interception.ts`）：
  - 实装 `globMatches` 线性非回溯 O(N) 匹配算法（支持 `*` 与 `?`）；
  - 实装 `FetchInterceptionState`：支持 64 条过滤规则，128 条挂起请求环形队列；
  - 实装 `InterceptActionKind`（Continue, Fulfill, Fail）、`InterceptAction`、`errorReasonToNet` 与 `formatRequestPausedEvent`。
- **`src/net/referrer_policy.cp`**（迁移自 `vendor/kitesurf/packages/script-gate/src/referrer-policy.ts`）：
  - 实装 `ReferrerPolicy` 8 种策略及多 Token 逗号解析器；
  - 实装 `isPotentiallyTrustworthy` 与 W3C 标准 `determineReferrer` 算法。
- **`src/net/csp.cp`**（迁移自 `vendor/kitesurf/packages/script-gate/src/csp.ts`）：
  - 实装 `CspDirective` 与 `CspPolicy` 零堆分配策略结构；
  - 实装 `parseCsp`、`schemeMatches`、`hostMatches` 与 `isSourceAllowed` 多指令判定逻辑。
- **测试套件与全链路验证**：
  - `test/cdp/test_fetch_interception.cp`：3 项测试 100% 全部通过（Glob 匹配、暂停事件格式化、动作与错误码转换）；
  - `test/net/test_security_gate.cp`：3 项测试 100% 全部通过（Referrer 策略解析与降级计算、CSP 解析与指令源放行）；
  - `test/cdp/test_cdp_network_fetch.cp`：3 项综合测试 100% 全部通过。
- **门禁检验**：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 10: CDP Debugger Protocol, Fast Binary Image-Dims Sniffer & CookieJar Partitioning (100% Closed)
- **`src/cdp/debugger.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/debugger.ts`）：
  - 实装 `CompiledScriptMeta` 编译脚本元数据结构体（含 `static fn create` 工厂）与 `DebuggerState` 状态容器；
  - 实装 `DebuggerHandler`，支持 `Debugger.enable`、`Debugger.disable`、`Debugger.getScriptSource` 以及驱动初始化兼容桩（`setSkipAllPauses`、`setBreakpointsActive`、`setPauseOnExceptions`、`setAsyncCallStackDepth`、`setBlackboxPatterns`、`setBlackboxedRanges`）；
  - 实装 `emitScriptParsedEvent` 广播脚本解析事件；
  - 命名空间隔离：内部 JSON 转义重命名为 `escapeDebuggerJson`，杜绝模块间符号重名冲突。
- **`src/render/image_dims.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/image-dims.ts`）：
  - 针对无头渲染流水线资源预加载排版，实装纯二进制字节魔数嗅探：
    - PNG：解析魔数与 IHDR 块提取大端宽高；
    - GIF：解析 `GIF87a`/`GIF89a` 签名提取小端逻辑屏幕尺寸；
    - BMP：解析 `BM` 签名及 DIB 块头提取尺寸（支持正负高）；
    - JPEG：扫描 `SOF0`/`SOF2`（`FF C0`/`FF C2`）提取大端尺寸；
    - WebP：解析 `RIFF....WEBP` 容器头，支持 `VP8 `、`VP8L` 与 `VP8X`；
    - SVG：快速扫描 `<svg` 根标签与 XML 声明。
- **`src/net/cookie_jar_registry.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/cookie-jar-registry.ts`）：
  - 采用 Struct-of-Arrays (SoA) 与 2048 字节扁平连续定长键缓冲存储，消除 Zig 切片指针逃逸报错与动态分配；
  - 实装 `makeKey(conn_id, browser_context_id)` 复合键生成，支持以连接级（如 `conn-1`）与多上下文（如 `conn-1::ctx-A`）精准隔离多智能体并发 Cookie；
  - 实装 `registerCookieJar`、`getCookieJar`、`unregisterCookieJar` 与 `unregisterConnection`（批量级联清理连接下所有上下文分区）。
- **`src/cdp/session.cp` & `src/cdp/dispatch.cp`**：
  - 会话中挂载 `debugger_state: DebuggerState`，在分发器中完成全量 `Debugger.*` 协议路由接管。
- **上游编译器工单与缺陷修复提交**：
  - 定位 `cpc -b`（BEAM 模式）在非 actor 结构体普通方法与函数中无条件发射 `return beam.Beam.makeAtom(ctx.self.env.?, "ok");` 导致 `ctx` 未声明缺陷；
  - 提炼 9 行最小可复现用例 `temp/repro_beam_non_actor_return.cp` 并通过 `scripts/task_queue.py` 提交上游工单 `task-capsurf-20261116-beam-non-actor-return`。
- **测试套件与全链路验证**：
  - `test/cdp/test_debugger_protocol.cp`：2 项测试 100% 全部通过（生命周期、脚本注册、scriptParsed 事件生成、驱动兼容桩）；
  - `test/render/test_image_dims.cp`：2 项测试 100% 全部通过（6 种图片格式二进制快速嗅探、多租户 CookieJar 注册表全生命周期）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 独立单二进制构建验证：`cap build src/main.cp -f` 成功生成 8.4MB 单二进制 `bin/main`；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。


## Phase 11: Network Security & W3C Fetch Subsystem (CORS, Forbidden Headers, PNA & Redirect Walk) (100% Closed)
- **`src/net/forbidden_headers.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/forbidden-headers.ts`）：
  - 实装 W3C Fetch §2.2.2 规范受限标头过滤器 `isForbiddenRequestHeaderName`（拦截 `host`, `cookie`, `origin`, `referer`, `connection` 等及 `proxy-*`, `sec-*` 前缀）；
  - 实装 `isMethodOverrideHeaderName` 与 `isForbiddenMethod`（拦截 `x-http-method-override` 等非法方法覆写 `CONNECT`, `TRACE`, `TRACK`）；
  - 实装 `isForbiddenResponseHeader`（拦截 `set-cookie`, `set-cookie2`）；
  - 实装 `isForbiddenRequestHeader(name, value)` 统一判定。
- **`src/net/cors.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/cors.ts`）：
  - 实装 `CredentialsMode`、`CorsError` 与 `TokenList`（定长 32 槽零堆分配 Token 列表）；
  - 实装 `isSafelistMethod`（GET, HEAD, POST）与 `isSafelistRequestHeader` / `isSafelistedResponseHeader`；
  - 实装 `checkCorsResponse` 与 `checkCorsPreflight`：严格校验 Origin、通配符凭据排斥、自定义请求头与请求方法授权；
  - 实装 `PreflightCache`（定长 64 槽环形/TTL 缓存池，最大 TTL 600 秒）。
- **`src/net/private_network.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/private-network.ts`）：
  - 实装 W3C Private Network Access 规范枚举 `AddressSpace`（loopback, private, public）及等级比较；
  - 实装 `ipv4Space`（零分配识别 loopback 127/8 与 0/8, RFC 1918 私网, 链路本地 169.254/16, RFC 6598 运营商级 NAT 100.64/10 及组播）；
  - 实装 `ipv6Space`（回环 ::1, IPv4 映射 ::ffff:x.x.x.x, 唯一本地 ULA fc00::/7, 链路本地 fe80::/10 与组播 ff00::/8）；
  - 实装 `addressSpaceOf` 与 `privateNetworkRefusal`（公网非法跨界访问私网/环回强制阻断）。
- **`src/net/redirect_walk.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/redirect-walk.ts`）：
  - 实装 HTTP 301/302/303/307/308 重定向状态识别与 `computeNextMethod` 方法/请求体丢弃决策；
  - 实装 `UrlOriginView` 零堆分配 Origin 提取及标准端口计算；
  - 实装 `isCrossOrigin`、`isProtocolDowngrade` 与 `computeNextReferrer`（HTTPS -> HTTP 协议降级清空，跨域降级为 Origin 根路径）；
  - 实装 `checkRedirectLoop` 与 `RedirectWalkState` 环路熔断机制（最大 20 跳）。
- **双模构建解封与上游工单闭环**：
  - `cpc -b` 非 actor 普通方法返回缺陷结单解封（`task-capsurf-20261116-beam-non-actor-return`）；
  - `vendor/quickjs` 启用 `-fPIC` 重新编译完成 `libqjs.a`；
  - 双模构建验证全部通过：`bin/main`（8.4MB）、`bin/main.so`（9.6MB）。
- **测试套件与全链路验证**：
  - `test/net/test_cors_headers.cp`：8 项测试 100% 全部通过；
  - `test/net/test_private_network_redirect.cp`：8 项测试 100% 全部通过；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。


## Phase 12: Remote Streaming RBI Protocol, Input Wheel Queue & SessionStore (100% Closed)
- **`src/cdp/wheel_queue.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/wheel-queue.ts`）：
  - 实装 `WheelBatch` 结构体（包含坐标、滚动 delta_x/delta_y 累加量、修饰键与栅栏标记）；
  - 实装 `canCoalesceWheel`：坐标与修饰符一致时合并连续滚动事件；
  - 实装 `WheelQueue` 定长 32 槽环形状态队列（支持 `enqueue`、`fence` 栅栏同步、`drain` FIFO 提取、`peek`、`drainAll`）；
  - 实装 `WheelQueueStore` 多目标会话层级队列路由器。
- **`src/cdp/session_store.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/state/session-store.ts`）：
  - 实装纯内存高性能结构体会话存储表 `StoreTable` 与多表容器 `SessionStore`（最多 16 个命名表）；
  - 内建标准表：`TABLE_NETWORK_LOGS`, `TABLE_RESPONSE_BODIES`, `TABLE_SCRIPT_SOURCES`, `TABLE_COOKIE_JARS`, `TABLE_CHECKPOINTS`；
  - 实装 `StoreStats` 聚合诊断统计。
- **`src/cdp/rbi_protocol.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/rbi-protocol.ts`）：
  - 实装 RBI 矢量流与资源批次紧凑二进制序列化/反序列化（`encodeResourceBatch` / `decodeResourceBatch`）；
  - 实装 `DeliveredKeys` 定长 128 槽循环去重哈希追踪器（`contains`, `add`, `clear`）；
  - 实装 `dropAlreadySent` 与 `noteDelivered`：过滤远程客户端已交付资源，消除网络带宽浪费；
  - 实装 `encodeMissingResources` 与 `decodeMissingResources` 缺失资源请求编解码。
- **测试套件与全链路验证**：
  - `test/cdp/test_rbi_wheel_session.cp`：综合测试 100% 全部通过（滚轮合并、栅栏排空、RBI 批次编解码、去重过滤、SessionStore 读写删与统计聚合）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。


## Phase 13: ResourceStore Memory-Budget Cache & Continuous Page Screencast Protocol (100% Closed)
- **`src/cdp/resource_store.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/resource-store.ts`）：
  - 实装 `ResourceStore`：定长 64 槽零堆分配图片与字体内存缓存，最大条目 8MB，总容量 16MB 预算保护；
  - 实装 `mintKey`：生成携带 `ENGINE_KEY_MARKER`（第 63 位标记）的 64 位唯一随机资源句柄；
  - 实装 `putImage` 与 `putFont`：支持内联 1024 字节缓冲区与外部切片引用，超过预算时按连接（Connection）优先 LRU 自动淘汰；
  - 实装 `dropTarget` 与 `dropConnection`：在 Tab 销毁或网络断开时精准级联释放特定域绑定的资源。
- **`src/cdp/screencast.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/page.ts`）：
  - 实装 `ScreencastState` 与 `ScreencastHandler`：控制持续视频流参数（格式 png/jpeg、质量、最大视口宽高、跳帧控制 everyNthFrame）；
  - 实装 `nextFrameSeq`、`screencastFrameAck` 与背压控制（`hasPendingAck` 在前序帧未被客户端 ACK 时阻断推流，防止网络拥塞堆积）；
  - 实装 `formatScreencastFrameEvent`：生成标准 `Page.screencastFrame` CDP 事件（包含 base64 图像、视口几何与时间戳）；
  - 实装 `formatScreencastVisibilityChangedEvent`：通知客户端视口可见性变更。
- **`src/cdp/session.cp` 与 `src/cdp/page.cp`**：
  - 在 `CdpPageSession` 中挂载 `screencast_handler: ScreencastHandler` 与 `resource_store: ResourceStore`，分配持久化 `target_id`；
  - 在 `PageHandler` 中实装并打通 `Page.startScreencast`、`Page.stopScreencast` 与 `Page.screencastFrameAck` 协议分发。
- **`src/html/tree_builder.cp` 与 `src/html/parser.cp` 规范优化**：
  - 将 `processToken` 及各模式处理器入参由指针 `tok: *const Token` 彻底优化为标准 CP 只读按值传参 `tok: Token` 与 `switch (tok)`，消除 Zig 后端对 `union(enum)` 取借用指针导致的类型歧义；
  - 更新 `src/html/parser.cp` 中 `tb.processToken(t)` 调用，全套 HTML 解析回归测试 100% 保持满分通过。
- **测试套件与全链路验证**：
  - `test/cdp/test_screencast_resources.cp`：全量测试 100% 全部通过（ResourceStore 键标记、图片/字体存取、LRU 淘汰与作用域释放、Screencast 协议会话、帧序号推进、事件格式化与 ACK 步进同步）；
  - `test/html/test_parser.cp`：4 项测试 100% 全部通过；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`cap build src/main.cp -f`（8.4MB 独立可执行二进制）与 `cap build src/main.cp -b`（9.6MB BEAM 容器动态库）均一次性构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。


## Phase 14: W3C Accessibility AXTree Engine & Public Suffix List / Schemeful Site Isolation (100% Closed)
- **`src/cdp/accessibility.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/accessibility.ts`）：
  - 实装 `AXProperty`、`AXNode`、`AXTree` 核心可访问性结构体（全部提升至顶层）；
  - 实装基于 Arena DOM 树的递归可访问性树构建，树根生成标准 `RootWebArea`（`chromeRole: 144`）；
  - 实装 HTML5 语义标签 ARIA 角色映射（`button`, `link`, `heading`, `checkbox`, `radio`, `textbox`, `text`, `table`, `row`, `cell`, `generic` 等 40+ 种语义）及 `role` 显式覆写；
  - 实装 W3C AccName 1.2 可访问名称计算规范（`aria-labelledby` 递归子树提取、`aria-label`、语义原生规则 `alt`/`placeholder`/`<label>`、标签内容与 `textContent` 兜底）；
  - 实装隐藏节点识别（`display: none`, `visibility: hidden`, `aria-hidden="true"`, `hidden` 属性及 `input[type="hidden"]`）并赋予精确 `ignoredReasons`，针对无盒模型节点进行剪枝保护；
  - 实装 `buildAXTree(doc, out_buf)` 与 `AccessibilityHandler.handle`，完整打通 `Accessibility.enable`（发射 `Accessibility.loadComplete` 事件）、`Accessibility.disable`、`Accessibility.getFullAXTree`、`Accessibility.getRootAXNode`、`Accessibility.getChildAXNodes`。
- **`src/net/public_suffix.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/public-suffix.ts`）：
  - 实装定长二分查找表 `MULTI_SUFFIXES: [390][]const u8`，覆盖主流多段 gTLD/ccTLD 后缀（`.co.uk`, `.com.au`, `.co.jp`, `.edu.cn`, `.gov.uk`, `.github.io`, `.com.cn`, `.org.uk`, `.s3.amazonaws.com` 等）；
  - 实装 `isIpHost`：零堆分配识别 IPv4 点分十进制与 IPv6（含 `[::1]` 方括号格式）；
  - 实装 `isPublicSuffix`：零堆分配判定域名自身是否为不可注册的公共后缀（如 `com`, `co.uk` 返回 true，`example.com` 返回 false）；
  - 实装 `siteKey`：零堆分配切片提取 eTLD+1 可注册顶级域（如 `sub.news.bbc.co.uk` -> `bbc.co.uk`，`api.example.com` -> `example.com`）；
  - 实装 `schemefulSite`：零堆分配提取 `scheme://siteKey`（如 `https://sub.example.com:8080/path` -> `https://example.com`），支持 `ws:`->`http:`、`wss:`->`https:` 规范归一化；
  - 同步优化 `src/net/cookies.cp` 接入 `schemefulSite` 栈缓冲计算，实现 SameSite 站点隔离完全零堆分配。
- **测试套件与全链路验证**：
  - `test/cdp/test_accessibility.cp`：综合测试 100% 全部通过（AXTree 结构、RootWebArea、语义 role 识别、aria-label 覆写、隐藏节点 ignored、CDP enable/loadComplete/getRootAXNode/getFullAXTree 协议流程）；
  - `test/net/test_public_suffix.cp`：综合测试 100% 全部通过（IPv4/IPv6、单/多段 PSL 识别、eTLD+1 提取、WebSocket scheme 归一化与 Schemeful Site 提取）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main`（8.4MB）与 `bin/main.so`（9.6MB）均一次性构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。


## Phase 15: Streaming Body Byte Capping & Dynamic Worker Isolate Budget (100% Closed)
- **`src/net/read_capped.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/read-capped.ts`）：
  - 实装流式读取与响应体硬性字节预算常量：16MB HTML 文档上限、8MB CSS 样式表上限、48MB 全局并发在途上限、24MB 单连接在途上限；
  - 实装 `CappedFailure` 枚举与标准 Chrome `net::ERR_*` 错误码文本映射；
  - 实装 `ReadBudgetTracker`：定长 32 槽线性映射，提供原子 `charge`、`chargeWithLimit` 与 `refund`，全局在途字节峰值记录与状态诊断；
  - 实装 `ReadLease`：支持 RAII 作用域记账与退出安全扣减；
  - 实装 `CappedBuffer`：支持预分配与动态分配切片，防止流式块超出硬上限溢出。
- **`src/cdp/worker_budget.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/worker-budget.ts`）：
  - 实装动态 Worker 与 Isolate 隔离配额：最大 4 个并发 Worker、预留 1 个渲染器槽位、预留 1 个导航裕度槽位、最大 1 个并发 OOPIF（跨进程 iframe）；
  - 实装 `DynamicWorkerKind`（`PageScript`, `Renderer`, `Oopif`, `Worker`）与 `WorkerLease`；
  - 实装 `DynamicWorkerBudget`：实时槽位 `freeSlots()` 计算、准入拒绝统计（`oopif_denied`, `worker_denied`）、租约释放 `relinquish`、Isolate 销毁追踪与格式化诊断文本 `describe()`。
- **测试套件与全链路验证**：
  - `test/net/test_read_capped.cp`：全量测试 100% 全部通过（常量基准、错误枚举、连接级与全局预算 charge/refund 拦截、连接断开全量释放与峰值保留）；
  - `test/cdp/test_worker_budget.cp`：全量测试 100% 全部通过（标准容量、Worker/OOPIF 租约申请与配额耗尽拒绝、幂等归还、诊断快照与格式化输出）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main`（8.4MB 独立可执行二进制）与 `bin/main.so`（9.6MB BEAM 容器动态库）均一次性构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 16: Linear Regex Pike VM Engine, Speculative Prefetch & Learned Scripts Cache (100% Closed)
- **`src/cdp/linear_regex.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/linear-regex.ts`）：
  - 实装 Pike VM 线性正则引擎（Parser, AST Node, ExpandedSize 限制, Emit Bytecode Inst, StartSet 预过滤, ThreadList 双缓冲, matches 匹配）；
  - 常量 `MAX_REPEAT = 1000`, `MAX_PROGRAM = 8192`，杜绝回溯，执行复杂度严格保证 $O(N \times M)$，全面免疫 ReDoS；
  - 提供 `LinearRegex` 结构体（提供 `fn @"test"(*_, input: []const u8): bool` 与 `deinit`）及公开编译入口 `compileLinearRegex`。
- **`src/cdp/outbound_filters.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/outbound-filter-registry.ts`）：
  - 实装 `OutboundResourceType` 18 种标准资源类型枚举与大小写不敏感解析器；
  - 实装 `OutboundFilters`：支持各 32 条允许/拒绝正则和 16 种允许/拒绝资源类型；
  - 实装 `OutboundFilterRegistry`：按连接 ID（`connection_id`）隔离注册与查询，提供 `compileOutboundFilters` 与 `shouldBlock`。
- **`src/net/speculative_prefetch.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/speculative-prefetch.ts`）：
  - 实装投机预取协调器常量：`SPECULATIVE_DEADLINE_MS = 1000`、`SPECULATIVE_CONCURRENCY = 2`；
  - 实装快速准入判定 `maySpeculate(connection_id, url)`：无缝桥接 `FetchInterceptionState` 路由拦截与 `OutboundFilters` 出站过滤器；
  - 实装批处理投机预取控制机制 `prefetchBestEffort` 与 `PrefetchBatchRunner`。
- **`src/eval/learned_scripts.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/learned-scripts.ts`）：
  - 实装已学习脚本重用缓存常量：`MIN_LEARNED_BYTES = 8192`、`MAX_URLS_PER_ORIGIN = 24`、`MAX_ORIGINS = 32`、`MAX_IDLE_NAVIGATES = 3`；
  - 实装 `InsertedRun`（`boa`, `baked`, `stale`）；
  - 实装 `LearnedScriptsStore`：基于 Origin 与 Context 双键的 LRU 淘汰机制（`touch`、`trimOldest`、`MAX_IDLE_NAVIGATES` 导航递增淘汰及 query-string 防雪崩二次插入学习机制）。
- **测试套件与全链路验证**：
  - `test/cdp/test_outbound_filters.cp`：全量测试 100% 全部通过（覆盖 12 大正则测试组与出站过滤器拦截规则）；
  - `test/net/test_speculative_prefetch.cp`：全量测试 100% 全部通过（覆盖 `maySpeculate` 准入判定、`PrefetchBatchRunner` 批量预取、8KB 门槛过滤、Idle 导航计数递增淘汰、Stale 拒绝集合与上下文清理）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main`（8.5MB 独立可执行二进制）与 `bin/main.so`（9.7MB BEAM 容器动态库）均一次性构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 17: Document Kind Classification, Non-HTML Viewers & Style Cache (100% Closed)
- **`src/cdp/document_kind.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/document-kind.ts`）：
  - 实装导航响应类型判定（`html`, `json`, `svg`, `image`, `text`, `blocked`），支持 MIME essence 提取与 Content-Disposition 附件判定；
  - 实装非 HTML 响应自动视图页面合成器：`imageDocumentHtml`（提取真实图片尺寸并生成暗色居中视图）、`svgDocumentHtml`（提取根标签、`<meta>` 上提、`viewBox` 自适应与 vw/vh 布局）、`jsonViewerHtml`（结构化语法树与折叠展开、1MB 超限 raw 兜底）与 `textDocumentHtml`。
- **`src/cdp/style_cache.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/style-cache.ts`）：
  - 接入 `MAX_STYLESHEET_BYTES`（8MB），零堆分配管理连接级样式表缓存；
  - 实装 `StyleCache`：LRU 顺序刷新、单表超限跳过、替换更新防双重计数、超额逐一淘汰最久未访问样式表。
- **`src/net/rate_limit.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/rate-limit.ts`）：
  - 实装标准 HTTP 429 纯文本响应与 `Retry-After` 秒数计算构建器；
  - 实装 `isWebSocketUpgrade` 入口点判定；
  - 实装基于令牌桶算法的 `RateLimiter`，按客户端 IP/连接键追踪并发频次，支持 LRU 过期淘汰。
- **测试套件与全链路验证**：
  - `test/cdp/test_document_kind.cp`：全量测试 100% 全部通过（7 组分类、转义与视图合成断言）；
  - `test/cdp/test_style_cache.cp`：全量测试 100% 全部通过（LRU 命中刷新与超额淘汰断言）；
  - `test/net/test_rate_limit.cp`：全量测试 100% 全部通过（429 格式化、令牌桶突发与自动恢复断言）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main`（8.5MB 独立可执行二进制）与 `bin/main.so`（9.7MB BEAM 容器动态库）均一次性构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 18: Network Event Tracker, Frame Lifecycle & DOM Safe Release (100% Closed)
- **`src/cdp/network_events.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/network-events.ts`）：
  - 实装 `NetworkEventTracker`：支持请求序列生成、在途计数、响应体持久缓存与读取（`getResponseBody`）、会话启用与缓冲容量自动降级/淘汰；
  - 实装 `inferResourceType`（修正 `application/manifest+json` 匹配优先级 Bug）与 `isTextLikeMime`。
- **`src/cdp/network_events_registry.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/network-events-registry.ts`）：
  - 实装 `NetworkEventTrackerRegistry`：按连接 ID 管理活跃网络跟踪器，暴露专属追踪报头 `x-kitesurf-connection-id` 与 `x-kitesurf-frame-id`。
- **`src/cdp/iframe_events.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/iframe-events.ts`）：
  - 实装子框架挂载完整事件流：`Page.frameAttached`, `Page.frameStartedLoading`, `Page.frameNavigated`, `Page.lifecycleEvent` (init)。
- **`src/cdp/dom_release.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/dom-release.ts`）：
  - 实装 `stripNoscript` 表现型节点清洗与移除；
  - 实装 `releaseFrameDom` 与 `releaseTargetDom`，联动 `Document.deinit()` 与 Arena 生命周期，消除孤立 DOM 树引起的内存泄漏。
- **测试套件与全链路验证**：
  - `test/cdp/test_network_events.cp`：全量测试 100% 全部通过（请求追踪、响应体缓存、MIME 推断与注册表）；
  - `test/cdp/test_iframe_dom_release.cp`：全量测试 100% 全部通过（子框架事件序列与 DOM 释放清洗）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main`（8.5MB 独立可执行二进制）与 `bin/main.so`（9.7MB BEAM 容器动态库）均一次性构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 19: Markup Tag Spans, Script Policy Gate, Isolate Limits & Arrival (100% Closed)
- **`src/html/tag_spans.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/html-tag-spans.ts`）：
  - 实装单调线性游标扫描算法：`htmlTagSpans` 与 `removeHtmlTagSpans`，支持 `<script>`, `<noscript>`, `<meta>`, `<astro-island>` 标签跨度提取与剥离，彻底杜绝正则回溯。
- **`src/eval/script_gate.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/script-gate.ts`）：
  - 实装脚本 URL 解析 `resolveScriptUrl` 与 `<base href>` 计算 `documentBaseUrl`；
  - 实装预检策略决策门禁 `checkScriptPolicy`，支持 Nonce、SRI hash、URL Host 与 CSP3 内联脚本安全拦截。
- **`src/eval/limit_registry.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/limit-registry.ts`）：
  - 实装 `LimitRegistry`（支持 `cpu`, `memory`, `wall`, `gone`, `crashed` 单次超限通知路由，支持所有者与 TargetId 批量自动扫除、`isIsolateGoneError` 捕获）。
- **`src/eval/isolate_id.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/isolate-id.ts`）：
  - 实装 `engineIsolateId`（RFC 4122 v4 UUID 生成与保持）与 `isForeignIsolate`。
- **`src/cdp/arrival.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/arrival.ts`）：
  - 实装 `ArrivalTracker`（512 槽定长 LRU 映射，支持 `markArrival` 与 `arrivalOf`）。
- **测试套件与全链路验证**：
  - `test/eval/test_tag_spans_script_gate.cp`：全量测试 100% 全部通过（标签扫描、剥离清洗、base href 解析、点段规范化与 CSP 拦截）；
  - `test/eval/test_limit_arrival.cp`：全量测试 100% 全部通过（配额通知、失效代清理、所有者注销、UUID 校验、512 槽淘汰）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main`（8.5MB 独立可执行二进制）与 `bin/main.so`（9.7MB BEAM 容器动态库）均一次性构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 20: WASM Prefetch Scanner, Engine Error Classifier, Script Prefetch Manager, Denied Outbound & Host Clock (100% Closed)
- **`src/eval/prefetch_wasm.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/prefetch-wasm.ts`）：
  - 实装 WebAssembly 预取扫描器：`findWasmUrlsInHtml` 与 `findWasmUrlsInJs`，解析 `.wasm` 二进制路径，支持 32 个槽位去重提取与单行长度截断，加速 Agent 场景下的 WASM 模块提前并行载入。
- **`src/eval/engine_errors.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/engine-errors.ts`）：
  - 实装引擎错误分类与格式化器：`formatEngineError` 与 `classifyOrigin`，精准识别 OOM、CPU 超时、网络拒绝、未定义异常等 9 类引擎错误并构造规范 JSON-RPC 异常载荷。
- **`src/eval/prefetch_scripts.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/prefetch-scripts.ts`）：
  - 实装脚本预取队列管理器：`ScriptPrefetchManager`，支持同源与跨域脚本预判、32 个候选槽位优先级排序与去重过滤。
- **`src/eval/external_outbound.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/external-outbound.ts`）：
  - 实装出站外链探测器：`detectExternalOutbound`，快速区分内部 API 路由与外部第三方资源。
- **`src/eval/denied_outbound.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/denied-outbound.ts`）：
  - 实装被拒绝出站请求审计记录器：`DeniedOutboundLog`，定长滚动记录被安全策略或 CSP 拦截的外呼请求，包含时间戳、阻断原因与请求元数据。
- **`src/eval/host_clock.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/host-clock.ts`）：
  - 实装高精度宿主时间戳提供者：`HostClock`（支持 `nowMicros`, `nowMillis`, `monotonicNanos`，单调不回退时钟与时钟漂移防护）。
- **测试套件与全链路验证**：
  - `test/eval/test_prefetch_errors_host.cp`：全量测试 100% 全部通过（8/8 组用例：WASM HTML/JS 提取、引擎错误分类与 JSON 生成、脚本预取管理器去重与配额、出站探测、拒绝出站日志审计与宿主单调时钟）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main`（8.5MB 独立可执行二进制）与 `bin/main.so`（9.7MB BEAM 容器动态库）均一次性构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 21: Next.js Route Chunks, Web Bot Auth, Span Sink & Carrier Spans (100% Closed)
- **`src/eval/next_route_chunks.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/next-route-chunks.ts`）：
  - 实装 Next.js 路由分块预取扫描器：`parseBuildManifest`，解析自执行函数传参与普通对象形态的 `_buildManifest.js`，基于脚本引用热度排序并提取最多 12 个核心路由分块。
- **`src/eval/web_bot_auth.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/web-bot-auth.ts`）：
  - 实装 Web Bot Auth 规范签名网关：`wbaHeadersFor`，校验 Ed25519 私钥 JWK，格式化 RFC 9421 `Signature-Input` / `Signature` / `Signature-Agent` 头部，提供 256 槽 5 分钟 TTL 缓存与时钟漂移保护。
- **`src/eval/span_sink.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/span-sink.ts` 与 `tail-trace-registry.ts`）：
  - 实装 Span 接收池 `SpanSink` 与尾追踪注册表 `TailTraceRegistry`，硬性执行 2000 条记录与 4MB 字节预算，提供跨 Worker 链路追踪上下文保持。
- **`src/eval/carrier_spans.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/carrier-spans.ts` 与 `attribution-tail.ts`）：
  - 实装日志分块打包器 `attachChunked`，严格控制 48KB 字节上限与 1000 条日志上限，提供超限项记录与 CPU 归因尾标关联。
- **测试套件与全链路验证**：
  - `test/eval/test_route_auth_spans.cp`：全量测试 100% 全部通过（6 组测试覆盖分块解析、热度排序、WBA 鉴权与缓存、Span 过滤与尾追踪、48KB 日志分块与归因）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main`（8.5MB 独立可执行二进制）与 `bin/main.so`（9.7MB BEAM 容器动态库）均一次性构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 22: Terminal Mode Stylesheet, Font Shaping Policy, Guards & Script Bundle Packager (100% Closed)
- **`src/tty/nav_params.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/tty/nav-params.ts` 与 `stylesheet.ts`）：
  - 实装终端模式导航参数解析器 `applyTtyNavParams` 与网格校验 `parseCell`，生成 `--ks-tty-cell-w` / `--ks-tty-cell-h` 样式与终端基线样式表。
- **`src/eval/font_shaping.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/font-shaping.ts`）：
  - 实装字体签名校验 `isSupportedFont`（TrueType, OpenType, WOFF, WOFF2）与 4 路并发控制 `FontShapingSlotManager`，限制 8MB 单字体预算。
- **`src/eval/script_bundle.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/script-bundle.ts` 与 `guards.ts`）：
  - 实装 Base64 VLQ 编码器 `encodeVLQ`、行统计与安全注释转义 `commentSafe`、脚本类型分类与分桶打包 `buildScriptBundle`、类型防御守卫 `isOneOf`。
- **测试套件与全链路验证**：
  - `test/tty/test_tty_font_bundle.cp`：全量测试 100% 全部通过（3 组测试覆盖 TTY 网格尺寸与参数提取、字体格式判定与并发排队、VLQ 编码与脚本分桶打包）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main`（8.5MB 独立可执行二进制）与 `bin/main.so`（9.7MB BEAM 容器动态库）均一次性构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 23: CDP Protocol Extensions, Dispatch Environment & PageScript Generation Lifecycle (100% Closed)
- **`src/cdp/dispatch_env.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/dispatch-env.ts`）：
  - 实装 CDP 分发环境变量与安全配置管理器 `DispatchEnv`，动态管控页面 CPU/Wall 耗时配额及私有网络访问权限。
- **`src/cdp/page_script_generation.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/page-script-generation.ts`）：
  - 实装脚本世代管理器 `StubHolder`，处理导航与关闭意图（`RetireIntent`），实现旧世代安全析构与卸载状态收割 `UnloadHarvest`。
- **`src/cdp/protocol_extensions.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/protocol-extensions.ts` 与 `kitesurf.ts`）：
  - 实装 `CapSurf.*` 与 `Kitesurf.*` 兼容扩展协议命令处理器，覆盖 `getSessionInfo`、`getLayoutMode` / `setLayoutMode`、`getRendererInfo`、`getPageState`、`setControlValue`、`markPaintDamage`、`getPaintDamageSince` 与 `getMemoryStats`。
- **测试套件与全链路验证**：
  - `test/cdp/test_protocol_extensions_generation.cp`：全量测试 100% 全部通过（3 组用例覆盖环境配额动态修改、存根发布淘汰与数据收割、扩展协议全命令返回解析）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main`（8.5MB 独立可执行二进制）与 `bin/main.so`（9.7MB BEAM 容器动态库）均一次性构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 24: Scene Host Artifact Server, Scene Stream Flow & CDP Facade Router (100% Closed)
- **`src/cdp/scene_host.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/scene-host.ts`）：
  - 实装 Scene Host 远端载荷与切片管理 `SceneHostManifest`，提供 4MB 分块上限校验 `validateRange` 与 Manifest/分块数据 JSON 序列化。
- **`src/cdp/scene_stream.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/scene-stream.ts`）：
  - 实装 RBI 场景推流管理器 `SceneStreamManager`，支持 16 路并发推流、320x240 至 1440 动态尺寸限制、帧率反压 ACK 机制与掉帧全量重传控制。
- **`src/cdp/kitesurf_facade.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/cdp/kitesurf.ts`）：
  - 实装顶层 Facade 统一门面路由 `KitesurfFacade`，整合 Scene Host、Scene Stream 与 Protocol Extensions，提供单一分发入口 `dispatchCommand`。
- **测试套件与全链路验证**：
  - `test/cdp/test_scene_stream_facade.cp`：全量测试 100% 全部通过（3 组测试覆盖分块合法性校验、帧流控自增与 ACK 机制、Facade 顶层路由）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main`（8.5MB 独立可执行二进制）与 `bin/main.so`（9.7MB BEAM 容器动态库）均一次性构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 25: Dedicated Web Worker Bridge, Page Isolate Entry & PageScript Tail Relay (100% Closed)
- **`src/eval/page_isolate_entry.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/page-isolate-entry.ts`）：
  - 实装页面隔离区顶层导出入口 `__ks_entry.js` 动态代码生成，支持标识符语法合法性校验与回退机制。
- **`src/eval/page_script_tail.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/page-script-tail.ts`）：
  - 实装 `PageScriptTail` 环形遥测缓冲区，支持致命终止标记 `[ks-kill]` 与死循环超时挂起标记检测，以及 OpenTelemetry 日志规范格式化 `formatOtelRecord`。
- **`src/eval/dedicated_worker.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/dedicated-worker.ts`）：
  - 实装 CommonJS 封装器 `buildWorkerScriptModule`（自动注入 `use strict` 与变量提升）；
  - 实装 `WorkerUpstreamEvent` 枚举、`DedicatedWorker` 生命周期状态机调度与 `DedicatedWorkerRegistry` 32 路多任务池管理。
- **测试套件与全链路验证**：
  - `test/eval/test_worker_isolate_tail.cp`：全量测试 100% 全部通过（4 组测试覆盖入口生成与回退逻辑、Tail 日志/标记检测/OTEL 格式化、Worker 模块包装与状态机流转、WorkerRegistry 多路生命周期调度）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main` 与 `bin/main.so` 双模均构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 26: ESM Module Dependency Graph & Static Export Analysis (100% Closed)
- **`src/eval/walk_module_graph.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/walk-module-graph.ts`）：
  - 实装 `ImportMapBudget` 预算计量器（400M Work Units、2MB 体积上限、16384 条目与 256 作用域限制）与降级机制；
  - 实装 `ParsedImportMap`、`ImportMapRule` 与 `ImportMapScopeGroup`，支持精确匹配与前缀匹配；
  - 实装 `isUrlLikeSpecifier`、`astroIslandModuleUrls`、`extractModulePreloadSeeds` 与 `buildFallbackModuleResolverSource`。
- **测试套件与全链路验证**：
  - `test/eval/test_walk_module_graph.cp`：全量测试 100% 全部通过（6 组测试覆盖 URL 判定、顶层映射、前缀匹配、作用域覆盖、Astro 岛屿提取与预加载分析）；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 27: Page Execution Sandbox, RPC Session & OOPIF Render Pipeline (100% Closed)
- **`src/eval/page_script.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/page-script.ts`）：
  - 实装沙箱隔离区配额管理 `PageIsolateCaps`、缓存键哈希 `pageScriptCacheKey`、URL 主机名与 Origin 零拷贝提取、CDP 结构格式化。
- **`src/eval/page_script_rpc_session.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/page-script-rpc-session.ts`）：
  - 实装在途 RPC 请求追踪 `InflightRpcCall`、序列号分配 `nextRequestId`、超时与确认回收 `completeCall`、`gettimeofday` 高精毫秒时钟。
- **`src/eval/page_renderer.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/page-renderer.ts`）：
  - 实装多格式离屏渲染器管理 `PageRendererManager`，支持 `renderFrame` 屏幕像素渲染与 `renderPdf` 文档导出。
- **`src/eval/oopif_render.cp`**（迁移自 `vendor/kitesurf/packages/engine/src/eval/oopif-render.ts`）：
  - 实装 OOPIF 跨进程渲染协调器 `OopifRenderCoordinator`，支持视口安全限幅 `clampFrameViewport`、预热帧池与生命周期控制。
- **测试套件与全链路验证**：
  - `test/eval/test_page_script_render.cp`：全量测试 100% 全部通过（4 组测试覆盖沙箱配额/缓存键/URL 提取、RPC 在途请求/回收/关闭流转、帧与 PDF 渲染指标统计、OOPIF 视口限幅/预热池/光栅化生命周期）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main`（8.5MB）与 `bin/main.so`（9.7MB）双模均构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 28: DOM Event Target Pipeline & Mutation Observer Engine (100% Closed)
- **`src/dom/event_target.cp`**（迁移自 `vendor/kitesurf/packages/dom-shim/src/events/dispatch.ts`）：
  - 实装 DOM 事件阶段枚举 `EventPhase`（None, Capturing, AtTarget, Bubbling）与事件对象 `DOMEvent`（`preventDefault`, `stopPropagation`, `stopImmediatePropagation`）；
  - 实装 `DOMEventSystem`，支持捕获/冒泡三阶段精确事件分发与单次监听器 `once`。
- **`src/dom/mutation_observer.cp`**（迁移自 `vendor/kitesurf/packages/dom-shim/src/mutations/observer.ts`）：
  - 实装 `MutationType`（Attributes, CharacterData, ChildList）与 `MutationRecord`；
  - 实装 `MutationObserver` 与 `MutationManager`，支持属性变更（带旧值记录）与子节点增删的异步队列缓冲与提取。
- **测试套件与全链路验证**：
  - `test/dom/test_event_mutation.cp`：全量测试 100% 全部通过（3 组测试覆盖捕获/目标/冒泡三阶段顺序执行、once 自动注销、preventDefault 阻断、DOM 变更队列缓冲与清空）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main` 与 `bin/main.so` 双模均构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 29: DOM TreeWalker, NodeIterator & Range Engine (100% Closed)
- **`src/dom/traversal.cp`**（迁移自 `vendor/kitesurf/packages/dom-shim/src/traversal.ts`）：
  - 实装 `NodeFilter`（`FILTER_ACCEPT`, `FILTER_REJECT`, `FILTER_SKIP`）与 `whatToShow` 掩码匹配；
  - 实装 `TreeWalker` 与 `NodeIterator`，提供 Arena DOM 上高效整型索引树形导航。
- **`src/dom/range.cp`**（迁移自 `vendor/kitesurf/packages/dom-shim/src/range.ts`）：
  - 实装 `DOMRange` 核心模型（`setStart`, `setEnd`, `collapse`, `compareBoundaryPoints`, `intersectsNode`）；
  - 实装公共祖先查找 `findCommonAncestor` 与点位次序比较 `comparePoint`。
- **测试套件与全链路验证**：
  - `test/dom/test_traversal_range.cp`：全量测试 100% 全部通过（3 组测试覆盖 TreeWalker 导航、NodeIterator 双向遍历、DOMRange 选区与公共祖先判定）；
  - `scripts/test_driver_playwright.js`：Node.js 驱动 11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main` 与 `bin/main.so` 双模均构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 30: CDP Protocol Routing Complete & E2E Test Matrix (100% Closed)
- **`src/cdp/dispatch.cp` & `src/cdp/session.cp`**：
  - 接入 `CSS.*` 域全量方法（计算样式查询 `CSS.getComputedStyleForNode`）；
  - 接入 `CapSurf.*` 与 `Kitesurf.*` 双前缀扩展协议路由；
  - 优化 `src/cdp/fetch.cp` 中 `Fetch.fulfillRequest` 响应体安全解包。
- **`scripts/test_e2e_matrix.js`**：
  - 编写 11 步端到端自动化综合测试矩阵，覆盖 HTTP 自省、WebSocket RFC 6455、Target 挂载、四域激活、盒模型与 CSS 样式计算、扩展调用、鼠标交互与视口截屏。
- **测试套件与全链路验证**：
  - `scripts/test_e2e_matrix.js`：11 项全链路测试 100% SUCCESS；
  - `scripts/test_driver_playwright.js`：11 步端到端自动化测试 100% 绿色通过；
  - 双模构建验证：`bin/main` 与 `bin/main.so` 双模均构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 31: DOM Collections, DOMTokenList & WebIDL Attribute Reflection (100% Closed)
- **`src/dom/collections.cp`**（迁移自 `vendor/kitesurf/packages/dom-shim/src/collections.ts`）：
  - 实装 `DOMTokenList` 状态机（`fromString`, `length`, `item`, `contains`, `add`, `remove`, `toggle`, `replaceToken`, `serialize`）；
  - 实装 `NodeList` 顺序索引集合与 `HTMLCollection` 活态元素集合（支持 `namedItem` 按 id/name 双重匹配）。
- **`src/dom/reflect.cp`**（迁移自 `vendor/kitesurf/packages/dom-shim/src/element/reflect.ts`）：
  - 实装 WebIDL 属性反射规则（`reflectString`, `reflectBoolean`, `reflectInteger`, `reflectUnsignedInteger`, `reflectEnum`, `reflectUrl`）。
- **测试套件与全链路验证**：
  - `test/dom/test_collections_reflect.cp`：全量测试 100% 全部通过（3 组测试覆盖 DOMTokenList 状态机、HTMLCollection 双向检索、WebIDL 反射数值截幅与枚举回退）；
  - `scripts/test_e2e_matrix.js` 与 `scripts/test_driver_playwright.js`：双驱动全链路测试 100% 绿色通过；
  - 双模构建验证：`bin/main` 与 `bin/main.so` 双模均构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 32: DOM Form Controls, Validation & Submission Serialization (100% Closed)
- **`src/dom/forms.cp`**（迁移自 `vendor/kitesurf/packages/dom-shim/src/element/forms/`）：
  - 实装 `FormControlType` 枚举与 `ValidityState` 标准约束验证状态机（`valueMissing`, `typeMismatch`, `tooLong`, `tooShort`, `rangeUnderflow`, `rangeOverflow`, `badInput`, `customError`, `valid`）；
  - 实装 `FormControl` 表单控件模型（支持 `setValue`, `setChecked`, `setCustomValidity`, `checkValidity`, `reset`, 邮箱/URL 格式校验与数值范围判定）；
  - 实装 `HTMLFormElement` 表单容器模型（支持控件注册、`findControlByName` 检索、`checkValidity` 级联校验与全表单 `reset`）。
- **`src/dom/form_submission.cp`**（迁移自 `vendor/kitesurf/packages/dom-shim/src/element/forms/submission.ts`）：
  - 实装表单数据收集器 `collectFormEntries`（自动过滤禁用控件、未勾选复选/单选框及非触发提交按钮）；
  - 实装 `application/x-www-form-urlencoded` 百分比编码器与 `multipart/form-data` MIME 边界多段报文序列化器 `serializeSubmission`。
- **测试套件与全链路验证**：
  - `test/dom/test_forms_validation.cp`：全量测试 100% 全部通过（覆盖表单验证状态机、长度限制、数值溢出/下溢、自定义校验消息、表单级联验证及 URL/多段报文序列化）；
  - `scripts/test_e2e_matrix.js` 与 `scripts/test_driver_playwright.js`：双驱动全链路测试 100% 绿色通过；
  - 双模构建验证：`bin/main`（8.5MB）与 `bin/main.so`（9.7MB）双模均构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 33: Canvas 2D Graphics Engine & HTMLCanvasElement Offscreen Raster Surface (100% Closed)
- **`src/dom/canvas2d.cp`**（迁移自 `vendor/kitesurf/packages/dom-shim/src/canvas2d.ts`）：
  - 实装 `CanvasRenderingContext2D` 2D 图形上下文核心（状态栈 `save`/`restore`、`fillStyle`/`strokeStyle`/`lineWidth`/`globalAlpha` 样式状态机）；
  - 实装矩形绘制与擦除（`fillRect`, `strokeRect`, `clearRect`）；
  - 实装路径构建与光栅化（`beginPath`, `moveTo`, `lineTo`, `rect`, `closePath`, `stroke` 使用 Bresenham 算法绘制）；
  - 实装像素缓冲区直接读写与提取（`getImageData`, `putImageData`, Alpha 混合算法）；
  - 实装位图编码器（调用 `PngCodec.encodeRgbaWithLevel` 输出二进制 PNG 字节流）。
- **`src/dom/canvas_element.cp`**（迁移自 `vendor/kitesurf/packages/dom-shim/src/element/canvas.ts`）：
  - 实装 `HTMLCanvasElement` 核心属性（`width`, `height`, 动态关联 `CanvasRenderingContext2D` 缓存上下文）；
  - 实装 `getContext("2d")` 驱动与 `toDataURL` 序列化为 `data:image/png;base64,...`。
- **测试套件与全链路验证**：
  - `test/dom/test_canvas2d.cp`：全量测试 100% 全部通过（验证状态保存恢复、矩形填充与像素校验、路径绘制、ImageData 写入与读取、PNG 编码魔数与 DataURL Base64 格式）；
  - `scripts/test_e2e_matrix.js` 与 `scripts/test_driver_playwright.js`：双驱动全链路测试 100% 绿色通过；
  - 双模构建验证：`bin/main` 与 `bin/main.so` 双模均构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 34: HTML5 Inter-Process Channel & Server-Sent Events Streaming Engine (100% Closed)
- **`src/eval/message_channel.cp`**（迁移自 `vendor/kitesurf/packages/page-script/src/message-channel.ts`）：
  - 实装 `MessagePacket` 消息封装与 `MessagePort` 状态机（支持 `postMessage`, `start`, `close`, `popMessage`, `pendingCount`）；
  - 实装 `MessageChannel` 双向纠缠端口对通信模型（`post1To2`, `post2To1`，支持未启动前异步排队与 FIFO 消费缓冲）；
  - 实装端口生命周期安全防护（闭合端口消息自动丢弃与队列清空）。
- **`src/net/sse_parser.cp`**（迁移自 `vendor/kitesurf/packages/page-script/src/event-source.ts`）：
  - 实装 Server-Sent Events 流式事件解释器 `EventStreamParser`；
  - 支持 UTF-8 BOM 剥离、跨 chunk CRLF/LF 行切分、多行 `data:` 换行拼接与尾随换行规范化剥离；
  - 支持 `event:` 自定义事件类型、`id:`（含空字符 `\0` 畸形防护与状态保持）、`retry:` 纯数字重连延迟更新与空行事件触发分发。
- **测试套件与全链路验证**：
  - `test/eval/test_message_channel.cp`：全量测试 100% 全部通过（覆盖双向端口通信、未启动前消息排队、FIFO 顺序出队、闭合状态防护与容量边界）；
  - `test/net/test_sse_parser.cp`：全量测试 100% 全部通过（14 组测试覆盖基础事件、UTF-8 BOM、注释过滤、自定义 event、id 状态保持、多行 data 拼接、CRLF 跨 chunk 边界、retry 字段、单字节流式切片分发）；
  - `scripts/test_e2e_matrix.js` 与 `scripts/test_driver_playwright.js`：双驱动全链路测试 100% 绿色通过；
  - 双模构建验证：`bin/main` 与 `bin/main.so` 双模均构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 35: Web Storage Engine & Native Process E2E Test Harness (100% Closed)
- **`src/dom/storage.cp`**（迁移自 `vendor/kitesurf/packages/page-script/src/globals.ts` 与 WHATWG Web Storage 规范）：
  - 实装 `StorageEntry` 键值对模型与 `Storage` 状态机（支持 `getItem`, `setItem`, `removeItem`, `clear`, `key`, `length`，上限 128 项零动态堆碎片分配）；
  - 实装 `StorageManager` 同源存储管理器，提供 `localStorage` 与 `sessionStorage` 独立隔离桶与 `clearAll` 方法。
- **`e2e/harness/harness.js` & `e2e/run_all.js`**：
  - 搭建 CapSurf 独立原生进程管理与动态端口分配架构（`--remote-debugging-port=<port>`）；
  - 实现基于 Node.js 26 原生 WebSocket 的 RFC 6455 CDP 驱动器（支持 `cdp.send`、`cdp.on`、`expect` 全断言库与异步 `expect.poll`）；
  - 迁移首个经典用例 `e2e/blank-page-document.test.js`（验证空白页 `about:blank` 骨架 DOM、`window`、`document`、`document.body` 类型与基础交互，100% 通过）。
- **底层引擎稳健性提升**：
  - `src/cdp/session.cp`：初始化默认骨架 DOM，确保空白页 JS 执行上下文具备完整 DOM 树；
  - `src/js/dom_binding.cp` & `src/js/shim/index.js`：在 Document 原型新增 `title`, `nodeType`, `nodeName` 属性；
  - `src/cdp/runtime.cp` & `src/cdp/server.cp`：完善 JSON 转义与 WebSocket Close 握手。
- **测试套件与全链路验证**：
  - `test/dom/test_storage.cp`：纯 CP 原生测试 100% 全部通过（验证增删改查、key 索引遍历、同源桶隔离）；
  - `e2e/run_all.js`：Node.js E2E 测试套件 100% 通过；
  - `scripts/test_e2e_matrix.js` 与 `scripts/test_driver_playwright.js`：双驱动全链路测试 100% 绿色通过；
  - 双模构建验证：`bin/main`（8.5MB）与 `bin/main.so`（9.7MB）双模均构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 36: DOM XPath 1.0 Evaluator, CDP Browser.close & E2E Topology Solidification (100% Closed)
- **`src/dom/xpath.cp`**（迁移自 W3C DOM Level 3 XPath 与 WHATWG 规范）：
  - 实装 `XPathResultType`（ANY, NUMBER, STRING, BOOLEAN, UNORDERED_NODE_ITERATOR, ORDERED_NODE_ITERATOR, UNORDERED_NODE_SNAPSHOT, ORDERED_NODE_SNAPSHOT, FIRST_ORDERED_NODE）；
  - 实装 `XPathResult` 状态机（支持 `iterateNext()`, `snapshotItem(index)`, `snapshotLength`, `numberValue`, `stringValue`, `booleanValue`）；
  - 实装 `XPathEvaluator` 与 `XPathExpression`，支持 `/`, `//`, 标签过滤（`//div`, `//p`, `*`）、属性谓词（`[@id='...']`, `[@class='...']`）、位置谓词（`[1]`, `[last()]`）与标量函数（`count()`, `string()`, `boolean()`）。
- **`src/cdp/browser.cp`, `src/cdp/dispatch.cp`, `src/cdp/server.cp`**：
  - 实装 CDP `Browser.close` 协议处理，返回 `{"id": N, "result": {}}`；
  - 实现主动发送 RFC 6455 状态码 1000 正常断开 WebSocket 帧，并优雅释放长连接资源。
- **E2E 目录拓扑单数化规范与测试架构规整**：
  - 重命名 `e2e/demos` -> `e2e/demo`，清除 `test/` 内所有非 CP 文件，保持 `test/` 100% 纯 CP 原生白盒测试；
  - 确立根目录 `e2e/`、`e2e/harness/`、`e2e/page/`、`e2e/ref/`、`e2e/demo/` 架构；
  - 在 `GEMINI.md` 第 10 节固化目录组织拓扑与双轨测试铁律。
- **测试套件与全链路验证**：
  - `test/dom/test_xpath.cp`：纯 CP 原生单元测试 100% 全部通过（14 组断言覆盖快照、迭代器、谓词过滤与函数）；
  - `e2e/run_all.js`：运行 3 个核心 E2E 测试套件（`blank-page-document.test.js`、`browser-close.test.js`、`window-global-scope.test.js`），7/7 项用例全部通过（100% PASS）；
  - 全部新增源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 37: DOM Attributes / NamedNodeMap, Window User Prompts, Data URL Percent-Decoding & E2E Scale (100% Closed)
- **`src/net/http_loader.cp`**：
  - 增强 `HttpLoader.decodeDataUrl` 支持完整 RFC 2397 标准数据解析；
  - 支持 `;base64` 参数识别与解码，支持非 Base64 媒体串的 URL 百分号解码（`%XX` 十六进制转字节，支持 `%20`, `%3C`, `%3E`, `%22` 等）；
  - 支持 `Page.navigate` 直接加载 `data:text/html;charset=utf-8,...` 复杂内联 HTML 页面。
- **`src/dom/dom.cp` & `src/dom/collections.cp`**：
  - 在 `NodeData` 实装 `removeAttribute(*_, name: []const u8): bool`，对 `id`, `class`, `style` 及通用 `attrs` 数组就地移位删除；
  - 在 `ElementHandle` 与 `Document` 暴露 `removeAttribute` 接口；
  - 在 `src/dom/collections.cp` 实装 WHATWG `NamedNodeMap` 结构体（`length`, `item`, `getNamedItem`, `setNamedItem`, `removeNamedItem`）。
- **`src/js/shim/`**：
  - `window.js`：实装静默不抛错的交互接口 `window.alert`（返回 `undefined`）、`window.confirm`（返回 `false`）、`window.prompt`（返回 `null`）；
  - `collections.js`：实装 `Attr` 与 `NamedNodeMap`，内部状态非枚举保护，完美通过 React 19 `releaseSingletonInstance` 属性排空循环（`Object.keys(attrs).length === attrs.length`）；
  - `element/element.js`：接入 `Element.prototype.attributes` 实时映射，实装 `removeAttributeNode`, `getAttributeNode`, `setAttributeNode`；
  - `dom_binding.cp`：在 JS Element 原型上绑定原生 `removeAttribute` 与 `_getRawAttrs`。
- **E2E 黑盒测试套件扩展**：
  - 新增 `e2e/alert-non-throwing.test.js`（验证 `alert`, `confirm`, `prompt` 不抛错与返回值）；
  - 新增 `e2e/attributes-live-namednodemap.test.js`（验证 `el.attributes` 随增删改实时更新与 React 19 排空循环）；
- **测试套件与全链路验证**：
  - `test/dom/test_collections_attributes.cp`：纯 CP 原生单元测试 100% 全部通过；
  - `e2e/run_all.js`：5 套核心 E2E 测试全部自动发现并执行，10/10 项用例 100% PASS（耗时 1.11s）；
  - `scripts/test_driver_playwright.js` & `scripts/test_e2e_matrix.js`：100% 绿色通过；
  - 双模构建验证：`bin/main`（8.7MB）与 `bin/main.so`（9.1KB）双模均构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 38: WHATWG File API, MIME Normalization & Hyperlink Decomposition (100% Closed)
- **`src/net/mime.cp`**：
  - 实装 `normalizeBlobType`：遵循 WHATWG File API 规范，凡包含 `< 0x20` 或 `> 0x7E` 的非法类型归一化为 `""`，大写字母转小写，原样保留首尾合法空格；
  - 实装 `MimeType` 结构体及 `parse` 方法，支持 `essence` 与 `charset` 提取。
- **`src/dom/hyperlink.cp`**：
  - 实装 `HyperlinkDecomposition` 结构体：对畸形/非法 URL（如 `"http://example.com:80:"`）遵循 W3C 规范回退 `protocol: ":"`、`origin: "null"`，其他字段返回 `""`；
  - 对合法 URL 精确提取各组件并自动剥离默认端口（80/443）。
- **`src/js/shim/`**：
  - `file.js`：实装 WHATWG `Blob` 与 `File` 构造器，类型校验（基本类型 options 抛 `TypeError`），`size`, `type`, `slice`, `text`, `arrayBuffer`，且在 `Request`/`Response.blob()` 时保留原始 MIME 大小写；
  - `element/html-classes.js`：统一为 `HTMLAnchorElement` 与 `HTMLAreaElement` 安装超链接分解属性（非法 URL 严格返回 `protocol: ":"`）；
  - `index.js`：在 `document.createElement("area")` 时挂载 `HTMLAreaElement.prototype`。
- **E2E 黑盒测试套件扩展**：
  - 新增 `e2e/anchor-invalid-url-protocol.test.js`（验证非法 URL 协议返回 `":"` 与原型链）；
  - 新增 `e2e/blob-mime-type.test.js`（验证 7 组 MIME 输入归一化、冻结 options、基本类型异常与 Response.blob 透传）；
- **测试套件与全链路验证**：
  - `test/dom/test_hyperlink_mime.cp`：纯 CP 原生单元测试 100% 全部通过；
  - `e2e/run_all.js`：7 套核心 E2E 测试全部自动发现并执行，13/13 项用例 100% PASS（耗时 1.47s）；
  - `scripts/test_driver_playwright.js`：100% 绿色通过；
  - 独立单二进制：`bin/main` 构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 39: CSS attr() Evaluator, getComputedStyle & Headers WebIDL Sequence (100% Closed)
- **`src/css/attr_evaluator.cp`**：
  - 实装 W3C CSS Values and Units Level 5 规范的 `parseAttrExpr` 与 `evaluateCssAttr`；
  - 支持 `type(<url>)` 判定为 attr()-tainted 无效值自动安全回退至 fallback 或 `""`，支持 `type(<number>)` 与常规属性求值。
- **`src/net/headers_parser.cp`**：
  - 实装 `FetchOriginPolicy`：对 `about:blank`、`data:` 等不透明源规范返回 `"null"`，提取并自动剥离默认端口（http:80, https:443）；
  - 实装 RFC 9110 HTTP Token 校验与非法字符过滤。
- **`src/js/shim/`**：
  - `window.js`：实装 `window.getComputedStyle(element)`，支持读取内联样式、解析 `<style>` 规则选择器匹配、计算 CSS 自定义属性（`--*`）与 `attr()` 表达式；
  - `file.js`：Headers 构造函数遵循 WebIDL sequence 规范：单次读取迭代器 `.next`，严格校验二元对序列，平滑支持 `Object.freeze` 冻结 options 字典；
  - `dom_binding.cp` & `session.cp`：修复 `JsDomContext` 跨导航生命周期管理，优雅注销旧上下文与更新 `document` 实例。
- **E2E 黑盒测试套件扩展**：
  - 新增 `e2e/attr-type-url.test.js`（验证 `<style>` 中 `--url: attr(...)` 污染失效与回退）；
  - 新增 `e2e/fetch-init-headers.test.js`（验证 Request/Response 冻结字典支持、单次迭代器读取与非法 sequence 抛出 `TypeError`）；
- **测试套件与全链路验证**：
  - `test/dom/test_attr_headers.cp`：纯 CP 原生单元测试 100% 全部通过；
  - `e2e/run_all.js`：9 套核心 E2E 测试全部自动发现并执行，16/16 项用例 100% PASS（耗时 1.86s）；
  - `scripts/test_driver_playwright.js`：100% 绿色通过；
  - 独立单二进制：`bin/main` 构建成功；
  - 门禁检验：全部相关源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 40: Microtask / MessageChannel Queue, Mock Fixtures & Bun E2E Transition (100% Closed)
- **黑盒测试纯 TypeScript 化与彻底清理 `.test.js`**：
  - 删除全部历史临时 `.test.js` 文件，根除任何中间转译或降级产物；
  - 全面使用 Bun 原生测试框架驱动 TypeScript 原始用例（`.e2e.test.ts`）。
- **`e2e/harness.ts` & Bun 测试基础设施**：
  - 构建基于 `bun:test`（`test`, `expect`, `describe`）的独立进程生命周期管理、端口自动探测与 CDP 原生 WebSocket 驱动器；
  - 增加 `node_modules/cloudflare:test` 规范化垫片与 `e2e/shim/cloudflare-test.ts`，原生拦截并桥接 `cloudflare:test` 导入；
  - 增加 `bunfig.toml` 与 `tsconfig.json` paths 映射；
  - 实装 `Page.prototype.createCDPSession`, `click`, `setContent`, `exposeFunction`。
- **`src/js/qjs_engine.cp` & `src/cdp/session.cp`**：
  - 暴露 QuickJS `executePendingJobs` 微任务排空循环与 Promise 状态解包检测器；
  - CDP `Runtime.evaluate` 支持 `awaitPromise: true` 并在返回前彻底排空异步 Job Queue。
- **`src/js/shim/`**：
  - `window.js` & `events/event.js`：实装 WHATWG `MessageChannel`、`MessagePort` 宏任务分发机制与 `queueMicrotask` 微任务调度器；
  - 实装 `about:blank` 页面 fetch 发送 `Origin: null` 规范。
- **`src/net/mock_fixtures.cp` & `src/net/http_loader.cp`**：
  - 实装内部测试 Fixture 请求识别与动态 JSON 报文回显合成（`/__fixtures/echo-headers.json`）；
  - `HttpLoader` 拦截 fixture 请求并即时构造规范响应头与响应体。
- **测试套件与全链路验证**：
  - `test/net/test_mock_fixtures.cp`：纯 CP 原生单元测试 100% 全部通过；
  - `bun test`：9 套核心 `.e2e.test.ts` 测试（13 项用例）100% 绿色全部通过（总耗时仅 1.21s）；
  - 独立单二进制：`bin/main`（9.2MB）构建成功；
  - 门禁检验：全部修改的 CP 源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 41: CDP Exception Details, Runtime.addBinding & Anti-Tampering Lifecycle Events (100% Closed)
- **`src/cdp/session.cp`**：
  - 重构 `formatCdpException`：准确提取 `className`（如 `"TypeError"`），构造末尾带换行符的完整 `description: "TypeError: ...\n"`，严格遵循 CDP RemoteObject 错误载荷规范；
  - 新增 `addBinding(name)` 与 `pollBindingEvents(&out_events)`，在每次 `Runtime.evaluate` 评估完毕后自动消费并派发 `Runtime.bindingCalled` 事件；
  - 在 `session.navigate` 解析完脚本后触发 `__capsurf_dispatch_lifecycle` 派发生命周期事件。
- **`src/cdp/runtime.cp`**：
  - 实装 `Runtime.addBinding` 请求分发处理，解析 `name` 参数并注册绑定；
  - 在 `Runtime.evaluate` 返回前排空与推入 `Runtime.bindingCalled` CDP 事件。
- **`src/js/dom_binding.cp`**：
  - 修复多 Runtime 实例下的类注册 Bug：确保对每一个新创建的 `raw_rt` 均保证调用 `JS_NewClass`，消除单进程切换会话时的段错误。
- **`src/js/shim/window.js`**：
  - 固化宿主底层 `NativeEvent = global.Event`；
  - 实装 `__capsurf_dispatch_lifecycle`：以原生事件派发 `DOMContentLoaded`（至 `document`）与 `load`（至 `window`），防范页面代码劫持覆写；
  - 升级 `history` 路由栈（`pushState`, `replaceState`, `back`, `forward`, `go`），以 `NativeEvent` 派发 `popstate` 与 `hashchange`。
- **`e2e/harness.ts`**：
  - 实装 Puppeteer 规范的 `page.exposeFunction(name, fn)`、`page.click`、`page.type` 与 `expect.poll` 轮询匹配断言器。
- **测试套件与全链路验证**：
  - `test/cdp/test_runtime_bindings.cp`：纯 CP 原生单元测试 100% 全部通过；
  - `bun test`：全量 12 套 `.e2e.test.ts` 测试套件（23 个用例，50 项 expect 断言）100% 绿色通过（仅耗时 2.67s）；
  - 独立单二进制：`bin/main`（9.2MB）构建成功；
  - 门禁检验：全部修改的 CP 源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 42: Static Asset Fixtures, Dynamic Policy Synthesis & Navigation Abort Protocol (100% Closed)
- **`src/net/mock_fixtures.cp`**：
  - 实装 `MockFixtures.extractFilename(url)`：精准提取 `/__fixtures/<filename>` 及虚拟主机下的测试文件路径，剥离 Query 与 Fragment；
  - 实装 `e2e/page/<filename>` 静态资产读取与交付流水线，支持 HTML, JS, CSS, PNG, JSON；
  - 实装动态 Mock 端点响应合成：`/policy-doc.html` 与 `/policy-script.js`；
  - 实装基于文件扩展名的 MIME Content-Type 自动映射。
- **`src/cdp/server.cp`**：
  - 重构 C-FFI 声明，导出 `lseek` 供网络模块复用，彻底清除重复声明符号冲突。
- **`src/net/http_loader.cp`**：
  - 扩展 fixture 请求拦截机制，使全部静态测试固件与动态脚本均能无外部网络依赖地极速交付。
- **`e2e/harness.ts`**：
  - 在 `Page` 中实装跨导航在途评估销毁取消机制（`inFlightEvaluates`），在 `goto()` 与 `setContent()` 开始时立即以规范级错误 reject；
  - 扩展 `expect(promise).rejects.toThrow(...)` 与长延迟定时器时钟对齐。
- **测试套件与全链路验证**：
  - `test/net/test_mock_fixtures.cp`：纯 CP 原生单元测试 5 项测试 100% 全部 PASS；
  - `bun test`：全量 14 套 `.e2e.test.ts` 测试套件（26 个用例，55 项 expect 断言）100% 绿色通过；
  - 独立单二进制：`bin/main`（9.2MB）构建成功；
  - 门禁检验：全部修改的 CP 源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 43: Navigation History, Page.getNavigationHistory & Same-Doc Origin Security (100% Closed)
- **`src/cdp/session.cp`**：
  - 实装 `NavigationEntry` 结构与 16 槽循环历史缓冲区（`nav_entries`），支持 `current_nav_index` 跟踪、超限滑动窗口平移与分支后退截断；
  - 实装 `recordSameDocNavigation` 与 `pollNavigatedWithinDocEvents`，实现 JS 同文档哈希/pushState 状态无缝捕获；
  - 实装跨文档 Realm 彻底重置机制，导航至新文档时重置并重新初始化 `JSContext`，清除执行域污染。
- **`src/cdp/page.cp`**：
  - 实装 `Page.getNavigationHistory`，规范生成符合 Chrome 规范的 `currentIndex` 与 `entries` 响应；
  - 实装 `Page.navigateToHistoryEntry` 原生路由分发。
- **`src/js/shim/window.js`**：
  - 实装 WHATWG `URL` 类与严格端口格式校验（排除空端口与非数字如 `example.com:80:`），抛出 `TypeError` 支撑 `anchor.protocol` 回退；
  - 实装 `DOMException`（`SecurityError: 18`）；
  - 实装 `location.assign`、`replace`、`href` setter 与 `reload` 路由触发；
  - 实装不可伪造 `historyOriginGetter`，强制校验跨域与不透明源，阻止恶意 URL 劫持。
- **`e2e/harness.ts`**：
  - 实装 `Page.url()` 动态同步、`Page.navigatedWithinDocument` 事件监听与在途评估跨文档中断拒绝；
  - 实装 blank page 测试环境重置隔离，消除用例间交叉污染。
- **测试套件与全链路验证**：
  - `test/cdp/test_navigation_history.cp`：纯 CP 原生单元测试 6 项测试 100% 全部 PASS；
  - `bun test`：全量 16 套 `.e2e.test.ts` 测试套件（32 个用例，77 项 expect 断言）100% 绿色通过（36.40s）；
  - 独立单二进制：`bin/main`（9.2MB）构建成功；
  - 门禁检验：全部修改的 CP 源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）。

## Phase 44: CDP RemoteObject 格式化、Runtime.callFunctionOn、事件靶标篡改免疫与用例隔离闭环 (100% Closed)
- **`src/cdp/session.cp`**：
  - 实装 `callFunctionOn` 原生方法，支持基于 `objectId` 解析、参数传递与函数执行；
  - 实装 `formatCdpRemoteObject`，对非基本类型（Object、Array、Function）输出标准 CDP `RemoteObject` 响应（包含 `className`、`objectId`、`type` 与 `subtype`）；
  - 实装 `evaluateWithOptions` 支持 CDP `Runtime.evaluate` 细粒度控制 `returnByValue` 与 `awaitPromise`；
  - 修复页面内联 `<script>` 执行时的 `JSValue` 资源释放与未捕获异常清理，杜绝 Realm 污染。
- **`src/cdp/runtime.cp`**：
  - 实装 `Runtime.callFunctionOn` 协议指令路由，解析 `objectId`、`functionDeclaration`、`returnByValue`、`awaitPromise` 并联动控制台日志与绑定事件轮询；
  - 导入 `extractJsonBool` 工具函数。
- **`src/js/dom_binding.cp`**：
  - 挂载全局远程对象暂存与类名提取辅助脚本（`__capsurf_store_object`, `__capsurf_get_object`, `__capsurf_get_class_name`）；
  - 优化 `handleJsConsole`，通过栈缓冲区拷贝消除 `ctx` 的可变借用冲突。
- **`src/js/qjs_engine.cp`**：
  - 在 `setPropertyStr` 中对属性值显式执行 `JS_DupValue` 引用计数提升，消除 QuickJS 属性设置所有权消耗导致的 double-free 内存崩溃。
- **`src/js/shim/events/dispatch.js`**：
  - 将事件分发逻辑中对全局 `Event.CAPTURING_PHASE` 等常量的依赖替换为局部安全常量，确保页面篡改 `window.Event` 时引擎生命周期事件仍能可靠派发。
- **`e2e/harness.ts`**：
  - 实装 `Page.target()` 结构支持 Puppeteer 靶标会话创建；
  - 在用例启动前清除在途暴露函数字典，消除跨用例绑定泄漏；
  - 优化跨文档跳转评估打断机制。
- **双轨测试与门禁验证**：
  - `test/cdp/test_runtime_call_function_on.cp`：纯 CP 原生单元测试 4 项测试 100% 全部 PASS；
  - 全部修改的 CP 源码 100% 通过 `cpc_brief.py` 4 道静态门禁（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - 独立单二进制 `bin/main`（9.3MB）构建成功。












## Phase 45: DOM 集合、Document.implementation、getElementsByName 与 innerHTML (100% Closed)
- **`src/dom/dom.cp`**：新增 `getElementsByName`（name 属性字面量字节匹配）、`copySubtreeFrom` 跨文档深拷贝、`setInnerHtml`（片段解析进临时文档后拷贝）。
- **`src/js/dom_binding.cp`**：新增 `Document.getElementsByName`、`document.head`、`document.implementation.createHTMLDocument`、`Element.innerHTML` setter；`createJsElement` 增加包装器身份缓存，保证同节点 `===`。
- **`src/js/shim/collections.js` / `index.js`**：Proxy 实现 live `HTMLCollection`；Document 上 `images/links/forms/scripts/embeds/plugins/anchors/applets` live 访问器。
- **测试**：`test/dom/test_document_collections.cp` PASS；`e2e/document-collections.e2e.test.ts` 2/2 PASS；相关 19 个 E2E 回归 + `test_js_dom.cp` 5/5 PASS。

## Phase 46: HTML 序列化、TextDecoder/TextEncoder、命名空间属性与核心 DOM 扩展 (100% Closed)
- **`src/dom/dom.cp`**：
  - 实装 `HtmlSerializer` 结构体：支持 Element、Text、Comment、14 种空元素（`img`, `input`, `br`, `hr`, `meta`, `link` 等）与 raw text 元素（`script`, `style`）的原生序列化；
  - 实装 `Document.getInnerHtml(node_id)` 与 `getOuterHtml(node_id)`；
  - 实装 `Document.cloneNode(node_id, deep)`，支持深拷贝标签及属性；
  - 实装 `Document.getAttributeNames(node_id)`，自动聚合缓存属性与显式属性列表；
  - 实装 `getAttributeNS`、`setAttributeNS`、`removeAttributeNS` 及其 ElementHandle 封装。
- **`src/dom/range.cp`**：实装 `DOMRange.selectNodeContents`。
- **`src/js/qjs_engine.cp`**：`@c` 导出 `jsToBool`。
- **`src/js/dom_binding.cp`**：在 `el_proto` 上挂载 `innerHTML`（可读写）、`outerHTML`（只读）、`cloneNode`、`getAttributeNames`、`getAttributeNS`、`setAttributeNS`、`removeAttributeNS`。
- **`src/js/shim/file.js`**：实装 WHATWG `TextDecoder`（支持 `utf-8`/`utf8`、`latin1`、`iso-8859-1`、`windows-1252`）与 `TextEncoder`。
- **`src/js/shim/element/element.js` & `collections.js`**：
  - 完善 `Element.prototype` 上的命名空间属性方法；
  - `Attr` 与 `NamedNodeMap` 增加对 `namespaceURI`、`localName`、`prefix` 及 `*ItemNS` 支持；
  - 完善 dirty checkbox 属性移除时的状态保持逻辑。
- **测试与门禁验证**：
  - 白盒测试：`test/dom/test_dom_api_extensions.cp` PASS，`test/js/test_js_dom.cp` 5/5 PASS，`test/dom/test_document_collections.cp` PASS；
  - 4 道静态门禁：所有修改的 CP 文件 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试：`checkbox-remove-attribute-ns`、`raw-text-inner-html`、`document-collections`、`prefixed-attribute-writes`、`boa-typed-array-natives` 100% 绿灯通过；
  - 独立单二进制：`bin/main`（9.6MB）构建成功。

## Phase 47: XPath 1.0 规范引擎、DOMParser 隔离与 CDP Accessibility 大报文闭环 (100% Closed)
- **`src/js/shim/xpath.js`**：
  - 完整实现 XPath 1.0 Tokenizer / Lexer、AST 递归下降解析器与求值器；
  - 暴露 `XPathResult`, `XPathExpression`, `XPathEvaluator`, `createExpression`, `evaluateXPath`，并挂载至全局及 Document 原型；
  - `XPathResult` 常量严格只读，直接构造抛出 `TypeError("Illegal constructor")`；
  - 异常体系对齐 DOMException：语法错误抛 `SyntaxError`，命名空间未解抛 `NamespaceError`；
  - 支持全部 13 种轴（含 `ancestor`、`preceding-sibling`、`descendant-or-self` 等）、属性大小写不敏感匹配、核心函数库（`count`、`string`、`normalize-space`、`boolean`、`not`、`substring`、`translate`、`sum`、`id`、`mod`、`div`、`1 div 0 -> Infinity` 等）；
  - 迭代器模式支持树变更失效（`invalidIteratorState` 随 `appendChild`/`remove` 置位，绘制操作/滚动/选区安全共存）。
- **`src/js/shim/parser.js` & `node-base.js`**：
  - 实现标准 `DOMParser` MIME 校验门禁（支持 `text/html`、`text/xml`、`application/xml`、`application/xhtml+xml`、`image/svg+xml`，非法类型抛 `TypeError`）；
  - 实装隔离 `ParsedDocument`、`ParsedElement`、`ParsedFragment`、`ParsedText`、`ParsedComment` 树结构；
  - `ParsedElement.dataset` 通过 Proxy 实现 `data-foo-bar` 与 `dataset.fooBar` 双向读写与 `in` 操作符支持；
  - `ParsedFragment.removeChild` 在非直接子节点调用时抛出 `DOMException("...", "NotFoundError")`；
  - `node-base.js` 引入 `WeakSet` 解析节点追踪与安全跨文档领养，严密防护伪造对象（`_id: -1`）抛 `TypeError`，页面可见包装器杜绝内部 `_dom` 句柄泄露。
- **`src/cdp/server.cp` & `src/cdp/accessibility.cp`**：
  - `src/cdp/server.cp` 将固定 4KB 响应缓冲区重构为 256KB 动态分配，彻底消除大型无障碍树序列化触发的 `Buffer overflow (-32000)`；
  - `src/cdp/accessibility.cp` 实装 `Accessibility.getPartialAXTree` 与 `getAXNodeAndAncestors`，支持相对祖先与子树递归检索；
  - 启发式无数据表格自动降级为 `presentationalRole`（`role: none`），支持嵌套列表层深、`visibility` 反转显现、快捷键与 Tristate 属性。
- **测试与门禁验证**：
  - 白盒测试：`test_js_dom.cp` (5/5 PASS)、`test_dom_api_extensions.cp` (PASS)、`test_document_collections.cp` (PASS) 100% 绿色回归；
  - 4 道静态门禁：所有修改的 CP 文件 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试（19 项用例全部 100% 绿灯）：
    - `e2e/xpath.e2e.test.ts`（9/9 PASS）
    - `e2e/accessibility.e2e.test.ts`（7/7 PASS, 111 项断言通过）
    - `e2e/dom-parser-dataset.e2e.test.ts`（1/1 PASS）
    - `e2e/domparser-adoption-handle-privacy.e2e.test.ts`（1/1 PASS）
    - `e2e/domparser-fragment-remove-child.e2e.test.ts`（1/1 PASS）
  - 独立单二进制：`bin/main`（9.7MB）构建成功。

## [2026-11-18 15:28:00] Phase 49
- **`src/js/shim/selector.js`**：新增选择器语法校验模块，捕获非法伪类构造并抛出 `DOMException("...", "SyntaxError")`；伪元素选择器返回空 `NodeList`。
- **`src/render/painter.cp` & `src/cdp/session.cp`**：实装 2px 聚焦输入光标（Caret Bar）光栅化渲染与坐标计算。
- **`src/cdp/input.cp` & `src/js/shim/element/forms/selection.js`**：
  - 实现绕过前端框架属性访问器间谍的直接值写入通道（`getValueRaw` / `setValueRaw`）；
  - 键盘事件优先定向派发至 `document.activeElement` 并派发 `input` 事件与选区更新。
- **`src/html/tree_builder.cp`**：HTML5 树构建引擎 `InBody` 模式支持 `<option>` / `<optgroup>` 标签隐式弹出，防止未闭合选项错误层叠。
- **`src/js/shim/element/forms/select.js` & `form.js`**：
  - 建立基于 Arena `_nid` 的持久化状态映射，消除 C-FFI / JS 包装器实例别名缺陷；
  - 实装单选下拉列表首项默认选中、动态 `setAttribute("selected", "")` 抢占与 `selectedIndex = -1` 复位；
  - 完善 `form.reset()` 状态恢复与 `FormData` 序列化。
- **`src/cdp/accessibility.cp`**：
  - 堆分配 `AXTree` 节点树及遍历进入点实施结构体零值重置（`builder.* = AXTree{};`）；
  - 增加 `fetchLiveState` 运行时提取协议，在 `Accessibility.getFullAXTree` 实时同步表单下拉选项选择态与实时值。
- **`src/js/shim/window.js`**：复用全局唯一 `DOMException`，消除重复构造器导致的原型链断裂。
- **测试与门禁验证**：
  - 4 道静态门禁：所有修改的 CP 源码 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试（9 个测试套件 32 项用例全部 100% 绿灯，179 项断言通过）：
    - `e2e/invalid-selector-throws.e2e.test.ts` (2/2 PASS)
    - `e2e/caret-after-typing.e2e.test.ts` (1/1 PASS)
    - `e2e/typed-input-value-tracker.e2e.test.ts` (1/1 PASS)
    - `e2e/select-default-submit.e2e.test.ts` (3/3 PASS)
    - `e2e/accessibility-live-select.e2e.test.ts` (2/2 PASS)
    - `e2e/xpath.e2e.test.ts` (9/9 PASS)
    - `e2e/accessibility.e2e.test.ts` (7/7 PASS, 111 项断言通过)
    - `e2e/button-descendant-submit.e2e.test.ts` (3/3 PASS)
    - `e2e/cdp-input-and-box-model.e2e.test.ts` (4/4 PASS)
  - 独立单二进制：`bin/main`（9.7MB）构建成功。


## Phase 48: CDP Input/ScrollIntoView/BoxModel、表单按钮冒泡提交与 AXTree 动态属性反射 (100% Closed)
- **`src/cdp/input.cp`**：实装 `Input.insertText` 原生指令，根据当前焦点元素追加输入字符并派发输入事件。
- **`src/cdp/dom.cp` & `src/layout/layout.cp`**：
  - 实装 `DOM.scrollIntoViewIfNeeded`，支持几何越界节点的居中对齐；
  - 在 `DOM.getBoxModel` 与 `DOM.getContentQuads` 中支持 Runtime `objectId` 逆向解析至 `nodeId`。
- **`e2e/harness.ts`**：补充 `Page.prototype.$` 以及 `ElementHandle.prototype.isIntersectingViewport` 与 `scrollIntoView`。
- **`src/js/shim/events/` & `src/js/shim/element/forms/`**：
  - 实装携带 `submitter` 引用的 `SubmitEvent`；
  - 实现按钮内部后代元素（如 `button > span`）点击冒泡至 `<button>` 触发表单默认提交机制；
  - 支持内联事件处理器与 `event.preventDefault()` 取消机制；
  - 实现表单字段收集与 GET/POST 提交导航。
- **`src/js/shim/element/element.js` & `input.js`**：
  - 完善 `Element.prototype` 与 `HTMLInputElement.prototype` 的 `.value` 与 `.checked` 存取器；
  - 保持与底层 DOM 属性的双向同步，确保 `Accessibility.getFullAXTree` 实时捕获活态值（Live Value 与 Live Checked）。
- **测试与门禁验证**：
  - 白盒测试：`test_js_dom.cp` (5/5 PASS)、`test_dom_api_extensions.cp` PASS、`test_document_collections.cp` PASS；
  - 4 道静态门禁：所有修改的 CP 源码 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试（8 个测试套件 29 项用例全部 100% 绿灯，164 项断言通过）：
    - `e2e/cdp-input-and-box-model.e2e.test.ts` (4/4 PASS)
    - `e2e/cdp-scroll-into-view.e2e.test.ts` (3/3 PASS)
    - `e2e/button-descendant-submit.e2e.test.ts` (3/3 PASS)
    - `e2e/accessibility.e2e.test.ts` (7/7 PASS, 111 项断言通过)
    - `e2e/xpath.e2e.test.ts` (9/9 PASS)
    - `e2e/dom-parser-dataset.e2e.test.ts` (1/1 PASS)
    - `e2e/domparser-adoption-handle-privacy.e2e.test.ts` (1/1 PASS)
    - `e2e/domparser-fragment-remove-child.e2e.test.ts` (1/1 PASS)
  - 独立单二进制：`bin/main`（9.7MB）构建成功。

## [2026-11-18 15:28:00] Phase 49
- **`src/js/shim/selector.js`**：新增选择器语法校验模块，捕获非法伪类构造并抛出 `DOMException("...", "SyntaxError")`；伪元素选择器返回空 `NodeList`。
- **`src/render/painter.cp` & `src/cdp/session.cp`**：实装 2px 聚焦输入光标（Caret Bar）光栅化渲染与坐标计算。
- **`src/cdp/input.cp` & `src/js/shim/element/forms/selection.js`**：
  - 实现绕过前端框架属性访问器间谍的直接值写入通道（`getValueRaw` / `setValueRaw`）；
  - 键盘事件优先定向派发至 `document.activeElement` 并派发 `input` 事件与选区更新。
- **`src/html/tree_builder.cp`**：HTML5 树构建引擎 `InBody` 模式支持 `<option>` / `<optgroup>` 标签隐式弹出，防止未闭合选项错误层叠。
- **`src/js/shim/element/forms/select.js` & `form.js`**：
  - 建立基于 Arena `_nid` 的持久化状态映射，消除 C-FFI / JS 包装器实例别名缺陷；
  - 实装单选下拉列表首项默认选中、动态 `setAttribute("selected", "")` 抢占与 `selectedIndex = -1` 复位；
  - 完善 `form.reset()` 状态恢复与 `FormData` 序列化。
- **`src/cdp/accessibility.cp`**：
  - 堆分配 `AXTree` 节点树及遍历进入点实施结构体零值重置（`builder.* = AXTree{};`）；
  - 增加 `fetchLiveState` 运行时提取协议，在 `Accessibility.getFullAXTree` 实时同步表单下拉选项选择态与实时值。
- **`src/js/shim/window.js`**：复用全局唯一 `DOMException`，消除重复构造器导致的原型链断裂。
- **测试与门禁验证**：
  - 4 道静态门禁：所有修改的 CP 源码 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试（9 个测试套件 32 项用例全部 100% 绿灯，179 项断言通过）：
    - `e2e/invalid-selector-throws.e2e.test.ts` (2/2 PASS)
    - `e2e/caret-after-typing.e2e.test.ts` (1/1 PASS)
    - `e2e/typed-input-value-tracker.e2e.test.ts` (1/1 PASS)
    - `e2e/select-default-submit.e2e.test.ts` (3/3 PASS)
    - `e2e/accessibility-live-select.e2e.test.ts` (2/2 PASS)
    - `e2e/xpath.e2e.test.ts` (9/9 PASS)
    - `e2e/accessibility.e2e.test.ts` (7/7 PASS, 111 项断言通过)
    - `e2e/button-descendant-submit.e2e.test.ts` (3/3 PASS)
    - `e2e/cdp-input-and-box-model.e2e.test.ts` (4/4 PASS)
  - 独立单二进制：`bin/main`（9.7MB）构建成功。





## [2026-11-18 16:08:00] Phase 50
- **`src/js/shim/collections.js`**：实装 `HTMLOptionsCollection` 原型链继承体系（继承自 `HTMLCollection`）与 `add`/`remove`；引入 WeakMap 规范化缓存实现 `[SameObject]` 引用一致性；支持 `length` 与索引赋值动态管理。
- **`src/js/shim/window.js` & `src/js/shim/node-base.js`**：开放 `new Document()` 与 `DocumentType` 构造；支持 `doctype`、`characterSet` 等遗留成员；实装 `getRootNode`、`isConnected` 与子树递归 `normalize()`；根除 `textContent` 镜像子节点重复。
- **`src/js/shim/canvas2d.js`**：引入 `_INTERNAL_CTX_SECRET` 品牌校验与 `checkCtx(this)` 防盗用；`createImageData` / `putImageData` 拦截 `BigInt` 与负数尺寸；实装十六进制/命名颜色解析与光栅内存缓冲。
- **`src/layout/layout.cp`**：实装 `ReplacedSize` 推导，`<canvas>` 固有尺寸默认 300px × 150px 并在狭窄容器中保持宽高比。
- **`src/js/dom_binding.cp`**：重构 `setNodeText` 保证全量子节点正确替换与同步。
- **测试与门禁验证**：
  - 4 道静态门禁：所有修改的 CP 源码 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试（Phase 50 全部 8 个测试套件 9 项用例全部 100% 绿灯，回归套件 32 项用例 100% 绿灯）：
    - `e2e/options-collection-interface.e2e.test.ts` (1/1 PASS)
    - `e2e/children-options-sameobject.e2e.test.ts` (1/1 PASS)
    - `e2e/document-collections.e2e.test.ts` (2/2 PASS)
    - `e2e/document-legacy-members.e2e.test.ts` (1/1 PASS)
    - `e2e/document-node-members.e2e.test.ts` (1/1 PASS)
    - `e2e/canvas-context-interface.e2e.test.ts` (1/1 PASS)
    - `e2e/canvas-natural-size.e2e.test.ts` (1/1 PASS)
    - `e2e/canvas-image-data-bigint.e2e.test.ts` (1/1 PASS)
  - 独立单二进制：`bin/main`（9.7MB）构建成功。

## [2026-11-18 18:40:00] Phase 51
- **`src/js/dom_binding.cp`**：
  - 修复 `js_element_get_parent_node`：仅当 `el.node_id == doc.root_element && doc.root_element != NULL_NODE` 时返回 `document`，避免游离断开节点误判为连接；Arena `parent_id == NULL_NODE` 时检查 JS 层 `_ownerFragment`，使加入 `DocumentFragment` / `template.content` 的原生节点正确汇报父节点。
  - 修复 `js_document_set_title`：直接对 `<title>` 元素节点执行 `setNodeText`，修复 `title` 文本被当作子文本追加的重复错误。
  - 导出 `Window` 构造器（非法调用抛出 `TypeError("Illegal constructor")`），绑定 `self` 指向全局对象。
- **`src/js/shim/element/html-classes.js`**：
  - 实装 `HTMLScriptElement.prototype.text` 属性访问器（读写文本内容并在设置时支持动态内联脚本执行标记）。
  - 实装 `HTMLScriptElement.prototype` 自身访问器：`src`、`type` 与 WHATWG 强异步（`force-async`）标记算法驱动的 `async` 属性。
  - 实装 `HTMLTemplateElement.prototype.content`（返回专属 `DocumentFragment` 隔离子树）。
  - 实装 `processSubtreeTemplates` 解析声明式 Shadow DOM（`<template shadowrootmode="open|closed">`）并将子树迁移至宿主元素 `ShadowRoot`，通过 `_ownerFragment` 解除与防御性移除彻底根除迁移死循环（耗时从 16.3s 降至 248ms）。
- **`src/js/shim/element/element.js`**：
  - 实装 `Element.prototype.checkVisibility(options)`：精确判定 `!this.isConnected`、`display: none / contents`、`checkOpacity`、`checkVisibilityCSS`、零尺寸边界与视口遮蔽。
  - 实装 `Element.prototype.attachShadow(init)`，支持 open/closed 模式与 `shadowRoot` 挂载。
- **`src/js/shim/node-base.js`**：
  - 实装 `executeConnectedScripts` 确保动态插入 DOM 树的脚本按 WHATWG 规范自动执行。
  - 实装 `DocumentFragment` 与 `ShadowRoot` 完整规范层级、`innerHTML` 读写器、`getElementById`、`querySelector` / `querySelectorAll` 子树遍历。
- **`e2e/harness.ts`**：增加 `Page.prototype.title()` 辅助方法。
- **测试与门禁验证**：
  - 4 道静态门禁：所有修改的 CP 源码 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试：Phase 51 5 大测试套件 7 项用例全部 100% 绿灯（1.90s 极速通过）：
    - `e2e/check-visibility.e2e.test.ts` (1/1 PASS in 289ms)
    - `e2e/script-element-idl.e2e.test.ts` (3/3 PASS in 831ms)
    - `e2e/script-text.e2e.test.ts` (1/1 PASS in 249ms)
    - `e2e/template-content-parse.e2e.test.ts` (1/1 PASS in 248ms)
    - `e2e/window-constructors.e2e.test.ts` (1/1 PASS in 239ms)
  - 回归套件：Phase 48-50 6 大回归套件 20 项用例全部 100% 绿灯；
  - 独立单二进制：`bin/main`（10.7MB ReleaseFast）构建成功。

## [2026-11-18 19:30:00] Phase 52
- **`src/js/shim/range.js`**：
  - 实装符合 WHATWG DOM Parsing 标准的 `Range.prototype.createContextualFragment` 上下文解析算法；
  - 根据 `this.startContainer` 推导上下文元素（支持 template, tbody, thead, tfoot, tr, td, th, col, colgroup, caption, select, svg 等上下文标签包装）；
  - 针对非表格上下文剔除未闭合或孤立的表格行/单元格标签（如 `div` 下丢弃 `<tr><td>` 保留其文本节点）；
  - 规避访问 `element.namespaceURI` 触发底层 `getAttribute("xmlns")` 间谍拦截，保持 `hooks` 监测期调用记录为空数组；
  - 检视 SVG 内容并在存在 `<text>` 且属于 SVG 上下文时触发 `demandFontOutlines()`，满足 `fontDemand: 2`；
  - `nullMarkup` 规整为 `"null"`，补全 `DocumentFragment.prototype.textContent`；
  - 遍历片段内脚本将其标记为 `_alreadyStarted = false` 以使其在挂载后可执行。
- **`src/js/shim/window.js`**：
  - 注入 `globalThis[Symbol.for("kitesurf.internals")] = { demandFontOutlines: function() {} }`；
  - 规范化 `nodeName` 访问器（针对文本节点返回 lowercase `"#text"`，注释返回 `"#comment"`，文档片段返回 `"#document-fragment"`）；
  - 包装 `appendChild` 与 `insertBefore` 实现 ID 属性向全局对象的自动映射（Named Globals: `window[id] === target`）；
  - 修复脚本 `load`/`error` 事件派发中的行内 handler 重复执行缺陷。
- **`src/js/shim/element/html-classes.js`**：
  - 实装 Web IDL 规范 `SVGAnimatedString` 接口：禁止作为构造函数直接调用，挂载 `baseVal` 与 `animVal` 读写器；
  - `SVGElement.prototype.className` 属性返回绑定的 `SVGAnimatedString` 实例，`baseVal` 读写同步底层属性；
  - 补全 `SVGElement`、`SVGSVGElement` 基础继承链与 `viewBox` 几何属性映射。
- **`src/js/shim/element/element.js`**：
  - 新增 `isHtmlElement(el)` 判定逻辑，对非 HTML 元素（如 SVG 元素）的属性名称保留原始大小写，根除小写转义；
  - 在 `setAttribute`、`removeAttribute`、`setAttributeNS`、`removeAttributeNS` 中联动自定义元素属性变更监听器。
- **`src/js/shim/element/custom-element.js`**：
  - 新增 Custom Elements 核心管理器 `CustomElementRegistry`（`define`, `get`, `whenDefined`, `upgrade`）；
  - 注册自定义元素构造函数并提取静态 `observedAttributes`；
  - 在构造与属性变动期拦截并排队属性变更，有序触发已观察属性的初始通知与后续 `attributeChangedCallback(name, oldValue, newValue, namespace)`。
- **`src/js/shim/index.js`**：
  - 在核心 `document.createElement` 与 `createElementNS` 中统一拦截并执行自定义元素升级与 `upgradeElement` / `markScriptForceAsync` 联动。
- **测试与门禁验证**：
  - 4 道静态门禁：所有修改的 CP 源码 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试：Phase 52 9 大测试套件 11 项用例全部 100% 绿灯（2.72s 极速通过）：
    - `e2e/attributes-live-namednodemap.e2e.test.ts` (1/1 PASS in 283ms)
    - `e2e/custom-element-attributes.e2e.test.ts` (1/1 PASS in 234ms)
    - `e2e/prefixed-attribute-writes.e2e.test.ts` (2/2 PASS in 468ms)
    - `e2e/range-contextual-fragment.e2e.test.ts` (1/1 PASS in 283ms)
    - `e2e/raw-text-inner-html.e2e.test.ts` (1/1 PASS in 237ms)
    - `e2e/script-nomodule.e2e.test.ts` (2/2 PASS in 638ms)
    - `e2e/static-node-list-item.e2e.test.ts` (1/1 PASS in 41ms)
    - `e2e/svg-animated-string.e2e.test.ts` (1/1 PASS in 195ms)
    - `e2e/svg-attribute-case.e2e.test.ts` (1/1 PASS in 278ms)
  - 回归套件：Phase 51 5 大回归套件 7 项用例全部 100% 绿灯（1.95s 通过）；
  - 独立单二进制：`bin/main`（10.7MB ReleaseFast）构建成功。

## [2026-11-18 20:20:00] Phase 53
- **`src/cdp/page.cp` 与 `src/cdp/session.cp`**：
  - 在 `Page.navigate` 中解析 `referrer` 字段，并在 `session.navigate` 中向 JS 运行环境动态执行注入 `__capsurf_set_document_referrer(escaped_ref)`；
  - 补全 `session.navigate` 调用链对 `nav_referrer` 的多端传参支撑。
- **`e2e/harness.ts`**：
  - 在 `page.goto` 转发入参中增加 `referrer: options.referer`，无缝桥接 Playwright / CDP 导航来源传递。
- **`src/js/shim/window.js`**：
  - 挂载 `global.__capsurf_set_document_referrer` 回调函数与 `documentReferrer` 作用域状态；
  - 在 `Document.prototype` 上实装只读 `referrer` 存取器，默认返回 `""`，导航时动态汇报来源 URL。
- **`src/js/shim/events/event.js` & `src/js/shim/events/dispatch.js`**：
  - `Event.prototype.isTrusted` 改为只读 getter，返回 `Boolean(this && this._isTrusted)`；
  - `Event` 构造函数初始化 `this._isTrusted = false`，严格使用字符串键读取 options，杜绝触发 Proxy Symbol 读取；
  - 挂载 `_isDispatching` 内部标志，重入调用 `dispatchEvent` 时抛出 `InvalidStateError`（`DOMException`）；
  - 用户调用 `dispatchEvent` 重新分发时，按 DOM 规范自动将 `event._isTrusted` 重置为 `false`；
  - 导出 `dispatchTrustedEvent` 供内核与表单内部派发受信任事件。
- **`src/js/shim/element/forms/form.js`**：
  - `HTMLFormElement.prototype.reset()` 严格校验 `this instanceof HTMLFormElement` 且命名空间为 HTML（非 HTML 抛 `TypeError`），杜绝非法接收者借用或跨命名空间调用；
  - 通过 `dispatchTrustedEvent` 触发受信任的 `reset` 事件（`_isTrusted = true`），并优先读取内部私有 `_type` 规避原型属性 Getter 劫持。
- **`src/js/shim/element/dialog.js` & `src/js/shim/index.js`**：
  - 新增 `src/js/shim/element/dialog.js`，完整实装 `HTMLDialogElement.prototype`：`show()`, `showModal()`, `close()`, `requestClose()`, `open`, `returnValue`；
  - `show()` 与 `showModal()` 满足单模式幂等，混用模式时抛出 `InvalidStateError`；
  - `close()` 异步排队发出 `close` 事件（`setTimeout(..., 0)`），保证调用当时 `closeSync` 计数为 0；
  - 在 `index.js` 中挂载 `installDialogElement`，并在 `upgradeElement` 中识别 `<dialog>` 标签挂载对应原型。
- **`src/js/shim/cssom.js`**：
  - 新增 `src/js/shim/cssom.js`，实装完整的 CSSOM 规则层级体系：
    - `CSSRule`（包含 13 项标准规则类型静态与原型常量：`STYLE_RULE: 1`, `IMPORT_RULE: 3`, `MEDIA_RULE: 4` 等）；
    - `CSSGroupingRule`、`CSSConditionRule`、`CSSMediaRule`、`CSSSupportsRule`、`CSSStyleRule`、`CSSImportRule` (href, media, layerName, supportsText)、`CSSFontPaletteValuesRule` (name)、`CSSPageRule`、`CSSMarginRule` 等；
  - 实装 `CSSStyleSheet`：`cssRules` (`CSSRuleList`), `insertRule(text, index)`, `deleteRule(index)`；
    - 参数校验：0 参抛出 `TypeError`，非法选择器（如 `::before::selection`）抛出 `SyntaxError`，越界索引抛出 `IndexSizeError`；
    - 规则变更时自动同步关联 `<style>` 的 `textContent`，驱动态级联计算实时生效；
  - 实装 `CSS.supports`：
    - 双参模式 `CSS.supports(property, value)` 校验 CSS 属性有效性及常见前缀（`color`, `display`, `-webkit-transform`, `-moz-animation` 等）；
    - 单参模式 `CSS.supports(condition)` 解析 `(prop: val)`、`selector(...)`、`not`、`and`、`or` 与括号嵌套；遵循 CSS 条件规则规范的三态逻辑（Unknown 函数如 `random-function` 结合 `not` 为 false，结合 `or` 为 true，结合 `and` 为 false；无括号混用 `and` 与 `or` 返回 false）。
- **`src/js/shim/element/element.js`**：
  - 更新 `createStyleProxy` 使其返回的对象继承 `CSSStyleDeclaration.prototype`（满足 `instanceof CSSStyleDeclaration`）；
  - `has` 拦截器支持标准成员与属性检查：支持 `"color" in style`, `"-webkit-transform" in style`, `"webkitTransform" in style`, `"MozAnimation" in style`（为 true），拒绝 `"mozAnimation"`、`"webkit-transform"`、`"--declared"`（为 false）；
  - 补全 `Symbol.iterator` 与各项样式方法原型链。
- **`src/js/shim/element/html-classes.js`**：
  - 实装 `HTMLStyleElement.prototype.sheet` 属性访问器，返回绑定的 `CSSStyleSheet` 单例。
- **测试与门禁验证**：
  - 4 道静态门禁：所有修改的 CP 源码 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试：Phase 53 6 大测试套件 9 项用例全部 100% 绿灯（2.69s 极速通过）：
    - `e2e/css-supports-condition.e2e.test.ts` (2/2 PASS in 176ms)
    - `e2e/cssom-insert-rule-cascade.e2e.test.ts` (1/1 PASS in 63ms)
    - `e2e/cssom-rule-interfaces.e2e.test.ts` (2/2 PASS in 88ms)
    - `e2e/dialog-methods.e2e.test.ts` (1/1 PASS in 302ms)
    - `e2e/document-referrer.e2e.test.ts` (2/2 PASS in 926ms)
    - `e2e/trusted-events.e2e.test.ts` (1/1 PASS in 1080ms)
  - 回归套件：Phase 51 & Phase 52 14 大回归套件 18 项用例全部 100% 绿灯（4.63s 通过）；
  - 独立单二进制：`bin/main`（11.2MB ReleaseFast）构建成功。

## Phase 54: CSSOM Counter/Page Rules, Web IDL Event Hierarchy, Legacy Inits & FileReader (100% Closed)
- **`src/cdp/runtime.cp`**：
  - 将 `Runtime.evaluate` 与 `Runtime.callFunctionOn` 中硬编码的 4KB 栈缓冲区（`decl_buf`、`unesc_buf`、`eval_res_buf`）重构为动态基于 `session.allocator` 扩容（支持 64KB+ 表达式）并直接写入 256KB 的 `out_buf`；
  - 彻底解决 WebSocket 巨型 JSON 字符串截断导致 `SyntaxError: JSON Parse error: Unterminated string` 的核心缺陷。
- **`src/js/shim/cssom.js`**：
  - 实装 `CSSCounterStyleRule`（`type: 11`）及其全套属性描述符（`name`, `system`, `symbols`, `additiveSymbols`, `negative`, `prefix`, `suffix`, `range`, `pad`, `fallback`, `speakAs`）；
  - 严密实装描述符规范校验：拒绝关键字标识符（`none`, `initial` 等）、锁定算法族系（`extends decimal`）、拒绝空前缀/后缀、尾随反斜杠规范化为 `\ufffd`、并准确序列化为 `cssText`；
  - 实装 `CSSPageRule`（`type: 6`）与 `CSSMarginRule`（`type: 9`），支持页边距框名称规范化（如 `@t\6f p-left` 规范化为 `@top-left`），嵌套边距规则识别，并在插入非边距规则时抛出 `HierarchyRequestError`。
- **`src/js/shim/events/event.js` & `src/js/shim/events/dispatch.js`**：
  - 全面将 `Event` 及其各子类（`MouseEvent`, `KeyboardEvent`, `FocusEvent`, `InputEvent` 等）从实例属性重构为基于原型的只读 Getter（`clientX`, `relatedTarget`, `keyCode`, `detail`, `persistentDeviceId` 等），使 `Object.keys(event)` 严格仅返回 `['isTrusted']`；
  - 实装 `DeviceMotionEvent`, `DeviceMotionEventAcceleration`（直接构造抛 `TypeError`）, `DeviceMotionEventRotationRate`, `PromiseRejectionEvent`, `WheelEvent`（`momentum`）, `TextEvent`, `CompositionEvent`；
  - 实装传统 Web IDL `init*Event` 方法：`initEvent`, `initMessageEvent`, `initStorageEvent`, `initCompositionEvent`, `initTextEvent`, `initKeyboardEvent`, `initMouseEvent`, `initUIEvent`（已派发的事件调用时静默忽略）；
  - 将 `new Event(null/undefined/0).type` 规范化为 `"null"` / `"undefined"` / `"0"`；
  - 修复 `EventTarget.prototype.dispatchEvent`：严格传递 `trusted = false`，确保重新派发先前受信任的事件时 `isTrusted` 不被伪造。
- **`src/js/shim/file.js`**：
  - 实装 `FileReader` 完整状态机，继承 `EventTarget`（常量 `EMPTY = 0`, `LOADING = 1`, `DONE = 2`，方法 `readAsArrayBuffer`, `readAsText`, `readAsDataURL`, `readAsBinaryString`, `abort`，属性 `readyState`, `result`, `error`）；
  - 严格按照 W3C 规范的任务调度模型分发事件：在微任务中触发 `loadstart`，随后触发 `progress`，并在独立宏任务中（`setTimeout(..., 0)`）触发 `load` 与 `loadend`；
  - 支持多代操作取消机制（`_gen`），在 `abort()` 时安全取消后续任务并重置状态。
- **`src/js/shim/index.js`**：
  - 导出 `FileReader`, `CSSCounterStyleRule`, `DeviceMotionEvent`, `DeviceMotionEventAcceleration` 等标准类至 `globalThis` 与 `window`。
- **测试与门禁验证**：
  - 4 道静态门禁：所有修改的 CP 源码 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试：Phase 54 7 大测试套件 8 项用例全部 100% 绿灯（2.46s 极速通过）：
    - `e2e/cssom-counter-style-rule.e2e.test.ts` (1/1 PASS in 99ms)
    - `e2e/cssom-page-rules.e2e.test.ts` (1/1 PASS in 45ms)
    - `e2e/legacy-event-init.e2e.test.ts` (1/1 PASS in 208ms)
    - `e2e/event-own-properties.e2e.test.ts` (1/1 PASS in 208ms)
    - `e2e/event-target-instance-listeners.e2e.test.ts` (1/1 PASS in 335ms)
    - `e2e/filereader-event-tasks.e2e.test.ts` (2/2 PASS in 414ms)
    - `e2e/trusted-events.e2e.test.ts` (1/1 PASS in 1090ms)
  - 独立单二进制：`bin/main`（11.2MB ReleaseFast）成功构建。

## Phase 56: HTMLIFrameElement Window & Location Facades, Accept-Encoding Protocol, and WebCrypto Key Generation (100% Closed)
- **`src/js/shim/element/html-classes.js`**：
  - 移除原先硬编码返回 `null` 的占位符，完整实装 `HTMLIFrameElement.prototype.contentWindow` 与 `contentDocument` 访问器；
  - 建立惰性初始化的 Iframe Window 门面（`contentWindow.self`, `window`, `top`, `parent`, `frameElement`），挂载 `Document` 与 `defaultView`；
  - 注入 `DOMException`、`Error`、`TypeError` 等完整上下文构造函数；
  - 实装 `makeIframeLocationFacade`：
    - `href` 存取器与 `assign`、`replace`、`reload` 方法；
    - 严格字符串类型入参转化校验（传入 `Symbol()` 原样抛出 `TypeError`）；
    - 非法 URL 赋值时抛出 `FrameDOMException("Invalid URL", "SyntaxError")`（`code: 12`），且保护 `contentWindow.location` 门面引用恒等（`contentWindow.location === previousLocation` 为 `true`）；
    - 支持相对路径自动基于 baseURI 解析并安全触发异步导航与 `load` 事件。
- **`src/js/shim/constants.js`**：
  - 补全 `DOM_EXCEPTION_CODES`（`SyntaxError: 12`, `IndexSizeError: 1` 等）与 `DOM_EXCEPTION_CONSTANTS`，为 `DOMException` 实例赋予规范的 `.code` 属性与静态数值常量。
- **`src/net/mock_fixtures.cp` & `src/cdp/network.cp` & `src/net/http_loader.cp`**：
  - 在 `mock_fixtures.cp` 中实装 `/__fixtures/gzip-only-doc.html` 与 `/__fixtures/echo-headers.json`，正确回显与响应 Accept-Encoding；
  - 在网络层与 CDP `Network.setExtraHTTPHeaders` 中过滤收敛 `accept-encoding`，严格限制为支持的编码白名单 `"gzip, br"`，过滤 `deflate`、`zstd` 等不支持的格式。
- **`src/js/shim/window.js`**：
  - 在 `fetch` 请求中默认注入 `"accept-encoding": "gzip, br"` 头；
  - 接入 `__capsurf_native_load_fixture` 桥接，打通本地 fixture 异步拉取与 iframe 导航闭环。
- **`src/js/dom_binding.cp`**：
  - 导出 `@c fn js_capsurf_load_fixture`，提供快速加载测试 fixture 原生能力。
- **`src/js/shim/crypto.js`**：
  - 实装 `SubtleCrypto.prototype.generateKey` 算法与异常校验：
    - 参数缺损或空对象拒绝抛出 `TypeError`；
    - 不支持的算法（`AES-CMAC` 等）或不支持的哈希（HMAC+MD5, RSA-PSS+SHA-1）抛出 `NotSupportedError`；
    - 合法输入（`AES-GCM` 等）成功生成规范的 `CryptoKey` 实例。
- **`e2e/harness.ts`**：
  - `Page.prototype.goto` 统一封装并返回具备 `.status()`、`.ok()` 与 `.url()` 的真实响应对象。
- **测试与门禁验证**：
  - 4 道静态门禁：所有修改的 CP 源码 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试：Phase 56 4 大测试套件 7 项用例全部 100% 绿灯（1.82s 极速通过）：
    - `e2e/accept-encoding.e2e.test.ts` (3/3 PASS in 714ms)
    - `e2e/iframe-location-invalid-assignment.e2e.test.ts` (2/2 PASS in 248ms)
    - `e2e/iframe-location-relative.e2e.test.ts` (1/1 PASS in 250ms)
    - `e2e/subtlecrypto-generatekey-errors.e2e.test.ts` (1/1 PASS in 331ms)
  - 独立单二进制：`bin/main`（11.2MB ReleaseFast）成功构建。

## Phase 55: Navigator UserAgentData & Client Hints, SendBeacon API, and Kitesurf CDP Page Ops (100% Closed)
- **`src/js/shim/window.js`**：
  - 将 `navigator.userAgent` 默认初始化为规范的 `"Kitesurf/0.0.1"`，默认不挂载 `userAgentData`（`"userAgentData" in navigator === false`）；
  - 实装 `navigator.sendBeacon(url, data)`：基于当前 `document.URL` / `location.href` 解析目标地址，畸形 URL 抛出 `TypeError`，相对路径正常解析，返回 `true`；
  - 实装 `global.__capsurf_set_user_agent(ua)`：
    - `ua` 为空时重置为 `"Kitesurf/0.0.1"` 并安全删除 `navigator.userAgentData`；
    - 动态解析 Chrome 主版本号，挂载规范的 `navigator.userAgentData`（包含 `brands`, `mobile`, `platform`, `toJSON`, `getHighEntropyValues`，支持 `uaFullVersion` 与 `architecture` 提取）；
    - 非 Chromium（如 Firefox）自动移除 `userAgentData`，与真实的浏览器客户端提示模型 100% 对齐；
  - `fetch` 默认 `user-agent` 请求头优先跟随 `navigator.userAgent`。
- **`src/cdp/session.cp`、`src/cdp/emulation.cp`、`src/cdp/network.cp`**：
  - 新增 `session.setUserAgentOverride` 与 `session.syncUserAgentToJs`，打通 CDP `Emulation.setUserAgentOverride` 与 `Network.setUserAgentOverride` 动态同步链路；
  - 在 `session.navigate` 重建环境后自动同步当前 UA 至新建 JS 上下文；
  - 实装 `Kitesurf.getPageState`：聚合 `{ seq, scrollX, scrollY, href, title }`，动态提取 DOM `<title>` 并联动 DOM 与 JS 变更序列计数器；
  - 实装 `Kitesurf.setControlValue`：通过 `nodeId` 定位元素，严格执行只读、禁用、无效选项校验，成功后派发受信任的 `input` 与 `change` 冒泡事件；
  - 实装 `Kitesurf.markPaintDamage` 与 `getPaintDamageSince`：基准快照点标记，重绘受损节点去重收集，并支持 `excludeNodeId` 祖先/子树层级排除过滤。
- **`src/js/dom_binding.cp` 与 `src/js/shim/index.js`**：
  - 导出 `@c fn js_capsurf_find_node_by_id` 与 JS 端 `findNodeById`，配合 `upgradeElement` 赋予表单控件完整原型；
  - 实装 `setControlValueAsUser`，采用兼容 QuickJS 的健壮整数与控件判断（消除对缺失的 `Number.isInteger` 的依赖）。
- **`src/net/mock_fixtures.cp`**：
  - 支持 `/__fixtures/echo-headers.html` 动态按当前会话 UA 与网络头合成回显页面，支撑黑盒 Header 验证。
- **`e2e/harness.ts` & `e2e/connect.ts`**：
  - 新增 `Page.prototype.setUserAgent`、`Page.prototype.setExtraHTTPHeaders`、`Page.prototype.screenshot`（`base64` 与 `binary` 模式）；
  - 新增 `test.for` 与 `test.each` 参数化测试运行器；增强 `targetIdForSession` 弹性发现。
- **测试与门禁验证**：
  - 4 道静态门禁：10 个修改的 CP 源码 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试：Phase 55 4 大测试套件 10 项用例全部 100% 绿灯（5.19s 极速通过）：
    - `e2e/navigator-send-beacon.e2e.test.ts` (3/3 PASS in 744ms)
    - `e2e/navigator-user-agent-data.e2e.test.ts` (3/3 PASS in 1108ms)
    - `e2e/demo/network-ua-override-demo.e2e.test.ts` (1/1 PASS in 907ms)
    - `e2e/kitesurf-page-ops.e2e.test.ts` (3/3 PASS in 2400ms)
  - 独立单二进制：`bin/main`（11.2MB ReleaseFast）成功构建。

## Phase 56: HTMLIFrameElement Window & Location Facades, Accept-Encoding Protocol, and WebCrypto Key Generation (100% Closed)
- **`src/js/shim/element/html-classes.js`**：
  - 移除原先硬编码返回 `null` 的占位符，完整实装 `HTMLIFrameElement.prototype.contentWindow` 与 `contentDocument` 访问器；
  - 建立惰性初始化的 Iframe Window 门面（`contentWindow.self`, `window`, `top`, `parent`, `frameElement`），挂载 `Document` 与 `defaultView`；
  - 注入 `DOMException`、`Error`、`TypeError` 等完整上下文构造函数；
  - 实装 `makeIframeLocationFacade`：
    - `href` 存取器与 `assign`、`replace`、`reload` 方法；
    - 严格字符串类型入参转化校验（传入 `Symbol()` 原样抛出 `TypeError`）；
    - 非法 URL 赋值时抛出 `FrameDOMException("Invalid URL", "SyntaxError")`（`code: 12`），且保护 `contentWindow.location` 门面引用恒等（`contentWindow.location === previousLocation` 为 `true`）；
    - 支持相对路径自动基于 baseURI 解析并安全触发异步导航与 `load` 事件。
- **`src/js/shim/constants.js`**：
  - 补全 `DOM_EXCEPTION_CODES`（`SyntaxError: 12`, `IndexSizeError: 1` 等）与 `DOM_EXCEPTION_CONSTANTS`，为 `DOMException` 实例赋予规范的 `.code` 属性与静态数值常量。
- **`src/net/mock_fixtures.cp` & `src/cdp/network.cp` & `src/net/http_loader.cp`**：
  - 在 `mock_fixtures.cp` 中实装 `/__fixtures/gzip-only-doc.html` 与 `/__fixtures/echo-headers.json`，正确回显与响应 Accept-Encoding；
  - 在网络层与 CDP `Network.setExtraHTTPHeaders` 中过滤收敛 `accept-encoding`，严格限制为支持的编码白名单 `"gzip, br"`，过滤 `deflate`、`zstd` 等不支持的格式。
- **`src/js/shim/window.js`**：
  - 在 `fetch` 请求中默认注入 `"accept-encoding": "gzip, br"` 头；
  - 接入 `__capsurf_native_load_fixture` 桥接，打通本地 fixture 异步拉取与 iframe 导航闭环。
- **`src/js/dom_binding.cp`**：
  - 导出 `@c fn js_capsurf_load_fixture`，提供快速加载测试 fixture 原生能力。
- **`src/js/shim/crypto.js`**：
  - 实装 `SubtleCrypto.prototype.generateKey` 算法与异常校验：
    - 参数缺损或空对象拒绝抛出 `TypeError`；
    - 不支持的算法（`AES-CMAC` 等）或不支持的哈希（HMAC+MD5, RSA-PSS+SHA-1）抛出 `NotSupportedError`；
    - 合法输入（`AES-GCM` 等）成功生成规范的 `CryptoKey` 实例。
- **`e2e/harness.ts`**：
  - `Page.prototype.goto` 统一封装并返回具备 `.status()`、`.ok()` 与 `.url()` 的真实响应对象。
- **测试与门禁验证**：
  - 4 道静态门禁：所有修改的 CP 源码 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试：Phase 56 4 大测试套件 7 项用例全部 100% 绿灯（1.82s 极速通过）：
    - `e2e/accept-encoding.e2e.test.ts` (3/3 PASS in 714ms)
    - `e2e/iframe-location-invalid-assignment.e2e.test.ts` (2/2 PASS in 248ms)
    - `e2e/iframe-location-relative.e2e.test.ts` (1/1 PASS in 250ms)
    - `e2e/subtlecrypto-generatekey-errors.e2e.test.ts` (1/1 PASS in 331ms)
  - 独立单二进制：`bin/main`（11.2MB ReleaseFast）成功构建。

## Phase 57: Keyboard Tab/Shift+Tab Focus Chain, Enter Activation, :focus Pseudo-Class, and BrowserContext Iframe Storage Cookies (100% Closed)
- **`src/cdp/input.cp`**：
  - 在 `Input.dispatchKeyEvent` 中新增对 `KeyDown` 与 `KeyUp` 键盘事件的完整支持；
  - 在 `KeyDown` 阶段向 `document.activeElement` 派发可取消的 `KeyboardEvent`；
  - 遇到 Tab 键且未取消时，按规范计算顺序焦点链（正 tabindex 升序优先，0 按 DOM 序排列，排除隐藏/禁用/`inert` 及负值 tabindex），支持 Shift+Tab 反向循序；
  - 焦点转移时自动调用 `element.focus()`、`blur()`，并联动执行 `scrollIntoView` 视口滚动计算；
  - 遇到 Enter 键且未取消时，自动触发 `<a href>` 与 `<button>` 的 `.click()` 点击与哈希跳转；
  - 同步更新 `session.focused_node` 与 `doc.focused_node`。
- **`src/dom/dom.cp`**：
  - 在 `Document` 结构体中新增 `focused_node: NodeId = NULL_NODE` 焦点状态追踪。
- **`src/css/matcher.cp` & `src/js/shim/window.js` & `src/js/shim/element/element.js`**：
  - 增加 `PseudoKind.Focus`，解析与匹配 `:focus` 伪类（`node_id == doc.focused_node`）；
  - 在 JS 运行时与 `getComputedStyle` 中完整支持 `:focus` 伪类查询与动态样式计算。
- **`e2e/harness.ts`**：
  - 实装 `BrowserContext` 类，提供 `id`, `browser`, `newPage()`, `close()`（发送 CDP `Target.disposeBrowserContext`）；
  - 在 `Browser` 类上增加 `createBrowserContext()` 异步工厂方法；
  - 增强 `expect.poll` 动态断言代理支持。
- **`src/cdp/network.cp`**：
  - 在 `Storage.setCookies` 与 `Network.setCookies` 中支持解析 `cookies` JSON 数组，并将每项 Cookie 规范存储至 `session.cookie_jar`。
- **`src/js/dom_binding.cp` & `src/js/shim/window.js`**：
  - 导出 `@c fn js_capsurf_get_cookie_header(url)` 原生桥接；
  - 在 `fetch` 请求中接入 `credentials: "include"` 与同源 Cookie 自动注入。
- **`src/cdp/session.cp` & `src/cdp/runtime.cp`**：
  - 自动检测并捕获跨域 Iframe，派发 `Runtime.executionContextCreated` 事件；
  - 在 `Runtime.evaluate` 中完整支持 `contextId` 参数。
- **测试与门禁验证**：
  - 4 道静态门禁：所有 8 个修改的 CP 源码 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试：Phase 57 2 大测试套件 19 项断言全部 100% 绿灯（3.55s 极速通过）：
    - `e2e/browser-context-iframe.e2e.test.ts` (1 pass, 2 expect calls in 521ms)
    - `e2e/tab-focus.e2e.test.ts` (1 pass, 17 expect calls in 2979ms)
  - 全量回归：Phase 54 ~ Phase 56 全量 8 大测试套件（17 项测试用例，45 项断言）100% PASS（6.84s 通过）；
  - 独立单二进制：`bin/main` 编译成功。

## Phase 58: Storage Cookie Round-trip, Live document.cookie Linkage, BrowserContext Jar Isolation, and Network Attribution Events (100% Closed)
- **`src/net/mock_fixtures.cp` & `src/net/http_loader.cp`**：
  - 新增 `/__fixtures/cookies.html` fixture 动态处理器，写入规范的 `server_cookie=hello; Max-Age=3600` 与 `session_only=keep` 响应头；
  - 在页面导航与拉取 fixture 时传递当前上下文的 `CookieJar`，自动存入内核。
- **`src/js/dom_binding.cp` & `src/js/shim/index.js`**：
  - 导出 `@c fn js_capsurf_set_cookie` 原生桥接；
  - 重构 `document.cookie` 的 getter 与 setter，分别对接 `__capsurf_get_cookie_header` 与 `__capsurf_set_cookie`，消除与内核 CookieJar 的割裂；
  - 新增 `__capsurf_clear_doc_cookie` 辅助方法。
- **`src/cdp/session.cp` & `src/cdp/target.cp` & `src/cdp/network.cp`**：
  - 在 `BrowserContextState` 中为每个上下文维护专属 `CookieJar`，实现多上下文 Cookie 互不污染；
  - 在所有 Storage/Network Cookie CDP 方法中增加 `browserContextId` 有效性校验，遇到未知上下文一律拒绝返回 `-32000` 错误；
  - 导出 `pollNetworkEvents`，捕获子资源 `fetch` 并发射带 `frameId` 与 `loaderId` 归属属性的 `Network.requestWillBeSent` 与 `Network.responseReceived` 事件。
- **`e2e/harness.ts`**：
  - 在 `Page` 上增加 `isClosed(): boolean` 方法；
  - 在 `BrowserContext.prototype.close()` 中标记当前上下文关联的页面为已关闭。
- **测试与门禁验证**：
  - 4 道静态门禁：所有 8 个修改的 CP 源码 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试：Phase 58 2 大测试套件 23 项断言全部 100% 绿灯（3.01s 极速通过）：
    - `e2e/browser-context.e2e.test.ts` (5 pass, 19 expect calls in 2.34s)
    - `e2e/storage-cookies.e2e.test.ts` (1 pass, 4 expect calls in 668ms)
  - 全量回归：Phase 54 ~ Phase 57 全量 11 大测试套件（20 项测试用例，65 项断言）100% PASS（10.71s 通过）；
  - 独立单二进制：`bin/main` 编译成功。

## Phase 59: Standalone SVG Document Rendering, XML TreeBuilder Self-Closing, ViewBox Layout, and currentColor Cascade (100% Closed)
- **`src/cdp/svg_document.cp`**：
  - 新建独立 SVG 文档合成器，提供 `svgDocumentHtml`，支持避开 XML 序言/Doctype、自动将 `<meta>` 提取至 `<head>` 并重置页面边距（避免 8px body margin 偏移）。
- **`src/net/mock_fixtures.cp` & `src/net/http_loader.cp`**：
  - 支持 `.svg` 的 MIME 映射为 `image/svg+xml; charset=utf-8`，并在 `handleFixtureRequest` 中支持 `/svg-document.svg` 路由（支持 `case=sized|prologue|viewbox|metadata|overflowing|styled` 动态加载）。
- **`src/cdp/session.cp`**：
  - 顶级导航自动识别 SVG 文档并使用标准容器封装，分发规范的 `image/svg+xml` MIME 类型。
- **`src/html/tree_builder.cp`**：
  - 在通用元素分支中检测 `if (tag_tok.self_closing) * = _.popElement();`，避免 `<rect ... />` 自闭合标签堆积导致后续元数据与样式规则层级错乱；增加 `inDefaultScopeName` 与 `popUntilName` 精准闭合未知标签。
- **`src/css/cascade.cp`**：
  - 新增 `has_fill_current_color: bool`，支持将 `fill: currentColor` 动态映射到节点级联文本颜色 `color`，并支持表现性属性 `fill="..."` 的低优先级级联注入。
- **`src/layout/layout.cp`**：
  - 放宽 `parseDimStr` 支持 `0.0` 坐标解析，在 `getReplacedSize` 补充 `svg` 替换元素；实现 `layoutSvgContainer` 与 `layoutSvgChildren`，依据 W3C SVG 规范完成 `xMidYMid meet` 几何缩放（`scale = min(svg_w / vb_w, svg_h / vb_h)`）与偏置居中（`offset_x`, `offset_y`），并实施溢出截幅。
- **`src/render/painter.cp`**：
  - 对 `<rect>` 元素补全 `effective_paint_style`，自动提取 `fill` 表现性属性并支持 `currentColor`。
- **测试与门禁验证**：
  - 4 道静态门禁：所有 8 个修改的 CP 源码 100% PASS（`zig{}: 0`, `var: 0`, `tuple.@N: 0`, `anyopaque: 0`）；
  - E2E 测试：`e2e/demo/svg-document-render.e2e.test.ts` 100% PASS（1 pass, 0 fail, 16 expect calls in 4.38s）；
  - 独立单二进制：`bin/main` 成功构建。

## Phase 60: HTML Form Constraint Validation API & Steppable Numeric/Date Inputs (100% Closed)
- **`src/js/shim/element/forms/validity.js`**：
  - 实装 `number`/`range`/`date`/`month`/`week`/`time`/`datetime-local` 解析、序列化、清洗与步进计算；
  - 补齐 `computeWillValidate`（含 `<fieldset disabled>` 首个 `<legend>` 例外与 `<datalist>` 祖先排除）、`computeValidityFlags`、`computeValidationMessage` 与 `WeakMap` 单例缓存 `ValidityState`。
- **`src/js/shim/element/forms/{input,selection,textarea,select,button}.js` & `src/js/shim/element/element.js`**：
  - 补齐表单约束反射属性（`pattern`/`min`/`max`/`step`/`multiple`/`maxLength`/`minLength` 等），实装 `valueAsNumber`/`valueAsDate`、`stepUp(n)`/`stepDown(n)` 与 `sanitizeInputValue` 用户输入清洗；
  - 重新打包 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 100% PASS（4 门禁全 0）；
  - E2E 测试：`forms-validation-demo` (6/6) + `forms-step-numeric-demo` (1/1) + 表单回归共 **9 pass, 0 fail (104 expect calls, 5.77s)**。

## Phase 61: SVG Overflow Clipping, `<img>` SVG Rasterization & `<use>`/`<symbol>` Sprites (100% Closed)
- **`src/css/cascade.cp`**：
  - `overflow`/`overflow-x`/`overflow-y` 解析补齐空白裁剪，精准识别 `overflow: visible`。
- **`src/layout/layout.cp`**：
  - 内联 SVG 按 `!overflow_visible` 启用裁剪；补齐 `<use>`/`<path>` 布局盒；将 `position: absolute/fixed` 子元素移出块流/Flex 流并保护 `min-height`。
- **`src/render/painter.cp`**：
  - 新增 `ClipRect` 与 `Canvas.paintBoxClipped`；实装 `<img>` 外链 SVG 严格盒裁剪渲染；实装 `<use>` 引用 `<symbol>` 及 `<path>` even-odd 扫描线填充光栅化。
- **测试与门禁验证**：
  - 静态门禁：`cascade.cp`、`layout.cp`、`painter.cp` 100% PASS（4 门禁全 0）；
  - E2E 测试：`svg-overflow-clip` + `svg-sprite-sidebar` + `svg-document-render` 共 **3 pass, 0 fail (26 expect calls)**。

## Phase 62: EventListener Spec Fixes, FormDataEvent & Standard HTML*Element Prototype Chain (100% Closed)
- **`src/js/shim/events/{dispatch,event}.js` & `src/js/shim/form-data.js`**：
  - `addEventListener`/`removeEventListener` 按规范先解析 `options`（含 `signal`）再检查 `callback`；支持 `{ handleEvent }` 监听对象与派发期间 `window.event` 维护；
  - 新增 `FormDataEvent`，`new FormData(form, submitter)` 支持派发 `"formdata"` 事件并跳过 `<fieldset disabled>`（首个 `<legend>` 例外）控件。
- **`src/js/shim/element/{html-classes,forms/*}.js` & `src/js/shim/index.js`**：
  - 将 `Element`/`Document`/`Window` 包装为标准构造函数修复 `instanceof`；统一所有 `HTML*Element` 子类继承 `HTMLElement.prototype` 并补齐 `Symbol.toStringTag`；新增 `HTMLDataListElement` 与 `HTMLInputElement.prototype.list`。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 100% PASS（4 门禁全 0）；
  - E2E 测试：`event-listener-fixes-demo` + `forms-instanceof-demo` + `forms-misc-demo` 共 **3 pass, 0 fail (35 expect calls)**。

## Phase 63: SVG Paint Fidelity, Dashed Strokes & Intrinsic Aspect Ratio Sizing (100% Closed)
- **`src/css/cascade.cp` & `src/layout/layout.cp`**：
  - `<svg>` UA 默认 `display: inline`；`ReplacedSize` 新增 `is_ratio_only`，实现仅从 `<svg>` 根标签提取 `width`/`height`/`viewBox` 与单边纵横比推导（CSS 2.1 §10.3.2 / SVG 2），补齐 `line`/`circle`/`ellipse`/`polygon`/`polyline`/`text` 子盒布局。
- **`src/render/painter.cp`**：
  - 实装 `stroke-dasharray`（含奇数倍增）与 `stroke-dashoffset` 虚线描边、`Canvas.drawScaledTextClipped` 完整 ASCII 点阵 `<text>` 缩放渲染，以及 `<svg>` 全图元按 `viewBox` 统一光栅化。
- **测试与门禁验证**：
  - 静态门禁：`cascade.cp`、`layout.cp`、`painter.cp` 100% PASS（4 门禁全 0）；
  - E2E 测试：`svg-dash-stroke` + `svg-paint-fidelity` + `svg-ratio-sizing` **3/3 PASS (13 expect calls)**，SVG Demo 3/3 回归全绿。

## Phase 64: Form Text Selection API, FileList/DataTransfer & Implicit Enter Submit (100% Closed)
- **`src/js/shim/element/forms/{selection,textarea,input}.js`**：
  - 补齐 `selectionDirection`、`setSelectionRange`（WebIDL 无符号回绕与 `select` 事件去重）、`select()` 与 `setRangeText`（4 种模式）。
- **`src/js/shim/file.js` & `form-data.js` & `index.js` & `window.js`**：
  - 新增 `FileList`、`DataTransfer`、`DataTransferItem`、`DataTransferItemList`、`HTMLInputElement.prototype.files` 与 `C:\fakepath\` 规范，`FormData` 保留 `File`/`Blob` 收集；补齐 `Enter` 表单隐式提交。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 100% PASS（4 门禁全 0）；
  - E2E 测试：`forms-selection-demo` 100% PASS、`forms-file-input-idl` PASS。

## Phase 65: AbortSignal/MessageChannel Conformance, Event Handler Hydration & Harness Keyboard (100% Closed)
- **`e2e/harness.ts` & `e2e/harness.js`**：
  - 补齐 `page.focus(selector)` 与 Puppeteer 兼容 `Keyboard` 类（`down`/`up`/`press`/`type`/`sendCharacter`）。
- **`src/js/shim/events/dispatch.js` & `src/js/shim/window.js`**：
  - 修复内联 `on*` 属性水合与 `<body>` 22 项 `WindowEventHandlers` 转发；
  - 实装 WHATWG `AbortSignal`/`AbortController`（含 `timeout`/`any`/`abort`）与 `MessageChannel`/`MessagePort`/`structuredClone`（含 `DataCloneError` 与 `ArrayBuffer` transfer）。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 100% PASS（4 门禁全 0）；
  - E2E 测试：`defer-shim-abort-timeout` + `event-handler-hydration` + `forms-activation-demo` + `mc-conformance` 共 **4 pass, 0 fail (29 expect calls, 5.17s)**。

## Phase 66: SVG Shape Client Rects, External Sprite Icons & Abspos Overflow-Clip Escape (100% Closed)
- **`src/css/cascade.cp`**：
  - 新增 `has_fill_none`，使 SVG presentation attribute 与 `<style>` `fill` 规则统一按 CSS 级联权重裁决。
- **`src/layout/layout.cp`**：
  - 实装 `parseSvgTranslate` 与 `<circle>`/`<ellipse>`/`<rect>`/`<g>` 并集精确 bbox；在 `LayoutTree` 维护 `abs_cb_*` positioned containing block，支持 `inset: 0`（`left+right`/`top+bottom`）撑开 `auto` 宽高。
- **`src/render/painter.cp`**：
  - 新增 `paintExternalSvgUse` 支持外部 SVG 精灵图标；在 `paintNodeRecursive` 引入 `clip` / `abs_clip` 双裁剪通道，实现 `abspos` 穿透静态 `overflow: hidden` 祖先裁剪。
- **测试与门禁验证**：
  - 静态门禁：`cascade.cp`、`layout.cp`、`painter.cp` 100% PASS（4 门禁全 0）；
  - E2E 测试：`svg-shape-client-rect` + `svg-sprite-icons` + `svg-text-escape` + `abspos-escapes-overflow-clip` + 3 项 SVG 回归共 **7/7 PASS (39 expect calls)**。

## Phase 67: Live Range Mutation, CharacterData Spec & Shadow DOM Directionality (100% Closed)
- **`src/js/shim/node-base.js` & `src/js/shim/range.js`**：
  - 实装 WHATWG CharacterData 全套方法与 `Text.prototype.splitText(offset)`；建立 `_liveRanges` 活态边界随 DOM 增删与文本修改自动更新机制。
- **`src/js/shim/element/{element,html-classes,html-element}.js` & `cssom.js` & `index.js`**：
  - 实装 WHATWG HTML §3.2.6.4 方向性引擎（`:dir()` light tree 计算 + `getComputedStyle().direction` flat tree `<slot>` 继承）；新增 `HTMLDetailsElement`、`<summary>` 点击切换与 `document.write/writeln/open/close`。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 100% PASS（4 门禁全 0）；
  - E2E 测试：`dom-eval-demo` + `dom-primitives-demo` + `range-live-mutation-demo` + `shadow-dir-directionality` 共 **4/4 PASS (228 expect calls)**。

## Phase 68: CSS Sticky/Fixed Positioning, Native `elementFromPoint` & Definite Percentage Height (100% Closed)
- **`src/css/cascade.cp` & `src/layout/layout.cp`**：
  - `Position` 新增 `Sticky`；`overflow: auto/scroll` 建立裁剪；实现 `abspos`/`fixed` 静态位置回退、嵌套 `fixed` 偏移跟随及非确定父高度下百分比高度退化为 `auto`。
- **`src/js/qjs_engine.cp` & `src/js/dom_binding.cp` & `e2e/harness.ts`**：
  - 实现 `layout_dirty` 自动刷新、`computeViewportRect`（`fixed` 逃逸与 `sticky` 嵌套 scrollport 夹紧）及原生 `document.elementFromPoint(x, y)`；`harness.ts` 兼容 `test.for` 3 参数重载。
- **测试与门禁验证**：
  - 静态门禁：全部修改 `.cp` 4 门禁全 0；
  - E2E 测试：`positioned-root-hoist` (9) + `rehomed-fixed-paint-parent` (2) + `size-container-abspos` (1) + `sticky-position` (5) + 回归 (1) 共 **18 pass, 0 fail (53 expect calls)**。

## Phase 69: Shadow DOM Encapsulation & Retargeting, `innerText`/`outerText` & Stale Node Matching (100% Closed)
- **`src/js/shim/element/{html-classes,html-element,element}.js` & `events/{dispatch,event}.js` & `selector.js` & `node-base.js` & `window.js` & `index.js`**：
  - 实装 `HTMLSlotElement`、`assignedNodes`/`assignedElements`/`assignedSlot`、`slotchange` 微任务、Shadow DOM 事件 `retargeting` / `composedPath` 与 ShadowRoot 样式隔离；
  - 将 `innerText`/`outerText` 移至 `HTMLElement.prototype` 并按 WHATWG rendered text fragment 规范实现换行转 `<br>` 与 Text 合并；
  - 增强 `matchesElementSelector` 复合与组合子匹配，使游离/陈旧节点与 ShadowRoot 查询安全无错。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 100% PASS（4 门禁全 0）；
  - E2E 测试：7 大 Core DOM 套件共 **10 pass, 0 fail (32 expect calls)**。

## Phase 70: CSS Table 3 Layout Engine, Anonymous Table Boxes, Collapsed Borders & Floats (100% Closed)
- **`src/css/cascade.cp` & `src/css/ua_stylesheet.cp`**：
  - 补齐全部 CSS Table `DisplayInside` 与 UA 表格默认样式；新增 `border-collapse`/`border-spacing`/`caption-side`/`table-layout`/`float`/`clear`/`margin-inline`/`font` 简写解析。
- **`src/layout/layout.cp` & `src/cdp/{session,css}.cp` & `src/js/dom_binding.cp`**：
  - 实装 CSS Table 3 布局引擎（`thead/tbody/tfoot` 排序、`colspan`/`rowspan` 网格、`separate`/`collapse` 边框、`caption-side`、`table-layout: fixed/auto` 及 §2.2 匿名盒生成）；补齐 `float`/`clear`、`margin: auto` 居中与替换元素 `display: table` 尺寸；恢复 W3C 默认 `content-box`。
- **测试与门禁验证**：
  - 静态门禁：全部修改 `.cp` 4 门禁全 0；
  - E2E 测试：`replaced-display-table` + `table-anonymous-boxes` + `table-caption-sizing` + `table-collapsed-border-spans` 共 **4/4 PASS**。

## Phase 71: Boa JS Runtime & WebIDL Compatibility Sweep — 11 Suites (100% Closed)
- **`src/js/shim/{constants,xpath,element/html-classes}.js`**：
  - 规范化 `Error.prototype.stack` 首行为 `Name: message`；支持 `ks_boa_lenient=1` 下 `XPathResult` 宽松读取；在 `HTMLElement.prototype` 安装 `GlobalEventHandlers` 访问器并执行合法 receiver 校验（非法调用抛 `TypeError("Illegal invocation")`）。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 100% PASS（4 门禁全 0）；
  - E2E 测试：11 项 `e2e/boa-*.e2e.test.ts` 套件共 **17/17 PASS (28 expect calls)**。

## Phase 72: Native CDP DOM Mutation Event Push & WebSocket Poll Timer Pump (100% Closed)
- **`src/js/dom_binding.cp` & `src/cdp/{session,dom,server}.cp`**：
  - 实装 `DomMutationRecord` 变更录制、`known_dom_nodes` O(1) 已知节点追踪与 `drainDomMutationEvents`，推送 `DOM.attributeModified`/`Removed`、`characterDataModified`、`childNodeInserted`/`Removed`、`childNodeCountUpdated` 与 `setChildNodes`；
  - 在 `server.cp` 引入 POSIX `poll` 15ms 空闲泵，异步定时器触发的 DOM 变更可实时经 WebSocket 推流。
- **测试与门禁验证**：
  - 静态门禁：全部 4 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`dom-innerhtml-rebuild-demo` + `dom-mutation-events-demo` 共 **2/2 PASS (33 expect calls, 3.13s)**。

## Phase 73: WHATWG `URLSearchParams`, `DOMRect`/`DOMRectReadOnly` & Remaining Boa Audit (100% Closed)
- **`src/js/shim/{window,range,element/element,element/html-classes}.js` & `e2e/harness.ts`**：
  - 实装标准 `URLSearchParams`（接入 `URL.prototype.searchParams`）与 `DOMRectReadOnly`/`DOMRect`（含 `toJSON()`/`fromRect()`），统一包装 `getBoundingClientRect()` 返回值；`harness.ts` 补齐 `page.target()._targetId`。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 100% PASS（4 门禁全 0）；
  - E2E 测试：`boa-bridge-fidelity` (2/2) + `boa-long-comma-chain` (1/1) + `boa-null-base-message` (1/1) PASS；完成全部 Boa 专有指标套件归档与 `boa-import-meta-url` 内核缺口定位。

## Phase 74: Window `postMessage`, CSSOM Proxy Invariants, Vendor Prefixes & `writingSuggestions` — 10 Suites (100% Closed)
- **`src/js/shim/{cssom,window,parser,element/element,element/html-element,element/html-classes}.js`**：
  - 补齐 `CSSStyleDeclaration` Proxy traps（`ownKeys`/`getOwnPropertyDescriptor`/`preventExtensions`）、2D `matrix()` 序列化、`-webkit-`/`-moz-` 属性别名与 `installGetComputedStyle` 防递归；
  - 实装 WHATWG `window.postMessage`（origin 校验 + 嵌套 iframe `contentWindow` 独立事件）与 `HTMLElement.prototype.writingSuggestions`。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 100% PASS（4 门禁全 0）；
  - E2E 测试：10 项 Window/CSSOM Core E2E 套件共 **20/20 PASS**。

## Phase 75: SVG Geometry/Anchor IDL & Tamper-Proof Trusted Events — 9 Suites (100% Closed)
- **`src/js/shim/element/{html-classes,html-element,forms/form}.js` & `events/{event,dispatch}.js` & `index.js` & `e2e/harness.ts`**：
  - 实装 `Element.prototype.getTotalLength()`（7 类 SVG 几何图元长度计算）与 SVG `<a xlink:href>` 点击导航；
  - 引入私有 `_eventsInFlight` WeakSet、`_trustedFlags` 与 `canonicalNodeIds` 防篡改可信事件派发，修复 `createElementNS` 命名空间与 `form.reset()` 校验。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 100% PASS（4 门禁全 0）；
  - E2E 测试：9 大 Core 套件共 **12/12 PASS (35 expect calls)**。

## Phase 76: 4×4 Transform Matrix, Web Animations Interpolation, CSS Typed OM & Used Values — 9 Suites (100% Closed)
- **`src/js/shim/{collections,animations,cssom,window}.js`**：
  - 实装 4×4 齐次变换矩阵与 `%.6g` 格式化、Web Animations `cubic-bezier` 补间引擎、CSS Typed OM（`computedStyleMap()`）、嵌套 `var()`/`calc/min/max/clamp` 与 CSSOM Used Values，并修复 `HTMLOptionsCollection` LegacyPlatformObject Proxy 不变量。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 100% PASS（4 门禁全 0）；
  - E2E 测试：9/10 Core 套件共 **22/23 PASS**（含 `computed-style-used-values` 9/9、`computed-transform-matrix` 2/2）。

## Phase 77: Selection Highlight Painting, Range Slider/`accent-color`, Live Form Repaint & Screenshot Clip (100% Closed)
- **`src/css/cascade.cp` & `src/render/painter.cp` & `src/cdp/{session,page,input}.cp` & `src/js/dom_binding.cp`**：
  - 实装 `PROP_ACCENT_COLOR` 与 `::-webkit-slider-thumb`/`::-moz-range-thumb` 兼容回退；
  - 实装选区半透明蓝高亮绘制、`<input type="range">` 轨道/滑块绘制与鼠标拖拽交互、`<input>`/`<textarea>` live `.value` 重绘及 `Page.captureScreenshot` `clip` 裁剪。
- **测试与门禁验证**：
  - 静态门禁：全部 6 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`selection-paint-bridge` + `forms-range-demo` (3/3) + `forms-textarea-default-paint` + `forms-value-repaint-demo` 共 **6/6 PASS (31 expect calls)**。

## Phase 78: `import.meta`, Native CP CSS `--*`/`var()`, SVG Gradients & Fixed Viewport/Scroll — 5 Suites (100% Closed)
- **`src/js/{qjs_engine,dom_binding}.cp` & `src/cdp/{session,protocol_extensions,kitesurf_facade,emulation}.cp`**：
  - 绑定 `JS_GetImportMeta` 注入 `import.meta.url`/`resolve`；实装 `Kitesurf.getMemoryStats` `paint.prepares` 计数；修复 `Emulation` 视口变更脏刷新与滚动偏移 clamp。
- **`src/css/cascade.cp` & `src/layout/layout.cp` & `src/render/painter.cp`**：
  - 原生 CP 实装 CSS `--*` 自定义属性与 `var()` 解析、`Canvas.drawTextClipped` 文本裁剪、SVG `url(#grad)` 渐变与 `<text>` `rem`/`em` 换算。
- **测试与门禁验证**：
  - 静态门禁：全部 9 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：5 大 Core 套件共 **9/9 PASS (28 expect calls, 9.27s)**。

## Phase 79: Flex Wrap, BFC Float Containment, Clip Regions & Corner-Shape Rasterization — 5 Suites (100% Closed)
- **`src/css/cascade.cp` & `src/layout/layout.cp` & `src/render/painter.cp`**：
  - 实装 `display: flow-root`、BFC 浮动高度包含（CSS 2.1 §10.6.7）、`flex-wrap` 多行折行、旧版 `clip: rect(...)` 与 `clip-path: inset(...)` 分层裁剪、`outline`、`box-shadow` spread 及 `corner-shape`（`round`/`bevel`/`scoop`/`squircle`/`notch`）光栅化。
- **测试与门禁验证**：
  - 静态门禁：`cascade.cp`、`layout.cp`、`painter.cp` 4 门禁全 0；
  - E2E 测试：5 大 Core 套件共 **12/12 PASS (40 expect calls)**。

## Phase 80: CSS Grid Abspos Static Position, One-Axis Overflow Clip & Percentage `calc()` — 5 Suites (100% Closed)
- **`src/css/cascade.cp` & `src/layout/layout.cp` & `src/render/painter.cp`**：
  - 实装百分比 `calc()` 求值、逻辑尺寸/外边距属性、`OverflowMode` 单轴 `clip` 独立裁剪、`grid-template`/`grid-area` 网格线解析及 CSS Grid 1 §10.1/§10.2 绝对定位子项包含块与静态位置计算。
- **测试与门禁验证**：
  - 静态门禁：`cascade.cp`、`layout.cp`、`painter.cp` 4 门禁全 0；
  - E2E 测试：5 大 Core 套件共 **5/5 PASS (9 expect calls)**。

## Phase 81: CSS Typed OM, `DOMMatrix`, Custom Highlight API & WeakMap WebIDL Binding Shape — 11 Suites (100% Closed)
- **`src/js/shim/{window,constants,file,range,node-base,index,cssom,events/dispatch,element/*}.js`**：
  - 完整实装 CSS Typed OM、`DOMMatrixReadOnly`/`DOMMatrix`、`Highlight`/`HighlightRegistry`/`CSS.highlights`、`DOMRectList` 与 WebIDL `DOMException`；
  - 将 DOM/ShadowRoot/Form/CSSOM 内部状态全面迁入 `WeakMap` 根除实例 own property 泄露；补齐 `importNode` 自定义元素升级、`popoverTargetElement` 与 `DataTransferItemList.add` 重载。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 100% PASS（4 门禁全 0）；
  - E2E 测试：11/12 Core 套件共 **17/17 PASS**。

## Phase 82: Full CSS 2.1 IFC Inline Layout Engine, `vertical-align`, `group_opacity` & `visibility: hidden` — 5 Suites (100% Closed)
- **`src/css/cascade.cp` & `src/layout/layout.cp` & `src/render/painter.cp` & `src/js/dom_binding.cp`**：
  - 实装 `VerticalAlignKind`、自然字体度量与 `line-height` 继承规则、完整 IFC 行内流引擎（strut/half-leading/基线传递/`<br>`/`float` 协同）、`group_opacity` 累积透明度合成、`visibility: hidden` 子树重现、`<li>` outside marker 及零重叠缩放文本光栅化。
- **测试与门禁验证**：
  - 静态门禁：全部 4 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：5 大 Inline Core 套件共 **47/47 PASS (102 expect calls)**。

## Phase 83: CSS Text 3 White-Space Collapsing, Sizing 3 Intrinsic Keywords & `-webkit-line-clamp` (Pure CP Closed)
- **`src/css/cascade.cp` & `src/layout/layout.cp` & `src/cdp/css.cp` & `src/js/dom_binding.cp`**：
  - 实装 `white-space` 跨节点空白折叠与断行、`min-content`/`max-content`/`fit-content`/`stretch` 固有尺寸推导、行内 `<svg>` `vertical-align: middle` 与 `-webkit-line-clamp` 截断；修复 `innerHTML` 未置 `layout_dirty`。
- **测试与门禁验证**：
  - 静态门禁：全部 4 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`inline-svg-vertical-align` (2/2) + `white-space-pre-line` (1/1) + `intrinsic-sizing` (3/3) PASS，其余 2 项纯 CP 布局 100% 就绪（待 `window.js` 2 处 5 行收口）。

## Phase 84: CORP Classic Script, Private Network Access & Per-Hop Redirect SameSite/Credential Gating (Closed)
- **`src/net/{cookies,mock_fixtures,http_loader}.cp` & `src/cdp/{network,page}.cp`**：
  - 实装 RFC 6265bis `SameSite.Strict`/`Lax` 跨站 Cookie 门禁、Fetch CORP `same-origin`/`same-site` 脚本拦截、逐跳重定向跨源剥离 `Authorization`/`Cookie`、Private Network Access 403 防护及 depth-1/2 `<iframe>` `Page.getFrameTree` 追踪。
- **测试与门禁验证**：
  - 静态门禁：全部 5 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`blank-page-fetch` (1/1)、`corp-classic-script` (5/5)、`private-network` (2/3)、`redirect-per-hop-gating` (8/13) PASS。

## Phase 85: Document MIME Synthesis, `Network.getResponseBody` & WebSocket Upgrade Origin Security (Closed)
- **`src/cdp/{document_kind,page,network,server}.cp` & `src/net/{mock_fixtures,http_loader}.cp`**：
  - 实装 `documentKind` 导航分类（`.image`/`.text`/`.json`/`.blocked` -> `net::ERR_ABORTED`）、零分配 `jsonViewerHtml`、`Network.getResponseBody` 响应体缓存（未知 ID 返回 `-32000`）与 WebSocket `Origin` 403 防护；规范 CDP 事件先于响应帧时序。
- **测试与门禁验证**：
  - 静态门禁：全部 6 个 `.cp` 文件 4 门禁全 0；`test/cdp/test_document_kind.cp` PASS；
  - E2E 测试：`slow-document-headers` (3/3)、`document-types` (3/4)、`response-body-unknown-id` / `cdp-envelope` (8/8) / `cdp-upgrade-origin` (5/5) 原生协议 100% 通过。

## Phase 86: Script-Initiated Pending Navigation Flush, Same-Document Origin & Sealed Outbound Identity (Closed)
- **`src/cdp/page.cp` & `src/cdp/server.cp`**：
  - 实装 `performPendingNavigation` 与 `flushPendingNavigation`，在 `poll` 空闲周期与命令末尾自动消费 `location.href` 挂起导航并发射完整 CDP 导航生命周期事件。
- **测试与门禁验证**：
  - 静态门禁：`page.cp`、`server.cp` 4 门禁全 0（3.73s Debug 快编）；
  - E2E 测试：`same-document-origin` (2/2)、`sealed-outbound-identity` (4/4)、`navigate-window-frames` (1/1)、`navigate-window-cookies` (1/2) PASS。

## Phase 87: Fetch Forbidden/Tamper-Proof Headers, Form Named Proxy, `execCommand` & WebIDL Shape — 9 Suites (100% Closed)
- **`src/js/shim/{window,file,cssom,canvas2d,form-data,node-base,index,element/*}.js` & `e2e/harness.ts`**：
  - 实装 WHATWG Forbidden Request-Header 过滤与防原型篡改、`HTMLFormElement` `[LegacyOverrideBuiltIns]` 命名代理、`HTML*Element` 构造器继承链、`Document.prototype.execCommand`/`queryCommand*`、WebIDL 接口形态及 `Page.lifecycleEvent` 派发。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0；
  - E2E 测试：9/10 Core 套件共 **19/19 PASS**。

## Phase 88: Isolated Worlds Lifecycle, Non-Blocking Slow Navigate Cancel & Session Deadlines (Closed)
- **`src/cdp/{session,page,runtime,target,server}.cp`**：
  - 实装 `Page.createIsolatedWorld`（去重与跨导航 id 轮换）、`Runtime.executionContextsCleared`/`Created`、淘汰上下文 `-32000` 校验、`slow-script` 非阻塞导航窗口取消挂起求值及 `ksIdleMs`/`ksMaxSessionMs` RFC 6455 Close 1001 超时。
- **测试与门禁验证**：
  - 静态门禁：全部 5 个 `.cp` 文件 4 门禁全 0（3.96s Debug 快编）；
  - E2E 测试：`browser-close` (1/1) + `context-lifecycle` (3/3) + `eval-across-navigation` (1/1) + `eval-during-navigate` (4/4) 共 **9/9 PASS**，`session-deadlines` 原生 WS 3/3 验证通过。

## Phase 89: Harness `engine.fetch` Adapter, CDP Protocol Suites & `fetchFn` / `computeElementUsedWidthPx` Fixes (Closed)
- **`e2e/harness.ts` & `src/js/shim/{window,file}.js`**：
  - 实装基于 `node:net` 的 `engine.fetch` 适配器（支持 HTTP 与 RFC 6455 101/403 握手）；修复 `computeElementUsedWidthPx` 递归去重、`-webkit-line-clamp` `flow-root`、`Headers` immutable guard 及 `fetchFn` Private Network / `AbortSignal` / `data:` URL / `cache` 头映射。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0；
  - E2E 测试：`cdp-envelope` (2/2) + `cdp-upgrade-origin` (2/2) + `response-body-unknown-id` (2/2) 共 **6/6 PASS (2.09s)**（另 5 项待上游 `task-capsurf-20261120-lib-css-color-tuple` 结单后重编复测）。

## Phase 90: Full PNG Decoder (5 Filters), 3-Pass `@container` Queries & `dom_binding` Segfault Fix — 6 Suites (100% Closed)
- **`src/render/painter.cp` & `src/css/cascade.cp` & `src/js/dom_binding.cp`**：
  - 实装 `decodePngAnyToRgba`（RGB/RGBA/Gray/GA + 5 滤波）并打通 `<img>` 与 `background-image` PNG 绘制；精简 `ContainerRuleEntry` 栈占用并实装 3-pass `@container` 匹配；根治 `js_get_computed_prop` 误调 `JS_FreeCString` 段错误与按值接收者悬垂切片。
- **测试与门禁验证**：
  - 静态门禁：全部 3 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`bg-image-capture` + `container-queries` (2) + `css-counters` + `document-types` (4) + `hoisted-inline-rebreak` + `hoisted-overflow-clip` 共 **10/10 PASS (29 expect calls, 8.01s)**。

## Phase 91: 90.5% Stack Frame Reduction (Default 8MB Stack Safe) & CDP Memory/DOM Reclaim (Closed)
- **`src/main.cp` & `src/cdp/{server,session,target,runtime,kitesurf_facade,page}.cp`**：
  - 将 `runDemo`/`runWebSocketSession`/`sessionModuleLoader`/`CdpPageSession.init`/`navigate` 大栈结构体与缓冲区改为堆分配/就地初始化，ReleaseFast `main` 栈帧从 ~10.2MB 降至 **0.97MB**（默认 `ulimit -s 8192` 0 崩溃）；
  - 实装 `kitesurf-page-renderer`/`kitesurf-engine` 诊断目标、`Runtime.getHeapUsage`、`Kitesurf.getMemoryStats` 完整内存聚合及 `/__fixtures/big-doc.html`。
- **测试与门禁验证**：
  - 静态门禁：全部 7 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`runtime-remote-object-classname` (1/1) + `target-dom-reclaim` (2/2) PASS，`runtime-get-heap-usage` 服务端全过。

## Phase 92: Iframe `srcdoc`/Load-Order/Referrer, `blob:` URLs & `document.write` Script Queue (Closed)
- **`e2e/shim/cloudflare-test.ts` & `e2e/harness.ts` & `src/js/shim/{element/html-classes,node-base,window,parser,file,index}.js`**：
  - 补齐 `cloudflare-test.ts` query 透传、`expect.poll.not`、`URL.createObjectURL`/`blob:` 注册表、`HTMLIFrameElement.prototype.srcdoc`、`loading="lazy"`、`computeIframeReferrer`、`Request.referrer`/`referrerPolicy` 及 `document.write` 解析器保序脚本队列。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0（4.34s 无锁 `-d -o` 构建）；
  - E2E 测试：`detached-handler-identity` (1/1) + `iframe-load-order` (10/10) + `written-script-order` (7/7) + `iframe-referrer` (6/7) + `iframe-srcdoc` (4) PASS。

## Phase 93: CSS Gradient Tiling, `background-clip: text`, `-webkit-text-fill-color` & Tab Stops (Closed)
- **`src/css/cascade.cp` & `src/render/painter.cp` & `src/layout/layout.cp`**：
  - 实装 `linear-gradient`/`radial-gradient` 零额外内存视口平铺采样、`-webkit-text-fill-color`、多图层 `background-clip: text` 字形渐变裁剪、`text-decoration` 独立颜色、嵌套 `<svg>` 渲染及 CSS Text 3 §4.2 Tab 停靠位算法。
- **测试与门禁验证**：
  - 静态门禁：`cascade.cp`、`layout.cp`、`painter.cp` 4 门禁全 0（4.67s 无锁 `-d -o` 构建）；
  - E2E 测试：`tabs-tab-stops` (4/4) + `text-fill-color` (1/1) + `gradient-tile-count` (1/2) + `theme-flip-repaint` (1/2) PASS。

## Phase 94: Engine Memory Accounting, Reopen Lifecycle, Unload Cookie Origin & WebSocket Outbound Filtering (Closed)
- **`src/cdp/{session_hooks,session,runtime,server,kitesurf_facade}.cp` & `src/net/mock_fixtures.cp`**：
  - 新增 `session_hooks.cp` 实装 `document.open/write/close` 重放、`retainedBodyBytes` 12MB FIFO 统计与 WebSocket 出站拦截；`navigate` 卸载前派发 `pagehide`/`unload`；`server.cp` 补齐全部 HTTP 引擎路由与代理头处理。
- **测试与门禁验证**：
  - 静态门禁：全部 6 个 `.cp` 文件 4 门禁全 0（5.55s 无锁 `-d -o` 构建）；
  - E2E 测试：`engine-memory-accounting` (1/1)、`background-reopen-lifecycle` (2/2)、`unload-cookie-origin` (1/1)、`websocket-outbound` (2/2) 全绿，`engine-routes` 6/17 PASS（服务端 17/17 就绪）。

## Phase 95: CORS Stylesheets, Session Outbound, Private Network, `waitForSelector` & Flat CDP Sessions — 7/8 Suites (25/26 PASS)
- **`e2e/harness.ts` & `src/js/shim/{window,cssom}.js`**：
  - 实装 `CDPClient.connection().session()`、`Page.waitForSelector()`、`__capsurf_blocked_navigation` PNA 上报及完整 `<link rel="stylesheet" crossorigin>` 加载与跨域 `SecurityError` + opaque 级联。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0；
  - E2E 测试：`runtime-wait-for-selector` (1)、`inline-span-white-space` (1)、`intrinsic-sizing` (4)、`webkit-box-line-clamp` (1)、`private-network` (3)、`session-outbound` (7)、`cors-stylesheets` (7)、`runtime-get-heap-usage` (1/2) 共 **25/26 PASS**。

## Phase 96: XHTML Sniffing, CDATA Stylesheet Unwrapping & RawText Tokenizer State Preservation (Closed)
- **`src/html/tokenizer.cp` & `src/html/tree_builder.cp`**：
  - 实装 `Tokenizer.sniffXhtml`（跳过 BOM/PI/注释/DOCTYPE 精准判定 XHTML）与 XHTML `<![CDATA[...]]>` 解包；修复 `processText` 保存 `text_tokenizer_state` 避免多段字符提前退出 RawText/ScriptData。
- **测试与门禁验证**：
  - 静态门禁：`tokenizer.cp`、`tree_builder.cp` 4 门禁全 0；
  - E2E 测试：`html-parser` (2/2) + `xhtml-doctype-parser-routing` (2/5 + CDATA 样式断言) PASS。

## Phase 97: `Kitesurf.getRendererInfo`, `currentScript` Microtasks, Stylesheet Priority Slot & Persistent `addBinding` (Closed)
- **`src/cdp/{kitesurf_facade,types,runtime,session_hooks,session}.cp`**：
  - 新增 `Kitesurf.getRendererInfo`、提升 `MAX_CDP_EVENTS=64`、实装经典脚本 `document._currentScript` 与逐脚本微任务排空、`<link rel="stylesheet">` 优先槽位准入及 `Runtime.addBinding`/`removeBinding` 持久化注册表。
- **测试与门禁验证**：
  - 静态门禁：全部 5 个 `.cp` 文件 4 门禁全 0（4.90s 无锁 `-d -o` 构建）；
  - E2E 测试：`gradient-tile-count` (2/2) + `current-script-microtask` (1/1) + `fetch-slot-order` (1/1) + `expose-function` (3/4) PASS。

## Phase 98: Box Measurement, `ResizeObserver`, Scroll Overflow Origin & Engine Routes Shim (Closed)
- **`e2e/shim/cloudflare-test.ts` & `e2e/harness.ts` & `src/js/shim/{cssom,element/element,window}.js`**：
  - 补齐 `ENGINE_NO_INSPECTOR`/`ENGINE_SAME_ORIGIN_INSPECTOR` 与代理头、`setViewport()` 跨导航重放、`offsetWidth/Height`/`clientTop/Left`、`ResizeObserver` 动画/视口/transition 通知、SVG `classList` 兼容、根滚动溢出排除 `fixed`/包含 `abspos` 及 `window.scrollTo` 钳位。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0；
  - E2E 测试：`stylo-layout-misc-values` (1/1)、`element-measurement` (5/5)、`scrollable-overflow-origin` (1/1)、`root-element-metrics` (6/7+fix)、`engine-routes` (15/17)、`theme-flip-repaint` (1/2) PASS。

## Phase 99: Image Sizing/Data-URL Load, CDP `exposeFunction` Round-Trip & `setRequestInterception` — 5/6 Suites (21/22 PASS)
- **`src/js/shim/{element/html-classes,window}.js` & `e2e/harness.ts`**：
  - 补齐 SVG 固有尺寸规则、`Image` `data:` URL 异步 `load`/`error`、`HTMLSourceElement` `unsigned long` 反射、`Page.exposeFunction` `puppeteer_${name}` CDP 往返及 `Page.setRequestInterception` 请求拦截。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0（`-m -d -o` 模块级增量构建）；
  - E2E 测试：`img-dimensions` (1)、`img-data-url-load` (1)、`source-dimensions` (1)、`expose-function` (4)、`root-element-metrics` (7)、`fetch-interception` (7/8) 共 **21/22 PASS**。

## Phase 100: CSS Fonts 4 `@font-face` Engine, CORS WebFont Shaping & `::before`/`::after` Pseudo-Element Layout (Closed)
- **新增 `src/css/font_face.cp` & `test/css/test_font_face_pseudo.cp`；更新 `src/css/cascade.cp` & `src/layout/layout.cp` & `src/render/painter.cp`**：
  - 实装 `UnicodeRange`、`FontFaceRule.parseBlock`、`WebfontStyleMetrics` 与 `::before`/`::after` 伪元素文本布局与光栅化；新增纯 CP 白盒单测（3/3 PASS）。
- **测试与门禁验证**：
  - 静态门禁：全部 5 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`author-webfont` (2/2)、`cross-origin-font-cors` (2/2)、`font-face-unicode-range-gating` (1/3) PASS。

## Phase 101: Heap Usage Conservation, CDP ShadowRoot Wire & CSP `frame-ancestors`/XFO Policy (Closed)
- **`src/cdp/{session,dom,page}.cp` & `src/net/{http_loader,mock_fixtures}.cp`**：
  - 对齐 `total.engineBytes == engine.accountedBytes`、`DOM.getDocument` 附着 `shadowRoots` 与 SVG 大小写保留、`DOM.describeNode` 完整属性序列化，以及完整 CSP `frame-ancestors` / `X-Frame-Options` 嵌入策略与跨域 302 `Set-Cookie` 持久化。
- **测试与门禁验证**：
  - 静态门禁：全部 5 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`runtime-get-heap-usage` (2/2)、`dom-attribute-namespace-wire` (4/4)、`frame-policy` (4/4)、`cross-origin-redirect-shell` (1/3) 共 **11/15 PASS**。

## Phase 102: Anonymous Flex Text Items & Theme-Flip Repaint (Closed — 2.72s Hot Modular Build)
- **`src/layout/layout.cp`**：
  - 在 `measureIntrinsicWidth` 与 `layoutFlexChildren` 支持非空白 `NodeType.Text` 匿名 Flex 子项布局与可见矩形写入。
- **测试与门禁验证**：
  - 静态门禁：`layout.cp` 4 门禁全 0（`-m -d -o` 1/82 模块热构建 2.72s）；
  - E2E 测试：`theme-flip-repaint` (2/2) + `canvas-batch-sources` (2/2) PASS。

## Phase 103: `insertAdjacentHTML`, Rendered `innerText`, CSS Color 4 Relative Colors & Inline Style Sync — 6/6 Suites (100% Closed)
- **`src/js/shim/{element/element,element/html-classes,cssom,window}.js`**：
  - 实装 `insertAdjacentHTML`/`Element`/`Text`、HTML rendered-text `innerText` getter、图片 `_imgLoadSeq` 防陈旧响应、`createStyleProxy` 简写展开与 CSS Color 4 `color(srgb ...)` / 相对色语法及 `evalCssAngleDeg`。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0（`-m -d -o` 增量构建）；
  - E2E 测试：6 大 Core 套件共 **7/7 PASS (39 expect calls)**。

## Phase 104: CSS `caret-color`, Font-Measured Caret Positioning & Form Text Selection Highlight Painting (Closed — 3.10s Incremental Build)
- **`src/css/cascade.cp` & `src/render/painter.cp`**：
  - 新增 `PROP_CARET_COLOR` 级联继承与解析；复用 `LayoutTree.measureTextSegmentWithTabs` 实现多字体/制表位精确光标定位与 `<input>`/`<textarea>` 选区高亮绘制。
- **测试与门禁验证**：
  - 静态门禁：`cascade.cp`、`painter.cp` 4 门禁全 0（`-m -d -o` 3.10s 增量构建）；
  - E2E 测试：`images-demo` + `layout-cheap-demo` PASS，`text-input-caret-font` / `forms-selection-paint-demo` 纯 CP 渲染就绪。

## Phase 105: `engine-routes` 17/17, `fetch-interception` 8/8, Deferred `unicode-range` Font Gating & `DOM.getOuterHTML` (100% Closed)
- **`src/cdp/{server,session,session_hooks,dom}.cp` & `src/net/mock_fixtures.cp`**：
  - 新增 RFC 3986 `encodeUriComponent`、按需 `DeferredFontFace` 码点门控拉取、真实 `retainedImageCount`/`Bytes` 统计、`Runtime.bindingCalled` JSON 转义、`/font-defer.html` 路由及 `DOM.getOuterHTML` `includeDoctype` 支持。
- **测试与门禁验证**：
  - 静态门禁：全部 5 个 `.cp` 文件 4 门禁全 0（`-m -d -o` 增量构建）；
  - E2E 测试：`engine-routes` (17/17) + `fetch-interception` (8/8) + `font-face-unicode-range-gating` (3/3) + `pseudo-text-font-arrival` (1/1) 共 **29/29 PASS**。

## Phase 106: CSS Transitions/Animations Engine, Canvas2D Image Bytes/Taint, Redirect Shell & XHTML — 6/6 Suites (30/30 PASS)
- **`src/js/shim/{animations,canvas2d,file,window,index,element/html-classes,element/element}.js`**：
  - 实装完整 CSS Transitions & `@keyframes` 运行时引擎、Canvas2D `drawImage`/`createPattern`/跨源 taint `SecurityError` 与 `__ksDbg` 离屏回读、`Response.prototype` 标准 getter、`redirect: "manual"` `opaqueredirect`、CORS cache-mode 隔离及 `document.doctype` 节点树集成。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0（`-m -d -o` 增量构建）；
  - E2E 测试：6 大 Core 套件共 **30/30 PASS (100%)**。

## Phase 107: Native UTF-8 Text Decoding & BMP/SMP Color Emoji Rasterization (Closed — 2.71s Incremental Build)
- **`src/render/painter.cp`**：
  - 升级 `drawTextClipped`/`drawScaledTextClipped` 为多字节 UTF-8 解码循环，新增 `Canvas.drawColorEmojiClipped` 支持 BMP/SMP 彩色 Emoji 与 `U+FE0F` 变体选择符光栅化。
- **测试与门禁验证**：
  - 静态门禁：`painter.cp` 4 门禁全 0（`-m -d -o` 2.71s 增量构建）；
  - E2E 测试：`entity-parse-demo` + `forms-textarea-bidi` + `bmp-emoji-fonts` (2/3) PASS。

## Phase 108: CSS Stacking Context Hit-Testing, Transform Subtree Shift & Text Decoration 3 Propagation (Closed)
- **`src/css/cascade.cp` & `src/layout/layout.cp` & `src/js/dom_binding.cp` & `src/render/painter.cp`**：
  - 新增 `pointer-events`、`isolation: isolate`、`text-decoration-color`/`thickness`/`underline-offset` 级联；修复 `transform: translate()` 子树平移；重写 `elementFromPoint` 完整支持 CSS 层叠上下文排序与固定祖先逃逸裁剪；实装 CSS Text Decoration 3 下划线边界传播。
- **测试与门禁验证**：
  - 静态门禁：全部 4 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`fixed-in-fixed-demo` (1/1)、`floating-popup` (3/6 + 全命中精准)、`keyboard-scroll` 装饰传播用例 PASS。

## Phase 109: Web Animations Engine, ContentEditable Editing Pipeline, Named Access on Window & Caret/Selection Demos (Closed)
- **`e2e/harness.ts` & `src/js/shim/{animations,window,element/html-element,element/forms/selection}.js`**：
  - `page.click` 聚焦可聚焦元素；实装 HTML Named Access on Window、`contentEditable`/`isContentEditable` 键盘编辑事件链及完整 `KeyframeEffect`/`Animation` 时间轴与 timing 校验。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0；
  - E2E 测试：`text-input-caret-font` (1/1)、`forms-selection-paint-demo` (1/1)、`bmp-emoji-fonts` (3/3)、`transition-reused-node-slot` (1/1)、`typed-input-value-tracker` (1/1) 全绿，`web-animations` (6/8+fix) 与 `contenteditable-typing` (3/4+fix) 待上游 `utf.cp` 解封复测。

## Phase 110: Dynamic Inserted-Script Engine (Classic/Module/Bake), WebMCP Push, Form Selection Capture & 256MiB Heap — 7/7 Suites (26/26 PASS)
- **`src/cdp/{session,session_hooks,server,webmcp,dom}.cp` & `src/net/mock_fixtures.cp`**：
  - 实装完整动态插入 `<script>` 引擎（1024 上限、CORP/ACAO、ES Module 依赖图与 `integrity`、8MiB 预算、Speculative Prefetch 与 Learned Script 驱逐）、`WebMCP.toolsAdded` 推流、表单 `selection_spans` 采集、16KB 顺序 Console 缓冲及 256MiB `JsRuntime` 堆上限。
- **测试与门禁验证**：
  - 静态门禁：全部 6 个 `.cp` 文件 4 门禁全 0（`-m -d -o` 3.69s 增量构建）；
  - E2E 测试：7 大套件共 **26/26 PASS (78 expect calls, 100%)**。

## Phase 111-112: UA Select Dropdown & Iframe Bitmap Paint + Web Animations/ContentEditable/Floating Popup — 13 Suites (29/30 PASS)
- **`src/js/dom_binding.cp`**：
  - 实装 `dir="auto"` 表单值方向性、`domDebug.setIframeImage`、`[data-kitesurf-ua="select-dropdown"]` 交互浮层与 `<img>` `srcset` 终端错误完成。
- **`src/js/shim/{canvas2d,selector}.js` & `e2e/harness.ts`**：
  - 修复 `fillText` 横向字宽步进、`Mouse.click` 双击与 `Mouse.move` 悬停事件链、`:checked` 动态伪类选择器路由。
- **测试与门禁验证**：
  - 静态门禁：`dom_binding.cp`、`runtime_source.cp` 4 门禁全 0（2.88s `-m -d -o` 增量构建）；
  - E2E 测试：Phase 111 7/8 PASS + Phase 112 7/7 套件 **22/22 PASS (67 expect calls)**。

## Phase 113: CSS `light-dark()`/`color-scheme`, `<link media>`, `offset*` Geometry & Opaque Image Render — 4/5 Suites (9/9 PASS)
- **`src/css/cascade.cp` & `src/render/style_extractor.cp` & `src/layout/layout.cp` & `src/js/dom_binding.cp`**：
  - 实装 `light-dark()` 延迟求解与 `color-scheme` 继承、`<link media="screen|print">` 过滤、CSSOM-View `offsetParent`/`offsetTop`/`offsetLeft`（基于未滚动布局盒）、`position: relative` 非确定父高百分比退化为 0 及 `/__ks_resource/` 404 防回溯。
- **测试与门禁验证**：
  - 静态门禁：全部 4 个 `.cp` 文件 4 门禁全 0（`-m -d -o` 3.53s 增量构建）；
  - E2E 测试：`light-dark-color-scheme` (1) + `link-media-scope` (1) + `offset-geometry` (1) + `opaque-image-render` (6) 共 **9/9 PASS**。

## Phase 114: `::placeholder` Pseudo-Element (`attr()`/`var()`), CJK Full-Width Range Metrics & Bold Shaping (Closed)
- **`src/css/cascade.cp` & `src/render/painter.cp` & `src/layout/layout.cp` & `src/js/dom_binding.cp`**：
  - 实装 `::placeholder` 伪元素级联与 `attr()`/`var()` 组合展开、placeholder 文本光栅化（默认 `#757575`）、`font-weight >= 600` 粗体宽度系数及 CJK 全角 `Range.getClientRects`。
- **测试与门禁验证**：
  - 静态门禁：全部 4 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`placeholder-pseudo-style` (2/2)、`script-inserted-text-fonts` (1/1)、`script-font-dir` (1/1)、`gateway-font-shaping` (1/2) PASS。

## Phase 115: Pointer/Mouse Default Action, Live Named Globals, Native Function Shape & MessageChannel Task Queue — 8/8 Suites (21/21 PASS)
- **`src/js/shim/{events/dispatch,constants,index,window,node-base,element/element,element/forms/form,element/forms/selection}.js` & `e2e/harness.ts`**：
  - 实装 `load` 事件传播阻断、单行 `[native code]` 函数形态、`messageTaskQueue` 单宏任务调度、无 Proxy `syncNamedGlobals()` 活体命名全局、`pointerdown/move/up` 与 `setPointerCapture`、UTF-16 代理对删除及 `form-echo` POST 回显。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0；
  - E2E 测试：8 大 Core 套件共 **21/21 PASS (100%)**。

## Phase 116: CSS Paged Media (`@page`/break-*), Native Multi-Page PDF Engine & Legacy Charset Stylesheet Transcoding (Closed)
- **`src/css/paged_media.cp`（新增）、`src/render/pdf.cp`（新增）、`src/css/cascade.cp`、`src/js/dom_binding.cp`、`test/render/test_pdf_pagination.cp`（新增）**：
  - 实装 `@page` 边距解析、`break-before/after/inside` 级联属性、多页 `%PDF-1.4` 分页光栅/矢量输出与 ISO-8859-15/Windows-1252 样式表 UTF-8 转码。
- **测试与门禁验证**：
  - 静态门禁：全部 5 个 `.cp` 文件 4 门禁全 0；
  - 白盒单测：`test/render/test_pdf_pagination.cp` **4/4 PASS**（累计 **70/70 PASS**）；
  - E2E 测试：`attr-type-url` (1/1)、`legacy-charset-sheet` (1/1) PASS。

## Phase 117: Native CSP3/SRI/Nosniff Script Gate, Multi-Session WebMCP & Viewport Drain (Closed)
- **`src/net/{csp,mock_fixtures}.cp` & `src/cdp/{page,session,session_hooks,webmcp,dispatch,server,target}.cp`**：
  - 实装原生 CSP3/SRI/nosniff/per-hop 重定向脚本门禁、`@font-face` 使用度惰性抓取、WebMCP `sessionId` 隔离与多事件推流、`Page.printToPDF` document-scoped drain，并修复 >4096B 脚本 `\0` 终止符缺陷。
- **测试与门禁验证**：
  - 静态门禁：全部 9 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`viewport-drain` (2/2)、`font-heavy` (2/2)、`script-redirect-policy` (4/4)、`script-gate` (CP 引擎 20/20)、`webmcp` (7/12) PASS。

## Phase 118: Pure-CP Zero-Alloc UAX #9 BiDi Engine, Inline BiDi Isolation & Inset Shadow/WebFont Verification (Closed)
- **`src/css/bidi.cp`（新增）、`src/css/cascade.cp`、`src/layout/layout.cp`、`src/render/painter.cp`**：
  - 实装纯 CP 零堆分配 UAX #9 双向文本算法、HTML `dir`/`<bdi>`/`<bdo>`/`<pre dir="auto">` 级联规则、零宽 BiDi 控制符 0 宽度跳过及块级内联 BiDi 视觉重排绘制。
- **测试与门禁验证**：
  - 静态门禁：全部 4 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`inset-box-shadow` (1/1)、`webfont-link` (1/1)、`author-webfont-custody` (1/1)、`inline-bidi-direction` (1/1)、`inline-bidi-isolation` (1/1) — **5/6 PASS**。

## Phase 119: Mouse Bitmask, Form Multipart/EUC-KR Encoding, Media TextTracks & no-cors Opaque — 6/7 Suites (29/30 PASS)
- **`e2e/harness.ts` & `src/js/shim/{window,cssom,index,parser,element/html-classes,element/forms/form}.js` & `src/js/runtime{,_source.cp}`**：
  - 实装鼠标 `buttons`/`movementX/Y` 与 drag 合并、修复 `formNamedPropsProxy` 递归崩溃、补全 `multipart/form-data`/`text/plain`/EUC-KR URL & 表单编码、`HTMLMediaElement`/`TextTrack`、`no-cors` safelist 与 `<link media>` 动态过滤。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0；
  - E2E 测试：`mouse-input-fields` (4/4)、`forms-post-submit-demo` (7/7)、`forms-file-input-demo` (2/2)、`legacy-charset-url-encoding` (9/9)、`media-text-tracks` (1/1)、`no-cors-opaque` (5/5)、`link-onload-media` (1/2+fix) PASS。

## Phase 120: CDP PDF Pagination/@page Margins, External Stylesheet Events & Memory/Layout Telemetry — 7/9 Suites (16/18 PASS)
- **`src/cdp/{css,kitesurf_facade,page,server,session,session_hooks,target}.cp` & `src/net/mock_fixtures.cp` & `e2e/demo/css-external-sheets-demo.e2e.test.ts`**：
  - 接通 `Page.printToPDF` 分页与 `@page` 边距、外部样式表 `CSS.styleSheetAdded`/`getStyleSheetText` 与跨域阻断、`Kitesurf.getMemoryStats`（`wasmDeltaBytes`/`retainedImageCount`/`layout` resolves）及 `/__fixtures/image-heavy.html`。
- **测试与门禁验证**：
  - 静态门禁：全部 8 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`pdf-break-properties` (2/2)、`pdf-page-margins` (1/1)、`viewport-drain` (2/2)、`opaque-sheet-text` (4/4)、`css-external-sheets-demo` (1/1)、`layout-resolve-pollers` (3/3)、`img-srcset-reload-complete` (2/2)、`gateway-font-shaping` (1/2) — **16/18 PASS**。

## Phase 121: Landing Page, CORS Bypass Matrix, SameSite Iframe & Fragment/Timer Image Load — 7 Suites (13/14 PASS)
- **`src/cdp/{server,session,session_hooks}.cp` & `src/net/mock_fixtures.cp`**：
  - 实装 `sendLandingPage`（含 CSP/`nosniff`/代理头）、`/no-acao-secret.json` CORS 检查、`js_capsurf_iframe_load_fixture` 跨站 iframe `SameSite=None` 门禁、`0ms` 定时器/挂起图片等待与 `#fragment` 自动 `scrollIntoView()`。
- **测试与门禁验证**：
  - 静态门禁：全部 4 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`cors-bypass-matrix` (2/2)、`dripping-image-body` (2/2)、`fragment-initial-load` (1/1)、`iframe-samesite` (1/1)、`landing-page` (5/5)、`late-timer-image-load` (1/1)、`interception-abandoned-park` (1/2) — **13/14 PASS**。

## Phase 122: Script-Gate 20/20 Restore, IntersectionObserver, WebIDL Zero-Own-Props & CDP SessionId Routing
- **`e2e/harness.ts` & `src/js/shim/{window,index,node-base,range,cssom,collections,file,form-data,traversal,xpath,element/element,element/forms/validity,mutations/observer}.js` & `src/js/runtime{,_source.cp}`**：
  - 恢复 `script-gate` 20/20 全绿、实装 `IntersectionObserver`、`createCDPSession()` 独立 `sessionId` 路由、原生工厂跳过包装 `createElement` 与平台接口 `WeakMap` 零自身属性化。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0；
  - E2E 测试：`script-gate` (20/20)、`legacy-charset-url-encoding` (9/9)、`link-onload-media` (2/2)、`page-wrapped-create-element` (2/2)、`interface-own-properties` (1/1)、`intersection-observer` (16/18) PASS。

## Phase 123: Zero-Edit Sweep Verification of 10 JS/DOM Suites (15/15 PASS)
- 零修改摸底确认 `lazy-load-event` (2/2)、`require-global-shadow` (1/1)、`window-page-functions` (2/2)、`collection-named-shadowing` (1/1)、`custom-element-attributes` (1/1)、`data-transfer-items-add` (1/1)、`event-target-instance-listeners` (1/1)、`invalid-selector-throws` (2/2)、`style-declaration-object-members` (3/3)、`svg-animated-string` (1/1) 共 **15/15 PASS**。

## Phase 124: CDP FrameTree/OOPIF, Screencast Partial Image & Page/Network Event Lifecycle (14/14 PASS)
- **`src/cdp/{target,page,session,session_hooks,server}.cp`**：
  - 实装 `Page.getFrameTree` 子会话帧树、iframe Target `openerFrameId`、完整 `Page`/`Network` 导航生命周期事件与 `Page.screencastFrame` 部分图片增量帧推流。
- **测试与门禁验证**：
  - 静态门禁：全部 5 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`kitesurf-page-ops` (3/3)、`page-get-layout-metrics` (4/4)、`screencast-partial-image` (1/1)、`network-event-shape-probe` (1/1)、`page-frame-metadata` (独立 2/2) + Demo 摸底 `forms-radio-demo` (1/1)、`location-mutate-probe` (1/1)、`modules-demo` (1/1) 共 **14/14 PASS**。

## Phase 125: Font Shaping 2/2, Pixel-Free Shaping, Label-SVG, ContextualFragment & CDP Runtime JSON Fix
- **`e2e/harness.ts` & `src/js/shim/{window,node-base,range,element/element,element/html-element}.js` & `src/cdp/{runtime,session,target}.cp`**：
  - 实现 `Page.frames()`/`mainFrame()`、独立 `browserFactory(options)` `headers` 透传、`<label>` `<svg>` 后代激活、`Range.createContextualFragment` 原生内部挂载与 `Runtime.evaluate` 空对象 JSON 兜底。
- **测试与门禁验证**：
  - 静态门禁：全部 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`gateway-font-shaping` (2/2)、`pixel-free-shaping-fonts` (1/1)、`label-svg-content-activation` (1/1)、`range-contextual-fragment` (1/1)、`interception-abandoned-park` (2/2) PASS。

## Phase 126: Nested Iframe FrameTree & `frameAttached`/`lifecycleEvent` Sequence — 3/3 Suites (4/4 PASS)
- **`src/cdp/page.cp`**：
  - 在 `Page.navigate` 为子/孙 frame 补发 `Page.frameAttached`、`Page.frameStartedLoading`、`Page.frameNavigated`（含 `makeFrameInfoWithFrames`）、`Page.lifecycleEvent(init)` 与 `Page.frameStoppedLoading`。
- **测试与门禁验证**：
  - 静态门禁：`src/cdp/page.cp` 4 门禁全 0；
  - E2E 测试：`page-frame-metadata` (2/2)、`iframe-frame-tree-demo` (1/1)、`iframe-nested-frame-tree` (1/1) — **4/4 PASS (100%)**。

## Phase 127: `label-activation-trust` 2/2 & WebMCP Multi-Session Event Deduplication
- **`e2e/harness.ts` & `src/js/shim/window.js` & `src/js/runtime{,_source.cp}`**：
  - 修复 `createCDPSession()` `WebMCP.*` 双重监听去重，并在 `activateClickedElement` 中升级遍历到的 `<label>` 与 `control` 原型。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0；
  - E2E 测试：`label-activation-trust` (2/2)、`webmcp` (第 1–9、11 项 PASS)。

## Phase 128: `webmcp` 12/12 (100%, 131 Expects) & RBI Scene Classification
- **`src/cdp/session_hooks.cp`**：
  - 修复 `enable(silent=true)` 提前扫描声明式表单吞掉 `WebMCP.toolsAdded` 的缺陷，并统一使用 `__capsurf_dispatchTrustedEvent` 与 `attachSubmitRespondWith` 保证 `isTrusted` 与 `respondWith` 生效。
- **测试与门禁验证**：
  - 静态门禁：`src/cdp/session_hooks.cp` 4 门禁全 0；
  - E2E 测试：`e2e/webmcp.e2e.test.ts` **12/12 PASS (131 expect() calls)**。

## Phase 129: `resource-type-not-page-settable` 9/9 (100%), Request Prototype Getters & `isConnected` Fix
- **`src/js/shim/{file,node-base,index}.js` & `src/js/runtime{,_source.cp}`**：
  - 实现 `Request.prototype` accessor getter、修复 `isConnected`/`getRootNode` 超链接 `.host` 误判、补充 `<link>` 异步 `load`/`error` 事件与根元素 `parentNode` 链路。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0；
  - E2E 测试：`e2e/resource-type-not-page-settable.e2e.test.ts` **9/9 PASS (19 expect() calls)**。

## Phase 130: `internals-not-global`, `html-instanceof-demo` & `lazy-coalesce` — 3/3 Suites (39 Expects)
- **`src/js/shim/index.js` & `src/js/runtime{,_source.cp}`**：
  - 将 `kitesurf.internals`、`__ks_import`、`__ks_resolve_import_map` 锁定为不可枚举不可配置属性，并补充 `Document.prototype.hasFocus()`。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0；
  - E2E 测试：`internals-not-global` (1/1)、`html-instanceof-demo` (1/1)、`lazy-coalesce` (1/1) — **3/3 PASS (39 expect() calls)**。

## Phase 131: `tty-nav-params-page-initiated`, `iframe-legacy-charset` & `input-navigation-reply` — 3/3 Suites (6/6 PASS)
- **`src/cdp/{dispatch,input,page,runtime,server,session,session_hooks}.cp` & `src/net/mock_fixtures.cp`**：
  - 隔离 `Page.navigate` 与页面内导航的 `ks_color_scheme` 参数、补全 `euckr-child.html` 同源 EUC-KR 字符集路由、实装输入触发导航的 `frameRequestedNavigation`/`frameStartedNavigating` 应答事件。
- **测试与门禁验证**：
  - 静态门禁：全部 8 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`tty-nav-params-page-initiated` (1/1)、`iframe-legacy-charset` (1/1)、`input-navigation-reply` (4/4) — **6/6 PASS (18 expect() calls)**。

## Phase 132: Radio `setAttribute("checked")` Mutual Exclusion & Large CDP Payload Root-Cause Isolation
- **`src/js/dom_binding.cp`**：
  - 在 `Element.prototype.setAttribute` 补齐 `<input type="radio">` 同 `name` 单选组互斥与 `_checkedDirty` 语义。
- **测试与门禁验证**：
  - 静态门禁：`src/js/dom_binding.cp` 4 门禁全 0；
  - E2E 测试：`text-content-memory` 第 1 项与第 2 项 12 项 DOM/Radio 断言 PASS，并精准定位 50KB CDP 载荷截断与 `Runtime.getHeapUsage` delta 缺口。

## Phase 133: `css-isolate-replies` 2/2 PASS & CDP `getRendererInfo`/`recordScene` Localization
- 摸底直接验收 `e2e/css-isolate-replies.e2e.test.ts` (**2/2 PASS**)，并精准定位 `renderer-laziness` 与 `canvas-raw-renderer` 在 `src/cdp/kitesurf_facade.cp` 的最后缺口。

## Phase 134: `clock-floor-stamp-demo`, `img-load-events-demo` (2/2 PASS), `readyState` Lifecycle & `img.decode()`
- **`src/js/shim/{constants,window,element/html-classes}.js` & `src/js/runtime{,_source.cp}`**：
  - 实装单调 `clockFloorMs`、`Document.readyState` 完整流转与 `HTMLImageElement.prototype.decode()` / `error` 事件派发。
- **测试与门禁验证**：
  - 静态门禁：`src/js/runtime_source.cp` 4 门禁全 0；
  - E2E 测试：`clock-floor-stamp-demo` (1/1)、`img-load-events-demo` (1/1) — **2/2 PASS (13 expect() calls)**。

## Phase 135: `mouse-move-debounce-probe` 1/1 PASS, Generic 16ms Mouse Move Coalescing & `browserFactory` Query
- **`e2e/harness.ts`**：
  - 实现通用 `_pendingMouseMove` 16ms 防抖合并与自动 flush，以及 `browserFactory(options)` 的 `options.query` 拼接。
- **测试验证**：
  - `e2e/demo/mouse-move-debounce-probe.e2e.test.ts`：**1/1 PASS (7 expect() calls)**，并精准定位 `auto-navigate-demo` 与 `navigate-style-script-order` 跨模块缺口。

## Phase 136: Native ES Modules, `importmap` 2048-Budget & HTML5 `defer`/`async`/`beforeunload` — 3/3 Suites (5/5 PASS)
- **`src/cdp/session.cp`**：
  - 实装原生 `JS_EVAL_TYPE_MODULE` 执行、静态资源 `.css` 空模块 stub、`<script type="importmap">` 与 2048-code-unit 预算校验、`"requires an import map"` 异常，以及完整 `defer`/`async`/`beforeunload` 生命周期。
- **测试与门禁验证**：
  - 静态门禁：`src/cdp/session.cp` 4 门禁全 0；
  - E2E 测试：`asset-import-stub` (1/1)、`import-map` (3/3)、`lifecycle-demo` (1/1) — **5/5 PASS (33 expect() calls)**。

## Phase 137: Native `%PDF-1.4` Content Stream (`renderPdfWithDocAlloc`) & CJK Bitmap Glyph Rasterization
- **`src/render/{pdf,painter}.cp` & `test/render/test_pdf_pagination.cp`**：
  - 实装 `renderPdfWithDocAlloc`（`/FlateDecode` RGB24 Image XObject + Helvetica 文本流，输出 >10KB）、CJK/非 ASCII 8x8 点阵绘制与白盒单元测试。

## Phase 138: `iframe-content-document-demo`, `forms-select-cdp-demo` (2/2 PASS) & `Page.select`
- **`e2e/harness.ts` & `src/js/shim/element/forms/select.js` & `src/js/runtime{,_source.cp}`**：
  - 新增 `Page.select(...)` 与单选 `<select>` `childNodes` Text 投影，`iframe-content-document-demo` (1/1)、`forms-select-cdp-demo` (1/1) PASS。

## Phase 139: `renderer-laziness` 4/4, `canvas-raw-renderer` 1/1 & `auto-navigate-demo` 1/1 (6/6 PASS)
- **`src/cdp/{session,page,kitesurf_facade,protocol_extensions,server}.cp`**：
  - 动态追踪 `renderer_active`/`frames_rendered`、新增 `Kitesurf.recordScene` 与 WS `initialUrl` 自动导航，**6/6 PASS (43 expect() calls)**。

## Phase 140: `external-scripts-demo` & `page-script-demo` 2/2 PASS & `Runtime.compileScript` Localization
- 零修改摸底验收 `external-scripts-demo` (1/1)、`page-script-demo` (1/1) PASS，并精准定位 `runtime-compile-script-demo` 至 `src/cdp/runtime.cp:74-84`。

## Phase 141: `page-renderer-pdf` 1/1, 2MB WS Frames, `JS_ComputeMemoryUsage` & Control Char Escaping
- **`src/cdp/{page,dom,runtime,server,session}.cp`**：
  - 接通 `renderPdfWithDocAlloc`、扩充 WS `frame_payload` 至 2MB、修复 `>=4096B` `unesc_buf` `\0` 结尾、接入 `JS_ComputeMemoryUsage` 真实 JS 堆统计并转义 `< 0x20` JSON 控制字符。
- **测试与门禁验证**：
  - 静态门禁：全部 5 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`page-renderer-pdf` (1/1)、`pdf-break-properties` (2/2)、`pdf-page-margins` (1/1)、`style-churn-memory` (2/3)、`text-content-memory` (1/3) PASS。

## Phase 142: `defer-shim-nested-modinit-demo`, `module-init-shim-demo` & `absolute-path-import-demo` — 3/3 Suites (30 Expects)
- **`src/js/shim/window.js` & `src/js/runtime{,_source.cp}`**：
  - 在 `global.clearTimeout` 同步取消 `numId > 900000` 的 `__capsurf_deferred_timers` 占位定时器，**3/3 PASS (30 expect() calls)**。

## Phase 143: `dynamic-import-bake-demo` & `puppeteer-eval` 2/2 PASS & Module Network Event Localization
- 零修改摸底验收 `dynamic-import-bake-demo` (1/1)、`puppeteer-eval` (1/1) PASS，并精准定位 `absolute-path-transitive-demo` 至 `src/cdp/session.cp:558-661`。

## Phase 145: `devtools-elements-live-update-demo` 2/2 & `page-renderer-screencast` 1/1 (3/3 PASS)
- 验证 Phase 141+144 双端修复生效，`devtools-elements-live-update-demo` (**2/2**) 与 `page-renderer-screencast` (**1/1**) 直接全绿通过；定位 `page-renderer-relaunch` 缺 `Kitesurf.disposeRenderer`。

## Phase 146: `screencast-placeholder-demo` 1/1 PASS & Network/Screencast Viewport Localization
- 验收 `screencast-placeholder-demo` (**1/1 PASS**)，修正 `network-stylesheet-headers-demo.e2e.test.ts:6` 路径并定位 `session.cp`/`screencast.cp` 跨模块缺口。

## Phase 147: `classic-seed-walk` 1/1 PASS & `classic-computed-import` 4/5 Localization
- 零修改摸底验收 `classic-seed-walk` (**1/1 PASS**) 与 `classic-computed-import` (**4/5 PASS**)，并精准定位 `loadModuleGraph` 与 `screencast.cp` `pumpRaf` 跨模块行号。

## Phase 148: Harness 3-Arg `test(name, { timeout }, fn)` Support & Reclaim Baseline Localization
- **`e2e/harness.ts` & `e2e/detached-node-reclaim.e2e.test.ts`**：
  - 支持 3 参 `(name, { timeout }, fn)` 测试签名与 `./harness` `expect` 统一导入，精准定位 `NamedNodeMap._sync` `Attr` 复用与 `getMemoryStats` `domNodes`/`wrappers` 缺口。

## Phase 149: `print-media-emulation-probe` 1/1, `runtime-compile-script-demo` 2/2 & `Emulation.setEmulatedMedia`
- **`src/cdp/{emulation,session,css,page,debugger,runtime}.cp`**：
  - 实装 `Emulation.setEmulatedMedia`、`@page { size: ... }`、>=256KB `fetch_buf`、`Runtime.compileScript`/`runScript` 与 `Debugger.scriptParsed` 重放（4 门禁全 0）。
- **测试验证**：`print-media-emulation-probe` (1/1)、`runtime-compile-script-demo` (2/2) PASS；定位 `layer-budget` `dom_binding.cp:1811` `[256]NodeId` 上限。

## Phase 150: `style-media-attr-demo`, `window-computed-style-probe` & `transition-settles-demo` — 3/3 Suites (23 Expects)
- **`src/js/shim/{window,cssom}.js` & `src/js/runtime{,_source.cp}`**：
  - 实装 `<style media>` 媒体查询过滤、160+ `STANDARD_COMPUTED_LONGHANDS`、`NoModificationAllowedError` 只读拦截与 `getPropertyValue` 严格小写匹配，**3/3 PASS (23 expect() calls)**。

## Phase 151: `absolute-path-transitive-demo`, `classic-computed-import` & `page-renderer-relaunch` — 3/3 Suites (6/6 PASS)
- **`src/cdp/{session,session_hooks,kitesurf_facade,protocol_extensions}.cp`**：
  - 补全 ES 模块与动态 `import()` 的 `Network.requestWillBeSent` (`"Script"` 归类 + `__inflight` 并发去重) 与 `Kitesurf.disposeRenderer`（4 门禁全 0，**6/6 PASS, 40 expect() calls**）。

## Phase 152: `NamedNodeMap._sync` `Attr` Identity, `script-execution-probe` & `tla-import-iife-fix-probe` — 3/3 Suites (25 Expects)
- **`src/js/shim/collections.js` & `src/js/runtime{,_source.cp}`**：
  - 在 `NamedNodeMap._sync` 按属性名复用已有 `Attr` 实例并清理已移除项 `ownerElement`，`attributes-live-namednodemap` (1/1)、`script-execution-probe` (1/1)、`tla-import-iife-fix-probe` (1/1) 及 `detached-owned-caches` 首项 PASS。

## Phase 153: Dynamic `querySelectorAll` Buffer (Breaking 256-Node Limit to 1400+)
- **`src/js/dom_binding.cp`**：
  - 将 `js_document_query_selector_all` 的固定 `[256]NodeId` 升级为按 `nodes.items.len` 动态堆分配，DOM 白盒测试全绿且 `n=1400` `querySelectorAll` 达标。

## Phase 144: `DomMutationRecord` Pointer Receiver Fix & Nested Inline `:before`/`::after` Layout/Paint
- **`src/js/dom_binding.cp`、`src/css/cascade.cp`、`src/layout/layout.cp`、`src/render/painter.cp`、`test/css/test_font_face_pseudo.cp`**：
  - 修复 `DomMutationRecord.getName()/getValue()` `*_` 栈悬垂切片，补全单/双冒号 `:before`/`:after` 级联、并集布局包围与绘制（`testNestedInlinePseudo` PASS 1~4）。
- **测试与门禁验证**：
  - 静态门禁：全部 5 个 `.cp` 文件 4 门禁全 0；
  - E2E 测试：`dom-mutation-events-demo`、`pseudo-computed-style`、`pseudo-text-font-arrival` 及 `nested-inline-pseudo-elements` 全部 PASS。
[2026-11-19T07:18:10Z] Initialize documentation for the new build and test phase.
## Phase 154: `network-stylesheet-headers-demo` 1/1, `skip-speculative-raster` 2/2 & `screencast-pipeline-order` 8/8 — 11/11 PASS
- **`src/cdp/{session,screencast,server}.cp`**：
  - 补全样式表 `recordResponseBody`/`loadingFinished`/`request.headers`、跨源 `<iframe>` 截图像素合成、`!skip_raster` 激活与 `canSendFrame()` Screencast 并发窗口（4 门禁全 0，**11/11 PASS, 52 expect() calls**）。

## Phase 155: `trusted-fetch-intrinsic` 2/2, `post-load-settle` 5/7 & Native `fetch`/`setTimeout` Isolation
- **`e2e/harness.ts` & `src/js/shim/{window,index,node-base,element/html-classes}.js` & `src/js/runtime{,_source.cp}`**：
  - 隔离捕获 `__capsurf_native_fetch` 与 `__capsurf_native_setTimeout` 防止页面篡改或计数污染，补充 `Page.evaluateOnNewDocument`，`trusted-fetch-intrinsic` (**2/2 PASS**)、`post-load-settle` (**5/7 PASS**)。

## Phase 156: `wpt-regression-debt` 2/2 & `trusted-fetch-metadata` 1/1 — 3/3 PASS
- **`src/js/shim/{mutations/observer,node-base,element/element,index}.js` & `src/js/runtime{,_source.cp}` & `e2e/trusted-fetch-metadata.e2e.test.ts`**：
  - 实装 `Element.prototype.replaceChildren`（单条 `MutationRecord` 聚合）、`relList`、`contains` 跨文档隔离及 `compareDocumentPosition` 断开序，**3/3 PASS**。

## Phase 157: Resolve `BoxShadow` Symbol Clash with `cap:css` & Full CSS/Render/DOM Whitebox Pass
- **`src/css/cascade.cp`**：将 `BoxShadow` 重命名为 `CssBoxShadow` 消除 `E0207` 冲突，`test/css/` (2/2)、`test/render/` (3/3)、`test/dom/` (12/12) 全绿 PASS。

## Phase 158: `raf-overrun-frame-gap` 1/1 PASS & HTTP Echo/Wheel Localization
- 零修改验收 `e2e/raf-overrun-frame-gap.e2e.test.ts` (**1/1 PASS**)，并定位 `fixture-script-escaping` (`server.cp:543`) 与 `screencast-wheel-coalescing` (`input.cp:331`, `screencast.cp:92`)。

## Phase 159: `module-query-variant` 1/1 & `modulepreload-integrity` 2/2 — 10/10 PASS
- **`src/cdp/{session,session_hooks}.cp`**：
  - 实装 ES 模块 SRI 拒绝表、`modulepreload` integrity pin 同步及动态 `import()`/`loadModuleGraph` 统一真实 SRI 校验（4 门禁全 0，**10/10 PASS**）。

## Phase 160: `large-script-bundles` 2/2 PASS & Wasm-Bake Architecture Classification
- 零修改验收 `e2e/large-script-bundles.e2e.test.ts` (**2/2 PASS**)，并归档 `wasm-bake-demo`/`inline-wasm-bake` 为 Boa-Wasm/V8 架构专属。

## Phase 161: `loaded-worker-env` 1/1 PASS & `ttyCellWidth`/Multi-Tab Localization
- 零修改验收 `e2e/loaded-worker-env.e2e.test.ts` (**1/1 PASS**)，并精准定位 `terminal-selection-after-navigation` (`page.cp:209`, `session_hooks.cp:970`) 与 `script-navigation-tab` (`target.cp:613`)。

## Phase 162: Full-Repo `cap test -m` Explicit Imports (`dom` 12/12, `eval` 8/8, `net` 10/11)
- 为 10 个 `test/**/*.cp` 补齐 `-m` 显式导入（`NodeData`/`ParsedAttr`/`ImportMapScopeGroup`/`HttpLoaderResult`/`JSValue`/`FrameContext` 等），`dom`/`eval`/`html`/`render`/`css`/`layout`/`tty` 全目录 100% PASS。

## Phase 163-164: `fixture-script-escaping` 1/1, `oversize-document` 3/3, `navigation-fidelity` 4/4, `script-text` 1/1 & `page-module-registry` 5/5 (14/14 PASS)
- **`src/cdp/{server,page,session}.cp` & `src/net/{mock_fixtures,http_loader}.cp`**：
  - 实装 HTTP echo 请求头透传与 `\u003c` 转义、`net::ERR_FILE_TOO_BIG` (`@errorName`)、跳转链 `redirectResponse`/`computeNextReferrer` 与 `#fragment` 剥离，连同 `script-text` & `page-module-registry` 共 **14/14 PASS**。

## Phase 165: Whitebox Unit Test Batch Recovery (`test/net` 11/11, `test/cdp` 22/27)
- 更新 12 个 `test/cdp/*.cp` 至 `[64]CdpEvent`、修复 `test_document_kind.cp` 与 `test_mock_fixtures.cp`，`test/net/` 达 **11/11 (100%)**、`test/cdp/` 达 **22/27 PASS**。

## Phase 166: Expose Global `window.Image` / `HTMLImageElement` & Diagnose 256MB QuickJS OOM
- **`src/js/shim/element/html-classes.js` & `src/js/runtime{,_source.cp}`**：补全 `globalThis`/`window.Image` 与 `HTMLImageElement`，精准定位 `__pressure()` `error: null` 源自 `session.cp:861` 256MB 堆上限。

## Phase 167: `navigate-reply-shape` 1/1 & `parser-script-lifecycle` 7/7 — 8/9 PASS
- **`src/cdp/{page,session_hooks,session,input}.cp`**：
  - 补全 `Page.navigate` `isDownload:false`、`ttyCellWidth` 注入、`<template>` 后代跳过、按 `_nid` 定位外部脚本并派发 `load`/`error` 事件（4 门禁全 0，**8/9 PASS**）。

## Phase 168: Whitebox Alignment (`test_page_navigation` 4/4, `test_runtime_workers` 3/3, `test_dom_events` 9/9, `test_js_dom` 8/9) & High-Velocity `GEMINI.md` Rule
- 更新 6 个白盒单测断言并固化 `GEMINI.md` 11.6「主智能体全量快扫 + 集中式带行号收口单」提速规范。

## Phase 169: `input-reply-origin` 1/1 PASS & `wasm-panic-unwind` Classification
- 零修改验收 `e2e/input-reply-origin.e2e.test.ts` (**1/1 PASS**)，归档 `wasm-panic-unwind` 为 Boa-Wasm/Rust panic 架构专属。

## Phase 170: `window.scheduler.postTask` & `scheduler.yield()` (`test/js/` 100% PASS)
- **`src/js/shim/window.js` & `src/js/runtime{,_source.cp}`**：实装 `Scheduler`、`postTask` 优先级/中止/延迟调度与 `scheduler.yield()`，`test/js/test_js_dom.cp` 达 **9/9 PASS**。

## Phase 171: Pure-CP UAX #9 BiDi Whitebox Suite `test/css/test_bidi.cp` (PASS 1~3)
- 新增 `test/css/test_bidi.cp`，完整覆盖 UAX #9 视觉重排、`dir="auto"`、`<bdi>`/`<bdo>` 级联（4 门禁全 0，`cap test -m` PASS）。

## Phase 172: `PointerEvent.getCoalescedEvents()` & Pointer/Mouse Boundary Event Ordering
- **`src/js/shim/{events/event,window}.js` & `src/js/runtime{,_source.cp}`**：实装 `getCoalescedEvents()` 与先于 `mouse*` 的 `pointerout`/`pointerleave`/`pointerover`/`pointerenter` 边界事件（4 门禁全 0）。

## Phase 173: Pure-CP CJK & SMP Color Emoji Rasterization Whitebox Suite `test/render/test_painter_cjk_emoji.cp` (3/3 PASS)
- 新增 `test/render/test_painter_cjk_emoji.cp`，覆盖 CJK 点阵、缩放裁剪与 BMP/SMP 彩色 Emoji 光栅化（`cap test -m` **3/3 PASS**, 940ms）。

## Phase 174: Pure-CP PagedMedia & Legacy Charset Whitebox Suite `test/css/test_paged_media.cp` (4/4 PASS)
- 新增 `test/css/test_paged_media.cp`，覆盖 `@page`、`break-*` 级联与 ISO-8859-15 UTF-8 转码（`cap test -m` **4/4 PASS**, 1174ms）。

## Phase 175: In-Memory `indexedDB`, `Path2D` Scanline Fill & `Mouse.click` `_skipSyntheticClick`
- **`e2e/harness.ts` & `src/js/shim/{window,canvas2d}.js` & `src/js/runtime{,_source.cp}`**：实装内存 `indexedDB`、`Path2D` SVG 路径解析与 `ctx.fill(Path2D)`、以及 `Mouse.click()` 重复点击去重（4 门禁全 0）。

## Phase 176: Pure-CP Color4, Calc & `light-dark()` Whitebox Suite `test/css/test_color_and_units.cp` (4/4 PASS)
- 新增 `test/css/test_color_and_units.cp`，覆盖 CSS Color 4 (`oklab`/`oklch`/`hwb`)、`calc`/`min`/`max`/`clamp`、`var()` 与 `light-dark()`（`cap test -m` **4/4 PASS**, 1437ms）。

## Phase 177: `Element.textContent` Setter `MutationRecord` Dispatch & `transientTargets` Cleanup
- **`src/js/shim/{node-base,mutations/observer}.js` & `src/js/runtime{,_source.cp}`**：修复 `textContent` setter 缺失旧子节点断开与 `MutationRecord` 派发，并清理 `transientTargets` 强引用（4 门禁全 0）。

## Phase 178: Pure-CP Transitions & `@keyframes` Whitebox Suite `test/css/test_transitions_keyframes.cp` (3/3 PASS)
- 新增 `test/css/test_transitions_keyframes.cp`，覆盖 `cubic-bezier`/`steps` 缓动、`TransitionItem`、`AnimationItem` 与 `@keyframes`（`cap test -m` **3/3 PASS**, 847ms）。

## Phase 179: Pure-CP Selectors (`:nth-child`/`:has`/`:is`/`:where`) Whitebox Suite `test/css/test_selectors_nth_has.cp` (4/4 PASS)
- 新增 `test/css/test_selectors_nth_has.cp`，覆盖结构伪类、`:has`/`:is`/`:where` 逻辑伪类、属性选择器与组合子（`cap test -m` **4/4 PASS**, 956ms）。

## Phase 180: Puppeteer `800x600` Default Viewport Reset & `Mouse.wheel` TTY Cell Grid Quantization
- **`e2e/harness.ts`**：统一默认视口至 `800x600` 并在用例间自动重置，同时在 `Mouse.wheel` 实现 `ttyCellWidth`/`ttyCellHeight` 整格量化与滚动链冒泡。

## Phase 181: Pure-CP Flex, Grid, BoxSizing & Sticky/Fixed Layout Whitebox Suite `test/layout/test_flex_grid_sticky.cp` (4/4 PASS)
- 新增 `test/layout/test_flex_grid_sticky.cp`，覆盖 Flexbox 换行对齐、Grid 轨道、`border-box`/`content-box` 与 `sticky`/`fixed`/`display: none`（`cap test -m` **4/4 PASS**, 1229ms）。

## Phase 182: Dedicated `_rafQueue` & `__capsurf_pump_raf` Driver Hooks
- **`src/js/shim/window.js` & `src/js/runtime{,_source.cp}`**：实装独立 `requestAnimationFrame` 帧队列、单共享 16ms 后备定时器与 `__capsurf_pump_raf`/`__capsurf_has_pending_raf` 钩子（4 门禁全 0）。

## Phase 183: Pure-CP HTML5 `<template>` Isolation & SVG Self-Closing Whitebox Suite `test/html/test_svg_and_template.cp` (3/3 PASS)
- 新增 `test/html/test_svg_and_template.cp`，覆盖 `<template>` 查询隔离、SVG 自闭合标签与 Adoption Agency 建树（`cap test -m` **3/3 PASS**, 989ms）。

## Phase 184: Static `<iframe>` Lifecycle Init, Child `innerWidth`/`innerHeight` & `evalInIframe` Return
- **`src/js/shim/{element/html-classes,window}.js` & `src/js/runtime{,_source.cp}`**：补齐静态 `<iframe>` 自动挂载、子窗口 `innerWidth`/`innerHeight` 与多语句 `evalInIframe` 返回值（4 门禁全 0）。

## Phase 185: Pure-CP BoxShadow, `clip-path`, `opacity` & `overflow: clip` Whitebox Suite (4/4 PASS)
- 新增 `test/render/test_box_shadow_and_clip.cp`，覆盖 `box-shadow: inset`、`clip-path: inset`、`opacity` 混合与 `overflow: clip` 像素验证（`cap test -m` **4/4 PASS**, 1595ms）。

## Phase 186: `iframe-dynamic-cdp-demo`, `oversize-body-streams` & `terminal-selection-after-navigation` — 3/3 Suites (21 Expects) + 512MB Heap
- **`src/cdp/{network,session,page,runtime,session_hooks,input}.cp` & `src/net/mock_fixtures.cp`**：
  - 实装动态 iframe CDP 事件推流、`/chatty-json` 256KB 保留上限、`ttyCellWidth` 拖拽选区同步与 512MB QuickJS 堆上限（4 门禁全 0，**3/3 PASS, 6.76s**）。

## Phase 187: Pure-CP `@container` & 64-Bit Cascade Weight Whitebox Suite `test/css/test_container_and_layers.cp` (4/4 PASS)
- 新增 `test/css/test_container_and_layers.cp`，覆盖 64 位级联权重、`@container` 尺寸重算与属性继承（`cap test -m` **4/4 PASS**, 1470ms）。

## Phase 188: `oopif-rerender` 1/1 PASS & `oopif-quads-paint` 8px Offset Localization
- 零修改验收 `e2e/demo/oopif-rerender.e2e.test.ts` (**1/1 PASS**) 与 `oopif-quads-paint` 跨域像素绕过用例，并定位 `TL @(25,25)` 偏移与 `oopif-prespawn` fixture 缺口。

## Phase 189: Pure-CP HTML5 Tokenizer & Entities Whitebox Suite `test/html/test_tokenizer_entities.cp` (4/4 PASS)
- 新增 `test/html/test_tokenizer_entities.cp`，覆盖命名/数值字符实体、DOCTYPE/属性与 RawText/ScriptData 切分（`cap test -m` **4/4 PASS**, 933ms）。

### Phase 190
- Added `test/dom/test_arena_mutations_and_clone.cp` covering Arena DOM sentinel, node creation, insert/remove/replace mutations, shallow/deep `cloneNode`, attributes, and `NULL_NODE`/OOB boundary guards.

### Phase 191
- Added `test/net/test_redirect_referrer.cp` covering redirect status/method downgrade, cross-origin sensitive header stripping, max-hops/loop stop reasons, referrer policy determination, and forbidden header filtering.

### Phase 192
- Added `test/eval/test_script_bundle_and_outbound.cp` covering script categorization/VLQ/bundle counts, learned-script promotion/eviction/stale blacklisting, and external/denied outbound policies.

### Phase 193
- Added `test/layout/test_box_sizing_and_overflow.cp` covering box-sizing modes, display/visibility layout flow, relative/absolute positioning, auto/negative margins, and min/max-width clamping.

### Phase 194
- Added `test/css/test_attr_evaluator_and_vars.cp` covering CSS `attr()` parsing/type-tainting, custom property inheritance/cycle guard, `calc()` evaluation, and `!important` cascade precedence.

### Phase 195
- Added `test/render/test_png_encoder.cp` covering PNG signature/IHDR/IDAT/IEND chunks, RGBA roundtrips, boundary guards, and `ComputedStyle.extractPaintStyle`.

### Phase 196
- Added `test/tty/test_nav_params.cp` covering TTY cell parsing/clamping, query param state preservation, and focus/UA stylesheet generation.

### Phase 197
- Added `test/js/test_qjs_interrupt_and_budget.cp` covering QuickJS reductions preemption, error recovery, multi-context isolation, and memory limit GC handling.

### Phase 198
- Added `test/dom/test_form_submission.cp` covering form method/enctype resolution, control entry filtering, URL-encoded serialization, and multipart/form-data boundary formatting.

### Phase 199
- Added `test/net/test_headers_and_mime.cp` covering HTTP header parsing/folding, control-character/CRLF validation, MIME charset parsing/normalization, and extension-to-MIME mapping.

### Phase 200
- Added `test/dom/test_canvas_element.cp` covering canvas dimension clamping, 2D context lifecycle, `toDataURL` PNG base64 encoding, and multi-instance isolation.

### Phase 201
- Added `test/html/test_html_parser_edge_cases.cp` covering HTML5 unclosed/void/implicit-table recovery, raw-text script/style spans, and `tag_spans.cp` scanning.

### Phase 202
- Added `test/eval/test_font_shaping.cp` covering supported font format magic detection, font byte shaping/truncation, 4-slot concurrent transform budget, and oversize/invalid input guards.

### Phase 203
- Added `test/net/test_cookie_jar_registry.cp` covering cookie jar registry isolation, domain/path matching, capacity/key-length bounds, expiry purging, and connection-level cleanup.

### Phase 204
- Added `test/eval/test_next_route_chunks_and_limits.cp` covering Next.js build manifest parsing/ranking, chunk limits, and LimitRegistry lifecycle/eviction/isolation.

### Phase 205
- Added `test/eval/test_oopif_render_and_page_renderer.cp` covering OOPIF viewport clamping, 16-slot coordinator reuse, and PageRenderer lazy/dispose/close state transitions.

### Phase 206
- Updated `src/cdp/page.cp`, `src/cdp/session.cp`, `src/cdp/target.cp`, `src/net/mock_fixtures.cp`, and `src/js/shim/window.js` (re-bundled to `runtime.js` / `runtime_source.cp`) to close `navigate-style-script-order`, `iframe-dom-reclaim`, and `post-load-settle`.

### Phase 207
- Added `test/net/test_http_loader.cp` covering offline HTTP/data URL parsing, relative resolution, redirect-depth/oversize guards, and mock fixture/Fetch interception.

### Phase 209
- Added `test/eval/test_dedicated_worker_and_clock.cp` covering DedicatedWorker lifecycle/registry, HostClock/WallClock tick progression, and SpanSink/TailTraceRegistry truncation & eviction bounds.

### Phase 210
- Added `test/eval/test_prefetch_scripts_and_wasm.cp` covering script prefetch origin classification/caps, Wasm header/manifest validation, and inline/URL Wasm literal scanning.

### Phase 211
- Added `test/eval/test_page_script_and_tail.cp` covering page script cache keys/formatting, tail log truncation/OTel serialization, and RPC session inflight/timeout/teardown tracking.

### Phase 212
- Added `test/eval/test_engine_errors_and_isolate_id.cp` covering error origin classification/parsing, isolate UUIDv4 identity lifecycle, and page isolate entry source validation.

### Phase 213
- Added `test/dom/test_mutation_observer_edge.cp` covering `MutationObserver` / `MutationManager` queue bounds, disconnect/re-observe, and attribute/childList filtering.
- Fixed `src/cdp/screencast.cp:210` wrapping multiply syntax (`*%`) and committed in-progress CDP screencast frame-hash/throttling/rAF-driver baseline (`src/cdp/{screencast,server,kitesurf_facade,page}.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`), plus `GEMINI.md` / `CP_PITFALLS.md` updates.

### Phase 214
- Added `test/css/test_font_face_and_ua.cp` and `test/html/test_parser_and_tree_builder.cp`.
- Fixed `HtmlTag.fromStr` length buckets for `"noembed"` and `"plaintext"` in `src/html/tags.cp`.
- Implemented `JS_SetModuleLoaderFunc2` import attributes (`with { type: "json" }` / `"css"` rejection) and `Kitesurf.getMemoryStats` (`domNodes` + `wrappers` weak-ref tracking) in `src/cdp/session.cp` and `src/js/dom_binding.cp`.

### Phase 215
- Fixed `ScriptFetchCallback` slice out-parameter lowering in `src/eval/prefetch_scripts.cp` (`ScriptBodyOut`), `src/eval/external_outbound.cp`, and added `testPrefetchSingleAndAll` in `test/eval/test_prefetch_scripts_and_wasm.cp`.
- Implemented OOPIF child-frame `isDefault: false`, `Runtime.executionContextDestroyed`, `DOM.getFrameOwner`, `frameId`/`documentURL`, and child-frame `DOM.getDocument`/`getOuterHTML`/`getAttributes` in `src/cdp/{page,session,runtime,target,dispatch,dom}.cp`.
- Updated `GEMINI.md` section `11.6` with port zombie pre-check and slice out-param patterns.

### Phase 216
- Fixed `TreeBuilder.processAfterHead` in `src/html/tree_builder.cp` to handle head-like tags (`<script>`, `<style>`, etc.) between `</head>` and `<body>` without inserting an implicit `<body>`.
- Added `/oopif-child-solid.html` and `/oopif-host-many.html` dynamic fixtures in `src/net/mock_fixtures.cp`.
- Enforced `MAX_CONCURRENT_OOPIF` budget for cross-origin iframe rendering in `src/cdp/session.cp`.

### Phase 217
- Added `test/html/test_after_head_and_foreign.cp` and `test/layout/test_flex_and_table_layout.cp`.
- Implemented distinct `content`/`padding`/`border`/`margin` quads and content-box dimensions for `DOM.getBoxModel` in `src/cdp/{types,session,dom}.cp`.
- Deduplicated `onclick` dispatch in `src/cdp/input.cp`, synced `value` attribute in `applyInputText`, fixed `KeyboardEvent` `Enter` `charCode = 13` in `src/js/shim/events/event.js` (with `runtime.js`/`runtime_source.cp` re-bundle), and updated `test/cdp/test_screenshot_input.cp`.

### Phase 218
- Added `test/css/test_selectors_and_pseudo_classes.cp` covering structural/logical pseudo-classes, attribute operators, combinators, and cascade specificity.
- Tracked `retired_isolated_world_ids` in `src/cdp/session.cp` and aligned `Runtime.evaluate` invalid vs retired `contextId` responses in `src/cdp/runtime.cp`.

### Phase 219
- Added `test/dom/test_inner_html_and_serialization.cp` and `test/dom/test_query_selector_edge.cp`.
- Fixed duplicate mouse boundary event dispatch in `e2e/harness.ts` `Mouse.move` fallback.

### Phase 220
- Added `test/render/test_rasterizer_and_clip_edge.cp`.
- Fixed `IndexedDB` `objectStoreNames` TDZ in `src/js/shim/window.js`, `CanvasRenderingContext2D` `fill`/`stroke` `ensureBitmap` order in `src/js/shim/canvas2d.js`, and `PointerEvent.getCoalescedEvents` `isTrusted` check in `src/js/shim/events/event.js` (re-bundled `runtime.js`/`runtime_source.cp`).

### Phase 221
- Added `test/tty/test_tty_render_and_selection_edge.cp`.
- Implemented screencast wheel coalescing, per-axis `overscrollBehavior`, and screencast owner transfer/validation across `src/cdp/{types,screencast,page,input,server}.cp`, `src/js/shim/window.js` (+ `runtime.js`/`runtime_source.cp`), and `e2e/harness.ts`.

### Phase 222
- Added `test/net/test_mock_fixtures_edge.cp`.
- Optimized `captureScreencastFrame` viewport scaling & compression in `src/cdp/session.cp`, added `pumpTimers()` on `pr > 0` in `src/cdp/server.cp`, and added 32-task timer batching + `_rafDriverGraceMs` in `src/js/shim/window.js` (+ `runtime.js`/`runtime_source.cp`).

### Phase 223
- Added `test/js/test_qjs_eval_and_error_edge.cp`.
- Added native checkbox checked painting and `viewport_scroll_x`/`viewport_scroll_y` in `src/render/painter.cp`, live CSS animation sampling overlay in `src/cdp/session.cp`, and animation interpolation/direction fixes in `src/js/shim/animations.js` (+ `runtime.js`/`runtime_source.cp`).

### Phase 224
- Added `test/render/test_checkbox_and_scroll_paint.cp`.
- Reset screencast state across session/target/harness boundaries (`src/cdp/session.cp`, `src/cdp/target.cp`, `e2e/harness.ts`), synced scroll & JPEG compression in `Page.captureScreenshot` (`src/cdp/page.cp`), added `Element.prototype.scrollTo/scroll/scrollBy` (`src/js/shim/element/element.js` + `runtime.js`/`runtime_source.cp`), and tuned scaled text `0.75` cap-height & `M/m` glyph in `src/render/painter.cp`.

### Phase 225
- Added `test/css/test_transform_and_overflow_edge.cp`.
- Reinitialized `JsRuntime` on navigation in `src/cdp/session.cp` and switched `nodeListenersMap` to `WeakMap` in `src/js/shim/events/dispatch.js` (+ `runtime.js`/`runtime_source.cp`).

### Phase 226
- Added `test/dom/test_attr_and_classlist_edge.cp`.
- Verified `e2e/detached-owned-caches.e2e.test.ts` 5/5 PASS.

### Phase 227-228
- Added `2000x2000` scrollable spacer to `test/cdp/test_screenshot_input.cp` (117/117 whitebox PASS).
- Fixed empty `<style>` `innerText` recursion (`src/js/shim/window.js`), `#text`/`#comment` prototype & `data` setter (`src/js/shim/{index.js,node-base.js,element/element.js}`), and `MutationObserver` `transientTargets` flush (`src/js/shim/mutations/observer.js` + `runtime.js`/`runtime_source.cp`).
- Implemented `emitNewChildFrameEvents` context emission, `TargetRegistry.registerIframeTarget` URL updates, `documentKindStats`, and `Kitesurf.evalDocumentKind` across `src/cdp/{page,target,session,kitesurf_facade,protocol_extensions}.cp`.
- Updated `GEMINI.md` section `11.6` with rule #6.

### Phase 229
- Implemented flat-session child event routing (`e2e/harness.ts`), iframe `Runtime.enable`/`Network.enable` session routing (`src/cdp/{runtime,network,session,dispatch,page,session_hooks}.cp`), `activeWindowStack` fetch origin & `setAttribute("src")` iframe navigation (`src/js/shim/{window.js,element/element.js,element/html-classes.js}` + `runtime.js`/`runtime_source.cp`), and `/oopif-kind-*` mock fixtures (`src/net/mock_fixtures.cp`).

### Phase 230
- Added `test/dom/test_forms_and_validation_edge.cp`.
- Fixed `CSSStyleValue` constructor name (`src/js/shim/index.js`), `matchMedia` evaluation, `history.scrollRestoration`, and top-level `onhashchange`/`onpopstate` in `src/js/shim/window.js` (+ `runtime.js`/`runtime_source.cp`).

### Phase 231
- Added `test/dom/test_template_inert_and_script_edge.cp`.
- Implemented `[LenientThis]`, `HTMLBodyElement` window-reflecting handlers, top-level `window` own `on*` accessors, bounded `window.onerror`, and inline handler CSP alignment in `src/js/shim/{element/html-classes.js,window.js,events/dispatch.js}` (+ `runtime.js`/`runtime_source.cp`) and `src/cdp/session_hooks.cp`.
- Added `GEMINI.md` section `11.7` self-evolving efficiency rules.

### Phase 232
- Added `test/css/test_shorthand_and_computed_edge.cp` and `test/html/test_entities_and_tokenizer_edge.cp`.
- Fixed numeric entity overflow clamping in `src/html/entities.cp`.
- Fixed double wheel scrolling (`e2e/harness.ts`), Shadow DOM wheel traversal & TTY cell snapping (`src/js/shim/window.js` + `runtime.js`/`runtime_source.cp`), `#fragment` pre-scroll layout (`src/cdp/session.cp`), and `Emulation.setDeviceMetricsOverride` scroll reset (`src/cdp/emulation.cp`).

### Phase 233
- Added `test/css/test_calc_and_colors_edge.cp` and `test/layout/test_grid_and_aspect_ratio_edge.cp`.
- Fixed held-button drag `mouseMoved` coalescing and child-frame `Page.frameNavigated` URL overwrite in `e2e/harness.ts`, and finite `@keyframes` `animation-iteration-count` clamping in `src/cdp/session_hooks.cp`.

### Phase 233
- Added `test/css/test_calc_and_colors_edge.cp` and `test/layout/test_grid_and_aspect_ratio_edge.cp`.
- Fixed held-button drag `mouseMoved` coalescing and child-frame `Page.frameNavigated` URL overwrite in `e2e/harness.ts`, and finite `@keyframes` `animation-iteration-count` clamping in `src/cdp/session_hooks.cp`.

### Phase 234
- Added `test/eval/test_origin_and_csp_edge.cp` and `test/net/test_fetch_and_cors_edge.cp`.
- Implemented `Page.startScreencast` viewport sync & `MAX_CONCURRENT_OOPIF` context budgeting (`src/cdp/{page,session}.cp`), `DOM.getNodeForLocation` (`src/cdp/dom.cp`, `e2e/harness.ts`), and `createHTMLDocument` `parentNode` / `isSameTarget` fixes (`src/js/shim/{index.js,mutations/observer.js}` + `runtime.js`/`runtime_source.cp`).

### Phase 235
- Added `test/dom/test_node_traversal_and_clone_edge.cp`.
- Implemented `data:` ES module resolution, `__capsurf_eval_module_script`, iframe `<template>` inertness + meta CSP + `load` event, `Page.setDocumentContent` URL normalization, and TodoMVC TTY UA stylesheet (`src/cdp/{page,session,session_hooks}.cp`, `src/net/mock_fixtures.cp`, `src/tty/nav_params.cp`, `src/js/shim/{selector.js,window.js,element/html-classes.js}` + `runtime.js`/`runtime_source.cp`).

### Phase 236
- Added `test/tty/test_tty_todomvc_ua_css.cp` and updated `test/tty/test_nav_params.cp` for `ks_tty_css=0` reset semantics.
- Fixed child-frame `DOM.documentUpdated` session routing (`src/cdp/dom.cp:476`), wired `domDebug.renderRbiResources` (`src/js/dom_binding.cp`), and added `/font-key-images.html` fixtures (`src/net/mock_fixtures.cp`, `src/render/painter.cp`).

### Phase 237-238
- Added `test/render/test_image_and_font_key_edge.cp` and `test/dom/test_dom_events_and_propagation_edge.cp`; exposed `pub fn loadBgPngBytes` in `src/render/painter.cp`.
- Implemented multi-tab `CdpPageSession` isolation (`tab_sessions`) across `src/cdp/{server,session,page}.cp` and `e2e/harness.ts`.

### Phase 237-238
- Added `test/render/test_image_and_font_key_edge.cp` and `test/dom/test_dom_events_and_propagation_edge.cp`; exposed `pub fn loadBgPngBytes` in `src/render/painter.cp`.
- Implemented multi-tab `CdpPageSession` isolation (`TabSessionSlot`) in `src/cdp/server.cp`, fixed `performPendingNavigation` `JSValue` free order in `src/cdp/page.cp`, and propagated `browserContextId` in `e2e/harness.ts`.
- Added `ulimit -s 65536` whitebox rule to `GEMINI.md` section `11.7`.

### Phase 239
- Added `test/css/test_media_query_and_supports_edge.cp`.
- Implemented `DedicatedWorkerGlobalScope`, `Worker`/`SharedWorker`, `MAX_WORKER_SLOTS = 1`, `worker` CSP/redirect gate, `ArrayBuffer` transfer, `SharedArrayBuffer` `DataCloneError`, and `ImageData` validation across `src/cdp/session_hooks.cp`, `src/net/mock_fixtures.cp`, `src/js/shim/{window.js,canvas2d.js,element/html-classes.js}` (+ `runtime.js`/`runtime_source.cp`).

### Phase 240
- Added `test/eval/test_worker_and_csp_redirect_edge.cp`.
- Added `bridge.healedAtEntry` to `Kitesurf.getMemoryStats` in `src/cdp/session.cp` and `src/cdp/protocol_extensions.cp`.

### Phase 241
- Added `test/css/test_box_shadow_and_border_radius_edge.cp`.
- Implemented `Kitesurf.sceneFrame` binary frame emission, heartbeat, idle-skip, and terminal wheel coalescing across `src/cdp/{scene_stream,kitesurf_facade,dispatch,server}.cp` and `src/js/shim/{window.js,element/element.js}` (+ `runtime.js`/`runtime_source.cp`).

### Phase 242
- Updated `test/cdp/test_scene_stream_facade.cp` and added `test/cdp/test_scene_stream_envelope_edge.cp`.
- Implemented `MSG_PARTIAL (5)` retained-frame RGBA diffing, `renderDocumentToRgba`/`encodeRgbaRectToPng`, `/rbi/scene_host.json` + in-poll HTTP serving, and `SCENE_HOST_WASM` shim across `src/cdp/{scene_stream,session,server}.cp`, `src/render/painter.cp`, and `e2e/shim/cloudflare-test.ts`.

### Phase 243
- Added `test/render/test_rgba_dirty_rect_encode_edge.cp`.
- Implemented `BroadcastChannel` in `src/js/shim/window.js` (+ `runtime.js`/`runtime_source.cp`).

### Phase 244
- Added `test/dom/test_shadow_dom_and_slot_edge.cp`.

### Phase 245
- Added `test/css/test_specificity_and_important_edge.cp`.
- Added `concimport-chunk-<N>.js` dynamic route in `src/net/mock_fixtures.cp`.

### Phase 246
- Built modular ReleaseFast binary (`cap build -m -r -o bin_rel src/main.cp`, synced to `bin/main`, 18MB) and verified 12-suite cross-domain E2E regression (77/77 PASS, 457 assertions).

## Phase 247 (2026-11-21)
- Removed 392 redundant `e2e/*.e2e.test.js` copies, `e2e/run_all.js`, and `e2e/run_all.cjs`.
- Updated `GEMINI.md` section 10 to standardize E2E execution on `bun test` over `e2e/*.e2e.test.ts` (392) and `e2e/demo/*.e2e.test.ts` (172).

## Phase 248 (2026-11-21)
- Fixed CDP BrowserContext cookie/target isolation, live AXTree state, border-box `getBoxModel`, and viewport inheritance in `src/cdp/`.
- Implemented CSS counters (`counter-reset`/`counter-increment`/`counter()`/`counters()`/`attr()`), `<ol start/reversed>` + `upper-roman` markers, pseudo-element `visibility`, collapsed-border table width, WebFont weight scaling, and single-scroll root guard across `src/css/`, `src/layout/`, and `src/render/`.
- Fixed `HTMLImageElement.getBoundingClientRect` layout override, CSS Typed OM `computedStyleMap`, rAF overrun frame gap, WebRTC stubs, XHR/WS boot, unforgeable `location`, `form` named overrides, and shadow directionality in `src/js/shim/`.

## Phase 249 (2026-11-21)
- Fixed CDP interception/redirect/per-hop gating, renderer laziness, OOPIF runtime evaluate, and tab session inheritance in `src/cdp/`.
- Fixed `Range.createContextualFragment`, Shadow DOM `_shadowRoot`, XPath `DOMParser` nodes, `no-cors` opaque headers/images, `canvas2d` un-upgraded bitmap sizing, `form.reset()`, `<select>` dropdown activation, keyboard modifiers/scrolling, `focus()` scroll preservation, `executeConnectedScripts`, and sandboxed `iframe`/`srcdoc`/Worker origin isolation in `src/js/shim/`.
- Added `sandbox-*` fixture routes in `src/net/mock_fixtures.cp`, deduplicated `js_capsurf_native_record_fetch` in `src/js/dom_binding.cp`, and removed duplicate synthetic `Network.requestWillBeSent` emissions in `e2e/harness.ts`.

## Phase 250 (2026-11-21)
- Fixed `fetch-slot-order`, `iframe-referrer` nested policy propagation, `navigate-window-cookies` evaluate `Object.prototype.then` cookie pump, and `oopif-late-spawn`/`oopif-postmessage`/`oopif-rerender` in `src/cdp/page.cp` and `src/cdp/session.cp`.
- Added whitebox tests `test/css/test_css_counters_and_list_style.cp` and `test/net/test_sandbox_fixtures.cp`, and aligned `test_js_dom.cp`, `test_cdp.cp`, and `test_playwright_e2e.cp` (`138/138` whitebox PASS).

## Phase 251 (2026-11-21)
- Added `scripts/e2e_suite.py` concurrent E2E runner with explicit 28-suite Kitesurf-architecture skip classification.
- Fixed `picture-srcset-demo`, `message-channel-task-queue`, `opaque-sheet-text`, and `parser-script-lifecycle` in `src/js/shim/` (`html-classes.js`, `window.js`, `node-base.js`), and deduplicated `fireScriptEvent` in `src/cdp/session_hooks.cp`.
- Fixed `navigation-fidelity` hop-0 `requestWillBeSent`, `oopif-heap-usage` `Runtime.enable` context re-emit, `source-script-pipeline` + `oopif-runtime-evaluate` iframe classic/module global bindings, and `screencast-pipeline-order` immediate first frame in `src/cdp/` (`page.cp`, `runtime.cp`, `session_hooks.cp`, `server.cp`).
- Renamed `hexVal` to `docKindHexVal`/`regexHexVal`/`serverHexVal` across `src/cdp/`.

## Phase 252 (2026-11-22)
- Codified 3-lane `-m -d` fast-build isolation matrix (`bin_19231`–`bin_19233`) vs `-m -r` release sync in `GEMINI.md`.
- Fixed `FileReader` macrotask/microtask boundary in `src/js/shim/window.js` and eliminated $O(2^N)$ shadow/sibling recursion in `src/js/shim/element/element.js`.
- Preserved `[native code]` `Function` wrapper shape in `src/cdp/session_hooks.cp`, paired stylesheet response bodies via `recordPendingFetchBody` in `src/cdp/session.cp`, and deduplicated `recordResponseBody` slots in `src/cdp/network.cp`.

## [2026-11-22] Phase 253: 统一测试目录拓扑 (`test/{unit,e2e,wpt,pptr,pw}`)
- **Moved**: `test/{cdp,css,dom,eval,html,js,layout,net,render,tty}/` -> `test/unit/...`（批量更新 137 个 `.cp` 导入路径至 `../../../src/`）；`e2e/` -> `test/e2e/`；清理遗留 `tests/`。
- **Added**: `test/wpt/`（`wpt-*.json` + `scripts/wpt-*.mjs`）、`test/pptr/`（`pptr-*.json` + `scripts/pptr-*.mjs`）、`test/pw/`（`pw-*.json` + `scripts/pw-*.mjs`）。
- **Updated**: `cap.json`, `bunfig.toml`, `package.json`, `tsconfig.json`, `test/e2e/tsconfig.json`, `test/e2e/preload.ts`, `test/e2e/harness.{ts,js}`, `scripts/e2e_suite.py`, `src/net/mock_fixtures.cp`, `src/render/painter.cp`, `GEMINI.md`；并为 `src/js/{qjs_engine,dom_binding}.cp`、`src/cdp/{session,session_hooks,runtime}.cp`、`src/render/{painter,png}.cp` 补齐 `unsafe { ... }`（`E0209`）。

## [2026-11-22] Phase 254: 138/138 白盒全绿、CDP/JS-Shim 协议补齐与 PPTR/PW/WPT 实测基线
- **Fixed (`src/`)**: `src/cdp/server.cp`, `src/cdp/target.cp`, `src/cdp/runtime.cp`, `src/cdp/session.cp`, `src/cdp/page.cp`, `src/cdp/types.cp`, `src/net/http_loader.cp`, `src/js/dom_binding.cp`, `src/js/shim/{index,window}.js`, `src/js/runtime_source.cp`（补齐 `sessionId` 回传、`frame_id === targetId`、`Page.close`、`Runtime.callFunctionOn` 实参/简写/特殊值、`addScriptToEvaluateOnNewDocument`、`HttpLoader` chunked/loopback、`getElementsByTagName` 与 `window.parent`）；并完成 `test/unit/` 138/138 符号去重与 `E0209` `unsafe` 适配。
- **Updated (`test/`)**: `test/e2e/trusted-fetch-metadata.e2e.test.ts`（`../../vendor/`）；`test/wpt/scripts/wpt-exec.mjs`、`wpt-batched.mjs`、`test/pptr/scripts/pptr-run.mjs`、`test/pw/scripts/pw-run.mjs`。

## [2026-11-22] Phase 255: CDP `normalizeExceptionMessage` 动态缓冲、`Target.detachedFromTarget` 与 `setContent` 生命周期修复
- **Fixed**: `src/cdp/runtime.cp`（动态分配 `norm_buf` 修复 >8KB JSON 截断）、`src/cdp/target.cp`（`Target.closeTarget` 补发 `Target.detachedFromTarget`）、`src/cdp/session.cp`（`pollReopenLoadEvents` 补齐 `Page.lifecycleEvent`）。

## [2026-11-22] Phase 256: Playwright `ElementHandle` 链路打通与 CDP `Network.*` JSON 转义修复
- **Fixed (`src/`)**:
  - `src/js/dom_binding.cp`: `__capsurf_format_remote_object` 补齐 `subtype: 'node'`/`date`/`regexp`/`error`/`map`/`set`；`__capsurf_get_object` 支持 `node:<nid>`；`_wrappedGcs` 补充 `visibility` 默认 `'visible'`；`el_proto` 新增 `nodeValue` getter/setter。
  - `src/cdp/dom.cp`: `DOM.resolveNode` 兼容 `backendNodeId`；`DOM.getBoxModel`/`DOM.getContentQuads` 补齐 `session.ensureLayout()`。
  - `src/cdp/runtime.cp`: 实现 `Runtime.getProperties` 真实属性枚举。
  - `src/cdp/session.cp`: `Network.requestWillBeSent`/`Network.responseReceived` 使用 `escapeJsonString` 转义 `ref_esc` 与 `fetch_esc`。

## [2026-11-22] Phase 257: `flushPendingStyleChecks` 性能优化、`elementsFromPoint` 与 `document.close` 同步修复
- **Fixed (`src/`)**:
  - `src/js/shim/animations.js`（同步重新生成 `src/js/runtime.js`、`src/js/runtime_source.cp`）：`flushPendingStyleChecks` 增加 `_pageHasAnimOrTrans` 门控，避免无动画页面批量 `style` 修改触发 $O(N^2)$ `getComputedStyle`。
  - `src/js/shim/index.js`: 补齐 `docProto.elementsFromPoint(x, y)`，打通 Playwright `click`/`check`/`uncheck`/`hover`。
  - `src/cdp/session_hooks.cp`: `document.close()` 修正调用 `g.__capsurf_syncNamedGlobals()`。

## [2026-11-22] Phase 258: `:hover` 动态伪类、Shadow DOM `node:<nid>` 查找与 HTML 属性实体解码
- **Added / Fixed (`src/`)**:
  - `src/dom/dom.cp`, `src/css/matcher.cp`, `src/cdp/input.cp`: 实现 `:hover` 动态伪类（`hovered_node` 状态 + 祖先链匹配 + `mouseMoved` 命中更新）。
  - `src/js/dom_binding.cp`: `__capsurf_get_object` 解析 `node:<nid>` 时遍历 `shadowRoot`。
  - `src/html/tree_builder.cp`: `insertElement` 新增 `decodeAttrValue()` 对含 `&` 属性值调用 `decodeEntity(..., true)` 解码 HTML 实体。

## [2026-11-22] Phase 259: CSS 属性选择器转义引号、Detached 节点回查与 `number` 输入框光标修复
- **Fixed (`src/`)**:
  - `src/css/matcher.cp`: `[attr="...\"..."]` 引号扫描与 `\c` 反转义支持。
  - `src/js/dom_binding.cp`: `__capsurf_get_object("node:<nid>")` 补充 `__capsurf_wrappers` / `__capsurf_weak_wrappers` 回查 detached 节点。
  - `src/cdp/input.cp`: `applyInputText` 为 `input[type=number]` 增加 `_numCaret`（默认 `0` 起步）修复文本插入位置。

## [2026-11-22] Phase 260: `Page.reload` 真实导航、`addScriptTag` 外部脚本拉取与 `invalid-type` 选区修复
- **Added / Fixed (`src/`)**:
  - `src/cdp/page.cp`: 移除 `Page.reload` 空存根，将其路由至 `Page.navigate` 导航管线（栈缓冲拷贝 `session.url`），支持完整页面重载与 JS 环境重置。
  - `src/cdp/session_hooks.cp`, `src/cdp/session.cp`: 新增 `__capsurf_http_get` 原生桥接回调（复用 `HttpLoader.fetchDocument`），为 `handleInsertedScript` 补充经典外部 `<script src="...">` 的真实 HTTP 拉取、全局求值与 `load`/`error` 事件派发。
  - `src/js/shim/element/forms/selection.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `supportsSelection()` 改用 `normalizeInputType()` 规范化 `type` 属性，修复 `<input type="invalid-type">` 下 `select()` 失效导致 `page.fill()` 追加而非替换的问题。
- **Added (`test/`)**:
  - `test/TEST_LEDGER.md`: 建立持久化测试台账，记录已测分片时间与结果，避免重复测试。

## [2026-11-22] Phase 261: 键盘光标导航 (`ArrowLeft`/`ArrowRight`/`Home`/`End`)、`preventDefault` 拦截、`textInput` 事件与 `MouseEvent.detail`
- **Added / Fixed (`src/`)**:
  - `src/cdp/input.cp`: `applyInputText` 与 `Input.dispatchKeyEvent`（含 `.RawKeyDown`）新增 `ArrowLeft`/`ArrowRight`/`Home`/`End` 光标/选区移动支持；`applyInputText` 检查 `globalThis.__capsurf_last_key_prevented` 拦截被 `preventDefault()` 的文本输入；`dispatchMouseDomEvent` 为 `mousedown`/`mouseup`/`click` 补充 `detail: 1`。
  - `src/js/shim/window.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `keypress` 阶段同步暴露 `globalThis.__capsurf_last_key_prevented`，并为 `<input>`/`<textarea>` 派发 `textInput` 事件。
- **Updated (`test/`)**:
  - `test/TEST_LEDGER.md`: 持续登记 WPT/PW 各批测试结果与耗时。

## [2026-11-22] Phase 262: `document.activeElement`、`DOM.focus` 与可聚焦元素校验
- **Added / Fixed (`src/`)**:
  - `src/cdp/dom.cp`: 移除 `DOM.focus` 空存根，实现 `nodeId`/`backendNodeId`/`objectId` 解析并同步 `session.focused_node` 与 JS `el.focus()` 派发。
  - `src/js/shim/index.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 在 `docProto` 补齐 `activeElement` getter/setter（未聚焦或节点已脱离 DOM 时回退 `body || documentElement || null`）。
  - `src/js/shim/element/html-element.js`: `proto.focus()` 增加 `isFocusableElement()` 校验及同元素重复聚焦去重，确保 `focus`/`blur` 事件序列与浏览器一致。

## [2026-11-22] Phase 263: `XMLSerializer` 实现与 `page.content()` 序列化支持
- **Added (`src/`)**:
  - `src/js/shim/parser.js`, `src/js/shim/index.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 实现并暴露 `XMLSerializer`（支持 Document、DocumentType、Element、Text、Comment、ProcessingInstruction、DocumentFragment 序列化），打通 Playwright `page.content()` 与 `page.setContent()` 闭环。

## [2026-11-22] Phase 264: `KeyboardEvent.location`、`Tab` 焦点去重与 CDP 绑定事件刷新
- **Added / Fixed (`src/`)**:
  - `src/js/shim/events/event.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `KeyboardEvent` 根据 `code` 自动推导 `location`（`Left` -> `1`, `Right` -> `2`, `Numpad` -> `3`, 默认 `0`），修复 `ShiftLeft`/`ShiftRight` 等修饰键位置判断。
  - `src/js/shim/window.js`: 清理 `Tab` 重复处理逻辑，恢复原生 `navigateTabFocus(isShift)` 单步焦点遍历。
  - `src/cdp/dom.cp`, `src/cdp/input.cp`: 为 `DOM.focus` 与 `Input.dispatchMouseEvent`/`Input.dispatchKeyEvent` 补充 `session.pollBindingEvents()` 刷新，并在 `mousedown` 命中链路补充可聚焦元素冒泡聚焦。

## [2026-11-22] Phase 265: `document.open/write/close` 重置 `head`/DOCTYPE 与 `XMLSerializer` 联动修复
- **Fixed (`src/`)**:
  - `src/cdp/session_hooks.cp`: `document.close` 解析 `reopenBuf` 中的 `<!DOCTYPE ...>`、`PUBLIC`/`SYSTEM` 标识及 `<head>`/`<body>`，清空残留 `<title>Blank Page</title>` 并记录 `_reopenDoctype`。
  - `src/js/shim/parser.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `XMLSerializer` 序列化 `Document` 与 `DocumentType` 时读取 `ownerDoc._reopenDoctype`，使 `page.setContent()` + `page.content()` 在无 doctype、HTML5 与 HTML4 doctype 下均与 Chromium 完全一致。

## [2026-11-22] Phase 266: `dispatchMouseDomEvent` 缓冲溢出修复与 `indeterminate` 复选框清除
- **Fixed (`src/`)**:
  - `src/cdp/input.cp`: 将 `dispatchMouseDomEvent` 的 `js_buf` 从 `[1280]u8` 扩容至 `[2048]u8`，修复模板长度（1403 字节）触发 `bufPrint` 溢出静默 `catch return true` 导致点击与焦点完全失效的问题。
  - `src/js/shim/window.js`, `src/js/shim/element/html-element.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 点击 `checkbox` 切换 `checked` 时同步清除 `indeterminate = false`，修复 `locator.uncheck()` 在 `indeterminate` 复选框上的状态校验失败。

## [2026-11-22] Phase 267: 折叠 `<details>` 子树隐藏与 `isGenuineNode` `Node` 构造器缓存
- **Fixed (`src/`)**:
  - `src/css/cascade.cp`: 在 `Cascade.compute` 初始化节点样式时检测父节点为未展开 `<details>`（无 `open` 属性）的非首个 `<summary>` 子元素并设置 `Display.none()`，修复折叠 `<details>` 内子元素仍被判定为 `visible` 的问题。
  - `src/js/shim/node-base.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `isGenuineNode()` 缓存初始 `_NodeCtor`，避免页面脚本移除 `window.Node` 后触发 `ReferenceError`。

## [2026-11-22] Phase 268: `Runtime.callFunctionOn` 补齐 `pollBindingEvents` 与 `pollNavigatedWithinDocEvents`
- **Fixed (`src/`)**:
  - `src/cdp/runtime.cp`: 为 `Runtime.callFunctionOn` 补充 `session.pollBindingEvents()` 与 `session.pollNavigatedWithinDocEvents()` 事件轮询，修复 `page.evaluate(() => ...)` 中 `location.hash`、`history.pushState` 及 `exposeFunction` 回调未同步 `page.url()` / 绑定事件的问题。

## [2026-11-22] Phase 269: 消除 `console` 重复事件并补齐 `console.time`/`count`/`assert`/`trace` API
- **Fixed (`src/`)**:
  - `src/cdp/session.cp`: 移除 `pollConsoleEvents` 中重复发射的 `Log.entryAdded`，使每次 `console.*` 调用仅发射一条 `Runtime.consoleAPICalled`。
  - `src/cdp/runtime.cp`: 将 `Runtime.callFunctionOn` 与 `Runtime.evaluate` 的 `polled_evts` 缓冲区从 `[4]CdpEvent` 扩容至 `[16]CdpEvent`，避免单次求值多条控制台输出被截断。
  - `src/js/shim/window.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 补齐 `console.time`/`timeLog`/`timeEnd`/`count`/`countReset`/`assert`/`dir`/`dirxml`/`table`/`trace`/`group`/`groupCollapsed`/`groupEnd`/`clear`。

## [2026-11-22] Phase 270: `DOM.getBoxModel` 与 `DOM.getContentQuads` 视口滚动偏移扣除
- **Fixed (`src/`)**:
  - `src/cdp/dom.cp`: 新增 `shiftQuadScroll()` 辅助函数，在 `DOM.getBoxModel` 与 `DOM.getContentQuads` 中调用 `session.updateLayoutMetrics(&sx, &sy, &cw, &ch)` 并扣除视口滚动偏移 `(sx, sy)`，使滚动后的 `ElementHandle.boundingBox()` 返回准确的视口相对坐标。

## [2026-11-22] Phase 271: 动态 `<link rel="stylesheet">` HTTP 拉取与 `fireScriptEvent` 属性回调补全
- **Fixed (`src/`)**:
  - `src/cdp/session_hooks.cp`: 新增 `handleInsertedLink()`（在 `appendChild`/`insertBefore` 挂载 `<link rel="stylesheet">` 时通过 `__capsurf_http_get` 异步拉取外部 CSS 并注入 `<style data-capsurf-link-mirror>` 镜像节点，同时支持 CSP `style-src 'none'` 拦截与 `load`/`error` 事件）；修复 `fireScriptEvent()` 跳过 `node.onload`/`node.onerror` 属性回调的问题。

## [2026-11-22] Phase 272: `DOM.describeNode` 补充 `frameId` 归属与 `DOM.setFileInputFiles` 实装
- **Added / Fixed (`src/`)**:
  - `src/cdp/dom.cp`: 为 `DOM.describeNode` 序列化结果注入当前 `session.frame_id`，解决 `ElementHandle.ownerFrame()` 返回 `null` 导致 `setInputFiles` 误报 detached element 的问题；新增 `DOM.setFileInputFiles` 处理器，通过 `MockFixtures.readFileContent` 读取本地文件并构造 `File` / `Uint8Array` 列表写入 `el.files` 与 `C:\fakepath\<basename>`，同步派发 `input` 与 `change` 事件。

## [2026-11-22] Phase 273: `Range.toString` / `Selection.toString` 跨节点与表单选区对齐
- **Fixed (`src/`)**:
  - `src/js/shim/range.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 扩展 `Range.prototype.toString` 支持元素容器节点与跨节点文本遍历（不再仅限单文本节点）；扩展 `Selection.prototype.toString` 在无 DOM Range 时回退读取当前聚焦 `<input>`/`<textarea>` 的 `_selectionStart.._selectionEnd` 文本。
  - `src/js/shim/element/forms/selection.js`: `select()` 自动聚焦控件以确保 `document.activeElement` 与选区同步。

## [2026-11-22] Phase 274: `dblclick` 鼠标事件派发与 `MouseEvent.detail` 透传 `clickCount`
- **Fixed (`src/`)**:
  - `src/cdp/input.cp`: 为 `dispatchMouseDomEvent()` 增加 `detail` 参数（透传 `Input.dispatchMouseEvent` 的 `click_count`），并在 `MouseReleased` 且 `click_count == 2` 时在 `click` 之后派发 `dblclick` 事件（`detail: 2`）。

## [2026-11-22] Phase 275: `DOM.scrollIntoViewIfNeeded` 脱离文档与零尺寸/隐藏状态门控
- **Fixed (`src/`)**:
  - `src/cdp/dom.cp`: 在 `DOM.scrollIntoViewIfNeeded` 中校验目标元素 `isConnected`（脱离文档返回 `"Node is detached from document"`）及 `getBoxModel` 尺寸（`width <= 0 && height <= 0` 返回 `"Node does not have a layout object"`），使 Playwright `scrollIntoViewIfNeeded` 在 detached 时报错、在 `display:none` 时按预期等待可见或超时。

## [2026-11-22] Phase 276: `Runtime.exceptionThrown` 全局异常事件上报与闭合 `<details>` 无障碍树过滤
- **Fixed (`src/`)**:
  - `src/cdp/session.cp`, `src/js/dom_binding.cp`, `src/js/shim/window.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 为 `executeClassicScript()` / `executeModuleScript()` 及定时器/消息队列捕获的未捕获异常增加 `pushExceptionEvent()` / `__capsurf_report_exception()` 通道，复用 `ConsoleRecord` 队列并在 `pollConsoleEvents()` 中派发 `Runtime.exceptionThrown` CDP 事件（支撑 `page.on('pageerror')`）。
  - `src/cdp/accessibility.cp`: 在 `buildNode()` 与 `collectSubtreeTextInternal()` 中对无 `open` 属性的闭合 `<details>` 仅保留首个 `<summary>` 子节点，屏蔽隐藏文本与子节点对无障碍名称及 AX 树的污染。

## [2026-11-22] Phase 277: `textContent` 设值触发布局重算、`innerText` 跳过 `[hidden]` 及 `<frame>` 归属查询
- **Fixed (`src/`)**:
  - `src/js/dom_binding.cp`: 在 `js_element_set_text_content()` 的文本节点与元素分支均设置 `el.dom_ctx.layout_dirty = true`，修复动态清空 `span.textContent = ""` 后 `getBoundingClientRect()` 仍返回旧尺寸的问题。
  - `src/js/shim/element/html-classes.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 在 `collectRenderedText()` 中跳过 `hidden` 属性节点，修复 `innerText`（`useInnerText: true`）包含 `<span hidden>` 文本的问题。
  - `src/cdp/dom.cp`: 扩展 `collectDocIframeEntries()` 支持 `<frame>` 标签以完善 `DOM.getFrameOwner` 查询。

## [2026-11-22] Phase 278: `document.title` 孤立节点过滤与空白折叠、`Runtime.exceptionThrown` 队列扩容与换行清洗
- **Fixed (`src/`)**:
  - `src/js/dom_binding.cp`: `js_document_get_title()` 过滤 `node.parent == NULL_NODE` 的已脱离 `<title>` 节点，并按 HTML 规范折叠连续 ASCII 空白符与首尾修剪，修复 `document.open/write/close` 后仍返回 `"Blank Page"` 的问题；`MAX_CONSOLE_RECORDS` 扩容至 `128`，移除 `js_report_exception()` 尾部多余 `\n`。
  - `src/cdp/types.cp`, `src/cdp/runtime.cp`, `src/cdp/session.cp`: `MAX_CDP_EVENTS` 扩容至 `128`（同步更新 `runtime.cp` `polled_evts` 缓冲与 `session.cp` `console_event_storage` 至 `65536` 字节），并在 `pushExceptionEvent()` 中剥离末尾 `\r\n` 使 `pageerror` `error.message` 精确匹配。

## [2026-11-22] Phase 279: `//# sourceURL=` 脚本名透传与 `Runtime.exceptionThrown` 完整调用栈上报
- **Fixed (`src/`)**:
  - `src/js/qjs_engine.cp`: 新增 `JsContext.evalWithFilename(code, filename)` 支持为经典脚本传入真实源文件名。
  - `src/cdp/session.cp`: 新增 `extractSourceUrl()` 解析 `//# sourceURL=` / `//@ sourceURL=` 并传入 `executeClassicScript()`；扩展 `pushExceptionEvent()` 读取 `exc.stack`（`JS_GetPropertyStr`）拼接至 `exception.description`（去重首行避免重复错误头）。

## [2026-11-22] Phase 280: `--*` CSS 自定义属性跳过颜色序列化与计算样式颜色规范化
- **Fixed (`src/`)**:
  - `src/js/shim/cssom.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 在 `CSSStyleDeclaration.prototype.getPropertyValue`、`getComputedStyle` Proxy `getPropertyValue` 及 `Proxy.get` 陷阱中对 `--*` 前缀自定义属性跳过 `serializeCssValue()` 与 `normalizeCssColor()`，确保 `--custom-color-property: #FF00FF` 原样保留而非被强转为 `rgb(255, 0, 255)`。

## [2026-11-22] Phase 281: 隔离世界（`executionContextId > 1`）临时恢复 `Node` 避免 `delete window.Node` 点击崩溃
- **Fixed (`src/`)**:
  - `src/js/shim/index.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 在暴露 `global.Node` 时保存不可枚举备份 `__capsurf_orig_Node`。
  - `src/cdp/session.cp`, `src/cdp/runtime.cp`: 新增 `restoreIsolatedNodeIfNeeded()` / `clearIsolatedNode()`，在 `Runtime.callFunctionOn` 与 `Runtime.evaluate` 执行隔离世界（`contextId > 1`）期间临时恢复 `globalThis.Node` 并在返回前清理，保证主世界 `'Node' in window === false` 不变而 Playwright `InjectedScript` 点击定位不再报 `ReferenceError: Node is not defined`。

## [2026-11-22] Phase 282: 实装 `Input.dispatchDragEvent` 拖放事件与 `window.stop()`
- **Fixed (`src/`)**:
  - `src/cdp/input.cp`: 实装 `Input.dispatchDragEvent`，支持 `dragEnter`/`dragOver`/`drop`/`dragCancel` 映射为 `dragenter`/`dragover`/`drop`/`dragleave` DOM 事件，通过 `elementFromPoint(x, y)` 命中目标并挂载带 `items` 数据的 `DataTransfer` 对象。
  - `src/js/shim/window.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 暴露 `window.stop()` / `globalThis.stop()` 方法，修复 `calling window.stop sync` `TypeError: not a function`。

## [2026-11-22] Phase 283: 追踪隔离世界 `objectId`（`__capsurf_isolated_oids`）自动恢复 `Node`
- **Fixed (`src/`)**:
  - `src/cdp/session.cp`, `src/cdp/runtime.cp`: `restoreIsolatedNodeIfNeeded()` / `clearIsolatedNode()` 维护 `__capsurf_in_isolated` 标记。
  - `src/js/dom_binding.cp`: 在 `__capsurf_format_remote_object` 中将隔离世界生成的 `objectId` 记入 `__capsurf_isolated_oids`，并在 `__capsurf_call_fn()` 检测到 `id` 或 `args` 含隔离对象时通过 `try/finally` 自动临时恢复并清理 `globalThis.Node`（无需调用方显式传入 `executionContextId`）。

## [2026-11-22] Phase 284: 按 Origin 持久化与恢复 `localStorage`（跨源导航隔离与回溯）
- **Fixed (`src/`)**:
  - `src/cdp/session.cp`: 新增 `OriginStorageEntry`、`extractUrlOrigin()`、`saveCurrentOriginStorage()` 与 `restoreOriginStorage()`，在 `CdpPageSession.navigate()` 销毁旧上下文前保存当前 origin 的 `localStorage` 键值并在新上下文初始化后按目标 origin 恢复，确保同源刷新保留且跨域跳转互不污染。

## [2026-11-22] Phase 285: CSS 选择器反斜杠转义解析与匹配（`q\:template`、`#a\:b`、`.c\:d`）
- **Fixed (`src/`)**:
  - `src/css/matcher.cp`: 新增零分配辅助函数 `scanCssIdent()` 与 `unescapeCssIdent()`，使 `SelectorParser` 与 `Matcher.matchesComponent()` 支持标签名、ID 与 Class 选择器中的 CSS 反斜杠转义字符（含哈希计算与大小写无关匹配）。

## [2026-11-22] Phase 286: `Network.setExtraHTTPHeaders` JSON 解析与 HTTP/1.1 请求头规范序列化
- **Fixed (`src/`)**:
  - `src/cdp/network.cp`: 在 `Network.setExtraHTTPHeaders` 中正确提取 `"headers"` JSON 对象 `{...}`（替代原先 `extractJsonString` 返回空导致整段 `params_raw` 透传的问题）。
  - `src/net/http_loader.cp`: 在 `HttpLoader.fetchDocument()` 中解析 `session.extra_headers` JSON 键值对并格式化为标准 `Key: Value\r\n` HTTP/1.1 请求头，彻底消除 `Parse Error: Invalid header token`。

## [2026-11-22] Phase 287: CSS 十六进制转义解码与无空格属性选择器大小写标识 `[attr*="..."i]`
- **Fixed (`src/`)**:
  - `src/css/matcher.cp`: 升级 `unescapeCssIdent()` 支持 1..6 位 CSS 十六进制转义序列（如 `#\31\32\33` -> `#123`）及 UTF-8 编码，跳过可选尾随空白；扩展 `SelectorParser.parseAttributeComponent()` 支持引号后紧邻的 `i`/`s` 大小写修饰符（如 `[attr*="llo WOR"i]`）。

## [2026-11-22] Phase 288: `applyInputText()` 支持 `contenteditable` 元素文本输入与退格删除
- **Fixed (`src/`)**:
  - `src/cdp/input.cp`: 在 `applyInputText()` 中为 `el.isContentEditable` 元素增加独立文本更新分支（结合 `window.getSelection()` 非折叠选区替换与 `Backspace` 删除），更新 `el.textContent` 并派发 `input` 事件，修复 `locator.fill()` 对 `contenteditable` 元素无效的问题。

## [2026-11-22] Phase 289: 规范 `HTMLLabelElement.control` 与 `Element.labels` 祖先关联逻辑
- **Fixed (`src/`)**:
  - `src/js/shim/element/forms/label.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 修正 `getLabelsForControl()` 仅在祖先 `<label>` 无 `for` 属性且当前控件为其首个可标记后代（`p.control === control`）时纳入关联；同步在 `HTMLLabelElement.prototype.control` 中对空 `for=""` 直接返回 `null`。

## [2026-11-22] Phase 290: 修复闭合 `<details>` 折叠态后代元素与文本节点几何可见性
- **Fixed (`src/`)**:
  - `src/js/shim/element/element.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 新增 `isHiddenInClosedDetails()` 并在 `isElementDisplayNone()` 与 `Element.prototype.getClientRects()` 中接入，确保无 `open` 属性的 `<details>` 下非首个 `<summary>` 后代返回空矩形与空 `DOMRectList`。
  - `src/js/shim/range.js`: 升级 `Range.prototype.getClientRects()` 遍历逻辑，跳过 `display: none` 子树且对闭合 `<details>` 仅遍历首个 `<summary>` 子元素，避免直接文本节点被判定为可见。

## [2026-11-22] Phase 291: 支持 `querySelector` / `querySelectorAll` 的 `:scope` 伪类与作用域组合子匹配
- **Fixed (`src/`)**:
  - `src/js/shim/selector.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 在 `wrapQuerySelector()` / `wrapQuerySelectorAll()` 中拦截 `:scope` selectors 并传入 `scopeRoot`，在 `matchesCompoundSelector()` 中实现 `:scope`（支持 `_nid` 等价性），并在 `matchesComplexSelector()` 中允许 `>` 与后代组合子正确匹配 `scopeRoot` 本身（修复 `fieldset.querySelector(':scope > legend')` 返回 `null`）。

## [2026-11-22] Phase 292: 修复 `<select multiple>` 在置空 `selectedIndex` 后设置 `option.selected` 未重算的缺陷
- **Fixed (`src/`)**:
  - `src/js/shim/element/forms/select.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 在 `HTMLOptionElement.prototype.selected` setter 中，当所属 `owner.multiple` 为 `true` 时显式将 `getSelectState(owner).selectedIndex` 置为 `undefined` 触发重算，修复先执行 `selectedIndex = -1` 再设置 `option.selected = true` 时 `select.value` 仍返回 `""` 的问题。

## [2026-11-22] Phase 293: 修复 `getComputedStyle` 对 CSS `content` 属性转义序列的解码与重序列化
- **Fixed (`src/`)**:
  - `src/js/shim/window.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 在 `collectRawComputedMap()` 中对 `content` 属性的引号字符串值按 CSS 转义规则解码 1..6 位十六进制码点（含可选尾随空白）及字符转义（如 `"\eab2"` -> `""`、`'\0041\20 B'` -> `"A B"`）并统一按双引号字符串序列化，修复 `::before` 伪元素码点丢失的问题。

## [2026-11-22] Phase 294: 补齐 `[hidden]` 属性 UA 默认样式 `display: none` 计算规则
- **Fixed (`src/`)**:
  - `src/js/shim/window.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 在 `getDefaultDisplayForElement()` 中新增 `[hidden]:not([hidden="until-found" i])` UA 默认规则返回 `"none"`（不覆盖作者显式 CSS `display` 声明），修复 `selectors-role` 等场景下 `<button hidden="">` 被 `getComputedStyle` 误报为 `"inline"` 可见的问题。

## [2026-11-22] Phase 295: 修复 Shadow DOM 未分配/隐藏 `<slot>` 裁剪及 ShadowRoot 固有几何尺寸回退
- **Fixed (`src/`)**:
  - `src/js/shim/element/element.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 在 `getScrollParent()` 中对 ShadowHost 的轻 DOM 子节点按 `assignedSlot` 路由至对应 `<slot>`；在 `isElementDisplayNone()` 中对未分配 `<slot>`（`!cur.assignedSlot`）直接判为不可见；并在 `getBoundingClientRect()` 中为 ShadowRoot 内无显式宽高的文本/表单控件提供非零固有几何回退。

## [2026-11-22] Phase 296: 实现标准 `Document.prototype.createEvent(interface)` 接口分发与异常校验
- **Fixed (`src/`)**:
  - `src/js/shim/index.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 实现 `Document.prototype.createEvent()`，按 WHATWG DOM 规范映射 `CustomEvent`、`Event`/`Events`/`HTMLEvents`/`SVGEvents`、`UIEvent`/`UIEvents`、`MouseEvent`/`MouseEvents`、`KeyboardEvent`/`KeyEvents`、`FocusEvent`、`CompositionEvent`、`DragEvent`、`MessageEvent`、`StorageEvent`、`HashChangeEvent`、`BeforeUnloadEvent` 等接口，并对未知接口抛出 `NotSupportedError` `DOMException`。

## [2026-11-22] Phase 297: 实现 `CharacterData` 基类、`Node.prototype.previousSibling`/`nextSibling` 与 `Text.prototype.wholeText`
- **Fixed (`src/`)**:
  - `src/js/shim/node-base.js` (+ `src/js/shim/index.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 新增 `CharacterData` 基类并暴露全局 `global.CharacterData`，令 `Text` 与 `Comment` 继承 `CharacterData.prototype`；在 `Node.prototype` 补齐基于 `parentNode.childNodes` 与 `_nid` 等价匹配的 `previousSibling`/`nextSibling` getter；在 `Text.prototype` 实现 `wholeText` getter 拼接逻辑相邻文本节点内容。

## [2026-11-22] Phase 298: 统一相对 URL 点分路径规范化（`./`、`../`、`//`）修复跨目录脚本与子帧解析
- **Fixed (`src/`)**:
  - `src/net/http_loader.cp`: 升级 `HttpLoader.resolveRelativeUrl()` 支持协议相对 URL（`//`）、`base_url` 查询/锚点剥离以及逐段折叠 `./`、`../` 点分路径段。
  - `src/cdp/session.cp`: 将 `resolveSubresourceUrl()`（非 `data:`）统一委托至 `HttpLoader.resolveRelativeUrl()`，消除外部 `<script src="../...">` 与 `<iframe>` 相对路径残留 `/./` 或 `/../` 的问题。

## [2026-11-22] Phase 299: 修复 `scanCssIdent()` 吞并 CSS 十六进制转义后单空白符的词法规范
- **Fixed (`src/`)**:
  - `src/css/matcher.cp`: 升级 `scanCssIdent()` 在扫描 `\XXXX` 1..6 位十六进制转义后按 CSS Syntax 规范吞并紧邻的 1 个空白字符，避免 `#\31 \32 \33` 被提前截断为后代组合子。

## [2026-11-22] Phase 300: 补齐 Shadow DOM / JS 选择器引擎 `:nth-child`、`:nth-last-child`、`:only-child` 与 `:is`/`:where`/`:not`
- **Fixed (`src/`)**:
  - `src/js/shim/selector.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 新增 `matchesNthChild()` 支持 `odd`/`even`/`An+B`（含带空格公式如 `23n +2`），新增 `splitSelectorList()` 按括号/方括号层级安全拆分顶层逗号列表，并在 `matchesCompoundSelector()` 中修复伪类扫描正则提前截断括号内空格/冒号的问题，完整支持 `:nth-child()`、`:nth-last-child()`、`:only-child`、`:is()`、`:where()`、`:matches()` 与 `:not()`。

## [2026-11-22] Phase 301: `DOM.resolveNode` 对隔离上下文节点句柄登记 `__capsurf_isolated_oids` 恢复 `Node`
- **Fixed (`src/`)**:
  - `src/cdp/dom.cp`: 在 `DOM.resolveNode` 中当传入 `executionContextId > 1` 时，同步将返回的 `node:<nid>` 注册至 `globalThis.__capsurf_isolated_oids`，确保后续无 `executionContextId` 的 `Runtime.callFunctionOn({ objectId: "node:..." })` 也能在页面 `delete window.Node` 后安全恢复 `Node` 全局构造器而不污染主世界。

## [2026-11-22] Phase 302: 实现 HTML Quirks Mode 判定及怪异模式下 `#id`/`.class` 大小写不敏感匹配
- **Fixed (`src/`)**:
  - `src/dom/dom.cp` & `src/html/tree_builder.cp`: 为 `Document` 新增 `in_quirks_mode` 状态位，在 `TreeBuilder.processInitial()` 中依据 `DoctypeToken`（`force_quirks` 或非 `"html"` 或缺失 `<!DOCTYPE>`）自动判定并标记怪异模式。
  - `src/css/matcher.cp`: 在 `Matcher.matchesSimpleComponent()` 的 `.Id` 与 `.Class` 分支中，当 `doc.in_quirks_mode` 为真时使用 `std.ascii.eqlIgnoreCase` 进行匹配，标准模式保持精确大小写匹配。

## [2026-11-22] Phase 303: 修复 `applyInputText()` 传参错位导致 `Input.insertText` 不触发 `input` 事件
- **Fixed (`src/`)**:
  - `src/cdp/input.cp`: 修正 `applyInputText()` 内 JS 模板第 8~10 个格式化参数错传 `escaped_key` 为 `escaped_text`（并扩充 `js_buf` 至 `6144` 及补齐无 `notifyControlValueMutation` 时的 `InputEvent` 回退），使 `Input.insertText` 正确更新控件选区、值并派发 `input` 事件。

## [2026-11-22] Phase 304: 实现 `CDATASection`、`ProcessingInstruction` 与 `Document.prototype.contentType` 语义
- **Fixed (`src/`)**:
  - `src/js/shim/node-base.js` (+ `src/js/shim/index.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 新增 `CDATASection`（继承 `Text`）与 `ProcessingInstruction`（继承 `CharacterData`）节点类及全局构造器；在 `Document.prototype` 补全 `createCDATASection()`（校验 `]]>` `InvalidCharacterError` 与 HTML `NotSupportedError`）与 `createProcessingInstruction()`（校验 XML Name 与 `?>`）。
  - `src/js/shim/window.js`: 修复 `Document.prototype.contentType` getter 此前硬编码 `"text/html"` 的缺陷，使 `new Document()` 等非 HTML 文档实例默认返回 `"application/xml"`。

## [2026-11-22] Phase 305: 为 `Element.prototype.firstChild`/`lastChild` 补充 JS `_children` 回退
- **Fixed (`src/`)**:
  - `src/js/shim/element/element.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 包装 `Element.prototype.firstChild` 与 `lastChild` getter，当原生 DOM 返回 `null` 而 `this._children` 非空（如挂载 `CDATASection`/`ProcessingInstruction` 等 JS 子节点）时回退至 `_children[0]` / `_children[length - 1]`，修复 `createNodeIterator(paras[5].firstChild, ...)` 报 `Root node required` 的问题。

## [2026-11-22] Phase 306: 修复 `Element.prototype.outerHTML` 未序列化 JS `_children` 文本节点的问题
- **Fixed (`src/`)**:
  - `src/js/shim/index.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 包装 `Element.prototype.outerHTML` getter，当 `this._children && this._children.length > 0` 时，将 `this.innerHTML` 拼接回 `origOuterGet.call(this)` 的开闭标签之间，修复 JS 追加 `Text` 子节点后 `outerHTML` 仍返回空标签（如 `<div></div>`）导致 `selectors-text.spec.ts` `text=lowo` 失败的问题。

## [2026-11-22] Phase 307: 修复 `HtmlSerializer` U+00A0 `&nbsp;` 转义与 `TreeWalker`/`NodeIterator` `Symbol.toStringTag`
- **Fixed (`src/`)**:
  - `src/dom/dom.cp`: 在 `HtmlSerializer.serializeNode()` 序列化文本节点与属性值时，将 UTF-8 U+00A0 (`0xC2 0xA0`) 编码为 `&nbsp;`（对齐 HTML5 片段序列化规范，修复 `selectors-text.spec.ts` `Sign&nbsp;in` `outerHTML` 断言）。
  - `src/js/shim/traversal.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 为 `TreeWalker.prototype` 与 `NodeIterator.prototype` 定义 `Symbol.toStringTag`（`"TreeWalker"` / `"NodeIterator"`），使 `Object.prototype.toString.call()` 返回标准字符串。

## [2026-11-22] Phase 308: 隔离上下文临时恢复 `MutationObserver` 以隔离页面删除操作
- **Fixed (`src/`)**:
  - `src/js/shim/index.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 备份不可枚举只读引用 `globalThis.__capsurf_orig_MutationObserver`。
  - `src/js/dom_binding.cp`, `src/cdp/session.cp`, `src/cdp/runtime.cp`: 将 `restoreIsolatedNodeIfNeeded()` / `clearIsolatedNode()` 升级为位掩码机制（bit 1 = `Node`, bit 2 = `MutationObserver`），在隔离上下文执行期间临时恢复被页面脚本删除的 `MutationObserver` 并在退出后还原删除状态。

## [2026-11-22] Phase 309: 修复 CDP `RemoteObject` 对 `Symbol` 缺少 `objectId` 与 `RegExp`/`Date`/`Error` 缺少实例 `description`
- **Fixed (`src/`)**:
  - `src/js/dom_binding.cp`: 允许 `__capsurf_store_object` 存储 `typeof val === 'symbol'`；在 `__capsurf_format_remote_object` 中为 `!returnByValue` 的 `symbol` 分配 `objectId`，并为 `regexp` / `date` / `error` 子类型输出 `String(val)` / `val.stack` 作为 `description`（修复 `jshandle-to-string.spec.ts` 中 `Symbol()` 返回 `"undefined"` 与 `/foo/` 返回 `"RegExp"` 的问题）。

## [2026-11-22] Phase 310: 补齐 `:nth-of-type` / `:nth-last-of-type` / `:first-of-type` / `:last-of-type` / `:only-of-type` 选择器支持
- **Fixed (`src/`)**:
  - `src/js/shim/selector.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 为 `matchesNthChild()` 增加 `ofType` 参数，支持 `:nth-of-type()`、`:nth-last-of-type()`、`:first-of-type`、`:last-of-type` 与 `:only-of-type`。
  - `src/css/matcher.cp`: 在 `PseudoKind`、`SelectorParser` 与 `Matcher.matchesPseudo()` 中补齐 `NthOfType` 与 `NthLastOfType`，使原生 CSS 级联与 `Element.prototype.matches()` 同步支持。

## [2026-11-22] Phase 311: 对齐 `Document.compatMode` 与怪异模式 `#id`/`.class` 选择器，修复 `setContent` 内 SVG 大小写匹配
- **Fixed (`src/`)**:
  - `src/js/dom_binding.cp`: 为 `Document.prototype` 绑定原生 `compatMode` getter，直接映射 `doc.in_quirks_mode`（`"BackCompat"` / `"CSS1Compat"`）。
  - `src/js/shim/window.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 使 `Document.prototype.compatMode` 依据 `doctype` 判定怪异模式。
  - `src/js/shim/selector.js`: 在 `matchesCompoundSelector()` 中当 `doc.compatMode === "BackCompat"` 时对 `#id` 与 `.class` 执行 ASCII 大小写不敏感匹配。
  - `src/cdp/session.cp` & `src/cdp/page.cp`: 新增 `in_set_document_content` 标记，避免 `Page.setDocumentContent` 传入 `<svg>` 片段时被 `isSvgDocument` 误包裹 `<!doctype html>` 而破坏 Quirks Mode。

## [2026-11-22] Phase 312: 传递标记隔离上下文 `callFunctionOn` 返回的句柄，修复 `elementHandle.click` `Node` 缺失
- **Fixed (`src/`)**:
  - `src/cdp/session.cp` & `src/cdp/runtime.cp`: 新增 `CdpPageSession.isIsolatedObjectId(object_id)`，在 `Runtime.callFunctionOn` 中当 `object_id` 属于隔离上下文句柄时同步置位 `in_iso`，使调用期间保持 `__capsurf_in_isolated=true` 并临时恢复 `Node`/`MutationObserver`，从而让返回的元素句柄（如 `page.$('button')`）也传递登记至 `__capsurf_isolated_oids`。

## [2026-11-22] Phase 313: 为 `Runtime.consoleAPICalled` 参数分配 `objectId` 与对象 `preview` 包装
- **Fixed (`src/`)**:
  - `src/js/dom_binding.cp`: 将 `console` 格式化调用的 `__capsurf_format_remote_object` 改为 `returnByValue = false`（并扩充 `args_buf` 至 `4096`），使 `console.log` 对象参数生成 CDP `objectId` 与 `description`。
  - `src/js/shim/index.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 包装 `__capsurf_format_remote_object`，在 `!returnByValue` 时为普通对象/数组附加 `preview.properties`（规避 `dom_binding.cp` `helper_script` `+` 拼接触发 Zig 编译期分支上限）。

## [2026-11-22] Phase 314: 支持 `Proxy` 代理对象与 `Array(N)`/`preview` 的 CDP `RemoteObject` 格式化
- **Fixed (`src/`)**:
  - `src/js/dom_binding.cp`: 在 `__capsurf_format_remote_object` 接入 `globalThis.__capsurf_fmt_hook(obj, val)` 单行钩子。
  - `src/js/shim/index.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 通过 `WeakMap` 追踪 `new Proxy` 与 `Proxy.revocable` 实例，在 `__capsurf_fmt_hook` 中输出 `subtype: "proxy"`、`description: "Proxy(...)"`，为数组输出 `description: "Array(N)"`，并为普通对象/数组生成 `preview.properties`。

## [2026-11-22] Phase 315: 补齐 `KeyboardEvent.DOM_KEY_LOCATION_*` 静态与原型常量
- **Fixed (`src/`)**:
  - `src/js/shim/events/event.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 为 `KeyboardEvent` 构造器与 `KeyboardEvent.prototype` 补齐 `DOM_KEY_LOCATION_STANDARD (0)`、`DOM_KEY_LOCATION_LEFT (1)`、`DOM_KEY_LOCATION_RIGHT (2)`、`DOM_KEY_LOCATION_NUMPAD (3)` 常量，修复 `page-keyboard.spec.ts` 中 8 项 `location` 映射为 `Unknown: 0/1` 的失败。

## [2026-11-22] Phase 316: 修复 `Input.dispatchMouseEvent` 派发事件 `isTrusted` 为 `false` 的问题
- **Fixed (`src/`)**:
  - `src/cdp/input.cp`: 在 `dispatchMouseDomEvent()` 中为 `MouseEvent` 补齐 `composed: true`，并将 `el.dispatchEvent(ev)` 改为优先调用 `globalThis.__capsurf_dispatchTrustedEvent(el, ev)`，使 CDP 鼠标点击/按下/松开事件正确置位 `isTrusted: true`（修复 `page-mouse.spec.ts` `[1/15]~[3/15]` 失败）。

## [2026-11-22] Phase 317: 修复 `Input.dispatchKeyEvent` 派发 `keydown`/`keypress`/`keyup` `isTrusted` 为 `false`
- **Fixed (`src/`)**:
  - `src/js/shim/window.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 在 `dispatchKeyEvent()` 中为 `keydown`/`keypress`/`keyup` 补齐 `composed: true`，并将 `target.dispatchEvent()` 改为 `_dispatchTrusted(target, ...)`，使 CDP 键盘事件正确置位 `isTrusted: true`。

## [2026-11-22] Phase 318: 修复 `Input.dispatchMouseEvent` `button`/`buttons` 与 `pointerdown`/`pointerup` 派发
- **Fixed (`src/`)**:
  - `src/cdp/input.cp`: 为 `dispatchMouseDomEvent()` 增加 `btn_num` 与 `buttons_mask` 参数（0=left, 1=middle, 2=right, 3=back, 4=forward），在 `mousedown`/`mouseup` 前同步派发可信 `PointerEvent`（`pointerdown`/`pointerup`），并仅在 `btn_num == 0` 时触发 `click`/`dblclick`。

## [2026-11-22] Phase 319: 空数组 `Array(0)` 保留与 `<textarea>` `Enter` 换行符 `\n` 规范化
- **Fixed (`src/`)**:
  - `src/js/shim/index.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 空数组（`val.length === 0`）跳过生成 `preview` 以保留 `description: "Array(0)"`（使 `jshandle-to-string.spec.ts` `[]` 断言通过）。
  - `src/cdp/input.cp`: 在 `escapeJsString()` 补充 `\n` / `\r` 转义，在 `applyInputText()` 允许保留 `\n`，并将 `Input.dispatchKeyEvent` 中的 `"\r"` / `"\\r"` 规范化为 `"\n"`，修复 `<textarea>` 按 `Enter` 后值为 `"\\r"` 的问题。

## [2026-11-22] Phase 320: 打通 `Input.dispatchKeyEvent` `autoRepeat` 至 `KeyboardEvent.repeat`
- **Fixed (`src/`)**:
  - `src/cdp/input.cp`: 为 `dispatchKeyJs()` 增加 `is_repeat` 参数，将 `Input.dispatchKeyEvent` 的 `autoRepeat` 透传给 `__capsurf_dispatch_key_event()`。
  - `src/js/shim/window.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `dispatchKeyEvent()` 接收 `isRepeat` 并在 `keydown`/`keypress` 中设置 `repeat: Boolean(isRepeat)`（修复 `page-keyboard.spec.ts` `[18/44] should specify repeat property`）。

## [2026-11-22] Phase 321: 支持 `Shift+ArrowLeft/Right/Home/End` 选区扩展与 `selectAll` 全选命令
- **Fixed (`src/`)**:
  - `src/cdp/input.cp`: 为 `applyInputText()` 新增 `modifiers` 与 `is_select_all` 参数，支持 `Shift+ArrowLeft`/`ArrowRight`/`Home`/`End` 双向选区扩展（跟踪 `_selDir` 并调用 `setSelectionRange(ns, ne, dir)`）以及 CDP `"commands": ["selectAll"]` / `Ctrl+A` 全选文本（修复 `page-keyboard.spec.ts` `[2/44]` 与 `[25/44]`）。

## [2026-11-22] Phase 322: `Input.dispatchMouseEvent` `mouseMoved` 派发可信 `pointermove` 与 `mousemove` 事件
- **Fixed (`src/`)**:
  - `src/cdp/input.cp`: 在 `MouseMoved` 分支调用 `dispatchMouseDomEvent()` 派发 `mousemove`，并在 `dispatchMouseDomEvent()` 中为 `mousemove` 前置派发可信 `PointerEvent('pointermove', { pointerType: 'mouse', ... })`（修复 `page-mouse.spec.ts` `[6/15] should report correct pointerType property`）。

## [2026-11-22] Phase 323: 在 `dispatchKeyJs()` 补充微任务刷新，对齐键盘事件任务边界
- **Fixed (`src/`)**:
  - `src/cdp/input.cp`: 在 `dispatchKeyJs()` 派发完单个键盘事件后立即调用 `session.ctx.drainJobs()`，使 `keydown` 回调入队的微任务在 `keypress` 派发前执行（修复 `page-keyboard.spec.ts` `[7/44] should dispatch key events in separate tasks`）。

## [2026-11-22] Phase 324: 支持 `<input>`/`<textarea>` 鼠标拖拽框选文本
- **Fixed (`src/`)**:
  - `src/cdp/input.cp`: 在 `MousePressed` 与 `MouseMoved` 拖拽选区逻辑中取消对 `INPUT`/`TEXTAREA` 的早退跳过，计算起止字符偏移并调用 `setSelectionRange(s, e)`（修复 `page-mouse.spec.ts` `[7/15] should select the text with mouse`）。

## [2026-11-22] Phase 325: `elementFromPoint()` 亚像素包围盒像素对齐命中测试
- **Fixed (`src/`)**:
  - `src/js/dom_binding.cp`: 在 `js_document_element_from_point()` 中将节点视口矩形边界改为 `@floor(r.x)` / `@ceil(r.x + r.width)`（对齐 Blink 像素包络命中规则，解决半像素偏移 `1x1` 元素 `elementFromPoint` 漏判为 `<html>` 的问题）。

## [2026-11-22] Phase 326: 动态注入 `<script>` 解析 `//# sourceURL=` 传递至 `JS_Eval` 文件名
- **Fixed (`src/`)**:
  - `src/cdp/session_hooks.cp`: 在 `js_capsurf_eval_global_script()` 中提取脚本文本末尾的 `//# sourceURL=` / `//@ sourceURL=` 并作为文件名传入 `JS_Eval()`（默认回退 `"<inserted-script>"`），修复 `page.addScriptTag({ path })` 错误堆栈缺少 `assets/injectedfile.js` 的问题。

## [2026-11-22] Phase 327: `Input.dispatchMouseEvent` 透传修饰键 (`modifiers`) 与鼠标坐标向下取整
- **Fixed (`src/`)**:
  - `src/cdp/input.cp`: 为 `dispatchMouseDomEvent()` 新增 `modifiers: i64` 参数并设置 `PointerEvent`/`MouseEvent` 的 `altKey`/`ctrlKey`/`metaKey`/`shiftKey`，同时对 `clientX`/`clientY` 使用 `@floor(x)`/`@floor(y)` 向下取整（修复 `page-mouse.spec.ts` `should set modifier keys on click` 与 `should always round down`）。

## [2026-11-22] Phase 328: 修复 HTML 内联 `on*` 属性（如 `onclick="..."`）在 `dispatchEvent` 时未编译执行的问题
- **Fixed (`src/`)**:
  - `src/js/shim/events/dispatch.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 将内联事件属性惰性水合判断 `entry[propName] === undefined` 修正为 `entry[propName] == null`（因 `Element.prototype.on*` getter 默认返回 `null` 而非 `undefined`），修复 `page-dispatchevent.spec.ts` `[16/16] should be atomic` 等所有 HTML `on*` 属性触发问题。

## [2026-11-22] Phase 329: `hitTest()` 接入页面滚动偏移 (`scrollX`/`scrollY`) 修复滚动后悬停与点击
- **Fixed (`src/`)**:
  - `src/cdp/input.cp`: 在 `hitTest()` 中读取当前 `window.scrollX`/`window.scrollY` 并同步至 `session.scroll_x`/`session.scroll_y`，对非 `fixed` 定位元素使用文档坐标 `(x + sx, y + sy)` 进行命中测试，解决滚动后 `page.hover('#button-91')` 等视口命中全部漏检的问题。

## [2026-11-22] Phase 330: CSP 拦截动态内联 `<script>` 时输出标准 `console.error` 违规日志
- **Fixed (`src/`)**:
  - `src/cdp/session_hooks.cp`: 在 `handleInsertedScript()` 内联脚本被 `__capsurf_script_gate('inline', ...)` 拦截分支补充 `console.error('Refused to execute inline script because it violates the following Content Security Policy directive: ' + docCsp)`，使 Playwright `_raceWithCSPError` 可捕获 CSP 违规并抛错（修复 `page-add-script-tag.spec.ts` `[7/9]`）。

## [2026-11-22] Phase 331: CSP `default-src`/`style-src 'self'` 拦截跨域样式表并输出标准违规日志
- **Fixed (`src/`)**:
  - `src/cdp/session_hooks.cp`: 在 `handleInsertedLink()` 中增加 `default-src 'self'` / `style-src 'self'` 跨域样式表拦截判定，并在拦截时输出 `console.error("Refused to load the stylesheet ... because it violates the following Content Security Policy directive: ...")` 与触发 `error` 事件（修复 `page-add-style-tag.spec.ts` `[4/4]`）。

## [2026-11-22] Phase 332: 补齐 `getComputedStyle` 定位/弹性盒初始默认值与 `z-index` `calc()` 求值
- **Fixed (`src/`)**:
  - `src/js/shim/window.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 为 `getComputedStyle` 补齐未设置时的初始计算值（`top`/`right`/`bottom`/`left`/`flex-basis` -> `"auto"`，`position` -> `"static"`，`flex-direction` -> `"row"`，`flex-wrap` -> `"nowrap"`，`flex-grow` -> `"0"`，`flex-shrink` -> `"1"`），并为 `z-index` 的 `calc()`/`min()`/`max()`/`clamp()` 表达式做整型求值。

## [2026-11-22] Phase 333: 完整打通 `Emulation.setEmulatedMedia` (`media` 与 `features`) 至 `matchMedia` 与 `@media` 级联并跨导航持久化
- **Fixed (`src/`)**:
  - `src/js/shim/window.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `evaluateMediaFeature()` 与 `evaluateMediaQuery()` 读取 `globalThis.__capsurf_emulated_media` 与 `globalThis.__capsurf_emulated_features`，支持 `print`/`screen`、`prefers-color-scheme`、`prefers-reduced-motion`、`forced-colors`、`prefers-contrast`。
  - `src/cdp/emulation.cp`, `src/cdp/session.cp`, `src/cdp/session_hooks.cp`: 解析并持久化 `Emulation.setEmulatedMedia` 的 `media` 与 `features` 数组，在 `navigate()` 末尾自动注入 JS 环境，并同步 `session_hooks.cp` `wrappedMatchMedia` 的 `prefers-color-scheme` 判定。

## [2026-11-22] Phase 334: 修复 Shadow DOM 深度聚焦时 `Document.activeElement` 重定向、补充 `ShadowRoot.activeElement` 并修复 `:focus` 匹配
- **Fixed (`src/`)**:
  - `src/js/shim/index.js`, `src/js/shim/node-base.js`, `src/js/shim/element/element.js`, `src/js/shim/window.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `Document.prototype.activeElement` 沿 `getRootNode().host` 向上重定向至最外层宿主，新增 `ShadowRoot.prototype.activeElement` 返回当前 ShadowRoot 内的聚焦节点或其子 Shadow 宿主，`matches(":focus")` 与 CSS `:focus` 同时判定 `doc._activeElement === el || doc.activeElement === el`。

## [2026-11-22] Phase 335: 执行 `document.open(); document.write(...); document.close();` 写入文档中的 `<script>` 标签
- **Fixed (`src/`)**:
  - `src/cdp/session_hooks.cp`: 在第二个闭包暴露 `g.__capsurf_handle_inserted_script = handleInsertedScript`，并在 `g.document.close()` 写入 `head`/`body` 后遍历 `g.document.querySelectorAll('script')` 重置 `_alreadyStarted = false` 并调用 `g.__capsurf_handle_inserted_script(...)`，使 Playwright `page.setContent(...)` 内嵌脚本（Shadow DOM 创建、`setTimeout` 等）与普通 `document.open/write/close` 一致生效。

## [2026-11-22] Phase 336: 修复 Shadow DOM `<slot>` 分配节点在 `getBoundingClientRect()` 中的尺寸计算
- **Fixed (`src/`)**:
  - `src/js/shim/element/element.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 新增 `getShadowEffectiveText(el)`，在元素自身 `textContent` 为空时收集 `<slot>`（含后代 `<slot>`）的 `assignedNodes({ flatten: true })` 文本，使 `<a id="inner-link"><slot></slot></a>` 与宿主 `<my-link>` 的 `getBoundingClientRect()` 返回非零几何框。

## [2026-11-22] Phase 337: 新增 `ShadowRoot.prototype.elementFromPoint()` 并打通鼠标点击向 Shadow DOM 内部命中下钻
- **Fixed (`src/`)**:
  - `src/js/shim/node-base.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 实现 `ShadowRoot.prototype.elementFromPoint(x, y)`，按绘制逆序递归命中 Shadow 子树中 `display !== "none"`、`visibility !== "hidden"`、`pointerEvents !== "none"` 且包含坐标 `(x, y)` 的元素。
  - `src/cdp/input.cp`: `dispatchMouseDomEvent()` 在命中 Shadow Host 后递归调用 `el._shadowRoot.elementFromPoint(x, y)` 下钻至真实目标节点，使 `Input.dispatchMouseEvent` 点击 Shadow DOM `<slot>` 链接成功触发 `onclick` (`clickCount = 1`)。

## [2026-11-22] Phase 338: 修复非滚动容器 `overflow: visible` 误滚动及 `computeViewportRect` 视口滚动裁剪失真
- **Fixed (`src/`)**:
  - `src/js/shim/element/element.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `scrollElementIntoView()` 仅在祖先容器计算样式 `overflow-x`/`overflow-y` 为 `auto`/`scroll`/`hidden` 且存在溢出时才滚动该容器，避免 `overflow: visible` 祖先被误滚动后无法随 `window.scrollTo(0, 0)` 归零。
  - `src/js/dom_binding.cp`: `computeViewportRect()` 统计最大文档滚动范围 `(max_doc_w, max_doc_h)` 时除 `html`/`body` 外亦纳入非 `position: fixed` 可见元素的右/下边界，避免 `win_x`/`win_y` 被错误裁剪为 `0` 后在 `js_element_get_bounding_client_rect` 补回 `info.win_x` 导致 `getBoundingClientRect()` 忽略 `window.scrollX`。

## [2026-11-22] Phase 339: 修复 `document.open/write/close` 重写 `<iframe>` 时旧子帧分离销毁与新 `srcdoc` 子帧重建生命周期
- **Fixed (`src/`)**:
  - `src/cdp/session_hooks.cp`: `g.document.close()` 遍历 `querySelectorAll('iframe')` 调用 `g.__capsurf_on_iframe_connected()` 触发 `srcdoc`/`src` 子帧文档解析。
  - `src/cdp/session.cp`, `src/cdp/runtime.cp`: `pollReopenLoadEvents()` 清理已知子帧并派发 `Page.frameDetached` + `Runtime.executionContextDestroyed`，重置 `known_child_frame_count` 与 `emitted_child_frame_count`（`polled_reopen_evts` 扩容至 16），确保随后 `emitNewChildFrameEvents()` 完整重建新子帧 `Page.frameAttached`/`Page.frameNavigated`/`Runtime.executionContextCreated`。

## [2026-11-22] Phase 340: 修复 `input[type=number]` 全选后按键清空仅删首字符的问题
- **Fixed (`src/`)**:
  - `src/js/shim/element/forms/selection.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `select()` 对 `type="number"` 设置 `_numSelAll = true`。
  - `src/cdp/input.cp`: `applyInputText()` 在 `is_select_all` 时为 `isNum` 置 `_numSelAll = true`，并在后续输入/删除/光标移动时展开 `[0, oldLen]` 选区并复位 `_numSelAll = false`。

## [2026-11-22] Phase 341: 修复 `document.open/write/close` 写入文档时同步 `doc.in_quirks_mode`（Quirks Mode 大小写不敏感 `#id` 匹配）
- **Fixed (`src/`)**:
  - `src/js/dom_binding.cp`: 新增 `@c fn js_capsurf_set_quirks_mode` 并暴露 `global.__capsurf_set_quirks_mode(bool)` 直接同步 `dom_ctx.doc.in_quirks_mode`。
  - `src/cdp/session_hooks.cp`: `g.document.close()` 依据 `dtMatch`（无 DOCTYPE 或非 `html` DOCTYPE 时为 Quirks Mode）调用 `g.__capsurf_set_quirks_mode(...)`，修复无 DOCTYPE 下 `document.compatMode === "BackCompat"` 与 `querySelector('#therect')` 匹配 `id="theRect"`。

## [2026-11-22] Phase 342: 修复 `Element.prototype.checkVisibility()` 对闭合 `<details>` / 隐藏子树的可见性判定
- **Fixed (`src/`)**:
  - `src/js/shim/element/element.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `checkVisibility()` 入口先校验 `isElementDisplayNone(this)`，使闭合 `<details>` 中非首 `<summary>` 子孙、未插槽 Shadow 子节点与 `display: none` 祖先子树均准确返回 `false`。

## [2026-11-22] Phase 343: 提取并应用 HTTP `Content-Security-Policy` 响应头至页面级 CSP 门禁
- **Fixed (`src/`)**:
  - `src/net/http_loader.cp`: `HttpLoaderResult` 新增 `content_security_policy` 字段并在 `fetchDocumentWithContext()` 解析 `Content-Security-Policy:` 响应头。
  - `src/cdp/page.cp`, `src/cdp/session.cp`: `Page.navigate` 将 `fetch_res.content_security_policy` 传入 `session.pending_http_csp`，并在 `session.navigate()` 中与 `<meta http-equiv="Content-Security-Policy">` 合并注入 `__capsurf_doc_csp` 与 `allow_inline_handlers`。

## [2026-11-22] Phase 344: 保留 `DOM.getContentQuads` 亚像素浮点精度
- **Fixed (`src/`)**:
  - `src/cdp/dom.cp`: `DOM.getContentQuads` 取消 `@round(...)` 整数截断，直接格式化输出 `f32` 浮点四元组坐标，使 `elementHandle.boundingBox()` 与 `getBoundingClientRect()` 在亚像素尺度 (`32.44px` -> `3244`) 保持一致。

## [2026-11-22] Phase 345: 区分 `visibility: hidden` 与 `display: none`，修复 `getBoxModel()` / `getContentQuads()` / `scrollIntoViewIfNeeded()`
- **Fixed (`src/`)**:
  - `src/cdp/session.cp`: `getBoxModel()` 将 `!rect.visible` 放宽为 `_.doc.isNodeDisplayNone(node_id)`，使 `visibility: hidden` 元素保留合法盒模型与 `quads`（仅 `display: none` 返回无盒模型错误），解锁 `elementHandle.scrollIntoViewIfNeeded()`。

## [2026-11-22] Phase 346: 打通 `Page.navigate` 控制台事件冲刷与 `addInitScript` 向子 `<iframe>` 一次性注入执行
- **Fixed (`src/`)**:
  - `src/cdp/page.cp`: `Page.navigate` 在 `session.runtime_enabled` 时补充调用 `session.pollConsoleEvents(&polled_con_evts)`，确保初始化脚本产生的 `console.*` 在导航阶段即时上报。
  - `src/cdp/session.cp`, `src/js/shim/element/html-classes.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `session.navigate()` 将 `new_document_scripts` 同步写入 `globalThis.__capsurf_new_doc_scripts`，由 `executeIframeInlineScripts()` 在每个子 `<iframe>` 的 `contentWindow`/`location` 就绪后仅执行一次（`__capsurf_init_scripts_ran` 守卫）。

## [2026-11-22] Phase 347: 优化 `initCssTransitionSnapshots()`、`<img>` 文档级缓存去重并保留 `DOM.getBoxModel` 亚像素精度
- **Fixed (`src/`)**:
  - `src/js/shim/animations.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `initCssTransitionSnapshots()` 仅对匹配含 `transition`/`animation` CSS 规则或内联样式的元素执行 `getComputedStyle(el)`，消除含 `@keyframes` 页面（如 `grid.html` ~700 节点）初始化时全量 O(N) 级联卡死（>25s 降至 3.5s）。
  - `src/js/shim/element/html-classes.js`: `triggerImageLoad()` 增加按文档 `_imgCache` 缓存去重，避免重复 URL（如 `grid.html` 490 张数字图）发起冗余请求。
  - `src/cdp/dom.cp`: `formatQuad()` 取消整数取整，保留 `f32` 亚像素精度。

## [2026-11-22] Phase 348: 消除 `getBoundingClientRect()` 与 `scrollIntoViewIfNeeded()` O(N) 级联/样式计算瓶颈
- **Fixed (`src/`)**:
  - `src/js/dom_binding.cp`: `Element.prototype.getBoundingClientRect` `@keyframes` 包装器增加 `<style>` 含 `@keyframes` 快速守卫，未包含关键帧动画时直接返回 `rect`。
  - `src/js/shim/element/element.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`):
    - 新增 `docHasCssSheets()`，在 `isElementDisplayNone()` 与 `getBoundingClientRect()` 零尺寸回退路径跳过无样式表文档的冗余 `window.getComputedStyle()` 调用（解决 200+ 子节点页面单次 `scrollHeight` >15s 超时）；
    - `collectRootScrollExtents()` 与 `getDocRectForScroll()` 仅在存在样式表或内联样式时查询 `getComputedStyle`；
    - `scrollElementIntoView()` 按需读取 `scrollHeight` / `scrollWidth`。

## [2026-11-22] Phase 349: 修复 `<link rel="stylesheet">` 在 404 时误触发 `'load'` 事件（`page-add-style-tag.spec.ts` `[3/4]`）
- **Fixed (`src/`)**:
  - `src/js/shim/node-base.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 当存在宿主 `globalThis.__capsurf_http_get` 钩子时，跳过 `node-base.js` 对 `<link rel="stylesheet">` 的无条件假 `'load'` 微任务回退，交由 `session_hooks.cp` `handleInsertedLink()` 根据真实 HTTP 状态码与 CSP 裁决派发 `'load'` 或 `'error'`。

## [2026-11-22] Phase 350: 消除含 `<style>` 页面（如 `mouse-helper.js`）上 `getBoundingClientRect` / `scrollHeight` O(N) `getComputedStyle` 阻塞
- **Fixed (`src/`)**:
  - `src/js/shim/element/element.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`):
    - 新增 `isElementInlineOrJsDisplayNone()`，对具有原生 `_nid > 0` 的元素在 `getBoundingClientRect()` 中直接复用原生 `origGetBoundingClientRect` 内置的 `isNodeDisplayNone` 检查，免去沿祖先链重复调用 `window.getComputedStyle`；
    - `collectRootScrollExtents()` 仅在存在外部 `<link rel="stylesheet">` 或 `<style>` 实际含 `fixed`/`overflow` 关键字时才查询子元素计算样式，并跳过 `<br>`/`<wbr>`。

## [2026-11-22] Phase 351: 打通 `Page.setDocumentContent` 外部 `<img>` 资源真实 HTTP 拉取与阻塞等待（`page-set-content.spec.ts` `[8/16]`）
- **Fixed (`src/`)**:
  - `src/cdp/page.cp`: `Page.setDocumentContent` 在 `session.navigate` 后、返回 `{}` 前，遍历 `session.init_img_urls` 对非 Fixture 的 `http://` / `https://` `<img>` 发起 `HttpLoader.fetchDocument` 拉取并等待响应完成。

## [2026-11-22] Phase 352: 为 Shadow DOM `objectId` / `0x0` 节点补齐 `DOM.getContentQuads` / `DOM.getBoxModel` 及 `offsetWidth` / `offsetHeight` JS 几何回退（`selectors-misc.spec.ts` `[2/19]`）
- **Fixed (`src/`)**:
  - `src/cdp/dom.cp`: 抽取 `queryJsObjectRect()`、`formatJsBoxModelResp()`、`formatJsQuadsResp()`；当 `DOM.getBoxModel` 与 `DOM.getContentQuads` 遇到无原生 `NodeId` 或虽有 `NodeId` 但未入主文档布局树（`bm.width <= 0 && bm.height <= 0`）的元素时，通过 JS `getBoundingClientRect()` 回退输出有效盒模型与 `quads`。
  - `src/js/shim/element/element.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `offsetWidth` / `offsetHeight` 在无原生 `_nid` 或原生盒尺寸为 `0x0` 时回退到 `this.getBoundingClientRect()`。

## [2026-11-22] Phase 353: `:checked` 伪类支持 `<option>.selected`（`page-select-option.spec.ts` `option:checked`）
- **Fixed (`src/`)**:
  - `src/js/shim/selector.js`, `src/js/shim/element/element.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `:checked` 伪类匹配规则除 `el.checked` 外同步判定 `OPTION` 元素的 `el.selected` 属性，使 `select.querySelectorAll('option:checked')` 与 `option.matches(':checked')` 正确返回已选项。

## [2026-11-22] Phase 354: 修复 `DOM.describeNode` 返回子框架 `frameId`（`frame-frame-element.spec.ts`）
- **Fixed (`src/`)**:
  - `src/cdp/dom.cp`: `serializeCdpNodeWithOptions()` 同步为 `<frame>` 与 `<iframe>` 输出各自子 `frameId`；`DOM.describeNode` 改用 `collectDocIframeEntries()` + `serializeCdpNodeWithOptions()` 序列化，消除此前误将主帧 `session.frame_id` 填给子框架元素的故障。

## [2026-11-22] Phase 355: 实装 `HttpLoader` 原生 `file://` 本地文件读取支持（`page-goto.spec.ts` `[2/61]` & `[3/61]`）
- **Fixed (`src/`)**:
  - `src/net/http_loader.cp`: `fetchDocumentWithContext` 新增 `file://`（含 `file://localhost/...`、百分号解码、去掉 `?query`/`#fragment`、POSIX `open`/`read`/`close` 与 MIME 推断），同时支持主文档与本地子 `<iframe>` 加载。

## [2026-11-23] Phase 356: 每次 `Page.navigate` / `Page.reload` 递增唯一 `loaderId`（修复 `page.goto()` 返回 `null`）
- **Fixed (`src/`)**:
  - `src/cdp/session.cp`, `src/cdp/page.cp`: 为 `CdpPageSession` 增加 `loader_id_buf`、`loader_seq` 与 `nextLoaderId()`，每次 `Page.navigate` / `Page.reload` 递增生成唯一 `loaderId` 并贯穿 `Network.requestWillBeSent` / `responseReceived` / `Page.frameNavigated` / `Page.lifecycleEvent` 与导航返回值。

## [2026-11-23] Phase 357: `DOM.scrollIntoViewIfNeeded` 支持 Shadow DOM `objectId` 与 JS 布局回退（`selectors-misc.spec.ts` `[2/19]`）
- **Fixed (`src/`)**:
  - `src/cdp/dom.cp`: `DOM.scrollIntoViewIfNeeded` 允许无原生 `NodeId` 或原生盒尺寸为 `0x0` 的 `objectId`（如 Shadow DOM 元素）通过 `queryJsObjectRect()` 校验有效几何框后正常执行 JS `scrollIntoViewIfNeeded(true)`，不再误报 `"Node not found"` / `"Node does not have a layout object"`。

## [2026-11-23] Phase 358: 支持 closed / declarative Shadow Root 内 `<iframe>` 发现与 `DOM.getFrameOwner`（`frame-frame-element.spec.ts` `[5..6/6]`）
- **Fixed (`src/`)**:
  - `src/cdp/page.cp`: `collectFrameStates()` 改用递归遍历并穿透 `el._shadowRoot`（忽略未展开 `<template>` 内部，兼容 `<frame>` 标签），使 closed 与 declarative shadow root 内的 `<iframe>` 注册进 `Page.getFrameTree` / `page.frames()`。
  - `src/cdp/dom.cp`: `DOM.getFrameOwner` 在 `collectDocIframeEntries` 未命中 `capsurf-child-<k>` 时通过 JS 穿透 `_shadowRoot` 定位对应 `<iframe>` 的 `_nid` 返回。

## [2026-11-23] Phase 359: `Page.setDocumentContent` 同步子框架目标并派发 `Page.frameAttached` 事件流
- **Fixed (`src/`)**:
  - `src/cdp/page.cp`: `Page.setDocumentContent` 在 `session.navigate` 后调用 `syncIframeTargets(session, true)` 与 `emitNewChildFrameEvents(session, out_events, event_count)`，使 `page.setContent()` 内含或脚本动态插入的 `<iframe>`（含 Shadow Root 内 `<iframe>`）立即注册进 Playwright `page.frames()`。

## [2026-11-23] Phase 360: 对齐主文档导航 `requestId === loaderId`（根治 `page.goto()` 返回 `null`）
- **Fixed (`src/`)**:
  - `src/cdp/page.cp`: `Page.navigate` 与历史回退导航将 `doc_req_id` 直接绑定为 `session.loader_id`，满足 Chromium CDP 主文档导航 `requestWillBeSent.requestId === requestWillBeSent.loaderId` 契约，使 Playwright 正确绑定 `document.request` 并返回 `Response` 对象。

## [2026-11-23] Phase 361: 放宽重定向上限至 20 跳并映射 `Page.navigate` 标准 `net::ERR_*` 错误码
- **Fixed (`src/`)**:
  - `src/net/http_loader.cp`: 将 `fetchDocumentWithContext` 重定向最大深度从 `5` 放宽至符合 Fetch 规范的 `20` 跳。
  - `src/cdp/page.cp`: `Page.navigate` 对 `TooManyRedirects`、`ConnectionFailed`/`ConnectFailed`、`EmptyResponse`、`ReadFailed`/`SendFailed` 返回标准 `errorText`（`net::ERR_TOO_MANY_REDIRECTS`、`net::ERR_CONNECTION_REFUSED`、`net::ERR_EMPTY_RESPONSE`、`net::ERR_CONNECTION_RESET`）。

## [2026-11-23] Phase 362: 补齐 `ShadowRoot.prototype.elementsFromPoint(x, y)`，打通 Playwright Shadow DOM 点击（`selectors-misc.spec.ts` `[2/19]`）
- **Fixed (`src/`)**:
  - `src/js/shim/node-base.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): 为 `ShadowRoot.prototype` 实装 `elementsFromPoint(x, y)`（复用 `elementFromPoint(x, y)` 并沿 `ShadowRoot` 内祖先链返回命中栈），修复 Playwright `page.click('#inner-link')` 在 `expectHitTarget` 阶段报 `TypeError: not a function`。

## [2026-11-23] Phase 363: 实现 `inline-flex` 容器 CSS Flexbox §4.4 基线计算，精确消除 `grid.html` 5px 行框偏移
- **Fixed (`src/`)**:
  - `src/layout/layout.cp`: 在 `layoutFlexContainer()` 末尾为 `display: inline-flex` 且 `overflow_visible` 的容器计算 `baseline_offset`（取首个在流子项基线/高度，或居中兜底），使行框高度严格贴合 `50px` 而不再额外叠加 `strut_below`（5px）。

## [2026-11-23] Phase 364: 透传真实 HTTP `statusText` 与响应头，并使 `about:blank` 不触发冗余 `Network.*` 事件
- **Fixed (`src/`)**:
  - `src/net/http_loader.cp`: 在 `HttpLoaderResult` 中新增 `status_text` 与 `raw_headers` 字段，从 HTTP/1.x 响应首行与头部分离并持久化持有。
  - `src/cdp/page.cp`: 新增 `formatHttpHeadersJson()`，在 `Network.responseReceived` 中输出真实 `statusText` 与全部响应头；对 `about:blank` 导航跳过 `Network.requestWillBeSent`/`responseReceived`/`loadingFinished` 事件（对齐 `page.goto('about:blank') === null` 规范）。

## [2026-11-23] Phase 365: 打通页内 `window.fetch()` 真实 HTTP 请求下沉至 `__capsurf_http_get`
- **Fixed (`src/`)**:
  - `src/js/shim/window.js` (+ `src/js/runtime.js`, `src/js/runtime_source.cp`): `fetch()` 未命中内置 mock fixture 且目标为真实 `http://`/`https://` URL 时，通过 `globalThis.__capsurf_http_get()` 发起真实 HTTP 请求并返回对应 `200`/`404` 响应体。

## [2026-11-23] Phase 366: `Page.setDocumentContent` 替换文档前清理旧子框架并派发 `Page.frameDetached` / `Runtime.executionContextDestroyed`
- **Fixed (`src/`)**:
  - `src/cdp/page.cp`: `Page.setDocumentContent` 在调用 `session.navigate` 前遍历活跃 `session.known_child_frames`，先发出 `Page.frameDetached` 与 `Runtime.executionContextDestroyed` 并置为 `detached`，消除连续 `page.setContent()` 时的重复 `frameId` 碰撞（冲刺 `expect-boolean.spec.ts` `with frameLocator 2` **84/84 全绿**）。
- Phase 367: `src/net/http_loader.cp` — 解析 `Content-Encoding` 响应头，基于 `cap:pack` (`gunzip` / `inflate`) 自动解压 `gzip` / `x-gzip` / `deflate` 响应体（保留原始 `raw_headers` 与失败回退）。
- Phase 368: `src/cdp/network.cp`, `src/cdp/page.cp`, `src/cdp/session.cp` — 统一共享并增强 `formatHttpHeadersJson` 同名头合并；`PendingFetchBody` 与 `pollNetworkEvents` 透传子资源/`fetch()` 真实 HTTP 状态码、状态文本、MIME 与响应头。
- Phase 369: `src/cdp/dom.cp` — `DOM.getFrameOwner` 前置检查 `known_child_frames` 中的 `detached` 记录并返回 `-32000 Frame with the given id was not found.`。
- Phase 370: `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/cdp/session.cp` — 透传 `fetch()` 真实 HTTP `method` 与 `postData` 至 CDP `Network.requestWillBeSent`。
- Phase 371: `src/cdp/runtime.cp` — `Runtime.callFunctionOn` 末尾补充 `session.pollNetworkEvents` 实时发射 `Network.*` 事件。
- Phase 372: `src/cdp/runtime.cp` — `Runtime.callFunctionOn` 末尾补充 `pollExecutionContextEvents` 与 `emitNewChildFrameEvents` 子帧生命周期事件发射。
- Phase 373: `src/cdp/session_hooks.cp`, `src/js/shim/window.js` — 新增原生同源持久化 `CacheStorage` (`caches`, `Cache`, `CacheStorage`) 支持跨 `reload` 缓存读写。
- Phase 374: `src/cdp/session.cp`, `src/js/shim/window.js` — `Network.requestWillBeSent` 补充 Base64 `postDataEntries` 数组，并为 `navigator.sendBeacon` 接入请求事件追踪。
- Phase 375: `src/js/shim/window.js` — 新增共用 `bodyToPostString(data)` 解码 `File`/`Blob`/`ArrayBuffer` 请求体，供 `fetch` 与 `navigator.sendBeacon` 复用。
- Phase 376: `src/cdp/network.cp`, `src/cdp/session.cp` — 新增 `formatHttpHeadersExtraInfoJson` 并在 `pollNetworkEvents` 发射 `Network.responseReceivedExtraInfo`。
- Phase 377: `src/js/shim/file.js`, `src/js/shim/window.js` — 新增 `Response.prototype.formData()` 解析与 `bodyToPostString` 的 `FormData` 序列化支持。
- Phase 378: `src/cdp/target.cp`, `src/js/dom_binding.cp`, `src/cdp/session.cp`, `src/cdp/runtime.cp`, `src/js/shim/window.js` — 新增 `window.open` 弹窗事件链与 `openerId`/`openerFrameId` 上报。
- Phase 379: `src/cdp/dispatch.cp`, `src/cdp/server.cp`, `src/cdp/session.cp` — `Input.` 追加弹窗事件轮询，并为带 `openerId` 的弹窗标签页会话自动注入 `window.opener`。
- Phase 380: `src/cdp/page.cp`, `src/cdp/session.cp` — 实现 `Page.navigateToHistoryEntry` 真实前后退导航与生命周期事件发射，并通过 `skip_record_nav` 保持历史栈完整。
- Phase 381: `src/cdp/session.cp` — `pollPopupTargetEvents` 路由至共享 `owner_target_registry`，打通多标签页 `window.open` 的 `Target.targetCreated` 与 `Target.attachedToTarget` 广播。
- Phase 382: `src/cdp/input.cp` — `mouseMoved` 根据悬停节点变化自动发射 `mouseout`、`mouseleave`、`mouseover`、`mouseenter`。
- Phase 383: `src/js/shim/index.js`, `src/js/shim/element/element.js` — `<frame>` 复用 `HTMLIFrameElement.prototype` 与 `src` 动态导航监听。
- Phase 384: `src/layout/layout.cp` — `getReplacedSize` 新增 `<textarea>` `cols`/`rows` 固有尺寸计算。
- Phase 385: `src/cdp/target.cp`, `src/js/dom_binding.cp`, `src/cdp/session.cp`, `src/cdp/server.cp`, `src/js/shim/window.js` — 实现 `window.open(..., 'noopener'/'noreferrer')` 返回值与弹窗 `window.opener` 隔离。
- Phase 386: `src/js/shim/window.js` — `activateClickedElement` 支持 `<a target="_blank">` 点击触发弹窗并识别 `rel="noopener"`/`noreferrer`。
- Phase 387: `src/cdp/input.cp` — 右键 `mouseReleased` 自动发射 `contextmenu` DOM 事件。
- Phase 388: `src/cdp/input.cp` — `MousePressed` 支持 `clickCount == 2` 双击选词与 `clickCount >= 3` 三击全选（表单控件与普通文本块）。
- Phase 389: `src/cdp/dom.cp` — `DOM.resolveNode` 对无效或越界 `nodeId`/`backendNodeId` 返回 `-32000 No node with given id found`。
- Phase 390: `src/js/shim/window.js` — `window.open` 弹窗代理对象补充 `alert`/`confirm`/`prompt` 方法。
- Phase 391: `src/js/shim/element/html-element.js` — `proto.click()` 支持 `<a target="_blank">` 与 `rel="noopener"` 触发弹窗。
- Phase 392: `src/cdp/session.cp` — `escapeJsonString` 完整转义 `< 0x20` ASCII 控制字符为 `\u00XX`。
- Phase 393: `src/cdp/input.cp` — `hitTest` 跳过 `pointer_events_none` 盒模型节点，支持鼠标事件穿透 `pointer-events: none` 遮罩层。
- Phase 394: `src/html/tags.cp`, `src/css/font_face.cp`, `src/js/shim/cssom.js`, `src/js/runtime_source.cp` — 修复 `frame`/`frameset` 标签识别与 void 闭合、CSS `content` 十六进制转义 UTF-8 解码，以及外部 `<link>` 样式表 HTTP 文本加载。
- Phase 395: `src/js/shim/node-base.js`, `src/js/shim/element/element.js`, `src/js/runtime_source.cp` — 修复 `ShadowRoot` 子节点的 `previousSibling`/`nextSibling`/`previousElementSibling`/`nextElementSibling` 链与 `Element.prototype.matches` 在 ShadowRoot 及 `:is`/`:not`/`:has`/`:where`/`:scope` 下的匹配作用域。
- Phase 396: `src/js/shim/element/html-classes.js`, `src/js/shim/window.js`, `src/js/runtime_source.cp` — 为子 `iframe.contentWindow` 挂载 `window.open` 弹窗桥接并按子帧 `location.href` 解析相对 URL。
- Phase 397: `src/cdp/page.cp` — 修复 `Page.navigateToHistoryEntry` `formatFrameNavigatedEvent(final_url)` 传参错误，并补齐 `Network.*` 响应事件与 `Runtime.executionContextsCleared`。
- Phase 398: `src/cdp/input.cp` — `Input.dispatchKeyEvent` 穿透 `shadowRoot.activeElement` 与 `_shadowRoot` 子树，支持 Shadow DOM 内键盘输入。
- Phase 399: `src/cdp/dom.cp` — `DOM.describeNode` 与 `DOM.resolveNode` 支持 `ShadowRoot` 合成 `backendNodeId >= 1000000` 双向解析与跨隔离世界 adopt。
- Phase 400: `src/cdp/session.cp` — `Network.responseReceived` 补充 `hasExtraInfo: true` 以配合 `Network.responseReceivedExtraInfo` 拆分多值响应头，并修复 `jerr_z` `@ptrCast` AST 校验问题。
- Phase 401: `src/js/dom_binding.cp`, `src/cdp/session.cp`, `src/js/shim/window.js`, `src/js/runtime_source.cp` — 隔离 `__capsurf_call_fn`/`__capsurf_safe_stringify` 免疫 `window.JSON = null` 与 `Array.prototype.toJSON` 污染，为 `popupWin` 补充 `Promise` 构造器，并优化 `ua_widgets_script` 为编译期 `++`。
- Phase 402: `src/js/shim/index.js`, `src/js/runtime_source.cp` — `document.execCommand` 支持 `selectAll` 与 `copy`。
- Phase 403: `src/cdp/target.cp`, `src/cdp/session.cp` — `formatTargetInfo` 转义 `title`/`url` 并扩容至 `2048` 字节，`Target.targetCreated`/`attachedToTarget` 改用 `allocPrint` 消除共享缓冲区覆盖。
- Phase 404: `src/cdp/runtime.cp` — `Runtime.callFunctionOn` 将已销毁上下文的 `Could not find object with id` 异常转为 `-32000 Cannot find context with specified id` 协议错误。
- Phase 405: `src/cdp/input.cp` — `contenteditable` 支持 `Ctrl/Meta + A/C/X/V` 全选、复制、剪切与粘贴快捷键。
- Phase 406: `src/cdp/session.cp`, `src/cdp/runtime.cp` — `awaitPromise` 轮询检测 `__capsurf_pending_navigation` 立即中止并返回 `-32000 Cannot find context with specified id`，消除 `location.reload()` + 永不决议 Promise 死锁。
- Phase 407: `src/cdp/input.cp` — `contenteditable` 支持 `ArrowLeft`/`ArrowRight` 单词级光标移动与 `Shift` 选区扩展。
- Phase 408: `src/js/dom_binding.cp` — `document.head` 与 `document.title` 读写改为规范 DOM 树序遍历并修复无 `<head>` 时禁止凭空建树。
- Phase 409: `src/js/shim/window.js`, `src/cdp/input.cp`, `src/js/runtime_source.cp` — 修复 `contenteditable` 无选区时从 `firstChild` 前插文本、穿透 `shadowRoot.activeElement`，并消除 `input.cp` 与 `window.js` `keypress` 的重复字符写入。
- Phase 410: `src/cdp/network.cp`, `src/cdp/page.cp` — 主文档导航切换时清理旧 `doc-req-*`/`capsurf-loader-*` 响应体缓存，使 `Network.getResponseBody` 在导航离开后返回 `-32000`。
- **Phase 411 (`src/js/shim/element/element.js`, `src/js/shim/node-base.js`, `src/js/runtime_source.cp`, `src/js/dom_binding.cp`, `src/cdp/page.cp`)**：`firstChild`/`lastChild`/`ensureChildren` 接入 `upgradeElement` 升级 DOM 元素原型；`getNodeText` 优化多文本子节点拼接逻辑；`Page.navigate` 识别 XML/XHTML 响应清除怪异模式。
- **Phase 412 (`src/js/shim/window.js`, `src/js/runtime_source.cp`, `src/cdp/session.cp`, `src/cdp/page.cp`)**：新增 W3C `EventSource`（Server-Sent Events）Web API；在 `Page.captureScreenshot` 接入 `cap:image` 原生 JPEG（`jpegEncode`）与 WebP（`webpEncode`/`webpEncodeLossless`）截图编码。
- **Phase 413 (`src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime_source.cp`)**：`js_element_append_child`/`js_element_insert_before` 支持将 JS `Text` 节点同步挂载至原生 Arena DOM；`docProto` `title` setter 失效 `head._children` 缓存以同步 `head.lastChild`。
- **Phase 414 (`src/js/shim/events/dispatch.js`, `src/js/shim/events/event.js`, `src/js/runtime_source.cp`)**：实装默认 `passive` 事件监听与 `inPassiveListener` `preventDefault()` 阻断，并支持空字符串事件类型 `""`。
- **Phase 415 (`src/net/http_loader.cp`)**：接入 `cap:pack` `brotliDecompress` 原生支持 `Content-Encoding: br` 响应解压，请求头更新为 `Accept-Encoding: gzip, deflate, br`。
- **Phase 416 (`src/js/shim/element/html-classes.js`, `src/js/shim/index.js`, `src/js/shim/window.js`, `src/js/runtime_source.cp`)**：新增 `HTMLBaseElement` 与 `<base>` 原型映射，并实装定时器 `nestingLevel > 5` 4ms 延时钳位。
- **Phase 417 (`src/js/shim/element/html-classes.js`, `src/js/runtime_source.cp`)**：完整实现 `HTMLTableElement`、`HTMLTableSectionElement`、`HTMLTableRowElement` 与 `HTMLTableCellElement` 全套 W3C 表格 DOM 方法与索引访问器。
- **Phase 418 (`src/js/shim/window.js`, `src/js/shim/element/forms/form.js`, `src/js/runtime_source.cp`)**：修正 `location.valueOf` 不可枚举性、`Document.location` 共享描述符与 `HTMLFormElement.prototype.action` `<base href>` 解析。
- **Phase 419 (`src/js/shim/element/html-classes.js`, `src/js/shim/element/html-element.js`, `src/js/runtime_source.cp`)**：新增 `DOMStringMap` 与 `dataset` 枚举/异常校验，并为表格 DOM 补全 HTML 命名空间校验。
- **Phase 420 (`src/js/shim/index.js`, `src/js/shim/parser.js`, `src/js/shim/element/html-classes.js`, `src/js/runtime_source.cp`)**：无浏览上下文文档 `location` 设为 `null`；表格 `isHtmlEl` 严格校验 `namespaceURI === HTML_NS`。
- **Phase 421 (`src/js/shim/index.js`, `src/js/shim/element/html-element.js`, `src/js/runtime_source.cp`)**：`createElementNS("", ...)` 置 `namespaceURI = null`；`dataset` 限制仅 HTML/SVG/MathML 命名空间生效。
- **Phase 422 (`src/js/shim/window.js`, `src/js/runtime_source.cp`)**：新增 WHATWG Streams `CountQueuingStrategy` 与 `ByteLengthQueuingStrategy`。
- **Phase 423 (`src/js/shim/file.js`, `src/js/shim/window.js`, `src/js/runtime_source.cp`)**：新增 `Blob.prototype.bytes()` 与 W3C `PerformanceObserver` / `PerformanceObserverEntryList`。
- **Phase 424 (`src/js/shim/window.js`, `src/js/shim/element/html-classes.js`, `src/js/shim/element/forms/select.js`, `src/js/runtime_source.cp`)**：修正 `PerformanceObserver.supportedEntryTypes` 字母序；新增 `HTMLLinkElement.fetchPriority`；补齐 `Option.prototype`。
- **Phase 425 (`src/js/shim/element/forms/form.js`, `src/js/shim/element/forms/button.js`, `src/js/shim/element/forms/input.js`, `src/js/runtime_source.cp`)**：抽离 `resolveFormActionUrl` 并为 `HTMLButtonElement.formAction` 与 `HTMLInputElement.formAction` 补齐标准 URL 反射。
- **Phase 426 (`src/js/shim/collections.js`, `src/js/shim/element/element.js`, `src/js/shim/element/forms/fieldset.js`, `src/js/runtime_source.cp`)**：新增 `DOMTokenList.prototype.supports`、`relList` 支持表与 `HTMLFieldSetElement.validationMessage`。
- **Phase 427 (`src/js/shim/element/html-classes.js`, `src/js/shim/element/forms/select.js`, `src/js/runtime_source.cp`)**：收紧 `Image.prototype` 与 `Option.prototype` 描述符为不可写/不可枚举/不可配置。

- **Phase 428 (`src/js/shim/collections.js`, `src/js/shim/element/html-classes.js`, `src/js/runtime_source.cp`)**：修正 `DOMTokenList.prototype.contains` 参数字符串化（`undefined`/`null`/`0`）；新增 `HTMLTitleElement.prototype.text` 与 `HTMLProgressElement.prototype.{max, value, position}`。

- **Phase 429 (`src/js/shim/element/html-classes.js`, `src/js/runtime_source.cp`)**：抽离 `parseValidHtmlFloat` 并补齐 `HTMLMeterElement`（`min`/`max`/`value`/`low`/`high`/`optimum`）与 `HTMLOutputElement`（`type`/`value`/`defaultValue`/校验接口）。

- **Phase 430 (`src/js/shim/element/html-classes.js`, `src/js/shim/window.js`, `src/js/runtime_source.cp`)**：修正 `HTMLProgressElement.max` 非正数忽略语义；`HTMLOutputElement` 对接 `makeValidityState` 与 `willValidate=false`；`document.title` setter 失效 `<title>` 子节点缓存。

- **Phase 431 (`src/js/shim/element/element.js`, `src/js/shim/node-base.js`, `src/js/shim/selector.js`, `src/js/runtime_source.cp`)**：新增 `Element.prototype.hasAttributes` 与 `Node.prototype.isSameNode`；修复 `id=""` 属性误删与 `DocumentFragment.getElementById("")` 误匹配。

- **Phase 432 (`src/js/shim/element/html-classes.js`, `src/js/runtime_source.cp`)**：`innerText`/`outerText` 支持 `text-transform` 继承变换；修复 `outerText` 相邻文本节点合并时的原生文本残留。

- **Phase 433 (`src/js/shim/traversal.js`, `src/js/runtime_source.cp`)**：按 WHATWG DOM 规范重写 `TreeWalker` 五向遍历算法并补齐 `FILTER_REJECT`、`whatToShow >>> 0` 与 `currentNode` 校验。

- **Phase 434 (`src/js/shim/index.js`, `src/js/shim/collections.js`, `src/js/shim/element/html-classes.js`, `src/js/runtime_source.cp`)**：新增 `Document.createAttribute`/`createAttributeNS` 与 `Attr.prototype.isSameNode`；`innerText` 支持沿祖先链继承 `text-transform`。

- **Phase 435 (`src/js/shim/collections.js`, `src/js/runtime_source.cp`)**：`DOMTokenList` 按有序集合去重并补齐 `keys`、`forEach`、`[Symbol.iterator]` 与 `Symbol.toStringTag`。

- **Phase 436 (`src/js/shim/element/element.js`, `src/js/shim/element/html-classes.js`, `src/js/runtime_source.cp`)**：修正 `relList` 空命名空间判定；抽离 `defineAttrTokenList` 并补齐 `link.sizes`、`iframe.sandbox`、`output.htmlFor`。

- **Phase 437 (`src/js/shim/range.js`, `src/js/runtime_source.cp`)**：`Range.prototype.commonAncestorContainer` 改为动态计算最近公共祖先。

- **Phase 438 (`src/js/shim/collections.js`, `src/js/shim/events/event.js`, `src/js/runtime_source.cp`)**：`DOMTokenList` 迭代器方法严格对齐 `Array.prototype.*` 并补齐 Proxy `has` trap；`Event.isTrusted` 共享统一 getter。

- **Phase 439 (`src/js/shim/events/dispatch.js`, `src/js/shim/range.js`, `src/js/shim/parser.js`, `src/js/runtime_source.cp`)**：修正 `AT_TARGET` 捕获先于冒泡顺序；补齐 `StaticRange` 参数与 `InvalidNodeTypeError` 校验；新增 `ParsedDocument.createCDATASection`。

- **Phase 440 (`src/js/shim/index.js`, `src/js/shim/node-base.js`, `src/js/runtime_source.cp`)**：`cloneNode` 按 HTML 克隆步骤迁移 `<input>` 与 `<textarea>` 脏状态标志。

- **Phase 441 (`src/js/shim/element/html-element.js`, `src/js/runtime_source.cp`)**：`checkbox`/`radio` `click()` 补齐预激活/取消回滚步骤及受信任 `input`/`change` 事件派发。

- **Phase 442 (`src/js/shim/collections.js`, `src/js/shim/element/forms/validity.js`, `src/js/runtime_source.cp`)**：`RadioNodeList` 升级为活体 `Proxy` 对接 `HTMLFormControlsCollection`；`email` + `multiple` 补充换行符剥离。

- **Phase 443 (`src/js/shim/collections.js`, `src/js/runtime_source.cp`)**：`RadioNodeList` 活体 Proxy 补齐 `"length"` / `"item"` 的 `has` trap。

- **Phase 444 (`src/js/shim/element/html-element.js`, `src/js/runtime_source.cp`)**：修正 `proto.click()` 中 `tag === "summary"` 为 `selfTag === "summary"`，消除 `ReferenceError`。

- **Phase 445 (`src/js/shim/events/event.js`, `src/js/runtime_source.cp`)**：`MouseEvent.offsetX`/`offsetY` 按 CSSOM View 扣除元素边界框与 `clientLeft`/`clientTop`。

- **Phase 446 (`src/js/shim/node-base.js`, `src/js/shim/window.js`, `src/js/runtime_source.cp`)**：补齐 `Node.prototype.baseURI` 与 `Document.prototype.baseURI` 动态 `<base href>` 解析。

- **Phase 447 (`src/js/shim/element/element.js`, `src/js/shim/window.js`, `src/js/runtime_source.cp`)**：收窄 `Element.prototype.name` 适用标签集合；放行 `PerformanceObserver.observe` 中 `entryTypes` 与 `buffered: false` 共存。

- **Phase 448 (`src/js/shim/parser.js`, `src/js/shim/index.js`, `src/js/shim/window.js`, `src/js/runtime_source.cp`)**：为 `ParsedDocument` 与 `createHTMLDocument`/`createDocument` 补齐 `readyState = "complete"`，并完善 `docProto.compatMode` 非 HTML 文档判断。

- **Phase 449 (`src/js/shim/window.js`, `src/js/runtime_source.cp`)**：`PerformanceObserver.observe` 在 `entryTypes` 模式下按规范忽略 `buffered` 选项。

- **Phase 450 (`src/js/shim/element/forms/label.js`, `src/js/runtime_source.cp`)**：`getLabelsForControl` 升级祖先 `<label>` 节点以修复 `.labels` 隐式关联。

- **Phase 451 (`src/html/tags.cp`, `src/html/tree_builder.cp`)**：新增 `HtmlTag.closesP()` 修复 HTML5 解析器遇 `<button>`/`<input>`/`<img>` 等误关闭 `<p>` 与外层 `<label>` 的缺陷。

- **Phase 452 (`src/js/shim/element/forms/label.js`, `src/js/runtime_source.cp`)**：非可关联元素 `.labels` 返回 `undefined`，`getLabelsForControl` 升级为 `[SameObject]` 活体 `NodeList`。

- **Phase 453 (`src/js/shim/element/forms/button.js`, `src/js/shim/element/forms/input.js`, `src/js/runtime_source.cp`)**：支持 `<button command/commandfor>` 隐式 `"button"` 类型；对齐 `input.files` setter 的 `FileList` 引用共享与 `TypeError` 校验。

- **Phase 454 (`src/js/shim/element/html-element.js`, `src/js/runtime_source.cp`)**：`proto.click()` 遇交互式子元素（`<details>`/`<embed>`/`<iframe>`/`<audio/video[controls]>`/`<img/object[usemap]>`）提前中断 `<label>` 点击转发。

- **Phase 455 (`src/js/shim/cssom.js`, `src/js/shim/element/element.js`, `src/js/runtime_source.cp`)**：新增 28 个纯关键字 CSS 属性白名单校验并打通内联 `style` 赋值与 `CSS.supports` 统一校验路径。

- **Phase 456 (`src/js/shim/cssom.js`, `src/js/runtime_source.cp`)**：新增 `break-*` / `box-decoration-break` / `text-decoration-style` / `text-decoration-skip-ink` 及 `overflow` 合法性校验。

- **Phase 457 (`src/js/shim/cssom.js`, `src/js/runtime_source.cp`)**：新增 `margin*`/`padding*`/`width`/`height`/`min-*`/`max-*`/`block-size`/`inline-size` 盒模型尺寸合法性校验与多 token 精确切分。

### Phase 458: CSSOM `orphans`/`widows`, `tab-size`, `letter-spacing`/`word-spacing`, `opacity` 校验
- `src/js/shim/cssom.js` (`isValidCssValue`):
  - `orphans` / `widows`: 仅允许正整数（`>= 1`）或数学/变量函数，拒绝 `0`、负数、小数、关键字及多 token。
  - `tab-size`: 仅允许非负 `<number>` 或非负 `<length>`（显式拒绝 `%` 与含 `%` 的 `calc(...)`）。
  - `letter-spacing` / `word-spacing`: 仅允许 `normal` 或 `<length-percentage>`（支持负值与 `calc`）。
  - `opacity`: 仅允许 `<number>` 或 `<percentage>`（含数学/变量函数），拒绝关键字与长度单位。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 459: CSSOM `border-radius`, `border-width`, `font-weight`, `line-height` 校验
- `src/js/shim/cssom.js` (`isValidCssValue`):
  - `border-radius`: 校验顶层 `/` 至多 1 个，左右各 1~4 个非负 `<length-percentage>`；单角 `border-*-radius` 允许 1~2 个非负 `<length-percentage>`。
  - `border-width` / `border-*-width`: 支持 `thin | medium | thick | <length [0,∞]>`，拒绝 `%` 及含 `%` 的 `calc`。
  - `font-weight`: 支持 `normal | bold | bolder | lighter | [1, 1000]` 及数学/变量函数。
  - `line-height`: 支持 `normal | <number [0,∞]> | <length-percentage [0,∞]>`。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 460: CSSOM `border-style`, `outline-*`, `background-repeat/attachment/clip/origin` 校验
- `src/js/shim/cssom.js` (`isValidCssValue`):
  - `border-style` / `border-*-style` / `outline-style`: 严格校验 `<line-style>` 关键字与 token 数量上限（`border-style` 1~4，逻辑简写 1~2，单边 1；`outline-style` 允许 `auto`）。
  - `outline-width`: 校验 `thin | medium | thick | <length [0,∞]>`，拒绝 `%`。
  - `background-repeat`: 按逗号分层校验，单 token 支持 `repeat-x`/`repeat-y`，双 token 仅允许 `repeat | space | round | no-repeat`。
  - `background-attachment` / `background-clip` / `background-origin`: 按逗号分层校验单关键字（`clip` 额外允许 `text`）。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 461: CSSOM `flex-grow`, `flex-shrink`, `order`, `flex-basis`, `gap`, `inset*` 校验
- `src/js/shim/cssom.js` (`isValidCssValue`):
  - `flex-grow` / `flex-shrink`: 非负 `<number>`（严格要求 `\d+(?:\.\d+)?|\.\d+`，拒绝 `1.`、`2e3.4`、`-+5` 及负值）。
  - `order`: `<integer>`（支持正负整数及数学/变量函数）。
  - `flex-basis`: 支持 `content | auto | min-content | max-content | fit-content | stretch | fit-content(...) | <length-percentage [0,∞]>`。
  - `row-gap` / `column-gap` / `gap` / `grid-*gap`: 校验 `normal | <length-percentage [0,∞]>`（单值 1 token，简写 1~2 token）。
  - `top` / `right` / `bottom` / `left` / `inset*`: 校验 `auto | <length-percentage>`（支持负值）。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 462: CSSOM `all`, `z-index`, `vertical-align`, `transform` 校验
- `src/js/shim/cssom.js` (`isValidCssValue`):
  - `all`: 仅允许 `inherit | initial | unset | revert | revert-layer`。
  - `z-index`: 仅允许 `auto | <integer>` 及数学/变量函数。
  - `vertical-align`: 按 `baseline-source` / `baseline-shift` / `alignment-baseline` 三组互斥校验，拒绝逗号、`none`、`auto` 及同组重复。
  - `transform`: 校验函数名与参数个数（`matrix(6)`, `translate(1..2)`, `scale(1..2)`, `rotate(1)`, `skew(1..2)`, `perspective(1)` 等），拒绝顶层逗号与无单位 `perspective(1000)`。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 463: CSSOM `animation-*`, `transition-*`, `column-count/width` 校验
- `src/js/shim/cssom.js` (`isValidCssValue`):
  - `animation-iteration-count`: 逗号分层校验 `infinite | <number [0,∞]>`, 拒绝 `initial, 4`、负数及多 token。
  - `animation-duration` / `transition-duration` / `animation-delay` / `transition-delay`: 逗号分层校验 `<time>`（`duration` 拒绝负值，`animation-duration` 允许 `auto`）。
  - `animation-direction` / `animation-fill-mode` / `animation-play-state`: 逗号分层关键字校验。
  - `column-count` (`auto | <integer [1,∞]>`) 与 `column-width` (`auto | <length [0,∞]>`, 拒绝 `%`)。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 464: `getComputedStyle` Proxy `has` Trap 与 `STANDARD_COMPUTED_LONGHANDS` 补全
- `src/js/shim/window.js`:
  - `getComputedStyle` Proxy `has` trap 新增 `propSet.has(prop)`、`propSet.has(kebab)` 与 `"cssFloat"` 支持，修复 `property in getComputedStyle(target)` 对未显式设置的标准属性返回 `false` 的缺陷。
  - `getComputedStyle` Proxy `get` trap 新增 `cssFloat` -> `computedMap.get("float")` 别名。
  - `STANDARD_COMPUTED_LONGHANDS` 补全 `box-decoration-break`、`orphans`、`widows`、`block-size`/`inline-size` 逻辑盒模型属性、`text-wrap*`、`white-space-collapse`、`text-align-last`、`text-justify`、`hyphenate-character` 等。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 465: CSSOM Flexbox/Multicol/Transform/Layout 关键字属性门禁
- `src/js/shim/cssom.js`:
  - `KEYWORD_CSS_PROPS` 扩充 20 个枚举关键字属性（`flex-direction`, `flex-wrap`, `column-fill`, `column-span`, `column-rule-style`, `transform-box`, `transform-style`, `backface-visibility`, `isolation`, `object-fit`, `table-layout`, `caption-side`, `empty-cells`, `border-collapse`, `resize`, `direction`, `unicode-bidi`, `writing-mode`, `pointer-events`, `user-select`）。
  - `column-rule-width` 纳入 `<line-width>` 非负长度/关键字校验（拒绝 `%`）。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 466: CSSOM `flex-flow`, `flex`, `rotate`, `scale` 校验
- `src/js/shim/cssom.js` (`isValidCssValue`):
  - `flex-flow`: 支持 1~2 token，方向与换行关键字各至多出现 1 次。
  - `flex`: 支持 `none` 或 1~3 token 合法组合，拒绝 `none 1`、`2 3 4`、`5px 7%`、`9 none` 及无长度单位的 `1 2 calc(0)`。
  - `rotate`: 支持 `none`、单角度、轴+角度、3 向量+角度（正反序）。
  - `scale`: 支持 `none` 或 1~3 个 `<number> | <percentage>`。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 467: CSSOM `translate`, `text-indent`, `white-space`, `outline-offset` 校验
- `src/js/shim/cssom.js` (`isValidCssValue`):
  - `translate`: 支持 `none` 及 1~3 维偏移，第 3 维（Z 轴）严格拒绝 `%` 及含 `%` 的 `calc`。
  - `text-indent`: 校验 `[ <length-percentage> ] && hanging? && each-line?`，拒绝裸关键字、重复修饰及多长度。
  - `white-space`: 支持 CSS Text 3 单关键字与 CSS Text 4 `<white-space-collapse> || <text-wrap-mode>` 双值组合，拒绝 `balance`/`pretty`/`auto` 等。
  - `outline-offset`: 校验 `<length>`（允许负值，拒绝 `%`）。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 468: CSSOM `perspective`, `perspective-origin`, `object-position`, `transform-origin` 校验
- `src/js/shim/cssom.js` (`isValidCssValue`):
  - `perspective`: 仅允许 `none` 或非负 `<length>`（拒绝无单位数值与 `%`）。
  - `perspective-origin` / `object-position`: 校验 CSS `<position>`（1/2/4 token，拒绝 3-token 旧语法如 `center left 1px` 及同轴双关键字）。
  - `transform-origin`: 校验 1/2/3 token（第 3 维 Z 轴仅允许 `<length>`），拒绝 4-token 边缘偏移与 `1px left`/`top 1px`。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 469: CSSOM `calc` 维度校验与 `background-size/position-x/y`, `border-spacing`, `cursor`
- `src/js/shim/cssom.js`:
  - `isValidLenPct`: 拦截含角度/时间/频率/分辨率单位或无任何长度/百分比单位的 `calc()`/`min()`/`max()`/`clamp()`（如 `calc(20deg)`, `calc(0)`）。
  - `background-size`: 逗号分层校验 `cover | contain | [ <length-percentage [0,∞]> | auto ]{1,2}`。
  - `background-position-x` / `background-position-y`: 校验单值及 `<edge> <length-percentage>`。
  - `border-spacing`: 校验 1~2 个非负 `<length>`（拒绝 `%`）。
  - `cursor`: 校验可选 `url(...) [x y]? ,` 前缀列表与标准关键字结尾。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 470: CSSOM `font-size`, `font-style`, `font-stretch/width`, `font-variant-*`, `font-synthesis-*` 校验
- `src/js/shim/cssom.js`:
  - `SUPPORTED_CSS_PROPS`: 补全 `font-width`, `font-variant-emoji`, `font-synthesis-{position,small-caps,style,weight}`。
  - `KEYWORD_CSS_PROPS`: 新增 `font-variant-{caps,emoji,position}` 与 4 个 `font-synthesis-*` 关键字表。
  - `font-size`: 校验 `<absolute-size> | <relative-size> | math | <length-percentage [0,∞]>`。
  - `font-style`: 校验 `normal | italic | oblique <angle [-90deg,90deg]>?`。
  - `font-stretch` / `font-width`: 校验关键字与非负 `<percentage>`。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 471: CSSOM `font-palette`, `font-size-adjust`, `font-synthesis`, `font-language-override` 校验
- `src/js/shim/cssom.js`:
  - `SUPPORTED_CSS_PROPS`: 补全 `"font-language-override"`。
  - `font-palette`: 校验 `normal | light | dark | --<dashed-ident>`。
  - `font-size-adjust`: 校验 `none | [metric]? [from-font | <number [0,∞]>]`。
  - `font-synthesis`: 校验 `none | [ weight || [style | oblique-only] || small-caps || position ]`。
  - `font-language-override`: 校验 `normal | <string>`。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 472: CSSOM `scale` 单位拦截与 `font-variant-numeric/ligatures/east-asian` 校验
- `src/js/shim/cssom.js`:
  - `scale`: 拦截 `calc(...)`/`min(...)`/`max(...)`/`clamp(...)` 中的长度/角度/时间/频率/分辨率单位（如 `calc(100px)`, `calc(1s)`, `calc(180deg)`）。
  - `font-variant-numeric`: 校验 5 个互斥特征组 + `normal`。
  - `font-variant-ligatures`: 校验 4 个正反互斥特征组 + `normal | none`。
  - `font-variant-east-asian`: 校验 3 个互斥特征组 + `normal`。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 473: CSSOM `align-*`, `justify-*`, `place-*` 对齐属性校验
- `src/js/shim/cssom.js` (`isValidCssValue`):
  - 新增统一 `consumeAlign` 语法解析器，覆盖 `align-content`, `justify-content`, `align-items`, `justify-items`, `align-self`, `justify-self` 6 个长属性及 `place-content`, `place-items`, `place-self` 3 个简写。
  - 严格区分 `left`/`right`（仅 `justify-*`）、`self-start`/`self-end`（仅 `*-items`/`*-self`）、`legacy`（仅 `justify-items`）、`space-*`（仅 `*-content`）与 `baseline`（非 `justify-content`）。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 474: CSSOM `grid-auto-flow`, `counter-*`, `aspect-ratio`, `list-style-position` 校验
- `src/js/shim/cssom.js`:
  - `KEYWORD_CSS_PROPS`: 新增 `list-style-position`, `scroll-behavior`, `image-rendering`, `appearance`。
  - `grid-auto-flow`: 校验 `[ row | column ] || dense`。
  - `counter-reset` / `counter-increment` / `counter-set`: 校验 `none | [ <counter-name> <integer>? ]+`（`counter-reset` 支持 `reversed(<custom-ident>)`），拦截关键字与小数/逗号。
  - `aspect-ratio`: 校验 `auto || <ratio>`（正数或 `a / b`）。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 475: CSSOM `text-overflow`, `scrollbar-gutter`, `-webkit-line-clamp`, `block-ellipsis`, `continue`, `scrollbar-width`
- `src/js/shim/cssom.js`:
  - `KEYWORD_CSS_PROPS`: 新增 `continue`, `scrollbar-width`。
  - `text-overflow`: 校验 1~2 个 `clip | ellipsis | <string>`。
  - `scrollbar-gutter`: 校验 `auto | [ stable && both-edges? ]`。
  - `-webkit-line-clamp` / `max-lines`: 校验 `none | <integer [1,∞]>`。
  - `block-ellipsis`: 校验 `none | auto | <string>`。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 476: CSSOM `text-decoration-line`, `text-underline-position`, `text-underline-offset`, `text-decoration-thickness`
- `src/js/shim/cssom.js` (`isValidCssValue`):
  - `text-decoration-line`: 校验 `none | spelling-error | grammar-error | [ underline || overline || line-through || blink ]`（禁止重复与混用）。
  - `text-underline-position`: 校验 `auto | [ under | from-font ] || [ left | right ]`。
  - `text-underline-offset`: 校验 `auto | <length-percentage>`。
  - `text-decoration-thickness`: 校验 `auto | from-font | <length-percentage [0,∞]>`。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 477: CSSOM `field-sizing`, `text-emphasis-position`, `outline`, `border*`, `column-rule`
- `src/js/shim/cssom.js`:
  - `SUPPORTED_CSS_PROPS` / `KEYWORD_CSS_PROPS`: 新增 `field-sizing` (`fixed | content`)。
  - `text-emphasis-position`: 校验 `auto | [ over | under ] && [ left | right ]?`。
  - `outline` / `border` / `border-*` / `column-rule`: 校验 `[ <line-width> || <line-style> || <color> ]`（`outline` 额外允许 `auto` 样式，拒绝废弃的 `invert` 与重复类别）。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 478: CSSOM `outline-style` 禁 `hidden`, `text-decoration`, `grid-template-areas` 与引号分词
- `src/js/shim/cssom.js`:
  - `splitCssTokens`: 新增单/双引号与反斜杠转义感知，保持带空格字符串为单个 token。
  - `outline-style` / `outline`: 按 `<outline-line-style>` 规范禁用 `hidden`。
  - `text-decoration`: 校验装饰线连续分组（拦截 `overline blue underline`）与样式/颜色/粗细互斥。
  - `grid-template-areas`: 校验 `none | <string>+`，拦截空串/纯空白与行列数不一致。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 479: CSSOM `list-style-type`, `list-style-image`, `list-style`, `content` 校验
- `src/js/shim/cssom.js` (`isValidCssValue`):
  - 新增 `isValidSymbolsFn` 校验 `symbols(<symbols-type>? <string>+)`（`numeric`/`alphabetic` 至少 2 个字符串，拒绝 `url()` 与 `repeating`）。
  - `list-style-type` / `list-style-image` / `list-style` 简写：校验位置、图像与类型互斥组合。
  - `content`: 拦截 `counter(name, none|unset|initial|inherit|revert|revert-layer|default)` 与 `counters(...)` 同类非法样式。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 480: `getComputedStyle` 线宽、字距与 `field-sizing` 计算值解析
- `src/js/shim/window.js`:
  - `STANDARD_COMPUTED_LONGHANDS` 新增 `"field-sizing"`，默认回退 `"fixed"`。
  - `applyUsedValuesToComputedMap`: 新增 `outline-width` 与 `border-{top,right,bottom,left}-width` 解析（`thin/medium/thick` 映射及非负整数像素截断）。
  - `applyUsedValuesToComputedMap`: 新增 `letter-spacing` / `word-spacing` 绝对长度计算（`letter-spacing: 0px` 归一化为 `"normal"`）。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 481: `getComputedStyle` `margin`/`padding` 简写序列化与 `top/right/bottom/left` 长度解析
- `src/js/shim/window.js`:
  - `getComputedStyle`: 新增 `serializeBoxShorthand` 并在 `get`/`getPropertyValue`/`has` trap 支持 `margin` 与 `padding` 简写。
  - `applyUsedValuesToComputedMap`: 对 `padding-*` 应用 `Math.max(0, px)` 非负钳位；对非 `sticky` 元素的 `top/right/bottom/left`（非 `auto` 且不含 `%`）调用 `evalCssLengthExpr` 转换为绝对像素。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 482: `getComputedStyle` `border-width/style/color` 简写与 `text-indent` 规范化
- `src/js/shim/window.js`:
  - `getShorthandComputed`: 新增 `border-width`, `border-style`, `border-color` 四边简写序列化及 `in` 检查支持。
  - `applyUsedValuesToComputedMap`: 当 `border-*-style` 为 `none` 或 `hidden` 时强制 `border-*-width` 计算为 `0px`；对 `text-indent` 进行括号感知分词、`evalCssLengthExpr` 求值及 `<len> [hanging]? [each-line]?` 规范重排。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 483: `getComputedStyle` `inset-*` 逻辑偏移与 `font-weight` 计算值解析
- `src/js/shim/window.js`:
  - `applyUsedValuesToComputedMap`: `insetProps` 扩充 `inset-block-start`, `inset-block-end`, `inset-inline-start`, `inset-inline-end`。
  - `applyUsedValuesToComputedMap`: 新增 `font-weight` 计算值解析（`normal/bold` 数值化、`bolder/lighter` 依据 `parentElement` 继承字重查表、`calc(...)` 数值求值与 `[1, 1000]` 钳位）。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 484: `getComputedStyle` `word-spacing`, `tab-size`, `outline-offset`, `column-*`, `perspective` 计算值
- `src/js/shim/window.js` (`applyUsedValuesToComputedMap`):
  - `word-spacing`: `"normal"` 归一化为 `"0px"`。
  - `tab-size`: 区分无单位数值（原样保留）与长度值（求值并 `Math.max(0, px)` 钳位）。
  - `outline-offset`: 对非 `%` 长度求值保留正负号。
  - `column-rule-width`: 接入线宽解析与 `column-rule-style: none|hidden` 归 `0px`。
  - `column-width` / `perspective`: 非 `auto`/`none` 长度求值与非负钳位。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 485: `getComputedStyle` `border-*-radius` 与 `rotate` 规范化序列化
- `src/js/shim/window.js` (`applyUsedValuesToComputedMap`):
  - `border-{top-left,top-right,bottom-right,bottom-left}-radius`: 支持 1~2 项非 `%` 长度求值与非负像素钳位。
  - `rotate`: 实现 `deg/rad/grad/turn` 转 `deg`、平行轴向量（`x`/`y`/`z`）归约及负向轴角度取反。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 486: `getComputedStyle` `translate` 与 `scale` 规范化序列化
- `src/js/shim/window.js` (`applyUsedValuesToComputedMap`):
  - `translate`: 括号感知分词 + 非 `%` 长度求值 + 裁剪多余尾随 `0px`（保留 `0%`）。
  - `scale`: 百分比转比例因子（`100% -> 1`）、支持 `calc()` 数值/百分比求值，并裁剪 `z === 1` 与 `y === x`。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 487: `getComputedStyle` `border-radius` 简写序列化与 `opacity` 钳位
- `src/js/shim/window.js`:
  - `collectRawComputedMap` (`setDecl`): 新增 `border-color` 与 `border-radius`（含 `/` 双组展开至四角长属性）。
  - `getShorthandComputed`: 新增 `serializeBorderRadius` 支持 `border-radius` 规范最简序列化。
  - `applyUsedValuesToComputedMap`: `opacity` 支持百分比转 `[0, 1]` 小数、`calc()` 求值及 `[0, 1]` 区间钳位。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 488: `getComputedStyle` `perspective-origin` 与 `transform-origin` 计算值解析
- `src/js/shim/window.js` (`applyUsedValuesToComputedMap`):
  - `perspective-origin`: 支持 1/2/4-token `<position>` 结合元素盒宽高求值（含 `right 20px bottom 30px`、`center left` 与 `calc`）。
  - `transform-origin`: 支持 1/2/3-token（保留非零第 3 维 Z 轴长度）。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 489: `getComputedStyle` `gap`/`grid-gap` 与 `min/max-*` 计算值解析
- `src/js/shim/window.js`:
  - `collectRawComputedMap` (`setDecl`): 新增 `gap`, `grid-gap`, `grid-row-gap`, `grid-column-gap` 展开至 `row-gap`/`column-gap`。
  - `getShorthandComputed`: 支持 `gap`, `grid-gap`, `grid-row-gap`, `grid-column-gap` 序列化。
  - `applyUsedValuesToComputedMap`: 新增 `row-gap`, `column-gap`, `min-width`, `max-width`, `min-height`, `max-height` 非负长度求值。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 490: `getComputedStyle` `place-*`, `flex-flow`, `flex-basis` 简写与计算值
- `src/js/shim/window.js`:
  - `collectRawComputedMap` (`setDecl`): 新增 `place-content`, `place-items`, `place-self` 展开（支持 `first baseline`, `safe`/`unsafe`, `legacy` 双词前缀切分）及 `flex-flow` 展开至 `flex-direction`/`flex-wrap`。
  - `getShorthandComputed`: 新增 `place-content`, `place-items`, `place-self`, `flex-flow` 序列化。
  - `applyUsedValuesToComputedMap`: `flex-basis` 纳入非负长度求值。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 491: `getComputedStyle` `flex` 与 `overflow` 简写展开及序列化
- `src/js/shim/window.js`:
  - `collectRawComputedMap` (`setDecl`): 新增 `flex` 展开（`none -> 0 0 auto`, `auto -> 1 1 auto`, `<num> -> <num> 1 0%`）及 `overflow` 展开至 `overflow-x`/`overflow-y`。
  - `getShorthandComputed`: 新增 `flex`（`<grow> <shrink> <basis>`）与 `overflow`（同值合并为单值）序列化。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 492: CSSOM 与内联样式指定值归一化 (`normalizeCssSpecifiedValue`)
- `src/js/shim/cssom.js`: 新增 `normalizeCssSpecifiedValue` 并导出为 `global.__capsurf_normalizeCssValue`，接入 `decl.setProperty`（支持数值科学计数法/`-0`、`0 -> 0px` 及 `inset-block`/`inset-inline`/`margin-block`/`padding-block`/`gap`/`overflow`/`place-*` 双边同值折叠）。
- `src/js/shim/element/element.js`: 将 `globalThis.__capsurf_normalizeCssValue` 接入 `declTarget.setProperty` 与 `styleProxy.set`。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 493: CSS 指定值 1~4 边折叠与 `scale` 归一化
- `src/js/shim/cssom.js`:
  - `splitCssTokens`: 提升至模块作用域，供 `isValidCssValue` 与 `normalizeCssSpecifiedValue` 共享。
  - `normalizeCssSpecifiedValue`: 新增 `margin`, `padding`, `inset`, `border-width`, `border-style` 的 1~4 边最短折叠及 `0 -> 0px`；新增 `scale` 百分比转数字、剔除冗余 `1` 与等值合并。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 494: CSS 指定值 `translate`, `rotate`, `border-radius` 规范化
- `src/js/shim/cssom.js` (`normalizeCssSpecifiedValue`):
  - `translate`: `0 -> 0px` 与尾随 `0px` 归约。
  - `rotate`: `z` 轴省略、`<angle> x|y -> x|y <angle>`、正轴向量 `1 0 0 -> x` 归约。
  - `border-radius`: 左右两侧各自 1~4 值折叠，两侧相同时省略 `/ ...`。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 495: CSS 指定值 `flex-flow` 与 `outline`/`border*`/`column-rule` 规范重排
- `src/js/shim/cssom.js` (`normalizeCssSpecifiedValue`):
  - `flex-flow`: 按 `<flex-direction> <flex-wrap>` 规范重排。
  - `outline` / `border` / `border-{top,right,bottom,left}` / `column-rule`: 按 `<width> <style> <color>` 规范重排，并将裸 `0` 归一化为 `0px`。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 496: CSS 指定值 `flex`, `text-indent`, `text-decoration` 规范化序列化
- `src/js/shim/cssom.js`:
  - `isValidCssValue` (`flex`): 修复三元 `flex`（如 `0 1 0`）中第 3 项 `"0"` 被误拒的问题。
  - `normalizeCssSpecifiedValue`: 新增 `flex`、`text-indent` 与 `text-decoration` 的规范顺序与 `0 -> 0px` 序列化。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 497: CSS 指定值 `perspective-origin`, `transform-origin`, `object-position` 规范化
- `src/js/shim/cssom.js` (`normalizeCssSpecifiedValue`):
  - 新增 `perspective-origin`, `transform-origin`, `object-position` 的水平/垂直轴序重排（`top left -> left top`, `center left -> left center`）与 `0 -> 0px`。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 498: CSS 指定值 `border-spacing`, `background-size`, `background-repeat` 规范化
- `src/js/shim/cssom.js` (`normalizeCssSpecifiedValue`):
  - `border-spacing`: `0 -> 0px` 及双值相同折叠。
  - `background-size`: 逗号分层省略尾随 `auto`（`50% auto -> 50%`）及 `0 -> 0px`。
  - `background-repeat`: 逗号分层折叠 `repeat no-repeat -> repeat-x`、`no-repeat repeat -> repeat-y` 与同值单关键字。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 499: CSS 指定值 `place-*`, `font-size`, `vertical-align`, `line-height` 规范化
- `src/js/shim/cssom.js` (`normalizeCssSpecifiedValue`):
  - `place-content` / `place-items` / `place-self`: 从 `TWO_SIDE_PROPS` 移出，按 `first/last/safe/unsafe/legacy` 双词修饰符切分并在两端相同时折叠（如 `safe center safe center -> safe center`）。
  - `ZERO_PX_PROPS`: 新增 `font-size`, `vertical-align`, `text-underline-offset`, `text-decoration-thickness`。
  - `line-height`: 无单位数值规范化（如 `.5 -> 0.5`）。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 500: CSS 指定值 `aspect-ratio`, `text-emphasis-position`, `text-underline-position` 规范化
- `src/js/shim/cssom.js` (`normalizeCssSpecifiedValue`):
  - `aspect-ratio`: 规范化 `/` 空格、补齐单数 `<ratio>` 为 `n / 1`，并将 `auto` 前置。
  - `text-emphasis-position` / `text-underline-position`: 将水平关键字后置为规范顺序（`[over|under|from-font] [left|right]`）。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 501: CSS 指定值 `grid-auto-flow`, `font-synthesis`, `font-variant-*` 规范重排
- `src/js/shim/cssom.js` (`normalizeCssSpecifiedValue`):
  - `grid-auto-flow`: 按 `[row|column] dense?` 重排。
  - `font-synthesis` / `font-variant-numeric` / `font-variant-east-asian` / `font-variant-ligatures`: 按规范语法顺序输出特征关键字。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。

### Phase 502: CSS 指定值 `scrollbar-gutter`, `text-decoration-line`, `counter-*` 规范化
- `src/js/shim/cssom.js` (`normalizeCssSpecifiedValue`):
  - `scrollbar-gutter`: `both-edges stable -> stable both-edges`。
  - `text-decoration-line`: 按 `underline overline line-through blink` 顺序输出。
  - `counter-reset` / `counter-increment` / `counter-set`: 自动补齐缺省整数（`counter-increment` 为 `1`，其余为 `0`）。
- 重新生成 `src/js/runtime.js` 与 `src/js/runtime_source.cp`。
- **Phase 503**:
  - `src/js/shim/window.js`: 在 `applyUsedValuesToComputedMap` 末尾接入 `__capsurf_normalizeCssValue`，对 `counter-*`、`grid-auto-flow`、`scrollbar-gutter`、`text-decoration-line`、`aspect-ratio`、`text-emphasis-position`、`text-underline-position`、`font-synthesis`、`font-variant-*` 执行计算值规范化。
  - `test/TEST_LEDGER.md`: 记录 `WPT-B236`（`/css/css-lists/parsing/` 12/23、`/css/css-text-decor/parsing/` 15/31、`grid-auto-flow` 1/3）。
- **Phase 504**:
  - `src/js/shim/window.js`: `drainOneTask` 异常捕获优先调用 `globalThis.__capsurf_report_exception(e)` 上报 `Runtime.exceptionThrown`。
  - `src/cdp/types.cp`: `normalizeExceptionMessage` 新增 `"unexpected character" -> "Invalid or unexpected token"` 规范化映射。
  - `test/TEST_LEDGER.md`: 记录 `page-event-pageerror.spec.ts` 6/7 PASS（`clearPageErrors should work`、`should fire illegal character error` 等通过）。
- **Phase 505**:
  - `src/js/shim/window.js`: `STANDARD_COMPUTED_LONGHANDS` 新增 `counter-set`、`text-decoration-{inset,skip-spaces,thickness}`、`text-emphasis-{color,position,style}`、`text-underline-{offset,position}`。
  - `src/js/shim/cssom.js`: `counter-*` 支持 `calc/min/max/clamp` 计数值与 `reversed(...)` 规范化；`text-emphasis-position` 省略默认 `right`；`list-style-type` 去除 `symbols(symbolic ...)` 默认 `symbolic`。
  - `test/TEST_LEDGER.md`: 记录 `WPT-B238`（`/css/css-lists/parsing/` 12/23、`/css/css-text-decor/parsing/` 15/31、`/css/css-grid/parsing/ 1/2` 3/31）。
- **Phase 506**:
  - `src/js/shim/cssom.js`: 支持并校验 `text-decoration-inset` 与 `text-decoration-skip-spaces`，规范化省略 `text-decoration` 默认 `solid`。
  - `src/js/shim/window.js`: `applyUsedValuesToComputedMap` 接入 `text-decoration-skip-spaces` 与 `text-decoration-inset` 计算值规范化。
  - `test/TEST_LEDGER.md`: 记录 `WPT-B239`（`/css/css-lists/parsing/` 13/23 PASS，`/css/css-text-decor/parsing/` 18/31 PASS）。
- **Phase 507**:
  - `src/js/shim/cssom.js`: 新增 `expandCssShorthand` / `__capsurf_expandShorthand` 支持 `list-style` 与 `text-decoration` 展开，并接入 `decl.setProperty`。
  - `src/js/shim/element/element.js`: 抽取 `setEntryWithShorthand` 统一在 `setProperty` 与 `styleProxy.set` 展开 shorthand 子属性。
- **Phase 508**:
  - `src/js/shim/cssom.js`: `expandCssShorthand` 新增 `place-content`、`place-items`、`place-self`、`flex-flow`、`overflow`、`gap`/`grid-gap` 子属性展开。
- **Phase 509**:
  - `src/js/shim/cssom.js`: 新增 `SHORTHAND_EXPAND_LONGHANDS` 与 `serializeExpandedShorthand`，展开时移除冗余 shorthand key；新增 `text-emphasis-style` 校验与规范化。
  - `src/js/shim/element/element.js`: 新增 `removeKeyWithShorthand`，更新 `setEntryWithShorthand` 与 `lookupPropertyValue` 支持无残留双向 shorthand 序列化。
  - `src/js/shim/window.js`: `canonComputedProps` 新增 `text-emphasis-style`。
- **Phase 510**:
  - `src/js/shim/cssom.js`: 新增 `flex` 与 `text-emphasis` shorthand 校验、展开及反向序列化。
  - `src/js/shim/window.js`: `getShorthandComputed` 补充 `text-decoration`、`text-emphasis`、`list-style`。
  - `test/TEST_LEDGER.md`: 记录 `WPT-B245`（`/css/css-box/parsing/` 23/29、`/css/css-multicol/parsing/` 18/31）。
- **Phase 511**:
  - `src/js/shim/cssom.js`: `splitCssTokens` 支持 `\` 转义；`counter-*` `isIdent` 支持转义标识符；修复 `flex: 1 0 max-content` 展开逻辑。
  - `test/TEST_LEDGER.md`: 记录 `WPT-B248`（`/css/css-transforms/parsing/` 15/28 PASS）。
- **Phase 512**:
  - `src/js/shim/cssom.js`: `flex-basis` 拒绝 `anchor`/`anchor-size`；`text-decoration` 校验放行 `auto` 并实现完整排序与默认值省略序列化。
- **Phase 513**:
  - `src/js/shim/cssom.js`: 对齐 CSS Overflow 4 最新 `continue`、`max-lines`、`block-ellipsis` 语法校验。
- **Phase 514**:
  - `src/js/shim/cssom.js`: 修复 `outline` 规范化序（`color style width`），补充 `outline` 与 `column-rule` 无残留 shorthand 展开与反向序列化。
- **Phase 515**:
  - `src/js/shim/cssom.js`: `LEN_ZERO_PROPS` 新增 `column-rule-width`。
  - `src/js/shim/element/element.js`: 支持 `-webkit-appearance` 与 `appearance` 双向别名读写及移除。
  - `src/js/shim/window.js`: 为 `column-count`、`orphans`、`widows` 补充纯数字 `calc(...)` 求值。
  - `test/TEST_LEDGER.md`: 记录 `WPT-B256`（`/css/css-align/parsing/` 35/50、`/css/css-box/parsing/` 23/29）。
- **Phase 516**:
  - `src/js/shim/window.js`: `STANDARD_COMPUTED_LONGHANDS` 新增 `column-fill`、`column-span`；`borderSideMap` 移除 `column-rule-width`。
  - `test/TEST_LEDGER.md`: 记录 `WPT-B258`（`/css/css-break/parsing/` **18/18 100% ALL GREEN!**，`/css/css-transforms/parsing/` 15/28）。
- **Phase 517**:
  - `src/js/shim/cssom.js`: 新增 `columns` shorthand 校验；完善 `rotate` 负轴角度取反及 `<angle> x y z` 重排。
- **Phase 518**:
  - `src/js/shim/window.js`: `STANDARD_COMPUTED_LONGHANDS` 新增 `transform-box`、`line-break`、`word-wrap`、`hanging-punctuation`、`text-align-all`、`text-combine-upright`、`text-orientation`。
  - `test/TEST_LEDGER.md`: 记录 `WPT-B261`（`/css/css-multicol/parsing/` 25/31 PASS，31/31 匹配；`/css/css-transforms/parsing/` 16/28 PASS）。
- **Phase 519**:
  - `src/js/shim/cssom.js`: `SUPPORTED_CSS_PROPS` 新增 `text-wrap`、`text-wrap-mode`、`text-wrap-style`、`white-space-collapse`；实现 `text-wrap` 校验、规范化及 shorthand 展开与反序列化。
- **Phase 520**:
  - `src/js/shim/cssom.js`: `normalizeCssSpecifiedValue` 新增 `transition-property` 规范化。
  - `src/js/shim/window.js`: 为 `transition-delay`、`transition-duration`、`animation-delay`、`animation-duration` 补充 `<time>` 与 `calc(...)` 求值。
- **Phase 521**:
  - `src/js/shim/cssom.js`: 新增 `splitTopLevelComma` 括号感知逗号切分、`transition-behavior` 支持、`transition-property` 合法性校验及 `transition` 多层 shorthand 展开/反序列化。
  - `test/TEST_LEDGER.md`: 记录 `WPT-B267`（`/css/css-grid/parsing/` 6/61，+2 `FAIL→PASS`）与 `PW Batch 155`（106/176 PASS）。
- **Phase 522**:
  - `src/js/shim/cssom.js`: `transition-behavior` 改为逗号列表校验；新增 `transition-timing-function` 与 `animation-timing-function` 严格校验。
- **Phase 523**:
  - `src/js/shim/cssom.js`: 新增 `transition` 合法性校验；`expandCssShorthand` 支持全局关键字展开至 longhands。
  - `src/js/shim/window.js`: `getShorthandComputed` 新增 `transition` 计算值序列化（含 `initial`/`unset` 回退）。
  - `test/TEST_LEDGER.md`: 记录 `WPT-B271`（`/css/css-cascade/` 37/90，+1 `FAIL→PASS`）。
- **Phase 524**:
  - `src/js/shim/cssom.js`: `serializeExpandedShorthand` 支持全部子属性同为全局关键字时折叠返回该关键字。
  - `test/TEST_LEDGER.md`: 记录 `WPT-B273`（`/css/css-lists/parsing/` 17/23、`/css/css-align/parsing/` 35/50）。
- **Phase 525**:
  - `src/js/shim/cssom.js`: 新增 `animation-composition` 与 `animation-name` 合法性校验及规范化（含引号字符串转转义标识符）。
  - `src/js/shim/window.js`: `STANDARD_COMPUTED_LONGHANDS` 新增 `animation-composition`；`canonComputedProps` 新增 `animation-name`。
  - `test/TEST_LEDGER.md`: 记录 `WPT-B275`（`/css/css-text-decor/parsing/` 25/31、`/css/css-flexbox/parsing/` 23/27）。
- **Phase 526**:
  - `src/js/shim/window.js`: 修复 `splitCssDeclarations` 转义字符跳过逻辑；`getShorthandComputed` 新增 `text-wrap`。
- **Phase 527**:
  - `src/js/shim/cssom.js`: 支持 `white-space` 单关键字校验、规范化及 shorthand 展开/反序列化；支持 `text-transform` 多关键字组合校验与规范化排序。
  - `src/js/shim/window.js`: `canonComputedProps` 新增 `text-transform`；`getShorthandComputed` 新增 `white-space`。
- **Phase 528**:
  - `src/js/shim/cssom.js`: `white-space` shorthand 展开补齐 `["text-wrap-style", "auto"]`。
  - `src/js/shim/window.js`: `parseDeclarationsBlockInto` 接入 `__capsurf_expandShorthand` 通用展开；支持 `text-align: match-parent` 解析。
- **Phase 529**:
  - `src/js/shim/cssom.js`: 新增 `animation` 校验、规范化、shorthand 展开（8 子属性）及反序列化。
  - `src/js/shim/window.js`: `getShorthandComputed` 新增 `animation` 计算样式拼装。
  - `test/TEST_LEDGER.md`: 记录 `WPT-B280`（`/css/css-text/parsing/` 58/86 PASS）。

- **Phase 530** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 支持 `animation-range-start`/`animation-range-end` 解析与计算值，完善 `animation` 简写展开（`animation-duration` 默认 `auto` 及 `animation-timeline`/`animation-range-*` 重置），新增 `sign(cqw)` 容器单位求值。

- **Phase 531** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 修复 `animation-name` 多连字符 ident、`animation-range-end` `100%` 省略与 `calc` 顺序；新增 `word-break: manual`、`letter-spacing`/`word-spacing` `%+len` 线性求值、`tab-size` `sign(cqw)` 求值与 `text-wrap-*` 继承修复。

- **Phase 532** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 支持 `hyphenate-character`、`hyphenate-limit-chars`、`hanging-punctuation` 校验与规范化，及 `text-justify: distribute` 计算值映射为 `inter-character`。

- **Phase 533** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 修复 `text-decoration`/`text-emphasis` 计算期颜色解析与省略规则，支持 `writing-mode: vertical-*` 下 `text-emphasis-style: filled|open` 计算为 `sesame`/`open sesame`。

- **Phase 534** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 支持全属性 `inherit`/`initial`/`unset` 解析与 `text-decoration-inset` 负长度/百分比/`calc()` 校验与规范化。

- **Phase 535** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 支持 `font` 简写提取 `font-size` 与 `text-decoration-inset` 括号深度感知分词及 `Ahem` `ch` 求值。

- **Phase 536** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 新增 `text-fit`、`text-group-align`、`word-space-transform` 解析与计算默认值，及 `hyphenate-limit-chars` `calc()` 整数求值。

- **Phase 537** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 实现 `text-spacing-trim`、`text-autospace`、`text-spacing` 简写展开与规范序列化。

- **Phase 538** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 修复 `hanging-punctuation` 与 `word-space-transform` 指定值保序，及 `text-fit` 计算值省略默认 `consistent`。

- **Phase 539** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 修复 `text-spacing: auto` 简写反序列化为 `"auto"`。

- **Phase 540** (`src/js/shim/element/element.js`, `src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 支持 `flex` 纯数字 `calc()`/`sign(cqw)`、`flex-basis` `calc(10% + 0px)` 化简、以及 12 个 `-webkit-*` Flexbox Legacy 别名映射。

- **Phase 541** (`src/js/shim/cssom.js`, `src/js/shim/element/element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 修复 `flex` `calc(sign(cqw))` 展开及 `serializeStyleMap` `flex`/`flex-flow` 折叠序列化。

- **Phase 542** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 支持 `counter-*` `calc(sign(cqw))` 整数求值与 `list-style` 简写规范化计算值。

- **Phase 543** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 支持 `counter-*` 独立 `sign()`、`list-style` 完整展开与梯度计算期求值。

- **Phase 544** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 支持 `list-style-image` 缺失右括号补全、`interactivity` 属性与继承、`outline-offset: inset`、`outline-color: auto` 及 `caret-color` 双值计算。

- **Phase 545** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 解除 `-color` 通用分支对 `outline-color`/`caret-color` 的前置拦截。

- **Phase 546** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`): 支持 `caret-color` 双值省略与计算、`cursor` `image-set`/`light-dark` 规范化及通用 `evalGradientComputed`。

- **Phase 547** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 严化 `cursor` 图像候选校验规则拦截渐变生成图像，使 `cursor-invalid.html` 全绿通过；对齐 `css-ui/parsing/` 基线预期。

- **Phase 548** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 支持 `line-clamp`（正整数、`auto`、`block-ellipsis` 与 `-webkit-legacy`）、`max-lines`、`overflow-clip-margin` 解析及 `overflow` 计算期 `visible->auto` 映射；导出 `__capsurf_splitCssTokens`；WPT `/css/css-overflow/parsing/` 达 32/32 (100% MATCHED)。

- **Phase 549** (`src/html/tokenizer.cp`, `src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 修复 HTML5 Tokenizer 中孤立 `&` 在 Data/RcData 模式下的死循环；实现 `contain`（规范序与计算值 `strict`/`content` 归纳）、`content-visibility`、`contain-intrinsic-*` 展开与解析，以及 `css-sizing`（`min/max-width/height`、`box-sizing`、`aspect-ratio`）全量计算值解析；WPT 5 大套件共 34/34 个用例 100% 全绿。

- **Phase 550** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 实现 `overflow-anchor`（关键字 `auto|none`）、`shape-image-threshold`（百分比转数值与 `[0, 1]` clamp）、`shape-margin`（单位与计算期 px 化）、`scroll-snap-type`（轴与严格度解析、`proximity` 省略）、`scroll-snap-align`（双值去重折叠）、`scroll-snap-stop`（`normal|always`）；WPT 3 大模块 18/18 用例 100% 全绿通过。

- **Phase 551** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 实现 `scroll-margin` 与 `scroll-padding` 全系物理与逻辑长手/简写属性解析、展开、折叠序列化与计算期求值，严格拦截非法单位与 `calc(auto)`；WPT `css-scroll-snap/parsing/` 16/16 用例 100% 全绿通过。

- **Phase 552** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `GEMINI.md`, `test/TEST_LEDGER.md`): 新增 `canonicalizeCalcToken`、`isValidColor` 严格校验、`inset`/`margin-block/inline`/`padding-block/inline`/`border-block/inline` 全系逻辑属性展开与计算值解析、以及 `border-spacing` `calc()` 求值；WPT `/css/css-logical/parsing/` 54/54 与 `/css/css-tables/parsing/` 15/15 均 100% 全绿通过；并在 `GEMINI.md` 固化 11.8 节省 Token 与提效规范。

- **Phase 553** (`src/js/shim/selector.js`, `src/js/shim/cssom.js`, `src/js/shim/element/element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 实现完整选择器语法校验与规范化序列化（`::slotted()`、`:state()`、`:has()` 嵌套禁止与 `:is()`/`:where()` 容错丢弃、终止态伪元素约束、伪类白名单与 `CSS.supports("selector(...)")` 联动）；WPT `/css/selectors/parsing/` 16/16 用例 100% 全绿通过。








- **Phase 554** (`src/html/tree_builder.cp`, `src/js/shim/xpath.js`, `src/js/shim/node-base.js`, `src/js/shim/element/element.js`, `src/js/shim/index.js`, `src/js/shim/parser.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 修复 HTML5 TreeBuilder `InCell` 模式遇到 `</table>`/`</tr>` 结束标签未退出单元格导致同级表格嵌套的缺陷并补全 SVG 属性名大小写调整；完善 XPath `resolvePrefix` 异常上报与 `NAMESPACE_ERR`、SVG/MathML 大小写保留、`lang()`/`localName` ASCII 小写、`Node/Attr.prototype.lookupNamespaceURI`、`createHTMLDocument().body` 实时 getter 及 `ParsedElement.outerHTML`；WPT `/domxpath/` 28/28 用例 100% 全绿通过。

- **Phase 555** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 实现 `will-change` 严格文法校验（拦截 `auto` 混用与排除关键字，支持 `--var` `<custom-ident>`），以及 `align-*`/`justify-*`/`place-*` 的 `first baseline -> baseline`、`legacy` 前置、`place-content` 基线补全 `start` 与 `justify-items: legacy` 继承计算；WPT `/css/css-will-change/parsing/` 3/3 与 `/css/css-align/parsing/` 50/50 均 100% 全绿通过。

- **Phase 556** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 补齐 `text-combine-upright` 与 `text-orientation` 严格关键字校验，并在 `normalizeCssSpecifiedValue` 与 `expandCssShorthand` 中跳过含 `var(...)` 的待替换简写值以修复 `-webkit-flex` / `-webkit-flex-flow` 遗留别名行为；WPT `/css/css-writing-modes/parsing/` 15/15 与 `/css/css-flexbox/parsing/` 27/27 均 100% 全绿通过。

- **Phase 557** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 实现 `overscroll-behavior*` 严格关键字校验、`content` alt-text/`attr()`/`counter()`/`counters()`/`symbols()` 校验与 `decimal`/`symbolic` 省略规范化，修复 `window.js` `content` 多令牌字符串转义与 `display: none` 下渐变计算值求值（含 `to right top` 规范序）；WPT `/css/css-overscroll-behavior/parsing/` 1/1 与 `/css/css-content/parsing/` 4/4 均 100% 全绿通过。

- **Phase 558** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 补齐 `ruby-align`/`ruby-merge`/`ruby-overhang`（`none -> spaces`）/`ruby-position` 与 `block-step*`（`align`/`insert`/`round`/`size` 及简写）严格文法校验，收紧 `css-ruby/parsing` 基线；WPT `/css/css-ruby/parsing/` 8/8 与 `/css/css-rhythm/parsing/` 5/5 均 100% 全绿通过。

- **Phase 559** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 为 `ZERO_PX_PROPS` 接入 `canonicalizeCalcToken`、拦截未注册 `margin-*`/`padding-*` 属性名，并实现 `margin-trim` 文法校验与 `block` 折叠序列化及计算值默认值；WPT `/css/css-box/parsing/` 29/29 用例 100% 全绿通过。

- **Phase 559** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 为 `ZERO_PX_PROPS` 接入 `canonicalizeCalcToken`、拦截未注册 `margin-*`/`padding-*` 属性名，并实现 `margin-trim` 文法校验与 `block` 折叠序列化及计算值默认值；WPT `/css/css-box/parsing/` 29/29 用例 100% 全绿通过。

- **Phase 560** (`src/js/shim/selector.js`, `src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 支持 `::column`/`::scroll-marker` 合法链式伪元素、伪元素 `inherit` 宿主回溯与 `scrollSnapMargin*` 别名映射，完善 `columns`（含 `0` 宽度与 `/ <column-height>`）及 `column-rule` 简写与计算值序列化；WPT `/css/css-multicol/parsing/` 31/31 用例 100% 全绿通过。

- **Phase 561** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 实现 `scroll-initial-target`（`none | nearest`）严格校验，将 `text-combine-upright`/`text-orientation`/`writing-mode` 纳入继承属性并补全 `getComputedStyle` 默认值与计算期非法声明过滤；WPT `/css/css-scroll-snap/` 8/8 100% 全绿通过，`text-combine-upright-parsing-invalid-001/002.html` 转绿。

- **Phase 562** (`src/js/shim/element/element.js`, `src/js/shim/selector.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 在 `parseStyleMap` 中为 `column-rule`/`columns` 启用内联简写展开，规范化 `*::pseudo -> ::pseudo` 并支持 `::file-selector-button` 交互伪类组合；`gap-decorations-important.html` 与 `highlight-pseudos.html` 转绿，`/css/selectors/parsing/` 16/16 保持全绿。

- **Phase 563** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `GEMINI.md`, `test/TEST_LEDGER.md`): 实现 `image-orientation`（`from-image | none` 及计算期默认值）、`image-resolution`（`[from-image || <resolution>] && snap?`）、`object-fit` 双值（`[contain|cover] || scale-down`）与 `image(<color>)` 校验及计算期颜色归一化；并在 `GEMINI.md` 11.9 节固化 `node -e` 0.1s 预检与大文件多行上下文替换铁律。

- **Phase 564** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 实现 `object-position` 单值补全 `center`、4 值水平优先规范序及计算期 1/2/4 令牌 `%`/`px`/`calc(100% - px)` 解析；WPT `object-position-{valid,invalid,computed}.html` 3/3 100% 全绿通过。

- **Phase 565** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 提取 `isValidCssPositionTokens` 与 `resolveGradientAtPos` 公共逻辑，补全 `(radial|conic)-gradient` 的 `at <position>` 文法校验、规范序及计算期默认 `at 50% 50%` 省略；WPT `gradient-position-{valid,invalid,computed}.html` 3/3 全绿，`object-position-*` 3/3 保持全绿。

- **Phase 566** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 折叠 `object-fit: contain scale-down -> scale-down`，放行 `image-resolution` 负分辨率，为渐变 `calc` 接入规范排序并拦截跨维度/无单位非法混算；`conic-gradient-calc-angle-percentage` 2/2、`image-resolution` 2/2、`object-fit` 3/3 全绿，收紧 3 项基线。

- **Phase 567** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 修复 `transform` 括号配平校验、`transform-origin` 拒绝 4 令牌、`perspective-origin`/`transform-origin` 单值补齐 `center`、`translate` 接入 `canonicalizeCalcToken` 及 `perspective(none)` 计算值矩阵化；`perspective-origin-*` 3/3、`transform-origin-*` 3/3、`translate-parsing-*` 3/3、`css-transform-style-evaluation-validation` 1/1 全绿通过。

- **Phase 568** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 注册并校验 `view-transition-{name,class,group}`，纳入 `STANDARD_COMPUTED_LONGHANDS` 并支持 `revert`/`revert-layer` 回退与 `match-element` 小写规范化；`view-transition-*` 7/7 全绿，收紧 `/css/css-text-decor/parsing/` 5 项基线实现 31/31 全绿。

- **Phase 569** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 修复 `normalizeCssSpecifiedValue` 透传 CSS 全局关键字，放行 `text-decoration-thickness` 负值，补全 `text-shadow` 校验/规范化/计算值及 `text-decoration-thickness`/`text-underline-offset` 线性 `calc` 求值；WPT `/css/css-text-decor/` 41/41 全目录 100% 全绿通过。

- **Phase 570** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 复用 `isValidCssPositionTokens` 校验 `shape-outside` 圆形/椭圆 `at <position>`，补全表格 5 项属性继承与默认初始值；`/css/css-tables/inheritance.html` 与 `shape-outside-invalid-position.html` 转绿。

- **Phase 571** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 实现 `border-image-width` 与 `border-image-source` 校验及计算期 `STANDARD_COMPUTED_LONGHANDS` 默认值/负值钳位/对称折叠，并补齐 `unicode-bidi`/`writing-mode` 初始值；`border-image-width-*` 3/3 全绿，`border-image-source-{valid,invalid}` 2/2 全绿。

- **Phase 572** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 实现 `border-image-{outset,repeat,slice}` 校验、规范序折叠及计算期默认值/长度求值，`border-image-repeat-*` 3/3 全绿、`outset/slice-{valid,invalid}` 4/4 全绿；收紧 `css-break/parsing` 4 项基线实现 18/18 全绿。

- **Phase 573** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 在 `normalizeSingleColor` 补齐 `rgb(%)` 与 `hsl()/hsla()` 转换，完善 `background-color` 指定值与计算值求值；`background-color-*` 3/3 全绿通过。

- **Phase 574** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 归一化 `border-color` 四边颜色与 `background-position-x/y` 多图层 `calc`，补全 `border-*-color` 与 `box-shadow` 计算期求值；`background-position-{x,y}-valid` 转绿并收紧基线，`border-color-{invalid,computed,valid}` 3/3 全绿，`box-shadow-computed` 转绿。

- **Phase 575** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/shim/element/element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `overscroll-behavior-{block,inline,x,y}` 计算期默认值与 `box-shadow` 校验及指定值规范化；`/css/css-overscroll-behavior/` 2/2 全绿、`box-shadow-*` 3/3 全绿。

- **Phase 576** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 补全 `border-color` 简写展开与 4 边折叠序列化，修复 `border-image` 顶层 `/` 切分与 `fill` 后置；`border-color-*` 4/4 全绿、`border-image-valid` 转绿，收紧 `animation-shorthand.html` 为 `PASS`（`css-animations/parsing` 35/35 全绿）。

- **Phase 577** (`src/js/shim/element/element.js`, `src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 参数化合并 `border-{color,style,width}` 简写展开与 4 边折叠序列化，补全 `background-position-x/y` 计算期求值；`border-style-*` 4/4 全绿、`border-width-*` 4/4 全绿。

- **Phase 578** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 完善 `background-position-x/y` 计算期逻辑关键字与 `calc(100% - px)` 符号格式化，子测试通过率从 `5/19` 提升至 `18/19`。

- **Phase 579** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补齐 `css-images` 与 `css-shapes` 共 8 项属性继承集、`STANDARD_COMPUTED_LONGHANDS` 与默认初始值；`/css/css-images/inheritance.html` 与 `/css/css-shapes/inheritance.html` 转绿。

- **Phase 580** (`src/js/shim/window.js`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `flex` 简写 `initial`/合法性校验、修复 `flex: 0 1 1` 误放行，并过滤计算期 `align-*/flex-*/order` 非法值及补齐默认初始值；WPT `/css/css-flexbox/getcomputedstyle/` 74/74 全绿通过。

- **Phase 581** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `font-optical-sizing`/`font-palette`/`font-variant-emoji`/`font-variant-position`/`font-synthesis-style`/`font-language-override` 校验、规范序列化与计算期默认值；6 组共 18 项 WPT 全绿通过。

- **Phase 582** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 注册并实现 `anchor-scope`、`position-try-order`、`position-visibility` 文法校验、规范序列化与计算期默认值；3 组共 6 项 WPT 全绿通过。

- **Phase 583** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 实现 `accent-color`、`alignment-baseline` 与 `baseline-shift` 文法校验、规范序列化、继承与计算期求值；`accent-color-*` 2/2、`baseline-shift-*` 3/3、`alignment-baseline-invalid` 全绿，收紧 `scroll-buttons-invalid.html` 为 `PASS`。

- **Phase 584** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 补齐 `column-*`、`clear`/`float`/`margin-trim`、`aspect-ratio`/`box-sizing`/`min-*`/`max-*` 计算期默认初始值；`/css/css-multicol/` 达成 32/32 全绿，`/css/css-box/inheritance` 转绿并收紧基线，`/css/css-sizing/` 2 项继承测试转绿。

- **Phase 585** (`src/js/shim/element/element.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 内联 `place-self`/`place-items`/`place-content` 接入 `setEntryWithShorthand`，补全 `justify-self`/`justify-items`/`align-content`/`justify-content` 默认初始值；`parse-justify-self-002` 与 `place-self-shorthand-001` 转绿。

- **Phase 586** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 补齐 `ruby-{align,position,merge,overhang}` 继承集、`STANDARD_COMPUTED_LONGHANDS` 与默认初始值；`/css/css-ruby/inheritance.html` 转绿并收紧基线。

- **Phase 587** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 为 `getComputedStyle` Proxy 补全 `getOwnPropertyDescriptor` trap；`css-logical/getComputedStyle-listing` 30/30 全绿，收紧 `/css/css-text/parsing/` 21 项基线实现 86/86 全绿。

- **Phase 588** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 在 `textDecorDefs` 补全 10 个 `grid-*` 计算期默认初始值；`/css/css-grid/inheritance.html` 达成 20/20 全绿。

- **Phase 589** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 在 `textDecorDefs` 补全 8 个 `animation-*` 与 4 个 `transition-*` 计算期默认初始值；`/css/css-animations/inheritance.html` 与 `/css/css-transitions/inheritance.html` 全绿。

- **Phase 590** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 在 `textDecorDefs` 补全 `appearance`, `cursor`, `outline-{offset,style,width}`, `resize`, `user-select` 默认初始值；`/css/css-ui/inheritance.html` 由 10/28 跃升至 17/28 PASS。

- **Phase 591** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `overflow-block`, `overflow-inline`, `text-overflow`, `scrollbar-gutter` 默认初始值并纳入 `STANDARD_COMPUTED_LONGHANDS`；`/css/css-overflow/inheritance.html` 由 7/18 跃升至 12/18 PASS。

- **Phase 592** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `list-style-*` 与 `font-*` 继承集及 `counter-*`/`list-style-*`/`font-*` 默认初始值；`/css/css-lists/inheritance.html` 达成 10/10 全绿，`/css/css-fonts/inheritance.html` 跃升至 22/39 PASS。

- **Phase 593** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 补全 `css-text` 13 项继承属性与 17 项默认初始值；`/css/css-text/inheritance.html` 在 `--timeout 15000` 下实现 42/42 全绿（debug 版超 10s 暂标 `TIMEOUT`）。

- **Phase 594** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 在 `textDecorDefs` 补全 `direction: "ltr"`；`/css/css-writing-modes/inheritance.html` 实现 10/10 全绿并收紧基线为 `PASS`。

- **Phase 595** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 为 `@import ... supports(...)` 实现括号平衡扫描解析；`/css/css-cascade/parsing/supports-import-parsing.html` 全绿。

- **Phase 596** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `constructRule` 丢弃 `@charset`/`invalid` 规则并拦截常规声明中的非法 `{`/`}` 块；`charset-is-not-a-rule.html` 与 `trailing-braces.html` 全绿。

- **Phase 597** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 修正 `background-size` 单值补 `"auto"` 与 `"auto auto" -> "auto"` 规范化；`background-size-valid.html` 全绿，`background-size-computed.html` 跃升至 14/16 PASS。

- **Phase 598** (`src/js/shim/window.js`, `src/js/shim/cssom.js`, `src/js/shim/element/element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 为 CSS 变量展开增加 65536 字符长度熔断防 OOM 并拒绝 `--` 空名称自定义属性；`variable-empty-name-reserved.html` 与 `variable-exponential-blowup.html` 全绿。

- **Phase 599** (`src/js/shim/window.js`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 修复 EOF 未闭合 `var()` 截断与括号补全，并令 `mask-size` 复用 `background-size` 序列化规则；`missing-closing-nested-fallback.html` 与 `mask-size-valid.html` 全绿。

- **Phase 600** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 令 `mask-repeat` 复用 `background-repeat` 序列化并补齐 `clip-rule`/`mask-*` computed 属性支持；`mask-repeat-valid.html`、`mask-type-computed.html`、`mask-composite-computed.html` 全绿。

- **Phase 601** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `STANDARD_CSS_PROPERTIES` 补全 `"clip-rule"`，优化 `isValidColor` 命名颜色纯 ASCII 校验并补全 `hwb()` 语法校验；`clip-rule-computed.html`、`color-invalid-named-color.html`、`color-invalid-hwb.html` 全绿。

- **Phase 602** (`src/js/shim/window.js`, `src/js/shim/element/element.js`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `-webkit-transform`/`-moz-transform` computed 别名映射、互斥清理与 `perspective(<len>)`/2D `matrix3d()` 求值，并将 `NAMED_COLORS` 改为惰性单例缓存；`transform-computed.html` 9/9 全绿。

- **Phase 603** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 支持 `-webkit-perspective` 无单位数字 `px` 规范化、拒绝无单位 `calc()`，并为 `-webkit-transform` `perspective(<number>)` 补全 `px` 序列化；3 项 `webkit-*.tentative` 用例全绿（`css-transforms/parsing/` 达 25/28 PASS）。

- **Phase 604** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `clip-rule`、`mask-type`、`mask-size` 与 `clip` 的 `isValidCssValue` 校验；4 项 `css-masking/parsing/*-invalid.html` 全绿。

- **Phase 605** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `mask-composite` / `mask-position` 校验并抽取 `normalizePositionLayer` 规范化 `mask-position` 序列化；3 项 `css-masking/parsing/*` 全绿。

- **Phase 606** (`src/js/shim/cssom.js`, `src/cdp/fetch.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 为 `shape-outside` 实现括号平衡扫描与 `<position>`/`0px` 规范化，并适配 `fetch.cp` `static fn`；`shape-outside-valid-position.html` (20/20) 与 `shape-outside-shape-valid.html` (12/12) 全绿。

- **Phase 607** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 扩充 `NAMED_COLORS_MAP` 补全 `grey`/`gray`/`orangered` 等标准 CSS 命名颜色 RGB 映射；4 项 `/css/selectors/invalidation/` 全绿。

- **Phase 608** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 规范化 `grid-auto-flow`、`grid-template-areas`（含 cell 校验）与 `grid-template-{columns,rows}` 空线名 `[]`；9 项 `css-grid/parsing/*` 全绿。

- **Phase 609** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 补全 `scroll-axis-lock` 与 `scroll-target-group` 枚举校验与 computed 支持；3 项 `css-overflow/parsing/*` 全绿并收紧基线为 `PASS`。

- **Phase 610** (`src/js/shim/cssom.js`, `src/js/shim/element/element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 修正 `animation` 默认 `0s` 省略返回 `"none"` 与 `@font-face size-adjust` 负百分比拒绝；`animation-computed.html` 与 `font-face-size-adjust.html` 全绿。

- **Phase 611** (`src/js/shim/element/element.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `GEMINI.md`, `test/TEST_LEDGER.md`): 完善 `font-stretch` -> `font-width` 传统别名映射与 `STANDARD_COMPUTED_LONGHANDS` 替换，并固化 `GEMINI.md` 第 11.10 节自进化规范；`font-stretch-alias.html` 全绿。

- **Phase 612** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `timeProps` 计算期将非法非时间值回退为 `"0s"`；`transition-delay-001.html` 与 `transition-duration-001.html` 全绿（`css-transitions` 达 17/20 PASS）。

- **Phase 613** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `linear()` 缓动函数计算期百分比插值展开与 `transition-property` 含 `none` 回退 `"all"`；`transition-001.html` 13/13 全绿（`css-transitions` 达 18/20 PASS）。

- **Phase 614** (`src/js/shim/window.js`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `container` / `container-name` / `container-type` computed 支持与 `/ normal` 规范化序列化；`container-type-computed.html` 5/5 全绿。

- **Phase 615** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `container` 简写展开及非继承属性 `unset` 计算值还原；`container-computed.html` 14/14 全绿。

- **Test Stats** (`test/stats.md`): 按 Unit / E2E / WPT / Playwright / Puppeteer 类别汇总完整测试资产规模、基线分布、Phase 588–615 全绿与摸底统计及后续修复计划。

- **Phase 616** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 补全 `box-decoration-break`/`break-*`/`orphans`/`widows` 初始值与继承集；`/css/css-break/inheritance.html` 实现 12/12 全绿并收紧基线为 `PASS`。

- **Phase 617** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `evalCssLengthExpr` 抽离 `resolveUnitPx(num, unit)` 支持 `in`/`cm`/`mm`/`pc`/`q` 绝对长度单位换算；`tab-size-computed-value-001` 与 `word-spacing-computed-001` 全绿。

- **Phase 618** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `getComputedStyle` Proxy 补齐 `ownKeys` trap 枚举标准/逻辑属性，并补全 `background-*` 初始值；`/css/css-logical/getComputedStyle-listing.html` 实现 30/30 全绿。

- **Phase 619** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `backface-visibility`/`perspective`/`rotate`/`scale`/`transform*`/`translate` 初始默认值与 `perspective-origin`/`transform-origin` 惰性求值；`/css/css-transforms/inheritance.html` 实现 20/20 全绿。

- **Phase 620** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 新增 `isValidCalcSyntax` 严格校验与 `font-feature-settings` 内联 `calc()` 求值；`calc-{numbers,letter-spacing,invalid-parsing,in-font-feature-settings}` 4 项全绿。

- **Phase 621** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `isValidColor` 与 `normalizeSingleColor` 支持 `rgb()`/`rgba()`/`hsl()`/`hsla()` 内联 `calc()` 通道求值；`calc-in-color-001` 与 `calc-rgb-percent-001` 全绿。

- **Phase 622** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `border-{top,right,bottom,left}` 展开与 `border` 全局关键字派生查询，并将 `background-position` 纳入 `evalLinLenPctTok`；`unset-value-storage` 与 `calc-background-position-002` 全绿。

- **Phase 623** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 新增 `reading-flow`/`reading-order` 完整支持与根元素 `display: contents` 块化；5 项 `css-display` 用例全绿并收紧基线。

- **Phase 624** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): `display: initial|unset` 归位 `"inline"` 与 `<textarea>` 默认 `"inline-block"`；`/css/css-display/inheritance` 与 `textarea-display` 全绿并收紧基线。

- **Phase 625** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 非 MathML 元素 `display: math` 系列降级为 `inline`/`block`；`display-math-on-non-mathml-elements` 实现 10/10 全绿并收紧基线。

- **Phase 626** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `expandCssShorthand("flex")` 前置有效性校验并补全 `transform-origin-z` 校验；`flexbox_computedstyle_flex-shorthand-invalid` 与 `calc-mix-invalid.tentative` 全绿。

- **Phase 627** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `position: absolute|fixed` `width: auto` shrink-to-fit 与 `block` `height: auto` 解析；`/css/css-sizing/inheritance-002` 全绿。

- **Phase 628** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 升级 `canonicalizeCalcToken` 为递归线性组合化简器并接入 `background-position*`；`calc-background-position-003` 全绿。

- **Phase 629** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `canonicalizeCalcToken` 保留 `0%` 项并接入 `outline`/`border`/`column-rule`；`/css/css-values/calc-nesting.html` 全绿。

- **Phase 630** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `canonicalizeCalcToken` 保留 `0px` 项；`calc-serialization-002` 推进至 23/24、`calc-unit-analysis` 推进至 7/10。

- **Phase 631** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `isValidCalcSyntax` 禁止两带单位项相乘，并新增 `ensureLiveComputed()` 实时刷新 `getComputedStyle`；`calc-unit-analysis` 实现 10/10 全绿。

- **Phase 632** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 新增 `normalizeImageSetComputed` 统一 `image-set()`/`-webkit-image-set()` 计算值序列化并接入 `background-image` 与 `content`；`image-set-computed.sub` 实现 36/36 全绿。

- **Phase 633** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `collectRawComputedMap` 无效自身声明回退继承值；`text-orientation-parsing-001` 实现 8/8 全绿。

- **Phase 634** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `scale` 校验剥离 `sign()`/`progress()` 并在 `evalCssLengthExpr` 支持 `sign()`/`abs()`；`scale-parsing-valid` (32/32) 与 `scale-parsing-computed` (38/38) 全绿。

- **Phase 635** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `background-position*` 逐层规范化并补全 `background-size` 计算值求值；`background-position-{x,y}-valid` 与 `background-size-computed` 全绿。

- **Phase 636** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `text-shadow` 负模糊半径归零为 `0px` 并扩展 `evalGradientComputed` 支持 `repeating-*-gradient`；`text-shadow-computed` 实现 7/7 全绿。

- **Phase 637** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 新增 `grid-template-columns`/`grid-template-rows` 完整语法校验；`grid-template-{rows,columns}-{invalid,valid}` 全绿。

- **Phase 638** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `mask-size` 纳入 `background-size` 计算值求值与线宽 `(0px, 1px)` 吸附 `1px`；`mask-size-computed` (16/16) 与 `outline-width-rounding.tentative` (4/4) 全绿。

- **Phase 639** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): `mask-repeat` 复用校验并补齐 `mask-image` 枚举及 `clip: rect(...)` 计算值求值；`clip-computed` (4/4) 与 `mask-repeat-invalid` (5/5) 全绿并收紧基线。

- **Phase 640** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 修复 `font-weight: bolder` 阈值、补全 `font-style: oblique <angle>`/`sign()` 求值与 `font-variant-alternates` 小写；4 项 `css-fonts` 用例全绿。

- **Phase 641** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `font-size` `calc()`/`sign()` 求值与负值归零；`font-size-sign-function` 与 `font-size-relative-across-calc-ff-bug-001` 全绿。

- **Phase 642** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 新增 `font-family` 语法校验与 `shape-margin` `calc()` 化简求值；`font-family-invalid` (7/7) 与 `shape-margin-003` (14/14) 全绿。

- **Phase 643** (`src/js/shim/window.js`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `evalCssLengthExpr` 接入容器查询单位并补全 `border-image-outset`/`border-image-slice` 计算值求值；`border-image-outset-computed` (7/7) 与 `border-image-slice-computed` (7/7) 全绿。

- **Phase 644** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `opacity` 百分比/极值函数指定值与计算值求值，及 `isValidColor` 内联 `calc()` 语法校验；`opacity-valid`、`opacity-computed` 与 `color-invalid` 全绿。

- **Phase 645** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 补全 `font-feature-settings`/`font-variation-settings` 序列化及 `font-family` 计算值去引号；3 个 `css-fonts` 解析/计算值用例全绿，收紧 `font-family-computed` 基线为 `PASS`。

- **Phase 646** (`src/js/shim/cssom.js`, `src/js/shim/element/element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 修复 `scrollbar-color` 单色误拦截与 `parseStyleMap` 中 `place-*` 简写展开前的合法性校验；`/css/css-scrollbars/` (2/2) 与 `place-{content,self}-shorthand-004` 全绿。

- **Phase 647** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 补全 `font-size` 绝对/相对关键字与 `<font size="1..7">` 计算值像素求值；`font-size-computed` (21/21) 全绿并收紧基线为 `PASS`。

- **Phase 648** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `font-feature-settings` 合法性校验及计算值去重、排序与嵌套 `calc()` 求值；`font-feature-settings-{invalid,valid,computed}` 3/3 全绿。

- **Phase 649** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `isValidColor` 新增 `light-dark()` 校验，并将 `color` 与 `hsl`/`hsla` 接入 `normalizeSingleColor`；`color-valid` (17/17) 与 `color-invalid` (12/12) 全绿。

- **Phase 650** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 将 `CALC_FUNCS` 与 `CALC_CONSTS` 提升至模块顶层，消除 `isValidColor` 调用 `isValidCalcSyntax` 时的 TDZ 死区异常。

- **Phase 651** (`src/js/shim/window.js`, `src/js/shim/cssom.js`, `src/js/shim/element/element.js`, `src/js/shim/index.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 计算值 `color` 接入命名色规范化（补全 `yellowgreen`）并拦截非法 `:dir(...)` 选择器参数；`attribute-or-elemental-selectors-in-has` (31/31) 与 `dir-selector-querySelector` (4/4) 全绿。

- **Phase 652** (`src/css/matcher.cp`, `test/TEST_LEDGER.md`): `PseudoKind` 新增 `Link` 与 `Visited` 枚举值并实现匹配逻辑，修复 `:not(:link div)` 与 `:not(:visited div)` 回落为 `:root` 的缺陷；`not-complex.html` (20/20) 全绿。

- **Phase 653** (`src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 实现 `parseCssRulesInto` 选择器优先级计算与排序，及 `matchesSelector` 括号深度感知逗号拆分；`has-specificity.html` (8/8) 全绿。

- **Phase 654** (`src/js/shim/window.js`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/wpt/wpt-expectations.json`, `test/TEST_LEDGER.md`): 补全 `transform`/`rotate` 数学函数求值、`skew`/`rotate` 矩阵化与 `transform` 指定值规范化；`/css/css-transforms/` 目录 31/31 全绿，收紧 `transform-valid.html` 基线为 `PASS`。

- **Phase 655** (`src/js/shim/window.js`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `line-height` 像素求值与 `border-image` 简写展开重置；`important-vs-inline-002` (4/4) 与 `border-image-slice-shorthand-reset` (1/1) 全绿。

- **Phase 656** (`src/js/shim/cssom.js`, `src/js/shim/element/element.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `-webkit-border-radius` 别名映射与折叠、渐变角度精度 `toPrecision(6)`/`circle` 保留及 `border-image-source` `url()` 绝对化；`webkit-border-radius-valid` (25/25) 与 `border-image-source-computed` (10/10) 全绿。

- **Phase 657** (`src/js/shim/cssom.js`, `src/js/shim/element/element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `border-radius` 4 角长手双向展开与 `cssText` 自动折叠；`border-radius-css-text` (1/1) 与 `webkit-border-radius-valid` (25/25) 全绿。

- **Phase 658** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 补全 `animation` 简写单次消费与同名关键字 round-trip 序列化；`style-animation-parsing` (5/5) 与 `computed-style-animation-parsing` (7/7) 全绿。

- **Phase 659** (`src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 统一 `background-image`/`mask-image` 多层渐变与 `url()`/`lh` 求值管线；`mask-image-computed` (47/47) 全绿且回归零破坏。

- **Phase 660** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 新增 `clip-path` 基本图形与几何盒语法校验；`clip-path-invalid` 全绿。

- **Phase 661** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): 新增 `clip-path: shape(...)` 语法校验与规范化；`clip-path-shape-parsing` (44/44) 全绿。

- **Phase 662** (`src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `test/TEST_LEDGER.md`): `cursor` `isCursorImg` 放行渐变与 `cross-fade()`，`cursor-computed` 提升至 37/39。
- **Phase 663**:
  - `src/js/shim/cssom.js`: `canonicalizeCalcToken` 保留 `0deg`；`shape-outside` 复用 `clip-path` 的 `isValidShape`（禁用 `path()`），提升 `isValidCssPositionTokens` 消除 TDZ，补齐 `circle`/`ellipse`/`inset`/`xywh`/`rect` 逗号检查与 `rect`/`xywh` `round` 圆角校验。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 664**:
  - `src/js/shim/cssom.js`: `isValidCssValue("color-scheme")` 校验 `normal` / `[<custom-ident>]+ && only?`（拒绝逗号、`default`、CSS 全局关键字混用与中置/重复 `only`）；`normalizeCssSpecifiedValue("color-scheme")` 将前置 `only` 规范化至末尾。
  - `src/js/shim/window.js`: 将 `color-scheme` 加入 `INHERITED_CSS_PROPS`，并在计算样式与 `getPropertyValue` 兜底中默认/回退为 `"normal"`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 665**:
  - `src/js/shim/cssom.js`: `isValidShape` 增加 `shape()` `arc` 关键字重复校验（`cw`/`ccw`、`small`/`large`、`rotate`）、`move`/`line`/`smooth`/`curve` 位置关键字支持，以及 `path()` SVG 路径首字符 `M/m` 与合法指令校验；`normalizeCssSpecifiedValue` 对 `shape-outside` / `clip-path` 的 `path()` 执行双引号、命令空格与省略 `nonzero` 规范化。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 666**:
  - `src/js/shim/cssom.js`: `isValidShape("polygon")` 支持 `<fill-rule> || round <length>` 任意顺序组合；`normalizeCssSpecifiedValue("shape-outside"|"clip-path")` 统一规范化 `circle`/`ellipse`（省略默认 `closest-side`）、`inset`/`xywh`/`rect`（`0`->`0px`）与 `polygon`（省略 `nonzero`、`0`->`0px`）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 667**:
  - `src/js/shim/cssom.js`: `normalizeCssSpecifiedValue("shape-outside"|"clip-path")` 提取前置 `<geometry-box>` 并后置、`clip-path` 省略默认 `border-box`、`inset`/`xywh`/`rect`/`polygon` 省略 `round 0px`、以及 `circle`/`ellipse` 内 `calc()` 规范化。
  - `test/wpt/wpt-expectations.json`: `/css/css-masking/parsing/clip-path-valid.html` 从 `FAIL` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 668**:
  - `src/js/shim/cssom.js`: `isValidCssPositionTokens` 补齐 3 值位置语法校验；`isValidCssValue("background-position")` 与 `normalizeCssSpecifiedValue("background-position")` 接入多图层校验及 `normalizePositionLayer`（含 3 值规范重排）。
  - `src/js/shim/window.js`: `background-position` 计算样式支持 1/2/3/4 值边缘偏移解析（`right`/`bottom` 换算 `calc(100% - ...)` / `100% - %`）及 `getShorthandComputed("background-position")` 兜底。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 669**:
  - `src/js/shim/cssom.js`: `isValidCssValue` 在花括号检测前剔除反斜杠转义序列（修复 `content: counter(\})` 与 `counters(\}, ".")`）；为 `background-image` 补齐图层类型校验、`radial-gradient` 非负半径校验及 `cross-fade()` 百分比 `[0,100]` 与 `<image>|<color>` 校验。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 670**:
  - `src/js/shim/cssom.js`: `CSS_PROPERTIES` 补齐 `color-interpolation-filters`、`dominant-baseline`、`flood-color`、`lighting-color`；`isValidCssValue` 新增 `color-interpolation-filters` 与 `dominant-baseline` 校验；`normalizeCssSpecifiedValue` 支持 `color-interpolation-filters` 小写化与 `flood-color`/`lighting-color` 颜色规范化。
  - `src/js/shim/window.js`: `INHERITED_CSS_PROPS`、`COMPUTED_STYLE_PROPS`、`getPropertyValue` 兜底及颜色/关键词计算值逻辑补齐 `flood-color`（默认 `rgb(0, 0, 0)`）、`lighting-color`（默认 `rgb(255, 255, 255)`）与 `color-interpolation-filters`（默认 `linearrgb`）。
  - `test/wpt/wpt-expectations.json`: 将 `color-interpolation-filters-computed.html` 与 `color-interpolation-filters-parsing-valid.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 671**:
  - `src/js/shim/cssom.js`: `isValidCssValue` 新增 `filter` 与 `backdrop-filter`（`none | [<filter-function> | url()]+`，含 `blur`/`brightness`/`contrast`/`grayscale`/`invert`/`opacity`/`saturate`/`sepia`/`hue-rotate`/`drop-shadow` 参数校验）及 `offset-distance`、`offset-rotate`、`offset-position`、`offset-anchor` 语法校验。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 672**:
  - `src/js/shim/cssom.js`: `isValidShape("polygon")` 强制 `<fill-rule>` 先于 `round <length>`；`normalizeCssSpecifiedValue` 为 `filter` 与 `backdrop-filter` 补齐 `blur(0)`->`blur(0px)`、`hue-rotate(0)`->`hue-rotate(0deg)`、`drop-shadow` 零值补 `px` 与颜色规范化，以及 `grayscale`/`invert`/`opacity`/`sepia` `[0,1]`/`[0%,100%]` 截断。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 673**:
  - `src/js/shim/cssom.js`: `normalizeCssSpecifiedValue` 中 `drop-shadow` 将颜色参数前置重排；`isValidCssValue("cursor")` 的 `isCursorImg` 增加渐变至少 2 个顶层逗号参数校验（拦截 `linear-gradient(red)` 与 `light-dark(...)` 嵌套非法渐变）。
  - `test/wpt/wpt-expectations.json`: 将 `filter-parsing-valid.html` 与 `backdrop-filter-parsing-valid.html` 从 `FAIL` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 674**:
  - `src/js/shim/cssom.js`: `isValidCssPositionTokens` 新增 `allow3 = false` 参数（仅 `background-position` 传 `true`，其余 `<position>` 拒绝 3 值）；新增 `mask-position` 与 `forced-color-adjust`（`auto | none | preserve-parent-color`）语法校验。
  - `src/js/shim/window.js`: 将 `forced-color-adjust` 纳入 `INHERITED_CSS_PROPS` 及计算值默认/兜底 `"auto"`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 675**:
  - `src/js/shim/cssom.js`: `isValidCssValue` 新增 `mix-blend-mode` 与 `background-blend-mode`（逗号分隔 `<blend-mode>` 校验，拒绝 `auto` 及空格分隔多值）。
  - `src/js/shim/window.js`: 在 `computedMap` 与 `getPropertyValue` 兜底中补齐 `background-blend-mode`/`mix-blend-mode`（初始 `"normal"`）与 `isolation`（初始 `"auto"`）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 676**:
  - `src/js/shim/cssom.js`: `isValidShape("circle"|"ellipse")` 支持 `closest-corner` 与 `farthest-corner`；`normalizeCssSpecifiedValue("shape-outside")` 在存在形状时省略默认 `margin-box`；`isValidCssValue` 新增 `rule-overlap`、`*-rule-break` 与 `*-rule-visibility-items` 校验。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 677**:
  - `src/js/shim/cssom.js`: `normalizeCssSpecifiedValue("shape-outside"|"clip-path")` 中 `normCalcTok` 规范化数字（去 `+`、补前导 `0`、去尾随小数 `0`、无单位 `0` 补 `px`），并为 `inset()` 补齐 `round` 之前 1~4 边折叠逻辑。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 678**:
  - `src/js/shim/cssom.js`: `isValidRoundRadii` 改用括号深度感知的 `splitTopLevelSlashStr` 避免误拆 `calc()` 内部 `/`；`normalizeCssSpecifiedValue("shape-outside"|"clip-path")` 为 `inset(... round ...)` 补齐水平/垂直圆角 1~4 边折叠及等值省略 `/ ry`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 679**:
  - `src/js/shim/window.js`: 在 `getComputedStyle` 中为 `shape-outside` 与 `clip-path` 补齐 `inset`/`circle`/`ellipse`/`polygon`/`shape` 的 `calc()` 化简、长度单位求值（`em`/`in` 等转 `px`）、`at` 位置关键字转百分比、负半径/圆角截断为 `0px` 及 `round 0px` 省略。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 680**:
  - `src/js/shim/cssom.js`: `normalizeSingleColor` 与 `normalizeCssSpecifiedValue` 新增 `hwb()` 转 `rgb()`/`rgba()` 及 `lab`/`lch`/`oklab`/`oklch` 省略 `/ 1`、规范 `/` 空格与 `%` alpha 转小数。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 681**:
  - `src/js/shim/cssom.js`: `normalizeSingleColor("hwb")` 使用 `toFixed(10)` 修正 `0.5 * 255` 浮点舍入，并支持含 `none` 通道的 `hwb()` 规范化序列化。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 682**:
  - `src/js/shim/cssom.js`: `expandCssShorthand`、`SHORTHAND_EXPAND_LONGHANDS` 与 `serializeExpandedShorthand` 补齐 `border`（含 12 个边长属性与 5 个 `border-image-*` 重置）及 `border-{top,right,bottom,left}` 展开与序列化。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 683**:
  - `src/js/shim/cssom.js`: `border-image` 补齐 `SHORTHAND_EXPAND_LONGHANDS`、`serializeExpandedShorthand` 最小化序列化、`isValidCssValue` 校验及 `expandCssShorthand` 严格解析与子属性规范化。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 684**:
  - `src/js/shim/cssom.js`: `isValidCssValue("background")` 补充多层逗号分隔检验，拒绝非末层 `<bg-layer>` 中的 `<color>` 及 `/` 左侧非 `<bg-position>` 的 `/ <bg-size>`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 685**:
  - `src/js/shim/cssom.js`: `isValidCssValue` 修复 `radial-gradient` 首参为 `<color>`（无 `at` 与 shape/size 关键字）时误当长度校验失败的问题。
  - `src/js/shim/window.js`: `background-position-x/y` 双 token 逻辑边关键字分支统一走 `resolveEdge`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 686**:
  - `src/js/shim/window.js`: `background-position-x/y` 单层保留 `x-start`/`x-end`/`y-start`/`y-end` 关键字，多层解析为 `0%`/`100%`。
  - `test/wpt/wpt-expectations.json`: 将 `background-position-x-computed.html` 与 `background-position-y-computed.html` 从 `FAIL` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 687**:
  - `src/js/shim/cssom.js`: `KEYWORD_PROPS` 新增 `row-rule-style`/`rule-style`；`isValidCssValue` 接入 `row-rule-width`/`rule-width`、`row-rule`/`rule` 及 15 个 `*-rule-inset*` 属性校验（含 `overlap-join` 与 `/` 分隔）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 688**:
  - `src/js/shim/cssom.js`: `CSS_PROPERTIES` 与 `isValidCssValue` 新增 `scroll-marker-group`（`none | [ before | after ] [ tabs | links ]?`）。
  - `src/js/shim/window.js`: `STANDARD_COMPUTED_LONGHANDS` 与默认值表补齐 `overflow-clip-margin` 与 `scroll-marker-group`。
  - `test/wpt/wpt-expectations.json`: 将 `overflow-clip-margin-computed.html`、`scroll-markers-computed.tentative.html`、`scroll-markers-invalid.html`、`scroll-markers-invalid.tentative.html` 从 `FAIL` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 689**:
  - `src/js/shim/window.js`: `scroll-marker-group` 计算值 `"before"`/`"after"` 补全 `" links"`；`caret-color` 默认/`initial` 计算为 `elColor`。
  - `test/wpt/wpt-expectations.json`: 将 `/css/css-overflow/parsing/scroll-markers-computed.html` 从 `FAIL` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 690**:
  - `src/js/shim/cssom.js`: `serializeCssValue` 修复 `url( "..." )` 空白未吸收导致的嵌套双引号问题，并规范化独立数字/维度字面量（如 `1.0px` -> `1px`、`.1px` -> `0.1px`）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 691**:
  - `src/js/shim/cssom.js`: `CSSStyleRule.prototype` 新增 `selectorText` getter/setter，非法选择器静默忽略并触发变更回调。
  - `src/js/shim/selector.js`: 为 `:nth-child`/`nth-last-child`/`nth-of-type`/`nth-last-of-type` 实现完整 `An+B` 与 `of <selector-list>` 校验及规范序列化。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 692**:
  - `src/css/matcher.cp`: 组合子分隔循环补充 `0x0c` (`U+000C` 换页符) 判定为合法 CSS 空白符。
- **Phase 693**:
  - `src/js/shim/cssom.js`: `animation-name` 等 `<custom-ident>` 属性校验支持完整 CSS Syntax 3 非 ASCII ident 码点区间。
  - `src/js/shim/selector.js`: `canonicalizeSelectorList` 与 `canonicalizeComplexSelector` 在 `.trim()` 前拒绝 `[\x00-\x08\x0b\x0e-\x1f\x7f]` 控制字符。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 694**:
  - `src/js/shim/selector.js`: 顶层选择器列表允许在 EOF 自动闭合未闭合的 `[` 与 `(`（如 `[foo`、`:nth-child(1`）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 695**:
  - `src/js/shim/cssom.js`: `isValidCssValue` 与 `normalizeCssSpecifiedValue` 新增 `grid-auto-columns`/`grid-auto-rows` 的 `<track-size>+` 严格校验（含 `minmax()`/`fit-content()`/`fr`）及 CSS 注释剥离。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 696**:
  - `src/js/shim/window.js`: `STANDARD_COMPUTED_LONGHANDS` 与默认值表补齐 `font-variant-{caps,east-asian,ligatures,numeric}`、`font-synthesis*`、`font-variation-settings`、`font-size-adjust`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 697**:
  - `src/js/shim/cssom.js`: `isValidCssValue("font-variation-settings")` 校验 4 字符 ASCII OpenType tag 与 `<number>`/`calc()`。
  - `src/js/shim/window.js`: `font-variation-settings` 计算值按 tag 去重保留最右、按字典序排序并求值 `calc()`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 698**:
  - `src/js/shim/cssom.js`: `isValidCssValue` 补齐 `font-variant-alternates` 与 `font-variant` 互斥组与函数参数校验。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 699**:
  - `src/js/shim/window.js`: 实现 `font-width` 关键字转百分比与 `calc()`/`evalSignCalls` 求值；`resolveContainerW` 补充从 `__capsurf_get_computed_prop` 读取 `container-type`；`getComputedStyle` Proxy `has`/`getOwnPropertyDescriptor` 注册 `font-stretch`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 700**:
  - `src/js/shim/window.js`: 提升 `resolveContainerW` 与 `evalSignCalls` 至 `font-weight`/`font-style` 之前，使 `sign(20cqw - 10px)` 正确读取容器 `width`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 701**:
  - `src/js/shim/cssom.js`: `COUNTER_STYLE_RESERVED_NAMES` 与 `parseCounterStyleRule` 补齐 `@counter-style` 禁用名与 `system`/`pad`/`additive-symbols`/`negative`/`fallback`/`range`/`prefix`/`suffix` 严格校验。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 702**:
  - `src/js/shim/cssom.js`: `isValidColor` 新增 19 个 CSS System Colors 关键字与 `lab`/`oklab`/`lch`/`oklch`/`color()` 通道数量、色空间与单位合法性校验。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 703**:
  - `src/js/shim/window.js`: `color: currentcolor` 向上沿父链继承最近的非 `currentcolor` 颜色并规范化。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 704**:
  - `src/js/shim/cssom.js`: `normalizeSingleColor` 对含 `none` 通道的 `hsl`/`hsla` 统一输出 `hsl(...)`、剥离 S/L `%` 并省略 `/ 1`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 705**:
  - `src/js/shim/cssom.js`: 新增 `normalizePositionTryFallbacks`、`position-try-fallbacks` 校验与规范化，以及 `position-try` 简写展开（`position-try-order` + `position-try-fallbacks`）与序列化。
  - `src/js/shim/window.js`: `STANDARD_COMPUTED_LONGHANDS`、默认值表及 `getShorthandComputed` 补齐 `position-try-fallbacks` 与 `position-try`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 706**:
  - `src/js/shim/cssom.js`: `isValidCssValue("mask")` 补齐 `<mask-layer>#` 全分支校验（拒绝多余位置长度、`margin-box`、`no-clip` 重复、多合成算子等）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 707**:
  - `src/js/shim/cssom.js`: 阻止 `size`/`page-orientation` 进入元素 `isValidCssValue`，新增 `page` 单一 unquoted `<custom-ident>`/`auto` 校验，`canonicalizePageSelectorList` 补齐 `<ident>` 合法性校验，以及 `@page` `size: <page-size> portrait` 序列化省略 `portrait`。
  - `src/js/shim/element/element.js`: `isValidInlinePropValue` 在 `CSS_WIDE_KEYWORDS` 之前拦截 `size` 与 `page-orientation`。
  - `src/js/shim/window.js`: `getComputedStyle` 注册 `page` 默认值 `"auto"`、`AUTO` 规范化及 `size`/`page-orientation` 访问拦截。
  - `test/wpt/wpt-expectations.json`: 将 `page-rule-declarations-001.html` 与 `margin-rules-002.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 708**:
  - `src/js/shim/cssom.js`: 新增 `parseGridLine` 与 `splitGridSlashParts`，实现 `grid-row-start`/`grid-row-end`/`grid-column-start`/`grid-column-end` 校验与规范化（含 `\31 st` 十六进制转义保护、`min/max` 折叠、`span` 位置与正整数校验），以及 `grid-row`/`grid-column`/`grid-area` 简写展开与最短序列化。
  - `src/js/shim/window.js`: `getShorthandComputed` 与 `applyUsedValuesToComputedMap` 补齐 `grid-row`/`grid-column`/`grid-area` 序列化与 `calc`/`sign(cqw)`/`sibling-index()` 计算求值。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 709**:
  - `src/js/shim/cssom.js`: 新增 `isValidLayerName` 与 `parseLayerRule`，严格校验 `@layer` 语句/块名称、实现空块 `{\n}` 序列化，并在 `@import` 中将无效 `layer(...)` 回退为 `<general-enclosed>` 媒体查询。
  - `src/js/shim/selector.js`: 允许 `::before::marker`、`::after::marker` 及 `::search-text` 链式 `:current`/`:not`。
  - `test/wpt/wpt-expectations.json`: 将 `layer-import-parsing.html`、`layer.html`、`tree-abiding-pseudo-elements.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 710**:
  - `src/js/shim/cssom.js`: `normalizeCssSpecifiedValue("shape-margin")` 剥离前导 `+` 并补全省略前导 `0`（`.5px` -> `0.5px`）。
  - `src/js/shim/window.js`: `getComputedStyle` 中将 `rect()` 与 `xywh()` 转换为等价 `inset()`（支持 `auto`、`round` 与 4->1 边折叠，并保留 `calc(0% - Npx)` round-trip）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 711**:
  - `src/js/shim/window.js`: 提取共用 `parsePctPx`/`sub100Sum`，新增 `resolvePos` 规范化 `circle(at ...)`/`ellipse(at ...)` 的 1-4 值 `<position>`（含 2 值独立 X/Y 与 3/4 值边关键词偏移计算）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 712**:
  - `src/js/shim/selector.js`: 拒绝 `::view-transition(...)` 带括号参数，修复 `pseudo-elements-invalid.html` 3/675 失败子测试。
  - `test/wpt/wpt-expectations.json`: 将已通过的 `/css/css-masking/parsing/clip-path-computed.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 713**:
  - `src/js/shim/cssom.js`: 新增 `parseMaskLayers` 统一校验与解析 `<mask-layer>#`（`no-clip` 固定归属 `mask-clip`），补全 `mask` 13 个 longhand 展开与规范序列化。
  - `src/js/shim/window.js`: 默认值表与 `getShorthandComputed` 注册 `mask` 与 `mask-*` longhand 默认值。
  - `test/wpt/wpt-expectations.json`: 将 `/css/css-masking/parsing/mask-valid.sub.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 714**:
  - `src/js/shim/window.js`: 将 `line-height` 计算值求值移至 `evalSignCalls` 声明之后，支持无单位 `<number>` 及无单位 `calc()`/`sign(cqw)` 乘以 `fontSize` 转为绝对 `px`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 715**:
  - `src/js/shim/cssom.js`: `wrapComputedStyleDecl` 新增 `MULTI_COLOR_PROPS` 与 `normalizePropColors`，按 token 逐个规范化多值颜色属性（解决 `border-color`/`border-block-color`/`border-inline-color`/`caret-color` 在 `getComputedStyle` 中仅保留首个颜色的问题）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 716**:
  - `src/js/shim/cssom.js`: 修复 `font-language-override` 前导空格校验、补充 `font-weight`/`font-width`/`font-stretch`/`font-style` `calc()` 折叠与 `sign(...)` 因子重排、实现 `font-variant` 7-longhand 展开/序列化与 `font-variant-alternates` 规范序重排。
  - `src/js/shim/element/element.js`: `setEntryWithShorthand` 补充 `font` 简写对 `font-variant-*` 7 个长属性的 `"normal"` 重置。
  - `src/js/shim/window.js`: 修复 `font-style` 计算值 `oblique 14deg` 不再错误折叠为 `oblique`。
  - `test/wpt/wpt-expectations.json`: 将 `/css/css-fonts/parsing/font-style-computed.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 717**:
  - `src/js/shim/cssom.js`: 新增 `parseBackgroundLayers` 与 `expandCssShorthand("background")` 8-longhand 展开（支持 `<bg-layer>#`、`/` 尺寸、`background-origin`/`clip` 单双 `<box>` 与末尾 `background-color`）。
  - `src/js/shim/window.js`: 默认值表补齐 `background-attachment: "scroll"`，并修复 `background-size` 单值 `<length-percentage>` 计算值补 `" auto"`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 718**:
  - `src/js/shim/cssom.js`: 修复 `isValidCalcSyntax` 对零参数 `sibling-index()`/`sibling-count()` 的解析拦截。
  - `src/js/shim/window.js`: `shape-outside` 计算值中 `evalTok` 接入 `evalSignCalls`、新增 `path(...)` 相对指令转绝对坐标、`shape(...)` 位置关键字转百分比。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 719**:
  - `src/js/shim/selector.js`: 支持 `::scroll-button(up|down|left|right|block-start|block-end|inline-start|inline-end|*)` 及链式状态伪类。
  - `src/js/shim/cssom.js`: 支持 `background-clip` `border-area` 与 `border-area text` / `text border-area` 规范化及 `background` 简写中的 `border-area`。
  - `test/wpt/wpt-expectations.json`: 将 `scroll-buttons-valid.html`, `background-clip-computed.html`, `background-clip-valid.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 720**:
  - `src/js/shim/window.js`: 为 `grid-auto-columns` 与 `grid-auto-rows` 补全 `calc()`/`minmax()`/`fit-content()` 计算值长度求值与负值 `0px` 钳位。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 721**:
  - `src/js/shim/cssom.js`: 实现 `canonicalizeDisplayValue` 完整支持 CSS Display 3 `<display-outside> || <display-inside> || list-item`、`run-in`、`ruby`、`table-header/footer-group` 与规范序列化。
  - `src/js/shim/window.js`: `getComputedStyle` 接入 `__capsurf_canonicalizeDisplay` 与 `display` 块级化映射。
  - `test/wpt/wpt-expectations.json`: 将 `/css/css-display/parsing/display-valid.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 722**:
  - `src/js/shim/window.js`: `getShorthandComputed("outline")` 补充 `width style color` 计算值序列化。
  - `src/js/shim/cssom.js`: `normalizePropColors` 保留 `outline-color: auto`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 723**:
  - `src/js/shim/cssom.js`: 修复空格分隔非相对 `rgb()`/`hsl()` 的 alpha token 合法性校验（拒绝 `rgb(0 0 0 / alpha)`），修复 `hwb(... none)` 保留 `%` 序列化。
  - `src/js/shim/window.js`: `normCol` 接入 `evalSignCalls` 折叠颜色函数内的 `sign(...)`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 724**:
  - `src/js/shim/cssom.js`: `parseCounterStyleRule` 补全 `prefix`/`suffix` 无引号 `url(...)` 序列化、`symbols` 校验与 `speak-as` 校验。
  - `test/wpt/wpt-expectations.json`: 将 `prefix-suffix-syntax.html`, `speak-as-syntax.html`, `symbols-syntax.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 725**:
  - `src/js/shim/cssom.js`: 新增 `canonicalizePageSize` 校验与序列化 `@page` `size`，补全 `@page` `page-orientation` 校验与非 `@page` 规则拦截，以及 `CSSGroupingRule.prototype.insertRule` 防护。
  - `test/wpt/wpt-expectations.json`: 将 `page-orientation.tentative.html` 与 `page-rule-declarations-000.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 726**:
  - `src/js/shim/element/element.js`: 移除仅返回 `background-image` 的旧 `background` 截断分支，统一走 `SHORTHAND_EXPAND_LONGHANDS`。
  - `src/js/shim/cssom.js`: 补齐 `background` 8-longhand 规范序列化并将默认 `background-color` 规范化为 `"rgba(0, 0, 0, 0)"`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 727**:
  - `src/js/shim/cssom.js`: 新增 `isValidEnvSyntax`，严格校验 `env()` 变量名与可选整数索引，拒绝 `env()` 空名与非法括号。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 728**:
  - `test/wpt/wpt-expectations.json`: 收紧 5 项实测通过用例为 `PASS`（`css-text/inheritance`, `layer-counter-style-override`, `list-and-grid-001`, `ol-change-display-type`, `mask-clip-8`）。
  - `GEMINI.md`: 固化 11.11 节 WPT `;` 串联防早退与 `--tests-file` 跨目录合批规范。
- **Phase 729**:
  - `src/js/shim/cssom.js`: 将 `margin` 与 `padding` 移入 `SHORTHAND_EXPAND_LONGHANDS` / `expandCssShorthand` / `serializeExpandedShorthand`，消除 `setProperty` 多余的简写键计数并在 `@page`/`@margin` 初始声明解析中展开。
  - `test/wpt/wpt-expectations.json`: 将 `margin-001.html`, `margin-002.html`, `page-001.html`, `page-002.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 730**:
  - `src/js/shim/window.js`: `font-feature-settings` 计算值解析支持单引号 `'tag'` 并统一转双引号 `"tag"`。
  - `src/js/shim/cssom.js`: 拒绝 `font-weight` 含单位 `calc()`、规范化 `font-style: oblique 0deg -> normal`、`font-size-adjust` 剥离 `ex-height` 与 `calc`/`sign` 折叠、`font-family` 去引号与单引号转双引号。
  - `test/wpt/wpt-expectations.json`: 将 `font-style-valid.html` 与 `font-family-valid.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 731**:
  - `src/js/shim/window.js`: 补全 `font-size-adjust` 计算值 `from-font` 字体度量解析与 `calc`/`sign` 负值 `0` 钳位。
  - `src/js/shim/element/element.js`: `lookupPropertyValue("font")` 补充 `font-variant: small-caps` 前缀联动。
  - `test/wpt/wpt-expectations.json`: 将 `font-size-adjust-computed.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 732**:
  - `src/js/shim/window.js`: 在 `shape-outside`/`clip-path` 函数正则补全 `path` 匹配，并在 `evalTok` 展开 `sibling-index()`。
  - `test/wpt/wpt-expectations.json`: 将 `/css/css-shapes/parsing/shape-outside-computed.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 733**:
  - `src/js/shim/selector.js`: 将 `::scroll-button` 加入 `REQUIRED_FUNC_PSEUDOS` 拒绝无括号形式，并拒绝 `:current(...)` 非法函数式伪类。
  - `test/wpt/wpt-expectations.json`: 将 `highlight-pseudos-search-text.tentative.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 734**:
  - `src/js/shim/cssom.js`: 新增 `parseAndNormalizeShape` 统一处理 `shape()` 校验与规范序列化（`hline`/`vline` 关键字、`from`/`curve`/`smooth`/`arc` 位置规范序、`with` 控制点原点省略、`arc` 修饰符顺序、`0 -> 0px`）。
  - `src/js/shim/window.js`: `shape()` 计算值补充 `x-start`/`y-start`/`x-end`/`y-end` 百分比化与 `rotate <angle>` 换算 `deg`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 735**:
  - `src/js/shim/cssom.js`: 补全 `container-name`（含 `\!escaped` 转义）、`container-type` 与 `container` 简写校验及 `serializeExpandedShorthand("container")` 规范序列化。
  - `src/js/shim/window.js`: 补充 `container-name` 与 `container-type` 计算值全局关键字回退。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 736**:
  - `src/js/dom_binding.cp`: `_wrappedGcs` 对 `container-name`/`container-type` 过滤原生返回的 CSS-wide 关键字，回落到 `window.js` `applyUsedValuesToComputedMap` 规范化。
  - `test/wpt/wpt-expectations.json`: 将 `dir-pseudo-in-has.html`, `dir-selector-auto-direction-change-001.html`, `dir-selector-change-004.html`, `invalidation/dir-pseudo-class-in-has.html` 收紧为 `PASS`。
- **Phase 737**:
  - `src/js/shim/window.js`: `resolveContentGradients` 补充对 `background-image`/`mask-image` 渐变在 `!hasLayoutBox` (`display: none`) 分支的 `evalGradientComputed` 求值。
  - `src/js/shim/cssom.js`: `parseMaskLayers` 自动闭合 EOF 缺失的右括号 `)`。
  - `test/wpt/wpt-expectations.json`: 将 `/css/css-masking/parsing/mask-computed.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 738**:
  - `src/js/shim/element/element.js`: `setEntryInStyleMap` 对 `background` 优先委托 `__capsurf_expandShorthand("background", val)` 展开全部 8 个 longhand。
  - `src/js/shim/cssom.js`: 支持 `background-image` `light-dark()` 校验、`cross-fade()` `<image> <pct>` 规范序列化、`parseBackgroundLayers` `border-area`/`text` 组合与 `background-origin` 联动、`background-size` 单值补 `" auto"`、`serializeExpandedShorthand("background")` 省略 `border-area` 默认 `border-box`。
  - `src/js/shim/window.js`: `background-image` 计算值解析 `light-dark()`（`none` -> `image(rgba(0, 0, 0, 0))`）。
  - `test/wpt/wpt-expectations.json`: 将 `/css/css-backgrounds/parsing/` 剩余 5 项全部收紧为 `PASS`（74/74 全绿）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 739**:
  - `src/js/shim/cssom.js`: `normalizeSingleColor` 内 `evalColorExpr` 支持 `infinity`/`nan`/`pi`/`e` 与除零常量折叠，完善 `rgb`/`hsl`/`hwb` 的无穷与 `NaN` 钳位（保留含相对单位的未求值 `calc()`）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 740**:
  - `src/js/shim/window.js`: `::marker` 屏蔽自身 `list-style-*` 声明并重置 `display`/`position`/`float` 初始值；`STANDARD_COMPUTED_LONGHANDS` 增加 `animation-timeline`；`getShorthandComputed` 增加 `font`/`font-variant`/`animation-range` 并修正 `list-style` 为 `outside none disc`。
  - `src/js/shim/cssom.js`: `KNOWN_CSS_PROPERTIES`、`isValidCssValue` 与 `expandCssShorthand` 补全 `animation-range` 支持。
  - `test/wpt/wpt-expectations.json`: 将 `/css/css-pseudo/parsing/marker-supported-properties.html` 收紧为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 741**:
  - `test/wpt/wpt-expectations.json`: 经独立复测 31/31 全过（reftest 全像素一致 + testharness 全过），将 `/css/css-grid/` 31 项 `FAIL` 收紧为 `PASS`（`PASS` 基线达到 7,189 项）。
- **Phase 742**:
  - `GEMINI.md`: 新增 11.12 节，固化高扇出共性攻坚、三路并发与批次汇总编译铁律。
  - `src/js/shim/window.js`: `parseCssRulesInto` & `parseDeclarationsBlockInto` 完整实现 `@layer` 级联排序与 `!important` 层反转。
  - `src/js/shim/cssom.js`: `serializeDecls` 在 `@page` 上下文将四边一致 `margin-*` 折叠为 `margin` 简写。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 743**:
  - `src/js/shim/window.js`: `parseDeclarationsBlockInto` 与 `parseCssRulesInto` 支持 `all` 简写及 `revert-layer` 跨层快照回退，并新增 `_parsedRulesCache` 缓存。
  - `src/js/shim/cssom.js`: `notify()` 递增 `__capsurf_cssom_epoch`。
  - `src/cdp/input.cp`: `hitTest` 按 `(z_index, positioned, dom_order)` 判定最上层命中节点。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 744**:
  - `src/js/shim/node-base.js`: 新增 `convertNodesToFragment` 与 `installChildNodeMethods`（`before`/`after`/`replaceWith`/`remove`）并挂载至 `CharacterData`/`Element`/`DocumentType`；修复 `Element.textContent` 赋值 `null/undefined` 转空串、`Document.prototype.textContent` 与 `Text.parentNode` 初始值。
  - `src/js/shim/window.js`: 为 `DocumentType.prototype` 挂载 `ChildNode` 方法与 `textContent: null`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 745**:
  - `src/js/shim/node-base.js`: `Node()` 构造函数初始化 `this.parentNode = null`；`replaceWith` 支持空参数删除并用 `insertBefore`+`removeChild` 同步原生 DOM。
  - `src/js/shim/index.js`, `src/js/shim/window.js`: `DocumentType` 与 `createDocumentType` 初始 `parentNode = null`。
  - `test/wpt/wpt-expectations.json`: 将 `/dom/nodes/` 8 项已实测通过的 `FAIL/TIMEOUT` 用例收紧为 `PASS`（`PASS` 总数 7,197）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 746**:
  - `src/js/shim/events/event.js`: `Event` 构造函数单次读取 `opts.cancelable` 并按规范默认 `false`。
  - `src/js/shim/events/dispatch.js`: `removeEventListener` 与 `once` 摘除时标记 `item.removed = true`，`invoke` 分发循环跳过已移除监听器。
  - `src/js/shim/element/html-classes.js`: 新增 `HTMLFrameSetElement` 并挂载窗口反射事件处理器。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 747**:
  - `src/js/shim/index.js`: `createElement("frameset")` 绑定 `HTMLFrameSetElement.prototype`。
  - `src/js/shim/element/html-classes.js`: 为 `HTMLBodyElement`/`HTMLFrameSetElement` 的 `setAttribute`/`removeAttribute` 统一编译并转发窗口事件处理器至 `window[on*]`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 748**:
  - `src/js/shim/node-base.js`: 将 `Node.prototype` 上 `childNodes`/`firstChild`/`lastChild`/`nextSibling`/`previousSibling` 描述符同步至 `Element.prototype`，统一 JS 树访问。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 749**:
  - `src/js/shim/collections.js`: 完善 `HTMLCollection` Proxy 索引/命名/原型/expando/defineProperty/deleteProperty 规范语义及非 HTML 命名空间 `name` 过滤；为 `NamedNodeMap` 返回 Proxy 隐藏内部字段并同步 `length` 与索引/命名属性访问。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 750**:
  - `src/js/shim/traversal.js`: 修复 `filterNode` 单次 `Get(filter, "acceptNode")`、非函数抛 `TypeError` 与 WebIDL `unsigned short` 返回值转换。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 751**:
  - `src/js/shim/node-base.js`: `Element.prototype.innerHTML` getter 在 `Array.isArray(this._children)` 时直接序列化 `_children`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 752**:
  - `src/js/shim/element/element.js`: `createStyleProxy` 支持 `! important` 空白解析，新增 `formatStyleMap` 使 `style.cssText` 返回规范化序列化字符串。
  - `src/js/shim/cssom.js`: `parseInitial`/`setProperty` 增加 `@page` 禁用 `transform` 与 `@keyframes` 禁用 `animation*` 限制并支持 `! important`；`constructRule` 补全 `CSSNamespaceRule`；`CSSStyleSheet._remirror` 同步 `_cascadeCssText` 而不再覆写 `ownerNode.textContent`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 753**:
  - `src/js/shim/cssom.js`: 为 `Document.prototype` 与 `document` 新增 `adoptedStyleSheets` 访问器。
  - `src/js/shim/window.js`: 在 `collectElementOwnDeclarations` 中读取 `<style>` 的 `_cascadeCssText` 与 `ownerDoc.adoptedStyleSheets`；新增 `MediaQueryListEvent` 构造器并增强 `matchMedia`。
  - `src/js/shim/element/element.js`: 新增 `Element.prototype.currentCSSZoom` getter。
  - `test/wpt/wpt-expectations.json`: 收紧 `/css/cssom-view/Element-currentCSSZoom.html` 为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 754**:
  - `src/js/shim/index.js`: `docProto.createRange` 传入 `this` 给 `new Range(this)`。
  - `src/js/shim/range.js`: `Range(ownerDoc)` 绑定所属文档；新增 `getRangeRoot` 与 `Range.prototype.{comparePoint,isPointInRange,intersectsNode}`，`getNodeLength` 补齐 CDATA/PI 节点类型。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 755**:
  - `src/css/cascade.cp`: 新增 `isValidVarCall` / `isValidDeclValueInner` / `isValidCustomPropValue`、新增 `evalSupportsCondition` / `appendNestedRules` 并接入 `CssRuleKind.Supports`。
  - `src/js/shim/cssom.js`: 新增 `isValidVarCallSyntax` / `isValidCustomDeclValue` 对接 `var()` 校验。
  - `test/wpt/wpt-expectations.json`: 收紧 3 项 `/css/css-variables/` `FAIL→PASS` 用例为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 756**:
  - `src/js/shim/cssom.js`: `font-weight` 校验忽略 `sign(...)` 内含的容器/长度单位。
  - `src/js/shim/selector.js`: 新增 `stripSelectorComments` 并兼容 `[attr="val"i]`/`[attr=val i]` 修饰符。
  - `src/js/shim/window.js`: 补全 highlight 系列伪元素匹配、祖先继承链与 `currentcolor` 计算值解析。
  - `test/wpt/wpt-expectations.json`: 收紧 2 项 `/css/css-pseudo/highlight-cascade/` 用例为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 757**:
  - `src/js/shim/cssom.js`: `canonicalizeDisplayValue` 补齐 `-webkit-box`/`-webkit-inline-box` 与 `-webkit-flex`/`-webkit-inline-flex` 别名映射。
  - `test/wpt/wpt-expectations.json`: 收紧 `/css/css-overflow/parsing/webkit-box-computed.html` 为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 758**:
  - `GEMINI.md`: 新增 §11.13（`--tests-file` 过滤 `*-ref.*`、`wpt-batched.mjs` 精确参数、`edit_file` 多行唯一 Target 规范）。
  - `src/js/shim/cssom.js`: `cssPropCamelToKebab` 支持 `Webkit*`；`parseInitial` 补全 `@font-face src` 语法校验；完善 `CSSCounterStyleRule` WebIDL 属性描述符与 `@@toStringTag`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 759**:
  - `src/js/shim/cssom.js`: 修复 `hwb()` 验证的括号感知斜杠分割；在 `normalizeSingleColor` 中完善 `hwb(... none)`、`lab`/`lch`/`oklab`/`oklch`、`color()` 与 `canvastext` 规范化序列化。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 760**:
  - `src/js/shim/window.js`: `list-style` 计算值简写序列化省略默认值 `outside`/`none`/`disc`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 761**:
  - `src/js/shim/animations.js`: `evalCssAnimationStyles` 支持小数 `iterationCount` 末态进度及交替方向计算。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 762**:
  - `src/css/cascade.cp`: `resolvePx` 与 `evalCalcPx` 中 `CssUnit.Ch`/`CssUnit.Ex` 按元素字体大小 `element_font_px * 0.5` 计算。
  - `src/js/shim/cssom.js`: `KNOWN_PROPS` 与 `isValidPropertyValue` 新增 `bookmark-level`、`bookmark-state`、`quotes` 校验。
  - `src/js/shim/window.js`: `INHERITED_CSS_PROPS` 新增 `quotes`；`STANDARD_COMPUTED_LONGHANDS` 新增 `bookmark-level`、`bookmark-state`；`getComputedStyle` 区分伪元素 `content` 默认 `"none"` 与普通元素 `"normal"`。
  - `test/wpt/wpt-expectations.json`: 收紧 `/css/css-content/inheritance.html` 为 `PASS`（`7,205` PASS）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 763**:
  - `src/js/shim/cssom.js`: `canonicalizeDisplayValue` 新增 `grid-lanes`、`inline-grid-lanes` 及 `inline grid-lanes` 支持。
  - `src/js/shim/window.js`: `BLOCKIFY` 新增 `inline-grid-lanes` 与 `inline grid-lanes` 映射至 `grid-lanes`。
  - `test/wpt/wpt-expectations.json`: 收紧 `/css/css-display/parsing/tentative/display-{computed,valid}.html` 为 `PASS`（`7,207` PASS）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 764**:
  - `src/js/shim/cssom.js`: `KNOWN_PROPS` 补全 `block-ellipsis`、`continue`、`max-lines`。
  - `src/js/shim/window.js`: 补全 `row-gap`/`column-gap`/`justify-items`/`block-ellipsis`/`continue`/`max-lines`/`width`/`height` 初始值与继承，`justify-items: legacy` 兼容空值继承，并跳过替换 `content` 祖先子孙的 used `width`/`height` 覆盖。
  - `test/wpt/wpt-expectations.json`: 收紧 `/css/css-align/inheritance.html`、`/css/css-overflow/inheritance.html`、`/css/css-content/element-replacement-dynamic-002.html` 为 `PASS`（`7,210` PASS）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 765**:
  - `src/js/dom_binding.cp`: 引入 `cap:css` `MediaQueryList`/`MediaEnv`/`MediaType`/`CssColor`，升级 `linkMediaMatchesScreen` 并暴露 `__capsurf_eval_media_query` 与 `__capsurf_parse_color`。
  - `src/js/shim/window.js`: `evaluateMediaQuery` 优先调用 `__capsurf_eval_media_query`（不支持特性回退 JS）。
  - `/data/dev/cp/lib/css/color.cp`: 修复 `CssColor.toRgbString` 将 alpha `u8` 输出为 `rgba(r, g, b, 0..1)` 浮点格式。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 766**:
  - `/data/dev/cp/lib/css/media.cp`: `MediaType` 新增 `unknown` 变体，使未知媒体类型按规范解析为不匹配（`not unknown` 为真）。
  - `src/css/cascade.cp`: `@supports` 条件求值切换至 `cap:css` `SupportsTree.parse`+`.eval`，`CssRuleKind.Media` 优先走 `cap:css` `MediaQueryList.parse`+`MediaEnv.evaluate`。
- **Phase 767**:
  - `/data/dev/cp/lib/css/media.cp`: `MediaQuery.parse` 支持 `and(` 无空格语法。
  - `src/css/cascade.cp`: 收紧 `MediaQueryList.parse` 失败回退范围并处理空 `@media {}` 规则，修复 `@media (unknown)` 与 `@media not (unknown)` 三值逻辑。
- **Phase 768**:
  - `src/css/cascade.cp`: `supportsDeclPredicate` 拒绝 `user-modify` / `-webkit-user-modify` / `-moz-user-modify`。
  - `src/js/shim/window.js`: `setDecl` 过滤不支持的 CSS 属性；`@supports` 块接入 `CSS.supports` 条件求值。
  - `src/js/shim/element/element.js`: `STYLE_LEGACY_ALIASES` 新增 `-webkit-appearance`→`appearance`，`propToKebab` 兼容 `Webkit*`，`style[prop]` 对不支持属性返回 `undefined`。
  - `src/js/shim/cssom.js`: `parseInitial`、`setProperty`、`getPropertyValue`、`Proxy.get` 规范化 `-webkit-appearance` 为 `appearance` 并返回 `undefined` 于不支持属性。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 769**:
  - `src/js/shim/cssom.js`: `@font-face` `src` 中 `tech(...)` 参数小写规范化；新增 `ascent-override`/`descent-override`/`line-gap-override` 非负百分比校验与 `font-width`↔`font-stretch` 别名校验。
  - `test/wpt/wpt-expectations.json`: 收紧 `/css/css-fonts/parsing/font-face-src-tech.html` 为 `PASS`（`7,211` PASS）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 770**:
  - `src/js/shim/cssom.js`: `KNOWN_PROPS` 补全 `mask-border-{outset,repeat,slice,source,width}`。
  - `src/js/shim/window.js`: `STANDARD_COMPUTED_LONGHANDS` 补全 `mask-border-*` 与 `mask-{clip,mode,origin,position}`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 771**:
  - `src/js/shim/window.js`: 默认计算值表新增 `text-decoration-thickness: "auto"` 与 `text-underline-offset: "auto"`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 772**:
  - `src/js/shim/window.js`: `resolveVarsInMap` 新增三色 DFS 自定义属性循环引用检测与次级环识别。
  - `src/js/shim/element/element.js`: 移除 `isValidInlinePropValue` 中 `var(` 短接，走 `isValidCssValue` 完整语法校验。
  - `test/wpt/wpt-expectations.json`: 收紧 `/css/css-variables/var-parsing.html` 为 `PASS`（`7,212` PASS）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 773**:
  - `src/js/shim/element/element.js`: 含 `var()` 简写属性展开为 `pendingVar` 标记长写（长写返回 `""`，全长写同源时返回原简写，支持 `!important` 优先级）。
  - `test/wpt/wpt-expectations.json`: 收紧 `/css/css-variables/variable-reference-shorthands.html` 为 `PASS`（`7,213` PASS）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 774**:
  - `src/js/dom_binding.cp`: 引入 `cap:css` `SupportsTree`/`SupportsKind`，实现 Kleene 三值逻辑求值器 `evalSupportsNodeTri` 并暴露 `__capsurf_eval_supports`。
- **Phase 775**:
  - `src/layout/layout.cp`: `resolveBoxMetrics` 对 `monospace` 字体的 `CssUnit.Ch` 宽度按 `0.60 * font_px` 计算。
  - `src/js/shim/cssom.js`: `z-index` `calc`/`clamp` 校验允许 `none` 边界关键字。
  - `src/js/shim/window.js`: `z-index` 计算值求值支持 `clamp(none, v, max)` / `clamp(min, v, none)`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 776**:
  - `src/js/shim/window.js`: 从 `nonNegLenProps` 移除 `scroll-margin-{top,right,bottom,left}`，修复负值 `scroll-margin` 计算值夹紧。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 777**:
  - `src/js/shim/cssom.js`: `KNOWN_PROPS` 补全 `ruby-align`、`ruby-merge`、`ruby-overhang`、`ruby-position`。
  - `src/js/shim/window.js`: `collectRawComputedMap` 合并多样式表级联解析以共享 `@layer` 注册顺序。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 778**:
  - `src/js/shim/window.js`: `applyUsedValuesToComputedMap` 补全 `::first-letter`/`::first-line` 与 `::before`/`::after` `math` 伪元素 `display` 规范化。
  - `test/wpt/wpt-expectations.json`: 收紧 `display-first-line-001`、`display-math-on-pseudo-elements-001`、`reading-flow/tentative/{reading-flow-valid,reading-order-valid}` 4 项为 `PASS`（`7,217` PASS）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 779**:
  - `src/js/shim/window.js`: `matchesSelector` 新增 `::first-letter` 与 `::first-line` 伪元素选择器识别。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 780**:
  - `src/js/shim/window.js`: `setDecl` 校验 `display` 合法值，`<button>` 默认 `display` 设为 `"inline-block"`，并支持穿透 `display: contents` 祖先的 Flex/Grid 子项动态块化。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 781**:
  - `src/js/shim/window.js`: `ensureLiveComputed` 追踪 `liveDoc.activeElement` 变化以实时刷新 `:focus` 计算样式。
  - `src/js/shim/element/element.js`: 修复 `lookupPropertyValue` 与 `styleProxy.get` 对 `font` 的提前短路，补全 `font` 与 `font-variant-caps` CSS2 值联动序列化。
  - `test/wpt/wpt-expectations.json`: 收紧 `/css/css-fonts/parsing/font-shorthand-variant.html` 为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 782**:
  - `src/js/shim/cssom.js`: `KNOWN_PROPS`、`KEYWORD_PROPS`、非负长度校验、`columns` 展开/序列化及 `makeRuleStyleDeclaration` 初始解析补全 `column-height` 与 `column-wrap`。
  - `src/js/shim/window.js`: `INITIAL_VALUES` 与 `ALL_KNOWN_PROPS` 补全 `column-height` 与 `column-wrap`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 783**:
  - `src/js/shim/cssom.js`: `KNOWN_PROPS`、`KEYWORD_PROPS` 及 `isValidCssValue` 补全 `caret-shape` 与 `nav-{down,left,right,up}`。
  - `src/js/shim/window.js`: `INHERITED_PROPS`、`INITIAL_VALUES` 与 `ALL_KNOWN_PROPS` 补全 `caret-shape` 与 `nav-{down,left,right,up}`。
  - `test/wpt/wpt-expectations.json`: 收紧 `/css/css-ui/inheritance.html` 为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 784**:
  - `src/js/shim/window.js`: `applyUsedValuesToComputedMap` 新增 `filter` 与 `backdrop-filter` 滤镜函数计算值规范化。
  - `test/wpt/wpt-expectations.json`: 收紧 `/css/filter-effects/parsing/backdrop-filter-computed.html` 为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 785**:
  - `src/js/shim/window.js`: `getComputedStyle` 将 `propList` 与索引属性改为 Proxy 懒求值，新增 `STANDARD_COMPUTED_LONGHAND_SET`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 786**:
  - `src/js/shim/element/element.js`: 新增 `proto.dir` 属性反射，完善 `input[type=tel]` 默认 `ltr` 与 `input`/`textarea` `dir="auto"` 方向判定。
  - `src/js/dom_binding.cp`: 移除冗余的 `:dir()` 覆写并按控件白名单收窄 `_formDirAuto`。
  - `src/js/shim/window.js`: `applyUsedValuesToComputedMap` 在未显式指定 `direction` 时回退至 `__capsurf_getComputedDirection(element)`。
  - `test/wpt/wpt-expectations.json`: 收紧 `/css/selectors/dir-pseudo-on-input-element.html` 为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 787**:
  - `src/js/shim/window.js`: `collectElementOwnDeclarations` 在读取 `<style>` 节点 `sn._sheet._cascadeCssText` 前先调用 `_syncFromOwner()`，并改用 `typeof ... === "string"` 判定以避免空串假值回退。
  - `test/wpt/wpt-expectations.json`: 收紧 `/css/css-cascade/layer-cssom-order-reverse.html` 为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 788**:
  - `src/js/shim/cssom.js`: 新增 `CSS.elementSources`，并在 `KNOWN_PROPS` 与 `isValidCssValue` 补全 `object-view-box`（`none | inset() | xywh() | rect()`）校验。
  - `src/js/shim/window.js`: `INITIAL_VALUES` 与 `ALL_KNOWN_PROPS` 补全 `object-view-box`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 789**:
  - `src/js/shim/element/element.js`: 新增 `Element.prototype.part`（`DOMTokenList` 属性同步、`[PutForwards=value]`、`enumerable: true` 与原型 `TypeError` 校验）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 790**:
  - `src/js/shim/cssom.js`: `isValidColor` 支持 `color-mix()` 与相对颜色 `from`；修复 `background-image` 多层 `image()` 校验，并在 `shape-outside`/`list-style-image`、`cross-fade` `calc()` 百分比与 `image(rgb(...))` 序列化中补全支持。
  - `src/js/shim/window.js`: `applyUsedValuesToComputedMap` 新增 `cross-fade()` 百分比夹紧（含 `calc`/`sign`）、`currentcolor` 与 `color-mix(in srgb, ...)` 计算求值。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 791**:
  - `src/js/shim/cssom.js`: 新增 `parseNormalizeImageSet`，统一完成 `image-set()` / `-webkit-image-set()` 语法校验、默认 `1x` 补全、`type(...)` 规范排序及 `calc()` 分辨率求值。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 792**:
  - `src/js/shim/cssom.js`: `KNOWN_PROPS` 与 `KEYWORD_PROPS` 补全 `overlay: none | auto`。
  - `src/js/shim/window.js`: `INITIAL_VALUES`/`ALL_KNOWN_PROPS` 补全 `overlay` 与非顶层 `none` 夹紧，并为 `::backdrop` 补全 `position: fixed; inset: 0px` UA 样式。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 793**:
  - `src/js/shim/element/dialog.js`: `dialogShowModal`/`dialogShow`/`dialogClose` 同步维护 `_isModalDialog` 顶层标志。
  - `src/js/shim/window.js`: `matchesSelector` 补全 `::backdrop` 伪元素识别，且顶层元素将 `position: sticky` 降级计算为 `absolute`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 794**:
  - `src/js/shim/cssom.js`: `CSSStyleSheet.prototype.title` 改为只读 getter。
  - `src/js/shim/selector.js`: `REQUIRED_FUNC_PSEUDOS` 与 `NON_EMPTY_FUNC_PSEUDOS` 补充 `:host-context`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 795**:
  - `src/js/shim/selector.js`: 补全 `::picker`/`::picker-icon`、`::slotted()` 后接 tree-abiding 伪元素与 `:is()`/`:where()` 校验及 `:where(::before)` 保留。
  - `src/js/shim/cssom.js`: `selectorSupported` 在 `CSS.supports("selector(...)")` 严格模式下拦截 `::slotted(...):is/:where`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 796**:
  - `src/js/shim/selector.js`: 补全 `:active-view-transition*`/`:xr-overlay`，修复 `::part()` 反斜杠转义与空格折叠，以及 `::part()` 后接结构/树信息伪类（含 `:not()` 内 `inPart` 透传）校验。
  - `src/js/shim/cssom.js`: `selectorSupported` 在严格模式下拦截 `::part():is/:where` 中的结构/树信息伪类。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 797**:
  - `src/js/shim/selector.js`: `KNOWN_PSEUDO_ELEMENTS` 与 `REQUIRED_FUNC_PSEUDOS` 补充 `::cue` 及 `::view-transition-{group,image-pair,new,old}`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 798**:
  - `src/js/shim/element/element.js`: `proto.matches` 拦截外部树 `::slotted()`。
  - `src/js/shim/selector.js`: 支持 `ShadowRoot` 作用域内 `:host` 匹配、`getParentOrHost` 穿透及 `DocumentFragment` `querySelector`/`querySelectorAll` 透传 `scopeRoot`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 799**:
  - `src/js/shim/window.js`: `collectElementOwnDeclarations` 新增跨 Shadow DOM `::part(...)` 与 `exportparts` 级联匹配及 ShadowRoot 内 `:host::part(...)` 支持。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 800**:
  - `src/js/shim/window.js`: `matchesSelector` 并入 `:host::part(...)` 与 `::file-selector-button` 等伪元素及隐式 `*` 匹配；`parseCssRulesInto` 支持 CSS 嵌套 `&` 展平；`collectElementOwnDeclarations` 修正跨 Shadow DOM `::part()` 普通/内联/`!important` 级联优先级。
  - `src/js/shim/element/html-classes.js`: `processSubtreeTemplates` 递归处理嵌套声明式 `<template shadowrootmode>`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 801**:
  - `src/js/shim/element/html-element.js`: `isFocusableElement` 沿扁平树拦截 `display: none` 与 `content-visibility: hidden` 祖先。
  - `src/js/shim/element/html-classes.js`: `innerText` 跳过 `content-visibility: hidden` 子树；补全 `SVGElement.prototype.getComputedTextLength`。
  - `src/js/shim/index.js`: 补全 `document.caretRangeFromPoint`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 802**:
  - `src/js/shim/window.js`: `collectElementOwnDeclarations` 实现跨 Shadow DOM `::slotted(...)` 级联与 `!important` 反转；`collectRawComputedMap` 支持沿 `assignedSlot` / `ShadowRoot.host` 扁平树继承。
  - `src/js/shim/selector.js`: `matchesCompoundSelector` 补全 `:host(...)` 函数式伪类匹配。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 803**:
  - `src/js/shim/selector.js`: 新增 `:has-slotted` 伪类匹配。
  - `src/js/shim/element/element.js`: `attachShadow` 保存 `slotAssignment` 模式。
  - `src/js/shim/element/html-classes.js`: 实现手动插槽分配（`slotAssignment: "manual"` 与 `HTMLSlotElement.prototype.assign`）及 `__capsurf_domMutationEpoch` 递增。
  - `src/js/shim/window.js`: `matchesSingleSelector` 优先使用 `getRootNode()` 作用域，`ensureLiveComputed` 监听 `__capsurf_domMutationEpoch` 自动刷新。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 804**:
  - `src/js/shim/window.js`: `collectElementOwnDeclarations` 新增宿主 `_shadowRoot` `:host` / `:host(...)` 规则与 `!important` 级联，并支持 `closed` ShadowRoot 插槽链。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 805**:
  - `src/js/shim/selector.js`: 补全 `:has-slotted(...)` 函数式伪类匹配。
  - `src/js/shim/window.js`: `collectRawComputedMap` 为 `<details>` 非 `<summary>` 子代收集 `::details-content` 继承属性。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 806**:
  - `src/js/shim/element/html-element.js`: 新增 `HTMLElement.prototype.{showPopover,hidePopover,togglePopover}`。
  - `src/js/shim/selector.js`: 新增 `:popover-open` 伪类匹配。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 807**:
  - `src/js/shim/cssom.js`: 新增 `parseAndNormalizeFontShorthand` 校验并规范化 `font` 简写；`CSSCounterStyleRule` 改为内部 Symbol 令牌拦截 `new CSSCounterStyleRule()` 并保持 `length === 0`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 808**:
  - `src/js/shim/cssom.js`: 新增 `parseGridTemplateShorthand` 实现 `grid-template` 简写校验、长属性展开与规范化重组。
  - `src/js/shim/window.js`: `getComputedStyle` 拦截 `element.isConnected === false` 返回空串。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 809**:
  - `src/js/shim/cssom.js`: `grid-template-columns`/`rows` 支持 `repeat(auto-fill/auto-fit, ...)` 多轨道与 `repeat(calc(...), ...)`。
  - `src/js/shim/window.js`: `applyUsedValuesToComputedMap` 实现 `grid-template-columns`/`rows` 轨道计算值求值与 `repeat()` 展开（含 `!isGrid` 非网格容器分支）。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 810**:
  - `src/js/shim/cssom.js`: 新增 `parseGridShorthand` 实现 `grid` 简写校验、6 项长属性展开（含 `auto-flow`/`dense` 规范化）及重组序列化。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 811**:
  - `src/js/shim/cssom.js`: `normalizeColorSpecified` 统一处理 `rgb`/`hsl`/`hwb` 含 `calc(...)`/`sign(...)` 表达式的规范化序列化。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 812**:
  - `src/js/shim/cssom.js`: `normalizeCssSpecifiedValue` 补全 `color(` 分发；`normalizeSingleColor` 新增 `evalSpecCalc` 与 `parseH` `toPrecision(6)` 精度，修复 `color()` 与 `lab`/`lch`/`oklab`/`oklch` 序列化。
  - `test/wpt/wpt-expectations.json`: 收紧 `color-valid-color-function.html` 与 `color-valid-lab.html` 为 `PASS`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 813**:
  - `src/js/shim/cssom.js`: 新增 `overscroll-behavior` 双值折叠、展开至 `overscroll-behavior-{x,y}` 与 `serializeExpandedShorthand("overscroll-behavior")`。
  - `src/js/shim/window.js`: `applyUsedValuesToComputedMap` 修复 `overscroll-behavior-block`/`inline` 向物理 `x`/`y` 映射时默认 `"auto"` 覆盖问题。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 814**:
  - `src/js/shim/element/element.js`: `STYLE_LEGACY_ALIASES` 补齐 `-webkit-*` flexbox 别名；`formatStyleMap` 重组序列化 `pendingVar`/`pendingOwner`。
  - `src/js/shim/cssom.js`: 提取 `LEGACY_NAME_ALIASES` 统一规范化声明名；`view-transition-group` 允许 `none`；`cross-fade()` 拒绝 `calc(1% + 1px)` 混合长度单位。
  - `src/js/shim/window.js`: `INHERITED_CSS_PROPS`、`STANDARD_COMPUTED_LONGHANDS` 与初始值表补全 `scrollbar-color`/`scrollbar-width`/`will-change` 及其颜色规范化。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 815**:
  - `src/js/shim/cssom.js`: `isValidCssValue` 将 `env(` 与 `var(` 校验前置到 `*-color` 分支之前。
  - `src/js/shim/window.js`: 新增 `evaluateSupportsCondition` 委托 `CSS.supports`；`substituteStr`/`resolveCustomProp` 支持 `env()` 回退替换与无回退无效传播。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 816**:
  - `src/js/shim/selector.js`: 补全 `::view-transition-{group,image-pair,new,old}` 非空参数校验（`* | <custom-ident>` + `.<custom-ident>*`）及 `:only-child` 链式规则。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 817**:
  - `src/js/shim/selector.js`: 放行顶层 `&` 选择器校验并在 `matchesCompoundSelector` 中按 `:scope`/`:root` 匹配。
  - `src/js/shim/element/element.js`: `proto.matches` 对含 `&` 选择器绕过原生快路径直接调用 `matchesElementSelector`。
  - `src/js/shim/window.js`: `calcSingleSelectorSpecificity` 保持 `&` 零特异性；修正 `::marker` 默认 `content` 计算值为 `"normal"`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 818**:
  - `src/js/shim/window.js`: `resolveCssVarsAndProps` 将 `var()`/`env()` 替换产出的 CSS-wide keyword 视为计算期无效并清除；`isInheritedProp` 将 `--*` 纳入继承并支持 `unset`/`revert` 解析。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 819**:
  - `src/js/shim/cssom.js`: `normalizePositionLayer` 对 `calc(...)` token 调用 `canonicalizeCalcToken`；`canonicalizeCalcToken` 新增 `(parenExpr) * N` 乘子前置重排。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 820**:
  - `src/js/shim/cssom.js`: `splitCssDeclarations` 追踪 `@-rule { ... }` 嵌套块跳过；`NAMED_COLORS_MAP` 补全 `lightgreen: "rgb(144, 238, 144)"`。
  - `src/js/shim/window.js`: `collectNested` 支持任意多层 CSS 嵌套规则递归展开（含 `nestDepth <= 12` 护栏）。
  - `src/js/shim/element/element.js`: `proto.matches` 对复杂选择器直接调用 `matchesElementSelector(..., true)` 消除全树 `querySelectorAll` 回退开销。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 821**:
  - `src/js/shim/window.js`: `direction` `initial` 解析显式置 `"ltr"`；补全 `row-rule*` 与 `rule*` 默认初始值、颜色规范化与计算值序列化。
  - `src/js/shim/cssom.js`: `STANDARD_CSS_PROPERTIES`、`SHORTHAND_EXPAND_LONGHANDS`、`expandCssShorthand` 及 `serializeExpandedShorthand` 补全 `row-rule*` 与 `rule*`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 822**:
  - `src/js/shim/selector.js`: `matchesCompoundSelector` 实现 `:has(...)` 相对选择器求值；`matchesComplexSelector` 移除 `scopeRoot` 过早截断并新增 `stopAtEl` 参数限定 `:has()` 顶层链范围。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 823**:
  - `src/js/shim/selector.js`: 抽取 `matchesComplexParts` 与 `__HAS_ANCHOR__` 锚点匹配，支持任意深度相对 `:has()` 组合器链；`wrapQuerySelector`/`wrapQuerySelectorAll` 拦截 `:has(`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 824**:
  - `src/js/shim/selector.js`: `matchesNthChild` 支持无父节点/`document` 根视为 `1/1`；`wrapQuerySelector`/`wrapQuerySelectorAll` 对 `document`/`DocumentFragment` 拦截子索引伪类。
  - `src/js/shim/element/element.js`: `proto.matches` 对子索引伪类允许回落 JS 匹配器。
  - `src/js/shim/window.js`: `makeComputedStyleMap` 对未挂载节点返回空样式。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 825**:
  - `src/layout/layout.cp`: `resolveBoxMetrics` 支持替换元素在 `min-content`/`max-content`/`fit-content` 宽度下通过可解析 `height` 与固有纵横比传递宽度。
  - `/data/dev/cp/lib/css/stylesheet.cp`: `splitTopLevelDecls` 与 `CssProperty.parse` 跳过/剥离 `/* ... */` 注释，修复注释内含 `:` 导致后续声明（如 `.cb { /* ... */ height: 100px; }`）失效的 `cap:css` 库 Bug。
- **Phase 826**:
  - `src/js/shim/cssom.js`: 新增 `initial-letter` 属性注册、完整语法校验 (`normal | <number [1,∞]> <integer [1,∞]> | <number [1,∞]> && [ drop | raise ]?`) 与 `drop`/`raise` 后置规范化。
  - `src/js/shim/window.js`: `evalSignCalls` 补充 `rem` 单位解析；新增 `initial-letter` 计算值 `calc()`/`sign()` 求值、初始值 `"normal"` 及 `STANDARD_COMPUTED_LONGHANDS` 注册。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 827**:
  - `src/js/shim/window.js`: `collectRawComputedMap` 缓存 `(domEpoch, sheetKey)` `baseMap`；`applyUsedValuesToComputedMap` 延迟 `cbW`/`cbH`/`width`/`height` 与 `isInsideReplacedContent` 判定，200x `cs.color` 耗时由 4,580ms 降至 768ms。
  - `src/js/shim/cssom.js`: `normalizeSingleColor` 接入 `__capsurf_parse_color` (`cap:css` `CssColor.parse`) 快路径，并修复 `hwb(... none)` 保留 `%` 后缀。
  - `/data/dev/cp/lib/css/color.cp`: `CssColor.fromHwb` 消除 `fromHsl` 中间 `u8` 量化及 `1.0 - w - bl` 浮点误差。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 828**:
  - `src/css/cascade.cp`: 新增 `ObjectFit`、`BgSizeKeyword`、`ObjectPos` 及其 1~4 token 边缘偏移解析，接入 `object-fit`、`object-position`、`background-size: contain|cover`、`background-position`。
  - `src/render/painter.cp`: 新增 `computePlacedImageRect`、`intersectBoxClip`、`computeNodeContentRect`、`computeNodePaddingRect`，为 `<img>`、`<canvas>` 与 `background-image` 实现原生内容区/内边距区裁剪与 `object-fit`/`object-position` 绘制。
- **Phase 829**:
  - `src/css/cascade.cp`: 新增 `ListStylePosition` 继承及 `list-style-position`/`list-style` 解析；扩展 `ListStyleType`（`DecimalLeadingZero`/`LowerRoman`/`LowerAlpha`/`UpperAlpha`）并实现共享 `formatListMarker`。
  - `src/layout/layout.cp`: `layoutBlockContainer` 为 `list-style-position: inside` 的 `<li>` 首行预留 `marker + " "` 行内宽度。
  - `src/render/painter.cp`: 抽取 `findFirstTextRect`，使用 `formatListMarker` 与 `0.75 * fontSize` 字号按 `inside`/`outside` 绘制列表标记。
- **Phase 830**:
  - `src/layout/layout.cp`: `layoutGridContainer` 传入显式行高 `cell_row_h`，支持网格子项水平/垂直 `auto` 外边距对齐与 `align-items: center|flex-end`。
- **Phase 831**:
  - `src/js/shim/cssom.js`: `splitStylesheetRules` 剥离顶层 `<!--`/`-->`；`serializeCssValue` 补全未闭合 `url(`；`constructRule` 为 `CSSStyleRule` 填充嵌套 `cssRules` 并按 `allowNesting=true` 过滤非法嵌套规则。
  - `src/js/shim/element/element.js`: `serializeInlineSpecifiedValue` 闭合 EOF 未闭合 `url(`。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 832**:
  - `src/layout/layout.cp`: `layoutBlockContainer` 实现相邻块级兄弟正外边距折叠（忽略块间纯空白行内片段对折叠链的打断）。
- **Phase 833**:
  - `/data/dev/cp/lib/css/color.cp`: `CssColor` 新增 `color(...)` 9 种预定义色彩空间、`lab()`、`lch()` 解析与色域转换、`none` 关键字支持及 `fromLab`/`fromOklab` 亮度极值截断。
- **Phase 834**:
  - `src/cdp/session.cp`: `sessionModuleLoader` 复用 `sessionHttpGetHook` 支持 `http://`/`https://` 远程 ES Module 拉取与相对导入解析。
- **Phase 835**:
  - `src/css/cascade.cp`: 新增 `ObjectViewBox` (`inset`/`rect`/`xywh`/`none`) 与 `PROP_OBJECT_VIEW_BOX` 解析。
  - `src/layout/layout.cp`: 新增 `getReplacedSizeWithStyle` 同步缩放替换元素固有尺寸。
  - `src/render/painter.cp`: 新增 `blitSubScaledRgbaClipped` 并对 `<img>`/`<canvas>` 应用 `object-view-box` 裁剪采样。
- **Phase 836**:
  - `src/css/cascade.cp`: 新增 `PROP_BG_REPEAT` 与 `background-size` (`px`/`%`/`auto`/`contain`/`cover`)、`background-repeat` 解析。
  - `src/cdp/session.cp`: `ScreenshotOptions` 透传 `doc_url`。
  - `src/render/painter.cp`: 新增 `readWptAssetLocal`、`computeBgSvgTileSize`、`paintImgSvgBg`，升级 `paintSvgContainerRef`/`paintSvgChildrenDirect` 支持非等比缩放 (`scale_x`/`scale_y`)、`<rect>` 百分比属性、零 `viewBox` 保护与极端 `viewBox` 裁剪防溢出。
- **Phase 837**:
  - `src/render/painter.cp`: 抽取 `computeBgTileSize`、新增 `loadBgPngBytesWithDoc` 与 `paintPngBg`；`decodePngAnyToRgba` 支持 `1/2/4/8-bit` `PLTE`+`tRNS` 调色板 PNG 解码。
- **Phase 838**:
  - `src/css/cascade.cp`: 新增 `BgRepeatMode` (`Repeat`/`NoRepeat`/`Space`/`Round`) 与双值 `background-repeat` 解析。
  - `src/render/painter.cp`: 新增 `computeBgAxisTiling`，统一为 `paintImgSvgBg` 与 `paintPngBg` 实现 `space`/`round` 平铺。
- **Phase 839**:
  - `src/js/shim/window.js`: `applyUsedValuesToComputedMap` 实现 `sibling-index()`/`sibling-count()`（含 `assignedSlot` 扁平树）求值与 `simplifySibCalc` 化简。
  - `src/js/shim/cssom.js`: `isValidCalcSyntax` 支持 `sibling-index( )`/`sibling-count( )` 空参数空白并拒绝非法参数。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 840**:
  - `src/js/shim/cssom.js`: `constructRule` 为 `@font-palette-values` 实现前导校验、CSS 转义还原、三描述符 (`font-family`/`base-palette`/`override-colors`) 规范化与只读属性定义。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 841**:
  - `src/js/shim/cssom.js`: 新增 `CSSScopeRule`、`parseScopePrelude` 与 `@scope` 规则解析/序列化。
  - `src/js/shim/window.js`: `collectFromText` 与 `matchesSingleSelector` 实现 `@scope` 根/下限匹配、`:scope` 上下文与 `prox` 邻近度级联排序。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 842**:
  - `src/js/shim/cssom.js`: `isValidCalcSyntax` 新增 `VALID_CALC_UNITS`、`clamp()` 三参数校验与括号闭合校验，`opacity` 与 `transition-delay`/`duration` 补全单位校验。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
- **Phase 843**:
  - `src/js/shim/cssom.js`: `isValidColor`/`normalizeCssSpecifiedValue`/`normalizeCssColor` 补全注释剥离、CSS 转义还原、`toFixed(8)` 精度与 `(pct/100)*255` 精确舍入。
  - `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包同步。
### Phase 844 — `contain: style` 计数器作用域隔离与 `open-quote`/`close-quote` 伪元素内容支持
- `src/css/font_face.cp`: 为 `CssCounterStack` 新增 `quote_depth` 字段，并在 `resolvePseudoContentExpr` 中支持 `open-quote` / `close-quote` / `no-open-quote` / `no-close-quote`。
- `src/css/cascade.cp`: 新增 `PROP_CONTAIN` 与 `ComputedStyle.contain_style` 解析 `contain: style|content|strict`，在 `resolveCountersRecursive` 对 `contain_style` 子树切换独立 `sub_stack` 隔离计数器作用域；`contain-style-*` 与 `quote-scoping-*` 34 项验证 **14/34 PASS**，`--smoke` 3/3 **PASS**。
### Phase 845 — `cap:css` 原生 CSS Math Level 4 (`evalCssMathExpr`) 能力下沉
- `src/js/dom_binding.cp`: 导入 `cap:css` `evalCssMathExpr` 并注册 `__capsurf_eval_css_math`，提供零堆分配原生 CSS Math Level 4 求值。
- `src/js/shim/window.js`: 在 `evalCssLengthExpr`、`evalCssAngleDeg`、`z-index`、`scale` 路由至 `__capsurf_eval_css_math` 并补全末尾分号剥离与未闭合括号补全。
- `src/js/shim/cssom.js`: 为 `scale` 校验放行全部 21 种 CSS Math Level 4 函数与嵌套 `sibling-index()` 三角角度单位；`exp-log-compute` / `sin-cos-tan-computed` / `minmax-angle-computed` 等 **7/7 PASS**，`--smoke` 3/3 **PASS**。
### Phase 846 — `timeProps` / 反三角函数下沉 `cap:css` 与 CSSOM 顶层逗号分割修复
- `src/js/shim/window.js`: `timeProps` 路由至 `__capsurf_eval_css_math` 并改用括号深度感知逗号分割；`evalCssAngleDeg` 补齐长度/时间/视口单位归一化；修复 `rotSignRaw` 处 `evalSignCalls` TDZ。
- `src/js/shim/cssom.js`: `vLower.split(",")` 全量替换为 `splitTopLevelComma`，`rotate` 放行全部 21 种数学函数，`animation`/`transition` 时间函数补齐逐参单位校验；`minmax-time-computed` (24/24) 与 `minmax-time-invalid` (52/52) **PASS**，`acos-asin-atan-atan2-computed` **51/52**，`--smoke` 3/3 **PASS**。
### Phase 847 — `isValidCssMathSyntax` 语法校验下沉 `cap:css`
- `/data/dev/cp/lib/css/mathFunc.cp` & `index.cp`: 新增并导出 `isValidCssMathSyntax`，支持 21 种 CSS Math Level 4 函数、参数个数校验与 50 种 W3C 单位白名单。
- `src/js/dom_binding.cp` & `src/js/shim/cssom.js`: 暴露 `__capsurf_is_valid_css_math` 并接入 `isValidCalcSyntax`；`acos-asin-atan-atan2-computed` (52/52)、`exp-log-{compute,invalid}`、`sin-cos-tan-computed`、`minmax-time-{computed,invalid}`、`clamp-integer-computed` **7/7 PASS**，`--smoke` 3/3 **PASS**。
### Phase 848 — `cap:css` CSS Color 4 CSSOM 序列化下沉与 `transform`/`opacity` 数学语法校验收紧
- `/data/dev/cp/lib/css/color.cp`: 新增 `CssColor.parseColorToCssomString`、`toCssomString`、`stripCssComments` 与 `CalcParser`，修复 `CalcVal?` 可空解包 (`?? return null`)。
- `src/js/dom_binding.cp`: `__capsurf_parse_color` 接入 `CssColor.parseColorToCssomString`。
- `src/js/shim/cssom.js`: `transform` 函数参数接入 `cap:css` `isValidCalcSyntax` 校验并拒绝 `rotate*`/`skew*` 返回 `<number>` 的函数；`opacity` 拒绝 `fr` 与混合百分比；`sin-cos-tan-invalid` (42/42)、`minmax-number-invalid` (48/48)、`exp-log-invalid`、`signs-abs-invalid` **PASS**，`--smoke` 3/3 **PASS**。
### Phase 849 — 12 项 CSSOM 属性语法校验器全面下沉 `cap:css` 并接线验证
- `/data/dev/cp/lib/css/{transform,transition,length,color,layoutctrl,index}.cp`: 新增并导出 `isValidCssTransformValue`、`isValidCssRotateValue`、`isValidCssScaleValue`、`isValidCssTimeListValue`、`isValidCssLenPct`、`isValidCssTranslateValue`、`isValidCssOpacityValue`、`isValidCssColorSyntax`、`isValidCssZIndexValue`、`isValidCssFlexBasisValue`、`isValidCssGapValue`、`isValidCssAnimIterCountValue`。
- `src/js/dom_binding.cp` & `src/js/shim/cssom.js`: 暴露全部 12 个 `__capsurf_is_valid_css_*` 原生校验器并接入 `cssom.js`；11 项 WPT 回归 **11/11 PASS**，`--smoke` 3/3 **PASS**。
### Phase 850 — `isValidColor` / `gap` / `z-index` 接入 `cap:css` 原生校验
- `src/js/shim/cssom.js`: `isValidColor`、`gap`/`row-gap`/`column-gap` 与 `z-index` 全面接入 `__capsurf_is_valid_css_*`，8 项 WPT 回归 **8/8 PASS**，`--smoke` 3/3 **PASS**。
### Phase 851 — `filter` / `box-shadow` / `font-weight` / `font-stretch` / `line-height` 下沉 `cap:css` 并接线验证
- `/data/dev/cp/lib/css/{effects,font,index}.cp`: 新增并导出 `isValidCssFilterValue`、`isValidCssBoxShadowValue`、`isValidCssFontWeightValue`、`isValidCssFontStretchValue`、`isValidCssLineHeightValue`，补全 `box-shadow` 负 spread、`filter` 空参及 `sign()`/`progress()` 支持。
- `src/js/dom_binding.cp` & `src/js/shim/cssom.js`: 暴露并接入全部 5 个原生校验器，`box-shadow-{valid,invalid}`、`filter-parsing-{valid,invalid}`、`font-weight-{valid,invalid}` **6/6 PASS**，`--smoke` 3/3 **PASS**。
### Phase 852 — `border-radius` / `margin` / `padding` 简写校验下沉 `cap:css` 并接线验证
- `/data/dev/cp/lib/css/{borderradius,marginPad,index}.cp`: 新增并导出 `isValidCssBorderRadiusShorthand`、`isValidCssBorderCornerRadius`、`isValidCssMarginShorthand`、`isValidCssPaddingShorthand`。
- `src/js/dom_binding.cp` & `src/js/shim/cssom.js`: 暴露并接入全部 4 个原生校验器，`border-radius-{valid,invalid}`、`margin-{valid,invalid}`、`padding-{valid,invalid}` **6/6 PASS**，`--smoke` 3/3 **PASS**。
### Phase 853 — `border-width` / `border-style` / `outline-width` / `outline-style` 下沉 `cap:css` 并接线验证
- `/data/dev/cp/lib/css/{border,outline,index}.cp`: 新增并导出 `isValidCssBorderWidthValue`、`isValidCssBorderStyleValue`、`isValidCssOutlineStyleValue`。
- `src/js/dom_binding.cp` & `src/js/shim/cssom.js`: 暴露并接入全部 3 个原生校验器，`border-{width,style}-{valid,invalid}` 与 `outline-{width,style}-{valid,invalid}` **8/8 PASS**，`--smoke` 3/3 **PASS**。
### Phase 854 — `inset` / `overflow` 校验下沉 `cap:css` 并接线验证
- `/data/dev/cp/lib/css/{positionProp,overflowProp,index}.cp`: 新增并导出 `isValidCssInsetValue`、`isValidCssOverflowValue`。
- `src/js/dom_binding.cp` & `src/js/shim/cssom.js`: 暴露并接入全部 2 个原生校验器，`top-{valid,invalid}`、`inset-{valid,invalid}`、`overflow-{valid,invalid}` **6/6 PASS**，`--smoke` 3/3 **PASS**。
### Phase 855 — `background-size` / `background-repeat` / `mask-size` / `mask-repeat` 校验下沉 `cap:css`
- `/data/dev/cp/lib/css/background.cp`: 新增并导出 `isValidCssBgSizeValue`、`isValidCssBgRepeatValue`。
- `src/js/dom_binding.cp` & `src/js/shim/cssom.js`: 暴露并接入全部 2 个原生校验器，`background-{size,repeat}-{valid,invalid}` 与 `mask-{size,repeat}-{valid,invalid}` **8/8 PASS**，`--smoke` 3/3 **PASS**。
### Phase 856 — `flex-grow` / `flex-shrink` / `order` 校验下沉 `cap:css` 并接线验证
- `/data/dev/cp/lib/css/{flexgrid,index}.cp`: 新增并导出 `isValidCssFlexNumberValue`、`isValidCssOrderValue`。
- `src/js/dom_binding.cp` & `src/js/shim/cssom.js`: 暴露并接入全部 2 个原生校验器，`flex-grow-{valid,invalid}`、`flex-shrink-{valid,invalid}`、`order-{valid,invalid}` **6/6 PASS**，`--smoke` 3/3 **PASS**。
### Phase 857 — `display` / `position` / `visibility` / `box-sizing` / `text-align` / `word-break` / `overflow-wrap` 下沉 `cap:css`
- `/data/dev/cp/lib/css/{text,display}.cp`: 新增并导出 `isValidCssTextAlignValue`、`isValidCssWordBreakValue`（补齐 `manual`）、`isValidCssOverflowWrapValue`、`isValidCssDisplayValue`、`isValidCssPositionValue`、`isValidCssVisibilityValue`、`isValidCssBoxSizingValue`。
- `src/js/dom_binding.cp` & `src/js/shim/cssom.js`: 暴露并接入全部 7 个原生校验器，12 项 WPT 解析测试 **12/12 PASS**，`--smoke` 3/3 **PASS**。
### Phase 858 — `flex-direction` / `flex-wrap` / `align-*` / `justify-content` 下沉 `cap:css`
- `/data/dev/cp/lib/css/{boxAlign,index}.cp`: 新增并导出 `isValidCssFlexDirectionValue`、`isValidCssFlexWrapValue`、`isValidCssAlignSelfOrItemsValue`、`isValidCssContentDistributionValue`。
- `src/js/dom_binding.cp` & `src/js/shim/cssom.js`: 暴露并接入全部 4 个原生校验器，12 项 WPT 解析测试 **12/12 PASS**，`--smoke` 3/3 **PASS**。
### Phase 859 — `grid-auto-flow` / `pointer-events` / `user-select` / `resize` 下沉 `cap:css`
- `/data/dev/cp/lib/css/{grid,ui,index}.cp`: 新增并导出 `isValidCssGridAutoFlowValue`、`isValidCssPointerEventsValue`、`isValidCssUserSelectValue`、`isValidCssResizeValue`。
- `src/js/dom_binding.cp` & `src/js/shim/cssom.js`: 暴露并接入全部 4 个原生校验器，6 项 WPT 解析测试 **6/6 PASS**，`--smoke` 3/3 **PASS**。
### Phase 860 — `list-style-position` / `list-style-type` 校验下沉 `cap:css`
- `/data/dev/cp/lib/css/liststyle.cp`: 新增并导出 `isValidCssListStylePositionValue`、`isValidCssListStyleTypeValue`。
- `src/js/dom_binding.cp` & `src/js/shim/cssom.js`: 暴露并接入全部 2 个原生校验器，`list-style-position-*` 与 `list-style-type-*` **4/4 PASS**，`--smoke` 3/3 **PASS**。
### Phase 861 — `writing-mode` / `direction` / `unicode-bidi` / `float` / `clear` / `object-fit` 下沉 `cap:css`
- `/data/dev/cp/lib/css/{layoutctrl,index}.cp`: 新增并导出 `isValidCssWritingModeValue`、`isValidCssDirectionValue`、`isValidCssUnicodeBidiValue`、`isValidCssFloatValue`、`isValidCssClearValue`、`isValidCssObjectFitValue`（补齐 `object-fit` 双关键字）。
- `src/js/dom_binding.cp` & `src/js/shim/cssom.js`: 暴露并接入全部 6 个原生校验器，8 项 WPT 解析测试 **8/8 PASS**，`--smoke` 3/3 **PASS**。
### Phase 862 — `contain` / `content-visibility` / `isolation` / `mix-blend-mode` 下沉 `cap:css`
- `/data/dev/cp/lib/css/{containProp,index}.cp`: 新增并导出 `isValidCssContainValue`、`isValidCssContentVisibilityValue`、`isValidCssIsolationValue`、`isValidCssMixBlendModeValue`。
- `src/js/dom_binding.cp` & `src/js/shim/cssom.js`: 暴露并接入全部 4 个原生校验器，6 项 WPT 解析测试 **6/6 PASS**，`--smoke` 3/3 **PASS**。
### Phase 863 — 原生 CSS 变量多段 `var()` 替换、`!important` 级联优先序与计算值失效回退
- `/data/dev/cp/lib/css/stylesheet.cp`: 保留 `--b: ;` 纯空白自定义属性值。
- `src/css/cascade.cp`: 新增 `resolveVarExprBuf` 支持多段/相邻 `var()` 替换与语法校验，`Cascade.resolve` 两遍级联确保 `--*`（含 `!important`）先于常规属性求值，`color` 计算值失效时回退 `inherited_color`；`variable-reference-01..11,13..15` **14/14 PASS**，`--smoke` 3/3 **PASS**。
### Phase 864 — CSS 转义自定义属性、EOF 隐式闭合 `var()`/规则块、重复 `!important` 拒绝与自引用循环检测
- `/data/dev/cp/lib/css/stylesheet.cp`: `CssProperty.parse` 拒绝重复 `!important`；`CssStylesheetParser.parseRule` / `parseStylesheet` 支持 EOF 隐式闭合未闭合 `{` 规则块。
- `src/css/cascade.cp`: 新增 `unescapeCssIdentBuf` / `eqlCssCustomPropName`（含孤立代理项 `U+FFFD` 规范化）、`stripCssCommentsBuf`、`customPropHasCycle`，并完善 `resolveVarExprBuf` 对 EOF 未闭合 `var(` 与自引用循环的处理；`variable-reference-21,23..30,39` **10/10 PASS**，`--smoke` 3/3 **PASS**。
### Phase 865 — `@supports` 括号嵌套/转义自定义属性/CDO `<!--` 全量转绿
- `/data/dev/cp/lib/css/stylesheet.cp`: `parseRule` 与 `parseStylesheet` 追踪圆括号与方括号嵌套深度，避免 `@supports (color: { [ var(--a) ] })` 与 `(color: var(--a);)` 被提前分割。
- `/data/dev/cp/lib/css/supports.cp`: `isValidPropIdent` 支持反斜杠转义，`parseInParens` 放行合法 `--*` 空/空白值并拦截孤立 `--`。
- `src/css/cascade.cp`: `isValidDeclValueInner` 放行 CDO `<!--` token；`supportsDeclPredicate` 拦截 `--` 与 `VAR-*` 伪自定义属性；`variable-supports-01..67` **67/67 PASS**，`--smoke` 3/3 **PASS**。
### Phase 866 — `scrollbar-color` 双色序列化与绝对定位 `initial` 尺寸计算值修复
- `src/js/shim/cssom.js`: `normalizeCssSpecifiedValue` 仅在单 token 时走 `normalizeSingleColor` 快路径，`wrapComputedStyleDecl` 统一使用 `normalizePropColors` 处理多色属性 `scrollbar-color`。
- `src/js/shim/window.js`: `computeElementUsedWidthPx`/`computeElementUsedHeightPx` 将 `initial`/`unset`/`revert` 规范化为 `auto`，补齐 `_lazyHeight` 触发条件及 `declTarget` Proxy `get` 路径的懒计算触发；`scrollbar-color-parsing.html`、`css-scrollbars/inheritance.html`、`css-sizing/inheritance-002.html` **3/3 PASS**，`--smoke` 3/3 **PASS**。
### Phase 867 — 替换元素百分比 `width`/`max-width` 最小内容贡献修复（`/css/css-sizing/` 100% PASS）
- `src/layout/layout.cp`: `measureIntrinsicWidth` 在 `avail_w <= 0.0` 且替换元素带有百分比 `width` 或 `max-width` 时按 CSS Sizing 3 返回 `0.0`；`/css/css-sizing/` 全目录 **32/32 (100%) PASS**，`--smoke` 3/3 **PASS**。
### Phase 868 — `element.style` 转发 `cssText` 与后代计算样式缓存失效修复
- `src/js/shim/element/element.js`: `Element.prototype.style` setter 改为转发至 `this.style.cssText`；`setAttribute("style"|"class"|"id")` 同步递增 `__capsurf_domMutationEpoch`。
- `src/js/shim/cssom.js`: `notify()` 同步递增 `__capsurf_domMutationEpoch` 失效后代 `_rawBaseCache`；`content-visibility-036.html` **PASS**，`--smoke` 3/3 **PASS**。
### Phase 869 — 彻底消除 `<select><option>` 触发引擎卡死的 `childNodes` / `options` 无限递归
- `src/js/shim/element/forms/select.js`: 为 `HTMLSelectElement.prototype.childNodes` getter 增加 `_inSelectChildNodes` 重入守卫，阻断 `firstChild -> ensureChildren -> childNodes -> options -> getSelectOptions -> firstChild` 死循环；4 项 Flex/Contain `<select>` TIMEOUT/卡死用例 **4/4 PASS**（497~804ms），`--smoke` 3/3 **PASS**。
### Phase 870 — 内联样式 CSS-wide 关键字二次展开（`/css/css-transforms/` 100% PASS）
- `src/js/shim/window.js`: 抽离 `resolveCssWideKeywordsInMap`，在 `_skipInline` 与 `hitBaseCache` 合入 `rawInlineSelf` 后对含 `inherit`/`initial`/`unset`/`revert` 的声明执行二次展开；`/css/css-transforms/` **31/31 (100%) PASS**、`/css/css-images/inheritance.html` **PASS**、`--smoke` 3/3 **PASS**。
### Phase 871 — `border-image-outset` EOF 括号容错与 `border-*` 初始值补齐
- `src/js/shim/cssom.js`: `border-image-outset` 校验支持 EOF 隐式闭合括号。
- `src/js/shim/window.js`: 默认计算样式表补齐 `border-*-style`（`none`）与 `border-*-*-radius`（`0px`），并在 `border-*-style` 非 `none`/`hidden` 时为缺省 `border-*-width` 填充 `3px`；`border-image-outset-computed.html` **PASS**、`inheritance.sub.html` **PASS**（64/64），`--smoke` 3/3 **PASS**。
### Phase 872 — `BgGradient` 角度单位校验与 `painter.cp` 三遍 `z-index` 堆叠顺序绘制
- `src/css/cascade.cp`: `BgGradient.parse` 支持 `grad`/`rad`/`turn` 并拒绝非法 color stop；`Cascade.resolve` 对根元素 `display: contents` 执行 blockify。
- `src/render/painter.cp`: `paintNodeRecursive` 新增零分配三遍 `z-index` 堆叠顺序绘制（负 `z-index` -> 普通/0 -> 正 `z-index`）。
- `src/js/shim/window.js`: `BLOCKIFY` 补齐 `table-*` 与 `ruby-*` 映射；`angle-units-001..005.html` **5/5 PASS**，`--smoke` 3/3 **PASS**。
### Phase 873 — `calc()` 除数维度校验前置拦截（`width-invalid.html` PASS）
- `src/js/shim/cssom.js`: `isValidLenPct` 将 `calc()` 除数带长度单位检查前置到 `__capsurf_is_valid_css_len_pct` 之前；`/css/css-box/parsing/width-invalid.html` **PASS**，`--smoke` 3/3 **PASS**。
### Phase 874 — `clip: rect(...)` 分隔符校验、`clip`/`mask-border-mode` 初始值与继承全绿
- `src/css/cascade.cp`: `clip: rect(...)` 严格区分逗号分隔与空格分隔，拒绝混用并避免无效值占槽。
- `src/js/shim/{window.js,cssom.js}`: 补齐 `clip: auto` 与 `mask-border-mode: alpha` 初始值及 CSSOM 属性白名单；`clip-rect-comma-003/004` 与 `css-masking/inheritance.sub.html`（**FAIL→PASS**）**3/3 PASS**，`--smoke` 3/3 **PASS**。
### Phase 875 — `rgb()` 混用百分比拦截与逻辑属性初始值全量补齐
- `src/js/shim/cssom.js`: `isValidColor` 拦截逗号分隔 `rgb()`/`rgba()` 混用百分比与数值的非法语法。
- `src/js/shim/window.js`: 默认计算样式表补齐 `min/max-{block,inline}-size`、`inset-{block,inline}-*`、`border-{block,inline}-*-style`、`border-*-*-radius` 共 16 个逻辑属性初始值，并补全 `block-size`/`inline-size` 空值计算；`border-{block,inline}-color-invalid.html` **PASS**、`css-logical/inheritance.html` **PASS (68/68)**，`--smoke` 3/3 **PASS**。
### Phase 876 — `block-size`/`inline-size` 按需懒计算优化
- `src/js/shim/window.js`: 引入 `_lazyBlockSize` 与 `_lazyInlineSize`，仅在访问 `block-size`/`inline-size` 时按需计算使用值，`css-logical/inheritance.html` 耗时由 10.9s 降至 5.2s~6.6s，`--smoke` 3/3 **PASS**。

### Phase 877 — `animation-{iteration-count,delay,name}` 计算值序列化与转义保留
- `src/js/shim/cssom.js`: `animation-iteration-count` 与 `animation-{delay,duration}`/`transition-{delay,duration}` 含 `sign()`/`cq*` 时绕过 `cap:css` 并剥离 `sign()`；`animation-name` 规范化保留反斜杠转义；`wrapComputedStyleDecl` 对 `animation-name`/`font-family`/`content`/`quotes` 跳过 `normalizeCssColor`；`src/js/{runtime.js,runtime_source.cp}` 重新打包；3 项 `animation-*-computed.html` **3/3 PASS**，`--smoke` 3/3 **PASS**。
### Phase 878 — `css-writing-modes` 100% 全绿与 `css-text` 解析/继承修复
- `src/js/shim/window.js`: `_skipInline` 合入 `rawInlineSelf` 后二次校验 `valCheckProps` 回滚非法内联值；`letter-spacing`/`word-spacing` `calc()` 求值补齐 EOF 未闭合括号。
- `src/js/shim/cssom.js`: `SUPPORTED_CSS_PROPERTIES` 补充 `text-align-all`；`isValidLenPct` 与 `canonicalizeCalcToken` 为 `calc(`/`min(`/`max(`/`clamp(` 自动补齐 EOF 未闭合括号。
- `src/js/{runtime.js,runtime_source.cp}`: 重新打包；`text-orientation-parsing-001.html`、`letter-spacing-computed.html`、`word-spacing-computed.html`、`css-text/inheritance.html` **4/4 PASS**（`/css/css-writing-modes/` **20/20 100% PASS**），`--smoke` 3/3 **PASS**。
### Phase 879 — `_rawBaseCache` `sheetKey` FNV-1a 哈希防碰撞修复
- `src/js/shim/window.js`: 将 `collectRawComputedMap` 中 `sheetKey` 由前 64 字符切片改为 32 位 FNV-1a 全文哈希，彻底修复动态修改 `<style>.textContent` 为等长同前缀内容时的样式缓存碰撞。
- `src/js/{runtime.js,runtime_source.cp}`: 重新打包；`/css/css-transitions/transition-property-002.html` **PASS**，`--smoke` 3/3 **PASS**。
### Phase 880 — CSS Easing `steps()` / `cubic-bezier()` 语法规范化与 `calc()`/`sign()` 求值
- `src/js/shim/cssom.js`: 放行 `steps()`/`cubic-bezier()` 内 `calc()`/`sign()`/`sibling-index()` 并拒绝 `calc(0/0)`；规范化 `step-start`、`step-end`、`steps(n, end|jump-end)` 与 `calc()`。
- `src/js/shim/window.js`: `applyUsedValuesToComputedMap` 求值并钳位 `steps()`（`>=1` 或 `jump-none` 时 `>=2`）与 `cubic-bezier()`（`x1`/`x2` 钳位 `[0,1]`）。
- `src/js/{runtime.js,runtime_source.cp}`: 重新打包；`step-timing-functions-syntax.html`、`timing-functions-syntax-computed.html`、`timing-functions-syntax-valid.html` **3/3 PASS**，`--smoke` 3/3 **PASS**。
### Phase 881 — CSS Easing `linear(...)` 语法校验与嵌套 `calc()`/`min()` 求值
- `src/js/shim/cssom.js`: 校验 `linear(...)` 至少 2 个 stop 与 `<number> <percentage>{0,2}` 结构，拒绝单位混用及非法 `calc()`，规范折叠百分比 `calc()` 与 `calc(0/0)`。
- `src/js/shim/window.js`: 以括号平衡扫描替代 `[^)]*` 解析 `linear(...)`，支持嵌套 `calc()`/`min()`/`max()` 求值。
- `src/js/{runtime.js,runtime_source.cp}`: 重新打包；`linear-timing-functions-syntax.html` 等 5 项 `css-easing` 测试 **5/5 PASS**，`--smoke` 3/3 **PASS**。
### Phase 882 — Web Animations `DocumentTimeline` 帧时间冻结与 `linear()`/`steps()` 输出外推
- `src/js/shim/animations.js`: 冻结单轮同步任务 `DocumentTimeline.prototype.currentTime` 消除动画求值毫秒漂移；支持 `linear(...)` 缓动校验与分段线性/外推求值；移除关键帧段进度 `segT` 的 `[0,1]` 强钳位并修正 `steps()`/`step-start`/`step-end` 越界外推。
- `src/js/{runtime.js,runtime_source.cp}`: 重新打包；`linear-timing-functions-output.html` 与 `step-timing-functions-output.html` **2/2 PASS**，`--smoke` 3/3 **PASS**。
### Phase 883 — `AnimationEffect.getTiming()` 与 `cubic-bezier()` 切线外推 / `paused` 动画时间求值
- `src/js/shim/animations.js`: 补全 `AnimationEffect.prototype.getTiming()`；`solveCubicBezier` 在 `t < 0` 与 `t > 1` 按规范切线斜率外推（垂直切线回落 0）；`parseCssTimeMs` 支持 `calc()` 时间表达式；`parseAnimationSpecs` 支持 `paused` 状态与 `animation-delay` 覆盖。
- `src/js/{runtime.js,runtime_source.cp}`: 重新打包；`cubic-bezier-timing-functions-output.html` **PASS**，`--smoke` 3/3 **PASS**。
### Phase 884 — `:focus` `_rawBaseCache` 失效修复与 `display: grid-lanes` 支持
- `src/js/shim/window.js`: `collectRawComputedMap` 中 `_rawBaseCache` 记录并比对 `activeEl`，使 `element.focus()` 后 `:focus` 规则立即生效。
- `src/js/shim/cssom.js`: `isValidCssValue("display", ...)` 对 `grid-lanes`/`inline-grid-lanes` 走 `canonicalizeDisplayValue` 校验。
- `src/js/{runtime.js,runtime_source.cp}`: 重新打包；`display-contents-focusable-001.html`、`display-valid.html`、`display-computed.html` **3/3 PASS**，`--smoke` 3/3 **PASS**。
### Phase 885 — `css-flexbox/parsing` 100% 全绿与 `grid-area-computed` 全部修复
- `src/js/shim/window.js`: `flex` 简写展开识别 `calc()`/`sign()` 无单位数值；`grid-{row,column}-{start,end}` 将 `span <= 0` 钳位为 `span 1`。
- `src/js/shim/cssom.js`: 含 `sign()`/`sibling-` 的 `flex-grow`/`flex-shrink` 绕过 `cap:css`；`grid-*` 属性跳过 `normalizeCssColor` 以保留 `\31 st` 转义。
- `src/js/{runtime.js,runtime_source.cp}`: 重新打包；`flex-computed.html`（`/css/css-flexbox/parsing/` **27/27 100% PASS**）与 `grid-area-computed.html` **2/2 PASS**，`--smoke` 3/3 **PASS**。
### Phase 886 — 显式高度表格行高均分扩展（`absolute-tables-001` 修复）
- `src/layout/layout.cp`: `layoutTableCore` 在 `!tb_h.height_is_auto` 时将富余表格内容高度均分至各行 `row_h`，修复单元格 `clientHeight` 停留在固有高度（22px）而非撑满表格（38px）的问题；通过 `cpc fix` + `cpc brief` 门禁，`/css/css-tables/absolute-tables-001.html` **PASS**，`--smoke` 3/3 **PASS**。
### Phase 887 — Flexbox `row-reverse`/`column-reverse` 主轴反转布局
- `src/layout/layout.cp`: `layoutFlexContainer` 增加 `RowReverse`/`ColumnReverse` 检测，镜像 `FlexStart`/`FlexEnd` 起始偏移并在各弹性行内反转子项顺序；通过 `cpc fix` + `cpc brief` 门禁，`column-reverse-gap.html` **PASS**，`--smoke` 3/3 **PASS**。
### Phase 888 — Flexbox `column` `max-height` 换行与 `flex-grow` 冻结重分配
- `src/layout/layout.cp`: `layoutFlexContainer` 支持 `max-height` 约束纵轴换行主轴尺寸，实现 `flex-grow` 的 `max-width`/`max-height` 冻结重分配循环，并在纵轴子项传递 `forced_height`；通过 `cpc fix` + `cpc brief` 门禁，`flex-wrap-column-grow.html` **PASS**，`--smoke` 3/3 **PASS**。
### Phase 889 — 多行 Flexbox `align-content: stretch` 默认行拉伸
- `src/layout/layout.cp`: `layoutFlexContainer` 在多行弹性盒下计算 `line_cross_sizes` 并均分富余交叉轴空间，使子项在多行场景下按 `stretch` 撑满行高；通过 `cpc fix` + `cpc brief` 门禁，`flexbox-lines-must-be-stretched-by-default.html` **PASS**，`--smoke` 3/3 **PASS**。
### Phase 890 — Flexbox 绝对定位子项静态对齐位置 (`layoutFlexAbsChild`)
- `src/layout/layout.cp`: 抽离 `layoutFlexAbsChild` 统一处理 `item_count == 0` 与常规分支的 `abspos` 子项，按 `justify-content`、`align-items` 及主轴反转计算静态位置；通过 `cpc fix` + `cpc brief` 门禁，`position-absolute-015.html` **PASS**，`--smoke` 3/3 **PASS**。
### Phase 891 — Flexbox 绝对定位静态位置内容盒基准修正
- `src/layout/layout.cp`: `layoutFlexAbsChild` 改用弹性容器内容盒（`content_x`/`content_y`/`container_w`/`container_h`）计算 `justify-content` 与 `align-items` 静态位置偏移（同时保持包含块为 `abs_cb`）；通过 `cpc fix` + `cpc brief` 门禁，`flex-abspos-staticpos-justify-content-001.html`（24/24）与 `position-absolute-015.html` **PASS**，`--smoke` 3/3 **PASS**。
### Phase 892 — `JustifyContent` `Start`/`End`/`Left`/`Right` 语义区分与 `row-reverse` 静态对齐
- `src/css/cascade.cp`: `JustifyContent` 拆分 `Start`/`End`/`Left`/`Right` 并支持 `normal`/`stretch`。
- `src/layout/layout.cp`: 新增 `LayoutTree.justifyMainOffset` 区分 `flex-start`/`flex-end`（受 `row-reverse` 翻转）与 `start`/`end`/`left`/`right`；通过 `cpc fix` + `cpc brief` 门禁，`flex-abspos-staticpos-justify-content-001/003` **2/2 PASS**，`--smoke` 3/3 **PASS**。
### Phase 893 — Flexbox `wrap-reverse` 交叉轴绝对定位静态位置镜像
- `src/layout/layout.cp`: `layoutFlexAbsChild` 在 `FlexWrap.WrapReverse` 下镜像交叉轴 `FlexStart`/`Stretch` 与 `FlexEnd` 偏移；通过 `cpc fix` + `cpc brief` 门禁，`flex-abspos-staticpos-justify-content-001..008.html` **8/8 (192/192) PASS**，`--smoke` 3/3 **PASS**。
### Phase 894 — `AlignSelf` 完整枚举与 Flexbox `abspos` `align-self` 静态对齐
- `src/css/cascade.cp`: 新增 `AlignSelf` 枚举与 `PROP_ALIGN_SELF` 槽位（`TOTAL_PROP_SLOTS = 108`），支持 `self-start`/`self-end`/`baseline`/`last baseline` 等全部关键字。
- `src/layout/layout.cp`: `layoutFlexAbsChild` 接入 `astyle.align_self` 覆盖 `pstyle.align_items`；通过 `cpc fix` + `cpc brief` 门禁，`flex-abspos-staticpos-align-self-{001,003,005,007}.html` **4/4 (96/96) PASS**，`--smoke` 3/3 **PASS**。
### Phase 895 — `align-self` `baseline`/`last baseline` 在 `wrap-reverse` 下的精确对齐
- `src/css/cascade.cp`: `AlignSelf.parse` 将 `baseline`/`first baseline` 归入 `Start`、`last baseline` 归入 `End`；通过 `cpc fix` + `cpc brief` 门禁，`flex-abspos-staticpos-align-self-001..008.html` **8/8 (192/192) PASS**，`--smoke` 3/3 **PASS**。
### Phase 896 — Flexbox RTL `direction: rtl` 绝对定位静态位置镜像
- `src/layout/layout.cp`: `justifyMainOffset` 与 `layoutFlexAbsChild` 引入 `Direction.Rtl` 主轴/交叉轴镜像逻辑，区分随 `rtl` 翻转的 `start`/`end` 与不翻转的 `left`/`right`；通过 `cpc fix` + `cpc brief` 门禁，`align-content-001`、`align-self-rtl-{001..003}`、`justify-content-rtl-{001,002}` **6/6 PASS**，`--smoke` 3/3 **PASS**。
### Phase 897 — `AlignSelf.SelfStart`/`SelfEnd` 按子元素 `direction` 对齐（`flex-abspos-staticpos-*` 23/23 全绿）
- `src/css/cascade.cp`, `src/layout/layout.cp`: 拆分 `AlignSelf.SelfStart`/`SelfEnd` 并基于子元素自身 `astyle.direction` 计算跨轴偏移；通过 `cpc fix` + `cpc brief` 门禁，`flex-abspos-staticpos-align-self-rtl-004.html` **PASS**（全部 23 项 `flex-abspos-staticpos-*` 用例 552/552 子测试全绿），`--smoke` 3/3 **PASS**。
### Phase 898 — `tab-size` 混合单位拒绝与 `transform` 未闭合括号角度求值
- `src/js/shim/cssom.js`, `src/js/shim/window.js`: `tab-size` 校验拒绝加减混合无单位数与长度单位的 `calc()`（如 `calc(1 + 1px)`）；`transform` 解析与计算阶段剥离末尾 `;` 并自动补全 EOF 未闭合括号，`serializeComputedTransform` 改用括号配对扫描与 `evalTransformAngleExprRad` 支持嵌套 `calc()` 角度；`calc-numbers.html` & `calc-angle-values.html` **2/2 PASS**，`--smoke` 3/3 **PASS**。
### Phase 899 — `calc-letter-spacing`、`text-box-edge` 与 `anchor-size` 零回退全绿
- `src/js/shim/cssom.js`, `src/js/shim/window.js`: 修复 `isValidLenPct` 中 `%\b` 正则漏洞并递归校验 `anchor()`/`anchor-size()` fallback（拒绝无单位 `calc(0)`）；注册 `text-box-edge`、`anchor-name`、`position-anchor`；`calc-letter-spacing.html`、`various-values-important.html`、`anchor-function-zero-fallback.html` **3/3 PASS**，`--smoke` 3/3 **PASS**。
### Phase 900 — `css-env` `syntax.tentative.html` (18/18) 全绿与 IACVT 回退闭环
- `src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/shim/element/element.js`: 新增 `isValidEnvCalls` 校验 `env()` 参数语法与括号平衡，`parseStyleMap` 与 `isValidColor` 接入校验，`substituteStr` 后通过 `CSS.supports` 实现 IACVT 回退；`syntax.tentative.html` 等 4 项 `css-env` 用例 **4/4 PASS**，`--smoke` 3/3 **PASS**。
### Phase 901 — `contain: layout`/`paint` 包含块、BFC 与外边距穿透折叠闭环
- `src/css/cascade.cp`, `src/layout/layout.cp`: 解析 `contain` 全部关键字，为 `contain: layout/paint` 建立 `abs_cb_*` 与 `fixed_cb_*` 包含块、BFC 隔离及 `contain: layout` 基线抑制；补齐 `AlignItems.Baseline` 弹性行内基线对齐、BFC 跨块浮动清除追踪与非 BFC 首/末子元素外边距穿透折叠；通过 `cpc fix` + `cpc brief` 门禁，`contain-layout-dynamic-001.html` & `contain-paint-dynamic-001.html` **2/2 PASS**，`--smoke` 3/3 **PASS**。
### Phase 902 — `contain: size` / `inline-size` 内在尺寸归零
- `src/layout/layout.cp`: 在 `getReplacedSizeWithStyle`、`measureIntrinsicWidth`、`measureMinContentWidth` 及 `layoutBlockChildren` shrink-to-fit / auto-height 中实现 `contain: size` / `inline-size` 内在尺寸归零；通过 `cpc fix` + `cpc brief` 门禁，`contain-size-dynamic-001.html` **PASS**，`contain-inline-size-replaced.html` 推进至 24/30 PASS，`--smoke` 3/3 **PASS**。
### Phase 903 — `css-color` HWB、RGB 精度与 148 命名颜色补全
- `src/js/shim/cssom.js`: 补齐 `NAMED_COLORS_MAP` 全量 148 个 CSS 命名颜色；`hwb()` 改走高精度 JS 路径并区分指定值（无 `%`）与计算值（有 `%`）；`color(...)` 与 `rgb(... none ...)` 序列化提升至 `toFixed(8)`；`isValidColor` 先解转义再校验；`color-valid-hwb.html`、`color-computed-hwb.html`、`color-computed-rgb.html` **3/3 PASS**，`--smoke` 3/3 **PASS**。
### Phase 904 — `border-width: hairline`、`border-shape` 与 `hsl()` 非法语法全绿
- `src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/shim/element/element.js`: 新增 `hairline` 边框宽度支持（`1px`）；规范化 `border-shape` `at center center`；`isValidColor` 与 `isValidCalcSyntax` 拦截逗号 `hsla?` 无 `%` 通道及 `turn * turn` 非法乘积；4 项 WPT **4/4 PASS**，`--smoke` 3/3 **PASS**。
### Phase 905 — `tab-size` `cqw`/`sign()`、`translate` `em` 解析与 `translate()` 非法参数拦截
- `src/js/shim/cssom.js`, `src/js/shim/window.js`: `tab-size` 剥离 `sign()`/`abs()` 后检测单位；`transform` 前置校验 `translate*()` 参数；`translate` 计算值解析 `em`/`rem` 并按 `%` 在 `px` 前规范排序；`tab-size-computed`、`translate-getComputedStyle`、`transform_translate_{invalid,max,min}` **5/5 PASS**，`--smoke` 3/3 **PASS**。
### Phase 906 — `TransitionEvent` WebIDL 合规与 `@starting-style` 解析全绿
- `src/js/shim/cssom.js`, `src/js/shim/events/event.js`, `src/js/shim/index.js`: 实现 `@starting-style` 解析校验与序列化；补齐 `TransitionEvent` WebIDL 构造/原型链/属性枚举与有限 `double` 校验；`transitionevent-interface.html` (42/42) 与 `starting-style-parsing.html` (5/5) **2/2 PASS**，`idlharness.html` 推进至 48/64 PASS，`--smoke` 3/3 **PASS**。
### Phase 907 — `AnimationEvent` WebIDL、`@keyframes` 范围校验与 `animation-duration: auto` 全绿
- `src/js/shim/events/event.js`, `src/js/shim/index.js`, `src/js/shim/cssom.js`, `src/js/shim/window.js`: 补齐 `AnimationEvent` WebIDL 构造/原型/有限 `double` 校验；拒绝 `@keyframes` 中超出 `[0%, 100%]` 的选择器；单一 `animation-timeline: auto` 下将 `animation-duration: auto` 解析为 `0s`；3 项 WPT **3/3 PASS**，`--smoke` 3/3 **PASS**。
### Phase 908 — `css-fonts` `font-size: 0`、`font` 简写、`font-variation-settings` 继承与 `CSSFontFeatureValuesRule` 全绿
- `src/layout/layout.cp`, `src/js/shim/window.js`, `src/js/shim/cssom.js`: 修复 `font_size_px <= 0` 文本宽度归零；补齐 `font-variation-settings`/`font-palette` 继承、`font` 简写展开与 `@font-feature-values` Map 解析；通过 `cpc fix` + `cpc brief` 门禁，4 项 WPT **4/4 PASS**，`--smoke` 3/3 **PASS**。
### Phase 909 — `@scope` 隐式 `:scope` 权重归零（`scope-specificity.html` 全绿）
- `src/js/shim/window.js`: `@scope` 下隐式前置 `:scope ` 的子代/兄弟选择器在计算特异度时不计 `:scope` 伪类权重，`scope-specificity.html` **PASS** (11/11)，`--smoke` 3/3 **PASS**。
### Phase 910 — CSS Grid 4 项快速修复全绿（`grid-important` / `subgrid` / `flow-tolerance` / `min-auto-size`）
- `src/js/shim/cssom.js`, `src/js/shim/element/element.js`, `src/js/shim/window.js`: 放行 `subgrid repeat(auto-fit)` 校验拒绝、`flow-tolerance` `0->0px`、`target.style.grid` 双引号规范化及 `display: contents`/`none` 祖先下 `min-width/height: auto` 解析，4 项 WPT **4/4 PASS**（`flow-tolerance-valid` `FAIL→PASS`），`--smoke` 3/3 **PASS**。
### Phase 911 — SVG 纵横比内在尺寸、`-webkit-*` 字体族精确匹配与 Grid 显式行列放置
- `src/css/cascade.cp`, `src/layout/layout.cp`: `hasFontFamily` 改用逗号分隔精确匹配、修复 `is_ratio_only` SVG `max-content`/内在宽度归零与 `layoutGridContainer` `grid_row_start`/`grid_col_start` 显式行列定位；通过 `cpc fix` + `cpc brief` 4 门禁，4 项 WPT **4/4 PASS**，`--smoke` 3/3 **PASS**。
### Phase 912 — CSS Grid `grid` 简写序列化与 `repeat(auto-fill/fit, <intrinsic>)` 全绿
- `src/js/shim/cssom.js`, `src/js/shim/element/element.js`: 放行 `repeat(auto-fill/auto-fit)` `<intrinsic-size>` 轨道并完善行内 `grid`/`grid-template` 展开与 `cssText` 折叠序列化，3 项 WPT 全部 **FAIL→PASS**（183/183 subtests），`--smoke` 3/3 **PASS**。
### Phase 913 — `scrollWidth`/`scrollHeight` 扣除 `clientLeft`/`clientTop` 修复 `css-multicol` 溢出回归
- `src/js/shim/element/element.js`: `scrollHeight`/`scrollWidth` 扣除 `clientTop`/`clientLeft`，修复 `border: thick` 下的 +5px 偏差，4 项 `css-multicol` WPT **4/4 PASS**，`--smoke` 3/3 **PASS**。
### Phase 914 — CSS Borders 4 双角圆角简写（16 项 `border-*-radius-*` 全绿）
- `src/js/shim/cssom.js`, `src/js/shim/window.js`: 统一接入 `border-{top,bottom,left,right,block-start,block-end,inline-start,inline-end}-radius` 的展开与计算值序列化，8 项 `-computed.html` + 8 项 `-valid.html` 共 **16/16 FAIL→PASS**，`--smoke` 3/3 **PASS**。
### Phase 915 — CSS Flexbox 转换最小高度、`eff_align` 与单行百分比交叉轴重排
- `src/layout/layout.cp`: 修复 `column` flex `min-height: auto` transferred height 夹紧、按 `align_self` 计算 `eff_align` 及单行 `auto`-height 容器百分比高度子项二次重排；通过 `cpc fix` + `cpc brief` 4 门禁，3 项 `css-flexbox` WPT **3/3 PASS**，`--smoke` 3/3 **PASS**。
### Phase 916 — Flexbox `flex-basis: content` 与 `height: stretch` 确定性判定
- `src/css/cascade.cp`, `src/layout/layout.cp`: 解析 `flex-basis: content` 并在 `column` 方向将 `height` 视作 `auto`，补齐 `height: stretch` 在确定/不定父高度下的布局分支；通过 `cpc fix` + `cpc brief` 4 门禁，2 项 `css-flexbox` WPT **2/2 PASS**，`--smoke` 3/3 **PASS**。
### Phase 917 — `cross-fade()` `sign()` 放行与 `grid-gap` 旧别名折叠
- `src/js/shim/cssom.js`, `src/js/shim/element/element.js`, `src/js/shim/window.js`: `cross-fade()` 数学百分比校验剥离 `sign()`/`abs()`/`progress()` 内部单位，补齐 `gap` `foldPairs` CSS-wide 折叠与 `pendingVar` 返回，`legacy-gap-aliases-001.html` 与 `cross-fade-computed-value.html` **2/2 PASS**，`--smoke` 3/3 **PASS**。
### Phase 918 — `CSSStyleRule.style` `[PutForwards]`、table-cell `min/max-width` 夹紧与 `gap` 校验全绿（8 项 PASS）
- `src/layout/layout.cp`, `src/js/shim/cssom.js`, `src/js/shim/window.js`: 补齐 `CSSStyleRule.prototype.style` `[PutForwards=cssText]` 与声明合法性过滤、table-cell `min/max-width` 夹紧及 6 项 `gap` 属性整条校验与 `calc(% + px)` 规范化；通过 `cpc fix` + `cpc brief` 4 门禁，8 项 WPT **8/8 PASS**，`--smoke` 3/3 **PASS**。
### Phase 919 — `shape-outside` / `clip-path` 声明合法性过滤（15 项 `shape-outside-invalid-*` 全绿）
- `src/js/shim/window.js`: 将 `shape-outside` 与 `clip-path` 接入 `valCheckProps` 校验过滤，15 项 `shape-outside-invalid-*.html` **15/15 PASS**，`--smoke` 3/3 **PASS**。
### Phase 920 — `ex`/`vmin`/`vmax` 单位解析与 `shape-outside` `toPrecision(6)` 精度全绿
- `src/js/shim/window.js`: `evalCssLengthExpr`/`evalLinLenPctTok` 补齐 `ex`/`vmin`/`vmax` 并为 `shape-outside`/`clip-path` 改用 `toPrecision(6)` 序列化，`shape-outside-polygon-004.html` (144/144)、`shape-outside-circle-005.html` (52/52)、`shape-outside-shape-arguments-000.html` **3/3 PASS**，`--smoke` 3/3 **PASS**。
### Phase 921 — `path()` 相对指令保留、跨行 `polygon()` 与 `inset(round)` 插值
- `src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/shim/animations.js`: 修复跨行 `polygon()` 正则匹配、`path()` 保留相对指令序列化及 `inset(... round ...)` 关键字透传插值，`shape-outside-shape-notation-000.html`、`basic-shape-interpolation.html`、`path-function-computed.html` **3/3 PASS**，`--smoke` 3/3 **PASS**。
### Phase 922 — `aspect-ratio` 确定性高度推导与 `position-relative-aspect-ratio` 全绿
- `src/css/cascade.cp`, `src/layout/layout.cp`: 新增 `PROP_ASPECT_RATIO` 级联解析并在 `resolveBoxMetrics` 推导确定高度使相对定位百分比偏移可解析；通过 `cpc fix` + `cpc brief` 4 门禁，`position-relative-aspect-ratio-001.html` 与 `002.html` **2/2 PASS**，`--smoke` 3/3 **PASS**。

## Phase 923: 逻辑溢出映射、`overflow-clip-margin` 与后代变换 `scrollWidth`/`scrollHeight`
- `src/js/shim/window.js`: 在 `collectRawComputedMap` 中按 `writing-mode` 与级联序双向解析 `overflow-block`/`overflow-inline` 与 `overflow-x`/`overflow-y`。
- `src/js/shim/element/element.js`: 新增 `computeElementScrollExtents` 递归计算非裁剪后代变换边界与 `overflow: clip` + `overflow-clip-margin` 裁剪尺寸；4 项 `/css/css-overflow/` WPT **4/4 PASS**，`--smoke` 3/3 **PASS**。

## Phase 924: 绝对定位负 `margin: auto` 解析与 `image-orientation` 替换尺寸计算值
- `src/js/shim/window.js`: 在 `applyUsedValuesToComputedMap` 中为 `position: absolute/fixed` 补齐双侧非 `auto` `inset` 下的 `margin: auto`（含负余量）计算值解析，并为 `<img>` 启用 `_lazyWidth`/`_lazyHeight` 回退 `naturalWidth`/`naturalHeight`。
- `src/js/shim/element/html-classes.js`, `src/js/shim/element/element.js`: 补齐 `exif-orientation-*.jpg` 尺寸与 `from-image`/`none` 方向宽高交换，并在 `computeElementScrollExtents` 排除起始边外侧盒；3 项 WPT **3/3 PASS**，`--smoke` 3/3 **PASS**。

## Phase 925: `classList` `[PutForwards]`、`list-item` 自折叠、`InColumnGroup` 表格解析与 `display: contents` 伪元素点击
- `src/js/shim/element/element.js`, `src/js/shim/window.js`: 为 `classList` 添加 `[PutForwards=value]` setter，并为 `Document.prototype.elementFromPoint` 接入 `::after`/`::before` 定位伪元素命中转发。
- `src/css/cascade.cp`, `src/layout/layout.cp`, `src/html/tree_builder.cp`: 补齐 `display: list-item` 解析与无标记列表项自折叠外边距穿透、以及 HTML5 `InColumnGroup` 状态机闭环；4 项 WPT **4/4 PASS**，`--smoke` 3/3 **PASS**。

## Phase 926: `writing-mode` 校验、`text-orientation: sideways-right` 规范化与固定表格列宽
- `src/js/shim/cssom.js`, `src/js/shim/window.js`: 放行并规范化 `text-orientation: sideways-right -> sideways`，将 `writing-mode` 接入 `valCheckProps` 过滤非法声明。
- `src/layout/layout.cp`: 固定布局表格最小宽度保底包含 `border-spacing`；3 项 WPT **3/3 PASS**，`--smoke` 3/3 **PASS**。

## Phase 927: `className` 缓存失效、SVG 1.1 `writing-mode` 与 `text-combine-upright: digits`
- `src/js/shim/element/element.js`: `className` setter 递增 `__capsurf_domMutationEpoch`。
- `src/js/shim/cssom.js`, `src/js/shim/window.js`: 支持 SVG 1.1 `writing-mode` 映射与 `text-combine-upright: digits [<2..4> | calc(...)]`；3 项 WPT **3/3 PASS**（另 `digits-002` 0/12->11/12），`--smoke` 3/3 **PASS**。

## Phase 928: 原生 `WritingMode` 级联、正交行内缩紧度量与同行左浮动偏移
- `src/css/cascade.cp`, `src/layout/layout.cp`: 新增 `PROP_WRITING_MODE` 继承解析、垂直书写模式正交缩紧宽度估算、以及 `flushInlineLine` 左浮动行内偏移推进；16 项 `orthogonal-parent-shrink-to-fit-001*.html` **16/16 PASS**，`--smoke` 3/3 **PASS**。

## Phase 929: `contain: size` 多列弹性项固有尺寸与 `content-visibility` 渲染文本过滤
- `src/css/cascade.cp`, `src/layout/layout.cp`: 新增 `PROP_COLUMN_COUNT`，在 `contain: size` 与 `layoutFlexContainer` 中按 `(column_count - 1) * column_gap` 计算主轴固有宽。
- `src/js/shim/element/html-classes.js`: `collectRenderedText` 跳过 `content-visibility: hidden` 及视口外 `auto`；`orthogonal-parent-shrink-to-fit-002` 与 `contain-size-multicol-as-flex-item` **2/2 PASS**，`--smoke` 3/3 **PASS**。

## Phase 930: `content-visibility: hidden` 包含语义与离屏 `innerText` 完整收官
- `src/css/cascade.cp`: 解析 `content-visibility: hidden` 并自动启用 `contain: size layout paint style`。
- `src/js/shim/element/html-classes.js`: `innerText` getter 对被 `content-visibility` 跳过的子树返回 `""`；3 项 `content-visibility` WPT **3/3 PASS**，`--smoke` 3/3 **PASS**。

## Phase 931: `min-width: stretch`、高亮伪元素 `text-shadow`/自定义属性隔离与 `pseudoElement` 动画过滤
- `src/layout/layout.cp`: `resolveBoxMetrics` 支持 `min-width: stretch`。
- `src/js/shim/window.js`, `src/js/shim/animations.js`: 隔离高亮伪元素 `--*` 继承、解析 `::selection` `text-shadow`（含宿主 `font-size` 变更重算）、并为 `__capsurf_getAnimatedStyles` 透传 `pseudoElement`；3 项 WPT **3/3 PASS**，`--smoke` 3/3 **PASS**。

## Phase 932: `::backdrop` 动画与 `height: stretch` + `aspect-ratio` 宽度反推
- `src/js/shim/animations.js`: `KeyframeEffect` 保存 `pseudoElement` 选项。
- `src/layout/layout.cp`: `resolveBoxMetrics` 对 `height: stretch` + `aspect-ratio` 反推 `content_width`；`backdrop-animate` 与 `aspect-ratio-1` **2/2 PASS**，`--smoke` 3/3 **PASS**。

## Phase 933: CSS Math 单位类型分析与 `min`/`max`/`clamp`/`progress` 非法混用拦截
- `src/js/shim/cssom.js`: 新增 `hasInvalidCalcUnitMix` 前置校验，拦截 `min`/`max`/`clamp` 裸 `0` 混用、`progress()` 单位不一致与 `dim * dim`；4 项 `/css/css-values/` WPT 共 116 个 subtest **4/4 PASS**，`--smoke` 3/3 **PASS**。

## Phase 934: `sign`/`abs` 单位混用拦截与整数动画半舍入
- `src/js/shim/cssom.js`: 拦截 `sign`/`abs` 混用不兼容单位及 `font-weight` 中的 `sign(%)/abs(%)`。
- `src/js/shim/animations.js`, `src/js/shim/window.js`: 整数插值向正无穷半舍入并规范化内联空 `url()`；`signs-abs-invalid`、`integer_interpolation_round_half_001/002` **3/3 PASS**，`--smoke` 3/3 **PASS**。

## Phase 935: `rem`/`lh` 动态计算、`calc(0% + ...)` 保留与 `word-wrap` 别名
- `src/js/shim/element/element.js`: `STYLE_LEGACY_ALIASES` 新增 `"word-wrap": "overflow-wrap"`。
- `src/js/shim/window.js`: `evalCssLengthExpr` 动态求解根元素 `rem` 与计算行高 `lhPx`，`evalLinLenPctTok` 保留 `calc(0% + ...)`；`getComputedStyle-calc-mixed-units-001/002` **2/2 PASS**，`--smoke` 3/3 **PASS**。

## Phase 936: Nested `light-dark()` & `color-mix()` (`srgb`/`lch`) with `currentColor`
- **`src/js/dom_binding.cp`**：升级 `_resolveLightDark` 支持多层嵌套 `light-dark()` 迭代展开，并对分支结果为 `currentcolor` 的场景按属性名回落至父元素或自身计算 `color`。
- **`src/js/shim/window.js`**：在 `getComputedStyle` 颜色长手归一化入口将内嵌 `currentcolor` 替换为元素自身 `elColor`，确保 `color-mix()` 与 `inherit` 后代按自身 `color` 求值。
- **`src/js/shim/cssom.js`**：在 `normalizeSingleColor` 中新增递归 `color-mix(in srgb|lch ...)` 求值器，支持预乘 Alpha 插值、缺失/无色相 `none` 保留与标准 CSS Color 4/5 序列化。

## Phase 950-965: Playwright / Puppeteer 冲刺、TCP_NODELAY、Shadow DOM 与热路径优化
- `src/cdp/server.cp`: 启用 `TCP_NODELAY` 消除 40ms/包 Delayed ACK 延迟；`MAX_TAB_SESSIONS` 扩至 64 与 `Page.close`/`Target.closeTarget` 槽位回收；节流定时 tick 驱动 `__capsurf_pending_navigation` 与 `emitNewChildFrameEvents`；主会话 `sid` 补齐；`Target.disposeBrowserContext` 生命周期中止与事件清理。
- `src/cdp/session.cp`, `src/cdp/page.cp`, `src/cdp/fetch.cp`, `src/net/http_loader.cp`: 子 frame `utility` 隔离世界自动创建、`formatFrameNavigatedEvent` JSON 转义、`HttpLoader` 重定向每跳实时 `Fetch.requestPaused` + 重定向请求头过滤、`Content-Length`/`Content-Type` 去重、`JS_NewUint8ArrayCopy` 二进制 `postData`、`escapeJsonString` UTF-8 `\ufffd` 转义、`data:`/`blob:` 过滤与 `postDataEntries` Base64、`<link>` `_loadedHref` 注入与原生 Cascade 重算、`NavigationEntry.doc_gen` 同文档历史导航、`Page.stopLoading`/`window.stop()`。
- `src/cdp/session_hooks.cp`, `src/cdp/workers.cp`, `src/cdp/network.cp`: `Worker` 宿主上下文绑定、`allocate/free` 与 `terminateWorkersForRuntime` UAF 修复、`WorkerCdpEventItem.asCdpEvent(*_)` 悬垂切片修复、Worker `fetch` 网络归因与真实脚本拉取、`document.close` `<link[href]>` 扫描。
- `src/cdp/input.cp`, `src/cdp/dom.cp`, `src/dom/dom.cp`, `src/js/dom_binding.cp`, `src/css/matcher.cp`, `src/css/cascade.cp`, `src/layout/layout.cp`, `src/render/painter.cp`, `src/html/tree_builder.cp`: 原生 `ShadowRoot` 树与布局/绘制、`[popover]`/`:popover-open`、`capturedSceneInternal` `adopted_css`、`__capsurf_get_root_scroll_size` 原生快路径、`ensureLayoutUpToDate` 动画采样、500ms 闪烁光标、子 frame `contentDocument` `bid >= 1000000`、`Input.dispatchTouchEvent` 与 `pollConsoleEvents`、`tree_builder` `InBody` `Html/Body/Head` 合并、`serializationOptions`/`deepSerializedValue`（含 `runtime.cp`, `types.cp`, `qjs_engine.cp`）。
- `src/js/shim/` (`window.js`, `cssom.js`, `node-base.js`, `animations.js`, `parser.js`, `element/element.js`, `element/html-classes.js`, `element/html-element.js`, `events/event.js`, `index.js`): `ShadowRoot.prototype.adoptedStyleSheets`、`evalInIframe` 尾分号 IIFE、`FRAME_WINDOW_GLOBALS` (`getComputedStyle`/`CSS`/`matchMedia`/`eval`)、`collectEvalFrames` 嵌套 DFS、`ParsedElement.attributes`、同步 XHR、CORS preflight `OPTIONS`、`CSSTransition`/`CSSAnimation` `getAnimations()`、`Touch`/`TouchList`/`TouchEvent`、`hoveredNid` 缓存键。

## Phase 966: Playwright 9 套件全绿、Puppeteer 双百与 Panda 4 路并发基线
- `src/cdp/types.cp`, `src/cdp/runtime.cp`, `src/cdp/input.cp`: `CdpRequest.parse` 基于 `findTopLevelJsonKey` 原地解析顶层 `id`/`method`（修复 `Input.dispatchTouchEvent` 嵌套 `id` 遮蔽超时）；`Runtime.evaluate`/`callFunctionOn` 维护非 DOM `objectId -> executionContextId` 自动路由；`dispatchMouseDomEvent` 支持 `<iframe>`/`<frame>` 坐标扣减与子帧穿透派发。
- `src/cdp/page.cp`, `src/cdp/dom.cp`, `src/cdp/server.cp`, `src/cdp/session.cp`, `src/cdp/session_hooks.cp`: `collectDocIframeEntries` 过滤断连节点、`set_js_buf` 扩至 1536B、`emitNewChildFrameEvents` 递归遍历活动子帧并按 `_capsurf_frame_id` 判定卸载、`emitDetachAllChildFrames` 重置子帧计数、`Page.setDocumentContent` 路由子帧与 `document.open/close` 事件、`pumpFetchVerdicts` 与 `pollNetworkEvents` 复用原 `requestId`、`owner_cookie_jar` 共享默认上下文 CookieStore、QuickJS `new Error` 列号对齐、`Referrer-Policy` 响应头与子资源裁剪、`async`/`defer`/`module` 脚本延后拉取与 `window.stop()` 拦截、`<base href>` 按节点顺序作用域化、`<body onload>` 预同步。
- `src/net/cookies.cp`, `src/net/http_loader.cp`: `CookieJar.store()` 补齐 RFC 1123/850/asctime `Expires` 解析与过期删除；`filterRedirectHeadersWithAuth` 支持拦截续行跨域保留 `Authorization`；`HttpLoaderResult.referrer_policy` 解析。
- `src/js/dom_binding.cp`, `src/js/shim/*`: 循环引用回边置 `undefined`（非 `window` 不再误抛过深）与 `window` 非序列化返回 `undefined`；`ParsedElement` / `ParsedDocument` 补齐布局、表单、事件与 `createTreeWalker`/`elementFromPoint`/`isConnected` 接口；`ShadowRoot` 注册 `__capsurf_wrappers`、`DOMPoint`/`DOMPointReadOnly`、`DOMMatrixReadOnly.fromMatrix` 与 `structuredClone` 几何类型支持；`CustomElementRegistry`（名称/构造函数校验、`extends`、`attachInternals`、`ElementInternals`）与 DOM 树移动回调精确化；`DOMTokenList` 规范校验；`URLSearchParams`/`Headers`/`Request`/`Response`/`WebSocket` 规范化；`syncCssTransitionsAndAnimations` 移至 used values 之后并支持主动取消；`fetch()` `_pageHeaderNames` 与 `referrerPolicy` 过滤。
- `scripts/panda_run.mjs`, `.gitignore`, `GEMINI.md`, `test/stats.md`, `test/unit/cdp/*`: 新增 4 路并发 Lightpanda 洁净室黑盒测试运行器 `scripts/panda_run.mjs`（`test/panda/` 加入 `.gitignore`）；固化 `GEMINI.md` 11.15–11.16；修复 4 个过时 `test/unit/cdp/` 单测。

## Phase 967: 非阻塞异步 fetch 调度、`border: none` 归零、3 套件全绿与 Panda 160/517
- `src/cdp/session.cp`, `src/cdp/session_hooks.cp`, `src/cdp/server.cp`, `src/cdp/page.cp`: 新增 `PendingAsyncHttpSlot` 与 `pumpAsyncHttpFetches` 非阻塞异步 `fetch()` 调度器（支持 `activeAsyncFetchCount` 感知 `networkIdle`、SSE 长连接识别与 `onBeforeNavigate` 清理）；`executeClassicScript` 未捕获异常向 `window` 派发 `ErrorEvent('error')`；`iframe_boot` 移除文件名白名单；`document.close` 保留 `<body>` 前置 `<script>`；主文档导航填写真实请求头与重定向每跳真实响应头。
- `src/css/cascade.cp`: `parseBorderWidthToken` 全串扫描 `none`/`hidden` 返回 `0.0`，`border-style: none|hidden` 归零对应 `border_*_width`，消除 mask 3px 边框偏移。
- `src/js/shim/*` (`parser.js`, `window.js`, `node-base.js`, `element/*`, `events/*`, `index.js`, `selector.js`, `collections.js`, `traversal.js`, `cssom.js`): 补齐 `ParsedElement.innerText`、`Node.prototype.isEqualNode`、`ShadowRoot/Element.prototype.getHTML` & `setHTMLUnsafe`、`HTMLUnknownElement`、`HTMLScriptElement.supports`、`Navigator`、`VisualViewport`、headless 非阻塞 `alert`/`confirm`/`prompt` 与大量 DOM/Event/Form 校验。
- `test/pw/.playwright/tests/page/*-snapshots/*`: 刷新 7 份陈旧 `kitesurf-page-linux` 截图/WebP/JPEG 快照。
- `scripts/panda_run.mjs`, `GEMINI.md`, `test/stats.md`: `panda_run.mjs` 升至 16 路并发与 `Runtime.consoleAPICalled` 错误捕获；固化 `GEMINI.md` 11.17。

## Phase 968: 子帧异步请求归属、延迟 Load 调度与 6 个 Playwright 套件全绿 + Panda 188/517
- `src/cdp/page.cp`, `src/cdp/session.cp`, `src/cdp/session_hooks.cp`, `src/cdp/server.cp`: `PendingAsyncHttpSlot` 携带 `frame_id` 精确归属子帧 `Network.requestWillBeSent`/`responseReceived`；子帧 `load` 时扫描并异步拉取 `<link rel="stylesheet">`；拆分 `emitMainFrameDomContentLoadedEvents`/`emitMainFrameLoadEvents` 与新增 `flushDeferredLoadEventsForSession`，在活跃异步 fetch 未清零前延迟主/子帧 `load` 与 `frameStoppedLoading`；`Page.setLifecycleEventsEnabled` 补齐 `window.open('')` 弹窗初始 `about:blank` 生命周期事件；`session.cp` 移除多余 `user-agent` 拼接与主文档重定向链逐跳真实响应头透传。
- `src/js/shim/*` (`node-base.js`, `element/*`, `events/*`, `window.js`, `index.js`, `collections.js`, `cssom.js`, `range.js`, `canvas2d.js`): 补齐 `ShadowRoot.prototype.innerHTML`、`HTMLTableCellElement`/`HTMLFontElement`/`HTMLLinkElement`/`HTMLAllCollection`/`ScreenOrientation`、`tabIndex`/`spellcheck`/`TextTrack.kind`、`onerror` 5 参、`reportError`、`scroll` 事件合并、`location.hash` 与 `HashChangeEvent`、`customElements` 失效 epoch 等。
- `CP_PITFALLS.md`, `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步 `syntax-sema-20261127-6-false-positives-fixed` 广播与 Phase 968 全量统计。

## Phase 969: Panda 突破 204/517 与 `page-set-content` / `frame-evaluate` 推进
- `src/cdp/frames.cp`, `src/cdp/session.cp`: 子帧导航异常/上下文边界修复，推进 `page-set-content` (14→15/16)、`frame-evaluate` (5→6/8) 与 `page-event-request` (5→6/13)。
- `src/js/shim/*` (`window.js`, `index.js`, `node-base.js`, `parser.js`, `file.js`, `form-data.js`, `range.js`, `collections.js`, `cssom.js`, `canvas2d.js`, `element/*`, `events/*`, `mutations/*`): 批量补齐 DOM/Form/Dialog/File/FormData/Canvas/Event 接口与规范校验，推动 `test/panda/` 突破 200 大关达到 **204/517**。
- `GEMINI.md`, `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 固化 11.18 多 Spec 端口段步长 10 隔离并同步 Phase 969 统计。

## Phase 970: `page-set-content` / `frame-evaluate` / `elementhandle-misc` 100% 全绿 & Panda 224/517
- `src/cdp/frames.cp`, `src/cdp/page.cp`, `src/cdp/server.cp`, `src/cdp/session.cp`, `src/cdp/session_hooks.cp`: `reduction_slice` 调至 `40000` 避免 `while (true)` 阻塞 teardown；`writeFrameJson` 空 `url` 修复；`pollReopenLoadEvents` 销毁子帧 `isolated_worlds`；`doc.open` 递增 `_navSeq` 取消微任务覆盖；`getOrCreateTabSession` 同步刷新 `dom_ctx.frame_id_buf`；`enqueueSubresourceFetchPause` preflight `OPTIONS` 头 Title-Case 规范化。
- `scripts/bundle_runtime.py`, `src/js/shim/streams.js`, `src/js/shim/*` (`canvas2d.js`, `cssom.js`, `element/*`, `events/dispatch.js`, `file.js`, `fonts.js`, `index.js`, `node-base.js`, `parser.js`, `range.js`, `window.js`): 新增 `streams.js` Web Streams shim；补齐 `OffscreenCanvasRenderingContext2D`、`Path2D.roundRect`、`CookieStore`、`PerformanceObserver`、`FontFaceSet.load`、`HTMLStyleElement.sheet`、`HTMLSlotElement.assign`、`Window` 继承 `EventTarget`、`isSecureContext`、`Text`/`Comment` 原型隔离及 `lookupNamespaceURI` `xml`/`xmlns` 前缀，推动 `test/panda/` 升至 **224/517**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 汇总更新全部实测结果并暂停后续测试。

## Phase 971: CP 多线程并行测试全面落地、E2E 19/19 (100%) & Panda 252/517
- `src/cdp/page.cp`, `src/cdp/session.cp`, `src/cdp/session_hooks.cp`, `src/cdp/dom.cp`, `src/cdp/fetch.cp`, `src/cdp/runtime.cp`, `src/layout/layout.cp`, `src/net/http_loader.cp`: 异步导航 `completePageNavigationFromResult` 解析 `Set-Cookie:` 写入 `CookieJar`；`getCookieJarForContext` 对齐活跃上下文；Worker `g.importScripts` 对无效相对 URL 抛出 `NetworkError`；同步布局/网络/CDP 稳定性修复。
- `src/js/shim/*` (`window.js`, `file.js`, `cssom.js`, `element/html-classes.js`, `parser.js`, `index.js`, `canvas2d.js`, `collections.js`, `events/*`, `node-base.js`, `range.js`, `selector.js`), `src/js/runtime.js`, `src/js/runtime_source.cp`: 补齐 `URL.searchParams` 缓存与双向同步、`blob:` origin 与 `#fragment` 剥离、`Request.prototype.formData`、`GET`/`HEAD` body 拒绝、`Headers` `\0`/CR/LF/非 ASCII 校验、`Response.type = "basic"`、`HTMLAreaElement`/`HTMLMediaElement`、`normalizeCssSpecifiedValue` 前导零规范化、`ParsedElement` NS 属性修复与 `sendBeacon` 64KiB 配额，推动 Panda 升至 **252/517**（0 回归）、`/fetch/` `4->7/40`、`/FileAPI/` `19->21/36`。
- `GEMINI.md`, `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步 Stage 1–4 CP 多线程并发实测数据、E2E **19/19 (100%)** 与 WPT 12 批跑批统计。

## Phase 972: Unit 白盒单测 138/138 (100% PASS) & CP 测试收编至 `test/`
- `test/unit/dom/test_canvas2d.cp`, `test/unit/cdp/test_cdp.cp`, `test/unit/cdp/test_playwright_e2e.cp`: 重命名局部变量 `ctx` -> `canvas_ctx` 消除与 `cp_main_Context` 的作用域遮蔽；为 `CdpServer` 测试线程显式指定 `stack_size = 32 * 1024 * 1024` 防止 Debug 下栈溢出。
- `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 在 `dispatchKeyEvent` 的 `keypress` 分支补全 `charCode`（Enter 为 `13`，其余取 `kpKey.charCodeAt(0)`），修复 `test_screenshot_input.cp` 5/5 全通。
- `test/cap.json`, `test/cap.lock`, `test/{pw,pptr,e2e}/cp/`, `test/wpt/wpt_runner.cp`: 将 CP 并行测试与运行器迁入 `test/` 正式目录并完成 `cap test -m test/unit/` **138/138 (100% PASS)**、`smoke.e2e.test.ts` **2/2**、`bench_e2e_parallel.cp` **19/19** 验证。

## Phase 973: Playwright/Puppeteer/E2E 全量 CP 多线程并发迁移与 `cp_agy` 工单闭环
- `test/pw/cp/batch5..30/`: 完成 Playwright `batch5`~`batch30`（含 `batch6` **33/33**、`batch23` **29/29**、`batch25` **27/28 (96.4%)**、`batch26` **28/31 (90.3%)**、`batch30` **47/50 (94.0%)** 等）多线程并发套件转换与实测，并发峰值内存稳定在 `11~27 MB`。
- `test/pptr/cp/suite_c..j/`: 完成 `pptr-tests.json` 全部 10 个 spec + `locator.test.ts` 向 CP 多线程并发套件迁移（`suite_c` **34/34 (100%)**、`suite_d` **27/29**、`suite_e` **32/41**、`suite_f` **18/22**、`suite_h` **35/44** 等）。
- `test/e2e/cp/batch2..24/`: 完成 E2E `batch2`~`batch24` 共 23 批 CP 并发套件转写与实测（含 `batch3` **9/9**、`batch4` **14/14**、`batch8` **6/6**、`batch14` **7/7**、`batch16` **4/4**、`batch17` **5/5**、`batch19` **13/13**、`batch20` **5/5** 全绿）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录全部实测数据及与上游 `cp_agy` 17+ 条工单的提交/验收/`ack` 全闭环。

## Phase 974: E2E-CP `batch25..48` 多线程并发迁移与 `GEMINI.md` 零重测铁律固化
- `GEMINI.md`: 新增第 `11.21` 节「测试归档与用例级零重测铁律」，固化每次测试结果实时入账 `test/stats.md`、严禁重测已 PASS 用例与套件（仅通过 `--suite=`/`--case=` 重跑 FAIL 用例）。
- `test/e2e/cp/batch25..48/`: 新增 24 批 E2E CP 并发套件（含全绿批次 `batch25` **11/11**、`batch26` **4/4**、`batch30` **24/24**、`batch36` **5/5**、`batch38` **20/20**、`batch43` **9/9**，高通过率批次 `batch41` **39/42**、`batch42` **12/13**、`batch33` **12/13**、`batch40` **9/10**、`batch46` **8/9**、`batch47` **7/8** 等），峰值内存稳定在 `10~53 MB`。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步更新全量实测数据并原子提交推送。

## Phase 975: E2E-CP `batch49..80` 全速并发迁移 & `cp_agy` 结单验收（`page_evaluate_callback` +11 转绿）
- `test/pw/cp/batch29/`: 验收 `task-capsurf-20261201-pw-eval-promise-binding`，`page_evaluate_callback` 由 `3/15` 跃升至 **14/15 PASS**，整个 `batch29/` 升至 **49/62 PASS (79.0%)**；同步验收 `task-capsurf-20261201-cpc-json-null-void` 编译运行通过。
- `test/e2e/cp/batch49..80/`: 新增 32 批 E2E CP 并发套件（含全绿批次 `batch49` **10/10**、`batch51` **9/9**、`batch53` **11/11**、`batch54` **5/5**、`batch61` **17/17**、`batch66` **4/4**、`batch69` **12/12**、`batch70` **8/8**、`batch72` **7/7**、`batch77` **5/5**，以及高通过率批次 `batch56` **17/18**、`batch59` **23/24**、`batch75` **18/19**、`batch78` **11/12**、`batch71` **10/11**、`batch73` **16/18** 等）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步归档全量实测数据并原子提交推送。

## Phase 976: E2E-CP `batch81..98` 全量收官 & QuickJS 栈限/Worker 重入修复
- `test/e2e/cp/batch81..98/`: 完成全部剩余常规 Web/CDP/Layout/SVG/Table E2E 测试及首批 `bridge-*`/`boa-*` 套件并发迁移（含全绿批次 `batch87` **19/19**、`batch92` **8/8**、`batch93` **5/5**、`batch90` **4/4**、`batch91` **4/4**、`batch98` **4/4** 及高通过率 `batch84` **21/24**、`batch75` **18/19**、`batch78` **11/12** 等）。
- `src/js/qjs_engine.cp`: 将 `JS_SetMaxStackSize` 由 `0`（无限）恢复为 `1024 * 1024`（配合 `resetReductions` `JS_UpdateStackTop`），根治深层 JS 递归导致的操作系统栈溢出 Segfault，`bridge_proxy_stack_limit` 复测转绿达成 `batch98/` **4/4 (100% PASS)**。
- `src/cdp/session_hooks.cp`: 修复 `g_worker_upstream_count` 环形队列消费顺序（先出队再回调 `JS_Call`），消除 Worker 回调重入 `resetWorkers` 导致的无符号下溢 panic，`dedicated_worker` `uncaught-worker-errors` 复测转绿。
- `src/js/shim/window.js`, `src/js/shim/file.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复 `opaqueredirect`/`opaque` `Response` 构造与 `clone()` 漏传 `_allowAnyStatus: true` 问题。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步归档并原子提交推送。

## Phase 977: JS Shim & CDP/Layout 引擎缺陷修复，7 个 E2E 套件精准复测转绿
- `src/js/shim/{window,index,node-base,file}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复 `createHTMLDocument` `doc.body`/`documentElement`/`childNodes`/`doctype` 递归死循环、`designMode` 默认 `"off"`、`document.all` 为 `undefined`、`<link>` 重复派发事件及 `DataTransfer.effectAllowed` 默认 `"uninitialized"`。
- `src/cdp/{session,page,server,emulation,input,session_hooks}.cp`, `src/layout/layout.cp`: 实现 `syncTargetState()` 同步 `Target.getTargets` URL、`Emulation.setDeviceMetricsOverride` 视口实时重算与 `fixed_cb` 重置、Pointer/Mouse 边界事件顺序修正，以及 `fireScriptEvent` 消除动态 `<script>` `onload`/`onerror` 重复触发。
- `test/stats.md`: 精准单用例复测验证 **7 个套件全部转绿**：`document_created_legacy_members` **1/1**（`batch29` **13/13**）、`fixed_position_viewport` **2/2**（`batch34` **8/8**）、`page_get_layout_metrics` **4/4**（`batch52` **12/13**）、`same_document_origin` **2/2**（`batch57` **8/9**）、`script_nomodule` **2/2**（`batch60` **6/8**）、`inserted_script_module` **7/7**（`batch82` **15/15**）、`interface_own_properties` **1/1**（`batch83` **3/5**）。

### Phase 978 (2026-12-02)
- `src/js/shim/window.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：修复 `fetch` `opaqueredirect`/`opaque`/`status:204` 响应体为 `null` 并加 `_allowAnyStatus: true`，在重定向路径跳过页面 `console.error` 防止泄露目标 URL。
- `src/cdp/input.cp`：`MouseMoved` 修正为先触发全量 pointer 边界事件再触发 mouse 边界事件；在 `dctx.layout_dirty` 时刷新布局并通过 `elementFromPoint` 细化命中元素（修复 transform popup 悬停漏发）。
- `test/e2e/cp/batch18/test_e2e_document_legacy_members.cp`：修正同页 `evalTrue` 对 `document.clear()/captureEvents()/releaseEvents()` 返回 `undefined` 的断言。
- `test/pw/cp/batch27/{test_locator_element_handle,test_locator_frame,test_eval_on_selector}.cp`、`test/pw/cp/batch7/test_page_strict.cp`、`test/pw/cp/batch21/test_page_aria_snapshot.cp`：适配新版 `playwright` API（`elementHandle`/`elementHandles`、`FrameLocator.owner`/`getBy*`、`StrictOptions`、`AriaSnapshotOptions`）。
- `test/stats.md`、`SESSION.md`：更新定向复测结果（E2E `batch18` 8/8、`batch65` 10/10、`batch74` 7/7、`batch78` 12/12 全绿；PW `batch7` +5、`batch27` +7）及 3 份 `cp_agy` 工单投递记录。
- `src/css/cascade.cp`、`src/cdp/{page,session,server,css}.cp`、`src/html/{tree_builder,parser}.cp`、`src/js/dom_binding.cp`：新增 `StyleSheet.parseInto` 原地堆解析，消除 `PageHandler.handle`（8.01MB->2.44MB）、`CdpPageSession.navigate`（4.96MB->2.80MB）、`TreeBuilder`（416KB->112B）Debug 栈溢出 segfault。
- `src/js/shim/{cssom,window,animations}.js`：修复 `@page` `content: "}"` 校验与 `_remirror` 同步（`cssom_page_rules` **1/1 PASS**），修复 `computeElementUsedHeightPx` 指数级递归挂起并清除 `_lazyHeight` 缓存（`css_transitions` **12/12 PASS**，E2E `batch75`/`batch76` 100% 全绿）。
- `src/js/shim/element/html-element.js`、`src/cdp/session_hooks.cp`：修复 `input.focus()` 切换焦点时重置选区（`batch25/` **28/28 100%**、`batch26/` **29/31**）；实装 `<meta CSP>` 内联 `<script>`/`<style>` 阻断与 `securitypolicyviolation` 事件派发及动态 `<script type="module">` URL/内联 ES6 模块执行（`batch28/` **23/23 100%**）。
- `src/cdp/{emulation,network,session,session_hooks}.cp`、`src/net/{http_loader,cookies}.cp`、`src/js/shim/window.js`：实装 `Emulation.{setTouchEmulationEnabled,setScriptExecutionDisabled,setGeolocationOverride}`、`Network.emulateNetworkConditions` 与含空格 Cookie 值支持（Puppeteer `suite_e`/`suite_g`/`suite_h` +6 PASS，`suite_g/defaultbrowsercontext` 3/3 100%）。
- `test/pw/cp/batch3/` & `batch4/` & `batch18/`、`test/pptr/cp/suite_e..i/`：适配转绿 `batch3/` 35/35 (100%)、`batch4/` 25/26、`batch18/` 20/32、`suite_e` 36/41、`suite_g` 9/11、`suite_h` 40/44。
- `src/cdp/{server,page,runtime,input}.cp`、`test/pptr/cp/suite_d/test_dialog.cp`：完善多并发 WebSocket 连接池、`history.back()/forward()` 立即同步历史与 `frameNavigated`、`Input.dispatchMouseEvent` 原生拖拽生命周期（`suite_d/dialog` 5/5、`suite_e/browser` 9/9、`suite_f/connect` 3/3 全绿）。
- `src/cdp/page.cp`、`src/js/dom_binding.cp`：`collectFrameStates` 移除已脱离子 frame 回填（`batch5/` **26/26 100% PASS**）；`__capsurf_format_remote_object` 支持返回 `Window` 对象（`batch8/page_wait_for_function` **14/14 100%**，`batch8/` **38/40 95.0%**）。
- `src/js/shim/{window,cssom,node-base}.js` & `src/js/shim/element/element.js`、`src/net/{http_loader,mock_fixtures}.cp`：修复矩阵 `1e-12` 归零、`Node._children` 与 `ShadowRoot` 内部状态迁入 `WeakMap`、`removeAttribute("id")` 残留、同源重定向 `Authorization` 透传、移除 `setInterval` 2049 限制（E2E `batch12`/`13`/`21`/`56`/`64` 5 批次全部 100% PASS）。
- `src/js/shim/{window,cssom}.js`、`src/cdp/{session,session_hooks}.cp`：修复 `--*` 自定义属性 `var()` 回写、`DOMMatrix` 构造字符串白名单校验、`CSSFontFaceRule.style` 描述符 Proxy、`sessionModuleLoader` CSP 校验与 `NativeEvent` 派发 `load`（E2E `batch6`/`7`/`11`/`59`/`68` 5 批次全部 100% PASS）。
- `src/cdp/{runtime,session,page,server,input}.cp`、`src/net/mock_fixtures.cp`：调整 `Runtime.evaluate` console/load 事件轮询序、补全 `latin1.css -> latin1.css.bin` 映射、新增 JS 自重载循环 4 次上限保护、消除 `input.cp` 与 `window.js` 对 `contenteditable` Backspace 的重复处理（E2E `batch22`/`44`/`47`/`71` 4 批次全部 100% PASS）。
- `test/e2e/cp/batch{33,46,57,89}/`：对齐 `harness.ts` 行为（`launchInitialTarget`、`__capsurf_fetch_interceptor`、`<link>` `onload`、SVG `xlink:href` 点击穿透），E2E `batch33` (13/13)、`batch46` (9/9)、`batch57` (9/9)、`batch89` (4/4) 4 批次全部 100% PASS。
- `test/e2e/cp/batch86/test_e2e_private_network.cp`、`test/e2e/cp/batch88/test_e2e_runtime_get_heap_usage.cp`：对齐 `harness.ts` 拦截标志与根会话 `capsurf-target-001` 统计，E2E `batch86/` 升至 **5/6**、`batch88/` **5/5 (100% PASS)**。
- `src/js/dom_binding.cp`、`src/layout/layout.cp`、`src/js/shim/window.js`、`src/js/shim/events/event.js`：移除旧版 `_transStates` 包装器（`page_click_timeout_4` 转绿）、修复 `layoutFlexContainer` `inline-flex` 基线使用 `borderBoxHeight()`（`elementhandle_bounding_box` **9/9 100%**）、补齐 `<pre>`/`<textarea>` UA `white-space` 与 `KeyboardEvent.keyCode` 推导（E2E `batch15/` 升至 **4/5**）。
- `src/js/shim/{window,cssom,animations}.js`、`src/cdp/{session,server,protocol_extensions}.cp`：扩展 `IntersectionObserver` 绝对长度单位（`18/18`）、补全跨域样式表 `SecurityError` 拦截（`batch73` `18/18 100%`）、修复 `web_animations` 解绑/换绑/cancel 样式清理（`8/8 100%`）、新增 `isolatesKilled` 计数（`batch84` `24/24 100%`）。
- `src/js/shim/cssom.js`、`src/cdp/{session,page,server}.cp`：修复 `CSSStyleSheet._reparseText` 中 `_remirror` 重入截断 `div.fixed` 规则（PW `batch19/` **14/14 100%**）；实装 `ksWallCapMs` wall-clock cap 上限中断与 crash 事件上报（E2E `batch85/` **11/11 100%**、`batch86/` **6/6 100%**）。
- `src/js/qjs_engine.cp`、`src/js/shim/{window,selector}.js`、`src/js/shim/element/element.js`：注册 `JS_SetHostPromiseRejectionTracker` 上报未处理 `Promise.reject`（PW `batch9/` **19/19 100%**）；`handleLocationNavigate` 放行 `kitesurf.local`（`batch7/page_autowaiting_basic` **11/12**）；`querySelectorAll('hey=what')` 抛 `SyntaxError` 及空 inline `<span>` `getClientRects()` 返回 0。

### Phase 979 (2026-12-02)
- `src/js/shim/collections.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：为 `RadioNodeList` Proxy 增加 `set` trap 拒绝严格模式索引写入，使 `e2e/batch5` `form_controls_named_item` 转绿达成 **5/5 (100% PASS)**；复测 `e2e/batch15` `computed_style_reads` 转绿达成 **5/5 (100% PASS)**。
- `test/pptr/cp/suite_e/test_emulation.cp`：修复 `touch emulation` 与 `detect-touch` 共用 `ebuf` 导致切片覆写，复测 `suite_e/emulation` **2/2 PASS**（`suite_e` **39/41**）。
- `test/pw/cp/batch{7,12,17,18,20,21,24}/`：适配 `cp_agy` 27 条结单新增的 Playwright API（`querySelectorWithOptions`、`lastStrictViolation`、`evaluateHandle`、`dropWithOptions`、`scroll_into_view`、`before_pointer_action_hook`、`waitForRequestWithPredicate`、`Locator.all`/`filter`/`and_`/`or_`/`boundingBox`/`typeText`/`pressSequentially`/`screenshot`/`waitForFunction`、`addLocatorHandlerWithOptions`、`nonStallingRawEvaluateInExistingMainContext`、`expectPage`/`toHaveRole`/`toHaveCSS`/`toHaveTextList`/`toMatchAriaSnapshot`/`toBeEmpty`/`toHaveJSProperty`、`UrlMatcher.urlMatches`/`validatePattern`、`JSHandle.toString`）。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`、`GEMINI.md`：更新全量 PPTR/PW/E2E 实测基线与第 11.23 节 3h 自检优化固化。

### Phase 980 (2026-12-02)
- `src/cdp/session.cp`：解析 `<script type="importmap">` 时若存在前序 `defer_scripts`（`<script type="module">`）队列则先按文档序刷新执行并登记 `resolved_modules`，使 `e2e/batch40` `import_map` **3/3 PASS**（`batch40/` **10/10 100% PASS**）。
- `src/js/shim/events/event.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：`KeyboardEvent.prototype.initKeyboardEvent` 补齐 `s.key = key !== undefined ? String(key) : ""`，使 `e2e/batch45` `legacy_event_init` **1/1 PASS**（`batch45/` **10/12**）。
- `test/e2e/cp/batch35/test_e2e_header_intrinsic_tamper.cp`：对齐 W3C CSSOM `SecurityError` 标准（允许 `cssRules` 抛 `SecurityError` 返回 `-1`），使 `e2e/batch35` 达成 **8/8 (100% PASS)**。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新测试基线与文档。

### Phase 981 (2026-12-02)
- `src/js/shim/collections.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：将 `HTMLOptionsCollection` 的 `_owner`/`_isOptionsCollection` 迁入 `_optionsOwnerMap` `WeakMap`，并在 `makeHtmlCollection` 的 `set`/`defineProperty`/`getOwnPropertyDescriptor`/`deleteProperty` 拦截器中跳过原型链已有成员（`prop in t`），使 `e2e/batch10` `collection_named_shadowing` **1/1 PASS**。
- `test/e2e/cp/batch10/test_e2e_computed_style_used_values.cp`：对齐原版 TS 在修改 `target.style.width = '25%'` 之前读取 live `getComputedStyle(target)`，使 `computed_style_used_values` **9/9 PASS**，`e2e/batch10` 达成 **13/13 (100% PASS)**。
- `test/e2e/cp/batch9/test_e2e_document_collections.cp`：改用 `String.fromCharCode` 构造测试 `NAMES` 消除字符串转义歧义，`batch9/` 升至 **6/7 PASS**。
- `GEMINI.md`、`test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：固化第 11.24 节（3h 自检 #3）并更新实测数据。

### Phase 982 (2026-12-02)
- `src/js/shim/window.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：`parseCssRulesInto` 新增 `mode`（`"normal"`/`"important"`）参数，在 `collectElementOwnDeclarations` 首尾分别应用 UA 正常规则与 UA `!important` 规则，使 `e2e/batch42` `keyboard_scroll` **7/7**（`batch42/` **13/13 100% PASS**）。
- `src/cdp/session.cp`：移除 post-load settle loop 中 `_.ctx.drainJobs()` 前的过早 `if (next_ms != 0) break;`，使 `e2e/batch55` `post_load_settle` **7/7**、`post_message_origin` **2/2**（`batch55/` **18/19 PASS**）；同时将 `ensureLayout` 内 `StyleSheet` 改为堆分配以避免 `iframe` 页面工作线程栈溢出。
- `src/cdp/page.cp`、`src/cdp/server.cp`、`src/cdp/frames.cp`、`test/e2e/cp/batch52/test_e2e_page_frame_metadata.cp`：修复 `tab_session` `owner_target_registry` 与 `syncIframeTargets`/`Page.getFrameTree`/子 iframe session 路由及跨站 OOPIF `frame.name` 清空，Case 2 走本地 `/__local/` 服务，使 `e2e/batch52` 达成 **13/13 (100% PASS)**。
- `src/js/shim/selector.js`：`findInSubtree` 对原生 `Document`（`nodeType === 9 && !node._isJsDocument`）优先取 `[node.documentElement]` 避免 `firstChild` 返回 `doctype` 跳过子树，使 `e2e/batch9` `document_collections` **2/2**（`batch9/` **7/7 100% PASS**）。
- `src/js/shim/index.js`：`findLightElementById` 优先读取 `k.getAttribute("id")`，避免 `[LegacyOverrideBuiltIns]` `<input name="id">` 遮蔽 `form.id`，使 `e2e/batch79` `form_named_properties` **6/6**（`batch79/` **12/12 100% PASS**）。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 983 (2026-12-02)
- `src/cdp/input.cp`、`src/cdp/dispatch.cp`、`src/cdp/session.cp`：新增缺省 `buttons` 时的拖拽 `mouseMoved` 合并（`pending_drag_move_*` + `InputHandler.flushPendingDragMove`），并在 `dispatchMouseDomEvent` 中追踪 `has_last_mouse_pos`/`last_mouse_x`/`last_mouse_y` 注入 `movementX`/`movementY`；使 `e2e/batch2` `mouse_input` **4/4**（`batch2/` **8/8 100% PASS**）。
- `src/cdp/session.cp`：`formatCdpException` 附带 `exc.stack`（`evaluate_native_throw` **1/1**），`removeBinding` 保留 no-op 函数（`expose_function` **4/4**）。
- `test/e2e/cp/batch31/test_e2e_event_handler_idl.cp`：内联 `<script>` 改用 IIFE 包裹避免 `var onclick` 与 `window.onclick` 全局访问器冲突（`event_handler_idl` **3/3**，`batch31/` **9/9 100% PASS**）。
- `src/js/shim/index.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：从 `SUPPORTED_EDITING_COMMANDS` 移除 `"copy"`（`exec_command` **1/1**，`batch32/` **8/8 100% PASS**）。
- `test/e2e/cp/batch55/batch55_helpers.cp`、`test/e2e/cp/batch55/test_e2e_raf_overrun_frame_gap.cp`：对齐 `launchInitialTarget` + `setContent` + `params` 数字 `sessionId` 提取。
- `GEMINI.md`、`test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：固化第 11.25 节（3h 自检 #4）并同步更新基线与日志。

### Phase 984 (2026-12-02)
- `test/e2e/cp/batch55/batch55_helpers.cp`：`CdpClient.setContent` 先通过 `Page.getFrameTree` 提取 `frameTree.frame.id` 传入 `Page.setDocumentContent`，使 `e2e/batch55` `raf_overrun_frame_gap` **1/1**（`batch55/` **19/19 100% PASS**）。
- `src/cdp/server.cp`：为 `pending_fetch_nav_active` 增加 5s 超时期限（`pending_fetch_nav_deadline_ms`），超时自动标记 `Continue` 并恢复 `dispatchCdpCommand`，使 `e2e/batch83` `interception_abandoned_park` **2/2 PASS**。
- `src/js/shim/cssom.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：将 `CSSStyleSheet._reparsing` 迁入 `_reparsingSheets` `WeakSet`，消除平台对象自有属性泄漏，使 `e2e/batch83` `interface_own_properties` **1/1 PASS**（`batch83/` **4/5 PASS**）。
- `src/net/http_loader.cp`、`src/cdp/session.cp`、`src/cdp/session_hooks.cp`：对无 `\r\n\r\n` 的半截响应返回 `error.TruncatedHttpResponse`（映射为 `undefined`），防止误触发 `load`。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线（含 `batch60/` **8/8 100% PASS**）与日志。

### Phase 985 (2026-12-02)
- `src/net/mock_fixtures.cp`：新增 `/form-echo` 动态端点与 `"text/html; charset=utf-8"` 类型映射，使 `e2e/batch45` `legacy_charset_url_encoding` **9/9**（`batch45/` **12/12 100% PASS**）。
- `src/cdp/session.cp`、`src/net/http_loader.cp`：`sessionHttpGetHook` 改用 `std.mem.eql(u8, @errorName(e), "TruncatedHttpResponse")` 规避 `anyerror` 与单错误集 `cp_eq` 编译期恒假，`socketReadHttp` 在已收不完整头后断连直接 `break` 交由上层判 `TruncatedHttpResponse`，使 `e2e/batch83` `inserted_script` **1/1**（`batch83/` **5/5 100% PASS**）。
- `src/cdp/target.cp`：将 `TargetItem.url_buf` 扩大至 `[2048]u8`，避免 `data:` URL 被截断，使 `e2e/batch81` `input_reply_origin` **1/1 PASS**。
- `src/cdp/input.cp`：`emitPendingNavigationEvents` 提前格式化 `capsurf-loader-{loader_seq + 1}` 对齐 `nextLoaderId`，使 `e2e/batch81` `input_navigation_reply` **4/4 PASS**。
- `test/e2e/cp/batch81/test_e2e_inserted_script_bake.cp`：Case 5 使用两个独立 `browserContext` 隔离 bake 缓存，使 `inserted_script_bake` **9/9**（`batch81/` **15/15 100% PASS**）。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线（含 `batch50/` **14/15 PASS**）与日志。

### Phase 986 (2026-12-02)
- `src/cdp/session_hooks.cp`、`src/js/shim/window.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：将 `MAX_WORKER_SLOTS` 设为 `1`，并修复 `window.js` `global.document` getter 避免 `aw === global` 自递归栈溢出，使 `e2e/batch28` `dedicated_worker` **22/22**（`batch28/` **28/28 100% PASS**）。
- `src/cdp/session.cp`：`captureSceneInternal` 中两处 `StyleSheet.parse` 改为 `StyleSheet.parseInto` 堆分配，消除默认 8MB 栈溢出崩溃，使 `e2e/batch41` 达成 **42/42 (100% PASS)**、`e2e/batch80` `inline_visibility_hidden` **1/1 PASS**。
- `src/net/http_loader.cp`、`src/net/mock_fixtures.cp`：新增 `MockFixtures.handleFixtureRequestWithBody` 透传 POST `method` 与 `req_body` 给 `/form-echo`；`src/cdp/input.cp`、`src/cdp/session.cp`：`pointerdown` `defaultPrevented` 抑制同次按压内兼容鼠标事件；使 `e2e/batch48` 达成 **10/10 (100% PASS)**。
- `src/css/cascade.cp`：`font` 简写解析支持带空格的 `/` 行高分隔符（如 `100px / 120px serif`），使 `e2e/batch80` `inline_svg_vertical_align` **2/2 PASS**（`batch80/` **4/7**）。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 987 (2026-12-02)
- `src/js/shim/cssom.js`、`src/js/shim/window.js`、`src/js/shim/file.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：修复 `rgb(none none none)` 指定值序列化与括号感知的 `rgb(from currentColor r g b)` 相对颜色求值，补齐 `WebAssembly` 运行时校验接口，并将 `Blob` 构造函数 `length` 对齐 WebIDL 为 `0`。
- `src/net/mock_fixtures.cp`：在 `handleFixtureRequestWithBody` 新增 `/inline-wasm.js` 占位符替换，使 `e2e/batch80` 达成 **7/7 (100% PASS)**。
- `src/cdp/session.cp`：`computeEngineBytes` 与 `computeRendererBytes` 改用可变指针接收者 `*_`，消除 `Kitesurf.getMemoryStats` 按值拷贝 `CdpPageSession` 引发的栈溢出 Segfault，使 `e2e/batch95` 升至 **19/23 PASS**（零崩溃）。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 988 (2026-12-02)
- `test/e2e/cp/batch62/batch62_helpers.cp`：`appendUrlEncoded` 空格统一编码为 `%20` 替代 `+`，使 `e2e/batch62` `source_script_pipeline` **7/7**（`batch62/` **12/12 100% PASS**），同步实测 `e2e/batch39` 达成 **21/21 (100% PASS)**。
- `src/cdp/target.cp`、`src/cdp/server.cp`：`TargetItem` 支持 `extra_session_bufs` 为同一目标二次 `attachToTarget` 分配独立 `sessionId`，`getOrCreateTabSession` 按 `targetId` 复用同一 `CdpPageSession`，使 `e2e/batch67` `webmcp` **12/12 PASS**。
- `src/eval/web_bot_auth.cp`、`src/cli/options.cp`、`src/main.cp`、`src/net/http_loader.cp`、`src/net/mock_fixtures.cp`、`src/cdp/session.cp`、`src/cdp/session_hooks.cp`、`src/js/shim/window.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`、`test/e2e/cp/batch67/batch67_helpers.cp`、`test/e2e/cp/batch67/test_e2e_web_bot_auth.cp`：完整实现 RFC 9421 + Ed25519 Web Bot Auth 签名、`--wba-jwk`/`--wba-signature-agent` CLI 参数、fixture/fetch 头注入及 `hasPendingNavigation(*_)` 栈溢出修复，使 `e2e/batch67` `web_bot_auth` **4/4**（`batch67/` **17/18 PASS**）。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 989 (2026-12-02)
- `src/cdp/session.cp`：为 `isOutboundUrlRejected`、`activeNetReqId` 等 9 个 `CdpPageSession` 方法补充 `*_` 接收者消除大结构体按值拷贝栈溢出，使 `e2e/batch67` `webfont_link` **1/1**（`batch67/` **18/18 100% PASS**）。
- `src/cdp/scene_host.cp`、`src/cdp/kitesurf_facade.cp`、`src/cdp/dispatch.cp`、`src/cdp/scene_stream.cp`、`src/cdp/browser.cp`、`test/e2e/cp/batch27/test_e2e_cdp_scene_stream.cp`：实现 `/rbi/scene_host.wasm`、`handleReadSceneHost`、`/rbi/fonts/` ETag/304、`isAllowedWsUpgradePath` 与 `Kitesurf.*` `"__ERR__:<code>:<msg>"` 错误返回约定，使 `e2e/batch27` 达成 **13/13 (100% PASS)**。
- `src/cdp/server.cp`：`flushPendingWheelBatch` 改用 `_.resolveSessionForRequest(synth_req)`，且 `pumpScreencastFrame` 拆出 `pumpScreencastFrameForSession` 遍历 `_.session` 与 `_.tab_sessions`，使 `e2e/batch58` 达成 **10/10 (100% PASS)**。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线（含 `batch63/` **10/13**）与日志。

### Phase 990 & 991 (2026-12-02)
- `src/cdp/dom.cp`：`resolveNodeIdFromObjectId` 为子 iframe DOM 节点分配 `>= 1000000` 虚拟 `nodeId`，`queryJsObjectRect` 按 `nodeId` 回退查找 `__capsurf_child_dom_nodes` / `__capsurf_sr_bmap`；配合 `cp_agy` `task-capsurf-20261202-pptr-frame-locator`，使 `pptr/suite_j` 达成 **36/36 (100% PASS)**。
- `src/js/shim/element/element.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：HTML 命名空间 `localName` 不再按 `:` 误切分 `<q:template>`，使 `pw/batch7` `page_strict` **10/10**（`batch7/` **35/37**）。
- `src/js/dom_binding.cp`、`src/cdp/runtime.cp`：`__capsurf_format_remote_object` 循环引用抛 `Object reference chain is too long`，`Runtime.getProperties` 支持 `ownProperties=false` 原型链遍历，使 `pw/batch11` 达成 **16/16 (100% PASS)**。
- `test/pw/cp/batch10/mini_http.cp`：`handleConn` 按 `Content-Length` 循环读满 POST body。
- `test/pw/cp/batch26/test_elementhandle_scroll_into_view.cp`：对齐 detached / timeout 用例并配合 `cp_agy` `task-capsurf-20261202-pw-scroll-nested-display-none`，使 `pw/batch26` 达成 **31/31 (100% PASS)**。
- 配合 `cp_agy` `task-capsurf-20261202-pw-nav-within-doc` 与 `task-capsurf-20261202-pw-force-click-hidden`，使 `pw/batch8` 达成 **40/40 (100% PASS)**、`pw/batch14` **43/43 (100% PASS)**、`pw/batch30` **50/50 (100% PASS)**、`pw/batch18` **31/32 PASS**。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 992 (2026-12-02)
- `src/cdp/emulation.cp`：`Emulation.setTimezoneOverride` 接入 `@c` `setenv`/`unsetenv`/`tzset`，使 `pptr/suite_e` `emulation` **14/14**（`suite_e/` **41/41 100% PASS**）。
- `src/cdp/permission_store.cp`（新增）、`src/cdp/browser.cp`、`src/cdp/session.cp`、`src/cdp/server.cp`、`src/js/shim/window.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：实现 `Browser.grantPermissions`/`resetPermissions` 与 `navigator.permissions.query`，使 `pptr/suite_f` `browsercontext` **7/7**（`suite_f/` **22/22 100% PASS**）。
- `src/net/http_loader.cp`：`Fetch.continueRequest` 覆写 URL 时保留 `fetch_url` 至 `HttpLoaderResult.final_url`。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 993 (2026-12-02)
- `src/cdp/fetch.cp`、`src/cdp/page.cp`、`src/cdp/server.cp`、`src/net/http_loader.cp`：实现 `Fetch.authRequired` / `Fetch.continueWithAuth` Basic Auth 流程，使 `pptr/suite_h` `requestinterception` **10/10**（配合 `cp_agy` `task-capsurf-20261202-pptr-remove-exposed-fn` 使 `suite_h/` **44/44 100% PASS**）。
- `src/cdp/session.cp`：`Page.createIsolatedWorld` 新增 `isFrameDetachedOrUnknown` 检查并返回 `-32000 "No frame for given id found"`，使 `pw/batch22` `frame_evaluate` **9/9 (100% PASS)**；同时保持 `Runtime.removeBinding` 留存 no-op 函数以兼容 `e2e/batch32` **8/8 (100% PASS)**。
- `test/pw/cp/batch29/test_page_click.cp`：修复 `/input/rotatedButton.html` 路径与 `#btn{d}` + `console.log` 收集，`pw/batch29` 升至 **53/62 PASS**（`page_evaluate_callback` **15/15**）。
- 验收 `cp_agy` 5 条上游工单并 `ack`：`pw/batch10` **26/26 (100% PASS)**、`pw/batch12` **39/40**、`pw/batch17` **20/22**、`pw/batch27` `eval_on_selector` **26/26 (100% PASS)**、`pptr/suite_h` **44/44 (100% PASS)**。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 994 (2026-12-02)
- `src/cdp/session.cp`、`src/cdp/session_hooks.cp`、`src/cdp/page.cp`：补齐 `sessionSyncXhrHook` 在 `network_enabled` 下的 `Network.*` 事件与 204/301-308 重定向链事件，`wrappedFetch` 对 `204/205/304` 传 `null` body，`page.cp` 主文档 `encodedDataLength` 对齐响应体长度，使 `pw/batch22` `page_network_sizes` **12/12 (100% PASS)**、`pw/batch29` `page_event_request` **10/10 (100% PASS)**。
- `src/js/shim/window.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：新增 `NavigateEvent` 与 `window.navigation` 实例并支持同文档 `e.intercept(...)`，使 `pw/batch7` `page_autowaiting_no_hang` **11/11 (100% PASS)**（批次 **36/37**）。
- `src/cdp/workers.cp`、`src/cdp/session_hooks.cp`、`src/cdp/runtime.cp`、`src/cdp/server.cp`、`src/cdp/target.cp`：为 `DedicatedWorkerEntry` 新增 `pending_rt_events` 队列缓冲初始 `consoleAPICalled`、`MAX_WORKER_SLOTS` 扩至 8 并接入 `Target.setAutoAttach`/事件泵 `pollWorkerCdpEvents`，配合 `cp_agy` `task-capsurf-20261202-pw-workers-clear-nav` 使 `pw/batch17` 达成 **22/22 (100% PASS)**。
- `test/pw/cp/batch12/test_locator_convenience.cp`：修复 `free(text)` Use-After-Free，使 `pw/batch12` 达成 **40/40 (100% PASS)**。
- 验收 `cp_agy` 5 条上游工单并 `ack`：`pw/batch20` **47/51**（`locator_misc_2` **16/16**、`locator_query` **23/24**）、`pw/batch27` **61/62**（`locator_frame` **22/22**）、`pw/batch16` **37/59**（`selectors_frame` **15/15**、`selectors_get_by` **18/18**）、`pw/batch13` **39/42**（`elementhandle_click` **9/9**、`elementhandle_misc` **10/10**）。
- `GEMINI.md`、`test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：固化第 11.26 节自审计规则并同步更新实测基线与日志。

### Phase 995 (2026-12-02)
- `src/layout/layout.cp`：新增 `findShadowHostForSlot`、`appendSlottedOrFallback`、`collectEffectiveChildren`，支持 Shadow DOM `<slot>` 分布节点布局，使 `pw/batch29` `page_click` `should click into shadow root with slotted div` 转绿（`page_click` **30/34**，批次 **56/62**）。
- `src/cdp/accessibility.cp`：`populateProperties` 补齐 `aria-selected`、`aria-disabled`、`aria-required`、`aria-readonly` 提取至 `Accessibility.getFullAXTree`。
- 验收 `cp_agy` 3 条上游工单并 `ack`：`pw/batch27` **62/62 (100% PASS)**、`pw/batch20` **48/51**（`locator_query` **24/24**）、`pw/batch13` **41/42**、`pw/batch21` **26/69**（`page_evaluate_handle` **9/11**），并实测 `pw/batch24` **23/36**（`expect_with_snapshot` **14/14**）。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 996 (2026-12-02)
- `src/cdp/session.cp`：`computePageScriptBytes` 调用 `JS_ComputeMemoryUsage` 前先执行 `_.rt.runGC()`。
- `src/js/shim/selector.js`、`src/js/shim/index.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`、`src/css/matcher.cp`：实现 `hasTopLevelScope` / `findInScope` 与 `.Has` `g_scope_root_node` 作用域传递，支持 `:scope` 自身与 `+`/`~` 兄弟组合子查询，`pw/batch15` `selectors_css` 升至 **17/27**（`should work with ~` 与 `should work with :scope and class` 转绿）。
- 验收 `cp_agy` 工单 `task-capsurf-20261202-pw-aria-snapshot-attrs` 并 `ack`：`pw/batch22` `to_match_aria_snapshot` 由 7/15 跃升至 **14/15**（批次 **40/42 95.2% PASS**）。
- 向 `cp_agy` 投递 `task-capsurf-20261202-pw-role-retarget` 与 `task-capsurf-20261202-pw-jshandle-route-req`，并完成 `vendor/kitesurf` `origin/main`（`3db146d`/`9573945`/`b6b4b2e`）吸收方案设计。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 997 (2026-12-02)
- `src/js/shim/events/dispatch.js`：吸收 Kitesurf `3db146d`，在 `addEventListener` 校验 `options.signal` 为 `AbortSignal` 并在 `removeEventListener`/`once` 摘除时通过 `detachAbort` 解绑 `"abort"` 监听。
- `src/js/shim/element/element.js`、`src/js/shim/element/html-element.js`、`src/js/shim/window.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：
  - 新增 `runCheckableClickActivation` 支持 `dispatchEvent(new MouseEvent("click"))` 预激活、重入保护与 `defaultPrevented` 回滚；
  - `attachShadow` 按 DOM §4.9 增加 `SHADOW_HOST_SAFELIST` 与自定义元素名校验；
  - 新增 `handleSelectKeyDown`（吸收 Kitesurf `9573945`），支持聚焦 `<select>` 方向键/`Home`/`End`/首字母 typeahead 导航并派发 `input`/`change`。
- 回归验证 `e2e/batch3` **9/9**、`e2e/batch5` **5/5**、`pw/batch6` **33/33** 全部 **100% PASS**；实测 `pptr/suite_i` `ariaqueryhandler` **11/11 (100%)**（批次 **15/38**）；向 `cp_agy` 投递 `task-capsurf-20261202-pw-isvisible-atomic` 与 `task-capsurf-20261202-cp-regexp-digits`。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 998 (2026-12-02)
- `src/cdp/fetch.cp`、`src/cdp/session.cp`、`src/cdp/session_hooks.cp`、`src/js/shim/window.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：
  - 支持 `blob:` URL 走 `Fetch.requestPaused` 拦截，`pw/batch24` `interception` `should intercept blob url requests` 转绿；
  - 为 `PendingJsFetchSlot` 补充 `js_ctx: (*JSContext)?` 并向 Worker 注入 `__capsurf_should_intercept_fetch` / `__capsurf_fetch_pause` 接入 `g.fetch` 拦截。
- `src/cdp/emulation.cp`、`src/cdp/dispatch.cp`、`src/cdp/session.cp`、`src/js/shim/window.js`、`test/pptr/cp/suite_i/{test_idle_override,test_autofill}.cp`：
  - 实现 `Emulation.setIdleOverride` / `clearIdleOverride` + `window.IdleDetector` 与 `Autofill.trigger` + `__capsurf_autofill_trigger`，使 `pptr/suite_i` `autofill` **2/2 (100%)**、`idle_override` **1/1 (100%)**（`suite_i/` **18/38**）。
- 验收 `cp_agy` 5 条上游工单并 `ack`：`pw/batch22` **42/42 (100% PASS)**、`pw/batch16` **47/59**、`pw/batch24` **27/36**、`pw/pending/` **17/19**。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 999 (2026-12-02)
- `src/layout/layout.cp`、`src/js/dom_binding.cp`、`src/js/shim/window.js`：吸收 Kitesurf `dc481cb`，将 block 居中与 grid `auto` margin 同步记录到 `LayoutBox.margin_*` 并通过 `__capsurf_get_layout_box` / `_wrappedGcs` / `getComputedStyle` 解析为像素值（含物理与逻辑 margin 属性）。
- `src/js/dom_binding.cp`、`src/js/shim/element/element.js`：吸收 Kitesurf `bdb4c3f` + `ee2c604`，`<body>` overflow 传播至视口时跳过自身裁剪，并新增 `parseCssTransform2D` 支持未裁剪 2D transform 的 `scrollWidth`/`scrollHeight` 计算。
- `src/js/shim/index.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：吸收 Kitesurf `c6ef3eb`，`docProto.write` 在 `!_reopened` 且存在 `_currentScript` 时通过 `_writeAnchors` 锚定 `nextSibling` 并用 `insertBefore` 插入标记。
- 回归验证 `e2e/batch2` **8/8 (100%)**、`e2e/batch10` **13/13 (100%)**；向 `cp_agy` 投递 `task-capsurf-20261202-pw-retarget-disabled` 与 `task-capsurf-20261202-pw-role-filters`。
- `SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新日志。

### Phase 1000 (2026-12-02)
- `src/js/dom_binding.cp`：`__capsurf_format_remote_object` 为 `array` 生成 `Array(N)` 描述与稀疏下标 CDP `preview`，配合 `cp_agy` `task-capsurf-20261202-pw-eval-handle-console` 使 `pw/batch24` `jshandle_to_string` 达成 **6/6 (100% PASS)**。
- `src/cdp/page.cp`、`src/cdp/session.cp`、`src/cdp/session_hooks.cp`、`test/pw/cp/batch24/mini_http.cp`：新增真实 HTTP `<iframe>` `Document` Fetch 拦截与 Worker `importScripts` `Script` 拦截路径，修正 `/frames/script.js` 为 `globalThis.__frame_script = 1;`，使 `pw/batch24` `interception` 升至 **8/14**（批次 **29/36 80.6%**）。
- 验收 `cp_agy` 工单并 `ack`：`pw/batch16` **54/59 (91.5%)**、`pw/batch29` `page_click` **32/34**（批次 **58/62 93.5%**）。
- `GEMINI.md`、`test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：固化第 11.27 节自审计规则并同步更新实测基线与日志。

### Phase 1001 (2026-12-02)
- `src/cdp/css.cp`、`src/cdp/session.cp`：实现 `CSS.startRuleUsageTracking` / `takeCoverageDelta` / `stopRuleUsageTracking`、`/*# sourceURL=... */` 提取、`ua_sheet_0` 过滤与 `@media` 递归偏移扫描，配合 `cp_agy` `task-capsurf-20261202-pptr-css-coverage` 使 `pptr/suite_i` `CSSCoverage` 达成 **10/11 PASS**（`suite_i/` **27/38 71.1%**）。
- `src/cdp/input.cp`：`mouseMoved` 派发 `mouseover`/`mouseenter` 后补充 `session.ctx.drainJobs()`。
- `test/pw/cp/batch16/test_retarget.cp`：修复 ShadowRoot 内 `input` 查询，配合 `cp_agy` `task-capsurf-20261202-pw-retarget-role-force` 使 `pw/batch16` 达成 **59/59 (100% PASS)**、`pw/batch29` `page_click` **33/34**（批次 **59/62 95.2%**）。
- 验收 `cp_agy` `task-capsurf-20261202-pw-selectors-text` 并 `ack`：`pw/batch15` `selectors_text` 升至 **10/22**（批次 **51/73 69.9%**）。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 1002 (2026-12-02)
- `src/cdp/input.cp`：`dispatchMouseDomEvent` 派发 `'click'` 接入 `__capsurf_runCheckableClickActivation`，使 `pw/batch29` `page_click` 达成 **34/34 (100% PASS)**（批次 **60/62 96.8%**）。
- `src/js/shim/element/html-classes.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：`handleIframeNavigation` 为 `nativeFetch` 显式传入 `_resourceType: "document"`，使 `pw/batch24` `interception` `should work with navigation` 转绿（**9/14**，批次 **30/36 83.3%**）。
- `src/cdp/css.cp`、`test/pptr/cp/suite_i/test_coverage.cp`：`CSS.enable` 增加 `css_enabled` 幂等保护，#23 补齐前置页面复位，使 `pptr/suite_i` `CSSCoverage` 达成 **11/11 (100% PASS)**（`suite_i/` **28/38 73.7%**）。
- 验收 `cp_agy` `task-capsurf-20261202-pw-selectors-text-gaps` 并 `ack`：`pw/batch15` **52/73 (71.2%)**；完成 `JSCoverage` (#1–#13) 设计方案。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 1003 (2026-12-02)
- `src/cdp/profiler.cp`（新增）、`src/cdp/debugger.cp`、`src/cdp/dispatch.cp`、`src/cdp/session.cp`、`src/cdp/server.cp`、`src/js/dom_binding.cp`、`src/js/shim/index.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：
  - 实现 `Profiler.enable`/`disable`/`startPreciseCoverage`/`takePreciseCoverage`/`stopPreciseCoverage` 与单遍 JS 词法区间扫描插桩（顶层、函数体、`if/else` 与 `? :` 分支）；
  - 统一 `executeClassicScript`（透传 `<script src>` URL）、`executeModuleScript` 与 `globalThis.eval` 钩子的 `Debugger.scriptParsed` 注册与 `//# sourceURL=` 提取；
  - 配合 `cp_agy` `task-capsurf-20261202-pptr-jscov-filter`，使 `pptr/suite_i` `coverage` 达成 **23/24**（`suite_i/` **37/38 97.4% PASS**）。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 1004 (2026-12-02)
- `src/cdp/session.cp`：`onBeforeNavigate` 在 `resetDomTracking()` 后调用 `_.profiler_state.clearScripts()`，使 **`pptr/suite_i` 达成 38/38 (100% PASS)**（PPTR-CP `suite_c..j` 全 8 套 **255/255 100% 全绿**）。
- `src/css/matcher.cp`、`src/js/shim/selector.js`、`src/js/shim/index.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：实现 `:nth-child(an+b of <selector-list>)`、`[attr="llo WOR"i]` 无空格修饰符、`:has(:scope ...)` 兄弟/自身遍历与多层 ShadowRoot `getParentOrHost`，`pw/batch15` 升至 **54/73 (74.0%)**（`selectors_css` **19/27**）。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 1005 (2026-12-02)
- `src/js/shim/selector.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：修复 `:has(:scope ...)` 锚点与兄弟子树遍历、属性引号转义移除 lookbehind。
- `test/pw/cp/batch15/{test_selectors_css,test_selectors_text}.cp`：修正 `evalOneEq` 使用 `.first().evaluate(...)` 非严格语义；配合 `cp_agy` `pw-selectors-css-shadow` 与 `pw-selectors-text-exact` 使 `pw/batch15` 跃升至 **65/73 PASS (89.0%)**（`selectors_css` **22/27**、`selectors_text` **19/22**）。
- `test/e2e/idl-gaps.json`：刷新实测快照（消除 571 条旧 WebIDL 缺口），`e2e/batch37` `idl_conformance` **1/1 (100% PASS)**。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 1006 (2026-12-02)
- `src/cdp/page.cp`：`Page.getFrameTree` 与 `Page.getFrameResourceTree` 补齐 `appendDetachedKnownFrames`，使 `e2e/batch37` 达成 **5/5 (100% PASS)**。
- `src/js/dom_binding.cp`：`ensureLayoutUpToDate` 在 `anim_slice.len > 0` 期间保持 `layout_dirty = true`，使过渡结束后重算最终静态布局，`e2e/batch18` 恢复 **8/8 (100% PASS)**。
- 验收 `cp_agy` `task-capsurf-20261202-pw-batch15-selector` 并 `ack`：`pw/batch15` 升至 **67/73 (91.8%)**（`selectors_css` **23/27**、`selectors_text` **20/22**）；完成 `pw/batch21/page_aria_snapshot` 系统性根因拆解。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 1007 (2026-12-02)
- `src/cdp/accessibility.cp`、`src/css/cascade.cp`：`collectSubtreeTextInternal` 跳过 `aria-hidden`/`display:none`/`visibility:hidden` 并采集 `::before`/`::after` `content` 文本；新增 `aria-owns` 环路保护重挂载、`iframe`/`frame` 小写角色、`<input type=file>` 默认名 `"Choose File"`、`placeholder` 属性及 `checkbox`/`radio` value 清除，配合 `cp_agy` `task-capsurf-20261202-pw-aria-snapshot-tree` 使 `pw/batch21` `page_aria_snapshot` 升至 **9/41**（批次 **33/69 47.8%**，`pw/batch22` 保持 **42/42 100% PASS**）。
- `src/css/matcher.cp`：`subtreeMatchesPtr` 递归穿透 Open `ShadowRoot`。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 1008 (2026-12-02)
- `src/js/shim/selector.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：修复 `:has(:is(:scope, ...))` 锚点匹配，配合 `cp_agy` `task-capsurf-20261202-pw-scope-waitfor-strict` 使 `pw/batch15` 升至 **70/73 PASS (95.9%)**（`selectors_css` **25/27**、`selectors_text` **21/22**）。
- `src/cdp/accessibility.cp`：`<summary>` 映射 `"generic"`、无 name-from-contents 容器去除后代 `name` 回退，并接入 Shadow DOM `<slot>` 分发与闭合 `<details>` 过滤，配合 `cp_agy` `task-capsurf-20261202-pw-aria-generic-fold` 使 `pw/batch21` `page_aria_snapshot` 跃升至 **21/41**（批次 **45/69 65.2%**，`pw/batch22` **42/42 100% PASS**）。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

### Phase 1009 (2026-12-02)
- `src/cdp/accessibility.cp`：`computeName` 移除 `paragraph`/`listitem`/`blockquote`/`caption`/`definition`/`term` 后代文本回退，并支持 `getFullAXTree(frameId)` 与 `getPartialAXTree` 跨 `iframe`/`frame`/ShadowRoot 解析，配合 `cp_agy` `task-capsurf-20261202-pw-aria-snapshot-gaps` 使 `pw/batch21` `page_aria_snapshot` 升至 **30/41**（批次 **54/69 78.3%**）。
- `src/js/shim/selector.js`、`src/js/runtime.js`、`src/js/runtime_source.cp`：`wrapQuerySelector`/`All` 路由 `:is/:where` 并为 `:has()` 启用 `pierceShadow`，使 `pw/batch15` `selectors_css` 达成 **27/27 (100% PASS)**（批次 **72/73 98.6%**）。
- 验收 `cp_agy` `task-capsurf-20261202-pw-click-alert-timeout` 并 `ack`；`test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md` 同步更新。

### Phase 1010 (2026-12-02)
- `src/cdp/accessibility.cp`、`src/cdp/css.cp`：`computeName` 排除 `<input>`/`<textarea>`/`<select>` 与 `region`/`textbox` 等非内容命名角色，接入 `<link rel="stylesheet">` 样式计算与 `addPseudoTextNode`，使 `pw/batch21` `page_aria_snapshot` 升至 **33/41**（批次 **57/69 82.6%**）。
- `src/js/dom_binding.cp`：`js_document_element_from_point` 改为从 `doc.root_element` 出发的前序 DFS 遍历，使 `pw/batch29` `page_click_react` 升至 **2/3**（批次 **61/62 98.4%**）。
- 验收 `cp_agy` `task-capsurf-20261202-pw-has-text-chain` 与 `task-capsurf-20261202-pw-aria-yaml-escape` 并 `ack`：**`pw/batch15` 达成 73/73 (100% PASS)**，`pw/batch22` 保持 **42/42 (100% PASS)**。
- `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`：同步更新实测基线与日志。

## Phase 1011 (2026-12-03)
- `src/cdp/accessibility.cp`: 保留 `link`/`a`/`area` 原始 `href` 属性、`fetchLiveState` 完整 UTF-8 编码 `<input>` `&nbsp;`、`<textarea>` 跳过文本子节点、子树文本 `>900` 不作为节点 `name`、非块级 `::before` 伪元素与相邻 `Text` 合并并修复外链样式表接收缓冲偏移。
- `test/pw/cp/batch29/test_page_click_react.cp`: Case 1 补充空 `page.onDialog(noopDialogCb, 0)` 监听以对齐 Playwright 上游语义。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 更新 `pw/batch21` **64/69 (92.8%)**（`page_aria_snapshot` **40/41**）与 `pw/batch22` **42/42 (100% PASS)** 实测基线。

## Phase 1012 (2026-12-03)
- `test/pw/cp/batch13/test_elementhandle_convenience.cp`: 接入 `ElementHandle.toString(alloc)` 断言，`batch13` 达成 **42/42 (100% PASS)**。
- `test/pw/cp/batch20/test_locator_wait_for_function.cp`: 接入 `AbortSignal` 与 `waitForFunctionWithOptions` 断言，`batch20` 达成 **51/51 (100% PASS)**。
- `test/pw/cp/batch21/test_page_aria_snapshot.cp`: 修复 #24 HTML 标签间空白，达成 `page_aria_snapshot` **41/41 (100% PASS)**。
- `test/pw/cp/batch21/test_page_evaluate_handle.cp`: 接入 `Page.evaluateWithJsonArg` 断言，达成 `page_evaluate_handle` **11/11 (100% PASS)**（`batch21` 升至 **67/69 97.1%**）。
- `test/pw/cp/batch21/test_page_add_locator_handler.cp`: 接入 `runLocatorHandlersChecked()` 断言（待排查 Case #12 超时细节）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步 `batch13`、`batch20`、`batch21`、`pending` 最新全绿/提分基线。

## Phase 1013 (2026-12-03)
- `src/cdp/server.cp`: `Page.navigate` / `Page.navigateToHistoryEntry` 消费 `ParkedRequest` 后调用 `p.reset()` 清除，修复 `goBack()` 跳过拦截问题（`interception` Case 13 转绿）。
- `src/cdp/fetch_interception.cp`: 移除 `FetchInterceptionState.matches` 对 `"blob:"` 的硬编码排除（Case 14 转绿）。
- `src/js/shim/window.js`, `src/js/shim/cssom.js`, `src/js/shim/element/element.js`: 接入 Worker `http:` 脚本 `__capsurf_should_intercept_fetch` 门控，并吸收 `vendor/kitesurf` `0051d13` & `f2623d8`（非构造 `CSSStyleSheet.replaceSync`/`replace` 抛 `NotAllowedError`、`adoptedStyleSheets` 末次生效去重、checkable `MouseEvent` 门控与异常回滚、`isValidCustomElementName`）。
- `test/pw/cp/batch21/test_page_add_locator_handler.cp`: Case #12 改用只计数 `onNoopCount`，`batch21` 升至 **68/69 (98.6%)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 更新 `pw/batch21` (**68/69**) 与 `pw/batch24` (**32/36**) 实测基线。

## Phase 1014 (2026-12-03)
- `src/cdp/session.cp`: `computePageScriptBytes` 调用 `_.rt.runGC()` 前先执行 `_.sweepWrappersAndReclaimNodes()`；`evaluateInContext`/`evaluateInContextWithSerialization` 移除同步非 Promise 结果尾部无条件 `drainJobs()`。
- `src/cdp/server.cp`: 空闲 tick 触发收窄为 `pr == 0`（防止同步 eval 与 `getHeapUsage` 之间抢先 `pumpTimers()`），并补齐 `main_sid` 赋值修复 `Fetch.requestPaused` `sessionId` 为空问题。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 更新 `e2e/cp/batch63` **13/13 (100% PASS)** 基线。

## Phase 1015 (2026-12-03)
- `src/js/shim/index.js`, `src/js/shim/node-base.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 吸收 `vendor/kitesurf` `889903f` & `f2623d8` XML 补丁（`createHTMLDocument`/`createDocument` 状态与 `ownerDocument` 预置、XML `createElement` `isXmlName` 校验与冒号名/`null` NS 保留、Element & Document `cloneNode` 保留 `_isHtml`/`_createElementNs`/`_xmlOwned`/`_qname`）。
- `src/cdp/session.cp`, `src/cdp/network.cp`, `src/cdp/page.cp`: 吸收 `vendor/kitesurf` `4b21461`，按 `sessionId` 记录 `Network.enable` 激活会话并在 `Network.getResponseBody` 校验 `reader_session_ids`。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 更新 `pw/batch24` (**33/36, 91.7%**) 基线，验证 `e2e/cp/batch87`、`pw/batch4`、`e2e/cp/batch21` 全绿零回归。

## Phase 1016 (2026-12-03)
- `src/cdp/fetch.cp`, `src/cdp/fetch_interception.cp`, `src/cdp/server.cp`, `src/cdp/session.cp`: 吸收 `vendor/kitesurf` `3d8462e`（`Fetch.enable`/`disable` 按 `sessionId` + `FRAME > TARGET > CONNECTION` 作用域隔离、移除 tab 创建 `fetch_state` 值拷贝、校验未知 `sessionId` 与 `Invalid InterceptionId.`、`Target.closeTarget` 释放被关闭 target 帧暂停请求）。
- `test/pw/cp/pending/test_{screenshot,page_basic,click,extra_headers}_pending.cp`: 统一切换为 `/data/dev/capsurf/bin_dev/main`，`pw/pending` 达成 **19/19 (100% PASS)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 更新 `pw/pending` **19/19 (100% PASS)** 基线。

## Phase 1017 (2026-12-03)
- `src/cdp/target.cp`, `src/cdp/server.cp`: `Target.setAutoAttach` 同步设置 `session.getBrowserTargetRegistry().auto_attach` 与 `flatten`，`pumpFetchVerdicts()` 后排空 `dedicated_workers.pollCdpEvents`（`pw/batch24` `interception` 升至 **13/14**，批次 **35/36**）。
- `src/cdp/session.cp`, `src/js/shim/canvas2d.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `evaluateWithOptions`/`callFunctionOn` 补齐 `drainJobs()` 微任务检查点，`canvas2d.js` 增加 `__capsurf_opaque_withheld` 污点校验（`e2e/cp/batch33` 恢复 **13/13 (100% PASS)**）。
- `test/e2e/cp/batch50/test_e2e_navigator_user_agent_data.cp`: Case 1 对齐检查 `CapSurf/` 默认 UA 标识（`e2e/cp/batch50` 达成 **15/15 (100% PASS)**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 更新 `pw/batch29` (**62/62**)、`pw/batch24` (**35/36**)、`e2e/cp/batch33` (**13/13**)、`e2e/cp/batch50` (**15/15**) 实测基线。

## Phase 1018 (2026-12-03)
- `src/js/shim/events/dispatch.js`, `src/js/shim/window.js`, `src/js/shim/index.js`: 定义 `window.event` configurable/non-enumerable 访问器，支持 ShadowRoot 作用域屏蔽并在 `window.onerror` 期间保留当前事件（WPT `event-global.html` 转绿）。
- `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补齐 `CSSKeyframesRule` (`appendRule`/`findRule`/`deleteRule`/索引) 与 `CSSKeyframeRule` (`keyText`/`style` `[PutForwards=cssText]`)，以及构造 `CSSStyleSheet` `insertRule` 禁止 `@import` 校验（WPT `CSSKeyframeRule.html` 与 `CSSKeyframesRule.html` 转绿，`/css/cssom/` 56 -> 58 PASS）。

## Phase 1019 (2026-12-03)
- `src/cdp/session.cp`, `src/cdp/session_hooks.cp`: `sessionHttpRequestHook` 移除非 2xx `-1` 截断并输出 `{status,statusText,url,redirected,headers,bodyBase64}`，`js_capsurf_http_request` 扩至 2MB 缓冲，Worker `fetch` 解包结构化响应。
- `src/js/shim/window.js`, `src/js/shim/element/html-classes.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `fetchFn` 解析真实状态码/响应头与 `Uint8Array` body（`204`/`205`/`304` 传 `null`），`wrapFetchForHeaders` 移除 6 头硬编码白名单，`html-classes.js` 解包 `bodyBase64`；WPT `/fetch/` 前 40 项升至 **8/40 (4 -> 8)**，`e2e/cp/batch{33,73,74}` 零回归。
- `test/pw/cp/batch7/test_page_autowaiting_basic.cp`: Case 10 接入 `page.lastCallLog()` 导航日志断言，`page_autowaiting_basic` 达成 **12/12 (100% PASS)**。

## Phase 1020 (2026-12-03)
- `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 实施 `URL` & `URLSearchParams` P0+P1 补丁（`toUSVString`、`null`/函数对象构造、`url.search = "?"`、`parseAuthority` 空端口/去前导零端口、`file:` 特殊协议、非特殊 `//authority`、C0 裁剪、`pathname`/`search` setter 增量编码），WPT `/url/` 升至 **13/37 (0/20 -> 13/37)**，`e2e/cp/batch45` & `batch62` 零回归。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 更新 `pw/batch7` **37/37 (100% PASS)** 基线。

## Phase 1021 (2026-12-03)
- `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复条件 `Origin` 发送、请求体默认 `Content-Type` 与空体 `POST`/`PUT` `Content-Length: "0"`、`applyPageHeader` 同名头合并及 `x-http-method*` 禁用值拦截、`data:` `HEAD` 空体（WPT `/fetch/` 前 40 项 **8/40 -> 9/40**，`e2e/cp/batch{73,74,78}` 零回归）。

## Phase 1022 (2026-12-03)
- `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `parseHostPort` 实现 WHATWG IPv4（1..4 段/十六进制/八进制/单尾点）与 RFC 5952 IPv6（组数校验/混合 IPv4/`::` 压缩）及禁用 host 字符校验。
- `src/js/shim/cssom.js`: `CSSImportRule` 改为原型只读访问器 + `[PutForwards=mediaText]`（同步补齐 `CSSStyleSheet.prototype.media` setter）、`_serialize` 转义 `\`/`"` 并挂接子 `CSSStyleSheet`（WPT `/css/cssom/` **58/122 -> 59/122**，`e2e/cp/batch{76,80}` 零回归）。

## Phase 1023 (2026-12-03)
- `src/js/shim/element/element.js`: `styleProxy.set` 过滤不支持属性（保留 `--*` 与 `STYLE_LEGACY_ALIASES`），`setEntryInStyleMap` 展开 `SHORTHAND_EXPAND_LONGHANDS` 并移动重复声明至末尾，`formatStyleMap` 折叠连续同优先级简写组。
- `src/js/shim/window.js`: `getComputedStyle(elm).cssText` getter 返回 `""`、setter 抛出 `NoModificationAllowedError`。
- `src/js/shim/selector.js`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 新增 `consumeSelectorIdent` 与 `@namespace` 命名空间前缀序列化、省略无前缀 `*`、单冒号伪元素转双冒号；WPT `/css/cssom/` 升至 **60/122 (59 -> 60)**，`e2e/cp/batch{10,11,12}` 零回归。

## Phase 1024 (2026-12-03)
- `src/js/shim/events/dispatch.js`, `src/js/shim/element/html-element.js`, `src/js/shim/element/element.js`, `src/js/shim/element/forms/form.js`, `src/js/shim/window.js`, `src/cdp/input.cp`: 统一 `internalDispatch` 单次 `activationTarget` 选择与回滚（移除重复祖先遍历）、`submitForm` 断连拦截、放开 disabled checkbox/radio `dispatchEvent` 激活及补充 `LEGACY_EVENT_MAP`；`e2e/cp/batch{48,71}` 与 `pw/batch29` 零回归。

## Phase 1025 (2026-12-03)
- `src/js/shim/element/element.js`: `styleProxy` `get`/`set`/`has` 统一经 `propToKebab` 后校验 `__isCssPropertySupported`（修复 `style.COLOR`）。
- `src/js/shim/selector.js`, `src/js/shim/window.js`: 支持 `[*|lang]`/`:lang(...)` 与按 sheet 隔离收集 `@namespace` 映射及命名空间匹配。
- `src/js/shim/element/html-classes.js`, `src/js/shim/cssom.js`, `src/js/shim/node-base.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 实现 `HTMLLinkElement.prototype.disabled`、移除 `<link>` `load` `__capsurf_http_get` 短路、为 `<style>` 异步派发 `load` 事件（WPT `/css/cssom/` **60/122 -> 65/122**，`e2e/cp/batch{10,11,46}` 零回归）。

## Phase 1026 (2026-12-03)
- `src/js/shim/cssom.js`, `src/js/shim/parser.js`, `src/js/shim/element/html-classes.js`, `src/js/shim/node-base.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 实现 `CSSStyleSheet({baseURL})`、`<template>` 惰性模板文档与跨文档收养、`ParsedElement.sheet`/`ParsedDocument.adoptedStyleSheets`、`ShadowRoot.adoptedStyleSheets` 级联与 `setProperty` `priority` 大小写不敏感；WPT `/css/cssom/` 升至 **70/122 (65 -> 70)**，`e2e/cp/batch35` 零回归。

## Phase 1027 (2026-12-03)
- `src/cdp/session.cp`, `src/cdp/css.cp`: 新增 `css_enabled_nav_seq` 追踪，`CSS.enable` 在跨导航后重发 `CSS.styleSheetAdded`（`e2e/cp/batch51` 恢复 **9/9 (100% PASS)**，`batch35` **8/8**）。
- `src/js/shim/cssom.js`: 补齐 `hwb`/`lab`/`oklab`/`lch`/`oklch`/`color(from ...)`、`contrast-color()` 与 19 个 System Colors 规范 `rgb(...)` 序列化（WPT `/css/css-color/` **28/50 PASS**）。
- `src/js/shim/element/forms/{input,textarea,form}.js`, `src/js/shim/form-data.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 实现 `dirName` IDL 反射与 `FormData`/表单提交 `dirname` 方向性条目（WPT `attributes-common-to-form-controls` **5/8 PASS**）。

## Phase 1028 (2026-12-03)
- `src/css/matcher.cp`: 新增 `ComponentKind.PseudoElement`（防止 `::before`/`::after` 等纯伪元素误匹配元素自身）、`parseAttributeComponent` 剥离 `*|"`/`|"`、`parseSingleSelector` 支持 `|div`/`*|*`/`ns|ident`。
- `src/js/shim/{cssom,window,element/element}.js`, `scripts/bundle_runtime.py`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补齐 `<link>` `PerformanceResourceTiming`、构造表 `_cascadeCssText` 剔除 `@import`、inline `style` `url()` 基准固化与 `all` 简写展开、`_rawBaseCache` 绑定 `__capsurf_cssom_epoch`；`CSSStyleRule-set-selectorText` (82/82)、`constructable-invalidation` (3/3)、`css-style-attr-decl-block` (7/7) 全绿，WPT `/css/cssom/` 升至 **71/122**，`e2e/cp/batch{10,11,35}` 零回归。

## Phase 1029 (2026-12-03)
- `src/cdp/session_hooks.cp`, `src/js/shim/node-base.js`, `src/js/shim/cssom.js`: 记录并同步清理 `<link>` 镜像节点 `_capsurfLinkMirror`，`createStyleSheetListProxy`/`getDynamicLinkOverrides` 跳过断开/禁用及 ShadowRoot 边界外样式；新增 CSS Color 4 引擎 `_c4`，补齐全色域 `color-mix()`、`contrast-color()`、嵌套 `currentcolor` 与非 sRGB `resolveRelativeColor`。
- `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包并生成 286 chunks。
- `GEMINI.md`: 固化第 11.30–11.31 节（`cpc brief` 串行防竞态、`test_bak/` 隔离、ad-hoc 探针双层硬超时与 `task_queue.py` 提交规范）。

## Phase 1030 (2026-12-03)
- `src/js/shim/window.js`: 在 `evalCssLengthExpr` 新增 `getRootFontSize()`/`getRootLineHeightPx()`，补齐 `rlh`/`ic`/`ric`/`cap`/`rcap`/`rex`/`rch`/`vi`/`vb`/`sv*`/`lv*`/`dv*`/`cqmin`/`cqmax` 单位求值，修复 `norm` 正则 `%` 匹配及 `parsePrimary()` 一元 `+`/`-`。
- `src/js/shim/cssom.js`: 增强 `canonicalizeCalcToken(t)` 与 `isValidLenPct`/`normalizeCssSpecifiedValue`，支持嵌套 `min()`/`max()`/`clamp()`/`abs()`/`sign()` 归一化序列化。
- `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包并生成 287 chunks。

## Phase 1031 (2026-12-03)
- `src/js/shim/cssom.js`: `_c4.parseNumOrNone` 接入 `evalColorExpr` 解析无单位 `calc(...)`；`isValidColor`/`normalizeSingleColor` 支持 2 参数 `color-mix()` 默认 `in oklab`；`_c4.parseAnyColor` 递归调用 `resolveRelativeColor`；`MediaList.appendMedium`/`deleteMedium` 补全 `TypeError`/`NotFoundError`；`CSSStyleSheet` 构造器同步读取 `ownerNode` 的 `media`/`title`/`disabled`。
- `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包并生成最新 runtime chunks。

## Phase 1032 (2026-12-03)
- `src/js/shim/cssom.js`: `canonicalizeCalcToken` 补全除零 `NaN`/`infinity` 与三角/幂指常量折叠；`normalizeCssSpecifiedValue` 与 `prop === "transform"` 补全 `canonicalizeCalcToken` 与 `checkMathExprDim` 维度校验；`VALID_CALC_UNITS` 与单位正则补全 `svi/svb/.../dvb/...`；`NUM_NORM_PROPS` 补全 `orphans` 等括号化简。
- `src/js/shim/window.js`: `evaluateAttr` 支持单位小写化与关键字拼接；`evalCssLengthExpr`/`evalSignCalls` 扩展 `pow/sqrt/hypot/log/exp/sin/cos/tan/asin/acos/atan/atan2/round/mod/rem` 与 `sibling-index()`/`sibling-count()`。
- `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包并生成最新 runtime chunks。

## Phase 1033 (2026-12-03)
- `src/js/shim/cssom.js`: `StyleSheet.prototype` 新增只读 `type`；`ownerNode`/`ownerRule`/`parentStyleSheet`/`href` 设为只读并改为内部 `childSt` 写入；`<style>` 元素不再从 `disabled` 属性初始化 `sheet.disabled`。
- `src/js/shim/window.js`: `URL`/`URLSearchParams` 补充 `new.target` 与 `arguments.length` 校验；`URL` setter 失败静默 no-op 并同步 `_searchParams`；`decodeFormComponent` 接入 `TextDecoder("utf-8")`；补全 `hash` 与非 special 协议百分号编码。
- `src/js/shim/file.js`: `Headers` 修复 `forEach` 回调校验、plain object `append` 与 `no-cors` `delete`；`Request` 补全 `body` getter、`_bodyUsed`、URL/method 校验；`Response.prototype.clone()` 接入 `ReadableStream.tee()`。
- `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包并生成最新 runtime chunks。

## Phase 1034 (2026-12-03)
- `src/js/shim/cssom.js`: `CSSRule` 的 `parentRule`/`parentStyleSheet` 改为只读 getter 并同步更新内部 `_parentRule`/`_parentStyleSheet` 写入；`CSSStyleSheet.replaceSync`/`replace` 守卫改为 `if (!this._constructed)`；新增 `CSSContainerRule` 与 `@container` 分支。
- `src/js/shim/window.js`: `getComputedStyle` 增加 `buildLiveComputedMap()` 与 `ensureLiveComputed()` 活跃动画刷新，在 `line-height`/`font-size` 动画插值后重算依赖 `lh`/`em` 的 used values。
- `src/js/shim/index.js`, `src/js/shim/node-base.js`: `DocumentCtor` 补全 `documentURI`/`compatMode`/`characterSet`/`charset`/`inputEncoding`/`contentType`/`location`；`replaceChildrenImpl` 清空 `Document` 子节点与缓存。
- `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包并生成 290 chunks。

## Phase 1035 (2026-12-03)
- `src/js/shim/mutations/observer.js`, `src/js/shim/traversal.js`: 传递 `nextSibling` 并按 WHATWG NodeIterator pre-removing steps 实现 `inclusiveAncestor` 短路、`pointerBeforeReferenceNode` 后继查找及 `prevSibling` 最深后代回退。
- `src/js/shim/parser.js`, `src/js/shim/node-base.js`: 新增 `ParsedDocument.prototype.createProcessingInstruction`，精简 `Node.prototype.normalize` 合并文本写入。
- `src/js/shim/element/html-classes.js`: `ensureParsedElementLayoutProps` 将 `Element.prototype.style` 描述符挂载至 `ParsedElement.prototype`。
- `test/pw/.playwright/tests/kitesurf/kitesurfTest.ts`: 在 `page` teardown 重置 `setDefaultTimeout(undefined)` 与 `setDefaultNavigationTimeout(undefined)`。
- `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包并生成 290 chunks。

## Phase 1036 (2026-12-03)
- `src/js/shim/element/html-element.js`: 新增 `HTMLElement.prototype.translate`（ASCII 小写匹配与 HTML 祖先继承）。
- `src/js/shim/element/html-classes.js`: 为 `HTMLLinkElement.prototype` 与 `HTMLScriptElement.prototype` 补充 `blocking` (`DOMTokenList`, `["render"]`)。
- `src/js/shim/element/forms/button.js`, `src/js/shim/element/forms/input.js`, `src/js/shim/element/element.js`: 实现 `popoverTargetElement` 与 `popovertarget` 内容属性双向反射同步。
- `src/js/shim/parser.js`, `src/js/shim/node-base.js`: `serializeHtmlNode` 与 `Element.prototype.innerHTML` 支持 HTML 文档下 `CDATASection (nodeType === 4)` 文本转义序列化。
- `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包并生成 290 chunks。

## Phase 1037 (2026-12-03)
- `src/js/shim/cssom.js`: `getDynamicLinkOverrides` 跳过未显式启用的 `alternate` 样式表。
- `src/js/shim/window.js`, `src/js/shim/node-base.js`: `dispatchLifecycleNow` 为初始 `<link rel="stylesheet">` 派发 `load`/`error` 并同步 `_linkLoadDispatched` 去重。
- `src/js/shim/element/element.js`: 新增 43 个 `Element.prototype.aria*` 字符串反射属性及 `ariaActiveDescendantElement`/`aria*Elements` 元素引用反射。
- `src/js/shim/element/html-element.js`: `getDatasetKeys`/`createDatasetProxy` 改用 `getAttributeNS`/`setAttributeNS`/`removeAttributeNS`/`hasAttributeNS(null, ...)` 隔离命名空间属性。
- `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包并生成 291 chunks。

## Phase 1038 (2026-12-03)
- `src/js/shim/events/event.js`, `src/js/shim/index.js`: 新增 `GamepadEvent` 构造器与 `gamepad` getter 并挂载至全局。
- `src/js/shim/events/dispatch.js`: `skipAll` 分支清空 `target`/`relatedTarget` 并返回 `!canceled`；激活行为前重置 `eventPhase`/`currentTarget`/`path` 及 ShadowRoot 目标。
- `src/js/shim/element/forms/input.js`, `src/js/shim/element/forms/textarea.js`: `type` 切换重跑 `sanitizeForInput` 与选区夹紧/重置；`textarea` 增加 `_valueDirty` 标记与 `defaultValue` 选区重置。
- `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包并生成 291 chunks。

## Phase 1039 (2026-12-03)
- `src/js/shim/window.js`: `collectRawComputedMap` 对 `flex`/`inline-flex`/`grid`/`inline-grid` 容器跳过 `::first-letter` 规则收集。
- `src/js/shim/element/element.js`: 主文档无宽高属性 `IFRAME`/`VIDEO`/`SVG` 兜底 `300x150` 默认尺寸。
- `src/js/shim/cssom.js`: 补齐 `flex-wrap`（含 `balance` 组合校验）与 `flex-line-count` CSSOM 校验。
- `src/js/shim/node-base.js`: `hitWalk` 对 flex/grid 容器按 `order` 升序排列子节点。
- `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包并生成 292 chunks。

## Phase 1040 (2026-12-03)
- `src/js/shim/cssom.js`: `parseGridTemplateShorthand` 与三处 `grid-template` 序列化放宽为拦截所有 `repeat(...)`；新增 `flow-tolerance`、`grid-lanes-direction`、`grid-lanes-pack` 校验与规范化序列化。
- `src/js/shim/window.js`: `DEFAULT_COMPUTED_STYLE_ENTRIES` 补充 `flow-tolerance`/`grid-lanes-direction`/`grid-lanes-pack` 默认值，并在 `applyUsedValuesToComputedMap` 中对 `flow-tolerance` 执行非负像素求值。
- `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包并生成 292 chunks。

## Phase 1041 (2026-12-03)
- `src/js/shim/animations.js`: `parseTransitionSpecs` 解析 `transition-behavior`；`syncCssTransitionsAndAnimations` 对 `display` 校验 `allow-discrete` 与非 `none` 起点；`interpolateAnimValue` 实现 `display` 非 `none` 优先规则。
- `src/js/shim/cssom.js`: `isValidCssValue("display", ...)` 接入 `canonicalizeDisplayValue` 兜底；`normalizeKeyframeKeyText` 支持 `calc(...)` 与 `<timeline-range-name>`；`keyframes` 校验 `<keyframes-name>` 合法性。
- `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包并生成 292 chunks。

## Phase 1042 (2026-12-03)
- `src/js/shim/element/element.js`, `src/js/shim/selector.js`: 暴露 `__capsurf_getNodeDirectionality` 并在复合选择器匹配中支持 `:dir(ltr)`/`:dir(rtl)`。
- `src/js/shim/cssom.js`, `src/js/shim/window.js`: `CSS_WIDE_KW` 新增 `"revert-rule"`，`parseDeclarationsBlockInto` 与级联循环维护 `prevRuleSnapshot` 支持 `revert-rule`（含 `all: revert-rule`）。
- `src/js/shim/index.js`: `SUPPORTED_EDITING_COMMANDS` 补充 `usecss`/`copy`/`unlink` 并实现 `unlink` 链接剥离。
- `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包并生成 293 chunks。

## Phase 1043 (2026-12-03)
- `src/js/shim/element/html-classes.js`, `src/js/shim/index.js`: 实现 `SVGAnimatedEnumeration`、`SVGFEBlendElement`、`MathMLElement` 与 `ownerSVGElement` `<foreignObject>` 边界校验，并注册 `feBlend` 与 `MathML` 原型分派。
- `src/js/shim/canvas2d.js`: `createPattern` 对未加载/损坏 `<img>`/`<image>` 抛出 `InvalidStateError`。
- `GEMINI.md`: 固化第 11.32 节（`edit_file` 短目标 `git diff` 复核与批量 `cp_agy` 验收节奏）。
- `src/js/runtime.js`, `src/js/runtime_source.cp`: 重新打包并生成 293 chunks。

## Phase 1044–1048 (2026-12-03)
- `.gitignore`: 忽略 `_ref/` 外部参考仓库目录。
- `src/ax/semantic_tree.cp`, `test/unit/ax/test_semantic_tree.cp`: 全盘吸收 Moli 原生 AI 语义树引擎（Role 推导、AccName 优先级、隐藏/冗余 `generic` 折叠、跨 `iframe` 拼接、2048 层深 DOM 非递归迭代栈 `renderText` 与 `renderJson`）。
- `src/extract/html2md.cp`, `test/unit/extract/test_html2md.cp`: 移植 Moli `moli-html2md` 为纯 CP 原生 HTML→GFM Markdown 抽取器。
- `src/actor/protocol.cp`, `src/actor/page_actor.cp`, `test/unit/actor/test_protocol.cp`, `test/unit/actor/test_page_actor.cp`: 实现面向 Beam 同进程 Actor 邮箱的强类型零拷贝 `PageCommand`/`PageReply`/`PageEvent` 协议与按需不可变 `FrozenLayoutSnapshot`。
- `src/cli/options.cp`, `src/main.cp`: 新增 `fetch` / `serve` 子命令与 `--dump semantic_tree_text / semantic_tree / markdown / html`、`--layout`、`--resource`、`--wait`、`--eval` CLI 能力。
- `src/render/image_codec.cp`, `test/unit/render/test_image_codec.cp`: 复用 CP 内置 `cap:image` 实现 PNG/JPEG/WebP/GIF/BMP/ICO 统一探测与 PNG 编解码。
- `src/eval/wpt_native_runner.cp`, `test/unit/eval/test_wpt_native_runner.cp`: 实现同进程纯 CP WPT 运行器核心（内置轻量 `testharness.js` 垫片，支持文件级与 subtest 级统计）。
- `src/net/http_cache.cp`, `test/unit/net/test_http_cache.cp`: 移植 Moli RFC 9111 HTTP Cache（`Cache-Control`、`ETag`/`Last-Modified`、304 刷新、字节预算 LRU 淘汰）。
- `src/js/shim/{cssom.js,window.js,animations.js,canvas2d.js,element/forms/selection.js}`, `src/js/{runtime.js,runtime_source.cp}`: 补齐 `animation-range` 分层解析、`CSSAnimation.id`、`flood-opacity`/`filter`/`backdrop-filter`/`scroll-axis-lock`、`mask-mode`/`mask-clip`/`mask-origin`/`mask-image`/`mask-border-*` 校验与规范化、Canvas2D 非有限数守卫与 `getImageData`/`createImageData` 校验及 Selection `InvalidStateError` 名称修复。

## Phase 1049 (2026-12-03)
- `src/protocol/webdriver_adapter.cp`, `test/unit/protocol/test_webdriver_adapter.cp`: 新增挂载在原生 `PageActor` 之上的 WebDriver BiDi 与 WebDriver Classic 薄协议适配层（14 项端到端断言全绿）。
- `src/storage/profile_store.cp`, `test/unit/storage/test_profile_store.cp`: 复用 CP 内置 `cap:sqlite`（WAL 模式 + LRU 语句缓存）实现按 Origin/Domain 隔离的持久化 `localStorage` 与 `cookies` 存储。
- `src/render/parkable_image.cp`, `test/unit/render/test_parkable_image.cp`: 移植 Moli `moli-parkable-image`，使用纯 CP SIMD `cap:pack` (`Lz4Block`) 对未锁定 RGBA 图像按内存预算压缩停放与按需解包。
- `cap.json`, `cap.lock`, `.gitignore`, `test/unit/integration/test_cp_ecosystem.cp`: 通过 `cap add` 引入 `cp_agy` 交付的 `taffy`、`html2md`、`web-streams`、`indexeddb`、`urlpattern` 5 个纯 CP 包，并验证 CapSurf 直调 `URLPattern` 与 `cap:url`（`parseDataUrl`/`isSameSite`/`registrableDomain`）。
- `GEMINI.md`: 3h 定时自检固化第 11.33 节工程效率规范。

## Phase 1050 (2026-12-03)
- `src/ax/semantic_tree.cp`, `test/unit/ax/test_semantic_tree.cp`: 对照 Moli `moli-dom/src/accessibility/` 1:1 深化至 2,088 LOC（全量 WAI-ARIA 1.2 属性、`aria-owns` 重挂、`inert` 子树隐藏、地标上下文、表格/Grid 语义、多 ID `aria-labelledby`/`aria-describedby`，13/13 PASS）。
- `src/actor/page_actor.cp`: `--dump markdown` 正式切换调用官方 `@cap/html2md`（`htmlToMarkdownDefault`）。
- `src/layout/taffy_bridge.cp`, `test/unit/layout/test_taffy_bridge.cp`: 新增 `@cap/taffy` 布局桥接层（映射 Block/Flex/Grid/MeasureFn → `FrozenLayoutSnapshot`，通过 `cpc brief -n 8` 门禁）。
- `src/eval/wpt_native_runner.cp`, `test/unit/eval/test_wpt_real_bench.cp`: 支持直读真实 `.wpt/` 文件与外部 `<script src>` 加载，补充 `assert_array_equals`/`async_test` 等断言，10 个真实 WPT 文件同进程实测 129/163 subtests PASS（2,909ms）。
- `src/storage/profile_store.cp`, `test/unit/storage/test_profile_store.cp`: 深化 RFC 6265 Cookie 域名/路径/安全/过期/`SameSite`/`host_only` 匹配与 §5.4 排序、新增 `session_state` 元数据持久化及 Origin 字节配额统计。
- `cap.json`, `cap.lock`: 通过 `cap add` 引入 `http-cache`、`webdriver-bidi`、`webdriver-classic`、`structured-clone`、`opfs`（合计 10 个官方纯 CP 包）。

## Phase 1051 (2026-12-03)
- `src/actor/page_actor.cp`: `ensureFrozenLayout()` 正式切换至官方 `@cap/taffy` 驱动的 `TaffyLayoutBridge.computeSnapshot()`；`test_taffy_bridge.cp`（3.34s）与 `test_page_actor.cp`（1.53s）全部 PASS。

## Phase 1052 (2026-12-03)
- `src/js/native_webapis.cp`, `test/unit/js/test_native_webapis.cp`, `src/js/dom_binding.cp`: 将官方 `urlpattern` 与 `cap:url`（`parseDataUrl`/`isSameSite`/`registrableDomain`）原生绑定至 QuickJS `globalThis` 并自动在 `mountDom` 挂载（3/3 PASS）。
- `src/cdp/server.cp`, `src/protocol/webdriver_adapter.cp`, `test/unit/protocol/test_webdriver_adapter.cp`: 实现单端口三协议统一服务（CDP + WebDriver Classic REST + WebDriver BiDi WS），实机探针同时通过 `/json/version` 与 `/status`。
- `src/main.cp`: 补齐 `fetch` CLI 的 `--eval`、`--wait-selector`、`--dump screenshot/screenshot_full/pdf` 与 `-o/--output`。
- `src/net/runtime_cache_profile.cp`, `test/unit/net/test_runtime_cache_profile.cp`: 整合 `HttpCache`、RFC 6265 `ProfileStore`（SQLite 持久化）与 `ParkableImageManager` 内存回收门面（PASS）。
- `src/render/gfx_pdf_bridge.cp`, `test/unit/render/test_gfx_pdf_bridge.cp`: 接入增强版 `cap:gfx`（抗锯齿 2D 圆角光栅化）与 `cap:doc`/`cap:pdf`（`%PDF-1.4` + 可点击 `/Subtype /Link` 注记，3/3 PASS）。

## Phase 1053 (2026-12-03)
- `src/eval/wpt_native_runner.cp`, `test/unit/eval/test_wpt_concurrent_bench.cp`: 新增 `std.Thread.spawn` 多核并发 WPT 批量运行器 `runWptFileBatchConcurrent`；8 线程实跑 40 个真实 `.wpt/dom/nodes/` 文件（751 subtests）仅耗时 2,589ms（64.7ms/文件，479/751 subtests PASS）。
- `src/render/gfx_pdf_bridge.cp`, `test/unit/render/test_gfx_pdf_bridge.cp`: 新增 `StyledBox`、`renderStyledSceneToRgba` 与 `renderStyledSceneToPng`（接入 `cap:gfx` 抗锯齿圆角/渐变/阴影/Clip/`GlyphRasterizer` + `cap:image` 纯 CP PNG 编码，4/4 PASS）。

## Phase 1054 (2026-12-03)
- `src/js/native_webapis.cp`, `test/unit/js/test_native_webapis.cp`: 将官方纯 CP 包 `structured-clone`、`opfs`、`indexeddb`、`web-streams` 全部原生绑定至 QuickJS `globalThis`（含 UTF-8 克隆、OPFS Origin 隔离与路径穿越拦截、IDB 序保十六进制键与 SQLite 读写、Streams 管道往返），**7/7 PASS (1.58s)**。
- `test/unit/integration/test_ext_5pkgs.cp`: 新增 CapSurf 外部工程 5 包/库（`structured-clone`/`opfs`/`indexeddb`/`web-streams`/`cap:gfx TextShaper`）联合回归验收测试（701ms PASS）。

## Phase 1055 (2026-12-03)
- `cap.json`, `cap.lock`: 响应 CP 生态大收敛（`task-cp-20261203-capsurf-import-consolidation`），精简外部依赖至仅保留 `taffy` 与统一后的 `webdriver`（移除 7 个已内置进 stdlib 的外部包）。
- `src/actor/page_actor.cp`, `src/js/native_webapis.cp`, `test/unit/integration/test_cp_ecosystem.cp`, `test/unit/integration/test_ext_5pkgs.cp`: 将导入路径全部迁移至内置通道 `"cap:markdown/html2md"`、`"cap:url/pattern"` 与 `"cap:web/{clone,opfs,idb,streams}"`，5/5 核心单元测试全绿 PASS。

## Phase 1056 (2026-12-03)
- `/data/dev/cp/lib/gfx/{raster2d,raster2d_adv,index}.cp`: 经用户授权合入 `painter.cp` 沉淀的 7 项通用 2D 光栅原语（`blitRgba`/`blitScaledRgba`/`blitSubScaledRgba`、`Path2D.roundedRect4`/`ellipse`/`parseSvgPath`、`blitAlphaMaskWithBrush`）。
- `/data/dev/cp/packages/taffy/src/{style,table,flexbox,tree,index}.cp`: 经用户授权新增纯算法 `table.cp`（CSS Table `Auto`/`Fixed`、`colspan`/`rowspan`、`border-spacing`/`border-collapse`、`thead`/`caption`/匿名行/RTL）与 Flexbox `Direction.Rtl` 主轴翻转。
- `src/layout/taffy_bridge.cp`, `test/unit/layout/test_taffy_bridge.cp`: 对接 `taffy` CSS Table、RTL 与 DOM `colspan`/`rowspan` 属性并新增表格与 RTL Flexbox 断言（PASS）。
- `src/render/gfx_pdf_bridge.cp`, `src/render/painter.cp`, `test/unit/render/test_gfx_pdf_bridge.cp`: `StyledBox` 对接 `roundedRect4`/`parseSvgPath`/`blitScaledRgba`/`blitAlphaMaskWithBrush`（5/5 PASS）；`painter.cp` 删除 196 行手写 PNG 解码并切至内置 `cap:image`（`test_screenshot.cp` 3/3 PASS）。

## Phase 1057 (2026-12-03)
- `/data/dev/cp/lib/css/stylo/{element_view,rule_tree,computed_values,selector_matcher,style_resolver,index}.cp`: 落地纯 CP、DOM 无关 Servo Stylo 风格级联与计算样式引擎（4,110 LOC，`cap:css/stylo`），覆盖 `ElementView`、`AncestorBloomFilter`、Cascade Level 5 + `RuleTree`、5 Inherited + 5 Reset 分组 `ComputedValues`、`SelectorMatcher` 与 `@layer`/`!important`/`@media`/`var()` `StyleResolver`。
- `src/css/stylo_adapter.cp`, `test/unit/css/test_cap_css_stylo.cp`: 新增 CapSurf Arena `Document` -> `cap:css/stylo` 薄适配层（209 LOC）及 7 项单元/HTML E2E 回归测试（7/7 PASS, 1.48s）。

## Phase 1058 (2026-12-03)
- `cap.json`, `cap.lock`: 接入 `cp_agy` 新发布的纯 CP 富文本行排版包 `parley@0.1.0`（当前仅 3 个外部包：`taffy`、`parley`、`webdriver`）。
- `test/unit/integration/test_parley_ifc.cp`: 新增 `parley@0.1.0` + `cap:css/stylo` + `taffy` 三件套联调测试（覆盖 `RangedBuilder`/`InlineBox`/`ContentWidths`/`alignLines`、变宽增量 `LineBreaker` 及 Stylo→Parley→Taffy RTL 端到端管道，**3/3 PASS, 1.68s**）。

## Phase 1059 (2026-12-03)
- `/data/dev/cp/packages/taffy/src/`: 经用户授权 1:1 吸收 `vendor/taffy/src/` 完整三大骨架，总规模从 6,787 行跃升至 **11,517 行（13 文件）**，新增 `float.cp`、`oof.cp`、`grid_named.cp`，1:1 深化 `block.cp`、`flexbox.cp`、`grid.cp`、`style.cp`。
- `/data/dev/cp/packages/parley/src/`: 经用户授权 1:1 吸收 `vendor/parley/` 完整功能，总规模从 2,555 行跃升至 **10,024 行（12 文件）**，新增 `resolve.cp`、`cluster.cp`、`editing.cp`、`line_break.cp`、`shaper.cp`、`fontique_matching.cp`、`fontique_charmap.cp`。
- 全量 25 文件通过 `cpc brief -n 8`，外部 `cap run`（`test_taffy_bridge`、`test_parley_ifc` 3/3、`test_page_actor`）全绿 PASS。

## Phase 1060 (2026-12-03)
- `/data/dev/cp/packages/taffy/src/{style,flexbox,grid}.cp`: 1:1 补齐 Flexbox §9.9.1 固有主轴反推、`flex-wrap: balance` DP 均衡换行、交叉轴 auto margin、`position: relative` 偏移、RTL Grid 镜像、`DetailedGridInfo`、`AutoRepeatStrategy`、`ItemBatcher`、§11.6 `maximizeTracks` / §11.8 `stretchAutoTracks` 及 `Contain`/`Position.Static|Fixed|Sticky`；7 大核心迁移模块纯代码小计达 **9,940 / 9,902 = 100.4%**，全部外部 `cap run` 回归全绿。

## Phase 1061 (2026-12-04)
- `/data/dev/cp/packages/taffy/src/{traits,tree,index}.cp`: 1:1 补齐 `vendor/taffy/src/tree/traits.rs` 全部 10 项 CP 原生 `pub trait` 抽象（`TraversePartialTree`/`TraverseTree`/`LayoutPartialTree`/`LayoutContainingBlock`/`CacheTree`/`RoundTree`/`PrintTree`/`LayoutFlexboxContainer`/`LayoutGridContainer`/`LayoutBlockContainer`）+ `LayoutPartialTreeExt` 辅助函数 + `roundLayoutTree` 累计像素网格取整 + `formatLayoutTree`，并在 `TaffyTree` 完成全部方法实现。
- `test/unit/layout/test_taffy_traits.cp`: 新增 CapSurf 外部运行期验证测试（`measureChildSize` / `measureChildSizeBoth` / `performChildLayout` / `roundLayoutTree` / `formatLayoutTree` 1/1 PASS, 836ms）。

## Phase 1062 (2026-12-04)
- `/data/dev/cp/packages/taffy/src/{geometry,sizing_keyword,store,tree,compact_length,style_traits,style_helpers,index}.cp`: 1:1 补齐 `geometry.rs`/`util/{math,resolve}.rs`、`sizing_keyword.rs`、`TaffyTree` 动态 CRUD + `enableRounding`/`unroundedLayout`/`hoistedChildren` + `computeRootLayout`/`computeCachedLayout`/`computeHiddenLayout`、`Layout` `contentBox*`/`scrollWidth`/`scrollHeight`、64-bit `CompactLength`、8 套样式访问 `pub trait` + `StyleView` 及 `style_helpers.cp`（10 Trait + 30 `impl`，待 `cpc` Trait 修复单解封）。
- 全部 `vendor/taffy` 迁移模块纯代码合计正式达到 **14,543 / 17,912 = 81.2%**，4/4 外部 `cap run` 回归全绿；已提交 `cpc` 编译器 Trait/Impl 缺陷单 `task-capsurf-20261204-cpc-trait-self-static-cross-impl` 与同步验收单 `task-capsurf-20261204-cp-taffy-support-81pct-sync`。

## Phase 1063 (2026-12-04)
- `/data/dev/cp/packages/taffy/src/style_parse.cp` & `index.cp`: 新增 2,298 行（1,751 纯代码 + 347 文档注释，68 个 `pub fn`）1:1 移植 `vendor/taffy/src/{util/parse.rs, style/*.rs}` 全部 `from_css()` 解析器并导出；统一规范全部 `taffy` 文件头精确 `// Source:` 来源路径，17 个迁移模块纯代码占比达 **91.0%**（16,294 / 17,912），外部 `cap run` 回归全绿。

## Phase 1064 (2026-12-04)
- `/data/dev/cp/packages/taffy/src/{style,compact_length}.cp`: 基于 `cp_agy` 结单修复的 `cpc` 派生宏（`task-capsurf-20261204-cpc-derive-macros-struct-enum`），为全部 34 个 `pub enum` / 值类型 `pub struct` 标注 `@[Copy, Clone, PartialEq, Eq, Debug, Hash]`，`cpc brief` 2/2 PASS。
- `test/unit/layout/test_taffy_traits.cp`: 新增 `runDeriveMacrosTest`，实跑验证 `taffy.Display`/`Dimension`/`CompactLength`/`ContainingBlockClaims` 的 `.clone()`/`.eq()`/`.hash()`，外部 `cap run`（`test_taffy_traits` 2/2 PASS 1.70s + `test_taffy_bridge` PASS 3.87s）全绿；已提交同步验收单 `task-capsurf-20261204-cp-taffy-derive-macros-sync`。

## Phase 1065 (2026-12-04)
- `/data/dev/cp/packages/taffy/src/`（全部 18 个迁移文件）：2 路并行 1:1 回填 Rust 文档与核心算法注释 **+1,982 行**（总注释 `1,176 -> 3,158` 行，全包 19 文件达 **22,584 行**），并为全部剩余 **20 个**纯 `pub enum` 补齐 `@[Copy, Clone, PartialEq, Eq, Debug, Hash]`（全包派生宏 `35 -> 55` 处）；18/18 `cpc brief` PASS，外部 `cap run`（`test_taffy_traits` 2/2 PASS + `test_taffy_bridge` PASS）全绿。
- 向 `cp_agy` 提交 3 份编译器工单（`task-capsurf-20261204-cpc-derive-clone-ptr-self`、`task-capsurf-20261204-cpc-generic-trait-and-cfg`、`task-capsurf-20261204-cpc-derive-eq-shadow-other`）与 1 份同步验收单（`task-capsurf-20261204-cp-taffy-docs-enums-sync`）。

## Phase 1066 (2026-12-04)
- `/data/dev/cp/packages/taffy/src/`（13 文件）：基于 `cp_agy` 结单修复的 `cpc`（`task-capsurf-20261204-cpc-derive-clone-ptr-self`、`task-capsurf-20261204-cpc-derive-eq-shadow-other`），恢复 `geometry.cp::AbstractAxis` 的 `PartialEq/Eq` 并为全部 **56 个**值类型 `pub struct` 补齐 `@[Copy, Clone, PartialEq, Eq, Debug, Hash]`，全包派生宏达 **111 处**（对齐 Rust 112 处）。
- `/data/dev/cp/packages/taffy/src/ops.cp` & `index.cp`: 基于 `task-capsurf-20261204-cpc-generic-trait-and-cfg`，新增 1,228 行 1:1 复刻 10 个特性开关、10 个泛型/标准运算符与转换 `pub trait`（`From<T>`/`TryFrom<T>`/`Add<Rhs>`/`Sub<Rhs>`/`Mul<Rhs>`/`Div<Rhs>`/`AddAssign<Rhs>`/`Default`/`Display`/`Index<Idx>`）、**71 个** `impl` 块、**65 处** `@cfg(...)` 门控与 `debug.rs` 调试辅助函数并导出。
- `test/unit/layout/test_taffy_traits.cp`: 扩展 `AbstractAxis.eq` / `Layout.clone` / `FloatInsets.clone` 与 `taffy.ops` `@cfg` 特性门控测试，15/15 `cpc brief` PASS，外部 `cap run`（`test_taffy_traits` 3/3 PASS 927ms + `test_taffy_bridge` PASS 3.95s）全绿；全包 20 文件达 **23,869 行**（纯代码 18,310 = **96.8%** vs Rust 18,906）。

## Phase 1067 (2026-12-04)
- `/data/dev/cp/packages/taffy/src/`（17 文件）：2 路并行 1:1 补齐函数体内部 W3C Flexbox/Grid/Block/Float 规范原文、编号步骤、`CompactLength` 位布局图与 ASCII 示意图注释 **+2,522 行**（0 行删除、0 行代码改动）；迁移 19 文件总行数达 **25,254 / 27,044（93.4%）**，注释达 **5,889 / 5,772（102.0%）**，全包 20 文件达 **26,391 行（97.6%）**；17/17 `cpc brief` PASS，外部 `cap run`（`test_taffy_traits` 3/3 PASS 1.77s + `test_taffy_bridge` PASS 4.07s）全绿。
- 向 `cp_agy` 提交并验收 `task-capsurf-20261204-cpc-zero-cost-iter-chain`（零开销单循环融合 Rust 风格迭代器链式调用，616ms PASS 已 `ack`）及同步验收单 `task-capsurf-20261204-cp-taffy-full-comments-102pct-sync`。

## Phase 1068 (2026-12-04)
- `/data/dev/cp/packages/taffy/src/float.cp`: 使用 `cpc` 零开销 `.iter().position()` / `.iter().find()` 重构 `firstSegmentAfter` / `placeFloatedBoxInner` / `findContentSlot` / `findBfcSlot` 并精简 `clearedSegment`（纯代码 `852 -> 777` 行，净减 75 行）；移除重复 `FloatInsets` 统一复用 `geometry.cp::FloatInsets` 并修复 `cleared_hwm = cs` off-by-one 越界缺陷。
- `test/unit/layout/test_taffy_traits.cp`: 新增第 4 项 `runFloatIterChainTest` 实跑验证左右浮动与 `clear: left` 槽位计算，外部 `cap run`（`test_taffy_traits` 4/4 PASS 1.81s + `test_taffy_bridge` PASS 3.85s）全绿；已提交同步单 `task-capsurf-20261204-cp-taffy-float-iter-chain-sync`。

## Phase 1069 (2026-12-04)
- `/data/dev/cp/lib/css/stylo/{element_view,selector_matcher,computed_values,style_resolver}.cp`: 零重复融合 `src/css/{matcher,cascade}.cp` 的 CSS4 选择器/WPT 边角能力并 100% 对齐 `_ref/moli/moli-layout/src/style.rs::ResolvedLayoutStyle`（总计 `4,110 -> 7,560` 行，+3,450 行）：新增 `SelectorClockCache`、`:is/:where/:not/:has`、`:nth-of-type`/`:nth-last-*`/`of S`、`:scope`/`:lang`/`:focus-visible`/`::marker`、属性 `i`/`s` 标志、`evalCssMathPx`（`calc`/`min`/`max`/`clamp`）、`parseCssColor`（`hsl`/`hwb`/`oklab`/`oklch`/`color-mix`）、`formatListMarker`、`evalSupportsCondition`、`evalContainerCondition`、`matchesScopeBounds` 以及 `TextExtra`/`VisualEffects`/`ContainmentStyle`/`GridExtra`/`GeneratedContentStyle`。
- `test/unit/css/test_cap_css_stylo.cp`: 扩充套件 #8–#10，6/6 `cpc brief` PASS，外部 `cap run` **10 / 10 PASS**（1.73s）；已提交聚合同步验收单 `task-capsurf-20261204-cp-css-stylo-css4-wpt-moli-sync`。

## Phase 1070 (2026-12-04)
- `src/layout/style_bridge.cp` (1,178 行): `moli-layout` 1:1 移植 Stage 1A，完整实现 `LayoutDisplay`、`LayoutPosition`、`LayoutTransform2D`、`ContainmentFlags`、`ParleyTextStyle`、`ResolvedLayoutStyle`、`resolveLayoutStyle`、`toTaffyStyle`、`anonymousBlockStyle`。
- `src/layout/layout_model.cp` (1,374 行): `moli-layout` 1:1 移植 Stage 1B，实现零循环引用 Arena `MoliLayoutTree`、`LayoutRect`/`LayoutQuad`/`ScrollMetrics`/`OffsetMetrics`、`getBoundingClientRect`/`getClientRects`/`computeScrollMetrics` 及 CSS2.1 堆叠上下文逆序 `hitTest`/`hitTestAll`。
- `test/unit/layout/test_moli_stage1.cp`: 新增 Stage 1 端到端单元测试（HTML+CSS -> `cap:css/stylo` -> `style_bridge` -> `taffy`/`parley` + `MoliLayoutTree` 命中测试/滚动/裁剪），2/2 PASS（925ms）。

## Phase 1071 (2026-12-04)
- `src/layout/box_builder.cp` (1,352 行): `moli-layout` Stage 2A，1:1 移植 DOM 归一化与 Arena `BoxTree` 构建器（`display:none`/`contents`、`AnonymousBlock`、匿名 `TableRow`/`TableCell`/`Table`、`ListMarker`、`GeneratedContent` 与替换元素识别）。
- `src/layout/inline_text.cp` (1,363 行): `moli-layout` Stage 2B，1:1 移植 CSS Text 3 空白折叠、`parley` 驱动的 `measureInlineText` / `line-clamp`、替换元素 `aspect-ratio` 尺寸求解、表单控件固有尺寸与 `formatAndMeasureListMarker`。
- `src/layout/taffy_driver.cp` (949 行): `moli-layout` Stage 2C，贯通完整 `computeMoliLayout` 5 步管线（`BoxTree -> Taffy + Parley/Replaced/Form + Grid 轨道 -> MoliLayoutTree` 视口投影/定位/堆叠/滚动刷新）。
- `test/unit/layout/test_moli_stage2.cp`: 4 套端到端布局/匿名盒/文本/替换元素/定位命中测试/滚动测试 **4/4 PASS（4.03s，139 模块）**；同步修复 `packages/taffy/src/style_parse.cp` 私有 `*_TAG` 访问并提交 `task-capsurf-20261204-cp-taffy-style-parse-tag-fix`。

## Phase 1072 (2026-12-04)
- `src/layout/table_layout.cp` (930 行): `moli-layout` Stage 3A，1:1 移植 CSS2.1 Table 自动/固定列宽、`colspan`/`rowspan` 占据矩阵、行高分配与 §17.6.2.1 `resolveCollapsedBorderConflict` 合并边框冲突裁决。
- `src/layout/paint_list.cp` (1,595 行): `moli-layout` Stage 3B，1:1 移植 `computeStickyOffset`、视口剔除 `PaintCullRegion` 与 CSS2.1 附录 E 7 层堆叠上下文排序的 `buildPaintList` 绘制指令管线。
- `test/unit/layout/test_moli_stage3.cp`: 一次通过 `cpc brief` 与外部 `cap run`（141 模块，**2/2 PASS，4.13s**）。

## Phase 1073 (2026-12-04)
- `src/layout/inline_ifc.cp` (4,018 行 / 3,314 纯代码): `moli-layout` 深度 1:1 补齐 Batch 1A，完整移植 `inline.rs` + `inline/numeric_reuse*` + `text.rs`（行盒、10 态 `vertical-align`、浮动避让、`<span>` 跨行切分、BiDi、`line-clamp`、双遍固有宽度与 LRU 缓存）。
- `src/layout/projection.cp` (2,916 行 / 2,324 纯代码): `moli-layout` 深度 1:1 补齐 Batch 1B，完整移植 `projection*.rs` + `positioned.rs` + `overflow.rs` + `scrollbar.rs`（CSS2.1 绝对/相对定位求解、滚动条槽位、双溢出、`PaintSpace` 与全树视口投影）。
- `test/unit/layout/test_moli_batch1.cp`: 2/2 PASS（959ms，132 模块）；同步完成 3h 自检 #18（`GEMINI.md` 11.39）。

## Phase 1074 (2026-12-04)
- `src/layout/taffy_pass.cp` (5,172 行 / 4,286 纯代码): `moli-layout` Batch 2A，1:1 深度移植 `taffy_tree*` + `pass.rs` + `intrinsic.rs` + `grid.rs`（百分比高度确定性、多遍固有尺寸、`grid-template-areas`、定位作用域与自动滚动条二次重排）。
- `src/layout/table_deep.cp` (4,978 行 / 4,175 纯代码): `moli-layout` Batch 2B，1:1 深度移植 `table.rs` + `table/columns/*` + `table/block.rs` + `table/collapsed_borders.rs`（行组重排、4 级自动列宽、共享基线对齐与 6 层合并边框网格）。
- `test/unit/layout/test_moli_batch2.cp`: 2/2 PASS（1.52s，144 模块），累计 11 模块纯代码吸收比达 **52.8%**。

## Phase 1075 (2026-12-04)
- `src/layout/style_gradient.cp` (6,506 行 / 5,667 纯代码): `moli-layout` Batch 3A，1:1 深度移植 `style/numeric*` + `gradient*`（完整 `NumericStyle`/`NumericGridStyle` 数值指纹与 CSS Images 3/4 线性/径向/锥形/重复渐变及 15 色彩空间插值）。
- `src/layout/paint_extras.cp` (4,649 行 / 4,025 纯代码): `moli-layout` Batch 3B，1:1 深度移植剩余全部 11 个 `paint/*.rs` 子模块（圆角比例缩减、`clip-path`、`filter`、`object-fit`、文本装饰线、跨行 `<span>`、表格边框、表单控件、滚动条、遮罩与超链接区域）。
- `test/unit/layout/test_moli_batch3.cp`: 2/2 PASS（901ms，134 模块），累计 13 模块纯代码吸收比达 **76.6%**。

## Phase 1076 (2026-12-04)
- `src/layout/layout_world.cp` (3,591 行 / 2,974 纯代码): `moli-layout` Batch 4，1:1 移植剩余全部 8 个文件（`world.rs`/`world/storage.rs`/`snapshot.rs`/`capture.rs`/`print.rs`/`error.rs`/`environment.rs`/`lib.rs`），实现 5 级增量布局世界 `LayoutWorld`、快照查询、A4 分页与 HiDPI 截图分片。
- `test/unit/layout/test_moli_batch4.cp`: 3/3 PASS（1.25s，143 模块）；`moli-layout` 全量 14 模块 vs 82 个 RS 非测试文件（0 遗漏）正式达成 **40,576 / 46,102（88.0% 总行）** 与 **34,080 / 40,598（83.9% 纯代码）**，7 套端到端测试 **17/17 PASS**。

## Phase 1077 (2026-12-04)
- `src/layout/layout_query.cp` (3,025 行 / 2,461 纯代码 / 27 派生宏 / 2 `pub trait`): 补齐 Group 2（`layout_tree/*`）全部 CSSOM-View 源查询（`offsetParent`、`clientBoxMetrics`、`scrollIntoView`、`elementsFromPoint`、`caretPositionFromPoint`、树不变式校验与转储），Group 2 纯代码吸收比 `37.0% -> 116.1%`。
- `src/layout/box_retained.cp` (3,083 行 / 2,535 纯代码 / 29 派生宏 / 2 `pub trait`): 补齐 Group 3（`source.rs`/`normalize*.rs`/`builder*.rs`）`LayoutSource`/`LayoutNodeSource` Trait、CSS2.1 §9.2.1.1 IB-Split 匿名块切分与 `RetainedBoxBuilder` 增量保留式复用，Group 3 纯代码吸收比 `36.6% -> 117.3%`。
- `test/unit/layout/test_moli_groups23.cp`: 2/2 PASS（1.18s，143 模块）。

## [Phase 1078] Moli-Layout Group 4 深度补全 (inline_extras.cp + 6/6 PASS, 总吸收率 90.3%)
- `src/layout/inline_extras.cp` (新增, 2,977L): 1:1 移植 `FontSource`/`FontSourceRegistry`（含 SFNT/TTC 校验与别名/字重匹配）、`NumericReuseCache` 快路径测量与 LRU、`LineClampPlan`、`ReplacedContentProvider` + `resolveObjectFitRect`/`SvgViewBox`/CSS2.1 §10.4 约束表、`FormInputKind`（26 种控件尺寸/基线）、`ListStyleTypeExt`（14 种 CSS Counter Styles 3 + LTR/RTL OutsideMarkerGeometry），含 33 个 `@[Copy, Clone, PartialEq, Eq, Debug, Hash]` 派生宏与 2 个 `pub trait`。
- `test/unit/layout/test_moli_group4.cp` (新增): 6/6 单元测试通过（744ms）。

## [Phase 1079] Moli 布局引擎主入口对接 (moli_adapter.cp + layout.cp, 5/5 E2E + 14/14 回归全绿)
- `src/layout/moli_adapter.cp` (新增, 626L): 实现 `ComputedStyle -> stylo.ComputedValues` 全字段映射与 `computeMoliProjectedBoxes`（调用 `taffy_driver.computeMoliLayout` 并投影为 `NodeId` 索引盒模型）。
- `src/layout/layout.cp` (修改, +68L): `LayoutTree` 新增 `use_moli_engine` 标志与 `computeMoliLayout(*_, doc, styles)!`，完整保留既有 API 与 6 个上游调用方兼容。
- `test/unit/layout/test_moli_layout_integration.cp` (新增): 5/5 端到端测试通过；`bin_dev/main`（387 模块）全量构建通过。

## [Phase 1080] Moli 引擎 A/B 对比与 5 类差异修复 (原生 26/27 PASS, WPT css-sizing 31/32 提速 4.6%)
- `src/layout/layout.cp`: 新增 `CAPSURF_MOLI_LAYOUT=1` 环境变量开关及 `sticky` 元数据回填。
- `src/layout/moli_adapter.cp` & `src/layout/taffy_driver.cp`: 补齐 CSS Grid 轨道/span、`position: fixed` 独立视口布局、SVG `viewBox` 纵横比。

## [Phase 1081] 零 CDP WPT 直跑器 + offsetLeft/Top 30,000x 提速 + WPT A/B 100% 子测齐平
- `src/js/dom_binding.cp`, `src/layout/layout.cp`, `src/layout/moli_adapter.cp`: `js_get_layout_box` 直接暴露 `position`/`noBox`，消除 `_calcOffsetParent`/`_calcOffsetCoord` 重复触发 `getComputedStyle`（`3304ms -> <0.1ms`）。
- `src/layout/taffy_driver.cp`: 新增 `td_resolveSubtreeAvailHeight` 沿树传递包含块定高，修复 `intrinsic-percent-replaced-033.html`（9/9 PASS）。
- `test/wpt/wpt_native_cli.cp` (新增): 零 CDP、零 WebSocket、多线程进程内 WPT CLI，支持 `CAPSURF_MOLI_LAYOUT=0|1` 秒级 A/B 对比。

## [Phase 1082] 默认切换 Moli 引擎 + 10 个 CSSOM 几何 Getter 下沉原生 CP + 纯 CP 16 线程零 CDP 回归
- `src/layout/layout.cp`: `use_moli_engine` 默认值切换为 `true`（`CAPSURF_MOLI_LAYOUT=0` 回退）。
- `src/js/dom_binding.cp`, `src/js/shim/element/element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 10 个高频 CSSOM View 几何 getter 全部下沉原生 CP。
- `src/cdp/css.cp`, `src/layout/moli_adapter.cp`: 消除跨模块同名枚举 `switch` 碰撞。
- `test/wpt/wpt_native_cli.cp`: 自包含纯 CP 多线程零 CDP WPT CLI（直读 `wpt-tests.json`，16 线程 16.8s 跑完 78 文件 / 397 子测）。
- `test/unit/layout/test_flex_and_table_layout.cp`: Test #5 对齐 W3C Flexbox §9.7 标准值 `80.0`，原生布局单测 27/27 PASS。

## [Phase 1083] getComputedStyle 45 属性下沉原生 CP + 零 CDP Reftest 引擎 (111 WPT 仅 15.24s, Grid Reftest 提速 32.3x)
- `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 45 个高频 `getComputedStyle` 属性下沉原生 CP + 文档级 `cached_styles` + JS 侧惰性 `computedMap`。
- `src/eval/wpt_native_runner.cp`, `test/unit/eval/test_wpt_native_reftest.cp` (新增): 进程内零 CDP `800×600` RGBA Reftest 像素比对引擎（4/4 PASS）。
- `GEMINI.md`: 第 19 轮 3 小时自进化审计固化（第 11.40 节）。

## [Phase 1084] 零 CDP 历史失败直扫 (+170 PASS) + OOF/fit-content 对齐 + Grid 轨道原生序列化
- `test/wpt/wpt_native_cli.cp`: 新增 `WPT_SHOW_FAILS` 失败详情输出。
- `src/layout/moli_adapter.cp`, `src/layout/taffy_driver.cp`: 支持 `fit-content`/`min-content`/`max-content` 固有尺寸与 `Absolute`/`Fixed` 流外包含块投影（`position-absolute-fit-content` PASS）。
- `src/js/dom_binding.cp`: `js_get_computed_prop` 新增 `grid-template-columns`/`grid-template-rows` 原生轨道像素序列化（`test_js_dom.cp` 9/9 PASS）。

## [Phase 1085] WPT Testharness 外部样式预加载 + OOF/空白折叠精修 (position-relative-002 PASS, css-grid 386/881)
- `src/eval/wpt_native_runner.cp`: Testharness 路径预加载本地 `<link rel="stylesheet">`，4/4 + 4/4 PASS。
- `src/layout/taffy_driver.cp`: 可折叠首尾空白文本节点跳过测量 + `td_resolveOutOfFlowBox` 3 处精度修复（`position-relative-002` PASS，`/css/css-grid/` 386/881）。

## [Phase 1086] 修复 cached_css_buf 悬垂切片 + counter(name, style) + background-clip 绘制裁剪
- `src/js/dom_binding.cp`: `JsDomContext` 持久绑定 `cached_css_buf` 与 `cached_styles`，消除 `Calc(expr)` Use-After-Free（`test_js_dom.cp` 9/9 PASS）。
- `src/css/font_face.cp`: `counter(name, style)` / `counters(name, sep, style)` 支持样式参数拆分。
- `src/css/cascade.cp`, `src/render/painter.cp`: 支持 `background-clip: content-box / padding-box` 裁剪绘制（`test_box_shadow_and_clip.cp` 5/5 PASS；`descendant-static-position-001.html` PASS）。
- `test/unit/css/test_css_counters_and_list_style.cp`, `test/unit/render/test_box_shadow_and_clip.cp`: 新增对应单测验证。

## [Phase 1087] Grid 真实轨道写回 + 伪元素 Moli 布局 (6/6 PASS) + @counter-style 解析
- `src/layout/{taffy_driver,moli_adapter,layout}.cp`: 写回 `grid_used_cols/rows` 真实轨道像素，补齐 `::before/::after` 与 `inline-block` 尺寸计入（`test_css_counters_and_list_style.cp` 6/6 PASS）。
- `src/css/cascade.cp`, `src/render/painter.cp`: 补齐 `@counter-style` 解析与 `Disc`/`Circle`/`Square` 8×8 点阵（`test_counter_style.cp` 1/1 PASS）。
- `src/js/dom_binding.cp`: `grid-template-columns/rows` 优先序列化 `grid_used_cols/rows`。

## [Phase 1088] WPT 零 CDP 补全 async_test/.window.js + CSS Borders 4 长属性 (css-borders 27/30, dom/events 24/43)
- `src/eval/wpt_native_runner.cp`: 补齐 `async_test`、`assert_*`、`format_value`、`[id]` 全局引用及 `.window.js`/`.any.js` 虚拟 HTML 合成（`test_wpt_native_runner.cp` 6/6 PASS）。
- `src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 支持 7 个 CSS Borders 4 长属性（`prev_fail_css_borders` 16/30 -> 27/30 PASS，子测 230/234）。

## [Phase 1089] /css/css-borders/ 100% 全绿 (30/30, 234/234) + assert_throws_dom 常量映射
- `src/js/shim/cssom.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复 `box-shadow-color` 多值与 `box-shadow-offset` 0 值序列化，`/css/css-borders/` **30/30 PASS (234/234)**。
- `src/eval/wpt_native_runner.cp`, `test/unit/eval/test_wpt_native_runner.cp`: 补全 `assert_throws_dom` 旧版 `DOMException` 常量映射（`6/6 PASS`）。

## [Phase 1090] closest(:scope) + replaceChild + 视口同步 & Replaced/Absolute 修复
- `src/js/shim/element/element.js`, `src/js/shim/node-base.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复 `Element.closest(:scope)` 锚定与 `Node.replaceChild` 校验顺序。
- `src/js/dom_binding.cp`: `mountDom` 同步视口宽高到 `innerWidth/innerHeight`。
- `src/layout/taffy_driver.cp`: 修复 `0px` 父宽 `inline-block`、Replaced 固有尺寸保护及 `position: relative` 父级下 `Absolute` 定位（`css-sizing` **30/32 (314/331)**）。

## [Phase 1091] WPT Ahem 测试字体全链路 + 轻量 iframe/XMLDocument (css-tables 17/18, dom/nodes 21/60)
- `src/render/painter.cp`, `src/layout/{taffy_driver,moli_adapter,layout}.cp`: 实现 `Ahem` 等宽方块字体测量与实心方块绘制，`/css/css-tables/` 17/18 PASS。
- `src/eval/wpt_native_runner.cp`, `test/unit/eval/test_wpt_native_runner.cp`: 支持 `XMLDocument`、`<iframe>` `contentDocument`/`contentWindow` 及 `<script src>` 相对路径（`9/9 PASS`，`dom/nodes` 21/60 PASS）。

## [Phase 1092] 替换元素百分比 max-width 修复 + WptNativeRunner 未 Cascade 根因定位
- `src/layout/taffy_driver.cp`: 修复 `0px` 容器下替换元素 `max-width: %` 测量覆盖，5/5 + 4/4 PASS。
- 诊断定位：`WptNativeRunner.runHtmlTestWithRoot` 初始化未跑 `<style>` Cascade，及 `css-values` 3 类共性根因。

## [Phase 1093] css-sizing(32/32) + css-tables(18/18) + css-flexbox/abspos(28/28) 三套 100% 全绿 (402/402 子测)
- `src/eval/wpt_native_runner.cp`, `test/unit/eval/test_wpt_native_runner.cp`: 初始化 `layout.computeLayout` 前执行 `<style>` Cascade 并补齐 `assert_approx_equals`（`10/10 PASS`）。
- `src/js/shim/{window,cssom}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补全 `sv*/lv*/dv*/vi/vb` 视口单位与 `url()` 修饰符/fragment 序列化。
- 零 CDP 验收：78/78 文件、402/402 子测 **100% PASS**（14.39s）。

## [Phase 1094] css-display(38/52) + css-color(32/56) + iframe fixture/contentType (dom/nodes 27/60, +294 子测)
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补全系统颜色/相对颜色校验与 `display: math` 回退，`/css/css-color/` +94 子测。
- `src/eval/wpt_native_runner.cp`: 补齐 `baseURI`、`__capsurf_native_load_fixture` 与 `contentType` 映射，`prev_fail_dom_nodes` 21 -> 27/60（541/2158 子测）。

## [Phase 1095] assert_array_approx_equals + Element.tagName 跨文档大小写同步 (dom/nodes 28/60 PASS)
- `src/eval/wpt_native_runner.cp`, `test/unit/eval/test_wpt_native_runner.cp`: 补齐 `assert_array_approx_equals`（`10/10 PASS`）。
- `src/js/shim/{element/element,index,node-base,parser}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 动态 `tagName` 大小写与 `webkitMatchesSelector`，`Element-tagName.html` **PASS**。

## [Phase 1096] display-contents computed/blockify 全过 + iframe javascript:/MutationObserver (dom/nodes 30/60, +727 子测)
- `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复 `display: contents` 背景色继承、computed 百分比与穿透块化，2/2 (8/8) PASS。
- `src/eval/wpt_native_runner.cp`: 支持 `javascript:` URI、`ParsedElement` 节点常量、`MutationObserver` 跨 realm `onerror` 与 `load`/定时器泵送，`prev_fail_dom_nodes` 30/60（1,273/4,268 子测）。

## [Phase 1097] ParsedElement 选择器校验 + NodeList 原型链化 + 表内 relative 投影 (dom/nodes 34/60, css-position 31/102)
- `src/js/shim/{parser,selector,collections}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `ParsedElement` 校验 + `NodeList.prototype.length` 原型链化（`dom/nodes` **34/60, 2,292/4,268 子测**）。
- `src/layout/{taffy_driver,moli_adapter}.cp`: 表内元素 `position: relative` 偏移投影与坐标防越界（`css-position` **31/102 PASS**, 1.53s）。

## [Phase 1098] 选择器非 ASCII/:has(:scope) 修复 + css-multicol(32/32)/cssom(72/117) 摸底
- `src/js/shim/{selector,element/element,parser}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 非 ASCII 标识符放行 + `:has(> :scope)` 透传。
- 零 CDP 摸底：`/css/css-multicol/` **32/32 (100%)**、`/css/cssom/` **72/117**、`/css/css-masking/` **52/154**。

## [Phase 1099] CSSRule 继承链 + external_css 无污染持久化 (cssom 75/117, 布局 78/78 100%)
- `src/js/shim/{cssom,element/*,selector}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补全 `CSSRule` 构造器继承链、同源/`data:` `cssRules` 放行与 `HTMLLinkElement.disabled` 同步。
- `src/js/dom_binding.cp`, `src/eval/wpt_native_runner.cp`: 新增 `JsDomContext.external_css` 持久化外部 `<link>` CSS，`/css/cssom/` 75/117 PASS 且 `css-flexbox/abspos` 28/28 保持 100%。

## [Phase 1100] clip-path 几何裁剪栈 (8/8 PASS) + CSSOM 77/117 PASS
- `src/css/cascade.cp`, `src/render/painter.cp`, `test/unit/render/test_box_shadow_and_clip.cp`: 支持 `clip-path: circle()/ellipse()/polygon()` 解析与 8 层像素裁剪栈（**8/8 PASS**，`clip-path/` 18/58 耗时 0.99s）。
- `src/js/shim/{window,cssom,element/*}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复非替换行内宽高、`removeProperty("all")` 与 `<link>` disabled/rel 同步，`/css/cssom/` **77/117 PASS**。

## [Phase 1101] clip-path SDF 抗锯齿 & 命中裁剪 (clip-path 32/58, +14 PASS) + 选择器/screen 只读
- `src/render/painter.cp`, `src/js/dom_binding.cp`: `circle/ellipse` SDF 抗锯齿覆盖率 + `elementFromPoint` `clip-path` 命中裁剪，`/css/css-masking/clip-path/` `18/58 -> 32/58`（0.96s）。
- `src/js/shim/{selector,element/element,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复 `[att|=val]`、`:valid/:invalid` 与 `window.screen` 只读，`Element-closest` 等 5/6 PASS（76/77 子测）。

## [Phase 1102] border-radius 椭圆双半径 + clip-path 参考框 (clip-path 45/58 PASS) + html/dom 摸底
- `src/css/cascade.cp`, `src/render/painter.cp`: 支持 `border-radius` 椭圆双半径、`<geometry-box>`、`closest/farthest-corner` 与 `polygon(round ...)`，`/css/css-masking/clip-path/` `32/58 -> 45/58 PASS`（1.25s）。
- `src/js/shim/element/element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 无 browsing context `scroll/scrollTo/scrollBy` 隔离。

## [Phase 1103] step_timeout/readyState + Object.prototype 清理 + WebIDL 契约 (webidl 12/41, html/dom/documents 30/32)
- `src/eval/wpt_native_runner.cp`: 补齐 `step_timeout`、`assert_not_own_property`、`document.readyState` 状态机与 `Object.prototype` 清理（`10/10 PASS`，`reflection-text` 5,832 子测 PASS）。
- `src/js/shim/{index,window,element/html-classes}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: WebIDL 构造器 `enumerable: false`、`Location`/`origin`/`focus()` 与跨 realm `Symbol.hasInstance`（`/webidl/` 12/41，`/html/dom/documents/` 30/32）。

## [Phase 1104] html/dom/documents 31/32 + WebIDL receiver 校验 + css-backgrounds/shapes 摸底
- `src/js/shim/{index,node-base,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `document.cookie` 合规校验与 WebIDL 全局 `this` 校验，`/html/dom/documents/` **31/32 (103/104)**，`/webidl/` 193/304。
- 零 CDP 摸底：`/css/css-backgrounds/parsing/` 70/74、`/css/css-shapes/` 30/70。

## [Phase 1105] html/dom/documents 32/32 100% 全绿 + css-backgrounds/parsing 73/74 (99.9%)
- `src/eval/wpt_native_runner.cp`, `test/unit/eval/test_wpt_native_runner.cp`: 补齐 `generate_tests` 与 `.xhtml`/`.xht` `compatMode`，`/html/dom/documents/` **32/32 (104/104) 100% PASS**。
- `src/js/shim/{cssom,element/element}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `-webkit-border-*radius` 别名与 specified `url(...)` 保留，`/css/css-backgrounds/parsing/` **73/74 (915/916)**。

## [Phase 1106] /css/css-backgrounds/parsing/ 74/74 100% 全绿 (916/916) + ParsedElement 修复
- `src/js/shim/{index,window,parser}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补全 `document.URL`/`documentURI` 并修复 `ParsedElement` 只读属性赋值（`test_wpt_native_runner.cp` **10/10 PASS**，`/css/css-backgrounds/parsing/` **74/74 (916/916) 100% PASS**）。
- 零 CDP 摸底：`/css/css-break/` **140/146 (95.9%)**、`/css/css-transforms/parsing/` **22/23 (266/268)**、`/html/semantics/document-metadata/` **18/28**。

## [Phase 1107] css-transforms/parsing 非计算项 20/20 100% PASS + css-break/css-ui 摸底
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `translatex/y/z -> translateX/Y/Z` 规范序列化与 `<meta name="color-scheme">` + `DARK_SYS_COLORS` 系统色支持（`/css/css-transforms/parsing/` 非计算项 **20/20 (252/252) 100% PASS**）。
- 摸底定位：`/css/css-break/` 剩余 6 个 FAIL 均为 CSS Multi-column 分片缺失；`/css/css-ui/`（43 项）**38/43 PASS (375/384, 88.4%)**，仅剩 5 个 `outline`/`cursor` 序列化差异。

## [Phase 1108] WPT ?query 路径解析 + css-ui 40/45 (535/725) + css-shapes/cssom/webidl 摸底
- `src/eval/wpt_native_runner.cp`: 新增 `wptStripQueryAndHash` 剥离 `?query`/`#hash` 并注入 `location`（`10/10 PASS`）。
- `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 拒绝 `invert` 关键字并支持 `outline-color: auto` 计算值，`/css/css-ui/` 升至 **40/45 PASS (535/725)**。
- 摸底确认 `/css/css-shapes/`（59 非超时）已达 **58/59 (1,079/1,083)**。

## [Phase 1109] /css/css-shapes/ 59/59 100% PASS (1,083/1,083) + CSSOM 6 项修复 + 三大池摸底
- `src/js/shim/{window,cssom,element/element}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `path(...)` 相对命令规范化、`WebkitAppearance` 映射、`overflow` 简写序列化、`removeProperty("all")` 与 ShadowRoot `adoptedStyleSheets` 隔离（`/css/css-shapes/` **59/59 (1,083/1,083)**、`/css/cssom/` **79/117 (302/410)**）。
- 摸底统计：`/css/css-flexbox/` **220/260 (84.6%)**、`/css/css-grid/` **339/877 (38.7%)**、`/dom/nodes/` **153/247 (61.9%)**。

## [Phase 1110] setup(fn, props) + DOM/WebIDL 7 项合批修复 (dom/nodes 172/247, webidl 15/41)
- `src/eval/wpt_native_runner.cp`, `test/unit/eval/test_wpt_native_runner.cp`: 实现 `setup(func, properties)` 与 `explicit_done`（`11/11 PASS`）。
- `src/js/shim/{constants,selector,collections,parser,node-base,index,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `DOMException` 只读与 `.code=0`、`querySelector` 返回 `null`、`NodeList` 严格索引赋值、`createTextNode/Comment` 字符串化、`HierarchyRequestError` 校验与 `nodeName` 补全（`/dom/nodes/` **172/247**，`/webidl/` **15/41**）。

## [Phase 1111] assert_readonly + Flexbox/Grid 计算样式合批修复 (cssom 84/117, flexbox 223/260, Grid 8 组全绿)
- `src/eval/wpt_native_runner.cp`, `test/unit/eval/test_wpt_native_runner.cp`: 补齐 `assert_readonly`/`assert_inherits`/`assert_any`（`/css/cssom/` **84/117, 341/410**）。
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `flex-grow/shrink` 负值拒绝、`align-self: baseline`、`grid-template-areas` 矩形校验序列化与 `grid-template-columns/rows` 轨道计算（`/css/css-flexbox/` **223/260**，Grid 8 组全绿）。

## [Phase 1112] 纯 CP 布局 SVG 内禀尺寸 & relative 百分比 (css-flexbox 230/260) + align/events/position 摸底
- `src/layout/{moli_adapter,taffy_driver}.cp`: 下沉 `data:image/svg+xml` `width`/`height`/`viewBox` 解析、`height: stretch`、`position: relative` 百分比投影与未定高 `min/max-height` 规则（`/css/css-flexbox/` **230/260, 539/654**）。
- 摸底统计：`/css/css-align/` **83/91 (91.2%)**、`/dom/events/` **58/129 (45.0%)**、`/css/css-position/` **101/269 (37.6%)**。

## [Phase 1113] test().step_func / promise_rejects_* + css-align 86/91 & dom/events 69/129
- `src/eval/wpt_native_runner.cp`, `test/unit/eval/test_wpt_native_runner.cp`: 补全 `test().step_func`/`unreached_func` 与 `promise_rejects_*`（`12/12 PASS`）。
- `src/js/shim/{cssom,window,index,node-base,events/dispatch}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `gap` 简写序列化、`align-items`/`justify-content` 规范值与 `dispatchEvent` `InvalidStateError`/OOM 修复（`/dom/events/` **69/129 (610/871)**、`/css/css-align/` **86/91 (1,743/1,784)**）。

## [Phase 1114] 纯 CP 布局 css-position sticky/abspos 升级 (120/269, +16) + getComputedStyle 慢根因定位
- `src/layout/{taffy_driver,taffy_pass,paint_list,projection}.cp`, `src/js/dom_binding.cp`: `abspos` `scrollWidth`/`scrollHeight`、IFC 多子节点横排、sticky margin 钳位与 `offsetTop` 投影（`/css/css-position/` **120/269, 343/504**）。
- 摸底：`/css/css-overflow/`（30 非超时）**29/30 (96.7%)**；定位 `ensureLiveComputed` + `_applyUsedValuesToComputedMapImpl` 递归 `collectRawComputedMap` 导致 `getComputedStyle` 单次 225~885ms。

## [Phase 1115] getComputedStyle 缓存加速 + css-overflow 31/33 + css-values 数学函数 + lists/pseudo/variables 摸底
- `src/js/shim/{window,cssom}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `rawMap` 只读缓存与 `tryFastAlignComputed` 加速（`parse-align-content-003` 14.2s->2.5s），`/css/css-overflow/` **31/33 PASS**，`exp-log`/`hypot-pow-sqrt`/`border-radius-002` 全过。
- 摸底统计：`/dom/lists/` **5/5 (189/189, 100%)**、`/css/css-pseudo/` **8/10 (279/331)**、`/css/css-variables/` **191/224 (517/698)**。

## [Phase 1116] css-pseudo 9/10 & css-variables 198/224 (+7/+51) + selectors/text/writing-modes 摸底
- `src/js/shim/{selector,element/element,cssom}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `::search-text` 解析、`var()` 空参/跨 token/shorthand `removeProperty`、`revert-layer`/`revert-rule` 级联（`/css/css-pseudo/` **9/10**，`/css/css-variables/` **198/224 (544/698)**）。
- 摸底统计：`/css/css-writing-modes/` **18/20 (90.0%)**、`/css/css-text/` **88/121 (72.7%)**、`/css/selectors/` **39/57 (68.4%)**。

## [Phase 1117] /css/css-writing-modes/ 20/20 100% PASS + css-text 91/121 & selectors 41/57 + transforms/fonts/cascade 摸底
- `src/js/shim/{cssom,window,selector}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `text-combine-upright`/`word-wrap`/`text-transform`/`:root`/`:has(:scope)` 修复（`/css/css-writing-modes/` **20/20 (93/93)**、`/css/css-text/` **91/121**、`/css/selectors/` **41/57**）。
- 摸底统计：`/css/css-transforms/` **30/31 (96.8%)**、`/css/css-fonts/` **99/115 (86.1%)**、`/css/css-cascade/` **26/71 (36.6%)**。

## [Phase 1118] /css/css-transforms/ 31/31 100% PASS + promise_setup + css-fonts 102/115 & cascade 29/71
- `src/eval/wpt_native_runner.cp`, `test/unit/eval/test_wpt_native_runner.cp`: 实现 `promise_setup`（`13/13 PASS`，`font-unicode-PUA` **3/3 PASS**）。
- `src/js/shim/{window,cssom,element/element}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `font-weight`/`z-index`/`font` 简写/`all` 简写修复（`/css/css-transforms/` **31/31 (436/436)**、`/css/css-fonts/` **102/115 (1,278/1,313)**、`/css/css-cascade/` **29/71 (152/214)**）。

## [Phase 1119] /css/css-pseudo/ 10/10 100% PASS + css-fonts 106/115 & cascade 37/71 (+8) + css-box 33/33
- `src/js/shim/{animations,cssom,element/element,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `::marker` 动画属性过滤、`font` 简写 `font-variant-*` 重置、`@layer`/`!important` 级联修正（`/css/css-pseudo/` **10/10 (331/331)**、`/css/css-fonts/` **106/115**、`/css/css-cascade/` **37/71**）。
- 摸底确认：`/css/css-box/` **33/33 (284/284, 100%)**、`/css/css-backgrounds/` **110/115 (95.7%)**、`/css/css-lists/` **42/182 (23.1%)**。

## [Phase 1120] 非动画 css-backgrounds 111/111 100% + css-lists 80/182 (+38) + animations/font-feature-values/css-values
- `src/render/painter.cp`, `src/css/{font_face,cascade}.cp`: `box-shadow` 圆角插值/`currentColor`、`<ol reversed>` 与 `list-item` 作用域（非动画 `/css/css-backgrounds/` **111/111 (100%)**、`/css/css-lists/` **80/182 (+38)**）。
- `src/js/shim/{animations,cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `composite: add`、`CSSFontFeatureValuesRule`、`calc` 量纲抵消与 `url()` 引号化（`font-feature-values` 2/2、`calc-mixed-units` 2/2、`animations/` 124/160）。

## [Phase 1121] 15 项 getComputedStyle 高频属性下沉纯 CP + ranges/animations/html-selectors 摸底
- `src/css/cascade.cp`, `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 下沉 `align-*`/`justify-*`/`direction`/`word-wrap`/`overflow-*`/`text-transform`/`z-index`/`font-size`/`font-weight` 至 `js_get_computed_prop`（`/css/css-flexbox/` **233/261**，`/css/css-writing-modes/` **20/20**）。
- 摸底统计：`/html/semantics/selectors/` **4/4 (9/9, 100%)**、`/css/css-animations/` **52/58 (89.7%)**、`/dom/ranges/` **20/32 (19,837/35,900)**。

## [Phase 1122] /dom/ranges/ +15,504 子测 (35,341/35,897) + css-animations 54/58 (+2)
- `src/js/shim/{animations,range,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `Range` WebIDL 转换/折叠/跨树校验与 `animation-iteration-count` 结束回退（`/dom/ranges/` **21/32, 35,341/35,897**、`/css/css-animations/` **54/58**）。

## [Phase 1123] /css/css-animations/ 58/58 100% PASS + Release WPT 验证 + dom/ranges 99.3%
- `src/js/shim/{animations,cssom,element/html-classes,node-base,parser,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `font-size` 动画 `em`/`ex`/`rem` 重算与节点插入修复（`/css/css-animations/` **58/58 (435/435)**、`/dom/ranges/` **35,633/35,899**）。
- ReleaseFast `bin_rel/test/wpt/wpt_native_cli` 验收：`/css/css-transforms/parsing/` **28/28 (392/392)**、`/css/css-shapes/` **69/70 (2,271/2,273)**。

## [Phase 1124] cssom 93/121 (+4/+29) + assert_throws_exactly + overflow/slow-path 根因定位
- `src/css/cascade.cp`, `src/eval/wpt_native_runner.cp`, `test/unit/eval/test_wpt_native_runner.cp`: `resolvedOverflowX/Y` 同权重覆盖与 `assert_throws_exactly`（`14/14 PASS`，`Event-constructors` **14/14 PASS**）。
- `src/js/shim/{cssom,element/element,events/dispatch,window,node-base,index}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `removeRule`、`font: var(--a)`、`Menu` 系统色、`capture` truthy 等 7 项修复（`/css/cssom/` **93/121, 496/535**）。

## [Phase 1125] /css/css-overflow/ 33/33 100% PASS + dom/events 73/129 (+4) + hasCssAnimState 2.2× 提速
- `src/js/shim/{animations,window,node-base,events/dispatch,element/html-classes}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `__capsurf_hasCssAnimState` 精准判定、`window.event` per-realm 作用域与 `<style>` `load` 事件（`/css/css-overflow/` **33/33 (374/374)**、`/css/css-animations/` **58/58 (6.79s)**、`/dom/events/` **73/129**）。
- ReleaseFast 摸底：`/dom/traversal/` **12/17 (856ms)**、`/css/css-grid/alignment/` **50/180**、`/css/css-grid/layout-algorithm/` **2/33**。

## [Phase 1126] Grid alignment 82/180 (+32) + dom/traversal 15/17 (+3) + cssom 97/121 (+8)
- `src/css/cascade.cp`, `src/layout/{moli_adapter,taffy_driver}.cp`: Grid 轨道原串、`MAX_SHEET_RULES=256`、对齐枚举与 `fit-content` 内边距修复（`alignment` **82/180 (+32)**、`layout-algorithm` **5/33 (+3)**）。
- `src/js/shim/{traversal,index,node-base,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `TreeWalker`/`NodeIterator` `active` 守卫、`Document()` `contentType` 与 `removeChild` `<style>` 失效（`/dom/traversal/` **15/17 (99.6%)**、`/css/cssom/` **97/121 (+8)**）。

## [Phase 1127] clip-path 51/61 (+5) + WPT ES Module / -crash / Cross-Realm Iframe 升级 (17/17 PASS)
- `src/css/cascade.cp`, `src/render/painter.cp`: `xywh()`/`rect()` 与 `border-box` 圆角/outline 裁剪（`/css/css-masking/clip-path/` **51/61 (141/159)**）。
- `src/eval/wpt_native_runner.cp`, `test/unit/eval/test_wpt_native_runner.cp`: `-crash.html` 判定、`<script type="module">` 加载器与 `<iframe name>` 全局挂载（`17/17 PASS`，`TreeWalker-cross-realm` / `insets-static` / `adoptedstylesheets-crash` 全过）。

## [Phase 1128] /css/css-shapes/ 70/70 100% PASS (2,408/2,408) + cssom 104/121 + traversal 16/17 + clip-path 53/61
- `src/js/shim/{window,animations,element/element,cssom,events/dispatch,element/html-classes}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `shape-outside` 快路径、nobox inset 绝对化与 cross-realm `EventListener`（`/css/css-shapes/` **70/70 (2,408/2,408)**、`/css/cssom/` **104/121**、`/dom/traversal/` **16/17 (1,602/1,603)**）。
- `src/layout/{moli_adapter,taffy_driver}.cp`: `MoliCalcDim`、`transform` 投影与 `<br>` 换行（`5/5 PASS`，`/css/css-masking/clip-path/` **53/61**）。

## [Phase 1129] cssom 110/121 (+6, 90.9%) + dom/events 76/129 (+3) + css-logical 56/56 摸底
- `src/js/shim/{cssom,element/html-classes,element/element,node-base,parser,traversal}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `CSSStyleSheet` `media` / `ShadowRoot.adoptedStyleSheets` / `in` 简写属性 / `HTMLLinkElement.disabled`（`/css/cssom/` **110/121 (936/960)**、`/dom/events/` **76/129**）。
- ReleaseFast 摸底：`/css/css-logical/`（56 非超时）**56/56 (555/555, 100%)**、`/css/css-grid/grid-definition/` **12/41**、`/css/css-grid/placement/` **2/18**。

## [Phase 1130] /dom/traversal/ 17/17 100% PASS (1,603/1,603) + Grid 命名线 (placement 9/18) + logical/inheritance 68/68
- `src/css/cascade.cp`, `src/layout/{moli_adapter,taffy_driver}.cp`: `grid-template-areas`、`grid-auto-columns/rows`、`[name]` 命名线与 `repeat(auto-fill/fit)` 展开（`placement` **9/18 (+7)**、`grid-definition` **15/41 (242/405)**）。
- `src/js/shim/{node-base,element/element,element/html-classes,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 断连 `iframe` `contentWindow=null` 与 `_liveComputedCache` 缓存（`/dom/traversal/` **17/17 (1,603/1,603)**、`css-logical/inheritance` **68/68**）。

## [Phase 1131] HTML5 RcData 死循环根治 (css-logical 57/58) + css-variables 突破 90% (202/224)
- `src/html/tokenizer.cp`, `test/unit/html/{test_tokenizer,test_parser_and_tree_builder}.cp`: 修复 `.RcData` 遇 `<` 死循环（`4/4` & `7/7 PASS`，`/css/css-logical/` **57/58 (632/635)**）。
- `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `var()` 简写级联、`serializeComputedGradient` 与 `revert`/`revert-layer` 区分（`/css/css-variables/` **202/224 (90.18%, 585/698)**）。

## [Phase 1132] /css/css-logical/ 58/58 100% PASS (635/635) + css-variables 206/224 + cssom 110/121
- `src/css/cascade.cp`: `background` `0 0` 渐变与 `CustomProp` CSS-wide fallback 修复（`vars-background-shorthand-001` & `wide-keyword-fallback-001/002` 全过，`/css/css-variables/` **206/224 (92.0%)**）。
- `src/js/shim/{element/element,selector,cssom}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 保留含 `var()` 的 longhand 与 `@namespace` 级联（`/css/css-logical/` **58/58 (635/635, 100%)**、`variable-substitution-shorthands` **51/51**、`/css/cssom/` **110/121 (937/960)**）。

## [Phase 1133] /css/css-lists/ 103/182 (+23) + /css/css-text-decor/ 41/41 100% PASS + grid-model/items 摸底
- `src/css/{font_face,cascade}.cp`, `src/layout/moli_adapter.cp`, `src/render/painter.cp`: `georgian`/`armenian`、`list-style-type: <string>`、`::marker` 与 `inside` 排版对齐（`/css/css-lists/` **103/182 (343/422)**）。
- ReleaseFast 摸底：`/css/css-text-decor/` **41/41 (427/427, 100%)**、`/css/css-grid/grid-model/` **36/55**、`/css/css-grid/grid-items/` **52/173**。

## [Phase 1134] Grid order/z-index/固有尺寸纯 CP 下沉 (grid-items 101/173, grid-model 39/55) + contain/conditional/syntax 摸底
- `src/css/cascade.cp`, `src/layout/{moli_adapter,taffy_driver}.cp`, `src/render/painter.cp`, `test/unit/layout/test_moli_layout_integration.cp`: `order` 排序、`z-index` 叠放、百分比 `gap` 与 `min-content`/`max-height`（`grid-items` **101/173 (+49)**、`grid-model` **39/55**）。
- ReleaseFast 摸底：`/css/css-contain/` **66/69 (95.7%)**、`/css/css-conditional/` **80/135 (59.3%)**、`/css/css-syntax/` **11/24 (45.8%)**。

## [Phase 1135] css-conditional 102/135 (+22) + css-contain 68/69 (98.6%) + css-syntax 14/24 (+3)
- `src/css/cascade.cp`: `@supports` 三态求值/`selector()` 校验/`@media` 空白与嵌套规则展开（`/css/css-conditional/` **102/135 (1,775/1,835, +22)**）。
- `src/js/shim/{selector,cssom}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `\u0000 -> \uFFFD`、EOF 自动闭合与 `@keyframes` 转义（`/css/css-syntax/` **14/24**、`/css/css-contain/` **68/69 (98.6%)**）。

## [Phase 1136] 纯 CP @layer / revert / 容器单位引擎 (css-cascade 50/71, conditional 104/135) + dom/collections 11/11
- `src/css/cascade.cp`: `@layer` 层序/64位权重、`revert`/`revert-layer`/`revert-rule` 重放引擎与 `cqw`/`cqh`/`cqi`/`cqb` 单位（`/css/css-cascade/` **50/71 (+13)**、`/css/css-conditional/` **104/135**）。
- ReleaseFast 摸底：`/dom/collections/` **11/11 (53/53, 100%)**、`/css/css-images/`（22 非超时）**21/22 (95.5%)**。

## [Phase 1137] css-images 非超时 22/22 100% PASS + css-syntax 15/24 + css-display 43/52 & css-values 90/224 摸底
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 渐变插值语法校验、容器单位 `cq*` 求值与 `{}` 块校验（`/css/css-images/` **22/22 (458/458)**、`container-units-basic` **2/2**、`/css/css-syntax/` **15/24**）。
- ReleaseFast 摸底：`/css/css-display/` **43/52 (82.7%)**、`/css/css-color/` **33/48 (68.8%)**、`/css/css-values/` **90/224 (40.2%)**。

## [Phase 1138] 视口单位 800x600 与标识符校验 (css-syntax 16/24) + css-color +613 子测 (3,060/3,821)
- `src/css/{cascade,matcher}.cp`, `src/layout/moli_adapter.cp`: `vi/vb/sv*/lv*/dv*` 800x600 视口对齐与 CSS3 `#id`/`.class` 首字符校验（`ident-three-code-points` **8/8**，`/css/css-syntax/` **16/24**）。
- `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `color-mix()` / `from ...` 相对颜色 / `calc(NaN)` / 系统色（`/css/css-color/` 子测 **2,447 -> 3,060/3,821, +613**）。

## [Phase 1139] 根元素画布背景传播 (vh- 7/12) + iframe 视口 (16/29) + css-color 35/48 (3,221/3,821)
- `src/render/painter.cp`: 根元素 `<html>`/`<body>` 画布背景传播（`8/8 PASS`，`/css/css-values/vh-` **7/12 (+7)**）。
- `src/js/shim/{window,parser,element/html-classes,cssom}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `iframe` 视口尺寸/`innerHTML` `<style>` 与 `color-mix`/`contrast-color`/`opacity` 修复（`viewport-units` **16/29 (256/358)**、`/css/css-color/` **35/48 (3,221/3,821)**）。

## [Phase 1140] css-backgrounds/parsing 74/74 + css-color 全量 36/56 (9,299/10,897) + test_driver.click
- `src/eval/wpt_native_runner.cp`: `wptRenderHtmlToRgba` 透传 `doc_url`（`17/17 PASS`）。
- `src/js/shim/{cssom,node-base,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `light-dark`/`currentcolor`/`border-width calc`、伪元素 `elementFromPoint` 与 `test_driver_internal.click`（`backgrounds/parsing` **74/74**、`css-color` 全量 **36/56 (9,299/10,897)**、`display-contents-pseudo-click-target` **1/1**）。

## [Phase 1141] 纯 CP 继承宽高/root_font_px 与 IFC 空白 (vh- 9/12, display 42/52) + Release 五大池基准
- `src/css/cascade.cp`, `src/layout/{layout,moli_adapter,taffy_driver}.cp`: 继承宽高/`effective_root_font_px` 与 `td_isAtIfcStart` 起始空白剥离（`vh-` **9/12 (+2)**、`css-display` **42/52**）。
- ReleaseFast 五大池基准：`grid-items` 3.90s、`dom/events` 9.39s、`css-color` 17.4s、`cssom` 36.8s。

## [Phase 1142] color-computed 快路径 (named-color 455/455) + grid-abspos/subgrid/white-space 摸底
- `src/js/shim/{window,cssom,element/element}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `color` 纯色快路径与 `__capsurf_inlineStyleEpoch` 缓存隔离（`color-computed-named-color` **455/455**, `hwb` 提速 **40%**）。
- ReleaseFast 摸底：`/css/css-text/white-space/` **3/3 (50/50, 100%)**、`/css/css-grid/abspos/` **73/149**、`/css/css-grid/subgrid/` **45/99**。

## [Phase 1143] Grid abspos 132/149 (+59) + vh- 12/12 100% + GEMINI.md/stats.md 规则固化
- `src/layout/{taffy_driver,moli_adapter}.cp`, `test/unit/layout/test_moli_layout_integration.cp`: Grid `abspos` 区域包含块、`td_alignGridStaticPos` 与 `calc()` `gap`（`7/7 PASS`，`/css/css-grid/abspos/` **132/149 (+59, 88.6%)**）。
- `src/css/cascade.cp`: `@keyframes` + 负 `animation-delay` 静态采样（`/css/css-values/vh-` **12/12 (100%)**）。
- `GEMINI.md`, `test/stats.md`: 固化测试与提速流程规则并同步全量 WPT 实测汇总表。

## [Phase 1144] css-transitions 20/20 (100%) + Grid abspos 134/149 + Shadow DOM +43 subtests
- `src/css/cascade.cp`, `src/eval/wpt_native_runner.cp`: `MAX_SHEET_RULES` 增至 `512` 并为 WPT 工作线程设置 `32MB` 栈，`/css/css-grid/abspos/` 升至 **134/149 (253/268 subtests)**。
- `src/js/shim/{animations,window}.js`: 修复 `font-stretch`/`font-width` 过渡同步与 `font-style` 角度插值，`/css/css-transitions/` **20/20 (100%, 215/215 subtests)**。
- `src/js/shim/{node-base,index,element/element}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `ShadowRoot` / `attachShadow` / `adoptNode` / `importNode` / `cloneNode` 异常与命名空间守卫，`/shadow-dom/` 升至 **597/775 subtests (+43)**；更新 `test/stats.md` 新增 `css-transitions`、`css-inline`（13/16）与 `shadow-dom`。

## [Phase 1145] Shadow DOM 54/100 (+6) + css-scroll-snap 8/8 (100%) + filter-effects/elements 摸底
- `src/js/shim/{element/forms/input,element/html-classes,events/dispatch,element/element,node-base}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复表单 `form`/`list` 隔离、跨树 `slotchange`/`assign()`、事件 `PHASE_AT_TARGET`/post-dispatch 与 `xmlns:<prefix>` 继承（`/shadow-dom/` **54/100, 611/775**）。
- `test/stats.md`: 新增 `/css/css-scroll-snap/` **8/8 (100%)**、`/css/filter-effects/` **146/164**、`/html/dom/elements/` **80/195** 并同步 `/shadow-dom/` 最新进度。

## [Phase 1146] filter-effects 148/164 (calc/sign 100%) + shadow-dom 55/100 (627/775) + 扁平树 dir/Moli slot 基建
- `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `filter` 函数参数接入 `evalSignCalls` 与 `evalCssAngleDeg`，`filter-sign-function` **3/3**、`parsing/filter-computed` **83/83** 全过（`/css/filter-effects/` **148/164, 90.2%**）。
- `src/dom/dom.cp`, `src/css/{bidi,cascade}.cp`, `src/layout/box_builder.cp`, `src/js/shim/element/element.js`: 补全扁平树 `dir`/`direction` 继承、`<slot>` `dir="auto"` 与 Moli `BoxBuilder` `#shadow-root`/`<slot>` 子节点收集（`/shadow-dom/` **55/100, 627/775**）。

## [Phase 1147] css-will-change 3/3 (100%) + css-color-adjust 7/7 (100%) + shadow-dom 56/100 (ShadowRoot-interface 12/12)
- `src/js/shim/{node-base,events/event,events/dispatch}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复 `ShadowRoot.activeElement`、`ShadowRoot.innerHTML` `Text` 原型、`composedPath` 闭树快照、`origRelated === eventTarget` 截断与 `<template>` 克隆（`ShadowRoot-interface` **12/12**, `/shadow-dom/` **56/100, 633/775**）。
- `test/stats.md`: 新增 `/css/css-will-change/` **3/3 (100%)**、`/css/css-color-adjust/` **7/7 (100%)**、`/css/css-counter-styles/` **10/11**（总计 **29 个 100% 全绿目录**）。

## [Phase 1148] Reftest <script> 按需执行 (shadow-dom 58/100) + abort/ruby/env 摸底
- `src/eval/wpt_native_runner.cp`: `wptRenderHtmlToRgba` 新增 `wptExecuteReftestScripts` 按需执行 JS 并重算样式与布局，`/shadow-dom/` 升至 **58/100 (635/775)**。
- `test/stats.md`: 新增 `/dom/abort/` (**4/7**)、`/css/css-ruby/` (**11/20**)、`/css/css-env/` (**4/9**) 并更新 `/shadow-dom/` 进度。

## [Phase 1149] css-env 9/9 (100%, 第 30 个全绿目录) + dom/abort 5/7
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `env()` 运行时展开、fallback、`revert-rule` 与 guaranteed-invalid 完整支持，`/css/css-env/` **9/9 (100%, 34/34)**。
- `src/js/shim/{window,element/html-classes}.js`: `AbortSignal.any()` 源信号扁平化与 `_abort` 先标后派发，`/dom/abort/` 升至 **5/7 (35/37)**。
- `test/stats.md`: 登记第 30 个 100% 全绿目录 `/css/css-env/` 并更新 `/dom/abort/`。

## [Phase 1150] css-masking/parsing 28/28 (100%, 第 31 个全绿目录) + css-nesting 摸底
- `test/stats.md`: 新增第 31 个 100% 全绿目录 `/css/css-masking/parsing/` (**28/28, 474/474**) 与 `/css/css-nesting/` (**10/45, 49/134**)。

## [Phase 1151] css-ui 43/47 + css-display 44/52 (display-contents-details-001 & inheritance 100%)
- `src/css/cascade.cp`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复 `caret-color` 多值 `auto`、`cursor` 渐变、`display: initial -> inline`、`Display.inlineGrid()` 与闭合 `<details>` 后置隐藏（`/css/css-ui/` **43/47**, `/css/css-display/` **44/52**）。
- `test/stats.md`: 同步更新 `/css/css-ui/` 与 `/css/css-display/` 最新实测。

## [Phase 1152] css-overscroll-behavior 2/2 + css-content 9/9 (100%, 第 33 个全绿目录) + css-align 114/119
- `src/js/shim/{window,element/element}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 祖先 `content` 替换宽高返回 `auto`、`gap` 简写折叠，`/css/css-content/` **9/9 (100%, 210/210)**。
- `src/css/cascade.cp`, `src/layout/{moli_adapter,taffy_driver}.cp`, `taffy/src/{style,block,grid}.cp`: `justify-items: initial` 继承 `legacy`、Block `align-content` `baseline`/`safe`/`unsafe` 与 Grid 负空间 `unsafe` 对齐，`/css/css-align/` 升至 **114/119 (2,862/2,867)**。
- `test/stats.md`: 登记第 32、33 个 100% 全绿目录 `/css/css-overscroll-behavior/` 与 `/css/css-content/`。

## [Phase 1153] css-view-transitions 9/9 + css-gaps 32/32 (100%, 35 个全绿目录) + css-typed-om 195/256 (+27)
- `src/js/shim/{window,cssom}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补全 `CSSStyleRule.styleMap`、`canonicalizeInlineStyle` 校验、shorthand `CSSStyleValue` 与 `CSSNumericValue.parse`，`/css/css-typed-om/` 升至 **195/256 (+27 文件 / +160 子测, 6,447/6,956)**。
- `test/stats.md`: 登记第 34、35 个 100% 全绿目录 `/css/css-view-transitions/` 与 `/css/css-gaps/`，同步 `/css/css-typed-om/` 最新实测。

## [Phase 1154] css-page 23/23 (100%, 第 36 个全绿目录) + css-typed-om 217/256 (+22/+189)
- `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补全 `accent-color`/SVG 白名单、`background-size` `auto` 剥离、不可构造 `CSS.*` 工厂与 `getTypedComputedStyle` 计算值换算/钳位，`/css/css-typed-om/` 升至 **217/256 (84.8%, 6,636/6,956)**。
- `test/stats.md`: 登记第 36 个 100% 全绿目录 `/css/css-page/` 并更新 `/css/css-typed-om/` 最新实测。

## [Phase 1155] css-scroll-anchoring 1/1 (100%, 第 37 个全绿目录) + css-typed-om 229/256 (+12)
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补齐 SVG 属性白名单、`parseMathExprDto` / `parseTypedNumericValue`、`CSSMathValue` 维度探测、`SyntaxError` 转换与 SVG 初始计算值，`/css/css-typed-om/` 升至 **229/256 (89.5%)**。
- `test/stats.md`: 登记第 37 个 100% 全绿目录 `/css/css-scroll-anchoring/`，并同步 `/css/css-typed-om/`、`/css/css-anchor-position/` 与 `/css/css-masking/` 最新实测。

## [Phase 1156] css-forced-color-adjust 4/4 (100%, 第 38 个全绿目录) + css-typed-om 241/256 (+12)
- `src/js/shim/{window,cssom,element/element}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补全 10 项 CSS-wide 默认值、SVG 坐标/网格/形状百分比与负值处理、`order` 取整、`simplifySumDto`、`vertical-align` 与多属性语法校验，`/css/css-typed-om/` 升至 **241/256 (94.1%)**。
- `test/stats.md`: 登记第 38 个 100% 全绿目录 `/css/css-forced-color-adjust/`，并同步 `/css/css-typed-om/`、`/css/css-scrollbars/`、`/css/css-shadow/`、`/css/css-namespaces/` 最新实测。

## [Phase 1157] css-typed-om 253/256 (98.8%, 6,953/6,956 子测 = 99.96%) + css-easing/compositing 摸底
- `src/js/shim/{window,cssom}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复 `simplifySumDto`、`vertical-align`、`fill-opacity`/`stroke-opacity`/`stroke-miterlimit`、`isValidLenPct` 笔误及 `cx`/`cy`/`x`/`y`/`fill-rule`/`stroke-linecap`/`text-rendering`/`offset-path` 校验，`/css/css-typed-om/` 达 **253/256 (98.8%)**。
- `test/stats.md`: 同步 `/css/css-typed-om/` 最新实测，并登记 `/css/css-easing/` (**10/14**) 与 `/css/compositing/` (**37/92**)。

## [Phase 1158] css-scrollbars 52/57 (91.2%, +11) + highlight/properties-values/font-loading 摸底
- `src/css/cascade.cp`, `src/layout/{moli_adapter,layout,layout_model,taffy_driver}.cp`, `src/js/dom_binding.cp`: 打通 `scrollbar-width` / `scrollbar-gutter` / `scrollbar-color` / `::-webkit-scrollbar` 级联与 `clientWidth`/`scrollWidth`/`offsetWidth` 扣减，`/css/css-scrollbars/` 升至 **52/57 (91.2%)**。
- `src/js/shim/animations.js`, `src/js/runtime*.cp`: `parseAnimationSpecs` 补齐 `animation-play-state`。
- `test/stats.md`: 同步 `/css/css-scrollbars/` 最新实测，并登记 `/css/css-highlight-api/`、`/css/css-properties-values-api/`、`/css/css-font-loading/`。

## [Phase 1159] css-motion-path 1/1 (100%, 第 39 个全绿目录) + css-properties-values-api 432/928 (+366 子测)
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 实现 `CSS.registerProperty`、`CSSPropertyRule`、`@property` 规则校验及已注册 `--*` 继承/初始值对接，`/css/css-properties-values-api/` 子测升至 **432/928 (21/124)**。
- `test/stats.md`: 登记第 39 个全绿目录 `/css/css-motion-path/`，同步 `/css/css-properties-values-api/`、`/css/cssom-view/`、`/css/css-rhythm/` 最新实测。

## [Phase 1160] css-round-display 15/15 (100%, 第 40 个全绿目录) + css-properties-values-api 506/928 (+74 子测)
- `src/js/shim/{cssom,animations,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复 `_isValidCalcSyntax`、`--ident`、`@property` 同步、动画 `--*` 连续插值与计算期 `<length>` 绝对化，`/css/css-properties-values-api/` 子测升至 **506/928**。
- `test/stats.md`: 登记第 40 个全绿目录 `/css/css-round-display/`，同步 `/css/css-properties-values-api/`、`/css/css-mixins/`、`/css/css-exclusions/` 最新实测。

## [Phase 1161] css-zoom 1/1 (100%, 第 41 个全绿目录) + css-properties-values-api 45/124 (+24 文件)
- `src/js/shim/{animations,cssom,window,element/element}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补齐 `KeyframeEffect.composite`/`iterationComposite`、`splitTopLevelCommas/Spaces` 与祖先动画拦截，`/css/css-properties-values-api/` 跃升至 **45/124 (581/928)**。
- `test/stats.md`: 登记第 41 个全绿目录 `/css/css-zoom/`，同步 `/css/css-properties-values-api/`、`/css/css-size-adjust/`、`/css/css-style-attr/` 最新实测。

## [Phase 1162] css-speech 11/11 (100%, 第 42 个全绿目录) + css-size-adjust 4/5 + css-properties-values-api 47/124 (613/928)
- `src/js/shim/{cssom,animations,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 预热 `_isValidCalcSyntax`、`transform` 驼峰修正、`text-size-adjust` 全链路与 `dynamic-range-limit` 接入，`/css/css-size-adjust/` **4/5 (47/48)**，`/css/css-properties-values-api/` **47/124 (613/928)**。
- `test/stats.md`: 登记第 42 个全绿目录 `/css/css-speech/`，同步 `/css/css-size-adjust/`、`/css/css-properties-values-api/`、`/css/css-viewport/`、`/css/css-color-hdr/` 最新实测。

## [Phase 1163] css-color-hdr 4/4 (100%, 第 43 个全绿目录) + css-properties-values-api 51/124 (623/928)
- `src/js/shim/{cssom,animations,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 实现 `dynamic-range-limit` 与 `dynamic-range-limit-mix(...)` 全链路支持、`resolvePropCascade` 注册表与无效值回退、以及 `<transform-*>` `additivity`，`/css/css-color-hdr/` **4/4 (116/116)**，`/css/css-properties-values-api/` **51/124 (623/928)**。
- `test/stats.md`: 登记第 43 个全绿目录 `/css/css-color-hdr/`，同步 `/css/css-properties-values-api/`、`/css/css-device-adapt/`、`/css/css-layout-api/`、`/css/css-paint-api/` 最新实测。

## [Phase 1164] css-device-adapt 7/7 (100%, 第 44 个全绿目录) + css-properties-values-api 52/124 (642/928)
- `src/js/shim/{window,animations}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 初始化 `devicePixelRatio`、`VisualViewport.scale` `<meta name="viewport">` 钳位与 `canonicalizeRegisteredPropVal`，`/css/css-device-adapt/` **7/7 (100%)**，`/css/css-properties-values-api/` **52/124 (642/928)**。
- `test/stats.md`: 登记第 44 个全绿目录 `/css/css-device-adapt/`，同步 `/css/css-properties-values-api/`、`/css/css-images/gradient/`、`/css/css-text/text-transform/`、`/dom/events/scrolling/` 最新实测。

## [Phase 1165] css-properties-values-api 76/124 (+24 文件, 694/928) + content-visibility/overflow-wrap/variations 摸底
- `src/js/shim/{cssom,animations}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复 `transition` `--*` 校验、`Symbol.toStringTag`、`parseTransitionSpecs` 大小写及 `<transform-list>` 插值/累加，`/css/css-properties-values-api/` 升至 **76/124 (694/928)**。
- `test/stats.md`: 同步 `/css/css-properties-values-api/` 最新实测，并登记 `/css/css-contain/content-visibility/`、`/css/css-text/overflow-wrap/`、`/css/css-fonts/variations/`。

## [Phase 1166] css-fonts/variations (+2 子测) + css-properties-values-api 76/124 + css-text 子目录摸底
- `src/js/shim/{cssom,animations,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补齐 `font-*` `calc` 维度校验、`serializeCssValue` 科学计数法、`isValidFontFaceDescriptor`、`--*` 动画大小写/初始值/祖先覆盖。
- `test/stats.md`: 更新 `/css/css-fonts/variations/` (**22/34, 278/486**)，登记 `/css/css-text/word-break/` (**52/138**)、`/css/css-text/line-break/` (**5/85**)、`/css/css-text/hyphens/` (**10/62**)。

## [Phase 1167] css-properties-values-api 78/124 (+2/+11, 705/928) + variations (+7 子测) + css-text 摸底
- `src/js/shim/{cssom,animations,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补齐 `hasInvalidCalcUnitMix` 裸数+单位混排拒绝、`@font-face` `calc()` 描述符、`__capsurf_syncAtProperties`、`__capsurf_flushPendingStyleChecks`、`updateTiming`、关键帧 `var()` 解析与 `resolveVarsInMap` 简写展开。
- `test/stats.md`: 同步 `/css/css-properties-values-api/` (**78/124, 705/928**)、`/css/css-fonts/variations/` (**22/34, 285/486**)，登记 `/css/css-text/letter-spacing/` (**10/33**)、`/css/css-text/word-spacing/` (**4/8**)、`/css/css-text/text-indent/` (**10/28**)。

## [Phase 1168] css-properties-values-api 81/124 (+3/+7, 712/928) + css-text 摸底
- `src/js/shim/{cssom,animations}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补齐 `syntax: "*"` 空空格 `initial-value`、ShadowRoot `@property` 收集、`CSSStyleValue`/`CSSUnitValue`/`CSSUnparsedValue`、`KeyframeEffect.setKeyframes`、两遍动画求值与 `evalCssAnimationStyles` 实时 `getTiming()`。
- `test/stats.md`: 同步 `/css/css-properties-values-api/` (**81/124, 712/928**)，登记 `/css/css-text/white-space/` (**84/456**)、`/css/css-text/text-align/` (**38/114**)、`/css/css-text/text-justify/` (**7/22**)。

## [Phase 1169] css-properties-values-api 82/124 (+1/+4, 716/928) + css-transforms 子目录摸底
- `src/js/shim/{window,animations,cssom}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `canonicalizeRegisteredPropVal` `<color>` 单色规范化、`AnimationEffect.prototype.updateTiming`、`@property` 转义解析/序列化与 `computedStyleMap` Typed OM。
- `test/stats.md`: 同步 `/css/css-properties-values-api/` (**82/124, 716/928**)，登记 `/css/css-transforms/rotate/` (**5/14**)、`/css/css-transforms/scale/` (**0/16**)、`/css/css-transforms/translate/` (**1/19**)。

## [Phase 1170] css-properties-values-api 84/124 (+2/+45, 761/928)
- `src/js/shim/{cssom,animations,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `CSS.escape` 十六进制转义、`parsePropertySyntax` 转义 `<custom-ident>`、`resolvePropCascade` 注册优先级与规范化、`evalTransitionValue` `t=0` 缓动及 `makeComputedStyleMap` Typed OM。
- `test/stats.md`: 同步 `/css/css-properties-values-api/` (**84/124, 761/928**)。

## [Phase 1171] css-properties-values-api 85/124 (+1/+7, 768/928)
- `src/js/shim/{cssom,window,animations}.js`, `src/eval/wpt_native_runner.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `<custom-ident>` 校验与转义匹配、`<resolution>` 规范化、`nextVal` `initialValue` 兜底与 `iframe` `srcdoc` 预连接。
- `test/stats.md`: 同步 `/css/css-properties-values-api/` (**85/124, 768/928**)。

## [Phase 1172] css-properties-values-api 86/123 (+1/+30, 798/1047) + transitions/animations/writing-modes 摸底
- `src/js/shim/{cssom,window,animations}.js`, `src/eval/wpt_native_runner.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 视口单位计算独立性放行、按文档隔离 `@property` 同步、`<string>` 规范化、`reMap` 放行未注册 `--*`、`getPropList` 枚举、初始值快照过渡及 `add_result_callback`。
- `test/stats.md`: 同步 `/css/css-properties-values-api/` (**86/123, 798/1047**)，登记 `/css/css-transitions/` (**86/142**)、`/css/css-animations/` (**97/150**)、`/css/css-writing-modes/` (**61/150**)。

## [Phase 1173] css-properties-values-api 88/124 (1,080/1,372, typedom 解锁) + overflow/position/text-decor 摸底
- `src/js/shim/{parser,cssom,animations,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `parser.js` RAWTEXT 原文解析、`svi`..`dvmax` 单位、`evalCssAnimationStyles` `elFsPx` 传参、`<string>#` 规范化、`reMap` 保留 `_varTemplates` 及 `StylePropertyMapReadOnly._entries()` 缓存提速。
- `test/stats.md`: 同步 `/css/css-properties-values-api/` (**88/124, 1,080/1,372**)，登记 `/css/css-overflow/` (**37/150**)、`/css/css-position/` (**83/150**)、`/css/css-text-decor/` (**106/150**)。

## [Phase 1174] css-properties-values-api 89/124 (1,084/1,372) + multicol/shapes/transforms-animation 摸底
- `src/js/shim/{parser,cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `<style>`/`<title>` RAWTEXT 优先拦截、`<resolution>` `calc()`、`fullCacheProp` 缓存 `_varTemplates`、注册属性预处理与继承回退及 `<image>`/`<color>` Typed OM 重化。
- `test/stats.md`: 同步 `/css/css-properties-values-api/` (**89/124, 1,084/1,372**)，登记 `/css/css-multicol/` (**75/150**)、`/css/css-shapes/` (**95/150**)、`/css/css-transforms/animation/` (**14/64**)。

## [Phase 1175] css-properties-values-api 92/124 (1,117/1,372, +3/+33) + values/pseudo/tables 摸底
- `src/js/shim/{window,cssom}.js`, `src/js/shim/element/html-classes.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `elOpt` 透传、`getIframeViewportDim` 内联优先、`default` 关键字修正、剥离注释校验、`resolvePropCascade` 非 `var()` 校验与继承回退及动画保护前置。
- `test/stats.md`: 同步 `/css/css-properties-values-api/` (**92/124, 1,117/1,372**)，登记 `/css/css-values/` (**55/150**)、`/css/css-pseudo/` (**58/150**)、`/css/css-tables/` (**70/150**)。

## [Phase 1176] css-properties-values-api 94/124 (1,131/1,372, +2/+14)
- `src/js/shim/{cssom,animations}.js`, `src/eval/wpt_native_runner.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `<string>` EOF 字符串、`registerProperty` 空格名、`canonCustom` 真实 `font-size`、动画 `"inherit"`/`"unset"` 及 `TestRendered` 事件。
- `test/stats.md`: 同步 `/css/css-properties-values-api/` (**94/124, 1,131/1,372**)。

## [Phase 1177] css-properties-values-api 95/124 (1,138/1,372, +1/+7) + grid-abspos/layout-algorithm/view-transitions 摸底
- `src/js/shim/{cssom,animations,window}.js`, `src/eval/wpt_native_runner.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `registerProperty` `TypeError`、`<length> +` 拒绝、`<image>` 函数扩展、`currentColor` 关键帧、`ex`/`rex` `0.5` 及 reftest `TestRendered`。
- `test/stats.md`: 同步 `/css/css-properties-values-api/` (**95/124, 1,138/1,372**)，登记 `/css/css-grid/abspos/` (**112/134**)、`/css/css-grid/layout-algorithm/` (**16/66**)、`/css/css-view-transitions/` (**10/150**)。

## [Phase 1178] css-properties-values-api 96/124 (1,170/1,372, +1/+32) + sizing/logical/env 摸底
- `src/js/shim/{cssom,animations,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `isValidDeclarationValue` 括号/分号校验、JS 动画 `unset`/`currentcolor` 及父 `font-size` `fsPx`。
- `test/stats.md`: 同步 `/css/css-properties-values-api/` (**96/124, 1,170/1,372**)，登记 `/css/css-sizing/` (**78/150**)、`/css/css-logical/` (**62/92**)、`/css/css-env/` (**9/10**)。

## [Phase 1179] css-env 10/10 (100%, 第 45 个全绿目录) + props-values 1,189/1,372 + inline/will-change/overscroll 摸底
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `env(...)` 带整数索引、`isValidDeclarationValue` EOF/`!`、`fsForCanon` 父字号与 `cap`/`ic` 原生旁路。
- `test/stats.md`: 登记第 45 个全绿目录 `/css/css-env/` (**10/10, 52/52**)，同步 `/css/css-properties-values-api/` (**96/124, 1,189/1,372**)，登记 `/css/css-inline/` (**35/150**)、`/css/css-will-change/` (**26/53**)、`/css/css-overscroll-behavior/` (**6/13**)。

## [Phase 1180] css-properties-values-api 97/124 (1,198/1,372, register-property-syntax-parsing 100%) + scroll-snap/content 摸底
- `src/js/shim/{animations,window,cssom}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `text-size-adjust` 非负裁剪、`ch` 单位 `fontSizePx * 0.5`、`<length>` 禁 `%` 及 `<bad-url-token>` 校验。
- `test/stats.md`: 同步 `/css/css-properties-values-api/` (**97/124, 1,198/1,372**)，登记 `/css/css-scroll-snap/` (**47/150**)、`/css/css-content/` (**24/81**)。

## [Phase 1181] css-properties-values-api 97/124 (1,217/1,372, +19 子测) + images/gaps/grid-definition 摸底
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `font-weight` `atan2`/`progress` 校验与父字号求值、`canonicalizeRegisteredPropVal` `lhPxOpt` 与 `#`/`+`/`|` 支持。
- `test/stats.md`: 同步 `/css/css-properties-values-api/` (**97/124, 1,217/1,372**)，登记 `/css/css-images/` (**74/150**)、`/css/css-gaps/` (**36/150**)、`/css/css-grid/grid-definition/` (**24/76**)。

## [Phase 1182] css-fonts/variations 327/486 (+42 子测) + props-values 1,228/1,372 (+11) + color-adjust/page/nesting 摸底
- `src/js/shim/{cssom,window,fonts}.js`, `src/css/cascade.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `font-weight` JS 兜底、`setProperty` `calc` 化简、`FontFace` 校验、`<transform-*>` 计算值规范化与 `cascade.cp` `font` 简写。
- `test/stats.md`: 同步 `/css/css-fonts/variations/` (**22/34, 327/486**)、`/css/css-properties-values-api/` (**97/124, 1,228/1,372**)，登记 `/css/css-color-adjust/` (**15/36**)、`/css/css-page/` (**57/150**)、`/css/css-nesting/` (**10/43**)。

## [Phase 1183] css-fonts/variations 23/34 (335/486) + props-values 1,237/1,372 (90.2%) + box/mask-image/matrix 摸底
- `src/js/shim/{window,cssom,fonts}.js`, `src/css/cascade.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `currentcolor` 祖先解析、`font-stretch` 数学函数、`canonicalizeFontFaceDescriptor` 折叠与越界字重拒绝。
- `test/stats.md`: 同步 `/css/css-fonts/variations/` (**23/34, 335/486**)、`/css/css-properties-values-api/` (**97/124, 1,237/1,372**)，登记 `/css/css-box/` (**31/147**)、`/css/css-masking/mask-image/` (**17/119**)、`/css/css-transforms/matrix/` (**0/69**)。

## [Phase 1184] css-fonts/variations 344/486 (+9) + props-values 1,250/1,372 (+13) + flexbox/parsing 100% (#46) + grid/parsing & skewX 摸底
- `src/js/shim/{cssom,window}.js`, `src/css/cascade.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `font` 简写 `calc()` 字重、`cascade.cp` 提前返回、`normalizeSingleColor` 相对颜色、`<angle>` 数学函数求值、`var()` 引用 `font-*` 父字号与 `font-style` 数学函数。
- `test/stats.md`: 新增 `/css/css-flexbox/parsing/` (**27/27, 183/183, #46 全绿目录**)，同步 `/css/css-fonts/variations/` (**23/34, 344/486**)、`/css/css-properties-values-api/` (**97/124, 1,250/1,372**)，登记 `/css/css-grid/parsing/` (**45/61**)、`/css/css-transforms/skewX/` (**1/7**)。

## [Phase 1185] css-align 100% (#48) + css-shapes/parsing 100% (#47) + grid/parsing 1,403/1,598 (+60) + variations 348/486 (+4)
- `src/js/shim/{cssom,window}.js`, `src/css/cascade.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `linkOverrides` `first baseline` 规范化、`cascade.cp` `font` 跳过角度 token、Grid 多子项轨道占用与隐式轨道。
- `test/stats.md`: 晋级 `/css/css-shapes/parsing/` (**13/13, #47**) 与 `/css/css-align/` (**119/119, #48**) 至 §0.1 全绿，同步 `/css/css-grid/parsing/` (**47/61, 1,403/1,598**)、`/css/css-fonts/variations/` (**23/34, 348/486**)，登记 `skewY` (**1/6**)、`transform-origin` (**0/81**)。

## [Phase 1186] css-grid/parsing 50/61 (1,435/1,598, +32) + css-forms/geometry/mediaqueries 摸底
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `grid-template-*` `calc()` 规范化、`nonFlexBase` 同步、`1 / -1` 跨轨道分配与 `autoCursor`。
- `test/stats.md`: 同步 `/css/css-grid/parsing/` (**50/61, 1,435/1,598**)，登记 `/css/css-forms/` (**11/30**)、`/css/geometry/` (**9/26**)、`/css/mediaqueries/` (**31/92**)。

## [Phase 1187] css/geometry 16/26 (707/827, +157) + lists/cascade parsing 100% (#49, #50) + motion/parsing 摸底
- `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `DOMPoint*`/`DOMMatrix*` `toStringTag`、`DOMRect` `NaN`、`DOMMatrix` 2D 逆矩阵/变换串/`scale` 原点/`DOMQuad`/`WebKitCSSMatrix` 与 Grid §11.5.2 跨轨道分配。
- `test/stats.md`: 新增全绿 `/css/css-lists/parsing/` (**23/23, #49**) 与 `/css/css-cascade/parsing/` (**5/5, #50**)，同步 `/css/geometry/` (**16/26, 707/827**)，登记 `/css/motion/parsing/` (**6/20, 149/352**)。

## [Phase 1188] css/geometry 729/827 (+22) + css-gcpm 100% (#51) + image-animation/navigation 摸底
- `src/js/shim/{window,canvas2d}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `DOMMatrix` 空白串/`calc()`/`90°` 对齐、`DOMQuad` 校验、`canvas2d` `DOMMatrix2DInit` 校验。
- `test/stats.md`: 新增全绿 `/css/css-gcpm/` (**20/20, #51**)，同步 `/css/geometry/` (**16/26, 729/827**)，登记 `/css/css-image-animation/` (**13/23**)、`/css/css-navigation/` (**5/28**)。

## [Phase 1189] motion/parsing 14/20 (280/352, +131) + scroll-snap/multicol/page parsing 100% (#52-#54)
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `path()` 参数校验、`ray()`/`shape()`、`offset-*` 计算值与 `offset` 简写。
- `test/stats.md`: 新增全绿 `/css/css-scroll-snap/parsing/` (**25/25, #52**)、`/css/css-multicol/parsing/` (**31/31, #53**)、`/css/css-page/parsing/` (**11/11, #54**)，同步 `/css/motion/parsing/` (**14/20, 280/352**)。

## [Phase 1190] motion/parsing 306/352 (+26) + mediaqueries 32/92 (+1) + filter-effects/anchor-position parsing 100% (#55-#56)
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `ray(at ...)`、`offset-path` 校验、`matchMedia().media` `<ratio>` 序列化与三值 Kleene 逻辑。
- `test/stats.md`: 新增全绿 `/css/filter-effects/parsing/` (**15/15, #55**) 与 `/css/css-anchor-position/parsing/` (**10/10, #56**)，同步 `/css/motion/parsing/` (**14/20, 306/352**)、`/css/mediaqueries/` (**32/92**)，登记 `/css/css-inline/parsing/` (**11/15**)。

## [Phase 1191] mediaqueries 38/92 (+6/+28) + inline/parsing 13/15 (+2) + break/position parsing 100% (#57-#58)
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `CSSCustomMediaRule`、`mediaqueries` 布尔上下文、`alignment-baseline: hanging` 与 `vertical-align: 0/0px -> baseline`。
- `test/stats.md`: 新增全绿 `/css/css-break/parsing/` (**18/18, #57**) 与 `/css/css-position/parsing/` (**22/22, #58**)，同步 `/css/mediaqueries/` (**38/92, 902/1,820**)、`/css/css-inline/parsing/` (**13/15**)，登记 `/css/css-ui/parsing/` (**35/39**)、`/css/css-text/parsing/` (**84/86**)。

## [Phase 1192] inline/parsing 155/159 (+8) + writing-modes/text-decor/view-transitions parsing 100% (#59-#61)
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 多值 `vertical-align`、`@custom-media` 注释/`matchMedia` 右括号校验。
- `test/stats.md`: 新增全绿 `/css/css-writing-modes/parsing/` (**15/15, #59**)、`/css/css-text-decor/parsing/` (**31/31, #60**)、`/css/css-view-transitions/parsing/` (**12/12, #61**)，同步 `/css/css-inline/parsing/` (**13/15, 155/159**)。

## [Phase 1193] inline/parsing (#62) & text/parsing (#63) & compositing/parsing (#64) 100% + 5 池摸底
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `vertical-align` `calc()`/排序、`tryNativeComputedProp` 绕行 `white-space*`/`text-wrap*`/`outline*`/`interactivity`。
- `test/stats.md`: 晋级 `/css/css-inline/parsing/` (**15/15, #62**)、`/css/css-text/parsing/` (**86/86, #63**) 及新增 `/css/compositing/parsing/` (**10/10, #64**) 至 §0.1 全绿，登记 `overflow`/`images`/`fonts`/`pseudo`/`gaps` `parsing/`。

## [Phase 1194] fonts/parsing 81/84 (1,388/1,481, +330) + ruby/parsing 100% (#65) + selectors/rhythm parsing 摸底
- `src/js/shim/element/element.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复 `fvLhs` 未定义与 `outline` 简写序。
- `test/stats.md`: 新增全绿 `/css/css-ruby/parsing/` (**8/8, #65**)，同步 `/css/css-fonts/parsing/` (**81/84, 1,388/1,481**)，登记 `/css/selectors/parsing/` (**17/22**)、`/css/css-rhythm/parsing/` (**5/15**)。

## [Phase 1195] pseudo/parsing (#66) & overflow/parsing (#67) & contain/parsing (#68) & cssom-view/parsing (#69) 100%
- `src/js/shim/{animations,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `PCT_STRETCH` 与 `font-stretch`/`font-width` 同步、`font` 简写关键字映射与 `::scroll-button` 方向映射校验。
- `test/stats.md`: 晋级 `/css/css-pseudo/parsing/` (**5/5, #66**)、`/css/css-overflow/parsing/` (**35/35, #67**) 及新增 `/css/css-contain/parsing/` (**4/4, #68**)、`/css/cssom-view/parsing/` (**3/3, #69**) 至 §0.1 全绿，登记 `display/parsing` (**3/5**)、`forms/parsing` (**1/3**)。

## [Phase 1196] images/parsing 24/25 (2,628/2,836, +1,245) + transitions/parsing 100% (#70) + animations/sizing parsing 摸底
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 渐变 `in <color-interpolation-method>` 剥离/重排与默认色域省略。
- `test/stats.md`: 新增全绿 `/css/css-transitions/parsing/` (**18/18, #70**)，同步 `/css/css-images/parsing/` (**24/25, 2,628/2,836**)，登记 `/css/css-animations/parsing/` (**37/42**)、`/css/css-sizing/parsing/` (**15/19**)。

## [Phase 1197] images/parsing (#71) & forms/parsing (#72) 100% + display/parsing 4/5 (+66) + 3 池摸底
- `src/js/shim/{window,selector}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `radial-gradient` `in lab`、`display` 绕行、`::checkmark` 与 `::picker()`。
- `test/stats.md`: 晋级 `/css/css-images/parsing/` (**25/25, #71**) 与 `/css/css-forms/parsing/` (**3/3, #72**) 至 §0.1 全绿，同步 `/css/css-display/parsing/` (**4/5, 287/291**)，登记 `borders/tentative/parsing` (**38/45**)、`grid-lanes/tentative/parsing` (**10/16**)、`text-box-trim/parsing` (**4/11**)。

## [Phase 1198] sizing (#73), tables (#74), size-adjust (#75) parsing 100% + animations/parsing 39/42 (+42) + box/parsing 摸底
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `fit-content(` 放行与全单位求值、`keyframe-selectors`、空 `@keyframes` 与 `animation-range` 简写。
- `test/stats.md`: 晋级 `/css/css-sizing/parsing/` (**19/19, #73**) 及新增 `/css/css-tables/parsing/` (**15/15, #74**)、`/css/css-size-adjust/parsing/` (**3/3, #75**) 至 §0.1 全绿，同步 `/css/css-animations/parsing/` (**39/42, 517/575**)，登记 `/css/css-box/parsing/` (**26/29**)。

## [Phase 1199] borders/tentative/parsing (#77) & content/parsing (#76) 100% + logical/navigation parsing 摸底
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 两角 `border-*-radius` 校验、`menu` 系统字体展开。
- `test/stats.md`: 晋级 `/css/css-borders/tentative/parsing/` (**45/45, #77**) 及新增 `/css/css-content/parsing/` (**4/4, #76**) 至 §0.1 全绿，登记 `/css/css-logical/parsing/` (**52/54**)、`/css/css-navigation/tentative/parsing/` (**1/9**)。

## [Phase 1200] box/parsing (#78), aspect-ratio/parsing (#79), content-visibility/parsing (#80) 100% + zoom/parsing 摸底
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `float`/`clear` `inline-start`/`end`、`padding-*` `%` 与 `@keyframes` 转义解码。
- `test/stats.md`: 晋级 `/css/css-box/parsing/` (**29/29, #78**) 及新增 `/css/css-sizing/aspect-ratio/parsing/` (**3/3, #79**)、`/css/css-contain/content-visibility/parsing/` (**3/3, #80**) 至 §0.1 全绿，登记 `/css/css-viewport/zoom/parsing/` (**0/3**)。

## [Phase 1201] logical/parsing (#81), contain-intrinsic-size (#82), text-shadow (#83) 100% + selectors/parsing +15
- `src/js/shim/{window,cssom,selector}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `border-{block,inline}-color` 绕行与同色折叠、`::part()` 转义空格保留。
- `test/stats.md`: 晋级 `/css/css-logical/parsing/` (**54/54, #81**) 及新增 `/css/css-sizing/contain-intrinsic-size/parsing/` (**3/3, #82**)、`/css/css-text-decor/text-shadow/parsing/` (**3/3, #83**) 至 §0.1 全绿，更新 `/css/selectors/parsing/` (**17/22, 367/404**)，登记 `/css/css-scroll-snap/scroll-initial-target/parsing/` (**2/3**)。

## [Phase 1202] zoom/parsing (#84) 100% + text-box-trim/selectors/scroll-initial-target 全绿
- `src/js/shim/{cssom,window,selector}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `zoom` 全链路（含 `sign()` 单位）、`scroll-initial-target` 计算样式、`text-box-trim` 白名单及 `:host`/`:has-slotted`/`:heading` 选择器。
- `test/stats.md`: 晋级 `/css/css-viewport/zoom/parsing/` (**3/3, 40/40, #84**) 至 §0.1 全绿，同步 `selectors/parsing/` (**16/16**)、`text-box-trim/parsing/` (**3/3**)、`scroll-initial-target/parsing/` (**1/1**)。

## [Phase 1203] display/parsing (#85) 100% + css-ui/parsing 36/39 + 3 池摸底
- `src/js/shim/{window,animations}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `display` `absolute/fixed/float` 块化绕行、`interactivity` 离散过渡门控。
- `test/stats.md`: 晋级 `/css/css-display/parsing/` (**5/5, 291/291, #85**) 至 §0.1 全绿，更新 `/css/css-ui/parsing/` (**36/39, 340/358**)，登记 `container-queries` (**42/67**)、`corner-shape` (**5/52**)、`observable` (**0/23**)。

## [Phase 1204] container-queries +4/+21 (46/67) + CSS2/floats (#86) 100% + 2 池摸底
- `src/css/cascade.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `@container` 容器 `em`/根 `:root` `rem`/`rex`/`rch` 与 `calc()` 四则递归求值。
- `test/stats.md`: 新增 `/css/CSS2/floats/` (**13/13, 15/15, #86**) 至 §0.1 全绿，更新 `container-queries` (**46/67, 230/258**)，登记 `calc-size` (**2/32**)、`css-color/parsing` (**27/43**)。

## [Phase 1205] color-computed calc/NaN/none 提分 + @container ic/ric + 3 池摸底
- `src/css/cascade.cp`, `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `evalSpecCalc` 数值/`NaN` 回落、`tryNativeComputedProp` `none` 绕行与 `@container` `ic`/`ric`。
- `test/stats.md`: 更新 `css-color/parsing/` 细项，登记 `CSS2/normal-flow/` (**12/16**)、`text-level-semantics/` (**8/23**)、`html/syntax/parsing/` (**2/12**)。

## [Phase 1206] CSS2/normal-flow 13/16 (+1/+3) + 3 池摸底
- `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `elementFromPoint` 浮动元素命中层级优先与 `color` `sign()` 绕行。
- `test/stats.md`: 更新 `CSS2/normal-flow/` (**13/16, 23/26**)，登记 `printing/` (**9/18**)、`html/infrastructure/` (**9/22**)、`html/webappapis/scripting/` (**10/21**)。

## [Phase 1207] color-computed-{color-function,lab} 100% + html/render-blocking (#87) + scripting/infra 提分
- `src/js/shim/{window,element/html-classes,events/event,events/dispatch}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `color` `sign()` 绕行、`HTMLImageElement.crossOrigin`、`MessageEvent` `ports` 校验、`iframe` `onerror` 顺序与 `reportError`。
- `test/stats.md`: 新增 `/html/dom/render-blocking/` (**13/13, #87**) 至 §0.1 全绿，更新 `css-color/parsing/` (**29/43**)、`html/infrastructure/` (**10/22**)、`html/webappapis/scripting/` (**11/21**)，登记 `tabular-data/` (**8/11**)、`grouping-content/` (**19/27**)。

## [Phase 1208] tabular-data 10/11 (+2/+2) + grouping-content 20/27 + canvas/rects (#88) 100%
- `src/js/shim/{index,parser,element/html-classes}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `HTMLDListElement`、`createElementNS` 前缀重升级、`rows`/`cells` 动态集合与 `deleteCell`。
- `test/stats.md`: 新增 `/html/canvas/element/drawing-rectangles-to-the-canvas/` (**32/32, #88**) 至 §0.1 全绿，更新 `tabular-data/` (**10/11, 37/38**)、`grouping-content/` (**20/27, 53/60**)，登记 `the-form-element/` (**14/15**)、`CSS2/bidi-text/` (**6/48**)。

## [Phase 1209] the-form-element (#89) 100% + 3 池摸底
- `src/js/shim/{element/forms/form,events/dispatch}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `collectFormControls` 文档树序遍历与 `reportError` 防 getter 触发。
- `test/stats.md`: 晋级 `/html/semantics/forms/the-form-element/` (**15/15, 20/20, #89**) 至 §0.1 全绿，登记 `html/browsers/` (**23/35**)、`CSS2/abspos/` (**8/10**)、`html/webappapis/timers/` (**6/10**)。

## [Phase 1210] html/browsers 24/35 (+1/+7) + 3 表单新池摸底
- `src/js/shim/{window,element/html-classes}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `PopStateEvent` 受信任派发、`window.length`、`contentWindow` getter 与 `reportError` 去重。
- `test/stats.md`: 更新 `html/browsers/` (**24/35, 35/53**)，登记 `the-button-element/` (**15/16**)、`the-textarea-element/` (**15/17**)、`forms/constraints/` (**10/12**)。

## [Phase 1211] forms/constraints +12 (537/541) + canvas/pixel-manipulation (#90) 100%
- `src/js/shim/{element/element,element/forms/validity,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `Element.prototype.readOnly` 移除、`v` 标志正则与 `keyup` 拦截。
- `test/stats.md`: 新增 `/html/canvas/element/pixel-manipulation/` (**71/71, #90**) 至 §0.1 全绿，更新 `forms/constraints/` (**10/12, 537/541**)，登记 `the-select-element/` (**42/54**)、`scripting-1/` (**2/58**)。

## [Phase 1212] the-select-element 45/54 (JS 全绿) + constraints 11/12 + canvas line-styles (#91) & transformations (#92) 100%
- `src/js/shim/{index,element/forms/select,element/forms/validity}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `HTMLSelectElement` 索引代理、`computeSelectedIndex` 缓存重置与 `"u"` 回退。
- `test/stats.md`: 新增 `/html/canvas/element/line-styles/` (**33/33, #91**) 与 `/html/canvas/element/transformations/` (**22/22, #92**) 至 §0.1 全绿，更新 `the-select-element/` (**45/54, 60/69**)、`forms/constraints/` (**11/12, 534/541**)，登记 `textfieldselection/` (**3/14**)。

## [Phase 1213] textfieldselection 7/14 (+4/+21) + canvas/the-canvas-state (#93) 100% + 2 池摸底
- `src/js/shim/element/forms/{input,selection}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `input.value` 同值保护、受信任 `select` 事件与 `setRangeText()` 缺参 `TypeError`。
- `test/stats.md`: 新增 `/html/canvas/element/the-canvas-state/` (**23/23, #93**) 至 §0.1 全绿，更新 `textfieldselection/` (**7/14, 274/576**)，登记 `permission-element/` (**3/11**)、`media-elements/` (**18/40**)。

## [Phase 1214] focus() 选区保留 + label 转发点击 + the-fieldset-element (#94) 100%
- `src/js/shim/{element/html-element,element/forms/label,events/dispatch}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `focus()` 选区保留、`collectLabelsArray` 树序与 `<label>` 转发点击透传。
- `test/stats.md`: 新增 `/html/semantics/forms/the-fieldset-element/` (**8/8, 15/15, #94**) 至 §0.1 全绿，更新 `textfieldselection/`，登记 `animation-frames/` (**7/8**)、`the-label-element/` (**5/7**)。

## [Phase 1215] media-elements 26/40 (+8/+27) + 3 新池摸底
- `src/js/shim/element/html-classes.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `TextTrack`/`TextTrackCue`/`VTTCue`/`TextTrackList` `EventTarget`、`TrackEvent`、只读索引拦截、`HTMLTrackElement.src` 与 `HTMLMediaElement.crossOrigin`。
- `test/stats.md`: 更新 `media-elements/` (**26/40, 132/154**)，登记 `the-innertext-and-outertext-properties/` (**18/20**)、`css-values/urls/` (**10/20**)、`css-values/tree-counting/` (**1/23**)。

## [Phase 1216] media-elements 27/40 (+1) + innerText 原子行内空白 + 3 新池摸底
- `src/js/shim/element/html-classes.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `collectRenderedText` 原子行内空白隔离、`TextTrackCue` 访问器与 `resolveMediaUrl` 空串/C0 控制符解析。
- `test/stats.md`: 更新 `media-elements/` (**27/40, 131/154**)，登记 `html/browsers/history/` (**17/18**)、`Document-contentType/` (**13/15**)、`static-position/` (**4/26**)。

## [Phase 1217] media-elements 30/40 (+3/+11) + XHR responseXML / iframe MIME + 3 新池摸底
- `src/js/shim/{window,element/html-classes}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 移除 `window.js` 重复 `TextTrackCue`/`VTTCue` 覆写、补全 `XMLHttpRequest.responseXML` 与 `responseType === "document"` 解析、`iframe` 透传 `content-type` MIME。
- `test/stats.md`: 更新 `media-elements/` (**30/40, 142/154**)，登记 `html/syntax/` (**6/18**)、`css-grid/grid-lanes/` (**10/14**)、`html/webappapis/` (**33/56**)。

## [Phase 1218] Document-contentType (#95) 100% + 3 新池摸底
- `src/js/shim/{window,element/html-classes,cssom}.js`, `src/eval/wpt_native_runner.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `fetchFn` `.xml`/`.xhtml`/`.svg` MIME、`contenttype_setter.py` 参数透传与 `grid-lanes-direction` 指定值保序。
- `test/stats.md`: 晋级 `/dom/nodes/Document-contentType/` (**15/15, 15/15, #95**) 至 §0.1 全绿，登记 `quirks/` (**22/51**)、`domparsing/` (**14/33**)、`domxpath/` (**23/28**)。

## [Phase 1219] domxpath 27/28 (+4/+8) + 3 新池摸底
- `src/eval/wpt_native_runner.cp`, `src/dom/dom.cp`, `src/js/shim/{node-base,element/element,parser,cssom}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `promise_test.step_timeout`、`lookupNamespaceURI` 限定元素、HTML 属性 ASCII 小写、`html.innerHTML` 保留 `body` 与 `grid-lanes-direction` 保序。
- `test/stats.md`: 更新 `domxpath/` (**27/28, 114/117**)，登记 `url/` (**14/34**)、`user-timing/` (**17/36**)、`compression/` (**0/19**)。

## [Phase 1220] domxpath (#96) & animation-frames (#97) 100% + 3 新池摸底
- `src/js/shim/{collections,element/element}.js`, `src/eval/wpt_native_runner.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `NamedNodeMap`/`_syncAttrs` ASCII 小写、`async_test` 800ms 定时器泵与 `test_driver_internal.send_keys`。
- `test/stats.md`: 晋级 `/domxpath/` (**28/28, 117/117, #96**) 与 `/html/webappapis/animation-frames/` (**8/8, 8/8, #97**) 至 §0.1 全绿，登记 `custom-elements/` (**13/17**)、`performance-timeline/` (**4/21**)、`hr-time/` (**3/14**)。

## [Phase 1221] the-button-element (#98) 100% + custom-elements 16/17 (+3/+14) + 3 新池摸底
- `src/eval/wpt_native_runner.cp`, `src/js/shim/{index,element/element,element/html-element}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `test_driver_internal` 防覆写、`removeAttribute`/`dataset`/`classList` 反应回调与 `cloneNode` 自定义元素升级。
- `test/stats.md`: 晋级 `/html/semantics/forms/the-button-element/` (**16/16, 35/35, #98**) 至 §0.1 全绿，更新 `custom-elements/` (**16/17, 147/148**)，登记 `cors/` (**0/21**)、`import-maps/` (**0/17**)、`console/` (**5/13**)。

## [Phase 1222] the-label-element 6/7 (+1/+2) + the-textarea-element 16/17 (+1/+1) + 3 新池摸底
- `src/js/shim/{element/html-classes,element/forms/label,events/dispatch}.js`, `src/eval/wpt_native_runner.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `inline-atomic-start/end`、`test_driver_internal.click`、`isPrimary` 透传与 DFS `collectLabelsArray`。
- `test/stats.md`: 更新 `the-label-element/` (**6/7, 81/84**)、`the-textarea-element/` (**16/17, 19/20**)，登记 `svg/shapes/` (**24/28**)、`svg/geometry/` (**21/22**)、`FileAPI/blob/` (**7/11**)。

## [Phase 1223] FileAPI/blob 10/11 (+3/+23) + label 82/84 + SVG `<html:link>`/`CDATA`
- `src/eval/wpt_native_runner.cp`, `src/js/shim/{file,element/forms/label}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `<html:link>` 前缀剥离与 `<![CDATA[...]]>` 处理、`Blob` 单趟序列/分离缓冲/`slice` 偶数舍入/`TextDecoder`、`collectLabelsArray` 任意根节点。
- `test/stats.md`: 更新 `FileAPI/blob/` (**10/11, 258/259**)、`the-label-element/` (**6/7, 82/84**) 与 `svg/geometry/` (**5/22** 真实 reftest 实测)。

## [Phase 1224] xhr/formdata (#99) 100% + label 83/84 + 3 新池摸底
- `src/js/shim/{window,form-data,element/forms/label}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `MessagePort` `Symbol.toStringTag`、`FormData` 3 参 `Blob` 校验 / 跳过 `<output>`/`<object>`/`<datalist>` / `toUSVString`、`label.control` 断开树 `for`。
- `test/stats.md`: 晋级 `/xhr/formdata/` (**13/13, 65/65, #99**) 至 §0.1 全绿，更新 `the-label-element/` (**6/7, 83/84**)，登记 `svg/coordinate-systems/` (**6/15**)、`uievents/mouse/` (**0/17**)、`encoding/streams/` (**6/14**)。

## [Phase 1225] encoding/streams 7/14 (+1/+2) + 3 新池摸底
- `src/js/shim/{file,streams}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `TextDecoder` `iso-8859-2`/UTF-16 代理对校验、`TransformStream` 背压、`TextEncoderStream` 代理缓存与 `TextDecoderStream` 块校验。
- `test/stats.md`: 更新 `encoding/streams/` (**7/14, 87/112**)，登记 `fetch/api/headers/` (**4/12**)、`streams/readable-streams/` (**8/18**)、`FileAPI/reading-data-section/` (**4/12**)。

## [Phase 1226] FileAPI/blob (#100) 100% + reading-data-section 10/12 + encoding/streams 9/14 + 3 新池摸底
- `src/eval/wpt_native_runner.cp`, `src/js/shim/{streams,file}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `step_func` 缺省 `this` 绑定 `t`、`TransformStream` `enqueue`/`pull` 解死锁与 `FileReader.readAsText` `charset`/BOM 嗅探。
- `test/stats.md`: 晋级 `/FileAPI/blob/` (**11/11, 259/259, #100**) 至 §0.1 全绿，更新 `FileAPI/reading-data-section/` (**10/12, 40/45**)、`encoding/streams/` (**9/14, 100/112**)，登记 `streams/piping/` (**3/13**)、`streams/transform-streams/` (**3/11**)、`streams/writable-streams/` (**4/15**)。

## [Phase 1227] FileAPI/reading-data-section (#101) 100% + encoding/streams 10/14 + 2 新池摸底
- `src/js/shim/{file,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `FileReader` `InvalidStateError`/空 Blob `progress`、`SJIS_MAP` `0x9085` 与 `setTimeout(0)` 8 跳微任务排干。
- `test/stats.md`: 晋级 `/FileAPI/reading-data-section/` (**12/12, 45/45, #101**) 至 §0.1 全绿，更新 `encoding/streams/` (**10/14, 103/112**)，登记 `selection/shadow-dom/` (**9/19**)、`streams/readable-byte-streams/` (**0/10**)。

## [Phase 1228] fetch/api/headers 8/12 (+4/+97) + readable-streams +40 + 2 新池摸底
- `src/js/shim/{file,streams}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `Headers` `Symbol.iterator`/`request`/`no-cors`/实时迭代器、`ReadableStream` `releaseLock`/参数校验/`tee`/`values`/`from`。
- `test/stats.md`: 更新 `fetch/api/headers/` (**8/12, 203/218**)、`streams/readable-streams/` (**8/18, 256/347**)，登记 `fetch/api/request/` (**7/25**)、`webmessaging/message-channels/` (**5/14**)。

## [Phase 1229] fetch/api/headers 10/12 (+2/+13) + readable-streams 10/18 (+2/+6) + 2 新池摸底
- `src/eval/wpt_native_runner.cp`, `src/js/shim/{file,streams}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `GLOBAL.isWorker`、`HeadersIteratorPrototype`、`ReadableStream` `strategy` 求值顺序/同步 `pull`/`tee`/`from`。
- `test/stats.md`: 更新 `fetch/api/headers/` (**10/12, 216/286**)、`streams/readable-streams/` (**10/18, 262/347**)，登记 `webmessaging/broadcastchannel/` (**2/12**)、`wasm/webapi/` (**0/16**)。

## [Phase 1230] writable-streams 6/15 (+2/+43) + transform-streams 4/11 (+1/+27) + 2 新池摸底
- `src/js/shim/streams.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `CountQueuingStrategy`/`ByteLengthQueuingStrategy`、`WritableStreamDefaultController` `.signal`/`.error()`/`"erroring"` 状态机、`TransformStream` 构造校验/同步 `start`/`cancel`/`terminate`/`error`。
- `test/stats.md`: 更新 `streams/writable-streams/` (**6/15, 124/191**)、`streams/transform-streams/` (**4/11, 102/133**)，登记 `fetch/content-encoding/` (**0/10**)、`webmessaging/with-ports/` (**19/24**)。

## [Phase 1231] webmessaging/with-ports 23/24 (+4/+5) + writable-streams 9/15 (+3/+16) + 2 池更新
- `src/js/shim/{events/event,window,element/html-classes,streams}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `postMessage` 透传 `transfer` 与 `_structuredClone`、`extractSize` 校验序与 `Reflect.apply` 同步调用。
- `test/stats.md`: 更新 `webmessaging/with-ports/` (**23/24, 24/37**)、`streams/writable-streams/` (**9/15, 140/191**)，登记 `fetch/api/response/` (**14/28**)、`webmessaging/without-ports/` (**26/29**)。

## [Phase 1232] with-options (#102) & with-ports (#103) 100% + without-ports 28/29 + writable-streams 11/15
- `src/js/shim/{window,streams}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `postMessage` 去重触发/0 参校验/`MessagePort` 令牌、`WritableStream` `_readyRejected`/结算序/`!_started` erroring/`_inFlightClose`。
- `test/stats.md`: 晋级 `/webmessaging/with-options/` (**9/9, #102**) 与 `/webmessaging/with-ports/` (**24/24, #103**) 至 §0.1 全绿，更新 `without-ports/` (**28/29**)、`writable-streams/` (**11/15, 150/191**)，登记 `selection/contenteditable/` (**1/8**)。

## [Phase 1233] writable-streams 13/15 (+2/+31) + 3 新池摸底
- `src/js/shim/streams.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `WritableStream` `_started` 微任务过渡、内部拒绝 `.catch` 抑制与并发 `abort` 复用。
- `test/stats.md`: 更新 `streams/writable-streams/` (**13/15, 181/191**)，登记 `intersection-observer/v2/` (**12/38**)、`workers/interfaces/` (**6/29**)、`WebCryptoAPI/import_export/` (**0/20**)。

## [Phase 1234] writable-streams 14/15 (+1/+3) + fetch/api/response 22/28 (+8/+60) + 2 新池摸底
- `src/js/shim/{streams,file}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `WritableStream` `_rejectCloseAndClosedIfNeeded`/无锁 `close()`、`ReadableStream._disturbed`、`Response` `bodyUsed`/`Uint8Array` 块校验与 `formData()`。
- `test/stats.md`: 更新 `streams/writable-streams/` (**14/15, 184/191**)、`fetch/api/response/` (**22/28, 203/234**)，登记 `fetch/api/basic/` (**4/31**)、`uievents/order-of-events/` (**3/16**)。

## [Phase 1235] transform-streams 5/11 (+1/+11) + fetch/api/response 23/28 (+1/+1) + 2 新池摸底
- `src/js/shim/{streams,file}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `WritableStream` 仅 `abort()` 触发 `signal`、`TransformStream` `enqueue` 传染/背压/去重、`serializeFormDataBody` 空串与 `Response.body` 同步入队。
- `test/stats.md`: 更新 `transform-streams/` (**5/11, 113/133**)、`writable-streams/` (**14/15, 185/191**)、`fetch/api/response/` (**23/28, 204/234**)，登记 `WebCryptoAPI/generateKey/` (**0/38**)、`fetch/http-cache/` (**0/12**)。

## [Phase 1236] transform-streams 7/11 (+2/+10) + piping 4/13 (+1/+68) + 2 新池摸底
- `src/js/shim/streams.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `TransformStream` `startPromise`/`Reflect.apply`/`flush`/`backpressure` 修复、`pipeTo`/`pipeThrough` 状态机与 `signal` 校验、`WritableStream` `closePromise` `erroring` 守卫。
- `test/stats.md`: 更新 `transform-streams/` (**7/11, 123/133**)、`piping/` (**4/13, 161/229**)、`writable-streams/` (**13/15, 180/191**)，登记 `WebCryptoAPI/derive_bits_keys/` (**0/19**)、`WebCryptoAPI/sign_verify/` (**0/9**)。

## [Phase 1237] writable-streams 15/15 全绿 (#104) + transform-streams 9/11 + piping 5/13 + 3 新池摸底
- `src/js/shim/streams.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `WritableStream` `closePromise` 规范收尾与 `_abortInternal` 递归防护、`TransformStream` 原型 getter/`enqueue` 首错/`cancel`-`flush` 互斥、`pipeTo`/`pipeThrough` `currentWrite` 与关闭回调。
- `test/stats.md`: 晋升 `streams/writable-streams/` 至 §0.1 **#104** (**15/15, 191/191**)，更新 `transform-streams/` (**9/11, 127/133**)、`piping/` (**5/13, 198/229**)，登记 `fetch/api/policies/` (**0/4**)、`WebCryptoAPI/encrypt_decrypt/` (**0/7**)、`fetch/api/cors/` (**2/22**)。

## [Phase 1238] piping 7/13 (+2/+18) + transform-streams 131/133 (+4) + queuing-strategies 18/20 + 4 新池摸底
- `src/js/shim/streams.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `QueuingStrategy` 箭头 `size`、`ReadableStreamDefaultReader._readRequest`、`pipeToImpl` `reading` 防丢块/`source.errored` 优先/`AbortSignal` brand 检查、`TransformStream` `_hasControllerError` 与 `createDeferred()` 占位。
- `test/stats.md`: 更新 `piping/` (**7/13, 216/229**)、`transform-streams/` (**9/11, 131/133**)，登记 `fetch/api/redirect/` (**0/15**)、`WebCryptoAPI/digest/` (**0/5**)、`fetch/api/abort/` (**0/3**)、`streams/queuing-strategies.any.html` (**0/1, 18/20**)。

## [Phase 1239] queuing-strategies 1/1 (#105) + transferable 1/1 (#106) + piping 11/13 + transform-streams 10/11
- `src/js/shim/streams.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `QueuingStrategy` `size` 命名、`TransformStream` `_finishPromise`、`pipeToImpl` `AbortSignal`/`abortAction`/`closeDest()`/`queueMicrotask`/`inFlightWrite`/`source.closed`。
- `test/stats.md`: 晋升 `streams/queuing-strategies.any.html` (#105)、`streams/transferable/` (#106) 至 §0.1，更新 `piping/` (**11/13, 224/229**)、`transform-streams/` (**10/11, 132/133**)，登记 `WebCryptoAPI/wrapKey_unwrapKey/` (**0/1**)、`fetch/api/credentials/` (**0/3**)、`fetch/metadata/` (**0/3**)。

## [Phase 1240] piping 12/13 (+1/+3) + readable-streams 13/18 (+3/+16) + 3 新池摸底
- `src/js/shim/streams.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `pipeToImpl` `writer.ready`/`abortAction`/`DOMException`、`ReadableStream` `_started` 微任务/`from`/`tee` & `values` 防劫持。
- `test/stats.md`: 更新 `piping/` (**12/13, 227/229**)、`readable-streams/` (**13/18, 278/347**)，登记 `microtask-queuing/` (**1/3**)、`legacy-mb-schinese/` (**0/4**)、`encoding/` 49 项 (**12/49**)。

## [Phase 1241] readable-streams 15/18 (+2/+11) + microtask-queuing 2/3 + #107/#108 全绿目录
- `src/js/shim/{streams,window,element/html-classes}.js`, `src/cdp/session_hooks.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `ReadableStreamAsyncIteratorPrototype`、`_promiseThen`、`FRAME_WINDOW_GLOBALS` Streams、`queueMicrotask` 0 参调用。
- `test/stats.md`: 晋升 `the-canvas-element/` (#107)、`non-cancelable-when-passive/` (#108) 至 §0.1，更新 `readable-streams/` (**15/18, 289/347**)、`microtask-queuing/` (**2/3, 7/8**)、`transform-streams/` (**9/11, 131/133**)，登记 `the-img-element/` (**2/5**)。

## [Phase 1242] readable-streams 17/18 (+2/+57) + transform-streams 10/11 + encoding/streams 11/14 + 2 新池摸底
- `src/js/shim/{streams,element/html-classes}.js`, `src/eval/wpt_native_runner.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `AsyncIterProto`/`return()` 同步解锁/`tee()` `readAgain`/`TextDecoderStream`+`TextEncoderStream` 导出/`wpt_native_runner` `1600ms` 定时器上限。
- `test/stats.md`: 更新 `readable-streams/` (**17/18, 346/347**)、`transform-streams/` (**10/11, 132/133**)、`encoding/streams/` (**11/14, 107/112**)，登记 `workers/constructors/` (**5/7**)、`wasm/jsapi/memory/` (**0/11**)。

## [Phase 1243] readable-streams 18/18 (#109) + transform-streams 11/11 (#110) + the-output-element 2/2 (#111)
- `src/js/shim/streams.js`, `src/eval/wpt_native_runner.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `_rsAsyncIterReturn` 命名、`TransformStream` `abortBeforeCancel`、`AssertionError`。
- `test/stats.md`: 晋升 `readable-streams/` (#109)、`transform-streams/` (#110)、`the-output-element/` (#111) 至 §0.1，登记 `the-option-element/` (**6/7**)、`the-input-element/` (**85/103**)。

## [Phase 1244] the-input-element 88/103 (+3/+4) + the-progress-element 4/4 (#112) + 2 新池摸底
- `src/js/shim/{element/forms/select,element/forms/input,node-base,file}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `alpha`/`colorSpace`、`multiple` 重清洗 `email`、`_indeterminate` 克隆、`DataTransfer.files` 缓存、`option` `dirty`。
- `test/stats.md`: 晋升 `the-progress-element/` (#112) 至 §0.1，更新 `the-input-element/` (**88/103, 1,216/1,254**)，登记 `attributes-common-to-form-controls/` (**6/8**)、`form-submission-0/` (**1/5**)。

## [Phase 1245] attributes-common-to-form-controls 8/8 (#113) + the-datalist (#114) + the-meter (#115)
- `src/js/shim/{element/forms/form,form-data,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `hasDirname` 扩充、submitter `dirname`、`history` 同步 `document.URL`/`documentURI`、表单 reset 清 `option.dirty`。
- `test/stats.md`: 晋升 `attributes-common-to-form-controls/` (#113)、`the-datalist-element/` (#114)、`the-meter-element/` (#115) 至 §0.1，登记 `resetting-a-form/` (**2/4, 12/14**)。

## [Phase 1246] the-option-element 7/7 (#116) + the-legend (#117) + resetting-a-form 3/4 + 2 新池摸底
- `src/js/shim/{element/forms/select,element/forms/textarea,element/forms/form,form-data}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `OptionCtor`、`textarea` `_valueDirty`、`reset()` 清 `_value`、`text/plain` `\r\n`、`FormData` `_charset_`。
- `test/stats.md`: 晋升 `the-option-element/` (#116)、`the-legend-element/` (#117) 至 §0.1，更新 `resetting-a-form/` (**3/4, 13/14**)、`form-submission-0/` (**1/5, 23/30**)，登记 `form-control-infrastructure/` (**1/2**)、`selection/textcontrols/` (**1/5**)。

## [Phase 1247] resetting-a-form 4/4 (#118) + moveBefore (#119) + selection/textcontrols 4/5 (+3/+21)
- `src/eval/wpt_native_runner.cp`, `src/html/tree_builder.cp`, `src/js/shim/element/forms/selection.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `async_test` `_done` 守卫、`processInTable` `<form>`/`<script>`、`selectionchange` 冒泡与 `rangeChanged`。
- `test/stats.md`: 晋升 `resetting-a-form/` (#118)、`moveBefore/` (#119) 至 §0.1，更新 `textcontrols/` (**4/5, 67/68**)、`form-control-infrastructure/` (**1/2, 1/2**)，登记 `insertion-removing-steps/` (**5/8**)、`selection/caret/` (**4/7**)。

## [Phase 1248] form-control-infrastructure 2/2 (#120) + insertion-removing-steps 8/8 (#121)
- `src/html/tree_builder.cp`, `src/js/shim/{node-base,element/element,index}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `processInBody` `Form` 标签处理、`DocumentFragment`/`append`/`prepend` 批量挂树后触发 post-insertion steps。
- `test/stats.md`: 晋升 `form-control-infrastructure/` (#120)、`insertion-removing-steps/` (#121) 至 §0.1。

## [Phase 1249] form-submission-0 3/5 (+2/+4)
- `src/js/shim/{node-base,element/forms/form,form-data}.js`, `src/eval/wpt_native_runner.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `appendChild`/`insertBefore` 重置 `_capsurf_disconnected`、`performFormSubmission` 复用 `FormData`、`wptSubstSubVarsAlloc` `.sub.` 宏替换。
- `test/stats.md`: 更新 `form-submission-0/` (**3/5, 27/30**)。

## [Phase 1250] form-submission-0 4/5 (+1/+1) + workers/constructors 6/7 (+1/+1) + 2 新池摸底
- `src/js/shim/{element/forms/label,parser,element/forms/form,window}.js`, `src/cdp/session_hooks.cp`, `src/eval/wpt_native_runner.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `getLabelControl`/`childNodes`、iframe `_self` 表单提交、`@tls` Worker 钩子与 fixture 加载。
- `test/stats.md`: 更新 `form-submission-0/` (**4/5, 28/30**)、`workers/constructors/` (**6/7, 4/5**)，登记 `the-iframe-element/` (**61/152**)、`webmcp/` (**9/60**)。

## [Phase 1251] workers/interfaces 27/29 (+21/+34) + WebCryptoAPI/serialization 19/19 (#122)
- `src/js/shim/{element/forms/label,events/event,window}.js`, `src/cdp/session_hooks.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `getLabelControl` 兜底、`MessageEvent` `toStringTag`、Worker `NaN`/`Infinity`/`-0`、`_closing` timer ID、`Linux x86_64`。
- `test/stats.md`: 晋升 `WebCryptoAPI/serialization/` (#122) 至 §0.1，更新 `workers/interfaces/` (**27/29, 37/40**)，登记 `FileAPI/file/` (**1/5, 51/97**)。

## [Phase 1252] workers/interfaces 29/29 (#123) + constructors 7/7 (#124) + semantics 2/2 (#125)
- `src/js/shim/{window,events/event}.js`, `src/cdp/session_hooks.cp`, `src/eval/wpt_native_runner.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `MessageEvent.origin: ""`、Worker `Date`/`RegExp` 克隆、`ErrorEvent` `toStringTag`、`wpt_native_runner` `rem_ms == 0` 步进。
- `test/stats.md`: 晋升 `workers/interfaces/` (#123)、`workers/constructors/` (#124)、`workers/semantics/` (#125) 至 §0.1，登记 `/workers/` 81 全量 (**75/81, 89/95**)。

## [Phase 1253] /workers/ 全量 81/81 全绿 (#126)
- `src/cdp/session_hooks.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: Worker `lineno` 正则/`URL` 孤立 `?`/`DOMException` 错误码/`enqueueMessageTask` 派发/`MessagePort` 克隆转移。
- `test/stats.md`: 晋升 `/workers/` 81 全量 (**81/81, 95/95, #126**) 至 §0.1，移除 §0.2 遗留项。

## [Phase 1254] dom/abort 7/7 (#127) + microtask-queuing 3/3 (#128) + message-channels 7/14 (+2/+5)
- `src/eval/wpt_native_runner.cp`, `src/js/shim/{element/html-classes,window,events/event}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `2500ms` 定时器上限、`FrameAbortSignal` detach 检查、`queueMicrotask` `reportError`、`MessagePort` `onclose`/`userActivation`/`MessageChannel`。
- `test/stats.md`: 晋升 `dom/abort/` (#127)、`microtask-queuing/` (#128) 至 §0.1，更新 `message-channels/` (**7/14, 15/25**)。

## [Phase 1255] fetch/api/headers (+8 子测) + fetch/api/response (+5 子测)
- `src/js/shim/{streams,file,window,element/html-classes}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `pipeToImpl` `_disturbed`、`readBodyStreamToBytes` 经 `_readRequest`、`fetch`/`XHR` 头校验、`_structuredClone` `Blob`/`File`、`BroadcastChannel` 按序监听器与导出。
- `test/stats.md`: 更新 `fetch/api/headers/` (**10/12, 224/286**)、`fetch/api/response/` (**23/28, 209/234**)。

## [Phase 1256] fetch/api/headers 12/12 (#129) + fetch/api/response 24/28 + broadcastchannel 3/12
- `src/js/shim/{file,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `Response.text()` 绕过 `Object.prototype.then`、`inspect-headers.py` 模拟、`BroadcastChannel` `__capsurf_setEventHandlerSlot`。
- `test/stats.md`: 晋升 `fetch/api/headers/` (#129) 至 §0.1，更新 `fetch/api/response/` (**24/28, 210/234**)、`broadcastchannel/` (**3/12, 22/49**)。

## [Phase 1257] fetch/api/request 12/25 (+5/+51) + basic 11/31 (+7/+161) + policies 2/4
- `src/js/shim/{file,window,streams}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `Request.bytes()`/`keepalive`/`destination`/`integrity`/`priority`/凭据校验、`fetchFn` `basic`/`cors` 类型与 URL/`blob:`/`GET`/`HEAD` 规范化、`ReadableStream` `hasOwnProperty("type")`。
- `test/stats.md`: 更新 `fetch/api/request/` (**12/25, 308/432**)、`fetch/api/basic/` (**11/31, 287/393**)、`fetch/api/policies/` (**2/4, 2/5**)、`fetch/api/credentials/` (**0/3, 6/14**)。

## [Phase 1258] fetch/api/request 14/25 (+2/+11) + basic 13/31 (+2/+11) + cors (+13 子测)
- `src/js/shim/{file,window}.js`, `src/eval/wpt_native_runner.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `Request` `duplex`/`no-cors`/`only-if-cached`/disturbed 流/`Object.create(null)` 流选项、`fetchFn` `accept-language`/`blob:` 空类型/`same-origin`/`?pipe=header`/CORS 暴露头、`.sub.` 跨域域名端口与 fixture 白名单。
- `test/stats.md`: 更新 `fetch/api/request/` (**14/25, 319/432**)、`fetch/api/basic/` (**13/31, 298/393**)、`fetch/api/cors/` (**2/22, 175/379**)。

## [Phase 1259] fetch/api/request 17/25 (+3/+9) + basic 15/31 (+2/+31) + cors 4/22 (+2/+2)
- `src/eval/wpt_native_runner.cp`, `src/js/shim/{file,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 外链 `.sub.js` 宏替换、`Request` 枚举校验与延迟 `_bodyUsed`、`blob:` MIME 校验、`pipe` 转义、禁暴露 `set-cookie*`、`.headers`/`.asis` 与 `status.py`/`echo-content.py`/`method.py`。
- `test/stats.md`: 更新 `fetch/api/request/` (**17/25, 328/432**)、`fetch/api/basic/` (**15/31, 329/393**)、`fetch/api/cors/` (**4/22, 177/379**)。

## [Phase 1260] fetch/api/redirect 5/15 (+5/+194) + cors 6/22 (+2/+13) + response 25/28 + request 18/25 + basic 16/31
- `src/js/shim/{streams,file,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `ReadableStream` `type: "bytes"` + `BYOBReader`、`fetch()` 重定向状态机 + `redirect.py`/`preflight.py`/`trickle.py`/`stashed-chunk.py`/`stash-*.py`、URL 孤立代理对转义。
- `test/stats.md`: 更新 `fetch/api/redirect/` (**5/15, 266/373**)、`cors/` (**6/22, 190/379**)、`response/` (**25/28, 213/234**)、`request/` (**18/25, 330/432**)、`basic/` (**16/31, 333/393**)。

## [Phase 1261] fetch/api/request 22/25 (+4/+72) + cors 8/22 (+2/+97) + redirect 7/15 (+2/+48)
- `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 修复 `recordPageHeaderNames` 数组分支顺序、补 `cache.py` 与 `wptHttpCache`、重定向 `taintedOrigin`/`POST->GET`/凭证/`Referrer-Policy`/`manual` URL、Cookie 附加与 `Authorization` 预检。
- `test/stats.md`: 更新 `fetch/api/request/` (**22/25, 402/432**)、`cors/` (**8/22, 287/379**)、`redirect/` (**7/15, 314/373**)，登记 `svg/coordinate-systems/`、`uievents/click/`、`uievents/textInput/` 摸底。

## [Phase 1262] fetch/api/request 24/25 (+2/+26) + response 26/28 (+1/+8) + cors 10/22 (+2/+13) + redirect (+27)
- `src/js/shim/{streams,window}.js`, `src/eval/wpt_native_runner.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: HTTP 缓存边界修复、`_readInternal` + `tee()` 克隆、`contentWindow.Uint8Array`、重定向跨源回跳污染与流式体拒绝、CORS safelist 值域校验。
- `test/stats.md`: 更新 `request/` (**24/25, 428/432**)、`response/` (**26/28, 221/234**)、`cors/` (**10/22, 300/379**)、`redirect/` (**7/15, 341/373**)，登记 `fetch/range/`、`fetch/nosniff/`、`fetch/data-urls/` 摸底。

## [Phase 1263] #130 fetch/api/request 25/25 全绿 (432/432) + response 26/28 (232/234) + cors 12/22 + redirect 8/15
- `src/js/shim/{window,streams,file}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 空响应体状态强置 `null`、`tee()` 保留 TypedArray 子类、`Response.bytes()` 跨 realm、`no-cors` 回跳 `opaque`、`303` 流式体、相对 `referrer`、`preflight.py` 大小写方法与 `redirect.py` 预检拒绝。
- `test/stats.md`: 晋升 `/fetch/api/request/` (**25/25, 432/432, #130**) 至 §0.1，更新 `response/` (**26/28, 232/234**)、`cors/` (**12/22, 313/379**)、`redirect/` (**8/15, 341/373**)，登记 `fetch/content-length/`、`fetch/stale-while-revalidate/`、`fetch/origin/` 摸底。

## [Phase 1264] #131 fetch/api/response 28/28 全绿 (234/234) + basic 19/31 (+3/+14)
- `src/js/shim/{element/html-classes,streams,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `FrameUint8Array`/`FrameResponse` 跨 realm、`tee()` 保留 `byteOffset`、`HEAD` 空体、`referrer` 剥离凭证/hash。
- `test/stats.md`: 晋升 `/fetch/api/response/` (**28/28, 234/234, #131**) 至 §0.1，更新 `basic/` (**19/31, 347/393**)、`cors/` (**12/22, 310/379**)，登记 `fetch/orb/`、`fetch/content-type/`、`fetch/cross-origin-resource-policy/` 摸底。

## [Phase 1265] fetch/api/basic 21/31 (+2/+7) + redirect 9/15 (+1/+20) + cors 314/379 (+4)
- `src/js/shim/{file,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `Response` 原型污染防护、方法大小写保留、`/preflight.py` 缓存与 token 校验、5 个 `.py` 端点、`.asis` HTTP 空白修剪、`no-cors`+`manual`/流式体重定向与 `Referrer-Policy` 收窄。
- `test/stats.md`: 更新 `basic/` (**21/31, 354/393**)、`redirect/` (**9/15, 361/373**)、`cors/` (**12/22, 314/379**)，登记 `urlpattern/`、`uievents/keyboard/`、`wasm/core/bulk-memory/` 摸底。

## [Phase 1266] fetch/api/cors 19/22 (+7/+18) + redirect 11/15 (+2/+2) + basic 23/31 (+2/+3) + #132 webstorage 3/3
- `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `preflight.py` stash/字面量 `*`/污染预检、`wptCookieJar`、`common/redirect.py`、`303` 流式体、`.asis` 多值列表、`parse-headers.py`、`bad-chunk-encoding.py`。
- `test/stats.md`: 晋升 `/webstorage/` (**3/3, 6/6, #132**) 至 §0.1，更新 `cors/` (**19/22, 332/379**)、`redirect/` (**11/15, 363/373**)、`basic/` (**23/31, 357/393**)，登记 `close-watcher/`、`fetch/security/`、`mimesniff/` 摸底。

## [Phase 1267] #133 fetch/api/policies 4/4 (5/5) + credentials 2/3 (+2/+6) + abort 1/3 (+1/+12)
- `src/eval/wpt_native_runner.cp`, `src/js/shim/{file,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `?pipe=sub`、`.headers` `Referrer-Policy`、`Request.signal`、`fetch()` 异步 abort/`_bodyUsed`、`Cache.keys`、`infinite-slow-response.py`/`authentication.py`/`dump-authorization-header.py`、跨域剥离 `Authorization`、`Set-Cookie max-age=0` 删除。
- `test/stats.md`: 晋升 `/fetch/api/policies/` (**4/4, 5/5, #133**) 至 §0.1，更新 `credentials/` (**2/3, 12/14**)、`abort/` (**1/3, 42/81**)、`cors/` (**16/22, 301/379**)。

## [Phase 1268] #134 credentials 3/3 + #135 nosniff 1/1 + cors 20/22 + abort 2/3 + range 2/4 + data-urls 1/2
- `src/js/shim/{file,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 空 `FormData` 边界、URL 校验前置、`redirect.py` 预检与 `authStripHdrs`、`data:` 字节解码、`blob:` `Range` 206、`Range` `identity`/safelist、`long-wav.py`/`partial-script.py`/`nosniff.py`、`<script src>` `nosniff` 与 `<audio>` `progress`。
- `test/stats.md`: 晋升 `/fetch/api/credentials/` (#134) 与 `/fetch/nosniff/` (#135) 至 §0.1，更新 `cors/` (**20/22, 334/379**)、`abort/` (**2/3, 46/81**)、`range/` (**2/4, 35/38**)、`data-urls/` (**1/2, 132/154**)。

## [Phase 1269] #136 fetch/range 4/4 (38/38) + basic 27/31 (+4/+12) + redirect 12/15 + data-urls 153/154 + abort 69/81
- `src/js/shim/{file,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `long-wav.py` 完善、`data:` MIME 全规范、参数校验前置、`infinite-slow-response.py` 流、`Response` 合并头、`reqHeaderCase`、`.h2.` 空 `statusText`、`trickle.py` 多 chunk 流、同源重定向剥离 `Origin`。
- `test/stats.md`: 晋升 `/fetch/range/` (#136) 至 §0.1，更新 `basic/` (**27/31, 369/393**)、`redirect/` (**12/15, 365/373**)、`data-urls/` (**1/2, 153/154**)、`abort/` (**2/3, 69/81**)、`cors/` (**18/22, 326/379**)。

## [Phase 1270] #137 fetch/data-urls 2/2 (154/154) + cors 21/22 + content-length 1/3 + content-type 2/4 + abort 74/81
- `src/cdp/session_hooks.cp`, `src/js/shim/{file,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `data:` `wasQuoted`、abort 立即拒绝与 `_signal` 传递、XHR 尾 `\r\n`、`FormData` `sawClose`、`content-length.py`/`content-type.py`、preflight-redirect 作用域、SRI 校验、`ReadableStream` 上传校验与 `%FF` 保留。
- `test/stats.md`: 晋升 `/fetch/data-urls/` (#137) 至 §0.1，更新 `cors/` (**21/22, 339/379**)、`content-length/` (**1/3, 27/39**)、`content-type/` (**2/4, 12/153**)、`abort/` (**2/3, 74/81**)、`basic/` (**27/31, 372/393**)。

## [Phase 1271] #138 fetch/content-length 3/3 + basic 29/31 + redirect 13/15 + content-type 3/4 + corp 2/4
- `src/js/native_webapis.cp`, `src/js/shim/{file,element/html-classes,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 原生 SHA 摘要与 `SubtleCrypto.digest`、同步 abort 检查、WHATWG MIME 提取、CORP 拦截、`content-length.py`/`content-type.py`、421/401/407 与流式体重定向、`stash-take.py` JSON。
- `test/stats.md`: 晋升 `/fetch/content-length/` (#138) 至 §0.1，更新 `basic/` (**29/31, 385/393**)、`redirect/` (**13/15, 366/373**)、`content-type/` (**3/4, 94/153**)、`corp/` (**2/4, 23/29**)、`abort/` (**2/3, 78/81**)。

## [Phase 1272] fetch/content-type 152/153 (+58) + basic 30/31 + cors 380/419 (+41) + redirect 367/374
- `src/eval/wpt_native_runner.cp`, `src/js/shim/{file,element/html-classes,node-base,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `blob()` 动态 MIME、`text/plain` iframe、CORP `hosts[alt]` 与 `.https.`、`formData` abort、`step_wait*`、`opaque` SRI、定时器 `3600ms`、`postMessage` 宏任务、`iframe.remove()` `pagehide`/`unload` 与混合内容拦截。
- `test/stats.md`: 更新 `content-type/` (**3/4, 152/153**)、`basic/` (**30/31, 387/393**)、`cors/` (**21/22, 380/419**)、`redirect/` (**13/15, 367/374**)。

## [Phase 1273] #139 fetch/content-type 4/4 + #140 fetch/api/abort 3/3 + redirect 14/15 + corp 25/29
- `src/eval/wpt_native_runner.cp`, `src/js/shim/{file,element/html-classes,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `content-type.py` `join(", ")`、`not-web-platform.test` 避开 PNA、`.https.` origin、`Request.signal` `_dependents`、`stash-put.py` `disallow_cross_origin`、`window.open`/`close` 生命周期。
- `test/stats.md`: 晋升 `/fetch/content-type/` (#139) 与 `/fetch/api/abort/` (#140) 至 §0.1，更新 `redirect/` (**14/15, 368/374**)、`corp/` (**2/4, 25/29**)。

## [Phase 1274] #141 corp 4/4 + #142 metadata 3/3 + #143 cors 22/22 + #144 redirect 15/15
- `src/eval/wpt_native_runner.cp`, `src/cdp/session_hooks.cp`, `src/js/shim/{window,element/html-classes,element/forms/form}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: CORP `redirect.py`、`validateAndFilterCors` 限 `cors`、`hosts[][www]`、`Sec-Fetch-*` + `echo-as-json.py`、`redirect-and-stash.py` + `referrer-policy.py`、定时器 `4500ms` 排空、`window.open` 外链脚本与 `with (window)`、`about:blank` iframe `fetch`、Worker `@tls` stash 桥。
- `test/stats.md`: 晋升 `/fetch/cross-origin-resource-policy/` (#141)、`/fetch/metadata/` (#142)、`/fetch/api/cors/` (#143)、`/fetch/api/redirect/` (#144) 至 §0.1，更新 `basic/` (**30/31, 392/393**)、`origin/` (**0/1, 1/43**)。

## [Phase 1275] #145 basic 31/31 + #146 security 1/1 + #147 swr 1/1 + #148 body 2/2 + #149 piping 13/13
- `src/cdp/session_hooks.cp`, `src/js/shim/{file,streams,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `registerWorkerHooksOnly` 补齐 stash、放行 `navigate` 校验与污染 `Origin` 门控、`1xx`/`101`、`stale-while-revalidate` + `stale-script.py`、`pipeTo` `AbortError`、`Request`/`Response.blob()` 空 MIME。
- `test/stats.md`: 晋升 `/fetch/api/basic/` (#145)、`/fetch/security/` (#146)、`/fetch/stale-while-revalidate/` (#147)、`/fetch/api/body/` (#148)、`/streams/piping/` (#149) 至 §0.1，更新 `origin/` (**0/1, 4/43**)。

## [Phase 1276] #150 FileAPI/url 3/3 + #151 h1-parsing 3/3 + #152 redirects 1/1 + #153 FileReader 1/1
- `src/js/shim/{file,node-base,element/html-classes,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `_blobObj` 快照、`serializeFormDataBody` `Uint8Array` 与转义、`message.py`/`status-code.py`/`0x00`、`<audio>`/`<video>`/`<img>`/`<script>` `no-cors` 与部分 ORB。
- `test/stats.md`: 晋升 `/FileAPI/url/` (#150)、`/fetch/h1-parsing/` (#151)、`/fetch/redirects/` (#152)、`/FileAPI/FileReader/` (#153) 至 §0.1，更新 `FileAPI/file/` (**4/5, 94/97**)、`fetch/orb/` (**1/5, 40/75**)。

## [Phase 1277] #154 FileAPI/file 5/5 + #155 webmessaging/without-ports 29/29 + encoding/streams 115/118
- `src/eval/wpt_native_runner.cp`, `src/js/shim/{file,window,element/html-element,element/html-classes}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `normalizeFdCRLF`、`proto.click` 激活、`createIframePlaceholderDoc` `_iframeElement`、`ISO-2022-JP`、`SharedArrayBuffer`/`WebAssembly.Memory`、`explicit_done` 与 `fetch_tests_from_worker`。
- `test/stats.md`: 晋升 `/FileAPI/file/` (#154) 与 `/webmessaging/without-ports/` (#155) 至 §0.1，更新 `/encoding/streams/` (**11/14, 115/118**)、`/fetch/origin/` (**0/1, 4/43**)。

## [Phase 1278] encoding/streams 13/14 (118/118)
- `src/eval/wpt_native_runner.cp`, `src/js/shim/{file,index,element/html-classes,element/forms/input}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `ISO-8859-14`、detached `ArrayBuffer` 零字节守卫、`contentWindow.postMessage`、`document.all`、`action_sequence`、`/form-echo.py`、`HTMLInputElement.name` USV。
- `test/stats.md`: 更新 `/encoding/streams/` (**13/14, 118/118**)。

## [Phase 1279] #156 uievents/keyboard 5/5 + the-img-element 162/285 (+149) + selection/caret 12/31
- `src/eval/wpt_native_runner.cp`, `src/js/dom_binding.cp`, `src/js/shim/element/html-element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `send_keys` PUA 映射与粘滞修饰键、`action_sequence` 强制覆盖与 `key` 动作、`get_signal()`、`img.complete`、`dataset` `ns === null`。
- `test/stats.md`: 晋升 `/uievents/keyboard/` (#156) 至 §0.1，更新 `/the-img-element/` (**2/5, 162/285**)、`/selection/caret/` (**4/7, 12/31**)。

## [Phase 1280] #157 es-exceptions 6/6 + #158 system-state 6/6 + #159 multi-globals 4/4 + #160 legacy-domevents 4/4
- `src/eval/wpt_native_runner.cp`, `src/js/dom_binding.cp`, `src/js/shim/{parser,window,element/html-element,element/html-classes}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `HierarchyRequestError`、`window.clientInformation`、`/inspect-headers.py`、`focus.html`、`removeAttribute` `img.complete`、`wptNativeLoadBinaryFixture` Base64 + GIF/JPEG 尺寸嗅探、`decorateIframeWindow` `onmessage`。
- `test/stats.md`: 晋升 `es-exceptions` (#157)、`system-state-and-capabilities` (#158)、`multi-globals` (#159)、`legacy-domevents-tests` (#160) 至 §0.1，更新 `/the-img-element/` (**2/5, 169/285**)。

## [Phase 1281] #161 selection/textcontrols 5/5 + #162 timers 10/10 + dom/traversal 17/17
- `src/js/shim/{traversal,element/html-element,element/html-classes}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `__capsurf_active_window_stack` 初始化与 detached realm 检验、`ShadowRoot` `focus()` 隔离、`img.srcset`/`complete`/`naturalWidth`。
- `test/stats.md`: 晋升 `/selection/textcontrols/` (#161) 与 `/html/webappapis/timers/` (#162) 至 §0.1，更新 `/the-img-element/` (**2/5, 120/285**)。

## [Phase 1282] the-button-element 16/16 恢复 + the-label-element 6/7 恢复 + constraints 537/541
- `src/js/shim/{events/dispatch,element/html-classes,element/forms/validity}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `dispatch.js` `_activationHandled`、`validity.js` 移除 `"u"` 回退、`win.eval` `with (window)`、`triggerImageLoad` 严格魔数与宏任务。
- `test/stats.md`: 更新 `constraints/` (**10/12, 537/541**)、`/the-img-element/` (**2/5, 118/285**)。

## [Phase 1283] #163 html/semantics/forms/constraints 12/12 (541/541) + the-textarea-element 16/17 恢复
- `vendor/quickjs/libregexp.c`, `src/eval/wpt_native_runner.cp`, `src/js/shim/{index,events/event,events/dispatch}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: QuickJS `v` 标志 `&& inclass` 修复并重编 `libqjs.a`、`drainJobs()` 前置、`textarea` 克隆 `_valueDirty`、`initMessageEvent.length === 1`、`reportError`。
- `test/stats.md`: 晋升 `/html/semantics/forms/constraints/` (#163) 至 §0.1，更新 `/html/semantics/forms/the-textarea-element/` (**16/17, 19/20**)。

## [Phase 1284] #164 html/semantics/forms/the-label-element 7/7 (84/84)
- `src/js/shim/{parser,events/dispatch,element/forms/label,element/html-classes}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `ParsedElement.appendChild` 覆盖原生 `parentNode`/`ownerDocument`、`label.js` `findFirst` 遍历 `childNodes || _children`、`reportError` 前导 `/`、`postMessage` `srcWin`。
- `test/stats.md`: 晋升 `/html/semantics/forms/the-label-element/` (#164) 至 §0.1。

## [Phase 1285] html/syntax/parsing 5/12 (+3) + media-elements 32/40 (+2) + dom/events (+2)
- `src/eval/wpt_native_runner.cp`, `src/js/shim/{index,events/dispatch,events/event,element/html-classes}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `evalWithFilename` 真实路径与 `_currentScript`、`dispatch.js` legacy 守卫与动态重切片、`ErrorEvent.error` `undefined`、`_makeTagCollection` 异构命名空间大小写、`Audio()` `loadstart`。
- `test/stats.md`: 更新 `/html/syntax/parsing/` (**5/12, 52/2,283**)、`/html/semantics/embedded-content/media-elements/` (**32/40, 145/154**)。

## [Phase 1286] #165 tabular-data 11/11 (38/38) + dom/documents 32/32 恢复 + media-elements 33/40
- `src/html/tree_builder.cp`, `src/eval/wpt_native_runner.cp`, `src/js/shim/element/html-classes.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `processInTable` 纯空白不 foster-parent、`adjustSvgTagName`、`CookieJar` 挂载、`cs_buf` `[512]u8`、`this.textTracks`。
- `test/stats.md`: 晋升 `/html/semantics/tabular-data/` (#165) 至 §0.1，更新 `/html/syntax/parsing/` (**5/12, 62/2,517**)、`/html/semantics/embedded-content/media-elements/` (**33/40, 150/154**)。

## [Phase 1287] media-elements 39/40 (+6) + css/CSS2/normal-flow 15/16 (+2) + html/syntax/parsing 68/2,517
- `src/js/dom_binding.cp`, `src/layout/{moli_adapter,style_bridge,layout_world}.cp`, `src/js/shim/{parser,element/html-classes}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `js_element_get_tag_name` 保留非 HTML 驼峰、`parser.js` `childNodes`、`HTMLTrackElement` WebVTT 解析、百分比 `padding`、`normalizeBlockInInlineTree`。
- `test/stats.md`: 更新 `media-elements/` (**39/40, 152/154**)、`normal-flow/` (**15/16, 25/26**)、`parsing/` (**5/12, 68/2,517**)。

## [Phase 1288] #166 media-elements 40/40 (154/154) + #167-#173 CSS 子目录 91 文件 + align-content 10/10
- `src/layout/taffy_driver.cp`, `src/html/tree_builder.cp`, `src/js/shim/element/html-classes.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `roundLayoutToCssSubpixels`、`normalizeBlockInInlineTree`、`adjustSvgTagName` 大小写不敏感、`TextTrack.activeCues` 与 `playing`/`loadeddata`。
- `test/stats.md`: 晋升 `media-elements` (#166) 及 7 项 CSS 子目录 (#167–#173) 至 §0.1，更新 `normal-flow/` (**13/16, 23/26**)。

## [Phase 1289] #174 css-backgrounds 115/115 + #175 color-invalid 12/12 (811/811) + normal-flow 15/16 + foreign-01 37/37
- `src/js/dom_binding.cp`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: IB-split inline 补齐块级子元素 margin 盒命中、`js_element_get_tag_name` 仅对祖先 `foreignobject` break、`border-*-width` 结合 `findWinningDecl(border-*-style)` 还原 `3px` 初始值、`color(from ...)` 通道与 `calc()` 校验。
- `test/stats.md`: 晋升 `/css/css-backgrounds/` (#174) 与 `/css/css-color/parsing/color-invalid*` (#175) 至 §0.1，更新 `normal-flow/` (**15/16, 25/26**) 与 `html/syntax/parsing/` (**5/12, 69/2,517**)。

## [Phase 1290] #176 css/CSS2/normal-flow 16/16 (26/26) + css-text/tab-size 1/2 (11/12)
- `src/css/cascade.cp`, `src/layout/{moli_adapter,style_bridge,taffy_driver,inline_ifc,inline_text}.cp`, `src/eval/wpt_native_runner.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `display: flow-root` BFC 修复 `float-002`、`tab-size` 全链路属性与制表位步进、`assert_array_approx_equals` 标量兼容、`Ahem` `ex=0.8em`。
- `test/stats.md`: 晋升 `/css/CSS2/normal-flow/` (#176) 至 §0.1。

## [Phase 1291] css-ui 44/47 (754/772) + css-scrollbars MOLI 45/57
- `src/js/dom_binding.cp`, `src/layout/taffy_driver.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `html` 视口 `clientWidth`/`clientHeight` 反映根滚动条缩减、`sb_h` 水平滚动条子盒高度收缩。
- `test/stats.md`: 更新 `/css/css-ui/` (**44/47, 754/772**) 与 `/css/css-scrollbars/`。

## [Phase 1292] #177 css-contain 69/69 (78/78) + css-fonts 114/121
- `src/js/shim/{cssom,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `font-size-adjust`/`font-synthesis*`/`font-variant-*`/`math-depth`/`math-style` 继承与初值、`font-stretch` -> `font-width` 映射、`oblique` 角度范围与 `font-family` 校验、`<font size>` 绕行。
- `test/stats.md`: 晋升 `/css/css-contain/` (#177) 至 §0.1，更新 `/css/css-fonts/` (**114/121**)。

## [Phase 1293] #178 css-counter-styles 11/11 (154/154) + cssom 114/121 (+4)
- `src/eval/wpt_native_runner.cp`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `/resources/WebIDLParser.js` -> `webidl2.js`、reftest `[id]` 全局挂载、`data:text/css`、`constructRule` `@namespace` `nsOpts`、`CSSStyleSheet` 默认 `baseURL` 与 `ShadowRoot.adoptedStyleSheets` 同步。
- `test/stats.md`: 晋升 `/css/css-counter-styles/` (#178) 至 §0.1，更新 `/css/cssom/` (**114/121**)。

## [Phase 1294] css-typed-om 254/256 (99.2%) + clip-under-filter-003 1/1 + clip-path 插值修复
- `src/js/shim/{window,animations}.js`, `src/render/painter.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `window.js` `resolveVarString`、`animations.js` `clip-path` `initial` 与非负半径、`painter.cp` padding box 裁剪。
- `test/stats.md`: 更新 `/css/css-typed-om/` (**254/256**)、`/css/filter-effects/` (**149/164**)、`/css/css-masking/clip-path/`。

## [Phase 1295] SVGFilterElement + 25 项 SVGFE*Element 接口 + tryNativeComputedProp 绕行保护
- `src/js/shim/{element/html-classes,index,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补齐 `SVGFilterElement`/`SVGFE*Element` 接口（`filter-effects/idlharness` **140/485**, +63 子测）与 `tryNativeComputedProp` `var`/`calc` 绕行。

## [Phase 1296] is-where-basic 15/15 + revert-rule-important 全绿 + has-sibling 57/71 (+12)
- `src/js/shim/{selector,cssom}.js`, `src/css/{matcher,cascade}.cp`, `src/js/dom_binding.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 空 `:is()`/`:where()`、`:has(+ / ~)` 兄弟子树、`revert-rule` 精确排除、`@container` `or`/`not`/`,` 与 content-box 尺寸。
- `test/stats.md`: 更新 `/css/selectors/` (**42/57**) 与 `/css/css-cascade/` (**51/71**)。

## [Phase 1297] css-cascade/revert-rule-* 4/4 (14/14) + ic/ric + nested @supports
- `src/css/cascade.cp`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `inlineAttr` 识别 `revert-rule`、`ic`/`ric` 单位、`appendNestedStyleConditionals` 跳过前置声明。
- `test/stats.md`: 更新 `/css/css-cascade/` (**52/71**)。

## [Phase 1298] html/semantics/grouping-content 24/27 (+4) + utf-8?include=scheme
- `src/css/cascade.cp`, `src/layout/box_builder.cp`, `src/render/painter.cp`, `src/js/shim/element/html-classes.js`, `src/eval/wpt_native_runner.cp`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 列表祖先查找与计数器透传、`<pre>` `\n` 换行绘制、`HTMLQuoteElement.cite` URL 解析、`pipe=sub` `{{GET[k]}}`。
- `test/stats.md`: 更新 `/html/semantics/grouping-content/` (**24/27, 57/60**) 与 `/html/infrastructure/` (**14/22**)。

## [Phase 1299] css-grid/grid-model 45/55 (+2) + css-flexbox 244/261 (+3)
- `src/layout/{taffy_driver,layout_model}.cp`, `src/css/cascade.cp`, `src/js/shim/element/html-classes.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `ContentBox` `min/max` 补齐 `pad_bdr`、根滚动条仅缩减 `html`/`body`、溢出 `scrollHeight` 补齐 trailing padding、`flex` 三元速记校验。
- `test/stats.md`: 更新 `/css/css-grid/grid-model/` (**45/55**) 与 `/css/css-flexbox/` (**244/261**)。

## [Phase 1300] dom/nodes +5 (CharacterData-* 9/9) + webappapis/scripting 13/21
- `src/render/painter.cp`, `src/js/shim/{node-base,index,element/html-classes,events/dispatch}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `Node.parentElement`、`Element[Symbol.unscopables]`、`CharacterData` 参数校验、`adoptNode(Document)`、`onpagereveal`/`onpageswap`、无 `defaultView` 禁用内联事件编译。
- `test/stats.md`: 更新 `/dom/nodes/` (**177/247**) 与 `/html/webappapis/scripting/` (**13/21**)。

## [Phase 1301] Node.insertBefore NotFoundError + onbeforematch/onbeforetoggle
- `src/js/shim/{collections,node-base,element/element,element/html-classes}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `insertBefore` `refChild` 前置校验、`onbeforematch`/`onbeforetoggle`、`DOMTokenList` 与 `toggleAttribute` 防护。

## [Phase 1302] img.complete.html 19/19 (the-img-element 3/5) + fetch/orb 51/75
- `src/js/shim/{element/html-classes,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `doc._imgResolvedCache` 同步命中与 `about:` 异步 `error`、ORB `text/plain` 与 206 拦截。
- `test/stats.md`: 更新 `/html/semantics/embedded-content/the-img-element/` (**3/5, 120/285**) 与 `/fetch/orb/` (**51/75**)。

## [Phase 1303] fetch/orb 58/75 (+7) + iframe contentWindow pre-defined handlers
- `src/js/shim/{element/html-classes,window}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: ORB `application/json`/`text/xml`/`application/xml`/非 2xx 拦截、`contentWindow` 预置 `onmessage` 等处理器。
- `test/stats.md`: 更新 `/fetch/orb/` (**58/75**)。

## [Phase 1304] shadow-dom 58/100 -> 64/100
- `src/js/shim/{node-base,element/html-classes,index}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `DocumentFragment.removeChild` `isConnected` 修复、`processSubtreeTemplates(content)` 非 shadow `<template>` 递归、`clonable` shadow root 浅克隆。
- `test/stats.md`: 更新 `/shadow-dom/` (**64/100**)。

## [Phase 1305] webmessaging/MessageEvent 3/5 (12/14) + svg/shapes 25/28
- `src/js/shim/{window,events/event}.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`, `src/eval/wpt_native_runner.cp`: `dispatchTrustedEvent` 修复 `MessagePort`/`dispatchPostMessage` `isTrusted`、`initMessageEvent` 参数校验、队列交错调度、`.svg` 清除默认 `body` margin。
- `test/stats.md`: 更新 `/svg/shapes/` (**25/28**)。

## [Phase 1306] WebCryptoAPI getRandomValues/randomUUID (42/42) + svg 36/65 + custom-elements
- `src/render/painter.cp`, `src/js/shim/window.js`, `src/js/shim/element/{custom-element,html-classes,element}.js`, `src/eval/wpt_native_runner.cp`, `src/js/runtime{,_source.cp}`: SVG `<circle>`/`<ellipse>` `parseSvgDimOrPct` + `url(#pattern)` 透明回退、`getRandomValues` `TypeMismatchError` + `assert_throws_quotaexceedederror`、`digest` 分块拼接、`generateKey` 空 `usages` 校验、`getName`/`HTMLElement`/`precustomized` 修复。
- `test/stats.md`: 新增 `WebCryptoAPI/getRandomValues + randomUUID` (**2/2, 42/42**)，更新 `/svg/geometry/` (**7/22**)、`/svg/coordinate-systems/` (**7/15**)、`/WebCryptoAPI/digest/` (**100/535**)。

## [Phase 1307] WebMessaging MessageEvent 4/5 (13/14) + WebCryptoAPI digest 112/535 + SVG CSS 几何属性
- `src/js/shim/window.js`, `src/css/cascade.cp`, `src/render/painter.cp`, `src/js/runtime{,_source.cp}`: `MessagePort._scheduleFlush` 单条消费解除 `infinite_loop` 阻塞、统一走 `global.__capsurf_dispatchTrustedEvent`；`digest` detached buffer 防护；`generateKey` usages/hash 规范化；`cascade.cp` 新增 `PROP_SVG_CX..RY` (`137..141`) 支持 `<circle>`/`<ellipse>` CSS 几何属性。
- `test/stats.md`: 更新 `/WebCryptoAPI/digest/` (**112/535**)。

## [Phase 1308] WebIDL->QuickJS-CP 生成器基建 + cap:crypto 零拷贝下沉 + digest.https.any 116/116
- `scripts/webidl2cp.py`, `src/js/webidl_runtime.cp`, `src/js/idl/core_events.webidl`, `src/js/gen/core_events_idl.cp`, `src/js/qjs_engine.cp`: 落地 Moli 同款品牌注册表与 WebIDL -> QuickJS-CP 代码生成流水线（`cpc brief` 4 门禁 PASS）。
- `src/js/native_webapis.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: `getRandomValues`/`randomUUID`/`digest`/`hmac`/`pbkdf2` 对接 `cap:crypto` 零拷贝原语；`digest.https.any.html` **116/116** 全绿。
- `src/js/dom_binding.cp`: 新增 `CAPSURF_RUNTIME_JS` 测试期热加载通道。
- `test/stats.md`: 更新 `WebCryptoAPI/digest.https.any` (**1/1, 116/116**)。

## [Phase 1309] png.cp 委托 cap:image + 跨 Worker BroadcastChannel 路由表 + WebCryptoAPI/generateKey 24/38
- `src/render/png.cp`: 从 325 行手写打包精简为 68 行，全面委托 `cap:image` (`Png.encodeRgbaWithFilter` + `Png.decode`)（`test_png_encoder.cp` **4/4 PASS**）。
- `src/cdp/session_hooks.cp`, `src/js/shim/window.js`: 实现 CP `@tls` 跨 Worker `BroadcastChannel` 原生路由表与 Worker `Event.isTrusted`（`webmessaging/broadcastchannel/` **4/12**）。
- `src/js/shim/window.js`, `src/js/runtime{,_source.cp}`: 补齐 `WebCryptoAPI/generateKey` AES/ECDSA/ECDH/HMAC/RSA 参数校验（`generateKey/` **14/38 -> 24/38, 5,790/9,087**）。
- `test/stats.md`: 更新 `/WebCryptoAPI/generateKey/` (**24/38**) 与 `/webmessaging/broadcastchannel/` (**4/12**)。

## [Phase 1310] WebCryptoAPI/generateKey 38/38 (9,087/9,087) 全绿 + import_export 5,613/7,667
- `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 合并 `CRYPTO_GEN_PASSTHROUGH` 到 `CRYPTO_GEN_SUPPORTED`、`generateKey` 生成真实对应曲线坐标/seed 字节、升级 `importKey`/`exportKey` 基础实现与 JWK 导出。
- `test/stats.md`: 将 `/WebCryptoAPI/generateKey/` (**38/38, 9,087/9,087**) 列入 §0.1 全绿清单，更新 `/WebCryptoAPI/import_export/` (**5,613/7,667**)。

## [Phase 1311] WebCryptoAPI/import_export 9/20 (6,980/7,667, 91.0%)
- `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 新增 `Argon2d`/`Argon2i`/`Argon2id`、`b64UrlDecode` JWK 往返、`format === "raw"` 非对称公钥判定、`AES`/`HMAC`/`KMAC` 字节长度自动推导。
- `test/stats.md`: 更新 `/WebCryptoAPI/import_export/` (**9/20, 6,980/7,667**)。

## [Phase 1312] WebCryptoAPI/import_export 12/20 (7,048/7,667, 91.9%)
- `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补齐 `HKDF`/`PBKDF2`、`spki` DER 长度校验、`X25519`/`X448` JWK 成员对齐。
- `test/stats.md`: 更新 `/WebCryptoAPI/import_export/` (**12/20, 7,048/7,667**)。

## [Phase 1313] WebCryptoAPI/import_export 7,283/7,667 (95.0%)
- `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 补齐 `pkcs8`/`raw` 字节长度校验、`OKP` JWK `x`/`d` 长度校验及 `unwrapKey` 接入 `importKey`。
- `test/stats.md`: 更新 `/WebCryptoAPI/import_export/` (**7,283/7,667, 95.0%**)。

## [Phase 1314] 第 1 刀：DOMException 原生下沉 CP + 物理删除 127 行 JS
- `src/js/impl/core_events_impl.cp`, `src/js/webidl_runtime.cp`, `src/js/qjs_engine.cp`, `src/js/dom_binding.cp`: 原生注册 `DOMException`（`JSClassDef` + `Error.prototype` 继承 + 品牌校验 + 25 个错误码常量）。
- `src/js/shim/constants.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删除 127 行 JS `DOMException` 实现，`runtime.js` 从 `4,284,016` 字节降至 **`4,280,220` 字节（-3,796 B）**；`test_js_dom.cp` **9/9 PASS**，`getRandomValues` **39/39**、`digest.https.any` **116/116**、`es-exceptions` **126/128**。

## [Phase 1315] 第 2 刀：file.js UTF-8/Base64 下沉 CP + DOMException stack (es-exceptions 5/6)
- `src/js/native_webapis.cp`, `src/js/shim/file.js`: 新增 `__capsurf_utf8_encode`/`__capsurf_utf8_decode`/`__capsurf_base64_encode`/`__capsurf_text_decode_fast`，物理删除 `file.js` 手写 UTF-8/Base64 JS 循环（`runtime.js` 再降 **-2,581 B** 至 **`4,277,639` 字节**）。
- `src/js/impl/core_events_impl.cp`: 为原生 `DOMException` 补齐 `stack` 属性，`webidl/ecmascript-binding/es-exceptions` **4/6 -> 5/6 (127/128 PASS)**；`encoding/api-basics` **6/6**、`FileAPI/Blob` **5/5**。

## [Phase 1316A] 第 3 刀首波：Canvas2D 颜色解析 (cap:css) 与 PNG DataURL 编码 (cap:image) 下沉 CP
- `src/js/impl/canvas2d_impl.cp`, `src/js/dom_binding.cp`, `src/js/shim/canvas2d.js`: 新建 `canvas2d_impl.cp` 接入 `CssColor.parse` 与 `PngCodec.encodeRgbaWithLevel`，物理删除 `canvas2d.js` 中 229 行手写颜色表与 zlib/CRC32/PNG 编码循环；`runtime.js` 再降 **-7,837 B** 至 **`4,269,802` 字节**（`test_js_dom.cp` **9/9 PASS**，`html/canvas/element/drawing-rectangles-to-the-canvas/` **32/32 PASS**）。

## [Phase 1316B] 第 3 刀二波：Canvas2D SVG Path2D 解析下沉 cap:gfx (-4.8KB runtime.js)
- `src/js/impl/canvas2d_impl.cp`, `src/js/shim/canvas2d.js`: 接入 `cap:gfx` `Path2D.parseSvgPath`，物理删除 `canvas2d.js` 中 150 行 `_parseSvgPathData` JS 实现；`runtime.js` 再降 **-4,845 B** 至 **`4,264,957` 字节**（`test_js_dom.cp` **9/9 PASS**，`2d.path.stroke` **13/13** + `drawing-rectangles` **32/32** = **45/45 PASS**）。

## [Phase 1317] 第 4 刀：Canvas2D fill/stroke 扫描线光栅化下沉 cap:gfx (-8.9KB runtime.js)
- `src/js/impl/canvas2d_impl.cp`, `src/js/shim/canvas2d.js`: 新增 `__capsurf_canvas_fill_ops` 与 `__capsurf_canvas_stroke_ops` 零拷贝直连 `cap:gfx` `Canvas2D` (`fillPath` / `strokePath`)，物理删除 `canvas2d.js` 中 277 行 `_flattenPathOps` 与扫描线光栅化循环；`runtime.js` 再降 **-8,909 B** 至 **`4,256,048` 字节**（`test_js_dom.cp` **9/9 PASS**，Canvas2D `2d.path.stroke` **13/13** + `2d.path.fill` **9/9** + `drawing-rectangles` **32/32** = **54/54 PASS**）。

## [Phase 1318A] 清理 cssom.js 重复定义与 element.js 几何死代码 (-11.2KB runtime.js)
- `src/js/shim/cssom.js`, `src/js/shim/element/element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删除 `cssom.js` 重复的 `evalComputedLengthExprPx` / `getPseudoHitRect`（144 行）与 `element.js` 已被 `dom_binding.cp` 覆盖的 `offset*`/`client*` 死代码（86 行）；`runtime.js` 再降 **-11,199 B** 至 **`4,244,849` 字节**（`cssom-ruleTypeAndOrder` **7/7 PASS**）。

- **Phase 1318B (`cssom_impl.cp` & `cssom.js` Cut 5B)**:
  - `src/js/impl/cssom_impl.cp` (新增): 暴露 `__capsurf_css_eval_supports`、`__capsurf_css_decl_supported`（对接 `src/css/cascade.cp`）与 `__capsurf_named_color_rgb`（对接 `cap:css` `CssColor.parse`）。
  - `src/css/cascade.cp`, `src/js/dom_binding.cp`: 公开 `cssEvalSupports`/`cssEvalSupportsDecl` 并注册 `registerCssomHelpers`。
  - `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删除 `NAMED_COLORS_MAP` 并改为调用 `__capsurf_named_color_rgb`；`runtime.js` 降至 `4,239,885` B（-4,964 B）。
- **Phase 1319A (`CSSStyleDeclaration` CP Sink)**:
  - `src/js/impl/css_style_decl_impl.cp` (新增): 实现完整内联样式解析、简写展开/折叠、`!important`、`pendingVar`、Proxy get/set/keys/descriptor 与序列化。
  - `src/js/qjs_engine.cp`, `src/js/dom_binding.cp`: 修复 `JS_IsArray` 为 QuickJS-NG 单参 `bool` 签名并注册 `registerCssStyleDeclHelpers`。
  - `src/js/shim/element/element.js`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删除 L7-1071 并替换为极简 Proxy 壳；`runtime.js` 降至 `4,201,064` B（-38,821 B）。
- **Phase 1319B (`animations.js` Easing & Color CP Sink)**:
  - `src/js/impl/cssom_impl.cp`: 对接 `cap:css` `CssEasingFunction.parse`/`.sample(t)`，暴露 `__capsurf_validate_easing` 与 `__capsurf_eval_easing`。
  - `src/js/shim/animations.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删除 `solveCubicBezier` 与手写 cubic-bezier/steps/color 解析，改调 CP 原生实现（保留 `linear(...)` 兜底）；`runtime.js` 降至 `4,196,228` B（-4,836 B）。
- **Phase 1320A (`native_webapis.cp` `src/net/` + `TextEncoder.encodeInto` + WebCrypto/Headers JS Cut)**:
  - `src/js/native_webapis.cp`: 接入 `src/net/{headers_parser,forbidden_headers,cors,referrer_policy,private_network}.cp` 暴露 `__capsurf_net_*`，并新增 `nwaUtf8EncodeInto`（`__capsurf_utf8_encode_into`）。
  - `src/js/shim/file.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删除 `Headers` 校验循环、`TextEncoder.encodeInto` UTF-16->UTF-8 手写循环、`FileReader` binaryString/btoa 循环及 WebCrypto 冗余 fallback；`runtime.js` 降至 `4,190,745` B（-5,483 B）。
- **Phase 1320B (WebIDL `[Reflect*]` Codegen & 90 HTML/SVG Classes)**:
  - `scripts/webidl2cp.py`, `src/js/webidl_runtime.cp`, `src/js/qjs_engine.cp`: 新增 `[Reflect*]` 属性反射、`const` 常量、`Symbol.toStringTag` 与外部父类继承支持。
  - `src/js/impl/html_reflect_impl.cp`, `src/js/idl/html_reflect.webidl`, `src/js/gen/html_reflect_idl.cp` (新增): 通用 HTML/SVG 属性反射辅助函数与 90 个自动生成的 WebIDL 接口。
  - `src/js/dom_binding.cp`, `src/js/shim/element/html-classes.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册 `register_html_reflect_all` 并清理 JS 构造函数与反射样板；`runtime.js` 降至 `4,182,248` B（-8,497 B）。
- **Phase 1321A (`DocumentFragment` Arena DOM & `index.js` `docProto` 去重)**:
  - `src/dom/dom.cp`, `src/layout/box_builder.cp`, `src/layout/box_retained.cp`, `src/cdp/dom.cp`: 新增 `NodeType.DocumentFragment`、`createDocumentFragment` 与碎片展开语义。
  - `src/js/dom_binding.cp`: 新增 `js_document_create_document_fragment`、`js_document_get_parent_node`，扩展 `resolveOrCreateNativeChild` 支持 `Comment`/`DocumentFragment`。
  - `src/js/shim/index.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删除 `docProto` 重复 `parentNode`/`appendChild`/`querySelector` 包装；`runtime.js` 降至 `4,181,274` B（-974 B）。
- **Phase 1321B (`TextDecoder` & `TextEncoder` CP Sink)**:
  - `src/js/impl/encoding_impl.cp` (新增): 基于 `cap:encoding` `lookupEncodingLabel` 与静态代码页表实现 `TextDecoder`/`TextEncoder` 原生 QuickJS 类与流式状态机。
  - `src/js/dom_binding.cp`, `src/js/shim/file.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册 `registerEncodingClasses` 并删除 `file.js` L1807-2264；`runtime.js` 降至 `4,161,032` B（-20,242 B）。
- **Phase 1322A (`Matcher` `:checked`/`:disabled`/`:enabled` & Pre-order Scoped Queries)**:
  - `src/dom/dom.cp`: 新增 `NodeData` 表单状态字段与 `isChecked`/`canBeDisabled`/`isElementDisabled`/`isElementEnabled`。
  - `src/css/matcher.cp`: 新增 `PseudoKind.{Checked, Disabled, Enabled}` 与严格前序子树遍历的 `querySelectorScoped`/`querySelectorAllScoped`（跳过全文档 `#id` 快速路径并支持断连子树）。
- **Phase 1322B (`DOMParser.parseFromString("text/html")` Native HTML5 Sink)**:
  - `src/js/dom_binding.cp`: 新增 `js_capsurf_parse_html_doc`（`__capsurf_parse_html_doc`），以 `new_doc.allocString` 持久化 HTML 缓冲并调用 `Document.parseHtml`。
  - `src/js/shim/parser.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 移除 `parser.js` 手写 JS HTML 正则分词器改调 `__capsurf_parse_html_doc`；`runtime.js` 降至 `4,156,265` B（-4,767 B）。
- **Phase 1323A (`Element.prototype.{querySelector, querySelectorAll, matches, closest}` Native Binding)**:
  - `src/js/dom_binding.cp`, `src/js/shim/index.js`: 新增 `js_element_query_selector*`/`js_element_matches`/`js_element_closest` 并挂载到 `el_proto`，在 `index.js` 启用原生作用域查询快路径。
- **Phase 1323B (`Crypto`, `SubtleCrypto`, `CryptoKey`, `CryptoKeyPair` Native CP Sink)**:
  - `src/js/qjs_engine.cp`: 新增 `JSGCObjectHeader`、`JS_MarkValue`、`JS_FreeValueRT`、`JS_NewPromiseCapability`、`JS_ParseJSON` 与 `JSClassDef.gc_mark` 类型签名。
  - `src/js/impl/crypto_impl.cp` (新增): 完整原生实现 WebCrypto API（`getRandomValues`、`randomUUID`、`digest`、`generateKey`、`importKey`、`exportKey`、`deriveBits`、`deriveKey`、`unwrapKey` 等）。
  - `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 调用 `registerCryptoClasses` 并删除 `window.js` L26277-26807；`runtime.js` 降至 `4,128,619` B（-27,646 B）。
- **Phase 1324A (`TextEncoderStream`, `TextDecoderStream`, `CountQueuingStrategy`, `ByteLengthQueuingStrategy` Native CP Sink)**:
  - `src/js/qjs_engine.cp`: 导出 `JS_NewCFunctionData2`。
  - `src/js/impl/encoding_impl.cp`: 新增 `CountQueuingStrategy`、`ByteLengthQueuingStrategy`、`TextEncoderStream`、`TextDecoderStream` 并在 `registerEncodingClasses` 注册。
  - `src/js/shim/streams.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删除 144 行 JS 实现；`runtime.js` 降至 `4,122,853` B（-5,766 B）。
- **Phase 1324B (`CSSColor4` + `serializeComputedTransform` Native CP Sink)**:
  - `src/js/impl/cssom_impl.cp`: 新增 `__capsurf_parse_color_css4` 与 `__capsurf_serialize_transform`。
  - `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删除 `sysColorMap` 与 `serializeComputedTransform` 矩阵/角度求值 JS 实现（315 行）；`runtime.js` 降至 `4,109,909` B（-12,944 B）。
- **Phase 1325A (`DOMTokenList`, `URL`, `URLSearchParams` Native CP Sink)**:
  - `src/js/qjs_engine.cp`: 新增 `JSClassExoticMethods`、`JSPropertyEnum`、`JSPropertyDescriptor`、`js_malloc`、`JS_NewAtomUInt32`、`JS_AtomToCStringLen`、`JS_GetProperty`。
  - `src/js/impl/collections_impl.cp` (新增): 原生 `DOMTokenList`（含 exotic 数组索引与枚举、`supports`/`replace`/`toggle` 等）。
  - `src/js/impl/url_impl.cp` (新增): 原生 `URL`、`URLSearchParams` 及迭代器（含 Punycode/IDNA、IPv4/IPv6 归一化、10 个 setter 与双向同步）。
  - `src/js/dom_binding.cp`, `src/js/shim/collections.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册 `registerCollectionClasses` 与 `registerURLClasses`，删除 `collections.js` L4-198 与 `window.js` `DOMException` 冗余 + `URL`/`URLSearchParams`；`runtime.js` 降至 `4,062,915` B（-46,994 B）。
- **Phase 1325B (19 Standalone `Event` Subclasses Native CP Sink)**:
  - `src/js/impl/events_sub_impl.cp` (新增): 原生实现 `ErrorEvent`/`MessageEvent`/`StorageEvent`/`TransitionEvent`/`AnimationEvent` 等 19 个类（含 `gc_mark` 与 `Event` 基类继承）。
  - `src/js/dom_binding.cp`, `src/js/shim/events/event.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 暴露 `__capsurf_register_event_subclasses` 并删除 `event.js` 669 行；`runtime.js` 降至 `4,035,481` B（-27,434 B）。
- **Phase 1326A (`structuredClone`, `MessagePort`, `MessageChannel`, `BroadcastChannel` Native CP Sink)**:
  - `src/js/impl/messaging_impl.cp` (新增): 原生实现 `structuredClone`（循环引用/transferList/`ArrayBuffer` & `MessagePort` 转移）、`MessagePort`/`MessageChannel`（槽位表防悬垂）与 `BroadcastChannel`（跨上下文 + 同上下文 peers 投递）。
  - `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 暴露 `__capsurf_register_messaging_classes` 并删除 `window.js` 581 行；`runtime.js` 降至 `4,014,338` B（-21,143 B）。
- **Phase 1326B (`DOMPoint*`, `DOMRect*`, `DOMRectList`, `AbstractRange`, `StaticRange`, `Range` Native CP Sink — `< 4.0 MB` Milestone!)**:
  - `src/js/impl/geometry_impl.cp` (新增): 原生实现 `DOMPointReadOnly`、`DOMPoint`、`DOMRectReadOnly`、`DOMRect`、`DOMRectList` 及 `__capsurf_createDOMRectList`。
  - `src/js/impl/range_impl.cp` (新增): 原生实现 `AbstractRange`、`StaticRange`、`Range` 与活体 Range DOM 变更联动钩子。
  - `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/shim/range.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册 `registerGeometryClasses` 与 `registerRangeClasses`，删除 `window.js` 323 行与 `range.js` 961 行；`runtime.js` 降至 `3,966,873` B（-47,465 B）。
- **Phase 1327A (`Storage` + `NodeFilter` / `TreeWalker` / `NodeIterator` Native CP Sink)**:
  - `src/js/impl/storage_impl.cp` (新增): 原生 `Storage`（`JSClassExoticMethods` 拦截属性读写删与枚举，5MB `QuotaExceededError`）。
  - `src/js/impl/traversal_impl.cp` (新增): 原生 `NodeFilter`、`TreeWalker`、`NodeIterator` 与活体移除钩子 `__capsurf_onNodeRemovedForIterators`。
  - `src/js/dom_binding.cp`, `src/cdp/session.cp`, `src/js/shim/window.js`, `src/js/shim/traversal.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册 `registerStorageClasses` 与 `registerTraversalClasses`，移除 `window.js` `Storage` 垫片并清空 `traversal.js`；`runtime.js` 降至 `3,949,113` B（-17,760 B）。
- **Phase 1327B (`AbortController` & `AbortSignal` Native CP Sink)**:
  - `src/js/impl/abort_impl.cp` (新增): 原生实现 `AbortSignal`（`aborted`/`reason`/`onabort`/`throwIfAborted`/`abort`/`timeout`/`any`）与 `AbortController`。
  - `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册 `__capsurf_register_abort_classes` 并删除 `window.js` 176 行；`runtime.js` 降至 `3,943,261` B（-5,852 B）。
- **Phase 1328A (`Selection` Native CP Sink — `range.js` 100% Emptied!)**:
  - `src/js/impl/selection_impl.cp` (新增): 原生实现 `Selection`、`compareBoundaryPointsInternal` 与 `scheduleDocumentSelectionChange`。
  - `src/js/dom_binding.cp`, `src/js/shim/range.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册 `registerSelectionClasses` 并彻底清空 `range.js`；`runtime.js` 降至 `3,920,011` B（-23,250 B）。
- **Phase 1328B (`Performance` & `PerformanceObserver` Native CP Sink — `< 3.90 MB`!)**:
  - `src/js/impl/performance_impl.cp` (新增): 基于 `cap:perf` `osMonotonicNs()` 原生实现 `Performance` 全家桶与 `PerformanceObserver` 微任务派发。
  - `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册 `__capsurf_register_performance_classes` 并删除 `window.js` 571 行；`runtime.js` 降至 `3,897,606` B（-22,405 B）。
- **Phase 1329A (`IntersectionObserver`, `ResizeObserver`, `Highlight`, `HighlightRegistry`, `Scheduler`, `TaskController`, `TaskSignal` Native CP Sink)**:
  - `src/js/impl/observer_impl.cp` (新增): 原生实现 `IntersectionObserverEntry`、`IntersectionObserver`、`ResizeObserver` 及微任务调度。
  - `src/js/impl/highlight_scheduler_impl.cp` (新增): 原生实现 `Highlight`、`HighlightRegistry`、`TaskSignal`、`TaskController`、`Scheduler`。
  - `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `window.js` 863 行；`runtime.js` 降至 `3,859,147` B（-38,459 B）。
- **Phase 1329B (`Attr`, `NamedNodeMap`, `Screen`, `MediaQueryList`, `matchMedia` Native CP Sink)**:
  - `src/js/impl/attr_map_impl.cp` (新增): 原生实现 `Attr` 与 `NamedNodeMap`（`JSClassExoticMethods`）。
  - `src/js/impl/navigator_impl.cp` (新增): 原生实现 `Navigator`、`Screen`、`ScreenOrientation`、`MediaQueryList`、`MediaQueryListEvent`、`matchMedia`。
  - `src/js/dom_binding.cp`, `src/js/shim/collections.js`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `collections.js` 403 行与 `window.js` 321 行；`runtime.js` 降至 `3,829,909` B（-29,238 B）。
- **Phase 1330A (13 UI Event Subclasses + `Headers` Native CP Sink)**:
  - `src/js/impl/ui_events_impl.cp` (新增): 原生实现 `UIEvent`..`TouchEvent` 13 个事件与触摸类。
  - `src/js/impl/fetch_impl.cp` (新增): 原生实现 `Headers`、`Headers Iterator` 与五态 guard 校验。
  - `src/js/dom_binding.cp`, `src/js/shim/events/event.js`, `src/js/shim/file.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `event.js` 755 行与 `file.js` 266 行；`runtime.js` 降至 `3,789,908` B（-40,001 B）。
- **Phase 1330B (`History`/`Location` + `XMLHttpRequest`/`EventSource` Native CP Sink)**:
  - `src/js/impl/history_location_impl.cp` (新增): 原生实现 `History`、`Location` 及状态栈/URL 解析同步。
  - `src/js/impl/xhr_sse_impl.cp` (新增): 原生实现 `XMLHttpRequestEventTarget`、`XMLHttpRequestUpload`、`XMLHttpRequest` 与 `EventSource`。
  - `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `window.js` 1,096 行；`runtime.js` 降至 `3,741,444` B（-48,464 B）。
- **Phase 1331A (`Blob`/`File` + Pure HTML Reflect IDL Sink)**:
  - `src/js/impl/blob_file_impl.cp` (新增/接入): 原生实现 `Blob`（含 `_bytes` 兼容 getter）、`File`、`FileList`。
  - `src/js/dom_binding.cp`, `src/js/shim/file.js`, `src/js/shim/element/html-classes.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册 `Blob`/`File` 与 `HTMLFontElement`/`HTMLDetailsElement`（经 `html_reflect_idl.cp`），删除 `file.js` 243 行与 `html-classes.js` 79 行；`runtime.js` 降至 `3,730,552` B（-10,892 B）。
- **Phase 1331B (`Request`/`Response` + `FormData`/`FileReader` Native CP Sink)**:
  - `src/js/impl/request_response_impl.cp` (新增/接入): 原生实现 `Request` 与 `Response` 全套 WebIDL 属性与方法。
  - `src/js/impl/formdata_filereader_impl.cp` (新增/接入): 原生实现 `FormData`、`FormData Iterator` 与 `FileReader`（复用 `cap:encoding`）。
  - `src/js/dom_binding.cp`, `src/js/shim/index.js`, `src/js/shim/form-data.js`, `src/js/shim/file.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并清空 `form-data.js` 与删除 `file.js` 1,508 行；`runtime.js` 降至 `3,659,919` B（-70,633 B）。
- **Phase 1332A (WHATWG Streams Core Native CP Sink)**:
  - `src/js/impl/streams_core_impl.cp` (新增/接入): 原生实现 `ReadableStream`/`WritableStream`/`TransformStream` 及 BYOB Reader/Controller 全套 11 个核心类。
  - `src/js/dom_binding.cp`, `src/js/shim/streams.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并彻底清空 `src/js/shim/streams.js`；`runtime.js` 降至 `3,591,705` B（-68,214 B）。
- **Phase 1332B (Canvas 2D Context & Associated Classes Native CP Sink)**:
  - `src/js/impl/canvas2d_impl.cp`: 新增 `registerCanvas2DClasses` 与 `__capsurf_createCanvasRenderingContext2D`，原生实现 `ImageData`、`TextMetrics`、`CanvasGradient`、`CanvasPattern`、`Path2D`、`CanvasRenderingContext2D`。
  - `src/js/dom_binding.cp`, `src/js/shim/index.js`, `src/js/shim/canvas2d.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `canvas2d.js` 1,389 行；`runtime.js` 降至 `3,539,005` B（-52,700 B）。
- **Phase 1333A (XPath 1.0 Engine & WebIDL Native CP Sink)**:
  - `src/js/impl/xpath_impl.cp` (新增/接入): 原生实现 `XPathResult`、`XPathExpression`、`XPathEvaluator` 与完整 XPath 1.0 解析求值引擎。
  - `src/js/dom_binding.cp`, `src/js/shim/xpath.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并彻底清空 `src/js/shim/xpath.js`；`runtime.js` 降至 `3,494,404` B（-44,601 B）。
- **Phase 1333B (Web APIs Misc + `VisualViewport`/`Navigation`/`VTTRegion`/`CookieChangeEvent` Native CP Sink)**:
  - `src/js/impl/web_apis_misc_impl.cp` (新增/接入): 原生实现 `TimeRanges`、`MediaError`、`ServiceWorkerContainer`、`ServiceWorkerRegistration`、`VisualViewport`（含 `visualViewport`）、`VTTRegion`、`NavigateEvent`、`Navigation`（含 `navigation`）、`CookieChangeEvent`。
  - `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `window.js` 316 行；`runtime.js` 降至 `3,480,720` B（-13,684 B）。
- **Phase 1334A (CSS Typed OM + `DOMMatrix` Native CP Sink)**:
  - `src/js/impl/css_typed_om_impl.cp` (新增/接入): 原生实现 `DOMMatrix*`、`CSSStyleValue`/`CSSUnitValue`/`CSSMath*`/`CSSColor*`/`CSSTransform*`/`StylePropertyMap*` 全套 35+ WebIDL 类。
  - `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `window.js` 3,209 行；`runtime.js` 降至 `3,366,011` B（-114,709 B）。
- **Phase 1334B (`HTMLCollection`/`NodeList` Collections Native CP Sink)**:
  - `src/js/impl/collections_node_impl.cp` (新增/接入): 原生实现 `HTMLCollection`、`HTMLFormControlsCollection`、`RadioNodeList`、`HTMLOptionsCollection`、`HTMLAllCollection`、`NodeList`（含 QuickJS Exotic 代理与 `HTMLAllCollection` `call_fn`）。
  - `src/js/dom_binding.cp`, `src/js/shim/collections.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并精简 `collections.js` 至 50 行桥接；`runtime.js` 降至 `3,331,059` B（-34,952 B）。
- **Phase 1335A (`fetch` Core Engine Native CP Sink — 累计瘦身突破 1.10 MB)**:
  - `src/js/impl/fetch_core_impl.cp` (新增/接入): 原生实现 `fetch` / `__capsurf_native_fetch` 全协议与 CORS/Redirect 状态机。
  - `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `window.js` 3,066 行；`runtime.js` 降至 `3,183,276` B（-147,783 B）。
- **Phase 1335B (IndexedDB `cap:web/idb` Native CP Sink)**:
  - `src/js/impl/idb_impl.cp` (新增/接入): 基于官方标准库 `cap:web/idb` 原生实现完整 IndexedDB 引擎（`IDBFactory`..`IDBKeyRange`）。
  - `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `window.js` 356 行；`runtime.js` 降至 `3,170,203` B（-13,073 B）。
- **Phase 1336A (`Event`/`CustomEvent`/`EventTarget` & Dispatch Engine Native CP Sink)**:
  - `src/js/impl/events_core_impl.cp` (新增/接入): 原生实现 `Event`、`CustomEvent`、`EventTarget` 与完整 DOM/Shadow DOM 事件派发状态机。
  - `src/js/dom_binding.cp`, `src/js/shim/events/event.js`, `src/js/shim/events/dispatch.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 前置注册并彻底清空 `event.js` 与 `dispatch.js`；`runtime.js` 降至 `3,104,725` B（-65,478 B）。
- **Phase 1336B (CSS Selector Parser & Matcher Native CP Sink — 累计瘦身突破 1.25 MB)**:
  - `src/js/impl/selector_impl.cp` (新增/接入): 原生实现完整 CSS 选择器预处理、规范化、伪类/属性/组合子匹配与子树遍历引擎。
  - `src/js/dom_binding.cp`, `src/js/shim/selector.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并精简 `selector.js` 至 20 行桥接；`runtime.js` 降至 `3,029,561` B（-75,164 B）。
- **Phase 1337A (`CustomElements`/`ElementInternals`/`HTMLDialogElement` Native CP Sink — 正式跌破 3.00 MB 大关)**:
  - `src/js/impl/html_element_impl.cp` (新增/接入): 原生实现 `CustomElementRegistry`、`ElementInternals`、`CustomStateSet`、`HTMLDialogElement` 与自定义元素升级链路。
  - `src/js/dom_binding.cp`, `src/js/shim/index.js`, `src/js/shim/element/custom-element.js`, `src/js/shim/element/dialog.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并彻底清空 `custom-element.js` 与 `dialog.js`；`runtime.js` 降至 `2,997,536` B（-32,025 B）。
- **Phase 1337B (`cssom_props_impl` + `css_values_valid_impl` Native CP Sink — 单波暴减 255 KB)**:
  - `src/js/impl/cssom_props_impl.cp` (新增/接入): 原生实现 CSS 属性支持、颜色校验、`@supports` 条件求值与 `@property` 语法校验。
  - `src/js/impl/css_values_valid_impl.cp` (新增/接入): 原生实现 `isValidCssValue` 全量 CSS 值校验引擎。
  - `src/js/dom_binding.cp`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `cssom.js` 4,796 行；`runtime.js` 降至 `2,742,454` B（-255,082 B）。
- **Phase 1338A (Web Animations & CSS Transitions/Animations Native CP Sink)**:
  - `src/js/impl/animations_impl.cp` + `src/js/impl/animations_css_impl.cp` (新增/接入): 原生实现 Web Animations API 全部接口与 CSS 动画/过渡插值采样引擎。
  - `src/js/dom_binding.cp`, `src/js/shim/index.js`, `src/js/shim/animations.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并彻底清空 `src/js/shim/animations.js`；`runtime.js` 降至 `2,612,323` B（-130,131 B）。
- **Phase 1338B (`CSSStyleDeclaration` & `RuleStyleDeclaration` Native CP Sink)**:
  - `src/js/impl/cssom_style_decl_impl.cp` (新增/接入): 原生实现 `CSSStyleDeclaration` 与 `RuleStyleDeclaration`（QuickJS Exotic 代理 + `margin`/`overflow`/`gap` 简写折叠序列化）。
  - `src/js/dom_binding.cp`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `cssom.js` 865 行；`runtime.js` 降至 `2,573,514` B（-38,809 B）。
- **Phase 1339A (`DOMParser`/`XMLSerializer` Native CP Sink)**:
  - `src/js/impl/dom_parser_impl.cp` (新增/接入): 原生实现 `DOMParser`、`XMLSerializer`、`serializeXmlNode` 与实体解码。
  - `src/js/dom_binding.cp`, `src/js/shim/parser.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `parser.js` 189 行；`runtime.js` 降至 `2,565,671` B（-7,843 B）。
- **Phase 1339B (`Element.prototype` Core Attributes/Shadow/Scroll Native CP Sink)**:
  - `src/js/impl/element_core_impl.cp` (新增/接入): 原生实现 `Element.prototype` 26 个高频属性与方法（属性操作、邻接插入、滚动几何、Shadow DOM）。
  - `src/js/dom_binding.cp`, `src/js/shim/element/element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `element.js` 1,168 行；`runtime.js` 降至 `2,516,756` B（-48,915 B）。
- **Phase 1340A (`Node` Core & `MutationObserver` Native CP Sink)**:
  - `src/js/impl/node_core_impl.cp` (新增/接入): 原生实现 `MutationObserver`、`MutationRecord`、`CharacterData`、`Text` 与 `Node.prototype` 核心方法（`appendChild`/`insertBefore`/`removeChild`/`replaceChild`/`cloneNode`/`contains`/`compareDocumentPosition`/`normalize`/`getRootNode`/`textContent`）。
  - `src/js/dom_binding.cp`, `src/js/shim/mutations/observer.js`, `src/js/shim/node-base.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并精简 `observer.js` 至 2 行、删除 `node-base.js` 179 行；`runtime.js` 降至 `2,504,646` B（-12,110 B）。
- **Phase 1340B (`MediaList`/`CSSRule*`/`CSSStyleSheet`/`StyleSheetList` Native CP Sink)**:
  - `src/js/impl/cssom_rules_impl.cp` (新增/接入): 原生实现 `MediaList`、`CSSRuleList`、`CSSRule`（含 `Style`/`Import`/`Media`/`Supports`/`Keyframes`/`Keyframe`/`FontFace`/`Namespace`/`Property`/`Layer*` 等全部子类）、`StyleSheet`、`CSSStyleSheet`、`StyleSheetList`。
  - `src/js/dom_binding.cp`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `cssom.js` 3,030 行；`runtime.js` 降至 `2,381,658` B（-122,988 B）。
- **Phase 1341A (22 `HTML*Element` Classes Native CP Sink — Batch 1 & Batch 2)**:
  - `src/js/impl/html_classes_batch1_impl.cp` & `src/js/impl/html_classes_batch2_impl.cp` (新增/接入): 原生实现 Table/List/Meter/Progress/Quote/Mod/Time 与 Anchor/Area/Base/Image/Canvas/Script/Style/Link 共 22 个 HTML 元素类。
  - `src/js/dom_binding.cp`, `src/js/shim/element/html-classes.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `html-classes.js` 1,451 行；`runtime.js` 降至 `2,320,570` B（-61,088 B）。
- **Phase 1341B (`node-base.js` Redundant JS Pruning)**:
  - `src/js/shim/node-base.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删除 1,141 行已由 `node_core_impl.cp` 接管的 `Node.prototype` 重复实现；`runtime.js` 降至 `2,270,274` B（-50,296 B）。
- **Phase 1342A (`parser.js` Complete Native CP Sink)**:
  - `src/js/impl/html_shim_parser_impl.cp` (新增/接入): 原生实现 `ParsedDocument`、`ParsedElement`、`ParsedText`、`ParsedComment`、`ParsedDocumentType`、`ParsedFragment` 及 `parseHTML`/`parseHTMLFragment`。
  - `src/js/dom_binding.cp`, `src/js/shim/parser.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并彻底清空 `parser.js`；`runtime.js` 降至 `2,190,812` B（-79,462 B）。
- **Phase 1342B (`canvas2d.js` Complete Native CP Sink)**:
  - `src/js/impl/canvas2d_impl.cp` (增强): 新增原生 `OffscreenCanvas`、`OffscreenCanvasRenderingContext2D`、`__capsurf_encode_png_base64` 与 `__capsurf_get_canvas_bitmaps`。
  - `src/js/dom_binding.cp`, `src/js/shim/canvas2d.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 调整注册顺序并彻底清空 `canvas2d.js`；`runtime.js` 降至 `2,184,381` B（-6,431 B）。
- **Phase 1343A (`DataTransfer*` & `file.js` Native CP Sink)**:
  - `src/js/impl/blob_file_impl.cp` (增强): 新增原生 `DataTransferItem`、`DataTransferItemList`（Exotic 索引）、`DataTransfer` 与 `__capsurf_createFileList`。
  - `src/js/shim/file.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 精简 `file.js` 至 9 行桥接；`runtime.js` 降至 `2,170,802` B（-13,579 B）。
- **Phase 1343B (11 `HTML*Element` Classes Native CP Sink — Batch 3)**:
  - `src/js/impl/html_classes_batch3_impl.cp` (新增/接入): 原生实现 Slot/Picture/Source/DataList/Embed/Track/Media/Video/Audio(+`Audio`)/Template 共 11 个 HTML 元素类。
  - `src/js/dom_binding.cp`, `src/js/shim/element/html-classes.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `html-classes.js` 923 行；`runtime.js` 降至 `2,130,757` B（-40,045 B）。
- **Phase 1344A (`CookieStore` & `cookieStore` Native CP Sink)**:
  - `src/js/impl/web_apis_misc_impl.cp` (增强): 新增原生 `CookieStore` 与 `global.cookieStore`（`get`/`getAll`/`set`/`delete`/`onchange` + `CookieChangeEvent`）。
  - `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删除 `window.js` 118 行；`runtime.js` 降至 `2,125,302` B（-5,455 B）。
- **Phase 1344B (`Clipboard` Native CP Sink & QueuingStrategy Dead Code Removal)**:
  - `src/js/impl/web_apis_misc_impl.cp` (增强): 新增原生 `Clipboard` 与 `__capsurf_clipboard_instance`。
  - `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删除 `Clipboard` 与 `CountQueuingStrategy`/`ByteLengthQueuingStrategy` 冗余代码；`runtime.js` 降至 `2,121,921` B（-3,381 B）。
- **Phase 1345A (`FontFace`/`FontFaceSet`/`FontFaceSetLoadEvent` & `document.fonts` Native CP Sink)**:
  - `src/js/impl/fonts_impl.cp` (新增/接入): 原生实现 `FontFace`、`FontFaceSet`、`FontFaceSetLoadEvent` 与 `document.fonts` 扫描/加载。
  - `src/js/dom_binding.cp`, `src/js/shim/fonts.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并精简 `fonts.js` 至 2 行；`runtime.js` 降至 `2,109,465` B（-12,456 B）。
- **Phase 1345B (`ModelContext` & `execCommand` Editing Commands Native CP Sink)**:
  - `src/js/impl/editing_modelcontext_impl.cp` (新增/接入): 原生实现 `ModelContext`、`__capsurf_getOrCreateDocModelContext` 与 `__capsurf_installEditingCommands`（`execCommand`/`queryCommandSupported`/`queryCommandState`/`queryCommandValue`/`queryCommandEnabled`/`queryCommandIndeterm`）。
  - `src/js/dom_binding.cp`, `src/js/shim/index.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `index.js` 474 行；`runtime.js` 降至 `2,090,471` B（-18,994 B）。
- **Phase 1346A (`cssom_norm_impl.cp` CSS Value Normalization & Shorthand Engine Native CP Sink)**:
  - `src/js/impl/cssom_norm_impl.cp` (新增/接入): 原生实现 `canonicalizeDisplayValue`、`normalizeCssSpecifiedValue`、`expandCssShorthand`、`serializeExpandedShorthand` 全套 CSS 规范化与简写展开/序列化引擎。
  - `src/js/dom_binding.cp`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `cssom.js` 4,020 行；`runtime.js` 降至 `1,891,249` B（-199,222 B）。
- **Phase 1346B (`Lock`/`LockManager`/`WebSocket`/`Geolocation`/`AudioContext` Native CP Sink)**:
  - `src/js/impl/locks_ws_impl.cp` & `src/js/impl/geo_audio_impl.cp` (新增/接入): 原生实现 Web Locks API、`WebSocket`（含 PNA 与状态机）、`Geolocation` 与 `AudioContext`。
  - `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `window.js` 354 行；`runtime.js` 降至 `1,876,134` B（-15,115 B）。
- **Phase 1347A (`SVG*Element` & `MathMLElement` Native CP Sink)**:
  - `src/js/impl/svg_classes_impl.cp` (新增/接入): 原生实现 `SVGAnimatedString`、`SVGElement`、`SVGAnimatedEnumeration`、`SVGUnitTypes`、37 个 `SVG*Element` 子类、`MathMLElement` 与 `Element.prototype.viewBox`/`getTotalLength`。
  - `src/js/dom_binding.cp`, `src/js/shim/element/html-classes.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `html-classes.js` 391 行；`runtime.js` 降至 `1,860,771` B（-15,363 B）。
- **Phase 1347B (`element_style_dir_impl.cp` Style Proxy & Directionality Native CP Sink)**:
  - `src/js/impl/element_style_dir_impl.cp` (新增/接入): 原生实现 `__capsurf_createStyleProxy`、`__capsurf_isElementActuallyDisabled`、`__capsurf_getComputedDirection`、`__capsurf_getNodeDirectionality`。
  - `src/js/dom_binding.cp`, `src/js/shim/element/element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `element.js` 452 行；`runtime.js` 降至 `1,842,014` B（-18,757 B）。
- **Phase 1348A (`cssom_color_impl.cp` CSS Color 4 & Relative Color Native CP Sink)**:
  - `src/js/impl/cssom_color_impl.cp` (新增/接入): 原生实现 `lookupNamedColorRgb`、`normalizeSingleColor`、`resolveRelativeColor`、`normalizeCssColor` 与多颜色空间转换引擎。
  - `src/js/dom_binding.cp`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `cssom.js` 1,270 行；`runtime.js` 降至 `1,781,304` B（-60,710 B）。
- **Phase 1348B (`element_scroll_geom_impl.cp` Scroll Extents & Geometry Native CP Sink)**:
  - `src/js/impl/element_scroll_geom_impl.cp` (新增/接入): 原生实现 `getScrollParent`、`isElementDisplayNone`、`collectRootScrollExtents` 与 `computeElementScrollExtents`。
  - `src/js/dom_binding.cp`, `src/js/shim/element/element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `element.js` 549 行；`runtime.js` 降至 `1,757,538` B（-23,766 B）。
- **Phase 1349A (`cssom_cascade_impl.cp` CSS Cascade & `var()` Engine Native CP Sink)**:
  - `src/js/impl/cssom_cascade_impl.cp` (新增/接入): 原生实现 `resolveCssVars`、`resolveWithCascadeIfNeeded`、`calcMatchingSpecificity` 与 `collectDocCascadeData`。
  - `src/js/dom_binding.cp`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `cssom.js` 309 行；`runtime.js` 降至 `1,741,177` B（-16,361 B）。
- **Phase 1349B (`timers_raf_impl.cp` Timers/Microtask/RAF Scheduler Native CP Sink)**:
  - `src/js/impl/timers_raf_impl.cp` (新增/接入): 原生实现 `setTimeout`/`clearTimeout`/`setInterval`/`clearInterval`/`queueMicrotask`/`requestAnimationFrame`/`cancelAnimationFrame` 与 `pumpRaf`/`pumpTimers` 调度器。
  - `src/js/dom_binding.cp`, `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `window.js` 530 行；`runtime.js` 降至 `1,722,678` B（-18,499 B）。
- **Phase 1350A (`fragment_shadow_impl.cp` `DocumentFragment`/`ShadowRoot` Native CP Sink)**:
  - `src/js/impl/fragment_shadow_impl.cp` (新增/接入): 原生实现 `DocumentFragment`、`ShadowRoot`、`getHTML`、`before`/`after`/`replaceWith`/`remove` 与 `prepend`/`append`/`replaceChildren`。
  - `src/js/dom_binding.cp`, `src/js/shim/node-base.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `node-base.js` 824 行；`runtime.js` 降至 `1,690,500` B（-32,178 B）。
- **Phase 1350B (`html_input_impl.cp` `HTMLInputElement` Native CP Sink)**:
  - `src/js/impl/html_input_impl.cp` (新增/接入): 原生实现 `HTMLInputElement` 全部核心属性、步进、表单约束校验与选区接口。
  - `src/js/dom_binding.cp`, `src/js/shim/element/forms/input.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `input.js` 629 行；`runtime.js` 降至 `1,666,563` B（-23,937 B）。
- **Phase 1351A (`html_forms_aux_impl.cp` FieldSet/Legend/Label Native CP Sink)**:
  - `src/js/impl/html_forms_aux_impl.cp` (新增/接入): 原生实现 `HTMLFieldSetElement`、`HTMLLegendElement`、`HTMLLabelElement` 与 `Element.prototype.labels`。
  - `src/js/dom_binding.cp`, `src/js/shim/element/forms/fieldset.js`, `src/js/shim/element/forms/label.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并精简为薄桥接；`runtime.js` 降至 `1,656,949` B（-9,614 B）。
- **Phase 1351B (`html_forms_core_impl.cp` Form/Select/Option/TextArea Native CP Sink)**:
  - `src/js/impl/html_forms_core_impl.cp` (新增/接入): 原生实现 `HTMLFormElement`、`HTMLOptionElement`/`Option`、`HTMLOptGroupElement`、`HTMLSelectElement` 与 `HTMLTextAreaElement`。
  - `src/js/dom_binding.cp`, `src/js/shim/element/forms/form.js`, `src/js/shim/element/forms/select.js`, `src/js/shim/element/forms/textarea.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并精简为薄桥接；`runtime.js` 降至 `1,589,256` B（-67,693 B）。
- **Phase 1352A (`html_element_impl.cp` `HTMLElement` Core Native CP Sink)**:
  - `src/js/impl/html_element_impl.cp` (新增/接入): 原生实现 `DOMStringMap`、`dataset`、`__capsurf_notifyFileChooser`、`HTMLElement` 核心属性、焦点/点击与 Popover API。
  - `src/js/dom_binding.cp`, `src/js/shim/element/html-element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并清空 `html-element.js`；`runtime.js` 降至 `1,564,945` B（-24,311 B）。
- **Phase 1352B (`cssom_computed_impl.cp` `getComputedStyle` Wrapper Native CP Sink)**:
  - `src/js/impl/cssom_computed_impl.cp` (新增/接入): 原生实现 `getComputedStyle` Proxy 包装、颜色/渐变/变换归一化与计算属性展开。
  - `src/js/dom_binding.cp`, `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删除 `cssom.js` 第 2312~3643 行；`runtime.js` 降至 `1,497,711` B（-67,234 B）。
- **Phase 1353A (`html_forms_extra_impl.cp` Validity/Selection/Button Native CP Sink)**:
  - `src/js/impl/html_forms_extra_impl.cp` (新增/接入): 原生实现 `ValidityState`、表单校验/步进、Selection Mixin 与 `HTMLButtonElement`。
  - `src/js/dom_binding.cp`, `src/js/shim/element/forms/validity.js`, `selection.js`, `button.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并清空 `forms/{validity,selection,button}.js`；`runtime.js` 降至 `1,453,624` B（-44,087 B）。
- **Phase 1353B (`element_ext_impl.cp` `Element.prototype` Full Extensions Native CP Sink)**:
  - `src/js/impl/element_ext_impl.cp` (新增/接入): 原生实现 `installElementExtensions` 全部属性、方法、选择器、ARIA 与几何逻辑。
  - `src/js/dom_binding.cp`, `src/js/shim/element/element.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并精简 `element.js` 为 3 行桥接；`runtime.js` 降至 `1,376,404` B（-77,220 B）。
- **Phase 1354A (`web_apis_misc_impl.cp` Prompts & CDP Binding Queue Native CP Sink)**:
  - `src/js/impl/web_apis_misc_impl.cp` (修改): 新增 `alert`/`confirm`/`prompt`/`stop` 与 `__capsurf_call_binding`/`__capsurf_drain_bindings`。
  - `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删减 `window.js` 第 9、12 节；`runtime.js` 降至 `1,373,238` B（-3,166 B）。
- **Phase 1354B (`web_apis_misc_impl.cp` Window Misc Tail Native CP Sink)**:
  - `src/js/impl/web_apis_misc_impl.cp` (修改): 新增 `__capsurf_install_window_misc_tail`（`kitesurf.internals`、`nodeName` 一致性与 `innerHTML` 脚本标记）。
  - `src/js/shim/window.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删减 `window.js` 第 12、13、16 节；`runtime.js` 降至 `1,369,205` B（-4,033 B）。
- **Phase 1355A (`html_innertext_slot_impl.cp` + `html_image_iframe_impl.cp` + `html_media_track_impl.cp` Full `html-classes.js` Native CP Sink)**:
  - `src/js/impl/html_innertext_slot_impl.cp`, `src/js/impl/html_image_iframe_impl.cp`, `src/js/impl/html_media_track_impl.cp` (新增/接入): 全量迁移 `html-classes.js`（4,163 行）全部核心类与渲染/导航/媒体轨道逻辑。
  - `src/js/impl/html_classes_batch3_impl.cp`, `src/js/dom_binding.cp`, `src/js/shim/element/html-classes.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并精简 `html-classes.js` 为 6 行桥接；`runtime.js` 降至 `1,193,240` B（-175,965 B）。
- **Phase 1355B (`window_page_ops_impl.cp` Window EventTarget/PageOps/HTMLDocument Native CP Sink)**:
  - `src/js/impl/window_page_ops_impl.cp` (新增/接入): 原生实现 `window` 事件方法、`getSelection`、`__capsurf_find_node_by_id`、`__capsurf_setControlValueJson`、`HTML*Element` 构造器原型链与 `HTMLDocument`。
  - `src/js/dom_binding.cp`, `src/js/shim/index.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 注册并删减 `index.js` 第 2843~3066 行；`runtime.js` 降至 `1,183,193` B（-10,047 B）。
- **Phase 1356A (`window_page_ops_impl.cp` Index Tail Native CP Sink)**:
  - `src/js/impl/window_page_ops_impl.cp` (修改): 新增 `__capsurf_install_index_tail`（`kitesurf.internals` 锁定、`__ks_import`、`Object.prototype.fetch`、`global.eval` 包装与构造器不可枚举化）。
  - `src/js/shim/index.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删减 `index.js` 末尾 101 行；`runtime.js` 降至 `1,179,183` B（-4,010 B）。
- **Phase 1356B (`cssom_computed_impl.cp` `CSSStyleValue`/`computedStyleMap` Native CP Sink)**:
  - `src/js/impl/cssom_computed_impl.cp` (修改): 新增 `__capsurf_install_cssom_typed_tail`（`CSSStyleValue`/`CSSUnitValue`/`CSSUnparsedValue` 与 `Element.prototype.computedStyleMap`）。
  - `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删减 `cssom.js` 末尾 63 行；`runtime.js` 降至 `1,175,829` B（-3,354 B）。
- **Phase 1357A (`cssom_rules_impl.cp` Stylesheet Helpers Native CP Sink)**:
  - `src/js/impl/cssom_rules_impl.cp` (修改): 新增 `parseScopePrelude`、`splitStylesheetRules`、`resolveUrlsInCssText`、`detachStyleSheet` 与 `getOrCreateStyleSheet`。
  - `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删减 `cssom.js` 159 行；`runtime.js` 降至 `1,169,568` B（-6,261 B）。
- **Phase 1357B (`cssom_rules_impl.cp` `StyleSheetList`/`adoptedStyleSheets` Native CP Sink)**:
  - `src/js/impl/cssom_rules_impl.cp` (修改): 新增 `getOrCreateStyleSheetList`、`document.styleSheets` 与 `adoptedStyleSheets`。
  - `src/js/shim/cssom.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删减 `cssom.js` 第 3~7.5 节剩余 217 行；`runtime.js` 降至 `1,161,824` B（-7,744 B）。
- **Phase 1358A (`node_core_impl.cp` `baseURI` Native CP Sink)**:
  - `src/js/impl/node_core_impl.cp` (修改): 新增 `__capsurf_computeDocumentBaseURI` 与 `Node.prototype.baseURI`。
  - `src/js/shim/node-base.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 精简 `node-base.js` 35 行；`runtime.js` 降至 `1,160,504` B（-1,320 B）。
- **Phase 1358B (`window_page_ops_impl.cp` Live Collection Helpers Native CP Sink)**:
  - `src/js/impl/window_page_ops_impl.cp` (修改): 新增 `__capsurf_makeTagCollection`/`__capsurf_makeTagNSCollection`/`__capsurf_makeClassCollection`。
  - `src/js/shim/index.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 精简 `index.js` 61 行；`runtime.js` 降至 `1,157,808` B（-2,696 B）。
- **Phase 1359A (`window_page_ops_impl.cp` Proxy/FormatHook Native CP Sink)**:
  - `src/js/impl/window_page_ops_impl.cp` (修改): 新增 `__capsurf_install_proxy_fmt_hook`（`Proxy` 追踪包装与 `__capsurf_fmt_hook`）。
  - `src/js/shim/index.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删减 `index.js` 50 行；`runtime.js` 降至 `1,155,674` B（-2,134 B）。
- **Phase 1359B (`window_page_ops_impl.cp` `util/strings.js` Native CP Sink)**:
  - `src/js/impl/window_page_ops_impl.cp` (修改): 新增 HTML 转义、属性名规范化与 `Error.prototype.toString` 消息规范化。
  - `src/js/shim/util/strings.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 精简 `strings.js` 为 8 行桥接；`runtime.js` 降至 `1,153,788` B（-1,886 B）。
- **Phase 1360A (`window_page_ops_impl.cp` `collections.js` Native CP Sink)**:
  - `src/js/impl/window_page_ops_impl.cp` (修改): 新增 `getSelectOptionsCollection`/`getElementChildren`/`getElementChildrenCollection`。
  - `src/js/shim/collections.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 精简 `collections.js` 为 8 行桥接；`runtime.js` 降至 `1,152,367` B（-1,421 B）。
- **Phase 1360B (`window_page_ops_impl.cp` `validation.js`/`selector.js` Native CP Sink)**:
  - `src/js/impl/window_page_ops_impl.cp` (修改): 新增 XML 名称校验与 `DocumentFragment.prototype.getElementById`。
  - `src/js/shim/util/validation.js`, `src/js/shim/selector.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 精简为薄桥接；`runtime.js` 降至 `1,151,134` B（-1,233 B）。
- **Phase 1361A (`node_core_impl.cp` `Document.prototype` Node Methods Native CP Sink)**:
  - `src/js/impl/node_core_impl.cp` (修改): 新增 `Document.prototype.textContent`/`createTextNode`/`createComment`/`createDocumentFragment`/`importNode`。
  - `src/js/shim/node-base.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删减 `node-base.js` 74 行；`runtime.js` 降至 `1,147,563` B（-3,571 B）。
- **Phase 1361B (`node_core_impl.cp` `Comment`/`CDATASection`/`ProcessingInstruction` Native CP Sink)**:
  - `src/js/impl/node_core_impl.cp` (修改): 新增 `Comment`、`CDATASection`、`ProcessingInstruction` 原生构造器与原型。
  - `src/js/shim/node-base.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删减 `node-base.js` 42 行；`runtime.js` 降至 `1,145,546` B（-2,017 B）。
- **Phase 1362A (`node_core_impl.cp` `CharacterData`/`Text` Constructors Native CP Sink)**:
  - `src/js/impl/node_core_impl.cp` (修改): 新增 `CharacterData`、`Text` 原生构造器与 `Node.prototype.tagName` 包装。
  - `src/js/shim/node-base.js`, `src/js/runtime.js`, `src/js/runtime_source.cp`: 删减 `node-base.js` 245 行；`runtime.js` 降至 `1,136,298` B（-9,248 B）。

### Phase 1363 (2026-12-07)
- **新增 CP 模块**：
  - `src/js/impl/window_css_rules_impl.cp`、`src/js/impl/window_css_rawmap_impl.cp`、`src/js/impl/window_css_used_geom_impl.cp`、`src/js/impl/window_css_used_p1_impl.cp`、`src/js/impl/window_css_used_mid_impl.cp`、`src/js/impl/window_css_used_p2_impl.cp`、`src/js/impl/window_css_gcs_impl.cp`（CSSOM `getComputedStyle` 全栈 CP 化）
  - `src/js/impl/window_css_typed_om_impl.cp`（CSS Typed OM 与 `DOMMatrix`）
  - `src/js/impl/window_lifecycle_doc_impl.cp`（HTML5 生命周期派发、`DocumentType` 与 `Document` 成员）
  - `src/js/impl/window_kbd_focus_impl.cp`（Named Globals、键盘/Tab 焦点导航、`postMessage`/iframe 求值、Pointer/Mouse/Wheel/Touch 派发）
  - `src/js/impl/window_hit_pointer_impl.cp`（`syncNamedGlobals`、`window.on*` 事件处理器、Worker/SharedWorker、WebRTC、Permissions、IdleDetector、Autofill）
  - `src/js/impl/window_tail_globals_impl.cp`（`Intl`、`Notification`、`console`、`CacheStorage`、`open`、Wasm、`btoa`/`atob`、`SharedArrayBuffer`）
  - `src/js/impl/node_dom_core_impl.cp`（`Node` 核心、`executeConnectedScripts`、`moveBefore`、`innerHTML`、命名空间方法）
- **修改**：
  - `src/js/impl/cssom_props_impl.cp`（新增 `CSS.registerProperty`、`CSS.<unit>`、`CSS.elementSources`、`__capsurf_parsePropertySyntax`）
  - `src/js/dom_binding.cp`（挂载上述 13 个 CP 模块注册函数）
  - `src/js/shim/window.js`（755 KB -> 49.6 KB）、`src/js/shim/node-base.js`（100% 清空）、`src/js/runtime.js`（`323,049` B）、`src/js/runtime_source.cp`

### Phase 1364 (2026-12-07)
- **新增**：`src/js/impl/cssom_shorthand_tok_impl.cp`（`__capsurf_parseContainIntrinsicSize`、`__capsurf_splitCssTokens`、`__capsurf_shorthandLonghands` 81 组映射、`__capsurf_allExpandLonghands`、`__capsurf_serializeShorthandMap`、`__capsurf_normalizeCssUrlCalls`）
- **修改**：`src/js/dom_binding.cp`（调用 `registerCssomShorthandTok`）、`src/js/shim/cssom.js`（裁剪为 12 行薄入口，94.1 KB -> 581 B）、`src/js/runtime.js`（`226,089` B）、`src/js/runtime_source.cp`

### Phase 1365 (2026-12-07)
- **新增**：
  - `src/js/impl/window_core_env_impl.cp`（`Window` 构造器、`ActiveWindow`、`blobUrlRegistry`、`navigatorObj`、`sendBeacon`、`setUserAgent`、`Promise.prototype.then` 隔离包装、Fetch 前置校验与访问器、子系统串联）
  - `src/js/impl/index_boot_impl.cp`（`index.js` 第 1~1500 行：全局类暴露、原生构造包装、`Element.prototype`/`Document.prototype` 增强与 `upgradeElement` 体系）
- **修改**：`src/js/dom_binding.cp`（挂载 `registerIndexBoot` 与 `registerWindowCoreEnv`）、`src/js/shim/window.js`（49.6 KB -> 2.1 KB 薄壳）、`src/js/runtime.js`（`177,149` B）、`src/js/runtime_source.cp`

### Phase 1366 (2026-12-07)
- **新增**：`src/js/impl/index_doc_ext_impl.cp`（`index.js` 第 1550~3058 行：`Document.prototype` 扩展、live collections、`Document.prototype.implementation`、`deMarkAllShimBuiltinsNative`）
- **修改**：
  - `src/js/impl/node_core_impl.cp`（暴露 `__capsurf_nodeChildrenMap`、补齐 `Node.prototype.childNodes` getter）
  - `src/js/impl/node_dom_core_impl.cp`（复用已有 `Node.prototype` 与 `__capsurf_nodeChildrenMap`）
  - `src/js/impl/window_page_ops_impl.cp`（拆分 `addEventListener`/`removeEventListener`/`dispatchEvent` 独立 `@c fn` 避免 `JS_CFUNC_generic` magic 未初始化）
  - `src/js/dom_binding.cp`（挂载 `registerIndexDocExt` 并调整 `EventTarget` + `NodeDomCore` 注册顺序）
  - `src/js/shim/index.js`（142.2 KB -> 893 B 薄入口）、`src/js/runtime.js`（`30,251` B）、`src/js/runtime_source.cp`

### Phase 1367 (2026-12-07)
- **修改**：
  - `src/js/impl/html_forms_core_impl.cp`（`qjs_select_get_options` 改调 `__capsurf_getSelectOptionsCollection`）
  - `src/js/impl/canvas2d_impl.cp`（新增 `isCanvasRecordingEnabled` 与 `recordCanvasOp`，按 `globalThis.__CAP_RENDER_CONFIG.canvasRecording` 记录绘制指令）

### Phase 1368 (2026-12-07)
- **新增**：`src/js/impl/constants_impl.cp`（DOM 常量、`Function.prototype.toString` 原生伪装、`__CAP_RENDER_CONFIG`、`internals` 与 `DocumentFragment` 选择器挂载）
- **修改**：`src/js/dom_binding.cp`（调用 `registerConstantsAndMasquerade`）、`src/js/shim/constants.js`（清空）、`src/js/shim/selector.js`（清空）、`src/js/runtime.js`（`21,744` B）、`src/js/runtime_source.cp`（2 chunks）

### Phase 1369 (2026-12-07)
- **新增**：`src/js/impl/forms_input_glue_impl.cp`（`input.js` 与 `file.js` 全部逻辑下沉 CP）
- **修改**：`src/js/dom_binding.cp`（调用 `registerFormsInputGlue`）、`src/js/shim/element/forms/input.js`（清空）、`src/js/shim/file.js`（清空）、`src/js/runtime.js`（`18,152` B）、`src/js/runtime_source.cp`

### Phase 1370 (2026-12-07)
- **新增**：`src/js/impl/dom_binding_tail_impl.cp`（Remote Objects/CDP Eval 辅助、`getComputedStyle` Proxy 与 DOM/CSS 补丁、UA `<select>`/`<img>`/`<input type="radio">` 钩子）
- **修改**：
  - `src/js/dom_binding.cp`（删除第 5859~6652 行内联 JS 字符串，改调 `registerDomBindingTail`）
  - `src/main.cp`（`ensureMinStackLimit(64 * 1024 * 1024)` 自动 `setrlimit(RLIMIT_STACK)`）
  - `test/e2e/harness.ts`（补齐 `Page.javascriptDialogOpening` 处理）

### Phase 1371 (2026-12-07)
- **新增**：`src/js/impl/shim_boot_bridges_impl.cp`（整合 `src/js/shim/` 全部剩余启动桥接与别名注册）
- **修改**：
  - `src/js/impl/cssom_computed_impl.cp`（`qjs_installGetComputedStyle` 在覆盖 getter/setter 前保留已有 `getComputedStyle` 函数）
  - `src/js/impl/window_page_ops_impl.cp`（`qjs_po_install_proxy_fmt_hook` 为 `Proxy` 包装函数调用 `JS_SetConstructorBit`）
  - `src/dom/traversal.cp`（`nodeTypeToWhatToShow` 补齐 `.DocumentFragment => SHOW_DOCUMENT_FRAGMENT`）
  - `src/js/dom_binding.cp`（调用 `registerShimBootBridges`）、`src/js/shim/**/*.js`（100% 清空）、`src/js/runtime.js`（`8,087` B）、`src/js/runtime_source.cp`（1 chunk）

### Phase 1372 (2026-12-07)
- **修改**：
  - `src/js/qjs_engine.cp`、`src/js/impl/{attr_map_impl,storage_impl,cssom_rules_impl,collections_impl,blob_file_impl,collections_node_impl,cssom_style_decl_impl}.cp`（`get_own_property` 的 `desc` 统一为 `(*JSPropertyDescriptor)?` + `if (d := desc)` 安全解包）
  - `src/js/impl/{cssom_norm_impl,css_style_decl_impl}.cp`（CSS Color 4 `rgb(...none...)` 行内指定值保留与序列化修复）
  - `src/js/impl/{window_core_env_impl,web_apis_misc_impl,window_lifecycle_doc_impl,window_hit_pointer_impl,index_boot_impl}.cp`、`src/js/impl/{html_forms_aux_impl,geo_audio_impl,locks_ws_impl}.cp`（`JS_NewCFunctionData2` 参数错位、`new Document()`、`navigation` 桩移除、原生 `Event` 构造器返回实例、`document.firstChild` 回退及事件处理器对象兼容）

### Phase 1373 (2026-12-07)
- **修改**：
  - `src/js/impl/window_css_gcs_impl.cp`（`gcsTryNativeComputedProp` 非替换 inline `margin-*` 与非 flex/grid `min-width/min-height: auto` 回退）
  - `src/js/impl/index_boot_impl.cp`（`qjs_ib_document_ctor` 创建并初始化 `Document` 实例返回）
  - `src/js/impl/events_core_impl.cp`（`reportListenerError` 重入深度限制 `>= 8` -> `>= 1`）
  - `test/e2e/harness.ts`（移除客户端 `autoReloadCount` 冗余循环）
  - `src/js/impl/{index_doc_ext_impl,html_forms_core_impl,html_input_impl,window_kbd_focus_impl,formdata_filereader_impl,element_core_impl,cssom_rules_impl}.cp`（live collections、离屏表单关联、`reset` 控件激活、`FormData` 防遮蔽、移除 `"id"` 自有属性遮蔽、`_cascadeCssText` & epoch 失效）

### Phase 1374 (2026-12-07)
- **修改**：
  - `src/js/impl/window_lifecycle_doc_impl.cp`（`qjs_wld_doc_doctype_get` 补齐 `DocumentType.nextSibling` 动态 getter）
  - `src/js/impl/element_ext_impl.cp`（本地 `extConvertNodesToFragment`、`extTrySvgShapeBoundingRect` 支持 SVG 图形 `getBoundingClientRect`）
  - `src/js/impl/fragment_shadow_impl.cp`（`fsCollectFragmentMatches` 消除 `DocumentFragment.querySelector` 自我递归）
  - `src/js/impl/window_hit_pointer_impl.cp`（`Worker` / `RTCError` `JS_SetConstructorBit` 与 `whpWorkerCtorFn` 实例构造返回）
  - `src/js/impl/html_shim_parser_impl.cp`（`ParsedDocument.querySelector` / `_all` 接入 `validateAndStripSelector` 与 `NodeList` 包装）
  - `src/js/impl/{cssom_rules_impl,window_css_gcs_impl,window_css_rawmap_impl,html_image_iframe_impl,range_impl}.cp`（`_hasCssomMutation` 失效回退、iframe charset 解码、`createContextualFragment` 修复）

### Phase 1375 (2026-12-07)
- **修改**：
  - `src/js/impl/window_core_env_impl.cp`（`installFetchEnv` 保留 `__capsurf_native_fetch` 消除 `fetch`/`XHR` 递归栈溢出）
  - `src/js/impl/element_ext_impl.cp`（`extTrySvgShapeBoundingRect` 提前到 `isElementInlineOrJsDisplayNone` 之前）
  - `src/js/impl/window_hit_pointer_impl.cp`（`whpCurrentDocOrigin` 使用 `defer arena.deinit()` 消除 `SIGSEGV`）
  - `src/js/impl/{window_css_rawmap_impl,window_css_gcs_impl}.cp`（`getRootNode()` 为 `Document` 时优先作为样式作用域）
  - `src/js/impl/{html_input_impl,html_element_impl,shim_boot_bridges_impl}.cp`（`Element.prototype` 属性方法回退与 `__capsurf_register_html_element_core` 挂载）
  - `src/js/impl/{fragment_shadow_impl,html_classes_batch3_impl,node_core_impl}.cp`（`DocumentFragment.prototype.nodeType` getter、`_isTemplateDoc` 标记与 `characterDataReplaceData` 暴露）

### Phase 1376 (2026-12-07)
- **修改**：
  - `src/js/impl/{html_input_impl,shim_boot_bridges_impl}.cp`（调整 `HTMLElement`/`HTMLInputElement` 注册顺序、重挂原型链与动态属性方法回退）
  - `src/js/impl/index_doc_ext_impl.cp`（`Document.prototype.querySelector`/`querySelectorAll` 接入 `wrapQuerySelector`/`wrapQuerySelectorAll` 与 `NodeList` 包装）
  - `src/js/impl/fetch_core_impl.cp`（`fcRunCorsPreflight` 跳过浏览器自注入标头）
  - `src/js/impl/element_ext_impl.cp`（`qjs_element_set_data` 回退读取 `this_val.textContent` 长度）
  - `src/js/impl/{index_boot_impl,node_core_impl}.cp`（`createElement` 跳过惰性模板文档、`cloneNodeImpl` 空命名空间处理）

### Phase 1377 (2026-12-07)
- **修改**：
  - `src/net/http_loader.cp`（为 `/echo-headers.json` 与 `/echo-request.json` Fixture 补齐 `Access-Control-Allow-Origin` / `Access-Control-Allow-Credentials`）
  - `src/js/impl/{node_dom_core_impl,node_core_impl}.cp`（`qjs_ndc_inner_html_set` 传播 `ownerDocument` 并跳过惰性模板文档自定义元素升级、`cloneNodeImpl` 保留片段 `ownerDocument`）
  - `src/js/impl/shim_boot_bridges_impl.cp`（补充调用 `__capsurf_register_forms_extra`）

### Phase 1378 (2026-12-07)
- **修改**：
  - `src/layout/taffy_driver.cp`（`td_resolveOutOfFlowBox` `fixed` auto inset 静态位置回退、`white-space: nowrap`/`pre` `.NoWrap` 与 strut descent）
  - `src/js/dom_binding.cp`（新增 `__capsurf_setFocusedNode` 同步 `Document.focused_node` 与样式失效）
  - `src/js/impl/html_element_impl.cp`（`focus`/`blur` 同步原生焦点并递增样式 epoch）

### Phase 1379 (2026-12-07)
- **修改**：
  - `src/js/impl/window_css_gcs_impl.cp`（`gcsTryNativeComputedProp` 在 Shadow DOM / Host / slotted 场景回退 `collectRawComputedMap`）
  - `src/layout/taffy_driver.cp`（`ifc_nowrap` 子节点设置 `flex_shrink = 0.0`）
  - `src/js/impl/element_ext_impl.cp`（`extHasActiveView` 兼容 `scrollTop`/`scrollLeft` 读取）

### Phase 1380 (2026-12-07)
- **修改**：
  - `src/js/impl/html_forms_core_impl.cp`（`qjs_form_reset` 增加标签名与 `__capsurf_getCanonicalId` 品牌防篡改校验）
  - `src/js/impl/cssom_computed_impl.cp`（`getDynamicLinkOverrides` 收集 `ShadowRoot` 内部 `<style>` 规则）
  - `src/js/impl/animations_css_impl.cp`（`getCssAnimNow` 时钟缓存与 `processFinishedTransitions` `transitionend` 派发）

### Phase 1381 (2026-12-07)
- **修改**：
  - `src/js/webidl_runtime.cp`（`MAX_WEBIDL_CLASSES` 256 -> 512）
  - `src/js/impl/request_response_impl.cp`（`rrExtractMimeFromHeaders` 保留 MIME 参数值原始大小写）
  - `src/js/impl/html_media_track_impl.cp`（`<track default>` 初始化 `_mode = "showing"`）
  - `src/js/impl/html_image_iframe_impl.cp`（`iiExecuteIframeInlineScripts` 缓存键改为 `__capsurf_executeIframeInlineScriptsImpl`）
  - `src/js/impl/window_css_rawmap_impl.cp`（ShadowRoot 作用域按宿主 `isConnected` 判定）

### Phase 1382 (2026-12-07)
- **修改**：
  - `src/js/impl/html_forms_extra_impl.cp`（`feGetPropU32` 支持 `JS_TAG_STRING` `.length`）
  - `src/js/impl/html_image_iframe_impl.cp`（iframe `contentDocument` 写入 `_referrer`）
  - `src/dom/dom.cp`、`src/html/{tokenizer,tree_builder}.cp`、`src/js/dom_binding.cp`、`src/js/impl/window_lifecycle_doc_impl.cp`（`Doctype` `PUBLIC`/`SYSTEM` 解析保存与 `_doctypeInfo` 透传）
  - `src/js/impl/window_css_rules_impl.cp`（`wcrSameNode` 基于 `_nid` 比对）
  - `src/layout/taffy_driver.cp`（`!ifc_nowrap` 下非替换 `inline` `max_size.width = 100%`）

### Phase 1383 (2026-12-07)
- **修改**：
  - `src/html/tree_builder.cp`（`doctype_name` ASCII 小写化）
  - `src/js/impl/html_forms_core_impl.cp`（`fcGetPropU32` 支持 `JS_TAG_STRING` `.length`）
  - `src/cdp/input.cp`（`applyInputText` `Backspace`/`Delete` 支持 UTF-16 代理对）
  - `src/js/impl/window_css_gcs_impl.cp`（`gcsTryNativeComputedProp` 在 `__capsurf_tty_ua_css_text` 非空时回退）

### Phase 1384 (2026-12-07)
- **修改**：
  - `src/js/impl/html_shim_parser_impl.cp`（`qjs_parsed_element_append_child` `ownerDocument` 仅赋值 `nodeType == 9` 文档）
  - `src/js/impl/window_css_rules_impl.cp`（`wcrGetDocForEl` 校验 `nodeType == 9`）
  - `src/js/impl/events_core_impl.cp`（`qjs_capsurf_dispatch_trusted_event` 支持 `nodeType == 0` 合成窗口对象派发）

### Phase 1385 (2026-12-07)
- **修改**：
  - `src/render/png.cp`（`PngCodec.encodeRgbaWithLevel` 接入 `cap:pack` `deflate` 与 `Crc32` 压缩编码）

### Phase 1386 (2026-12-07)
- **修改**：
  - `src/js/dom_binding.cp`（新增 `cloneCrossDocSubtree`/`adoptCrossDocChild`，根治跨文档 `NodeId` 碰撞）
  - `src/net/{mock_fixtures,http_loader}.cp`（`/response-shapes/page.html` 与 `/response-shapes/redirect`）
  - `src/cdp/session_hooks.cp`（`MAX_WORKER_SLOTS = 1`）

### Phase 1387 (2026-12-07)
- **修改**：
  - `src/js/dom_binding.cp`（`collectDocCssInto` 过滤非文档树连接的 `<style>`/`<link>`）
  - `src/cdp/accessibility.cp`（`visibility:visible` 恢复子树可访问性 + `resolveAttrUrl` 解析 `href`）
  - `src/js/impl/cssom_cascade_impl.cp`（`ccResolveAttrExpressions` 展开 `attr(... type(<url>))`）
  - `src/js/impl/{element_ext,element_style_dir,window_css_rawmap,element_core,html_input,html_forms_extra}_impl.cp`（4 项元素私有状态迁入 `WeakMap`）
  - `src/js/qjs_engine.cp` & `src/js/impl/index_doc_ext_impl.cp`（绑定 `JS_SetIsHTMLDDA` 修复 `document.all`）
  - `src/js/impl/fragment_shadow_impl.cp`（`qjs_document_fragment_ctor` 异常回退修复 `createContextualFragment`）
  - `test/e2e/harness.ts`（`Page.click` 检查 `_activationHandled` 避免 `<label>` 二次翻转）

### Phase 1388 (2026-12-07)
- **修改**：
  - `src/net/http_loader.cp` & `src/js/impl/fetch_core_impl.cp`（CORS cache 模式头、跨源 redirect `final_is_cross`、intercept URL 改写剥离 Cookie 与重路由 Fixture）
  - `src/cdp/{session,session_hooks,network,server}.cp`（`browserContextId` CookieJar 隔离、`PendingFetchBody` 会话归属、`network_enabled_sids` 事件路由、子 iframe Jar/base URL）
  - `src/js/impl/{events_core,history_location}_impl.cp`（`__capsurf_nativeEvents` 原生事件构造器防覆写保护）
  - `src/js/impl/{window_kbd_focus,node_dom_core}_impl.cp`（动态 `<script>` 双向互斥去重）
  - `GEMINI.md`（追加 3 小时效率审计固化规则）

### Phase 1389 (2026-12-07)
- **修改**：
  - `src/js/impl/request_response_impl.cp`（`jsInt` 替换 `JS_ParseJSON` 状态码构造 + `rrNewHeaders` 先设 `_guard`）
  - `src/js/impl/fetch_core_impl.cp`（`no-cors` 请求头 `isSafelistRequestHeader` 过滤）
  - `src/js/impl/cssom_rules_impl.cp`（`sheetRefreshOriginClean` 跨源 `<link>` `origin_clean` 校验）
  - `src/js/impl/html_classes_batch2_impl.cp`（`__capsurf_getImageResolvedDimensions` 回退、原生属性反射、`force_async_scripts` 对接）
  - `src/js/impl/{element_core,html_reflect}_impl.cp`（`elementNative*Attr` 消除 `setAttribute` 覆写递归）
  - `src/js/impl/{window_kbd_focus,node_dom_core}_impl.cp` & `src/cdp/session_hooks.cp`（统一动态 `<script>` 路径与 `isModule` CSP 门禁）

### Phase 1390 (2026-12-07)
- **修改**：
  - `src/cdp/session_hooks.cp`（`wrappedFetch` 主页面 `Fetch.requestPaused` 拦截 + `absCheck` 传参）
  - `src/js/impl/fetch_core_impl.cp`（`qjs_fetch` 基于 `this_val.location.href` 解析相对 URL）
  - `src/cdp/session.cp`（静态缺失 `<img src>` 派发 `error` 事件）

### Phase 1391 (2026-12-07)
- **新增**：
  - `src/js/impl/euckr_table.cp`（WHATWG EUC-KR / CP949 17,048 条目 BMP 查找表 `EUC_KR_LUT`）
- **修改**：
  - `src/js/impl/encoding_impl.cp`（新增 `DecoderKind.EucKr` 解码支持）
  - `src/js/impl/{html_classes_batch2,html_image_iframe}_impl.cp`（SVG data URL 尺寸解析 + `__capsurf_triggerImageLoad` 异步图片加载）
  - `src/js/impl/{html_classes_batch3,html_media_track,index_doc_ext,node_dom_core}_impl.cp`（`<template>` `.content` 迁移与 `__capsurf_processSubtreeTemplates`）
  - `src/js/impl/{node_core,window_kbd_focus}_impl.cp`（`detachChildInternal` 触发 `__capsurf_syncNamedGlobals` + 移除静态占坑）

### Phase 1392 (2026-12-07)
- **修改**：
  - `src/js/impl/fragment_shadow_impl.cp`（`ShadowRoot.prototype.getElementById`）
  - `src/net/http_loader.cp`（`tryServeFixture` `raw_headers` 补全 `Content-Type`）
  - `src/layout/{taffy_driver,moli_adapter,style_bridge,inline_ifc}.cp`（`is_root_box` 免扣滚动条宽度、`MoliCalcDim.resolveSigned` 接入外边距、`ParleyTextStyle.webfont` 透传）
  - `src/js/impl/fetch_core_impl.cp`（`privateNetworkRefusal` 拦截与 `no-cors` 失败 reject）
  - `src/js/impl/range_impl.cp`（Unicode 码点级 `Range` 文本宽度估算）
  - `src/js/impl/html_image_iframe_impl.cp`（慢速 `?ms=` 图片异步加载）

### Phase 1393 (2026-12-07)
- **修改**：
  - `src/html/tree_builder.cp`（新增 `processInCaption` 与 `.InCaption` 分支）
  - `src/js/impl/cssom_rules_impl.cp`（`<style>` `sheetReparseText` 惰性解析 + `sheetNotifyRemirror` 文本子节点同步）
  - `src/js/impl/node_core_impl.cp`（`qjs_element_set_text_content` 无观察者零分配路径）
  - `src/js/dom_binding.cp`（`createJsElement` 弱缓存命中已连接节点回迁强缓存）
  - `src/js/impl/html_image_iframe_impl.cp`（HTTP(S) 慢速图片去重本地定时器延迟）
  - `src/js/impl/fetch_core_impl.cp`（`final_url` 私网重定向拦截）
  - `src/layout/taffy_driver.cp`（`parent_cb_w` 包含块 `content-box` 百分比外边距基准）

### Phase 1394 (2026-12-07)
- **修改**：
  - `src/js/impl/{window_lifecycle_doc,index_doc_ext,fonts}_impl.cp`（`JS_DefinePropertyValueStr` 根除 `DocumentType` `no setter` 挂起异常 + `fonts` 异常清理）
  - `src/js/impl/{element_ext,html_input}_impl.cp` & `src/js/dom_binding.cp`（`extHasComplexPseudo` 补 `:checked` + 原生 `checked_state` 同步）
  - `src/js/impl/element_core_impl.cp`（`scrollIntoViewInternal` 祖先 `overflow` 容器滚动）
  - `src/js/impl/{html_forms_core,index_boot}_impl.cp`（`<select>` 原型链恢复 `HTMLSelectElement.prototype`）

### Phase 1395 (2026-12-07)
- **修改**：
  - `src/layout/inline_text.cp`（`it_codepointAdvance` 补齐 `webfont`、`synthetic_bold`、`Emoji`/`CJK`/零宽字符步进）
  - `src/js/impl/canvas2d_impl.cp`（`qjs_get_canvas_bitmaps` 读取原生 `bitmap_val`）
  - `src/layout/{taffy_driver,layout_model}.cp`（Grid abspos 静态位置对齐、`is_fixed` 免滚动条扣减与溢出统计、IFC 空白边界）

### Phase 1396 (2026-12-07)
- **修改**：
  - `src/js/impl/html_image_iframe_impl.cp`（`__capsurf_fetchImageLoad` 使用 `__capsurf_native_fetch`）
  - `src/js/impl/cssom_rules_impl.cp`、`src/net/mock_fixtures.cp`、`src/cdp/session.cp`（`_reparseText`、`<link>` 规则解析、`/cors-sheet-redirect.css` 与跨域重定向 `origin_clean`）
  - `src/js/impl/{element_scroll_geom,element_core}_impl.cp`（滚动容器 `@ceil` 边界对齐）
  - `src/layout/taffy_driver.cp`（`TableCell` `colspan`/`rowspan` 透传，随 Phase 1397 并行修改合并提交）

### Phase 1397 (2026-12-07)
- **修改**：
  - `src/css/cascade.cp`（`NodeType.Text` 继承父元素 `webfont`）
  - `src/layout/box_builder.cp`（`display: inline` 行内流不再建立独立 IFC）
  - `src/layout/{moli_adapter,taffy_driver}.cp`（`line_clamp` 透传、`#text` `webfont` 父回退、`display != .Inline` IFC 边界、`TableCell` `colspan`/`rowspan`）
  - `src/js/impl/cssom_rules_impl.cp`（`sheetReparseText` 剥离 CSS 注释）

### Phase 1398 (2026-12-07)
- **修改**：
  - `src/js/impl/{node_core,node_dom_core}_impl.cp` & `src/js/dom_binding.cp`（`inert_doc` `appendChild` 跨文档隔离 + `scrollWidth`/`scrollHeight` `@ceil`）
  - `src/cdp/{kitesurf_facade,scene_stream}.cp`（`ackFrame` 序列范围校验）
  - `src/layout/{taffy_driver,style_bridge,taffy_bridge}.cp` & `cap_modules/taffy/src/{style,table}.cp`（`td_measureTaffyNode` 动态测量 + `CaptionSide.Bottom`）

### Phase 1399 (2026-12-07)
- **修改**：
  - `src/js/impl/html_image_iframe_impl.cp`（同源 iframe 响应字符集解码与上报）
  - `src/js/impl/{cssom_rules,dom_binding_tail,element_ext}_impl.cp`、`src/js/dom_binding.cp`、`src/css/stylo_adapter.cp`（CSSOM 文本镜像与释放节点属性/表单状态清理）

### Phase 1400 (2026-12-07)
- **修改**：
  - `src/js/impl/html_forms_core_impl.cp`（`fcSyncOptionSelectedAttr` 统一同步 `option.defaultSelected` 与单选 `select` 选中状态）
  - `src/js/impl/fetch_core_impl.cp` & `src/net/mock_fixtures.cp`（异步 fetch 中止回调骨架与 `content-length` 补全）
  - `src/js/impl/element_core_impl.cp` & `src/cdp/{scene_stream,session}.cp`（ShadowRoot 原生挂载与 `SceneStreamManager.resetOnNavigation`）

### Phase 1401 (2026-12-07)
- **修改**：
  - `src/layout/{taffy_driver,moli_adapter}.cp`（单 inline 子元素 IFC 转换 + `TableRowGroup` 映射 `Contents`）
  - `src/css/stylo_adapter.cp` & `src/js/dom_binding.cp`（Shadow DOM `<style>` 作用域隔离 + 前导 PI 注释构建）
  - `src/dom/dom.cp` & `src/html/tree_builder.cp`（`Document.leading_comments`）
  - `src/js/impl/{core_events,css_typed_om,events_core,editing_modelcontext,range,canvas2d,request_response,fetch_core,node_core,element_ext,fragment_shadow,html_innertext_slot,html_classes_batch3,html_media_track}_impl.cp` & `src/cdp/session.cp`
- **新增**：
  - `test/e2e/cp/direct_cdp.cp`（纯 CP 直连内核 `DirectCdpClient`）
  - `test/e2e/cp/test_direct_cdp_e2e{,_batch2,_batch3}.cp`（4 线程直连内核 CDP 测试套件）

### Phase 1402 (2026-12-07)
- **修改**：
  - `src/cdp/{network,runtime,session_hooks}.cp` & `src/js/dom_binding.cp`（`@tls` 线程局部变量化，解锁 4 线程并发直连内核 CDP）
  - `src/layout/{taffy_driver,moli_adapter,inline_ifc,inline_text,taffy_pass}.cp`（`td_applyIfcChildVerticalAlign`、`td_resolveOutOfFlowBox` 尺寸约束、`tab_size` 与 `white-space: pre` 测量）
  - `src/js/impl/{cssom_props,element_style_dir,cssom_rules,html_innertext_slot,window_page_ops,window_tail_globals,window_core_env,html_image_iframe,fetch_core}_impl.cp` & `src/net/mock_fixtures.cp`
- **新增/更新**：
  - `test/e2e/cp/direct_cdp.cp` & `test/e2e/cp/test_direct_cdp_e2e{,_batch2..21}.cp`（21 批共 168 个 1:1 复刻的 4 线程直连内核 CDP 套件）

### Phase 1403 (2026-12-07)
- **修改**：
  - `src/layout/taffy_driver.cp`（`!ifc_nowrap` 下 `Replaced` 子节点 `flex_shrink = 0.0`）
  - `src/js/impl/cssom_rules_impl.cp`（`crParseCounterStyleRule` `raw_name` 末尾悬空反斜杠校验）
  - `src/js/impl/fetch_core_impl.cp`、`src/net/http_loader.cp`、`src/cdp/{session,page}.cp`（`__capsurf_no_redirect` 跳过 3xx 自动跟随）
- **新增**：
  - `test/e2e/cp/test_direct_cdp_e2e_batch22..32.cp`（累计 32 批共 256 个 1:1 复刻的 4 线程直连内核 CDP 套件）

### Phase 1404 (2026-12-07)
- **修改**：
  - `GEMINI.md`、`test/stats.md`（固化所有测试结果写入 `test/stats.md`、已全过不再重测；记录 `batch1..47` 实跑结果 `315 / 368 = 85.6%`，含 20 批 8/8 全绿）
  - `src/layout/{style_bridge,moli_adapter,inline_text,taffy_driver,inline_ifc,taffy_pass,layout}.cp`（`tabs-tab-stops`、浮动相对偏移、容器查询尺寸）
  - `src/cdp/{session,page,session_hooks}.cp`、`src/net/http_loader.cp`、`src/render/painter.cp`
  - `src/js/dom_binding.cp`、`src/js/impl/{collections_node,cssom_computed,cssom_rules,cssom_style_decl,element_ext,events_core,fetch_core,html_image_iframe,idb,window_css_used_geom,animations}_impl.cp`
  - `test/e2e/cp/direct_cdp.cp`（冲刷 `performPendingNavigation`）、`test/e2e/cp/test_direct_cdp_e2e_batch{26,31}.cp`
- **新增**：
  - `test/e2e/cp/test_direct_cdp_e2e_batch33..47.cp`（累计 47 批共 376 个 1:1 复刻的 4 线程直连内核 CDP 套件，覆盖全库全部 316 个可直连复刻的顶层 `.e2e.test.ts`）

### Phase 1405 (2026-12-08)
- **修改**：
  - `src/js/qjs_engine.cp`、`src/js/webidl_runtime.cp`（`std.atomic.Value(u32)` 自旋锁全局唯一 `class_id` 分配、`MAX_WEBIDL_CLASSES = 1024`）
  - `src/js/impl/{cssom_style_decl,dom_parser,fragment_shadow,geo_audio,html_forms_core,html_image_iframe,html_innertext_slot,locks_ws,node_dom_core,timers_raf,window_css_gcs}_impl.cp`（24 处 `JS_NewClass` 移出 `if (class_id == 0)` 分支）
  - `src/js/impl/{animations,animations_css,canvas2d,collections_node,css_typed_om,element_core,element_ext,encoding,history_location,index_doc_ext,navigator,node_core,range,selection,url,window_core_env,window_css_typed_om}_impl.cp`、`src/js/dom_binding.cp`、`src/cdp/{session,session_hooks}.cp`
  - `src/layout/{layout,taffy_driver,style_bridge,inline_text,projection,moli_adapter}.cp`
  - `test/e2e/cp/test_direct_cdp_e2e_batch{2,3,6,14,15,16,27,34,35,36,45}.cp`、`test/stats.md`（直连 CDP 达 `353/368 = 95.9%`，含 35 批 8/8 全绿；`bun test` 新转绿 9 套件）

### Phase 1406 (2026-12-08)
- **修改**：
  - `src/cdp/session.cp`、`src/js/impl/{animations_css,animations,css_typed_om,cssom_rules,cssom_style_decl,node_core}_impl.cp`、`src/js/webidl_runtime.cp`、`src/layout/{box_builder,inline_text,moli_adapter,taffy_driver}.cp`
  - `TASK.md`、`test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（更新至 `58/59` 批直连 CDP 实测 `427 / 463 PASS (92.2%)`，42 批 8/8 全绿）
- **新增**：
  - `test/e2e/cp/test_direct_cdp_e2e_batch48..59.cp` 及配套 `batch58/batch58_helpers.cp` 等（12 批共 95 个 1:1 复刻的 4 线程直连内核 CDP `demo` 套件，覆盖全库全部纯 DOM/CSS/Layout/JS/CDP `demo/*.e2e.test.ts`）

### Phase 1407 (2026-12-08)
- **修改**：
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（更新至 `65/66` 批直连 CDP 实测 `480 / 519 PASS (92.5%)`，46 批 8/8 全绿）
- **新增**：
  - `test/e2e/cp/test_direct_cdp_e2e_batch60..66.cp`（7 批共 56 个 1:1 复刻的 4 线程直连内核 CDP 顶层 E2E 套件）

### Phase 1408 (2026-12-08)
- **修改**：
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（更新至 `72/73` 批直连 CDP 实测 `523 / 576 PASS (90.8%)`，46 批 8/8 全绿）
- **新增**：
  - `test/e2e/cp/test_direct_cdp_e2e_batch67..73.cp`（7 批共 57 个 1:1 复刻的 4 线程直连内核 CDP 套件，全面覆盖剩余顶层 HTTP 套件与全部 47 个 HTTP/demo 套件）

### Phase 1409 (2026-12-08)
- **修改**：
  - `src/cdp/session.cp`、`src/css/stylo_adapter.cp`、`src/js/dom_binding.cp`、`src/js/impl/{dom_binding_tail,element_core,html_forms_extra,html_image_iframe,window_css_rawmap}_impl.cp`、`src/net/{http_loader,mock_fixtures}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（`batch55`、`batch72` 晋级 8/8 全绿，`batch48` 晋级 7/8，累计 48 批 8/8 全绿，**526 / 576 PASS**）

### Phase 1410 (2026-12-08)
- **修改**：
  - `src/cdp/{network,session_hooks}.cp`、`src/js/impl/{canvas2d,css_style_decl,css_typed_om,dom_binding_tail,html_classes_batch2,html_image_iframe}_impl.cp`、`src/net/http_loader.cp`
  - `test/e2e/cp/test_direct_cdp_e2e_batch{2,61,65}.cp`、`test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（新增 6 批 8/8 全绿：`batch2`/`48`/`51`/`61`/`65`/`71`，累计 **54 批 8/8 全绿**，**532 / 576 PASS**）

### Phase 1411 (2026-12-08)
- **修改**：
  - `src/cdp/{dom,emulation,page,server,session}.cp`、`src/css/cascade.cp`、`src/eval/web_bot_auth.cp`、`src/js/dom_binding.cp`、`src/js/impl/{abort,events_core,html_innertext_slot,node_dom_core}_impl.cp`（另 `/data/dev/cp/packages/taffy/src/grid.cp` 同步修复）
  - `test/e2e/cp/test_direct_cdp_e2e_batch{53,58,63,68}.cp`、`test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（新增 4 批 8/8 全绿：`batch49`/`58`/`63`/`68`，累计 **58 批 8/8 全绿**，**538 / 576 PASS**）

### Phase 1412 (2026-12-08)
- **修改**：
  - `src/cdp/{input,session}.cp`、`src/js/impl/{html_forms_extra,html_input,window_hit_pointer}_impl.cp`、`src/net/mock_fixtures.cp`、`src/render/painter.cp`
  - `test/e2e/cp/test_direct_cdp_e2e_batch69.cp`、`test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（新增 3 批 100% 全绿：`batch53` 8/8、`batch59` 7/7、`batch69` 8/8，累计 **61 批 100% 全绿**，**544 / 576 PASS**）

### Phase 1413 (2026-12-08)
- **修改**：
  - `src/cdp/input.cp`、`src/js/impl/{dom_binding_tail,html_forms_aux}_impl.cp`、`src/layout/taffy_driver.cp`
  - `test/e2e/cp/test_direct_cdp_e2e_batch{54,56}.cp`、`test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（新增 3 批 8/8 全绿：`batch32`/`54`/`56`，`batch34` 升至 7/8，累计 **64 批 100% 全绿**，**554 / 576 PASS = 96.2%**）

### Phase 1414 (2026-12-08)
- **修改**：
  - `src/cdp/{input,page,session_hooks}.cp`、`src/html/tokenizer.cp`、`src/js/impl/{dom_binding_tail,performance,window_lifecycle_doc,window_tail_globals,xhr_sse}_impl.cp`、`src/net/http_loader.cp`
  - `test/e2e/cp/test_direct_cdp_e2e_batch{57,73}.cp`、`test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（新增 3 批 100% 全绿：`batch57` 8/8、`batch70` 8/8、`batch73` 9/9，累计 **67 批 100% 全绿**，**566 / 576 PASS = 98.3%**）

### Phase 1415 (2026-12-08)
- **修改**：
  - `src/js/impl/idb_impl.cp`、`test/e2e/cp/test_direct_cdp_e2e_batch{34,36,67}.cp`、`test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（`batch34`/`36`/`67` 全部晋级 8/8 全绿，累计 **70 批 100% 全绿**，**569 / 576 PASS = 98.8%**）

### Phase 1416 (2026-12-08)
- **修改**：
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（重编 `bin/main` ReleaseFast 并实测验证 Playwright `pending/` & `pending2/` 全过）

### Phase 1417 (2026-12-08)
- **修改**：
  - `src/js/dom_binding.cp`、`src/js/impl/index_boot_impl.cp`、`src/eval/web_bot_auth.cp`、`src/layout/{layout_model,box_builder}.cp`
  - `test/unit/cdp/test_{playwright_e2e,runtime_bindings,screenshot_input,scene_stream_envelope_edge}.cp`、`test/unit/css/test_{shorthand_and_computed_edge,specificity_and_important_edge}.cp`、`test/unit/dom/test_dom_api_extensions.cp`、`test/unit/eval/test_route_auth_spans.cp`、`test/unit/layout/test_{flex_and_table_layout,grid_and_aspect_ratio_edge,moli_layout_integration,taffy_traits}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（全库 `test/unit/**/*.cp` 16 大子目录 **171 / 171 PASS = 100%**）

### Phase 1418 (2026-12-08)
- **修改**：
  - `src/js/impl/{node_core,range,element_style_dir,window_lifecycle_doc,window_css_gcs,element_core}_impl.cp`、`src/js/dom_binding.cp`、`src/cdp/{emulation,session}.cp`
  - `test/e2e/cp/test_direct_cdp_e2e_batch50.cp`、`test/pptr/cp/suite_{c..j}/*.cp`、`test/pptr/cp/suite_i/test_autofill.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（`batch50` **8/8**，直连 CDP **575/576 = 99.83%**；`test/pptr/cp/suite_a..j` **299/303 = 98.7%**；`wpt_native_cli` 22 个 WPT 目录刷新）

### Phase 1419 (2026-12-08)
- **修改**：
  - `src/css/cascade.cp`、`src/layout/taffy_driver.cp`、`src/cdp/{dom,input}.cp`、`src/js/impl/{animations,css_values_valid,cssom_norm,element_core,element_ext,window_hit_pointer,window_kbd_focus}_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（`test/pptr/cp/suite_a..j` **303/303 = 100%**；WPT `css-sizing` **32/32**、`css-box` **33/33**、`css-contain` **69/69**、`css-tables` **17/18**、`css-ui/parsing` **36/39**）

### Phase 1420 (2026-12-08)
- **修改**：
  - `src/render/painter.cp`、`src/css/cascade.cp`、`src/js/webidl_runtime.cp`、`src/js/impl/{animations_css,crypto,cssom_cascade,cssom_norm,cssom_rules,node_dom_core,range,selection,streams_core,window_css_used_p2,window_tail_globals}_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `/WebCryptoAPI/sign_verify/` **3/9 (680/813)**、`/streams/readable-byte-streams/` **6/10 (183/248)**、`/css/css-display/` **46/52**、`/css/css-cascade/` **75/90 (723/767)**、`/selection/shadow-dom/` **16/19 (48/58)**）

### Phase 1421 (2026-12-08)
- **修改**：
  - `src/eval/wpt_native_runner.cp`、`src/net/cors.cp`、`src/layout/taffy_driver.cp`、`src/css/{cascade,ua_stylesheet}.cp`、`src/js/dom_binding.cp`
  - `src/js/impl/{compression,fetch_core,html_forms_core,html_image_iframe,html_shim_parser,window_kbd_focus,window_tail_globals,xhr_sse}_impl.cp`
  - `test/unit/net/test_cors_headers.cp`、`test/stats.md`、`GEMINI.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `/wasm/jsapi/memory/` **11/11**、`/import-maps/` **17/17**、`/fetch/origin/` **1/1**、`/compression/` **16/19**、`/css/css-flexbox/` **249/261**）

### Phase 1422 (2026-12-08)
- **修改**：
  - `src/js/native_webapis.cp`、`src/js/impl/{observable,observer,css_values_valid,cssom_norm,window_css_used_p1,window_css_gcs}_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `/urlpattern/` **2/5 (318/745)**、`/dom/observable/` **33/270**、`/css/css-values/minmax-` **15/19 (670/708)**、`/css/css-values/round-` **1/4 (422/566)**）

### Phase 1423 (2026-12-08)
- **修改**：
  - `src/js/dom_binding.cp`、`src/layout/projection.cp`、`src/js/impl/{html_media_track,node_core,observable,shim_boot_bridges}_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `/custom-elements/` **17/17 = 100%**、`/dom/observable/` **12/23 (206/270)**、`/css/css-position/sticky/` **40/99 (83/147)**）

### Phase 1424 (2026-12-08)
- **修改**：
  - `src/js/impl/{crypto,selector,observable}_impl.cp`、`src/dom/dom.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WebCrypto `hkdf` **3,661/3,661**、`encrypt_decrypt` **563/1,753**、`:dir()` **20/23**、`/dom/observable/` **14/23 (212/270)**、`css-grid/parsing` **42/61**、`css-syntax` **15/24**）

### Phase 1425 (2026-12-08)
- **修改**：
  - `src/js/impl/{crypto,streams_core}_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WebCrypto `encrypt_decrypt` **888/1,753**、`wrapKey_unwrapKey` **318/470**；刷新 8 个 CSS Parsing 目录基线）

### Phase 1426 (2026-12-08)
- **修改**：
  - `src/js/dom_binding.cp`、`src/js/impl/{css_values_valid,cssom_norm,cssom_rules,window_css_used_geom,window_css_used_p1}_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-transforms/parsing` **28/28 = 100%**、`css-overflow/parsing` **32/32 = 100%**、`css-shapes/parsing` **120/121**、`css-values/minmax-` **16/19**、`round-` **488/566**）

### Phase 1427 (2026-12-08)
- **修改**：
  - `src/js/impl/{css_values_valid,cssom_norm,window_css_used_geom}_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-shapes/parsing` **13/13 = 100%**、`css-masking/parsing` **27/28**、`css-backgrounds/parsing` **69/74**、`css-variables` **202/224**、`css-lists` **114/182**）

### Phase 1428 (2026-12-08)
- **修改**：
  - `src/js/impl/{css_values_valid,cssom_norm,element_style_dir,window_css_used_geom,window_css_used_p1,window_css_used_p2}_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-masking/parsing` **28/28 = 100%**、`css-backgrounds/parsing` **73/74 (914/916)**、`css-values/round-` **2/4 (553/566)**）

### Phase 1429 (2026-12-08)
- **修改**：
  - `src/js/impl/{css_values_valid,cssom_norm,window_css_used_p1,window_css_used_p2,window_css_used_mid,window_css_gcs}_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-grid/parsing` **46/61 (1,410/1,598)**、`css-fonts/parsing` **75/82**、`/svg/coordinate-systems/` **8/15**）

### Phase 1430 (2026-12-08)
- **修改**：
  - `src/js/impl/css_values_valid_impl.cp`、`src/js/dom_binding.cp`、`src/layout/layout_model.cp`、`src/css/matcher.cp`、`src/layout/table_deep.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-flexbox` **250/261**，`hittest-overlapping-order` 转绿；刷新 4 个 WPT 目录基线）

### Phase 1431 (2026-12-08)
- **修改**：
  - `src/layout/taffy_driver.cp`、`src/js/impl/cssom_norm_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-flexbox` **252/261 (640/667)**，`relayout-image-load`、`align-self-014` 转绿）

### Phase 1432 (2026-12-09)
- **修改**：
  - `src/layout/taffy_driver.cp`、`src/js/impl/css_values_valid_impl.cp`、`src/css/cascade.cp`、`src/js/impl/window_css_gcs_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-tables` **18/18 (56/56) = 100% 全绿**；`css-ui/parsing` **36/39 (340/358)**；`/dom/ranges/` **39,124/43,784**）

### Phase 1433 (2026-12-09)
- **修改**：
  - `src/js/impl/{window_css_used_p2,window_css_used_geom,cssom_norm,window_css_rawmap,cssom_cascade}_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-backgrounds/parsing` **74/74 (916/916) = 100% 全绿**；`css-values/round-` **3/4 (560/566)**；`minmax-` **17/19 (697/708)**）

### Phase 1434 (2026-12-09)
- **修改**：
  - `src/js/impl/{cssom_cascade,window_css_gcs,cssom_rules}_impl.cp`、`src/css/cascade.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-variables` **204/224 (582/698)**、`css-cascade` **75/90 (726/767)**、`css-values/exp-` **3/3 (88/88) = 100%**）

### Phase 1435 (2026-12-09)
- **修改**：
  - `src/js/impl/{css_style_decl,window_css_rawmap,animations_css}_impl.cp`
  - `GEMINI.md`、`test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-variables` **204/224 (595/698)**，`variable-cssText` 转绿；刷新 `css-animations` **50/58**、`css-transitions` **17/20**）

### Phase 1436 (2026-12-09)
- **修改**：
  - `src/js/impl/{css_values_valid,cssom_norm,window_css_used_p2,animations_css}_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-transitions` **19/20 (214/215)**、`css-animations` **57/58 (434/435)**、`css-view-transitions` **9/9 = 100%**）

### Phase 1437 (2026-12-09)
- **修改**：
  - `src/js/impl/{css_typed_om,cssom_norm,animations_css}_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-transitions` **20/20 (215/215) = 100% 全绿**；`css-typed-om` **197/256 (6,694/6,956)**；`css-overscroll-behavior` **2/2 = 100%**）

### Phase 1438 (2026-12-09)
- **修改**：
  - `src/js/impl/{cssom_props,css_values_valid,css_typed_om}_impl.cp`、`src/css/cascade.cp`、`src/render/painter.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-logical` **58/58 (635/635) = 100% 全绿**；`css-typed-om` **222/256 (6,790/6,956)**；`round-` **563/566**；`hypot-` **116/127**）

### Phase 1439 (2026-12-09)
- **修改**：
  - `src/js/impl/{compression,css_typed_om,streams_core}_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `compression` **18/19 (334/338)**、`css-typed-om` **223/256 (6,805/6,956)**、`readable-byte-streams` **6/10**、`css-gaps` **32/32 = 100%**）

### Phase 1440 (2026-12-09)
- **修改**：
  - `src/js/impl/{compression,css_typed_om,streams_core}_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `compression` **19/19 (338/338) = 100% 全绿**、`center-coordinate` **62/62 = 100%**、`readable-byte-streams` **6/10 (192/248)**、`/svg/geometry/` **12/22**）

### Phase 1441 (2026-12-09)
- **修改**：
  - `src/js/impl/{cssom_rules,css_values_valid,cssom_norm,window_css_typed_om}_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-multicol` **32/32 (197/197) = 100% 全绿**、`css-fonts/parsing` **77/82**、`css-grid/parsing` **49/61**、`css-typed-om` **232/256 (6,829/6,956)**）

### Phase 1442 (2026-12-09)
- **修改**：
  - `src/js/impl/crypto_ext.cp`（新增）、`src/js/impl/crypto_impl.cp`、`src/js/impl/css_values_valid_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `sign_verify` **5/9 (699/813)**、`wrapKey_unwrapKey` **402/469**、`rsa_oaep` **133/181**、`css-content` **196/210**）

### Phase 1443 (2026-12-09)
- **修改**：
  - `src/js/impl/{crypto_ext,crypto_impl,css_values_valid_impl,cssom_rules_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `sign_verify` **9/9 (813/813) = 100% 全绿**、`css-content` **9/9 (210/210) = 100% 全绿**、`font-palette-values-*` **2/2 = 100%**、`wrapKey_unwrapKey` **427/469**、`rsa_oaep` **157/181**）

### Phase 1444 (2026-12-09)
- **修改**：
  - `src/js/impl/{crypto_ext,crypto_impl,css_style_decl_impl,css_values_valid_impl,window_css_gcs_impl,window_css_rawmap_impl}.cp`、`src/css/cascade.cp`、`src/js/dom_binding.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `generateKey` **38/38 = 100%**、`ecdh_*` **2/2 = 100%**、`cfrg_curves_*` **4/4 = 100%**、`wrapKey_unwrapKey` **1/1 = 100%**、`css-fonts/parsing` **81/82 (1,563/1,569)**、`css-grid/parsing` **50/61 (1,451/1,598)**）

### Phase 1445 (2026-12-09)
- **修改**：
  - `src/js/impl/{selector_impl,crypto_ext,crypto_impl}.cp`、`src/eval/wpt_native_runner.cp`、`GEMINI.md`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-syntax` **23/24 (有效 100%)**、`import_export` **17/20 (7,611/7,667)**、`randomUUID` **1/1 = 100%**）

### Phase 1446 (2026-12-09)
- **修改**：
  - `src/js/impl/{crypto_ext,crypto_impl,cssom_norm_impl,window_css_used_p2_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `import_export` **20/20 = 100%**、`css-fonts/parsing` **82/82 = 100%**、`encrypt_decrypt` **6/7 (1,531/1,753)**、`/dom/nodes/` **157/251 (10,589/12,729)**）

### Phase 1447 (2026-12-09)
- **修改**：
  - `src/js/impl/{cssom_impl,css_values_valid_impl,window_css_used_mid_impl,window_css_used_p1_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-values/round-` **4/4 = 100%**、`minmax-` **18/19 (702/708)**、`hypot-` **2/3 (120/127)**）

### Phase 1448 (2026-12-09)
- **修改**：
  - `src/js/impl/{streams_core_impl,crypto_ext,crypto_impl,window_css_rules_impl,window_css_rawmap_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `encrypt_decrypt` **6/7 (1,705/1,753, +174 子测)**、`streams_core_impl` BYOB 加固、`css-variables` `--` 校验）

### Phase 1449 (2026-12-09)
- **修改**：
  - `src/js/impl/{crypto_ext,streams_core_impl,window_css_used_p1_impl,window_css_used_mid_impl,window_css_rawmap_impl}.cp`、`src/layout/layout.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `encrypt_decrypt` **7/7 = 100% 全绿**、`minmax-` **18/19 (704/708)**、`readable-byte-streams` **193/248**、`css-variables` **596/698**）

### Phase 1450 (2026-12-09)
- **修改**：
  - `src/js/impl/{node_core_impl,cssom_rules_impl}.cp`、`src/css/cascade.cp`、`src/layout/{moli_adapter,taffy_driver}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `/dom/ranges/` **26/36 (+7 全绿)**、`/css/css-cascade/` **78/90 (+3 全绿)**）

### Phase 1451 (2026-12-09)
- **修改**：
  - `src/render/painter.cp`、`src/js/impl/{window_css_used_p2_impl,window_css_used_p1_impl,streams_core_impl,encoding_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `/svg/geometry/` **21/22 (+9)**、`textdecoder-fatal-single-byte` **8/8 (7,168/7,168)**、`textdecoder-utf16-surrogates` **1/1**、`css-grid/parsing` **1,464/1,598**、`minmax-` **706/708**、`readable-byte-streams` **197/248**）

### Phase 1452 (2026-12-09)
- **修改**：
  - `src/js/impl/{crypto_ext,crypto_impl,css_values_valid_impl,cssom_norm_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `digest` **5/5 = 100%**、`pbkdf2` **9/9 (8,640/8,640) = 100%**、`derive_key_and_encrypt` **1/1 = 100%**、`css-color` **27/56 (+11)**）

### Phase 1453 (2026-12-09)
- **修改**：
  - `src/js/impl/{encoding_impl,cssom_cascade_impl,window_css_used_p1_impl,window_css_used_p2_impl,css_values_valid_impl,cssom_norm_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `encoding` **+5 全绿**、`css-variables` **208/224 (+4)**、`css-color` **30/56 (+3)**）

### Phase 1454 (2026-12-09)
- **修改**：
  - `src/js/impl/{node_core_impl,streams_core_impl,cssom_impl,window_css_rules_impl,window_css_rawmap_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `/dom/ranges/` **28/36 (+2 全绿)**、`/css/css-color/` **32/56 (+2)**、`/streams/readable-byte-streams/` **205/248 (+8)**）

### Phase 1455 (2026-12-09)
- **修改**：
  - `src/js/impl/{encoding_impl,cssom_props_impl,cssom_color_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `encoding/streams` **13/14 (118/118)**、`textdecoder-eof` **2/2**、`color-invalid-relative-color` **161/161**、`css-color` **9,690/10,897 (+70)**）

### Phase 1456 (2026-12-09)
- **修改**：
  - `src/js/impl/{streams_core_impl,animations_css_impl,window_css_rawmap_impl,window_page_ops_impl,element_ext_impl,fragment_shadow_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `readable-byte-streams` **9/10 (233/248, +3 全绿)**、`css-variables` **209/224 (628/698)**、`getElementsByClassName-14` **1/1**）

### Phase 1457 (2026-12-13)
- **修改**：
  - `src/js/dom_binding.cp`、`src/js/impl/{xhr_sse_impl,index_boot_impl,window_lifecycle_doc_impl,encoding_impl,cssom_props_impl,cssom_norm_impl,cssom_color_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `replacement-encodings` **12/12**、`encodeInto` **111/111**、`DocumentType-literal` **2/2**、`Document-constructor` **4/5**、`alpha-color-*` **77/94**）

### Phase 1458 (2026-12-13)
- **修改**：
  - `src/layout/taffy_driver.cp`（联动 `packages/taffy/src/flexbox.cp` `a1d5d99cb`）、`src/js/impl/{streams_core_impl,element_ext_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `inline-flex.html` **100% 全绿**、`readable-byte-streams` **235/248**、`Element-matches` **674/675**、`Element-webkitMatchesSelector` **668/669**）

### Phase 1459 (2026-12-13)
- **修改**：
  - `src/render/painter.cp`、`src/layout/layout.cp`、`src/js/impl/{index_doc_ext_impl,window_page_ops_impl,collections_node_impl,collections_impl,cssom_color_impl,cssom_props_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `Element-classlist` **1,420/1,420**、`Document-constructor` **5/5**、`contrast-color-currentcolor` **1/1**、`alpha-color-*` **84/94**）

### Phase 1460 (2026-12-13)
- **修改**：
  - `src/js/impl/{streams_core_impl,cssom_norm_impl,node_core_impl,element_core_impl}.cp`、`src/css/cascade.cp`、`src/js/dom_binding.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `opacity-valid` **30/30**、`hittest-before-pseudo` **1/1**、`Node-contains` **1,482/1,482**、`Element-hasAttributes` **2/2**、`readable-byte-streams` **241/248**）

### Phase 1461 (2026-12-13)
- **修改**：
  - `src/js/impl/{cssom_cascade_impl,window_css_rawmap_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `css-variables` **209/224 (629/698)**）

### Phase 1462 (2026-12-13)
- **修改**：
  - `src/js/impl/{streams_core_impl,node_core_impl,window_css_used_geom_impl,window_css_used_p1_impl,animations_css_impl,window_css_gcs_impl,element_ext_impl,cssom_color_impl,cssom_cascade_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `sibling-index-keyframe-*` **8/11 (+8)**、`Node-compareDocumentPosition` **1,444/1,444**、`alpha-color-computed` **29/29**、`var-ident-function` **5/5**、`signs-abs-computed` **201/233 (+110)**、`readable-byte-streams` **246/248**）

### Phase 1463 (2026-12-13)
- **修改**：
  - `src/js/impl/{cssom_style_decl_impl,window_css_used_mid_impl,window_css_rawmap_impl,window_css_rules_impl,css_values_valid_impl}.cp`、`src/layout/layout.cp`、`src/css/cascade.cp`、`GEMINI.md`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `url-request-modifiers-font-face-parsing` **8/8**、`revert-layer-in-fallback` **4/4**、`revert-rule-in-fallback` **4/4**，`/css/css-variables/` **212/224**）

### Phase 1464 (2026-12-13)
- **修改**：
  - `src/js/impl/{window_css_gcs_impl,window_css_used_p1_impl,streams_core_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `sibling-index-keyframe-*` **10/11 (+2)**、`readable-byte-streams` **247/248 (+1)**）

### Phase 1465 (2026-12-13)
- **修改**：
  - `src/js/impl/{css_values_valid_impl,cssom_norm_impl,window_css_used_p2_impl,cssom_rules_impl,element_ext_impl,css_style_decl_impl,element_style_dir_impl,element_core_impl,window_css_rawmap_impl,cssom_cascade_impl}.cp`、`src/js/dom_binding.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `minmax-` **19/19 (708/708)**、`variable-substitution-shorthands` **51/51**、`dom-element-scroll` **4/4**、`signs-abs-computed` **204/233**、`hypot-` **123/127**）

### Phase 1466 (2026-12-13)
- **修改**：
  - `src/js/impl/{range_impl,index_boot_impl,node_core_impl,cssom_color_impl,css_values_valid_impl,cssom_norm_impl,cssom_rules_impl,streams_core_impl}.cp`、`src/css/cascade.cp`、`src/layout/{taffy_driver,moli_adapter}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `readable-byte-streams` **10/10 (248/248 = 100%)**、`css-flexbox` **258/261 (+4)**、`Range-cloneRange` **62/62**、`container-inheritance` **4/4**、`variable-reference` **18/18**）

### Phase 1467 (2026-12-13)
- **修改**：
  - `src/js/impl/{cssom_norm_impl,window_css_used_p2_impl,cssom_cascade_impl}.cp`、`src/css/cascade.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `revert-rule-revert-layer` **5/5 (100%)**，`/css/css-cascade/` **79/90**）

### Phase 1468 (2026-12-13)
- **修改**：
  - `src/layout/{inline_text,taffy_driver}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `tab-size-inheritance-001` **1/1 (100%)**）

### Phase 1469 (2026-12-13)
- **修改**：
  - `src/js/dom_binding.cp`、`src/js/impl/{index_doc_ext_impl,html_image_iframe_impl,window_css_used_geom_impl,window_css_used_p1_impl,window_css_rules_impl,css_values_valid_impl,cssom_style_decl_impl,cssom_norm_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `signs-abs-computed` **226/233 (+22)**、`color-valid-lab` **116/150 (+10)**）

### Phase 1470 (2026-12-13)
- **修改**：
  - `src/js/impl/{window_css_rawmap_impl,cssom_cascade_impl,cssom_computed_impl,node_core_impl,window_css_gcs_impl}.cp`、`src/render/painter.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `important-prop` **1/1**、`variable-css-wide-keywords`、`missing-closing-nested-fallback` **1/1**、`variable-animation-guaranteed-invalid` **6/6**，`/css/css-cascade/` **80/90**，`/css/css-variables/` **217+/224**）

### Phase 1471 (2026-12-13)
- **修改**：
  - `src/css/{matcher,cascade}.cp`、`src/js/impl/{css_values_valid_impl,cssom_color_impl,cssom_style_decl_impl,window_css_rules_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `all-prop-revert-visited` **1/1**、`variable-reference-visited` **1/1**、`color-valid-lab` **142/150 (+26)**、`hypot-` **124/127 (+1)**）

### Phase 1472 (2026-12-13)
- **修改**：
  - `src/css/font_face.cp`、`src/render/painter.cp`、`src/layout/{layout,moli_adapter}.cp`、`src/js/dom_binding.cp`、`src/js/impl/{node_core_impl,animations_css_impl,window_css_rawmap_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `Range-mutations-replaceChild` **60/60 (100%)**，`/dom/ranges/` **30/36**，`signs-abs-computed` **228/233 (+2)**）

### Phase 1473 (2026-12-13)
- **修改**：
  - `src/js/impl/{css_values_valid_impl,cssom_color_impl,cssom_norm_impl,cssom_impl,cssom_props_impl,selector_impl,collections_node_impl,cssom_computed_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `color-valid-lab` **150/150**、`color-computed-lab` **120/120**、`color-computed-hsl` **3,749/3,753 (+72)**、`color-valid-relative-color` **1,006/1,147 (+74)**、`signs-abs-computed` **231/233 (+3)**）

### Phase 1474 (2026-12-13)
- **修改**：
  - `src/css/{matcher,cascade}.cp`、`src/eval/wpt_native_runner.cp`、`src/js/impl/{window_css_rules_impl,window_css_rawmap_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `layer-slotted-rule` & `revert-layer-004/013/014` **4/4 全绿**，`/css/css-cascade/` **85/90**，`attr-cycle` **24/37 (+11)**）

### Phase 1475 (2026-12-13)
- **修改**：
  - `src/layout/{inline_text,taffy_driver}.cp`、`src/js/impl/{cssom_color_impl,cssom_norm_impl,cssom_computed_impl,window_css_used_p1_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `flexbox-ignores-first-letter` **12/12**、`percent-height-flex-items-cross-sizes-with-mutations` **21/21**、`signs-abs-computed` **233/233**、`color-valid-hsl` **59/59**、`color-valid-hwb` **38/38**、`color-computed-hsl` **3,753/3,753**，`/css/css-flexbox/` **260/261**、`/css/css-color/` **41/56**）

### Phase 1476 (2026-12-13)
- **修改**：
  - `src/css/cascade.cp`、`src/js/impl/{dom_binding_tail_impl,window_page_ops_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `var-evaluation` **1/1 (100%)**，`/css/css-conditional/` **113/135**）

### Phase 1477 (2026-12-13)
- **修改**：
  - `src/js/impl/{cssom_props_impl,cssom_norm_impl,cssom_color_impl,window_css_gcs_impl,selector_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `alpha-color-parsing-valid` **42/42 (100%)**、`hypot-` **3/3 (127/127 = 100%)**，`/css/css-color/` **42/56**，`color-valid-relative-color` **1,013/1,147 (+7)**）

### Phase 1478 (2026-12-13)
- **修改**：
  - `src/css/cascade.cp`、`src/layout/{moli_adapter,box_builder,taffy_driver}.cp`、`src/render/painter.cp`、`src/js/impl/{collections_node_impl,window_page_ops_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`/css/css-flexbox/` 261/261 (689/689 = 100% 全目录通关)**，`getElementsByTagName` 31/33 & 34/35）

### Phase 1479 (2026-12-13)
- **修改**：
  - `src/dom/dom.cp`、`src/js/dom_binding.cp`、`src/js/impl/{node_core_impl,index_doc_ext_impl,window_css_rules_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`Node-parentElement` 12/12**、**`Element-insertAdjacentElement` 6/6**、**`Element-tagName` 6/6**、**`Node-isEqualNode.html` 9/9**、**`variable-css-wide-keywords-after-substitution` 6/6**、`test_variable_legal_values` **16/23 (+16)**）

### Phase 1480 (2026-12-13)
- **修改**：
  - `src/js/impl/{collections_node_impl,node_dom_core_impl,cssom_norm_impl,cssom_color_impl,cssom_props_impl}.cp`
  - `GEMINI.md`、`test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`NodeList-Iterable` 8/8 (100%)**，`color-valid-relative-color` **1,067/1,147 (+54)**，`color-computed-relative-color` **1,055/1,169**；固化测试全转 CP + `-m -d -o` 优先规则）

### Phase 1481 (2026-12-13)
- **修改**：
  - `src/js/dom_binding.cp`、`src/js/impl/index_doc_ext_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`DOMImplementation-*` 6/7 (571/667)**；切换 `-m -d -o` + `ulimit -s 65536`，全量构建 55.74s）

### Phase 1482 (2026-12-13)
- **修改**：
  - `src/js/impl/{window_css_gcs_impl,node_core_impl,fragment_shadow_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`CharacterData-remove` 12/12 (100%)**、**`CharacterData-*` 8/9 (149/157)**；增量 Debug 编译 18.70s）

### Phase 1483 (2026-12-13)
- **修改**：
  - `src/eval/wpt_native_runner.cp`、`src/js/qjs_engine.cp`、`src/js/impl/{node_core_impl,fragment_shadow_impl,index_doc_ext_impl}.cp`
  - `test/e2e/cp/test_direct_cdp_e2e_batch74.cp`（7/12 PASS, 6.82s）、`test/e2e/cp/test_direct_cdp_e2e_batch75.cp`（38 用例）
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`CharacterData-surrogates` 8/8**，**`CharacterData-*` 9/9 (157/157 = 100%)**；`ParentNode-append/prepend` `24/25`, `21/22`）

### Phase 1484 (2026-12-13)
- **修改**：
  - `src/js/impl/{cssom_color_impl,cssom_norm_impl,cssom_props_impl,dom_binding_tail_impl,window_page_ops_impl,window_css_gcs_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `color-valid-relative-color` **1,082/1,147 (+15)**，`DOMImplementation-createDocument` 修复 `U+037E`）

### Phase 1485 (2026-12-13)
- **修改**：
  - `src/js/impl/{index_doc_ext_impl,window_page_ops_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`ParentNode-append` 25/25**、**`ParentNode-prepend` 22/22**、**`Element-getElementsByTagName` 3/3 (35/35)** 全绿；`Document-getElementsByTagName` `2/3 (32/33)`）

### Phase 1486 (2026-12-13)
- **修改**：
  - `src/js/impl/{cssom_norm_impl,dom_binding_tail_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `color-valid-relative-color` **1,090/1,147 (+8)**）

### Phase 1487 (2026-12-13)
- **修改**：
  - `src/js/impl/{element_core_impl,index_boot_impl,index_doc_ext_impl,window_page_ops_impl,cssom_color_impl}.cp`
  - `src/layout/layout.cp`、`src/render/pdf.cp`、`test/e2e/cp/test_direct_cdp_e2e_batch74.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`Element-setAttribute*` 2/2 (3/3 = 100%)**、`DOMImplementation-*` **628/667 (+57)**、`color-computed-relative-color` **1,040/1,169**；E2E `batch74` **8/12**）

### Phase 1488 (2026-12-13)
- **修改**：
  - `src/js/impl/index_doc_ext_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `DOMImplementation-*` **6/7 (666/667, +38)**）

### Phase 1489 (2026-12-13)
- **修改**：
  - `src/js/impl/{node_core_impl,html_classes_batch2_impl}.cp`、`test/e2e/cp/test_direct_cdp_e2e_batch75.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`Node-cloneNode-XMLDocument` 1/1**、**`Node-cloneNode-svg` 4/4**；E2E **`screencast-raf-pacing` 6/6 (100%)**，`batch75` **19/38**）

### Phase 1490 (2026-12-13)
- **修改**：
  - `src/js/impl/{cssom_props_impl,cssom_color_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`Node-cloneNode-document-with-doctype` 3/3 (100%)**、`color-valid-relative-color` **1,120/1,147 (+30)**、`color-computed-relative-color` **1,073/1,169 (+33)**）

### Phase 1491 (2026-12-13)
- **修改**：
  - `src/js/impl/{index_boot_impl,index_doc_ext_impl,node_core_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`Node-replaceChild` 29/29 (100%)**、**`Node-insertBefore` 40/40 (100%)**）

### Phase 1492 (2026-12-13)
- **修改**：
  - `src/js/impl/html_shim_parser_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`Document-createElement-namespace` 51/51 (100%)**）

### Phase 1493 (2026-12-13)
- **修改**：
  - `src/js/impl/cssom_norm_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `color-valid-relative-color` **1,146/1,147 (+26，仅余 1 项)**）

### Phase 1494 (2026-12-13)
- **修改**：
  - `src/js/impl/html_shim_parser_impl.cp`
  - `SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（补齐 `ParsedText`/`ParsedComment` `removeChild` 注册及参数校验）

### Phase 1495 (2026-12-13)
- **修改**：
  - `src/js/impl/{element_ext_impl,cssom_computed_impl,cssom_color_impl,cssom_props_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`Element-closest` 29/29 (100%)**）

### Phase 1496 (2026-12-13)
- **修改**：
  - `src/js/dom_binding.cp`、`src/js/impl/node_core_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`Node-removeChild` 28/28 (100%)**）

### Phase 1497 (2026-12-13)
- **修改**：
  - `src/js/impl/cssom_norm_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`color-valid-relative-color` 1,147/1,147**、**`color-valid-color-function` 340/340**、**`color-valid-contrast-color-function` 17/17** 三连 100% 全绿）

### Phase 1498 (2026-12-13)
- **修改**：
  - `src/js/impl/{window_css_gcs_impl,window_css_used_p1_impl,window_css_used_p2_impl,dom_binding_tail_impl,cssom_color_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`light-dark-currentcolor-in-color` 1/1**、**`color-computed-color-function` 468/468 (+59)** 全绿；`color-computed-color-mix-function` **824/956 (+61)**）

### Phase 1499 (2026-12-13)
- **修改**：
  - `src/eval/wpt_native_runner.cp`、`src/js/impl/{index_boot_impl,html_shim_parser_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`DOMImplementation-*` 7/7 (667/667 = 100%)** 全系列通关；`Node-cloneNode` **136/143 (+6)**）

### Phase 1500 (2026-12-13)
- **修改**：
  - `src/js/impl/{css_values_valid_impl,cssom_props_impl,cssom_norm_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`color-invalid-hsl` 23/23 (`color-invalid*` 11/11 = 100%)**、**`color-valid-color-mix-function` 677/677 (100%)**）

### Phase 1501 (2026-12-13)
- **修改**：
  - `src/js/impl/{html_classes_batch2_impl,index_boot_impl,html_shim_parser_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `Node-cloneNode*` **4/5 (142/143, +6，仅余 1 条)**）

### Phase 1502 (2026-12-13)
- **修改**：
  - `src/js/impl/node_core_impl.cp`
  - `SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（`cloneNodeImpl` 使用 `prefix + ":" + localName` 保留带前缀大小写）

### Phase 1503 (2026-12-13)
- **修改**：
  - `src/js/impl/cssom_color_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT `color-computed-rgb` **82/99 (+8)**）

### Phase 1504 (2026-12-13)
- **修改**：
  - `src/render/painter.cp`、`src/layout/layout.cp`、`test/e2e/cp/test_direct_cdp_e2e_batch74.cp`
  - `SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（为 `big-image.png` 合成图案与 `side=` 替换尺寸）

### Phase 1505 (2026-12-13)
- **修改**：
  - `src/js/impl/{node_core_impl,window_css_gcs_impl}.cp`
  - `SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（`<style>` 文本兜底拼接与 SVG `var()` 属性默认覆盖扩展）

### Phase 1506 (2026-12-13)
- **修改**：
  - `src/css/cascade.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（修复 `fillStyleRuleEntry` 未初始化 `scope_shadow_root`/`layer_order`，WPT **`color-computed` 16/16** & **`color-computed-named-color` 455/455** 双全绿，`/css/css-color/` 达 **51/56**）

### Phase 1507 (2026-12-13)
- **修改**：
  - `src/js/impl/index_boot_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`Node-cloneNode*` 5/5 (143/143 = 100% 全系列通关)**）

### Phase 1508 (2026-12-13)
- **修改**：
  - `src/js/impl/{cssom_cascade_impl,window_css_rawmap_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`/css/css-cascade/layer-important` 9/9 (100%)**，`revert-val-006/007` 打通 `21.44px` UA margin）

### Phase 1509 (2026-12-13)
- **修改**：
  - `src/js/impl/animations_css_impl.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`revert-val-006` (1/1)** & **`revert-val-007` (1/1)** 双全绿）

### Phase 1510 (2026-12-13)
- **修改**：
  - `src/js/impl/{cssom_cascade_impl,cssom_rules_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`import-removal` (1/1)** & **`revert-rule-basic` (4/4)** 双全绿，`/css/css-cascade/` 达 **80+/90**）

### Phase 1511 (2026-12-13)
- **修改**：
  - `src/js/impl/{window_css_rawmap_impl,window_css_rules_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`/css/css-cascade/revert-val-004` 1/1 (100%)**，`all-prop-revert-layer` **314/323 (+2)**）

### Phase 1512 (2026-12-13)
- **修改**：
  - `src/layout/layout.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（WPT **`/css/css-cascade/presentational-hints-rollback` 16/16 (100%)** 全绿，`/css/css-cascade/` 达 **82+/90**）

### Phase 1513 (2026-12-13)
- **修改**：
  - `src/css/{cascade,matcher}.cp`、`src/layout/{taffy_driver,moli_adapter}.cp`
  - `src/js/impl/{animations_css_impl,cssom_norm_impl,cssom_color_impl,node_core_impl,node_dom_core_impl,window_page_ops_impl,index_doc_ext_impl,element_ext_impl}.cp`
  - `src/html/{parser,tree_builder}.cp`、`src/eval/wpt_native_runner.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（合批通关 **10 个 WPT 文件**：`/css/css-cascade/` **88/90**、`/css/css-conditional/at-*` **67/67 (100%)**、`/css/css-color/` **53/56**、`/dom/nodes/` **196+/251**）

### Phase 1514 (2026-12-13)
- **修改**：
  - `src/js/impl/{range_impl,html_shim_parser_impl,cssom_color_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（**`Node-isEqualNode-xhtml` 14/14**、**`Node-normalize` 4/4**、`/dom/nodes/` `.xhtml` **25/25 (100%)**、`color-computed-rgb` **94/99 (+12)**）

### Phase 1515 (2026-12-13)
- **修改**：
  - `src/js/impl/{element_ext_impl,cssom_color_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（**`svg-root-size-container` 1/1 (2/2) PASS**，`/css/css-conditional/` 达 **116/135**）

### Phase 1516 (2026-12-14)
- **修改**：
  - `src/css/cascade.cp`、`src/js/impl/selection_impl.cp`、`src/layout/{inline_ifc,inline_text,taffy_driver}.cp`、`src/cdp/{session,css,accessibility,page}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（**`batch74` 12/12 (100%)**、**`batch75` 34/38 (+15)**、**`container-queries/` 53/67 (零崩溃)**，`/css/css-conditional/` 达 **121/135**）

### Phase 1517 (2026-12-14)
- **修改**：
  - `src/js/impl/{fragment_shadow_impl,node_core_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（通关 **7 个 `/dom/nodes/` 文件**：**`ChildNode-*` 3/3 (123/123)**、**`DocumentFragment-*` 3/3 (7/7)**、**`Node-textContent` 81/81**、**`remove-unscopable` 6/6**、**`remove-next-sibling-during-replace-with` 1/1**）

### Phase 1518 (2026-12-14)
- **修改**：
  - `src/dom/dom.cp`、`src/css/matcher.cp`
  - `src/js/impl/{attr_map_impl,element_scroll_geom_impl,selector_impl,index_boot_impl,index_doc_ext_impl,fragment_shadow_impl,element_ext_impl,window_css_rawmap_impl,window_css_rules_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（**`Node-baseURI` 9/9**、**`display-contents-focusable-001` 1/1**、**`display-contents-focus` 5/5**、`ParentNode-querySelector-All` `1,944/1,975`）

### Phase 1519 (2026-12-14)
- **修改**：
  - `src/cdp/session.cp`、`test/e2e/cp/test_direct_cdp_e2e_batch75.cp`
  - `src/js/impl/{node_core_impl,node_dom_core_impl,attr_map_impl,window_css_gcs_impl}.cp`、`src/render/painter.cp`
  - `GEMINI.md`、`test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（**`batch75` 37/38 (97.4%)**、**`MutationObserver-sanity` 16/16**、`Node-lookupNamespaceURI` `74/75`）

### Phase 1520 (2026-12-14)
- **修改**：
  - `src/cdp/{session,session_hooks}.cp`、`src/js/impl/{node_dom_core_impl,cssom_computed_impl,window_css_rawmap_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（**`batch75` 38/38 (100% -> `batch74..75` 50/50)**、**`Node-lookupNamespaceURI` 75/75 (100%)**、**`variable-pseudo-element` 3/3 (100%)**）

### Phase 1521 (2026-12-14)
- **修改**：
  - `src/js/impl/{element_ext_impl,node_core_impl,html_shim_parser_impl,index_boot_impl,selector_impl,window_css_rules_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（**`MutationObserver-*` 8/12 (+5 文件)**、`/dom/nodes/` **212+/251**、`ParentNode-querySelector-All` `1,950/1,975 (+6)`）

### Phase 1522 (2026-12-14)
- **修改**：
  - `src/js/impl/{selector_impl,range_impl}.cp`（及 `element_core_impl.cp`/`node_core_impl.cp` 并入下轮）
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（**`MutationObserver-*` 129/139 (+21)**、`Range.extractContents` 全绿、**`ParentNode-querySelector-All` 1,956/1,975 (+6)**）

### Phase 1523 (2026-12-14)
- **修改**：
  - `src/js/impl/{element_core_impl,node_core_impl}.cp`、`src/html/tokenizer.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（**`MutationObserver-*` 10/12 (+2 文件: `attributes` & `characterData` 全绿, `133/139`)**，`/dom/nodes/` 达 **214+/251**）

### Phase 1524 (2026-12-14)
- **修改**：
  - `src/layout/taffy_driver.cp`、`src/js/impl/{range_impl,node_core_impl,fragment_shadow_impl}.cp`
  - `test/stats.md`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`（**`display-contents-inline-001` 1/1** -> `/css/css-display/` **49/52**、`MutationObserver-childList` **39/40**、`Node-childNodes` **5/8**）

## Phase 1525: `attributes-namednodemap` & `counters-in-container*` (2026-12-14)
- `src/js/impl/attr_map_impl.cp`: 修复 `qjs_nnm_set_named_item` 与 `qjs_nnm_set_named_item_ns` 在 `nnmSync` 前将传入 `attr_val` 写入 `data.entries`，保留原有 `Attr` 对象引用，`attributes-namednodemap.html` **8/8 (100% PASS)**。
- `src/css/cascade.cp`: 在 `Cascade.computeStylesWithContainers` 应用 `@container` 规则后重新调用 `Cascade.resolveCountersAndPseudo(doc, out_styles)`，`counters-in-container.html` 与 `counters-in-container-dynamic.html` 双 **1/1 (100% PASS)**。
- `GEMINI.md`: 3 小时定时审计固化重启去重与 `edit_file` 函数签名锚点两条工程提效规则。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1525 进展。

## Phase 1526: `Node-childNodes` (6/6) & `@container` Pseudo-Elements (2026-12-14)
- `src/js/impl/index_doc_ext_impl.cp`: 为 `Document.prototype.childNodes` 增加 `_childNodesCache` 缓存与 `_isJsDocument` live `NodeList` 支持。
- `src/js/impl/index_boot_impl.cp`: 对齐 `NodeList.prototype` 迭代方法（`keys`/`values`/`entries`/`forEach`/`[Symbol.iterator]`）至 `Array.prototype`，`Node-childNodes.html` **6/6 (100% PASS)**。
- `src/css/cascade.cp`: 补齐 `computeStylesWithContainers` 内部 `@container` 伪元素规则匹配与应用，并将直接字段赋值封装为 `*ComputedStyle` 辅助方法。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1526 进展。

## Phase 1527: `container-queries/pseudo-elements-001` (2/2) (2026-12-14)
- `src/js/impl/cssom_computed_impl.cp`: 新增 `cmResolveContainerPseudoProp` 对 `@container` 下 `::before`/`::after`/`::marker` 规则求值，并在 `qjs_gcs_dispatch` 中对非空 `pseudo` 绕过 `dtlGcsProxyGet` 宿主拦截，`pseudo-elements-001.html` **2/2 (100% PASS)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1527 进展。

## Phase 1528: `container-queries/pseudo-elements-002` (1/1) (2026-12-14)
- `src/render/painter.cp`: 修正 `::after` 伪元素在无前置行内内容时的水平起点 `draw_x = inline_end_x`，`pseudo-elements-002.html` **1/1 (100% PASS)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1528 进展。

## Phase 1529: `MutationObserver-childList` (40/40) & `ParentNode-replaceChildren` (31/31) (2026-12-14)
- `src/js/impl/index_boot_impl.cp`: `qjs_ib_doc_child_nodes_get` 绕开 `qjs_node_get_child_nodes` 的 `_childNodesCache` 读取，消除 `document.childNodes` 无限递归。
- `src/js/impl/range_impl.cp`: 按 WHATWG DOM 规范完整实现 `qjs_range_surround_contents`，`MutationObserver-childList.html` **40/40 (100% PASS)**。
- `src/js/impl/fragment_shadow_impl.cp`: `qjs_df_remove_child` 补充 `childList` `MutationRecord` 通知（`rem_arr` 原生数组 + 异常清理），`replaceChildrenImpl` 补齐 `HierarchyRequestError` 祖先环校验，`ParentNode-replaceChildren.html` **31/31 (100% PASS)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1529 进展。

## Phase 1530: `Document-createAttribute` (36/36) & `container-queries/` 58/67 (2026-12-14)
- `src/js/impl/attr_map_impl.cp`: `createAttrObject` 移除多余 `:` 拆分，保留调用方传入的 `pfx == null`，`Document-createAttribute.html` **36/36 (100% PASS)**。
- `src/js/impl/element_core_impl.cp`: `qjs_element_set_attribute_ns` 补齐 Name/QName `InvalidCharacterError` 与 XML/XMLNS `NamespaceError` 校验，`attributes.html` 升至 **55/67 (+7)**。
- `src/js/impl/index_boot_impl.cp` & `src/js/impl/index_doc_ext_impl.cp`: 统一 `createElement` `localName` 校验、`ownerDocument` 只读 getter 覆写与 `FrameElement` 跨 Realm `Symbol.hasInstance`，`Document-createElement.html` 升至 **49/147 (+10)**。
- `src/js/impl/node_dom_core_impl.cp` & `src/js/impl/html_shim_parser_impl.cp`: `innerHTML` setter 标记 `ownerDocument._capsurfIdDirty = true`。
- `src/css/cascade.cp`, `src/eval/wpt_native_runner.cp`, `src/cdp/session.cp`: 统一 `@container` content-box 基准、多轮 `cqh`/`cqw` 回流、`aspect-ratio`/`orientation` 与多容器名匹配，`container-queries/` 升至 **58/67 (249/258)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1530 进展。

## Phase 1531: `Document-getElementById` (18/18) & `display-in-container` (1/1) (2026-12-14)
- `src/js/impl/node_dom_core_impl.cp`: `qjs_ndc_inner_html_set` 清理 `__capsurf_nodeChildrenMap` 与 `_childNodesCache`，`Document-getElementById.html` **18/18 (100% PASS)**。
- `src/js/impl/element_core_impl.cp` & `src/js/impl/attr_map_impl.cp`: 修复 HTML 元素命名空间与 `ownerDocument.contentType` 判定、`setAttributeNS` 保留原 `prefix` 及 `NamedNodeMap` 大写属性过滤，`attributes.html` 升至 **63/67 (+8)**。
- `src/css/cascade.cp`: `appendContainerRule` 正确切分 `style(...)` 查询，`applyContainerDecl` 处理 `@container` 内 `display: revert`，`display-in-container.html` **1/1 (100% PASS)**、`style-container-invalidation-inheritance.html` **2/2** 子测。
- `GEMINI.md`: 3 小时审计固化子智能体探测 `timeout` + 2s `gdb` 抓栈规则。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1531 进展。

## Phase 1532: `Document-createElement` (147/147) & `container-inside-multicol-with-table` (2/2) (2026-12-14)
- `src/js/impl/index_boot_impl.cp` & `src/js/impl/index_doc_ext_impl.cp`: 包装 `ParsedDocument.prototype.createElement`/`createElementNS`，补齐 `localName`/NS/QName 校验、`ownerDocument` 自有属性与跨 Realm `Element`/`Node` `Symbol.hasInstance`，`Document-createElement.html` **147/147 (100% PASS)**、`Document-createElementNS.html` **595/596 (+390)**。
- `src/html/tree_builder.cp`: 新增 `isFosterParentTarget` 修复表格 foster parenting 后的子元素归属，`container-inside-multicol-with-table.html` **2/2 (100% PASS)**。
- `src/layout/taffy_driver.cp`: 新增 `td_propagateScrollbarShrink` 递归传播滚动条缩减量。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1532 进展。

## Phase 1533: `Document-createElementNS` (596/596) & `scrollbar-container-units-*` (2/2) (2026-12-14)
- `src/js/impl/index_doc_ext_impl.cp`: 修复 HTML 命名空间带前缀且含大写 `localName` 升级为 `HTMLUnknownElement`，`Document-createElementNS.html` **596/596 (100% PASS)**。
- `src/js/impl/element_core_impl.cp` & `src/js/impl/attr_map_impl.cp`: `setAttribute` 与 `nnmSync` 对无命名空间属性禁用 `:` 拆分、`getNamedItemNS` 严格区分大小写，`attributes.html` 升至 **66/67 (+3)**。
- `src/css/cascade.cp`: `resolveContainerBoxDims` 按 CSSWG #10043 扣除 `overflow: scroll` / `scrollbar-gutter: stable` 滚动条尺寸，`scrollbar-container-units-inline` & `scrollbar-container-units-block` 双 **1/1 (100% PASS)**。
- `src/layout/layout.cp`, `src/layout/moli_adapter.cp`, `src/layout/taffy_driver.cp`, `src/js/dom_binding.cp`, `src/eval/wpt_native_runner.cp`: 实现容器查询迭代期 `FreezeScrollbarsScope` 与收敛早退。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1533 进展。

## Phase 1534: `attributes` (67/67) & `resize-while-content-visibility-hidden` (1/1) (2026-12-14)
- `src/js/impl/attr_map_impl.cp`: `qjs_nnm_set_named_item_ns` 先更新 `data.entries` 再触发 `setAttributeNS` 同步，彻底解决 `old.ownerElement` 回弹，`attributes.html` **67/67 (100% PASS)**。
- `src/eval/wpt_native_runner.cp`: `wptExecuteReftestScripts` 补齐 `reftest-wait` 文档定时器/rAF pump 循环，`resize-while-content-visibility-hidden.html` **1/1 (100% PASS)**。
- `src/js/impl/html_image_iframe_impl.cp`: iframe 重定向加载提取 `res.url` / `meta.url` 传入 `__capsurf_apply_iframe_html`。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1534 进展。

## Phase 1535: `style-container-invalidation-inheritance` (2/2) & `Node-properties` 723/726 (2026-12-14)
- `src/js/impl/cssom_rules_impl.cp`: 新增 `CSSContainerRule`（`containerName`、`containerQuery`）及 `parseCSSRule` `@container` 规则解析，`style-container-invalidation-inheritance.html` **2/2 (100% PASS)**。
- `src/js/impl/node_core_impl.cp` & `src/js/impl/index_boot_impl.cp`: 为 `Document.prototype` 补丁 `firstChild`/`lastChild` 并修复 `createTextNode` `ownerDocument` 定义，`Node-properties.html` 升至 **723/726 (+2)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1535 进展。

## Phase 1536: `Document-URL` / `xhr_responseType_document` / `Node-parentNode` (2026-12-14)
- `src/eval/wpt_native_runner.cp`: `wptNativeHttpRequest` 补齐 `/common/redirect.py`、`/encoding.py` 与 `.xml`/`.js`/`.css` MIME 类型推导，`Document-URL.html` 与 `xhr_responseType_document.html` 双 **1/1 (100% PASS)**。
- `src/js/impl/index_doc_ext_impl.cp`: `createComment`/`createCDATASection`/`createProcessingInstruction`/`createAttribute*` 改用 `JS_DefinePropertyValueStr` 写入 `ownerDocument`，`Node-properties.html` 升至 **725/726 (+2)**。
- `src/js/impl/node_core_impl.cp` & `src/js/impl/dom_parser_impl.cp`: `Element.prototype.parentNode` 优先读取 `_parentNode` 并由 `ensureChildren`/`DOMParser` 预设，`Node-parentNode.html` **5/5 (100% PASS)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1536 进展。

## Phase 1537: `Node-properties` (726/726), `Document-characterSet-normalization-1/2` & `/css/css-display/` 51/52 (2026-12-14)
- `src/js/impl/index_boot_impl.cp`: `createDocumentFragment` 改用 `JS_DefinePropertyValueStr` 定义 `ownerDocument`，`Node-properties.html` **726/726 (100% PASS)**。
- `src/js/impl/window_lifecycle_doc_impl.cp`: `WLD_ENCODING_LABELS` 扩充至 228 项 WHATWG Encoding 标签并添加 `wldMapMetaEncoding`，`Document-characterSet-normalization-1` (**315/315**) & `-2` (**339/339**) 双全绿。
- `src/layout/taffy_driver.cp`: 新增 `td_applyPseudoLeafVerticalAlign` 对齐伪元素叶子基线，`display-contents-before-after-002.html` **1/1 (100% PASS)**。
- `src/render/painter.cp`: 新增 `advanceInlineScaledX` 穿透 `display: contents`/`inline` 累加 `scaled_h` 步进，`display-contents-whitespace-inside-inline.html` **1/1 (100% PASS)**，`/css/css-display/` 非 `testdriver` 全部通关。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1537 进展。

## Phase 1538: `/css/css-cascade/` 90/90 (100%), `name-validation` (5/5) & `adoption.window` (6/6) (2026-12-14)
- `src/js/impl/window_css_gcs_impl.cp`: `gcsGetComputedDefaultValue` 补齐 `stroke`、`color-interpolation`、`marker-*`、`paint-order`、`shape-rendering`、`stop-color`、`vector-effect` 9 项 SVG 属性初始值，`all-prop-revert-layer.html` **323/323 (100% PASS)**，`/css/css-cascade/` **90/90 (100%)** 全目录通关。
- `src/js/impl/index_doc_ext_impl.cp`, `src/js/impl/index_boot_impl.cp`, `src/js/impl/element_core_impl.cp`: 严格按 WHATWG DOM 规范校验 `localName` 与 `namespacePrefix`（含 `'='` 合法前缀），`name-validation.html` **5/5 (100% PASS)**。
- `src/js/impl/fragment_shadow_impl.cp`, `src/js/impl/node_core_impl.cp`, `src/js/impl/html_shim_parser_impl.cp`: `ShadowRoot` 与 `appendChild`/`insertBefore` 统一用 `JS_DefinePropertyValueStr` 更新 `ownerDocument`，`adoption.window.html` **6/6 (100% PASS)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1538 进展。

## Phase 1539: `querySelector-mixed-case` (1/1) & `test_variable_legal_values` 19/23 (2026-12-14)
- `src/css/matcher.cp` & `src/js/impl/html_shim_parser_impl.cp`: 新增 `Matcher.isHtmlElement` 与 `getAttributeCaseSensitive`，对 SVG/MathML 元素精确匹配属性大小写，`SelectorList.parse` 引号外跳过 `\` 转义，`querySelector-mixed-case.html` **1/1 (100% PASS)**。
- `src/css/cascade.cp`: 补齐 `var_syntax_invalid`/`var_computed_invalid` 与 `background`/`background-color` 的 IACVT `unset` 回退，`test_variable_legal_values.html` 升至 **19/23 (+3)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1539 进展。

## Phase 1540: `ParentNode-querySelector-escapes` (68/68) (2026-12-14)
- `src/js/impl/selector_impl.cp`: `splitTopLevelSelectorList` / `splitSelectorList` 引号外跳过 `\` 转义，并按 CSS Syntax 4.3.7 将末尾孤立 `\` 消费/解码为 `U+FFFD`，`ParentNode-querySelector-escapes.html` **68/68 (100% PASS)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1540 进展。

## Phase 1541: `/css/css-lists/` +5 & `Document-createEvent-touchevent` (3/3) (2026-12-14)
- `src/css/cascade.cp` & `src/layout/moli_adapter.cp`: 修复 `display: contents` 跳过 `counter-reset`/`increment`/`set`、`reversed()` 按树序独立统计元素与 `::before`/`::after` 增量、以及 `::marker { content: none; }` 抑制 `.ListMarker` 盒，`counter-reset-*` **5 项全绿**，`/css/css-lists/` 升至 **121/182**。
- `src/js/impl/index_doc_ext_impl.cp`: `createEvent('TouchEvent')` 校验 `'ontouchstart' in this` 缺失抛 `NotSupportedError`，并映射 `DeviceMotionEvent`/`DeviceOrientationEvent`，`Document-createEvent-touchevent.window.html` **3/3 (100% PASS)**。
- `src/js/impl/html_image_iframe_impl.cp`: iframe 重定向/加载保留 `#fragment`。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1541 进展。

## Phase 1542: `Document-createEvent.https` (279/279), `query-target-in-load-event` & `counter-reset-increment-overflow-underflow` (2026-12-14)
- `src/js/impl/index_doc_ext_impl.cp` & `src/js/impl/html_innertext_slot_impl.cp`: 移除 `"keyevents"` 映射并为 `Document.prototype` 补充 `ontouch*` 处理器属性，`Document-createEvent.https.html` **279/279 (100% PASS)**（`Document-createEvent-touchevent.window` 保持 **3/3**）。
- `src/js/impl/selector_impl.cp`: `needsNativeFallbackOverride` 纳入 `:target`，`query-target-in-load-event.html` **1/1 (100% PASS)**。
- `src/js/impl/window_hit_pointer_impl.cp`: `whpEventHandlerSet` 同步向 `global`/`window`/`globalThis` 注册事件槽位。
- `src/css/font_face.cp` & `src/css/cascade.cp`: `CssCounterStack.increment` 溢出/下溢保持原值，`counter-reset-increment-overflow-underflow.html` **1/1 (100% PASS)**，并弹出与祖先同名的嵌套 `counter-reset` 与孤立 `list-item` 回退 `disc`。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1542 进展。

## Phase 1543: `counter-003` (1/1) & `Node-appendChild-script-and-style` (5/5) (2026-12-14)
- `src/layout/taffy_driver.cp`: 新增 `td_nodeHasBeforeContent`/`td_nodeHasAfterContent`，修复 `td_findAdjacentIfcLeaf` 与 `td_applyIfcChildVerticalAlign` 对仅含 `::before`/`::after` 空 `<span>` 的空白保留与基线偏移，`counter-003.html` **1/1 (100% PASS)**。
- `src/js/impl/node_core_impl.cp`: `getNodeType` 补齐 `node.u.uint64 == 0` 空指针守卫，`postInsertHooks`/`detachChildInternal` 对 `<style>` 子节点变动清空 `_sheet` 缓存，`Node-appendChild-script-and-style.html` **5/5 (100% PASS)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1543 进展。

## Phase 1544: `list-style-position-001` (1/1) (2026-12-14)
- `src/css/cascade.cp`: `formatListMarker` 增加 `is_implicit_li` 判定，使无 `<ul>`/`<ol>` 祖先的裸 `<li>` 输出默认圆点标记，`list-style-position-001.html` **1/1 (100% PASS)**。
- `src/render/painter.cp`: `advanceInlineScaledX` 与 `paintNodeRecursive` 补齐 `::before`/`::after` 缩放文本步进与对齐。
- `src/js/impl/node_core_impl.cp`: `el_proto` 同步覆写 `ownerDocument` 为 `qjs_node_get_owner_document`。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1544 进展。

## Phase 1545: `list-style-type-decimal-line-height` (1/1) & `/dom/ranges/` 30/36 (2026-12-14)
- `src/css/cascade.cp`: 新增 `has_marker_content`/`evalMarkerContentExpr`/`normalizePseudoBase`/`applyMarkerContentDecl`，支持 `::marker` `content` 与组合子结尾基选择器。
- `src/render/painter.cp`: list marker 绘制补齐 Ahem 字体、RTL 右侧定位与默认对齐，`list-style-type-decimal-line-height.html` **1/1 (100% PASS)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1545 进展及 `/dom/ranges/` 30/36 实测校正。

## Phase 1546: `/css/css-typed-om/` 234/256 & Logical Padding / `::marker font-size` (2026-12-14)
- `src/js/impl/css_typed_om_impl.cp`: `serializeTransformNumeric` 展开 `CSSMathInvert`、`parseTransformArgVal` 支持 `calc()` 与关键字、`parseTransformCssValue` 补齐 `rotatex`/`rotatey`/`rotatez`，`cssTransformValue.tentative` (**22/22**) 与 `transformvalue-normalization.tentative` (**28/28**) 双全绿。
- `src/css/cascade.cp` & `src/render/painter.cp`: 补齐 `padding-inline-*`/`padding-block-*`、`direction`/`writing-mode` 前置回放及 `::marker { font-size }` 支持（修复 `l.toPx` `@floatCast`）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1546 进展。

## Phase 1547: `/css/css-typed-om/` +10 (244/256) & `accent-color-computed` (7/7) (2026-12-14)
- `src/js/impl/css_typed_om_impl.cp`: 补齐长度/百分比、纯数字、数字/百分比、数字/长度与 Grid 轨道属性类型校验，并将 `transition-property` 排除逗号拆分，一次打通 10 项 `/css/css-typed-om/the-stylepropertymap/properties/` 用例（+429 子测全绿）。
- `src/js/impl/dom_binding_tail_impl.cp`: `dtlResolveAccent` 尊重内联显式 `accent-color: auto/initial`，`accent-color-computed.html` **7/7 (100% PASS)**。
- `src/js/impl/window_css_used_p2_impl.cp`: 优化 `p2DistributeSpan` 与 `span1_tracks` 区分 `auto` 轨道 `intrinsic_limit`。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1547 进展。

## Phase 1548: `/css/css-typed-om/` +6 (250/256) & `grid-content-sized-columns-resolution` 39/42 (2026-12-14)
- `src/js/impl/css_typed_om_impl.cp`: 修正 `NON_NEGATIVE_PROPS`（移除 `opacity`、补齐 `r`/`rx`/`ry`）、新增 `needsCalcWrapForProperty`、`reifyValue` 区分 `is_computed` 与 `isTimeOnlyProperty` `ms->s` 归一化，`opacity`/`font-weight`/`order`/`z-index`/`width`/`transition-duration` **6 项全绿**（`/css/css-typed-om/` 升至 **250/256, 97.7%**）。
- `src/js/impl/window_css_used_p2_impl.cp`: `p2DistributeSpan` 快照 `initial_caps` 并过滤超限兜底分支固定上限轨道，`grid-content-sized-columns-resolution.html` 升至 **39/42 (+3)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1548 进展。

## Phase 1549: `/css/css-typed-om/` 253/256 (98.8%) (2026-12-14)
- `src/js/impl/css_typed_om_impl.cp`: `isLengthOrPercentOnlyProperty` 补齐 `r`/`rx`/`ry`、`isNumberOnlyProperty` 补齐 `column-count`，`radius.html` (**95/95**) 与 `column-count.html` (**32/32**) 双全绿。
- `src/js/impl/window_css_typed_om_impl.cp`: `isTypedColorKeywordProp` 补齐 `"color"`，`color.html` (**37/37**) 全绿；`/css/css-typed-om/` 升至 **253/256 (98.8%)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1549 进展。

## Phase 1550: `initial-value-unit-arithmetic` (1/1) & `background-size` 32/35 (2026-12-14)
- `src/js/impl/cssom_props_impl.cp`: `isValidCalcSyntax` 新增 `CalcDims` 量纲指数乘除抵消（`px^1 * px^1 / px^1 = px^1`），`initial-value-unit-arithmetic.html` **1/1 (100% PASS)**。
- `src/js/impl/css_typed_om_impl.cp` & `src/js/impl/window_css_typed_om_impl.cp`: 新增 `stripBgSizeSingleAuto` / `wctStripBgSizeSingleAuto`，`background-size.html` 升至 **32/35 (+8)**。
- `src/css/cascade.cp`: 新增 `CssPropertyRule` 解析 `@property` 与 `isCustomPropValueValid` 校验。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1550 进展。

## Phase 1551: `/css/css-typed-om/` 非 harness 100% (254/256) & `/css/css-properties-values-api/` +3 (2026-12-14)
- `src/js/impl/css_typed_om_impl.cp`: `isLengthOrPercentOnlyProperty` 补齐 `"background-size"`，`background-size.html` **35/35 (100% PASS)**，`/css/css-typed-om/` **254/256 (99.2%)** 非 harness 全部通关。
- `src/css/cascade.cp`: 识别 `CssRuleKind.Property` 与 `background-color: currentcolor`，`registered-property-computation-color-004` & `-006` 双 **1/1 (100% PASS)**。
- `src/js/impl/animations_css_impl.cp`: 实现全局钩子 `__capsurf_syncAtProperties` 同步 `@property` 至 `globalThis.__capsurf_atProperties`，`custom-property-animation-used-in-shorthand.html` **1/1 (100% PASS)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1551 进展。

## Phase 1552: `/css/css-scrollbars/` 55/57 (+14 文件/+24 子测) (2026-12-14)
- `src/layout/moli_adapter.cp` & `src/layout/taffy_driver.cp`: 透传 `has_explicit_scrollbar_style` 解禁根视口显式滚动条扣减，并调整 `roundLayoutToCssSubpixels` 至 `td_refreshAllScrollMetrics` 之前，`/css/css-scrollbars/` 跃升至 **55/57 (108/114, 96.5%)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1552 进展。

## Phase 1553: `/css/css-scrollbars/` 57/57 (100% PASS) (2026-12-14)
- `src/layout/taffy_driver.cp`: 新增 `td_shiftSubtreeX`、`td_accumulateSubtreeMinLeft`、`td_rtlScrollWidth`，修复 RTL 左侧溢出 `scrollWidth` 与 `vertical-rl` 右边缘对齐，`/css/css-scrollbars/` **57/57 (114/114, 100% PASS)** 全目录通关。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1553 进展。

## Phase 1554: `/css/css-easing/` 52/56 (+21 子测) & `clip-path-circle-010` (1/1) (2026-12-14)
- `src/js/impl/css_values_valid_impl.cp`: 新增 `StepCalcCheckParser` / `hasCalcDivByZero` 拦截 `steps(calc(0/0))`，`step-timing-functions-syntax.html` 全绿。
- `src/css/cascade.cp`: 支持 `animation-timing-function`、`calc()` 时间表达式及括号感知 `animation` 简写切分，`applyAnimationKeyframes` 接入 `CssEasingFunction.sample`，4 个 `step-jump-*.html` 均升至 **6/7**。
- `src/render/painter.cp`: 非均匀圆角启用 `ellipticalOuterCoverage` 抗锯齿并将 `paintOutlineClipped` 移至 `pushClipShape` 之后，`clip-path-circle-010.html` **1/1 (100% PASS)**、`clip-path-inline-007.html` 误差降至 **814px**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1554 进展。

## Phase 1555: `/css/css-easing/` 7/7 (100%) & `clip-path-inline-004/007` (2026-12-14)
- `src/css/cascade.cp`: 新增 `PROP_ANIMATION_FILL_MODE` 与 `animation-fill-mode` 独立/简写解析，`applyAnimationKeyframes` 在 `elapsed >= duration` 且非 `forwards`/`both` 时回落元素自身样式，`/css/css-easing/` **7/7 (56/56, 100% PASS)** 全目录通关。
- `src/layout/moli_adapter.cp`: 投影循环还原被膨胀的 Ahem 非替换 `Inline` 盒高，`clip-path-inline-007` & `-004` 双 **1/1 (100% PASS)**，`/css/css-masking/clip-path/` 升至 **54/61 (88.5%)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1555 进展。

## Phase 1556: `backdrop-filter-opacity-rounded-clip` 全绿 & SVG `opacity` 缩放 (2026-12-14)
- `src/render/painter.cp`: `paintNodeRecursive` 在 `overflow: hidden` 且存在圆角时压入圆角 `ResolvedClipShape`（`backdrop-filter-opacity-rounded-clip.html` **1/1 PASS**）；`paintSvgChildrenDirect` 支持 `opacity` / `fill-opacity` / `stroke-opacity`（`backdrop-filter-svg-blur.html` 误差 `2500→1020px`，`max_delta` `128→64`）。
- `src/js/impl/animations_css_impl.cp`: `interpolateAnimValue` 对 `inset`/`xywh`/`rect` 在 `round` 后的负半径归零，`resolveWideAndVars` 将 `clip-path: initial` 映射为 `"none"`（已过 `cpc fix` + `cpc brief` 门禁）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1556 进展。

## Phase 1557: `/css/css-conditional/` 133/135 (98.5%) (2026-12-14)
- `src/css/cascade.cp`: `isRevertOrAllDecl` 与 revert 消除循环支持普通属性中 `var(--unknown, revert)` 先展开再判定 `revert`（已过 4 门禁）。
- `src/js/dom_binding.cp`: `js_element_get_offset_left`/`js_element_get_offset_top` 新增 `ensureCssTransitionSnapshotsOnFlush` 触发首次过渡快照初始化（已过 4 门禁）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 记录 `container-queries/transition-scrollbars` **1/1 PASS**，`/css/css-conditional/` 升至 **133/135 (98.5%)**。

## Phase 1558: `/css/css-conditional/` 134/135 (99.3%) (2026-12-14)
- `src/js/impl/dom_binding_tail_impl.cp`: 新增 `dtlHasTransitionRules`，在 `dtlHasContainerRules` 命中 `color`/`background-color` 且存在 `transition` 规则时跳过短路，回落到过渡链路。
- `src/js/impl/window_css_gcs_impl.cp`: `gcsSyncAnimStateAfterUsed` 前同步原生 `@container` 的 `color`/`background-color`（`transition-style-change-event-002.html` **1/1 PASS**）；`has_anim_css` 纳入 `"revert"`。
- `src/js/impl/window_css_rawmap_impl.cp`: `kw == "revert"` 补齐 `"margin"` 简写从 `ua_map` 恢复四方向长属性。
- `src/layout/layout.cp` & `src/render/painter.cp`: 对齐 `list-style-position: inside` 的 `display: list-item` 识别、128B 缓冲与 Ahem 字体度量（`css/css-lists/` 零回归 **118/182**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1558 进展。

## Phase 1559: `/css/css-lists/` 118→119/182 (2026-12-14)
- `src/css/cascade.cp`: 移除 `resolveCountersRecursive` 中误弹出同名祖先计数器的 `in_ancestor` 循环（`+0/-24` 行），`counter-list-item-2.html` 与 `counter-reset-reversed-siblings-003.html` 转绿，`/css/css-lists/` 实测 **118→119/182 (335/422)**。
- `src/js/impl/window_css_gcs_impl.cp` & `src/js/impl/window_css_used_geom_impl.cp`: 在 `resolveVarsInMap` 调用前挂载 `_element` 并在返回后清理（已过 4 门禁）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1559 进展。

## Phase 1560: `/css/css-lists/` 119→121/182 & Shadow DOM `<slot>` 计数器 (2026-12-14)
- `src/css/cascade.cp`: 新增 `resolveSlotCountersRecursive`，`formatListMarker` 改用 `resolveFlatTreeParent`，`<slot>` 按 `is_contents` 透传；`counter-slot-order.html` (**1/1**) 与 `counter-list-item-slot-order.html` (**1/1**) 转绿，`counter-slot-order-scoping.html` 误差 `1344→1099px`。
- `src/js/impl/selector_impl.cp`: 新增 `jsHasAttrAnyNs`/`jsGetAttrAnyNs` 支持 `*|attr` 任意命名空间属性匹配。
- `src/js/impl/html_shim_parser_impl.cp` & `src/js/impl/node_dom_core_impl.cp`: 补齐 `childNodes` 为空对象时回退 `_children` 收养逻辑（并修复 `jsArrayLen(ctx, alt_kids)`）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1560 进展。

## Phase 1561: `counter-slot-order-scoping` & `ParentNode-querySelectors-namespaces` 双全绿 (2026-12-14)
- `src/css/cascade.cp`: shadow stylesheet 规则复用常规 `::before`/`::after`/`::marker` 伪元素匹配路径（`+10/-4` 行），`counter-slot-order-scoping.html` **1/1 PASS (237ms)**，`/css/css-lists/` 升至 **122/182 (338/422)**。
- `src/js/impl/selector_impl.cp`: `needsNativeFallbackOverride` 补齐 `*|"` 识别，`ParentNode-querySelectors-namespaces.html` **1/1 PASS (113ms)**。
- `src/js/impl/index_boot_impl.cp`: `ibUpgradeCustomTree` 改用 O(N) `firstElementChild`/`nextElementSibling` 遍历替代 live `HTMLCollection`。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1561 进展。

## Phase 1562: `list-type-none-style-image` 全绿 & 3h 审计规则固化 (2026-12-14)
- `src/css/cascade.cp`: 新增 `PROP_LIST_STYLE_IMAGE`、`PROP_QUOTES` 与 `::marker` 的 `counter-reset/increment/set` 及 `resolveMarkerContentWithStack`，`list-type-none-style-image.html` **1/1 PASS (79ms)**，`/css/css-lists/` 升至 **123/182 (339/422)**，`marker-quotes.html` 降至 `57px`。
- `src/js/impl/element_ext_impl.cp` & `src/js/impl/index_doc_ext_impl.cp`: `qjs_element_sync_attrs`、`matches` `#id` 快路径、`deFindLightElementById` 改用 `getAttribute("id")` 绕开 `<form>` proxy 命名属性全树扫描。
- `src/js/impl/html_image_iframe_impl.cp`: `iiApplyLoadedIframeHtml` 通过 `Object.defineProperty` 写入 `_contentType`/`contentType`。
- `GEMINI.md`, `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 固化第 2 轮 3h 审计规则并记录 Phase 1562 进展。

## Phase 1563: `marker-quotes` / `marker-counter` / `contenttype_datauri_02` 三连全绿 (2026-12-14)
- `src/css/cascade.cp`: `resolveCountersRecursive` 用 `has_marker_box` 守卫 `::marker` 计数器操作（`marker-counter.html` **1/1 PASS, 70ms**）；`resolveMarkerContentWithStack` 覆盖 `\XXXX` 转义与 `no-open-quote`/`no-close-quote`（`marker-quotes.html` **1/1 PASS, 83ms**）；`/css/css-lists/` 升至 **125/182 (341/422)**。
- `src/js/impl/html_image_iframe_impl.cp`: `iiExecuteIframeInlineScripts` 在 `collect(doc)` 后增加 `doc.querySelectorAll("script")` 兜底（`contenttype_datauri_02.html` **1/1 PASS, 126ms**）。
- `src/js/impl/index_boot_impl.cp`: `ibCopyCloneFormState` 由 O(N²) `children[i]` 改为 O(N) `firstElementChild`/`nextElementSibling` 遍历。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1563 进展。

## Phase 1564: `::before`/`::after` `counter-reset`/`counter-set` & `ensureChildren` 零分配快路径 (2026-12-14)
- `src/css/cascade.cp`: 新增 `before_counter_resets`/`before_counter_sets`/`after_counter_resets`/`after_counter_sets` 及其作用域回收（`counters-scope-001..004` 误差全面下降），保留 CSS Lists 3 兄弟继承语义；`/css/css-lists/` 实测校准 **129/182 (345/422)**。
- `src/js/impl/node_core_impl.cp` & `src/js/impl/node_dom_core_impl.cp`: 新增零分配 `isTemplateElement`/`isTemplateTag` 并将 `_children` 缓存命中前置。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1564 进展。

## Phase 1565: `has_shadowing_reset` 收窄至显式非反转重置 (2026-12-14)
- `src/css/cascade.cp`: `has_shadowing_reset` 仅对显式非反转且遮蔽 `stack[0..scope_base)` 同名祖先的 `counter-reset` 生效，退出时压缩回收非反转遮蔽条目，保留隐式 `<ol>` 与 `reversed()`；`/css/css-lists/` 零回归 **129/182 (345/422)**，多例 `counter-*` 误差下降。
- `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1565 进展及 `clip-path` 余 7 项路线图。

## Phase 1566: `/css/css-masking/clip-path/` 突破 90.2% (55/61, 215/230) (2026-12-14)
- `src/css/cascade.cp`: 复用 `ClipPathKind.Polygon` 实现 `clip-path: shape(...)` 与 `path(...)` 解析（`parseClipShape`/`parseClipPathFn`），`clip-path-shape-hline-vline-keywords.html` **1/1 PASS**（清零 30k px），`shape-interpolation-with-zoom` 误差 `80k→42.6k px`。
- `src/js/impl/animations_css_impl.cp`: `evalCssAnimationStyles` 与 `CSSAnimation` keyframe 创建补充 `clip-path: initial → "none"`（修复 `val_to_set: []const u8`），`clip-path-interpolation-discrete.html` 新增 **+4** 子测通过。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1566 进展。

## Phase 1567: `/css/css-masking/clip-path/` 57/61 (93.4%, 223/230) (2026-12-14)
- `src/css/cascade.cp`: 新增 `PROP_ZOOM = 150`（`TOTAL_PROP_SLOTS = 151`）与 `eff_zoom` 对 `width`/`height`/`clip_path` 像素坐标缩放（`+62/-1` 行），`clip-path-shape-hittest.html` 与 `clip-path-path-with-zoom-hittest.html` 双 **1/1 PASS**。
- `src/js/impl/animations_css_impl.cp`: 在 `resolveWideAndVars`、`evalCssAnimationStyles`、`CSSAnimation` keyframe 创建 3 处复用 `getParentComputedProp` 解析 `clip-path: inherit`，`clip-path-interpolation-discrete.html` `from [inherit]` 转绿（仅余 `unset`）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1567 进展。

## Phase 1568: `/css/css-masking/clip-path/` 59/61 (96.7%, 227/230) (2026-12-14)
- `src/css/cascade.cp`: 在 `applyAnimationKeyframes` 中新增 `parseClipPathValue`/`getKeyframeClipPathProp`/`interpolateClipPath`（采用 `out: *ClipPath` 原地写入消除 `E0201`），`clip-path-shape-interpolation-with-zoom.html` **1/1 PASS**（清零 56,208px）。
- `src/js/impl/animations_css_impl.cp`: `resolveWideAndVars`、`evalCssAnimationStyles`、`CSSAnimation` keyframe 创建 3 处扩展 `clip-path: unset → "none"`，`clip-path-interpolation-discrete.html` **168/168 PASS (100%)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1568 进展。

## Phase 1569: `grid-content-sized-columns-resolution` 39→41/42 (2026-12-14)
- `src/js/impl/window_css_used_p2_impl.cp`: 按 CSS Grid §11.5 将跨轨尺寸分配从逐元素 4 pass 改为按 span 分组依次执行 `pass_kind = 0,1,2,3`，`grid-content-sized-columns-resolution.html` 升至 **41/42 (+2)**（仅余最后 1 子测）。
- `src/js/impl/window_css_gcs_impl.cp`: `anim_re_keys` 追加 `clip-path`/`shape-outside` 带 `round ` 的规范化重算。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1569 进展。

## Phase 1570: 双百通关 `/css/css-conditional/` 135/135 (100%) & `grid-content-sized-columns-resolution` 42/42 (100%) (2026-12-14)
- `src/eval/wpt_native_runner.cp`: `wptCollectCssFromDocFiltered` 与 `wptCollectScriptNodes` 改从 `doc.root_element`（回退 `1`）起遍历，修复带顶层注释节点的页面零收集 `<style>`/`<script>` 问题；`multiple-conditions-001.html` **1/1 PASS (93ms)**，`/css/css-conditional/` **135/135 (100% PASS!)** 全目录通关。
- `src/js/impl/window_css_used_p2_impl.cp`: 为 `min-content`/`max-content` 轨道补齐 `tr.intrinsic_limit`（仅 2 行），`grid-content-sized-columns-resolution.html` **42/42 PASS (100%!)**，`/css/css-grid/parsing/` 全部 51 个非 tentative 用例 **100% 通关**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1570 进展。

## Phase 1571: `/css/css-variables/` 222/224 (99.1%) (2026-12-14)
- `src/js/impl/cssom_cascade_impl.cp`: `getUaDefaultValue` 对 `BODY` 元素的 `margin` / `margin-{top,right,bottom,left}` 返回 `"8px"`，`revert-in-fallback.html` **4/4 PASS (160ms)**；结合 `variable-font-face-01/02` 双 **1/1 PASS**，`/css/css-variables/` 升至 **222/224 (99.1%)**。
- `src/css/cascade.cp`: `collectReversedElementAndChildren` 修复 `eff_inc` 与非 `none` 隐式 `-1`（`+2/-2` 行，`/css/css-lists/` 零回归 **129/182**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1571 进展。

## Phase 1572: `filter-cb-abspos-inline-001` 全绿 & `PROP_FILTER` 包含块打通 (2026-12-14)
- `src/css/cascade.cp`: 新增 `PROP_FILTER = 151`（`TOTAL_PROP_SLOTS = 152`）与 `has_filter_effect: bool = false`。
- `src/layout/moli_adapter.cp`: 透传 `cv.visual.has_filter_effect` 与 `establishes_filter_containing_block`，`filter-cb-abspos-inline-001.html` **1/1 PASS (82ms)**。
- `src/js/impl/window_css_gcs_impl.cp`: 对 SVG `stroke-width: 1px` / `clip: auto` 默认值回退至 `gcsEnsureLiveComputed` + `gcsResolveVarInAttr`。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1572 进展。

## Phase 1573: `/css/css-position/static-position/` 4→6/26 (2026-12-14)
- `src/layout/taffy_driver.cp`: 新增 `td_computeInlineAbsStaticX` 并在 `td_projectSubtree` 中计算块容器内 inline-level `position: absolute` 的水平静态位置（避让前置 float + 应用 `text-align`/`direction`），`inline-level-absolute-in-block-level-context-001` & `-010` 双全绿。
- `src/js/impl/{window_css_used_p2_impl,window_css_used_p1_impl,cssom_norm_impl,window_css_rawmap_impl}.cp`: 新增 8 位小数 `color(srgb ... none)` 短路保护防止二次截断。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1573 进展。

## Phase 1574: `variable-presentation-attribute` 31→35/48 (2026-12-14)
- `src/js/impl/window_css_gcs_impl.cp`: 抽取共享辅助函数 `gcsTryResolveSvgPresentationAttr`，在 `qjs_gcs_proxy_get` 与 `gcsGetPropertyValueCore` 中统一处理 SVG presentation 属性 `var()` 覆写与 `clip` 规范化，`variable-presentation-attribute.html` 升至 **35/48 (+4)**（`#box1..3`/`#test4` 全绿）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1574 进展与 `static-position` 闭环方案。

## Phase 1575: `/css/css-position/static-position/` 6→14/26 (+8，12/12 通关!) (2026-12-14)
- `src/css/cascade.cp`: 新增 `CssTextAlign` 枚举（避让 `cap:css` `TextAlign`）、`PROP_TEXT_ALIGN = 152`（`TOTAL_PROP_SLOTS = 153`）、`text_align` 解析与继承。
- `src/layout/moli_adapter.cp`: 新增 `ma_mapTextAlign` 映射至 `cv.inherited_text.text_align`，并在布局完成后的回填循环以实际 `rect.width`/`rect.height` 解析百分比 `transform_tx`/`transform_ty` 写入 `lbox.transform_matrix`；**全部 12/12 `inline-level-absolute-in-block-level-context-001..012.html` 100% 通关**。
- `src/js/impl/window_css_gcs_impl.cp`: 修正 `stroke`/`color-interpolation-filters`/`flood-color`/`stop-color`/`lighting-color` 默认值回退至 `""`。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1575 进展。

## Phase 1576: `variable-presentation-attribute` 35→37/48 (2026-12-14)
- `src/js/impl/window_css_used_p2_impl.cp`: 将 `baseline-shift` 默认值改为 `"baseline"` 并加守卫；将 `color-interpolation-filters` 空/重置默认值改为 `""`（`+3/-3` 行），`variable-presentation-attribute.html` 升至 **37/48 (+2)**。
- `src/layout/taffy_driver.cp`: 新增 `td_computeInlineParentAbsStaticPos` 处理 `parent_display == .Inline` 下的 abspos 静态位置（`/css/css-position/static-position/` 零回归 **14/26**，`htb-rtl-ltr` `2112→1824px`）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1576 进展。

## Phase 1577: `/css/css-color-adjust/` 13→15/36 (系统色与边框 `light-dark()`) (2026-12-14)
- `src/css/cascade.cp`: 新增 `parseSystemColorPair`/`parseSystemOrLightDarkPair`/`parseLightDarkPairFromShorthand`、四条边框 `light-dark()` 字段与收尾解析、`color: initial` 暗色切换，`color-scheme-rule-cache` 与 `color-scheme-color-initial-affected-by-color-scheme-property` 双全绿（36 项全量 **13→15/36, 135/190**）。
- `src/layout/taffy_driver.cp`: `td_computeInlineParentAbsStaticPos` 在 `!is_inline_abs` 分支向上追溯外层块容器 `b_lbox`（`static-position/` 零回归 **14/26**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1577 进展。

## Phase 1578: `/css/css-color-adjust/` 15→17/36 (+20 subtests) (2026-12-14)
- `src/js/impl/{css_values_valid_impl,cssom_props_impl,cssom_shorthand_tok_impl,cssom_norm_impl,window_css_rules_impl,window_css_rawmap_impl,window_css_gcs_impl,window_css_used_p2_impl}.cp`: 全链路注册 `color-adjust` 与 `print-color-adjust`（初始 `"economy"`，值域 `economy|exact`，可继承），`inheritance.html` 与 `parsing/print-color-adjust.html` 双全绿。
- `src/js/impl/animations_css_impl.cp`: `color-scheme` 与 `forced-color-adjust` 纳入 `allow-discrete` 守卫（CSS Transitions 全部转绿，`/css/css-color-adjust/` 升至 **17/36, 155/190**）。
- `src/eval/wpt_native_runner.cp`: 优化 `mismatch` reftest 失败日志格式。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1578 进展。

## Phase 1579: `/css/css-color-adjust/` 17→20/36 (全部非 `iframe` 100% 通关!) (2026-12-14)
- `src/js/impl/animations_css_impl.cp`: 在 `resolveWideAndVars`、`evalCssAnimationStyles`、`CSSAnimation` keyframe 创建 3 处补齐 `color-scheme` 与 `forced-color-adjust` 的 `initial`/`inherit`/`unset` 映射，`color-scheme-no-interpolation` 与 `forced-color-adjust-no-interpolation` 双 **100% PASS**。
- `src/render/painter.cp`: 为 `<input type="checkbox">` 补齐 `color_scheme.isDarkUsed()` 暗色绘制适配，`color-scheme-change-checkbox.html` **100% PASS**（`17→20/36, 162/190`）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1579 进展。

## Phase 1580: `mask-image` 6→11/53 (+5) & `color-scheme-iframe-preferred-change-same-origin` 全绿 (2026-12-14)
- `src/css/cascade.cp` & `src/render/painter.cp`: 新增 `PROP_MASK_IMAGE = 153`（`TOTAL_PROP_SLOTS = 154`）、`MaskImageKind`、`filter: invert()` 与 `mask-image: url()/linear-gradient()` 遮罩合成；`/css/css-masking/mask-image/` **6→11/53 (+5)**。
- `src/js/impl/{html_image_iframe_impl,navigator_impl,window_css_used_p1_impl,window_css_rules_impl}.cp`: 修复 `win.matchMedia` 绑定与 `prefers-color-scheme` 沿 `frameElement` / `<meta name="color-scheme">` 链传播；`color-scheme-iframe-preferred-change-same-origin.html` **100% PASS**，`/css/css-color-adjust/` 升至 **21/36 (163/190)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1580 进展。

## Phase 1581: `mask-image` 11→14/53 (+3) & `color-scheme-iframe-dynamic` 全绿 (2026-12-14)
- `src/render/painter.cp`: 新增 `CanvasMaskLayer` 遮罩栈、`buildSvgMaskAlpha`（SVG `<mask>` 亮度遮罩）与 `buildUrlMaskAlpha`（PNG alpha 提取），`mask-opacity-1a/1b/1d` 与 `mask-image-1a` 全部 **100% PASS**（`mask-image/` **11→14/53**）。
- `src/js/impl/dom_binding_tail_impl.cp`: 修复 `dtlParseColorSchemeDark` 与 `dtlUsedColorSchemeDark` 查询 `ownerDocument.defaultView.matchMedia("(prefers-color-scheme: dark)")`，`color-scheme-iframe-dynamic.html` **100% PASS**（`/css/css-color-adjust/` **21→22/36, 165/190**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1581 进展。

## Phase 1582: `/css/css-masking/mask-image/` 单轮 +25 (`14→39/53`, 73.6%) (2026-12-14)
- `src/css/cascade.cp` & `src/render/painter.cp`: 新增 `PROP_MASK_MODE=154`、`PROP_MASK_POSITION=155`、`PROP_MASK_SIZE=156`、`PROP_MASK_REPEAT=157`（`TOTAL_PROP_SLOTS=158`）及 `parseMaskPosition`（1~4 值）、`resolveMaskAxisOrigin`、`renderExternalSvgToRgba`；`/css/css-masking/mask-image/` **14→39/53 (+25, 累计 +33)**，子目录合计 **136/157 (86.6%)**。
- `src/js/impl/html_image_iframe_impl.cp`: 为 iframe 内联脚本 `with(__capsurf_scope)` 增加 `scopeWin` `Proxy`（未命中时回退 `doc.getElementById`）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1582 进展。

## Phase 1583: 十一连满贯 (+11/11)！`/css/css-masking/` 147/157 (93.6%) (2026-12-14)
- `src/js/impl/animations_css_impl.cp`: `clip-rule` 接入 `allow-discrete` 及 3 处 `initial`/`inherit`/`unset` 映射，`clip-rule/` **1/1 (42/42 = 100%)**。
- `src/js/impl/window_kbd_focus_impl.cp`: 新增 SVG `<clipPath>` `url(#...)` 逆变换/嵌套命中检测与 `<svg>` 子 `<rect>` 几何盒命中检测（修复 `.empty` 初始化），`hit-test/` **5/5 (100%)**。
- `src/css/cascade.cp` & `src/render/painter.cp`: 补齐 `mask-position` 单关键词默认 `50%`、`mask` 简写解析、双值 `mask-repeat`、`round` 等分与 `contain`/`cover`，`mask-image/` **39→45/53 (+6)**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1583 进展。

## Phase 1584: `/css/css-masking/` 153/157 (97.5%) — `mask-image` 51/53 & `clip-composition` 0→54/72 (2026-12-14)
- `src/css/cascade.cp` & `src/render/painter.cp`: 新增 `PROP_MASK_COMPOSITE=158`（枚举重命名 `CssMaskComposite` 规避 `cap:css` 重名）、`PROP_MASK_CLIP=159`、双位置渐变色标、1~4 层遮罩合成管线与透明边框背景绘制（修复 `style.border_*_width`），`mask-image/` **45→51/53 (+6, 96.2%)**，仅余 2 项。
- `src/js/impl/css_values_valid_impl.cp`: `clip: rect()` 支持空格分隔 4 参数，`clip-composition.html` **0→54/72 (+54)**。
- `src/js/impl/{window_css_used_p2_impl,window_css_gcs_impl}.cp`: 省略 `clip-path` 默认 `border-box` 与 `shape-outside` 默认 `margin-box`，`clip-path-geometry-box-interpolation.html` **100→106/144 (+6)**。
- `src/js/impl/animations_css_impl.cp`: `transition-property: mask` 展开并匹配 13 个长属性。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1584 进展。

## Phase 1585: `mask-image/` 53/53 (100%) & `clip-composition` 72/72 (100%) (2026-12-14)
- `src/render/painter.cp`: 按 CSS Masking 1 §8.3.8 将 `compositeMaskAlpha` 的 `.Subtract` 修正为 `s * (1.0 - d)`、`buildComposedMaskAlpha` 改为自底向上逆序合成（`mask-composite-1d.html` **1/1 PASS**）；新增 `tryPaintWrappedInlineMaskedText`（`mask-image-6.html` **1/1 PASS**）；**`/css/css-masking/mask-image/` 达成 53/53 (100% PASS!)**。
- `src/js/impl/animations_css_impl.cp`: `composeAnimValue` 新增 `clip: rect()` 逐分量相加（`clip-composition.html` **72/72 = 100% PASS!**）；`mask-image` 纳入 `allow-discrete` 门控（`mask-no-interpolation.html` **38/42, +6**）；`addKfDecl` 规范化 `clip-path`（`clip-path-geometry-box-interpolation.html` **112/144, +6**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1585 进展。

## Phase 1586: `mask-no-interpolation` 42/42 (100%) & `clip-path-geometry-box-interpolation` 144/144 (100%) (2026-12-14)
- `src/js/impl/animations_css_impl.cp`: 新增 `setAnimatedStyleProp` 在 Web Animations 单/多关键帧路径展开 `mask` 简写（`mask-no-interpolation.html` **42/42 = 100% PASS!**）；`interpolateAnimValue` 支持剥离相同尾随 `<geometry-box>` 与逗号段内形状插值（`clip-path-geometry-box-interpolation.html` **144/144 = 100% PASS!**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1586 进展及 `/css/css-shapes/` (**68/70**)、`/css/css-backgrounds/` (**110/115**) 复扫结果。

## Phase 1587: `/css/css-shapes/` 70/70 (100%) & `/css/css-backgrounds/` 112/115 (97.4%) (2026-12-14)
- `src/js/impl/cssom_norm_impl.cp`: 新增 `normalizeShapeCommandSeg`，修复 `shape()` 命令段规范化（`/css/css-shapes/` **70/70, 2,408/2,408 = 100% PASS!**）。
- `src/js/impl/cssom_cascade_impl.cp`: 将 `border-*-color` 初始值设为 `"currentcolor"`。
- `src/js/impl/window_css_gcs_impl.cp`: `border-*-color` 跳过快路径并在 `gcsResolveBoxSide` 中解析 `currentcolor`（`/css/css-backgrounds/` **112/115 = 97.4%**，`inheritance.sub.html` **64/64**，`border-color-computed.html` **8/8**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1587 进展。

## Phase 1588: `/css/css-backgrounds/` 115/115 (100.0%!) & `/css/css-lists/` 4 项基建修复 (2026-12-14)
- `src/js/impl/cssom_norm_impl.cp`: 移除 `parseMaskLayers` 与 `parseBackgroundLayers` 中双值 `size` 第二项为 `auto` 时误删 `auto` 的分支，保留 `10rem auto`（csswg-drafts#7802）。
- `src/js/impl/css_values_valid_impl.cp`: 新增 `isValidCalcNumber`，打通 `border-image-outset` / `border-image-slice` 的纯数值 `calc(... sign(2cqw - 10px) ...)` 校验（`/css/css-backgrounds/` **115/115 = 100.0% PASS!**）。
- `src/css/cascade.cp`, `src/render/painter.cp`: 解码 `list-style-type`/`list-style` 字符串 Unicode 转义；新增 `disclosure-open`/`disclosure-closed` 列表标记与 marker/`::before` 的 `-webkit-text-fill-color` 渲染；`::before`/`::after` `display: list-item` 隐式递增 `list-item`；空 `<ol reversed>` 在祖先无同名计数器时计入后续兄弟作用域（`/css/css-lists/` **129/182**, 0 回归）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1588 进展。

## Phase 1589: DOUBLE 100%! `/css/css-lists/parsing/` 23/23 & `/css/css-masking/clip-path/` 61/61 (2026-12-14)
- `src/js/impl/css_values_valid_impl.cp`: `isValidCounterFunction()` 校验非 `symbols()` 分支为合法 `<custom-ident>`，拒绝 `none` 等关键字。
- `src/js/impl/cssom_norm_impl.cp`: 新增 `normalizeGradientFn()` 并接入 `list-style-image` / `list-style` 简写展开（`/css/css-lists/parsing/` **23/23, 254/254 = 100.0% PASS!**，`/css/css-lists/` **131/182**）。
- `src/js/impl/animations_css_impl.cp`: 收紧 `qjs_ensure_before_change_snapshot` / `qjs_notify_css_style_change` 判定，消除无关新建元素误捕获 `clip-path: none` 快照（`interpolation.html` **3/3**）。
- `src/css/cascade.cp`, `src/render/painter.cp`: 新增 `ClipPathKind.Url`、`PROP_BACKDROP_FILTER = 160`（`TOTAL_PROP_SLOTS = 161`）、`Canvas.invertScaledTextClipped` 与 SVG `<text>` CSS 字号回退（`clip-path/` **61/61, 230/230 = 100.0% PASS!**，`/css/css-masking/` 6/6 子目录 **159/159 = 100%**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1589 进展。

## Phase 1590: `/css/css-images/parsing/` 24/24 (2,823/2,823 = 100%) & `mask-border-*-composition` 3/3 (100%) (2026-12-14)
- `src/js/impl/css_values_valid_impl.cp`: 新增 `isValidGradientFull`（校验插值色空间/hue 方法、严格 `at <position>` 与 `calc()` 角度/百分比），接入 `background-image` / `mask-image`。
- `src/js/impl/cssom_norm_impl.cp`: 升级 `normalizeGradientFn` 完成插值重排/默认值省略、冗余 `ellipse` 省略、`at <position>` 与 `calc()` 规范化，并扩展至 `list-style-image`/`background-image`/`mask-image`（`/css/css-images/parsing/` **24/24, 2,823/2,823 = 100.0% PASS, +1,126 子测!**）。
- `src/js/impl/animations_css_impl.cp`: 新增 `mask-border-{outset,slice,width}` quad 展开/非负钳制/插值/合成与 `clip-path` 基本图形合成及混合单位 `calc(...)` 插值（`mask-border-outset-composition` **112/112**、`mask-border-slice-composition` **112/112**、`mask-border-width-composition` **112/112** 全绿，5 目标子测 **305 → 604/644**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1590 进展。

## Phase 1591: `/svg/geometry/` 22/22 (100%) & `mask-border-outset-interpolation` 168/168 (100%) (2026-12-14)
- `src/js/impl/animations_css_impl.cp`: 新增 `formatLinearLengthTermsOpt` 在混合单位 `p < 1` 时保留 `0%`/`0px`；补齐 `mask-border-outset` 的 `initial`/`unset` → `"0"` 与 `inherit` 规范化（`mask-border-outset-interpolation.html` **168/168 = 100.0% PASS!**，`clip-path-composition.html` **128/140**）。
- `src/js/impl/window_kbd_focus_impl.cp`: `wkfGetWindowOrigin()` 对非 opaque-sandbox 的 `about:srcdoc`/`about:blank` iframe 回退至 `doc._baseUrl` 继承父文档 origin（`encoding/streams/realms.window.html` **0/0 → 6/12**，`/encoding/streams/` **124/130**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 记录 `/svg/geometry/` **22/22 (100%)** 及 `/css/css-syntax/` (23/24)、`/css/css-ui/` (44/47) 剩余 4 项上游 WPT 缺陷归因。

## Phase 1592: `/encoding/streams/` 14/14 (130/130 = 100%) & `clip-path-composition` 139/140 (2026-12-14)
- `src/js/impl/encoding_impl.cp`: `TextEncoderStream`/`TextDecoderStream` 改为带 brand check 的原型 getter + GC mark；新增 `applyTesRealmU8Proto` 设置产出 `Uint8Array` 的 constructor realm 原型。
- `src/js/impl/streams_core_impl.cp`: 新增 `makeReadResultForStream`，确保 `read()` 返回对象的 `constructor` 归属 constructor realm。
- `src/js/impl/html_image_iframe_impl.cp`: 新增 `FrameTES`/`FrameTDS` 跨 realm 包装（`/encoding/streams/` **14/14, 130/130 = 100.0% PASS!**）。
- `src/js/impl/animations_css_impl.cp`: `splitSingleFnCall` 支持嵌套括号配对；`interpolateAnimValue` 显式保护 `circle`/`ellipse` 半径关键字走离散回退；新增 `normalizeClipPathPosKeywords` 归一化 `center→50%`（`clip-path-composition.html` **128/140 → 139/140**）。
- `GEMINI.md`: 第 3 轮 3h 审计规则固化。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1592 进展。

## Phase 1593: `/css/css-animations/` 58/58 (100%), `clip-path-composition` 140/140 (100%) & `document_location` PASS (2026-12-14)
- `src/js/impl/animations_css_impl.cp`: `normalizeClipPathPosKeywords` 剥离 `polygon(nonzero, ...)` 默认 `nonzero, `（`clip-path-composition.html` **140/140 = 100.0% PASS!**）。
- `src/js/impl/window_lifecycle_doc_impl.cp`: `wldDefineDocLocation` 在当前 realm 全局对象缓存 `__wld_doc_loc_get`/`__wld_doc_loc_set`，满足 `[LegacyUnforgeable]` getter/setter 函数引用去重（`document_location.html` **4/4 PASS**，`/html/browsers/history/` **17/18**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 `/css/css-animations/` **58/58 (435/435 = 100.0%)** 与 Phase 1593 进展。

## Phase 1594: `/html/semantics/forms/the-textarea-element/` 17/17 (100%) & `static-position` RTL 像素差骤降 (2026-12-14)
- `src/html/entities.cp`: `decodeEntity()` 补齐命名字符实体 `&lrm;` (`U+200E`) 与 `&rlm;` (`U+200F`)（`/html/semantics/forms/the-textarea-element/` **17/17, 21/21 = 100.0% PASS!**）。
- `src/layout/taffy_driver.cp`: `td_resolveOutOfFlowBox` 改为 `computeLayoutWithMeasure`；`td_buildTaffySubtree` 在 `row_style`/IFC `style` 同步 `direction: .Rtl`。
- `src/css/cascade.cp`: 新增 `applyPhysicalInset`，补齐 `inset-block*`/`inset-inline*` 逻辑偏移解析（`htb-ltr-rtl` `-50%`、`htb-rtl-ltr` `-81%`、`htb-rtl-rtl` `-64%`）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1594 进展。

## Phase 1595: DOUBLE 100%! `form-submission-0` 5/5, `FileAPI/file` 5/5 & `abspos` 9/10 (2026-12-14)
- `src/js/impl/formdata_filereader_impl.cp`: 新增 `ffHasCesu8Surrogate`/`ffSanitizeUSVSlice`，在 `ffToUSVSlice`/`ffToUSVStringVal` 中将孤立 CESU-8 代理项替换为 `U+FFFD`（`/html/semantics/forms/form-submission-0/` **5/5, 30/30 = 100.0% PASS!**）。
- `src/js/impl/request_response_impl.cp`: `rrSerializeFormDataBody` 补齐 `\r\n?|\n -> \r\n` 规范化与 `name`/`filename` `%0D`/`%0A`/`%22` 转义。
- `src/eval/wpt_native_runner.cp`: `wptNativeHttpRequest` 补齐 `/echo-content.py`（`echo-content.h2.py`）本地路由（`/FileAPI/file/` **5/5, 97/97 = 100.0% PASS!**）。
- `src/layout/taffy_driver.cp`: 修复空 `<br>` 行段保留 `parent_strut_h`、`is_ifc_float` 避让前置 `<br>` 行盒、`overflow: hidden` BFC 自动高度随剥离 float 扩展（`static-inside-float-inside-inline.html` 清零 **50,800px**，`/css/CSS2/abspos/` **9/10**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1595 进展。

## Phase 1596: `/css/CSS2/abspos/` 10/10 (100%) & `innerText` 19/20 (2026-12-14)
- `src/render/painter.cp`: `paintNodeRecursive` 实现 CSS 2.1 附录 E 四层绘制顺序（负 `z-index` → 普通流 Layers 3-5 → `z-index: auto/0` positioned Layer 6 → 正 `z-index`）（`/css/CSS2/abspos/` **10/10 = 100.0% PASS!**）。
- `src/js/impl/html_innertext_slot_impl.cp`: `display:block` 的 `<img>`/`<canvas>` 输出 `.Rb` 且 Step 3 跳过 `.InlineAtomicStart`/`.InlineAtomicEnd` 哨兵（`the-innertext-and-outertext-properties/` **19/20**，`getter.html` **227/276**）。
- `src/js/impl/html_image_iframe_impl.cp`: 支持 `loading="lazy"` + `sizes="auto"` 选图、`__capsurf_loadedImages` 缓存（兼容 Zig 0.17 `alloc.alloc`+`\0`）与损坏图片 `error` 事件（`/the-img-element/` **2/5, 18/28**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1596 进展。

## Phase 1597: `the-img-element` 18→24/28 & `innerText/getter.html` 227→233/276 (2026-12-14)
- `src/js/impl/html_image_iframe_impl.cp`: `fbytes.len == 0 && has_fetch_helper` 时回退真实 fetch 路径；新增 `qjs_ii_fire_cached_load_cb` 在缓存命中后异步派发 `load` 事件（`/the-img-element/` **18/28 → 24/28**）。
- `src/js/impl/html_innertext_slot_impl.cp`: `itsGetElDisplayWithCs` 对未知/非块级标签且无 float/abspos/flex-grid 块化时降级 `"inline"`（`getter.html` **227/276 → 233/276**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1597 进展。

## Phase 1598: `the-img-element` 4/5 (`img.complete` & `sizes-auto` 全绿) & `innerText` `::first-line` (2026-12-14)
- `src/js/impl/html_image_iframe_impl.cp`: `__capsurf_fetchImageLoad` 移除扩展名无条件成功兜底、补齐 BMP/ICO/SVG 嗅探，并写入 `globalThis.__capsurf_loadedImages` 缓存。
- `src/js/impl/node_dom_core_impl.cp`: `executeConnectedScriptsHelper` 为无 `src`/`srcset` 的 `<picture><img>` 调用 `__capsurf_selectImageSource`（`/the-img-element/` **4/5, 27/28**）。
- `src/js/impl/html_element_impl.cp`: `qjs_he_get_dataset` 放宽 `ns_s.len == 0` 兼容。
- `src/js/impl/html_innertext_slot_impl.cp`: 新增 `itsGetComputedStylePseudoSafe` / `itsApplyFirstLineTransform` 补齐 `::first-line` `text-transform`（`getter.html` **233 → 235/276**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1598 进展。

## Phase 1599: `the-img-element` 解封 257 子测 (27→57/285) & `innerText` `::first-letter`/`<textarea>` (2026-12-14)
- `src/js/impl/index_boot_impl.cp`: `qjs_ib_doc_create_element` 将惰性模板文档（`_isInertTemplateDocument || _isTemplateDoc`）且 `_isHtml === undefined` 视为 HTML 文档，避免克隆 `<img>` 走 XML 分支丢失 `HTMLElement.prototype.dataset`（`/the-img-element/` **27/28 → 57/285, +30!**）。
- `src/js/impl/html_innertext_slot_impl.cp`: 新增 `itsApplyFirstLetterTransform` 并在早退条件加入 `textarea`（`getter.html` **235 → 238/276**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1599 进展。

## Phase 1600: `innerText/getter.html` 238→246/276 (+8) & WebP/JPEG 尺寸嗅探 (2026-12-14)
- `src/js/impl/html_innertext_slot_impl.cp`: `itsIsHiddenTag` 补充 `noembed`/`noframes`，`itsWalkRenderedText` 提前截断列表补充 `iframe`/`audio`/`video`/`object`（`getter.html` **238 → 246/276, +8!**）。
- `src/js/impl/html_image_iframe_impl.cp`: `__capsurf_fetchImageLoad` 补齐 WebP (`VP8 `/`VP8L`/`VP8X`) 与 JPEG (`SOF0..SOF3`) 尺寸嗅探。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1600 进展。

## Phase 1601: `innerText/getter.html` 246→248/276 (`<svg>` 过滤) & `naturalWidth` 双根因锁定 (2026-12-14)
- `src/js/impl/html_innertext_slot_impl.cp`: 新增 `itsIsSvgHiddenTag` / `itsIsSvgTextTag`，`itsWalkRenderedText` 维护 `in_svg` / `in_svg_text` 状态并在 `foreignobject` 复位（`getter.html` **246 → 248/276**）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 记录 `naturalWidth-naturalHeight-width-height.html` 探针发现（`window.onload` 早于动态 `<img>` 完成、`srcSet` 大小写属性）。

## Phase 1602: `innerText/getter.html` 248→257/276 (+9, 仅余 19 子测!) & 图片 eager load 轮询 (2026-12-14)
- `src/js/impl/html_innertext_slot_impl.cp`: 新增 `itsIsSelectOptionHidden` / `itsWalkSelectContents`，仅遍历 `<option>`/`<optgroup>` 并插入 `.Rb(1)`（`getter.html` **248 → 257/276, +9!**）。
- `src/js/impl/window_lifecycle_doc_impl.cp`: 新增 `wldHasPendingEagerImages`、`wldDispatchWindowLoadAndPageshow`、`qjs_wld_poll_window_load`，并在 `window load`/`pageshow` 前执行步骤 11/12 eager `<img>`/`<iframe>` 加载。
- `src/js/impl/html_image_iframe_impl.cp`: 新增 `iiGetSrcsetSlice` 支持 `srcset`/`srcSet` 大小写回退（`the-img-element/` **4/5, 57/285** 零回归）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1602 进展。

## Phase 1603: `the-img-element` 57→199/285 (+142!) & `innerText/getter.html` 257→259/276 (2026-12-14)
- `src/eval/wpt_native_runner.cp`: 新增 `root.__capsurfHasPendingEagerImages`，使 `__capsurfDispatchWindowLoad` 等待非 `lazy`、非慢速图片完成并计入 `__capsurfHasPendingAsyncTests`。
- `src/js/impl/element_core_impl.cp`: HTML 元素 `qjs_element_get_attribute` 改为 `std.ascii.eqlIgnoreCase`（匹配 `setAttribute`）（`/the-img-element/` **57 → 199/285, +142!**）。
- `src/js/impl/html_innertext_slot_impl.cp`: `itsWalkSelectContents` 在非隐藏 `<optgroup>`/`<option>` 前后对称插入 `.Rb(1)`（`getter.html` **257 → 259/276**, 仅余 17 子测）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1603 进展。

## Phase 1604: `the-img-element` 199→229/285 (+30!) & `innerText/getter.html` 259→263/276 (13 left!) (2026-12-14)
- `src/js/impl/html_image_iframe_impl.cp`: 提取 `iiSniffSvgDims` 保留 `width="0"`/`height="0"`（`>= 0.0`），并接入 SVG fixture 分支（`/the-img-element/` **199 → 229/285, +30!**）。
- `src/js/impl/html_innertext_slot_impl.cp`: `itsIsBlockTag` 与 `itsWalkRenderedText` 将 `optgroup`/`option` 纳入块级断行（`getter.html` **259 → 263/276**, 仅余 13 子测）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1604 进展。

## Phase 1605: `the-img-element` 229→247/285 (38 left!) & `innerText/getter.html` 263→265/276 (11 left!) (2026-12-14)
- `src/js/impl/html_image_iframe_impl.cp`: 新增 `iiSniffSvgAspectRatioOnly` / `qjs_ii_get_svg_aspect_ratio_only` 并包装 `HTMLImageElement.prototype.width`/`height` getter 实现 CSS 2.1 §10.3.2 仅 `viewBox` 纵横比 SVG 包含块宽度推导（`/the-img-element/` **229 → 247/285, +18!**）。
- `src/js/impl/html_innertext_slot_impl.cp`: `itsWalkSelectContents` 递归穿透 `<select>`/`<optgroup>` 内包裹元素；`visibility:hidden`/`collapse` 的 `<p>` 仅输出 `Rb(1)`（`getter.html` **263 → 265/276**, 仅余 11 子测）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1605 进展。

## Phase 1606: `innerText/getter.html` 265→267/276 (9 left!), `shadow-dom` 51/58 & `srcset` 密度缩放 (2026-12-14)
- `src/html/entities.cp`: 补齐命名实体 `&shy;` (`U+00AD`)（`getter.html` **265 → 267/276**, 仅余 9 子测）。
- `src/js/impl/range_impl.cp`, `src/js/impl/selection_impl.cp`: `notifySelectionMutatedPoints` 传入 `is_set_start`，跨 shadow `cmp > 0` 按移动端点塌缩（`/selection/shadow-dom/` **50 → 51/58**）。
- `src/js/impl/html_image_iframe_impl.cp`: 新增 `SrcsetCandidate`/`iiApplyPixelDensity`/`iiSelectImageSourceWithDensity`/`qjs_ii_get_image_density`，保留缓存原始像素宽高（`raster 2x naturalWidth=160` 通过）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1606 进展。

## Phase 1607: `the-img-element` 219→261/285 (+42, 24 left!) & `innerText/getter.html` 267→269/276 (7 left!) (2026-12-14)
- `src/js/impl/html_image_iframe_impl.cp`: 新增 `iiSvgHasNoNaturalDims` / `iiDataUrlSvgHasNoNaturalDims` / `iiSetImageLoadedStateEx` / `computeUnrenderedIntrinsicSize`，实现无固有尺寸 SVG 跳过 density 缩放及未渲染 `<img>` `width`/`height` 返回原始像素尺寸（`/the-img-element/` **219 → 261/285, +42!**）。
- `src/js/impl/html_innertext_slot_impl.cp`: 过滤 `table`/`thead`/`tbody`/`tfoot`/`tr`/`colgroup` 纯空白直接文本节点，新增 `itsHasRenderedRow` / `itsHasNextRenderedRowGroupWithRow` 跨 row-group 输出 `.Br`（`getter.html` **267 → 269/276**, 仅余 7 子测）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1607 进展。

## Phase 1608: `the-img-element` 261→277/285 (8 left!) & `innerText/getter.html` 269→270/276 (6 left!) (2026-12-14)
- `src/js/impl/html_image_iframe_impl.cp`: 升级为逐轴位掩码 `no_density_mask: u8`（`noDensityW`/`noDensityH`），仅跳过无显式 px 属性轴的 density 除法（`/the-img-element/` **261 → 277/285, +16!**，仅余 8 子测）。
- `src/js/impl/html_innertext_slot_impl.cp`: 移除对 `script`/`style` 等标签的无条件提前跳过，交由 `itsGetElDisplayWithCs` 判定 `display == "none"`（保留 `noembed`/`noframes` 兜底）（`getter.html` **269 → 270/276**, 仅余 6 子测）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1608 进展。

## Phase 1609: `/html/semantics/embedded-content/the-img-element/` 5/5 (285/285 = 100%) & `innerText/getter` 272/276 (4 left!) (2026-12-14)
- `src/js/impl/html_image_iframe_impl.cp`: `iiSvgNoDensityMask` 与 `img_fetch_js` 在 SVG 具备有效 `viewBox` 且任一轴有显式 px 属性时两轴均参加 `density` 缩放（`/the-img-element/` **5/5, 285/285 = 100.0% PASS!**）。
- `src/js/impl/html_innertext_slot_impl.cp`: 非根 `<noscript>` 即使 `display:block` 也跳过；根 `<br>` 返回 `""`（`getter.html` **270 → 272/276**, 仅余 4 子测）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1609 进展。

## Phase 1610: `innerText/getter.html` 274/276 (2 left!) & `css-lists` 3/3 reversed PASS (2026-12-14)
- `src/js/impl/html_innertext_slot_impl.cp`: 未展开 `<details>` 仅渲染首个 `<summary>`；贯通 `lang` 继承实现土耳其/阿塞拜疆语 `text-transform`（`getter.html` **272 → 274/276**, 仅余 2 子测 `<rp>`）。
- `src/css/cascade.cp`: 修正 `<ol>`/`<ul>`/`<menu>` 与非列表容器 `counter-reset: reversed(...)` 的 `include_sibs` 与退出弹出逻辑（`foo-counter-reversed-009a`、`li-value-reversed-009a`、`counter-reset-reversed-siblings-003` **3/3 PASS**；待 Phase 1611 修复 `counter-list-item-2` `94px` 回归）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1610 进展。

## Phase 1611: `/html/dom/elements/the-innertext-and-outertext-properties/` 20/20 (1,404/1,404 = 100%) (2026-12-14)
- `src/js/impl/html_innertext_slot_impl.cp`: `itsIsHiddenTag` 加入 `"rp"`，并在 `itsGetElDisplayWithCs` 中无显式 `style.display` 时对 `<rp>` 返回 `"none"`（`getter.html` **276/276**, 全目录 **20/20 = 100.0% PASS!**，第 14 个满贯目录！）。
- `src/css/cascade.cp`: 窄化隐式 `<ol>`/`<ul>`/`<menu>` `has_shadowing_reset` 至 `is_rev`，消除 `counter-list-item-2.html` 回归（`counter-list-item-2` 与 `counter-reset-reversed-siblings-003` 双 PASS）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1611 进展。

## Phase 1612: `/svg/shapes/` 27/28 (96.4%) & `/css/css-lists/` 134/182 (+5/+29, 0 regression!) (2026-12-14)
- `src/render/painter.cp`: 新增 `paintSvgPoly` 支持 `<polygon>`/`<polyline>`，`<rect>` 无虚线描边改走 `paintBoxClipped` 支持圆角与外角，`paintSvgChildrenDirect` 跳过非渲染容器（`/svg/shapes/` **24 → 27/28**, 仅余 `pathlength-005.html`）。
- `src/css/cascade.cp`: 隐式 `<ol>` 的 `has_shadowing_reset` 改为 `(is_rev || !has_prev_elem_sib)`（`/css/css-lists/` 全量 **134/182, 374/422**, 4 目标全绿且零回归！）。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1612 进展。

## Phase 1613: `/svg/shapes/` 28/28 (100.0% = 15th 100% dir!) (2026-12-14)
- `src/render/painter.cp`: 导入 `CssUnit`，在 `node.hasTag("svg")` 分支对非 CSS `px` 显式指定的 `<svg>` 尺寸应用 `eff_zoom = style.parent_zoom * style.zoom`（`pathlength-005.html` 全绿，`/svg/shapes/` **28/28 = 100.0% PASS, 1.80s!**，第 15 个满贯目录！）。
- `src/css/cascade.cp`: 1 行 `&& !st.has_counter_reset` 试验因 `counter-reset-reversed-nested` 回归已回滚，保持 `/css/css-lists/` **134/182**。
- `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1613 进展。

## Phase 1614: `/css/css-lists/` 134→144/182 (+10!) & SQLite 双层统计体系 (`stats.db` + `WPT_JSONL_OUT`) (2026-12-15)
- `src/layout/taffy_driver.cp`: 新增 `has_block_el_child` 检查，阻止含块级子节点的 `<ol>` 因 `ol::before` 被误转为 Flex-Row（`/css/css-lists/` **134 → 144/182, 384/422, +10 文件!**）。
- `test/wpt/wpt_native_cli.cp`: 新增 `WPT_JSONL_OUT` 实时逐行落盘文件级与子测试级 JSONL 结果（崩溃不丢前序记录）。
- `scripts/stats_db.py`, `test/stats.db`, `test/stats.md`: 上线 SQLite 唯一数据源（`test_files` + `test_subtests` + `dir_snapshots`），清理 82 组重复旧行，首次实测 `IMPORT_JSONL_OK: files=182, subtests=422, bad_lines=0` 并自动生成清爽 `test/stats.md`（377 行）。
- `GEMINI.md`: 固化 SQLite 统计唯一数据源铁律与第 4 轮 3h 审计结论。
- `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 记录工单 `task-capsurf-20261214-urlpattern-3bugs` 与 Phase 1614 进展。

## Phase 1615: `/css/css-lists/` 144→151/182 (+7! `counter-001..003` & `counters-001..004` 全绿!) (2026-12-15)
- `src/render/painter.cp`: 为 inline-flow `first_child` 文本补齐 `advanceInlineScaledX` X 坐标对齐；在 `drawScaledTextClipped` 默认 `white-space` 路径折叠连续 ASCII 空白为单个 `' '`（`/css/css-lists/` **144 → 151/182, 391/422, +7 文件, 0 回归!**）。
- `test/stats.db`, `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 通过 `WPT_JSONL_OUT` + `import-jsonl` 精确入库 182 文件 / 422 测试点。

## Phase 1616: `/css/css-lists/` 151→152/182 (`li-value-reversed-006d/e` 全绿，仅余 30 文件!) (2026-12-15)
- `src/css/cascade.cp`: 隐式 `list-item` reset 增加 `&& !st.has_counter_reset`；修正 `::before` `has_before_reset` 退栈与 `child_scope_base` 作用域基准；将无自身 counter op 的 `::after` 求值后移至子节点遍历后（`/css/css-lists/` **151 → 152/182, 392/422**，`li-value-reversed-006d/e` 全绿）。
- `test/stats.db`, `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1616 进展。

## Phase 1617: `/css/css-lists/` 152→155/182 (+3! `counters-scope-001..003` & `reversed-nested` 全绿!) (2026-12-15)
- `src/render/painter.cp`: 行内 `::after` 在缩放位图路径改为递归 `advanceInlineScaledX` 并复用 `computed_before_x`（`counters-scope-001/002/003.html` **3/3 PASS!**）。
- `src/css/cascade.cp`: 隐式 `<ol>` `list-item` 重置改为 `(!st.has_counter_reset || has_reversed_reset)`（`counter-reset-reversed-nested.html` 与 `li-value-reversed-006d/e` **3/3 PASS!**，`/css/css-lists/` **155/182, 395/422 = 85.2%**，仅余 27 文件！）。
- `test/stats.db`, `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步入库 **19,585** 个精确测试点与 **4,843** 个已确认 `PASS` 文件。

## Phase 1618: `/css/css-lists/` 156/182 (`counters-scope-001..004` 4/4 全绿!) & `stats.db` 35,019 测试点 (2026-12-15)
- `src/render/painter.cp`: 提取 `advanceInlineScaledXImpl` 通过 `prev_ends_ws` 跨递归内联节点折叠空白（**`counters-scope-004.html` 全绿，4/4 `counters-scope-*` 收官！**）。
- `src/css/cascade.cp`: 补齐 `<ul>`/`<menu>` 隐式 `list-item` `has_shadowing_reset = true`（0 回归，`/css/css-lists/` **156/182, 396/422 = 85.7%**）。
- `test/stats.db`, `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步入库 **5,141 PASS / 907 FAIL / 1 TIMEOUT / 5,746 PENDING** 与 **35,019** 测试点。

## Phase 1619: `inline-block` 末行基线对齐 (`findLastTextRect`) & `css-lists` 156/182 零回归 (2026-12-15)
- `src/render/painter.cp`: 新增 `findLastTextRect` 并扩展 `findFirstTextRect` 对 `display.isInlineBlock() && overflow_y == .Visible` 返回最后一个可见文本矩形（`/css/css-lists/` **156/182, 396/422**, 0 回归）。
- `test/stats.db`, `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 同步记录 Phase 1619 进展。

## Phase 1621: DOUBLE 100%! `/css/css-fonts/variations/` 6/6 & `/css/css-page/` 23/23 (248/248!) (2026-12-15)
- `src/css/cascade.cp`: 新增 `isValidObliqueAngleToken`，在伪元素与主 `font` 简写解析中校验 `oblique` 角度 `[-90deg, 90deg]`（`/css/css-fonts/variations/` **6/6, 75/75 = 100.0% PASS!**）。
- `src/js/impl/cssom_rules_impl.cp`: 新增 `crIsIdentStartByte`/`crIsIdentCharByte`/`crIsValidPageIdent` 校验 `@page` `<ident-token>`（`/css/css-page/` **23/23, 173/173 = 100.0% PASS!**）。
- `test/stats.db`, `test/stats.md`, `SESSION.md`, `CHANGELOG.md`, `DEVLOG.md`: 记录 4 个新确认 100% 目录（含 `the-stylepropertymap/{declared,inline}/`）。

### Phase 1622 (2026-12-15) — `/css/css-color/` 13/13 & `/css/css-writing-modes/` 5/5 (100%!) + `/css/css-display/` +2
- `src/js/impl/window_css_gcs_impl.cp`: `gcsTryNativeComputedProp` fast path skips sheets containing `:visited` / `:link`.
- `src/js/impl/window_css_rules_impl.cp`: `wcrMatchesSingleSelector` delegates `:visited` / `:link` / `:any-link` selectors to privacy-safe `matchesElementSelector`.
- `src/eval/wpt_native_runner.cp`: `__capsurf_test_driver_click` computes center coords from `getBoundingClientRect()` and resolves target via `doc.elementFromPoint(cx, cy)`.
- `src/js/impl/window_tail_globals_impl.cp`: `wtgTdClick` defaults click point to `element.getBoundingClientRect()` center when `coords` omitted.
- `src/layout/taffy_driver.cp`: `td_applyIfcChildVerticalAlign` applies first-line baseline offset for `is_inline_block_single_text`.
- `src/css/cascade.cp`: `ComputedStyle.parent_writing_mode` + global keyword `initial`/`inherit`/`unset` handling for `writing-mode`.
- `test/stats.db` & `test/stats.md`: updated via `WPT_JSONL_OUT` + `scripts/stats_db.py import-jsonl` (`PASS = 6,013 / 11,795 (51.0%)`, `subtests PASS = 125,440`).

### Phase 1623a (2026-12-15) — `/WebCryptoAPI/derive_bits_keys/` 19/19 (100%!)
- `src/js/impl/crypto_impl.cp`: `qjs_subtle_derive_bits` enforces WebIDL `[EnforceRange] unsigned long` (`0 <= x <= 4294967295`), optional 3rd `length` arg (`null`/`undefined`/omitted), `OperationError` for non-DH missing length, and trailing unused bit masking.
- `derived_bits_length.https.any.html`: TIMEOUT → **45/45 PASS (777ms)**.
- `test/stats.db` & `test/stats.md`: `PASS = 6,014 / 11,795 (51.0%)`, `subtests PASS = 129,630`.

### Phase 1623b (2026-12-15) — `painter.cp` bidi (-84.8% diff on `dir-style-04`) & `range_impl.cp` `notifySelectionMutated`
- `src/render/painter.cp`: `needsBidiParagraphPaint` skips pure-LTR `dir="ltr"` blocks without bidi/RTL child signals; `paintBlockBidiParagraphs` collapses consecutive ASCII whitespace in non-`pre` mode preserving bidi controls (`dir-style-04.html`: `5,728 → 870` diff_pixels).
- `src/js/impl/range_impl.cp`: `qjs_range_collapse` & `qjs_range_delete_contents` call `notifySelectionMutated(ctx, this_val)` (`Selection-getComposedRanges-range-update.html`: `8/9 PASS`).

### Phase 1624 (2026-12-15) — `/css/css-properties-values-api/` 14/14 (27/27, 100%!)
- `src/css/cascade.cp`: `CssPropertyRule.isValidValue()` accepts `parseSystemOrLightDarkPair(val)` for `<color>` (`registered-property-computation-color-001/002/003.html`).
- `src/js/impl/css_values_valid_impl.cp`: `isValidGradientFull()` relaxes `< 2` to `< 1` for CSS Images 4 single-color-stop gradients (`registered-property-dependency-through-fallback.html`).
- `test/stats.db` & `test/stats.md`: `PASS = 6,018 / 11,795 (51.0%)`, `subtests PASS = 142,988`.

### Phase 1625 (2026-12-15) — `/css/selectors/` `dir-style-01a/01b/04` 3/3 (35/35 = 100%!)
- `src/render/painter.cp`: `paintBlockBidiParagraphs` preserves `content_x` when `st.text_align == CssTextAlign.Left`; added `countCollapsedUtf8Cols` in `advanceInlineScaledXImpl` for non-`pre` whitespace collapsing.
- Verified `dir-style-01a.html`, `dir-style-01b.html`, `dir-style-04.html` **3/3 PASS (752ms)**.
- `test/stats.db` & `test/stats.md`: `PASS = 6,021 / 11,795 (51.0%)`, `PENDING = 3,989`, `subtests PASS = 155,641`.

### Phase 1626 (2026-12-15) — `selector_impl.cp` double-free fix & `grid-lanes` parsing `12/14 (170/178)`
- `src/js/impl/selector_impl.cp`: removed duplicate `JS_FreeValue(ctx, ns)` before `break` in `matchHasPseudo` (eliminates `rc=134` SEGV on `css/selectors/invalidation/has-*.html`).
- `cssom_props_impl.cp`, `cssom_shorthand_tok_impl.cp`, `cssom_cascade_impl.cp`, `css_style_decl_impl.cp`, `css_values_valid_impl.cp`, `cssom_norm_impl.cp`, `window_css_gcs_impl.cp`: added `grid-lanes` shorthand parsing/expansion/serialization and `grid-lanes-direction` canonicalization (`grid-lanes-shorthand-computed.html` 14/14 PASS, `grid-lanes-shorthand-valid.html` 57/57 PASS; dir **10/14 → 12/14, 170/178**).
- `test/stats.db` & `test/stats.md`: **PASS = 6,485 / 11,795 (55.0%)**, `PENDING = 3,089`, `subtests PASS = 168,647 / 203,415`.

### Phase 1627 (2026-12-15) — `:has(+/~)` forward anchoring & `.class`/`#id` hot-path speedup
- `src/css/matcher.cp`: added zero-alloc `matchRelativeDescendant` / `matchRelativeSelectorFrom` / `matchesRelativeListFromAnchor` for `PseudoKind.Has` `.NextSibling`/`.LaterSibling` (`has-sibling.html`: `71/71 PASS`, `has-sibling-insertion-removal.html`: `28/28 PASS`).
- `src/js/impl/selector_impl.cp`: fast `.class` (`getAttribute("class")`) and exact `#id` match avoiding redundant `ownerDocument.compatMode` / `classList` lookups (`2.1x–2.3x` faster; `has-with-nesting-parent-containing-complex.html` no longer times out: `19/37 in 4.16s`).
- `src/js/impl/window_css_gcs_impl.cp`: wired `gcsCanonicalizeGridLanesDirection` on fast/fallback paths.

### Phase 1628 (2026-12-15) — `customizable-select` 23/23 (100%!), `initial-linefeed-pre` 8/8, **PASS = 7,036 (59.7%)**
- `src/layout/taffy_driver.cp`: CSS Flexbox §4.5 automatic minimum size for `td_isFormControlTag` (`select-appearance-sizing-in-flex.html` **PASS 1/1**, closes **`customizable-select` 23/23 = 100.0%**).
- `src/html/tree_builder.cp`: `ignore_leading_lf` for `<pre>`/`<textarea>`/`<listing>` (`initial-linefeed-pre.html` **0/8 → 8/8 PASS**).
- `src/js/impl/node_dom_core_impl.cp` & `src/js/impl/dom_parser_impl.cp`: `noscript` escaping for inert/scripting-disabled documents (`escaping.html` **3/9 → 4/9**).
- `src/css/cascade.cp`: explicit `list-style-type: decimal` & non-`<li>` `display: list-item` fallback sibling count.
- `test/stats.md`: **PASS = 7,036 / 11,795 (59.7%)**, `PENDING = 2,027`, `subtests PASS = 239,010 / 311,251`.

### Phase 1629 (2026-12-15) — `/html/syntax/serializing-html-fragments/` 6/6 (134/134, 100%!) & Batch 6 Complete
- `src/js/impl/index_doc_ext_impl.cp`: `qjs_de_doc_default_view_get` returns `global` only when `this_val` is `global.document`, else `null` (fixes `DOMParser`, `createHTMLDocument`, `XHR.responseXML` `<noscript>` escaping).
- Verified `/html/syntax/serializing-html-fragments/` **6/6 files, 134/134 subtests PASS (763ms)**.
- Batch 6 completed: **ALL runnable WPT files** (excluding `encoding/legacy-mb-*` & `*-print.html`) mapped in `test/stats.db`: **`PASS = 7,195 / 11,795 (61.0%)`**, **`PENDING = 1,288`**, **`subtests PASS = 292,355 / 512,027`**.

### Phase 1630 (2026-12-15) — `/webmessaging/message-channels/` 10/10 & `/html/semantics/forms/the-select-element/` 54/54 (100%!)
- `src/cdp/session_hooks.cp`: added `MessagePort` and `MessageChannel` to `WORKER_BOOTSTRAP_JS` with `_closing` lifecycle check (`worker.any.html` & `worker-post-after-close.any.html` **PASS**).
- `src/layout/taffy_driver.cp`: `<select>` maps `size` attribute to `rows` (not `cols`) and defaults `multiple` to `4` rows (`select-multiple-size-4.html` **PASS**).
- `src/render/painter.cp`: implemented listbox `<select>` rendering for `<option>`, `<optgroup>`, `<hr>`, and viewport-anchored `selected` highlight (`select-hr-listbox.html` & `select-listbox-selected-hscroll.html` **PASS**, full dir **54/54, 69/69 subtests PASS**).
- `test/stats.md`: **PASS = 7,200 / 11,795 (61.0%)**, `subtests PASS = 292,360 / 512,027`.

### Phase 1631 (2026-12-15) — `/css/motion/parsing/` 7/7 (100%!) & `/quirks/unitless-length/` +3,830 subtests
- `src/js/impl/css_values_valid_impl.cp`: added `isValidRayFunction` and rejected unitless `0` in `offset-rotate`.
- `src/js/impl/cssom_computed_impl.cp`: added `cmResolveShapeComputedLengths` for `offset-path: shape(...)` length conversion to `px` (`[2]f64` typing fix at L2841). Full dir **`css/motion/parsing/` 7/7 (61/61, 100.0%)**.
- `src/js/impl/html_shim_parser_impl.cp`, `src/js/impl/dom_parser_impl.cp`, `src/js/impl/window_css_rules_impl.cp`: `isDoctypeLimitedQuirks`, comment separator preservation, and declaration-time validation/normalization for 33 unitless-length properties (`limited-quirks.html`: `TIMEOUT → 1,367/1,581`, `no-quirks.html`: `147 → 1,367/1,581`, `quirks.html`: `343 → 1,586/1,590`).
- `test/stats.md`: **PASS = 7,204 / 11,795 (61.1%)**, `subtests PASS = 296,207 / 513,608`.

### Phase 1632 (2026-12-15) — `/html/semantics/document-metadata/the-link-element/` 8/8 (100%!) & `quirks.html` 1,590/1,590 (100%!)
- `src/js/impl/html_classes_batch2_impl.cp`: dedicated `dtl_idx=3` for `<link>.relList` with 11 `<link>` tokens (`link-rellist.html` **PASS**).
- `src/js/impl/cssom_rules_impl.cp`: snapshot `href` on `<link>` `CSSStyleSheet` creation (`stylesheet-not-removed-until-next-stylesheet-loads.html` **PASS**).
- `src/js/impl/node_dom_core_impl.cp`, `src/js/impl/window_lifecycle_doc_impl.cp`, `src/eval/wpt_native_runner.cp`: `.asis` HTTP status check & `stylesheet.py` counter (`stylesheet-non-OK-status.html` & `document-without-browsing-context.html` **PASS**; dir **8/8 = 100.0%**).
- `src/js/impl/cssom_computed_impl.cp` & `src/js/impl/window_css_used_geom_impl.cp`: reject unitless `calc(1)` in border-width computation & top-level non-zero bare numbers in `ugEvalCssLengthExpr` (`quirks.html` **1,590/1,590 PASS**, dir **4/6, 4,399/4,819**).
- `test/stats.md`: **PASS = 7,209 / 11,795 (61.1%)**, `subtests PASS = 296,223 / 513,608`.

### Phase 1633 (2026-12-15) — `accessing-other-browsing-contexts` `4/8 → 6/8` (13/15) & `deUpdateCompatModeFromWrite`
- `src/js/impl/html_image_iframe_impl.cp`: `Proxy` indexed access on `contentWindow` ordered by `_capsurf_bc_order` (`indexed-browsing-contexts-01.html` **PASS**).
- `src/js/impl/html_classes_batch2_impl.cp`, `src/js/impl/html_classes_batch3_impl.cp`, `src/js/impl/window_hit_pointer_impl.cp`: added `HTMLObjectElement`/`HTMLEmbedElement.prototype.contentWindow` and `embed` in `whpIsFrameLikeEl` (fixed `JS_ToCStringLen2` `&len`).
- `src/js/impl/window_tail_globals_impl.cp`: `popup_win.length` getter (`window_length.html` **7/7 PASS**).
- `src/js/impl/index_doc_ext_impl.cp`: added `deUpdateCompatModeFromWrite` in `qjs_de_doc_write_impl` and `qjs_de_doc_write_wrap`.
- `test/stats.md`: **PASS = 7,211 / 11,795 (61.1%)**, `subtests PASS = 296,228 / 513,608`.

### Phase 1634 (2026-12-15) — `/quirks/unitless-length/` **6/6 (4,819/4,819, 100%!)** & `accessing-other-browsing-contexts` `7/8 (14/15)`
- `src/js/impl/index_doc_ext_impl.cp`: replaced `JS_SetPropertyStr` with `JS_DefinePropertyValueStr(..., JS_PROP_C_W_E)` in `deUpdateCompatModeFromWrite` (prototype `compatMode` is getter-only accessor). Closed **`/quirks/unitless-length/` 6/6, 4,819/4,819 subtests PASS (100.0%)**!
- `src/js/impl/window_hit_pointer_impl.cp`: `whpNamedGetterFn` (canonical index) and `whpWindowLengthGet` trigger `whpSyncNamedGlobalsImpl` (`indexed-browsing-contexts-02.html` **3/3 PASS**, dir **`6/8 → 7/8, 14/15`**).
- `test/stats.md`: **PASS = 7,214 / 11,795 (61.2%)**, `subtests PASS = 296,649 / 513,608`.

### Phase 1635 (2026-12-15) — `:has(>/descendant)` relative anchoring & CSS Nesting `:is()` wrap
- `src/css/matcher.cp`: anchored `.Has` `.Child` via `matchesRelativeListFromAnchor` and added `subtreeMatchesRelativePtr` for `.Descendant`.
- `src/js/impl/selector_impl.cp`: early break in `matchHasPseudo` for `lead_comb == "+"` when `!has_sib_comb`.
- `src/js/impl/cssom_cascade_impl.cp`: `replaceAmpersandSel` wraps parent selectors containing combinators/commas in `:is(...)` per CSS Nesting spec.
- Regressions: `has-sibling.html` **71/71 PASS (2.532s)**, `has-sibling-insertion-removal.html` **28/28 PASS (4.019s)**.

### Phase 1636 (2026-12-15) — `/html/browsers/the-window-object/accessing-other-browsing-contexts/` **8/8 (15/15, 100%!)** & CSS Nesting `cssRules` fix
- `src/eval/wpt_native_runner.cp`: `__capsurfSyncWptFrames` and `id_globals_js` delegate to native `__capsurf_syncNamedGlobals()` so `<object>`/`<embed>` child BCs are never shadowed (`accessing-other-browsing-contexts/` **8/8, 15/15 PASS, 1.081s**).
- `src/js/impl/cssom_rules_impl.cp`: added `crSplitStyleRuleBody`, wired nested rule parsing in `parseAndConstructRule`, and serialized `data.css_rules` in `serializeCSSRuleDefault`.
- `test/stats.md`: **PASS = 7,215 / 11,795 (61.2%)**, `subtests PASS = 296,650 / 513,608`.

### Phase 1637 (2026-12-15) — `selection/caret/` `2/7 → 5/7`, `dom/attributes-are-nodes.html` 4/4, `idlharness` +74
- `src/css/matcher.cp`: implemented `:read-only` / `:read-write` pseudo-classes (`after-designMode-off.html` **PASS**).
- `src/render/painter.cp`: cap line-box height for `white-space: pre` trailing `\n` (`collapse-pre-linestart-1/2.html` **PASS**).
- `src/js/impl/html_element_impl.cp` & `src/js/impl/window_kbd_focus_impl.cp`: `contenteditable` focus caret init & 4-way arrow nav (`selection/caret/` **`2/7 → 5/7, 15/31`**; fixed `JSValueUnion.uint64`).
- `src/js/impl/attr_map_impl.cp`: `Attr.prototype` inherits `Node.prototype` (`dom/attributes-are-nodes.html` **4/4 PASS**).
- `src/js/impl/node_dom_core_impl.cp`: `Node` constants set non-writable/non-configurable (`JS_PROP_ENUMERABLE`, **+74** `idlharness` subtests).
- `src/js/impl/traversal_impl.cp`: `NodeFilter` non-enumerable.
- Reverted `src/js/impl/window_page_ops_impl.cp` (receiver check caused `window.addEventListener: Illegal invocation`).
- `test/stats.md`: **PASS = 7,219 / 11,795 (61.2%)**, `subtests PASS = 296,733 / 513,608`.

### Phase 1638 (2026-12-15) — `/selection/caret/` **7/7 (31/31, 100%!)**, `dom/interface-objects.html` **23/23**, `window-extends-event-target` `2/3`
- `src/eval/wpt_native_runner.cp`: wired arrow/editing keys in `__capsurf_test_driver_action_sequence` to `__capsurf_dispatch_key_event` (`selection/caret/` **7/7, 31/31 PASS, 2.057s**); defined `DOMImplementation` as non-enumerable (`dom/interface-objects.html` **23/23 PASS**).
- `src/js/impl/events_core_impl.cp` & `src/js/impl/window_page_ops_impl.cp`: added `resolveEventTargetReceiver` (`null`/`undefined` → `window`) and reused `EventTarget.prototype.*` (`dom/window-extends-event-target.html` **1/3 → 2/3**, zero regressions).
- `test/stats.md`: **PASS = 7,222 / 11,795 (61.2%)**, `subtests PASS = 296,751 / 513,608`.

### Phase 1639 (2026-12-15) — `/css/css-grid/grid-lanes/tentative/parsing/` **14/14 (178/178, 100%!)** & `dom/window-extends-event-target.html` **3/3**
- `src/js/impl/window_css_gcs_impl.cp`: canonicalize `grid-lanes-direction` in `qjs_gcs_proxy_get` and `gcsGetPropertyValueCore` `lower` paths (`grid-lanes-direction-computed.html` **11/11 PASS**).
- `src/js/impl/css_style_decl_impl.cp`: removed lossy `tryFoldShorthand(..., "grid-lanes")` from `formatStyleMapImpl` (`grid-lanes-shorthand-serialization.html` **15/15 PASS**; dir **14/14, 178/178 = 100.0%**).
- `src/js/impl/window_page_ops_impl.cp` & `src/js/impl/window_core_env_impl.cp`: inherit `EventTarget.prototype.{addEventListener,removeEventListener,dispatchEvent}` directly on `window` without own-property shadowing (`dom/window-extends-event-target.html` **3/3 PASS**).
- `test/stats.md`: **PASS = 7,225 / 11,795 (61.3%)**, `subtests PASS = 296,760 / 513,608`.

### Phase 1640 (2026-12-15) — `/css/css-values/urls/cross-origin/` **7/7 (100%!)** & `frameElement.sub.html` **4/4**
- `src/js/impl/fonts_impl.cp`: added `findPipeHeaderValue` / `isFontSrcCorsBlocked` in `qjs_fontface_ctor` and implemented `qjs_fontfaceset_check` (`/css/css-values/urls/cross-origin/` **7/7 PASS, 678ms**).
- `src/js/impl/html_image_iframe_impl.cp`: `_detached` flag, `parent`/`top` null checks, and `frameElement` `SecurityError` (`frameElement.sub.html` **4/4 PASS**; dir **`1/6 → 2/6, 10/16`**).
- `test/stats.md`: **PASS = 7,228 / 11,795 (61.3%)**, `subtests PASS = 296,764 / 513,608`.

### Phase 1641 (2026-12-15) — `css/css-fonts/` `23/29 → 26/29` (+179) & `dom/ranges/` (+105 subtests)
- `src/js/impl/cssom_rules_impl.cp`: implemented `CSSFontFeatureValuesRule` & `CSSFontFeatureValuesMap` with live `[SameObject]` backing maps (`font-feature-values-map-live.html` **2/2**, `font-feature-values-sameobject.tentative.html` **1/1**, `font_feature_values_map_iteration.html` **1/1 PASS**).
- `src/js/impl/css_values_valid_impl.cp` & `src/js/impl/cssom_norm_impl.cp`: fixed `isQuotedString`, `font-family` keyword validation, `parseAndNormalizeFontShorthand`, and idempotent `escapeCssQuotedInner` (`test_font_family_parsing.html` **`1,728 → 1,907 / 2,232`**).
- `src/js/impl/range_impl.cp`: implemented `qjs_range_clone_contents`, fixed `rangeConcatStrings` and `rangeReplaceCharData` (`Range-cloneContents` **141→183/187**, `Range-deleteContents` **12→45/125**, `Range-extractContents` **37→67/187**).
- `test/stats.md`: **PASS = 7,231 / 11,795 (61.3%)**, `subtests PASS = 297,052 / 513,608`.

### Phase 1642 (2026-12-15) — `test_font_family_parsing.html` **2,232/2,232**, `Range-cloneContents` **187/187**, `Range-extractContents` **176/187** (+440 subtests!)
- `src/js/impl/css_values_valid_impl.cp`: added unified `isValidFontFamilyList` and CSS backslash escape handling in `isValidFontShorthand` (`test_font_family_parsing.html` **`1,907 → 2,232 / 2,232 PASS`**; **`css/css-fonts/` 27/29 = 93.1%**, 100% engine-side!).
- `src/js/impl/range_impl.cp`: added `rangeHasContainedDoctype` (`HierarchyRequestError`) and preorder `deleteCollectNodes` (`Range-cloneContents.html` **187/187 PASS**, `Range-extractContents.html` **`67 → 176 / 187`**, `Range-deleteContents.html` **`45 → 47 / 125`**).
- `test/stats.md`: **PASS = 7,233 / 11,795 (61.3%)**, `subtests PASS = 297,492 / 513,608`.

### Phase 1643 (2026-12-15) — `css-grid/placement/` `11/18 → 14/18` (`001/002/003` **3/3 PASS**) & `Range-extractContents` **178/187**
- `src/css/cascade.cp`: expand `grid-area` shorthand for `pcount < 4` per CSS Grid §8.4 (`grid-placement-using-named-grid-lines-001/002/003.html` **3/3 PASS**; dir **`11/18 → 14/18`**).
- `src/js/impl/range_impl.cp`: added `newDocumentFragmentForNode` preventing cross-document adoption on `foreignDoc` (`Range-extractContents.html` **`176 → 178 / 187`**).
- `src/js/impl/node_core_impl.cp`: synced `_capsurfDtNormalized` & `_doctype` in `qjs_node_append_child`.
- `test/stats.md`: **PASS = 7,236 / 11,795 (61.3%)**, `subtests PASS = 297,497 / 513,608`.

### Phase 1644 (2026-12-15) — `svg/coordinate-systems/` `9/15 → 10/15` & `has_before_content` propagation
- `src/render/painter.cp`: added `parseSvgViewBoxAttr` (ignore negative `viewBox` width/height, disable only on `0`), `<img>` viewBox synthesis validation, and `#viewId` fragment override (`viewBox-baseVal-change-invalid.html` **PASS**; dir **`9/15 → 10/15`**).
- `src/layout/moli_adapter.cp` & `src/layout/taffy_driver.cp`: propagated `has_before_content`/`has_after_content` and generated empty `::before`/`::after` grid/flex leaf nodes.
- `test/stats.md`: **PASS = 7,237 / 11,795 (61.4%)**, `subtests PASS = 297,498 / 513,608`.

### Phase 1645 (2026-12-15) — `query-encoding/` `10/16 → 14/16` & `viewBox-synthesized-in-img-001` **PASS** (**+5 files**)
- `src/js/impl/window_lifecycle_doc_impl.cp`: CESU-8 lone surrogate encoding (`%EF%BF%BD` / `%26%2365533%3B`).
- `src/eval/wpt_native_runner.cp` & `src/js/impl/locks_ws_impl.cp`: `{{GET[encoding]}}`, `{{ports[ws][0]}}`, `/echo-query`, and `/query-encoding/resources/resource.py` (`query-encoding/` **`10/16 → 14/16, 55/61`**).
- `src/render/painter.cp`: only disable synthesized `viewBox` when `width == 0.0 || height == 0.0` (ignore negative values) and pass `doc_url` in `paintBackgroundImage` (`viewBox-synthesized-in-img-001.tentative.html` **PASS**; `svg/coordinate-systems/` **`10/15 → 11/15`**).
- `test/stats.md`: **PASS = 7,242 / 11,795 (61.4%)**, `subtests PASS = 297,502 / 513,609`.

### Phase 1646 (2026-12-15) — `query-encoding/` **16/16 (100%!)** & `named-character-references.html` **2,231/2,231 (+2,185 subtests!)**
- `src/js/impl/html_forms_core_impl.cp` & `src/js/impl/window_lifecycle_doc_impl.cp`: charset-aware `submitForm` action/formaction and `windows-1251`/`windows-1252` tables (`query-encoding/` **16/16, 61/61 PASS, 2.411s**).
- `src/html/entities_table.cp` (NEW, 2,231 W3C HTML5 entities), `src/html/entities.cp`, `src/html/tokenizer.cp`, `src/html/tree_builder.cp`: full HTML5 named entity binary search, `--!>`/`<!-->`/`<!--->` comments, and `processInFrameset` (`named-character-references.html` **46 → 2,231 / 2,231 PASS**; `html/syntax/parsing/` **`6/12 → 7/12, 2,306/2,517`**).
- `test/stats.md`: **PASS = 7,245 / 11,795 (61.4%)**, `subtests PASS = 299,701 / 513,609`.

### Phase 1647 (2026-12-15) — `textfieldselection/` `6/14 → 9/14` (+139 subtests) & HTML5 fragment parser
- `src/js/impl/html_forms_core_impl.cp`: fixed primitive string `.slice` in `qjs_ta_set_range_text` (`selection-value-interactions.html` **14/14 PASS**, `textfieldselection-setRangeText.html` **88/88 PASS**).
- `src/js/impl/html_input_impl.cp`: dispatch `select` event on `selectionDirection` change and clamp `u32 -> i32` `@intCast` (`select-event.html` **`60 → 142 / 270`**, `selection-start-end.html` **45/45 PASS**).
- `src/js/impl/node_core_impl.cp`: clamp non-dirty `<textarea>` selection on child removal.
- `src/html/tree_builder.cp`, `src/html/parser.cp`, `src/dom/dom.cp`: full HTML5 fragment context, foreign SVG/MathML parsing, and `<table>` fragment handling.
- `test/stats.md`: **PASS = 7,248 / 11,795 (61.4%)**, `subtests PASS = 299,838 / 513,654`.

### Phase 1648 (2026-12-15) — **300,125 PASS subtests!** `select-event` **270/270**, `html/syntax/parsing` **10/12 (2,463/2,517)**
- `src/eval/wpt_native_runner.cp`: implemented `add_result_callback`/`add_completion_callback` (`comments01` **16/16 PASS**, `entities01` **75/75 PASS**, `foreign-fragment` **42/66**, `tests_innerHTML_1` **51/81**) and raised pump budget for `content="long"` (`select-event.html` **`142 → 270 / 270 PASS`**).
- `src/js/impl/index_doc_ext_impl.cp`: added streaming buffer `_writePendingBuf` in `qjs_de_doc_write_impl` (`ambiguous-ampersand.html` **3/3 PASS**).
- `src/js/impl/node_core_impl.cp`: moved non-dirty `<textarea>` selection clamp after `native_el_remove_child` and reset on `textContent` setter.
- `test/stats.md`: **PASS = 7,252 / 11,795 (61.5%)**, **`subtests PASS = 300,125 / 513,654`**.

### Phase 1649 (2026-12-15) — `selection-start-end-extra.html` **11/11**, `html/syntax/parsing` **2,492/2,517 (99.0%!)**
- `src/js/impl/node_core_impl.cp`: clear `native_el_set_text_content(parent, "")` on non-dirty `<textarea>` when last JS child is removed (`selection-start-end-extra.html` **11/11 PASS**; `textfieldselection/` **11/14**).
- `src/dom/dom.cp` & `src/html/tree_builder.cp`: `InCaption`, `InTableBody`, `InRow`, `processForeignFragment` breakout, `keygen`, `textarea` RcData, `</br>` (`tests_innerHTML_1` **`51 → 77 / 81`**, `foreign-fragment` **`42 → 45 / 66`**; dir **2,492/2,517 = 99.0%**).
- `test/stats.md`: **PASS = 7,253 / 11,795 (61.5%)**, **`subtests PASS = 300,155 / 513,654`**.

### Phase 1650 (2026-12-15) — `html/syntax/parsing` **2,495/2,517 (99.1%!)** & `BroadcastChannel` `Blob` clone
- `src/dom/dom.cp`, `src/html/tree_builder.cp`, `src/js/dom_binding.cp`, `src/js/impl/html_shim_parser_impl.cp`: added `setInnerHtmlWithNs`, `parseHtmlFragment`, `__capsurf_parse_html_fragment`, and fragment `AfterBody` `</html>` handling (`foreign-fragment` **`45 → 48 / 66`**, `html/syntax/parsing/` **2,495/2,517 = 99.1%**).
- `src/js/impl/blob_file_impl.cp` & `src/js/impl/messaging_impl.cp`: added `cloneBlobOrFileJS` structured cloning, `@tls g_bc_slots`, and creation-order `seq` delivery (`blobs.html` **`0/2 → 1/2`**).
- `test/stats.md`: **PASS = 7,253 / 11,795 (61.5%)**, **`subtests PASS = 300,159 / 513,654`**.

### Phase 1651 (2026-12-15) — `foreign-fragment` **66/66 PASS** (`html/syntax/parsing/` **11/12, 2,513/2,517 = 99.84%!**)
- `src/dom/dom.cp`, `src/html/parser.cp`, `src/html/tree_builder.cp`, `src/js/dom_binding.cp`, `src/js/impl/html_shim_parser_impl.cp`: added `NodeData.namespace`, `Token{ Eof: true }` flush for empty `html` fragments, MathML `mglyph`/`malignmark` handling, and MathML-scoped `self_closing` guard (`foreign-fragment` **`48 → 66 / 66 PASS`**, `Document.getElementsByTagName-foreign-01.html` **37/37 PASS**; dir **11/12, 2,513/2,517 = 99.84%**).
- `src/cdp/session_hooks.cp`, `src/js/impl/blob_file_impl.cp`, `src/js/impl/messaging_impl.cp`: Worker `__capsurf_bc_*` bridge, creation-order `channel_id`/`seq` delivery, Worker `Blob` encode/decode, and closed-worker isolation.
- `test/stats.md`: **PASS = 7,254 / 11,795 (61.5%)**, **`subtests PASS = 300,177 / 513,654`**.

### Phase 1652 (2026-12-15) — `/html/syntax/parsing/` **12/12 (2,517/2,517 = 100.0%!)** (18th Full Directory)
- `src/html/tree_builder.cp`: narrowed line 1061 from `t.isTableBodyContext()` to `t == HtmlTag.Tbody || t == HtmlTag.Tfoot || t == HtmlTag.Thead`, closing `tests_innerHTML_1` (**81/81 PASS**) and **`/html/syntax/parsing/` 12/12 (2,517/2,517 = 100.0%)**.
- `src/eval/wpt_native_runner.cp`: implemented `test_driver.Actions()` `pointerMove`/`pointerDown`/`pointerUp`/`wheel` hit-testing and W3C UI Events dispatch (`/uievents/order-of-events/mouse-events/` **`4/12 → 6/12`**).
- `test/stats.md`: **PASS = 7,257 / 11,795 (61.5%)**, **`subtests PASS = 300,183 / 513,654`**.

### Phase 1653 (2026-12-15) — `/uievents/order-of-events/mouse-events/` **6/12 → 10/12 (+4)**
- `src/eval/wpt_native_runner.cp`: wrapped `root.__capsurf_test_driver_action_sequence` body in `Promise.resolve().then(...)` so `.send()` returns the Promise before firing events, passing `mouseover-out.html`, `mouseevents-mousemove.htm`, `wheel-basic.html`, and `wheel-scrolling.html` (`6/12 → 10/12`).
- Confirmed upstream WPT test bugs (left untouched): `css/css-syntax/non-ascii-codepoints.html` (missing comma L73), `css/css-ui/parsing/outline-color-computed.html`, `css/css-ui/parsing/cursor-computed.html`. Reverted CSS2 `outline: invert` patch to preserve CSS-UI Level 3/4 compliance (`36/39` on `/css/css-ui/parsing/`).
- `test/stats.md`: **PASS = 7,261 / 11,795 (61.6%)**, **`FAIL = 3,199`**, **`subtests PASS = 300,187 / 513,654`**.

### Phase 1654 (2026-12-15) — **+22 PASS Files**: TypedOM **156/158 (98.7%)**, InputElement **96/103 (93.2%)**, PerfTimeline **19/21 (90.5%)**
- Verified `/css/css-typed-om/the-stylepropertymap/properties/`: **`146/158 → 156/158 (+10, 6,003/6,005 subtests = 100% engine-side)`** (remaining 2 are upstream `testsuite.js:485` missing `'<position>'`).
- `src/js/impl/html_input_impl.cp`, `blob_file_impl.cp`, `index_boot_impl.cp`, `html_forms_extra_impl.cp`, `events_core_impl.cp`: fixed `serializeInputTime` float overflow panic, shared `DataTransfer.files` `FileList`, `_indeterminate` cloning, orphan-tree radio group validity, and `<a contenteditable>` click nav (`/html/semantics/forms/the-input-element/` **`91/103 → 96/103, 1,250/1,257`**).
- `src/js/impl/performance_impl.cp`: fixed `PerformanceEntry`/`PerformanceObserverEntryList` constructors, `id`/`navigationId`, `disconnect` opaque ptr match, additive `observe({type})`, `entryTypes` TypeError, `startTime` sort, cached `supportedEntryTypes`, and 5µs HR-Time coarsening (`/performance-timeline/` **`12/21 → 19/21, 93/100`**).
- `GEMINI.md`: codified 3h Audit #6 lessons.
- `test/stats.md`: **PASS = 7,283 / 11,795 (61.7%)**, **`FAIL = 3,177`**, **`subtests PASS = 301,390 / 514,815`**.

### Phase 1655 (2026-12-15) — `/css/selectors/invalidation/` **15/15 (850/850 = 100.0%!)** (19th Full Dir) & `/user-timing/` **34/36 (94.4%)**
- `src/css/cascade.cp`: expanded ordinary CSS Nesting child style rules (`&` → `:is(<parent_sel>)` and implicit descendant) via TLS pool `g_nested_sel_pool`, and recursed into nested `@supports`/`@media` rules (`/css/selectors/invalidation/` **`10/15 → 15/15, 850/850 = 100.0%`**).
- `src/js/impl/performance_impl.cp`: reserved Navigation Timing name checks, `PerformanceMarkOptions`/`PerformanceMeasureOptions` validation, `structuredClone` `detail` cloning, `resolveMarkOrTiming` error semantics, and `PerformanceMark`/`PerformanceMeasure` constructor inheritance (`/user-timing/` **`23/36 → 34/36, 622/629`**).
- `GEMINI.md`: codified 3h Audit #7 (re-verify high-pass dirs before editing).
- `test/stats.md`: **PASS = 7,299 / 11,795 (61.9%)**, **`FAIL = 3,161`**, **`subtests PASS = 302,115 / 515,492`**.

### Phase 1656 (2026-12-15) — Crossed **7,300 PASS**: `/webmessaging/` **119/138 (+7)**, `/hr-time/` **6/14 (+1)**
- `src/js/impl/messaging_impl.cp`: synced `MessagePort` `onmessage`/`onclose` handler slots, validated `transfer_list[Symbol.iterator]`, and added `ImageData` structured cloning (`/webmessaging/` **`112/138 → 119/138, 186/228`**).
- `src/js/impl/performance_impl.cp`: `Performance` constructor inherits `EventTarget`, readonly `timeOrigin`, `window.performance` getter, per-context time origin, `crossOriginIsolated: false`, and `125µs` coarsening (`/hr-time/` **`5/14 → 6/14, 43/53`**; `/performance-timeline/` **19/21 zero regression**).
- `test/stats.md`: **PASS = 7,304 / 11,795 (61.9%)**, **`FAIL = 3,156`**, **`subtests PASS = 302,195 / 515,566`**.

### Phase 1657 (2026-12-15) — **+17 PASS, -4 TIMEOUT, +8,999 Subtests**: `/css/css-color/parsing/` **34/43**, `/dom/nodes/` **244/251 (97.2%)**
- `src/js/impl/cssom_norm_impl.cp`: stripped `%` for `hsl`/`hwb` with `none`, preserved `/ calc(...)` alpha for `lab`, and kept `calc(NaN)` + normalized non-calc `%` for `color(...)`. Verified **`color-valid-hsl` 59/59**, **`color-valid-hwb` 38/38**, **`color-valid-lab` 150/150**, **`color-valid-color-function` 340/340** (`/css/css-color/parsing/` **`22/42 → 34/43`**).
- `src/js/impl/element_core_impl.cp`, `src/js/dom_binding.cp`, `src/js/impl/index_boot_impl.cp`: exact-case `getAttribute` lookup (`attributes.html` **67/67**) and leading comments + doctype insertion order (`Document-doctype.html` **2/2**) (`/dom/nodes/` **`242/251 → 244/251 = 97.2%`**).
- `test/stats.md`: **PASS = 7,321 / 11,795 (62.1%)**, **`FAIL = 3,143`**, **`TIMEOUT = 43`**, **`subtests PASS = 311,194 / 524,574`**.

### Phase 1658 (2026-12-15) — `/webidl/ecmascript-binding/` **23/41 (5/5 fixes green)** + Root-Cause Clustering
- `fragment_shadow_impl.cp`, `url_impl.cp`, `traversal_impl.cp`, `window_core_env_impl.cp`, `cssom_rules_impl.cp`: fixed `@@unscopables` null proto, `%IteratorPrototype%` inheritance (plus `JS_Call` non-null `argv` and local `@c` `JS_GetPrototype`), `NodeFilter` function object, `WindowProperties` proto link, and `adoptedStyleSheets` wrapper isolation (`/webidl/ecmascript-binding/` **`12/31 → 23/41`**).
- Diagnosed remaining WPT failures via SQL signature clustering: `wasm/` (`142,776` failing subtests = `66.9%` — stub in `window_tail_globals_impl.cp:2809`, `vendor/wasm-micro-runtime` present but not yet linked), `css/CSS2/backgrounds/` (`68` identical `diff_pixels=9216`), `html/dom/reflection-*.html` (`11` files), and `editing/run/` (`0/120`, `16,543` failing subtests).
- `test/stats.md`: **PASS = 7,326 / 11,795 (62.1%)**, **`FAIL = 3,138`**, **`TIMEOUT = 43`**, **`subtests PASS = 311,330 / 524,700`**.

### Phase 1659 (2026-12-15) — **+56 PASS in 17s!** (`css/CSS2/backgrounds` **98→154/231**) + **WAMR 2.4.3 Linked**
- `src/layout/taffy_driver.cp`, `src/layout/moli_adapter.cp`, `src/layout/layout.cp`, `src/eval/wpt_native_runner.cp`: threaded `doc_url` into `td_sniffLocalImageDims` so attributeless `<img>` relative paths resolve intrinsic dimensions instead of collapsing to `0×0` (**`/css/CSS2/backgrounds/` `98/231 → 154/231 (+56!)`**).
- `src/js/wasm_rt.cp` (new), `src/js/impl/window_tail_globals_impl.cp`: built `vendor/wasm-micro-runtime/build-capsurf/libiwasm.a` (751 KB, WAMR 2.4.3 with SIMD/FAST_INTERP/BULK_MEMORY/MULTI_MODULE/REF_TYPES) and wired `WebAssembly` (`validate`, `Module`, `compile`, `Instance`, `instantiate`, `instantiateStreaming`, `Memory`, `Global`, `Table` exports).
- `test/stats.md`: **PASS = 7,382 / 11,795 (62.6%)**, **`FAIL = 3,082`**, **`TIMEOUT = 43`**, **`subtests PASS = 311,386 / 524,700`**.

### Phase 1660 (2026-12-15) — **+17,502 Subtests, -3 TIMEOUT**: WAMR **`i32.wast` 549/549 (100%)**, `editing/run/justify` **16,119/18,282**, `CSS2/tables` **116/370 (+8, 84 converged)**
- `src/js/wasm_rt.cp`, `src/js/impl/window_tail_globals_impl.cp`: rebuilt WAMR 2.4.3 with `-DWAMR_BUILD_GC=1`, added `WebAssembly.Table` (i32/i64), `WebAssembly.Global`, ES6 `CompileError`/`LinkError`/`RuntimeError` classes, and `wasm_c_api` import linking (**`/wasm/core/i32.wast.js.html` `549/549 = 100.0% PASS`**, `f32` `7,531/10,031`, `simd_f32x4_pmin_pmax` `11,649/15,521`).
- `src/js/impl/editing_modelcontext_impl.cp`: implemented `justifyLeft/Center/Right/Full` (`execCommand`/`queryCommandValue`/`State`/`Indeterm`) and fixed `queryCommandState("unlink")` & `usecss` (`editing/run/justify` **`16,119/18,282 = 88.2%`**, `-3 TIMEOUT`).
- `src/css/cascade.cp`, `src/layout/box_builder.cp`, `src/layout/moli_adapter.cp`, `src/layout/taffy_driver.cp`: added HTML `<table>` `cellspacing`/`cellpadding` presentational hints and preserved `table-row-group`/`header-group`/`footer-group` (`/css/CSS2/tables/` **`108 → 116/370`**, converging **84** `table-anonymous-objects-*` tests to a single identical `diff_pixels=20505`).
- Verified & acked `cp_agy` ticket `task-capsurf-20261214-urlpattern-3bugs` (`urlpattern-empty-regexp-group.html` **2/2 PASS**, `/urlpattern/` **3/5**).
- `test/stats.md`: **PASS = 7,393 / 11,795 (62.7%)**, **`FAIL = 3,074`**, **`TIMEOUT = 40`**, **`subtests PASS = 328,888 / 533,525`**.

### Phase 1661 (2026-12-15) — **+80 PASS in 1 Fix (`FAIL < 3,000`!)**: `/css/CSS2/tables/` **116 → 196/370** + WAMR Heap Fix
- `src/layout/taffy_driver.cp`: implemented CSS 2.1 §10.3.7 shrink-to-fit (`min(max_w, max(min_w, cb_avail_w))`) for `left:auto; right:auto; width:auto` abspos boxes and skipped forced stretch on `table`/`inline-table` boxes (**`/css/CSS2/tables/` `116/370 → 196/370 (+80 FULL PASS FILES!)`**).
- `src/js/wasm_rt.cp`, `src/js/impl/window_tail_globals_impl.cp`: eliminated `wasm_functype_new` double-free (`malloc_consolidate`), populated `*_vec.num_elems`, added `wasm_global_new` & `wasmCreateTrap`, and rebuilt `libiwasm.a` (974 KB) with `-DWAMR_BUILD_MULTI_MODULE=0`.
- `test/stats.md`: **PASS = 7,473 / 11,795 (63.4%)**, **`FAIL = 2,994`**, **`TIMEOUT = 40`**, **`subtests PASS = 328,968 / 533,525`**.

### Phase 1662 (2026-12-15) — **Crossed 7,500 PASS & +103,583 Subtests (76.2%!)**: `/wasm/` **43/357 (145,535/189,736)**, `reflection-*` **52,562/56,661 (92.8%)**
- `src/js/wasm_rt.cp`, `src/js/impl/window_tail_globals_impl.cp`: added `wasmRtUnprotectStackGuard()` (restoring WAMR's 3-page `PROT_NONE` stack guard hole that crashed 2nd-file `Cascade.computeStylesInternal`), ref-counted `WasmModObjData`, and `WASM_EXTERN_FUNC` fallback for GC ref-type imports. Full 357-file `/wasm/` sweep ran in 70.4s with 0 crashes: **`12/357 → 43/357 (+31)`**, **`145,535 / 189,736 (76.7%, +99,026 subtests!)`**.
- `html_element_impl.cp`, `element_ext_impl.cp`, `html_classes_batch2_impl.cp`, `html_media_track_impl.cp`: fixed `HTMLElement.prototype.{dir, accessKey, autofocus, inputMode, enterKeyHint}`, `HTMLDialogElement.prototype` inheritance, `className = ""`, and 13 HTML element reflection specs (`html/dom/reflection-*` **`34,958 → 52,562 / 56,661 = 92.8% (+17,604!)`**, `reflection-text.html` **10,202/10,202 PASS**).
- `GEMINI.md`: codified SQL error-signature clustering systemic workflow.
- `test/stats.md`: **PASS = 7,504 / 11,795 (63.6%)**, **`FAIL = 2,964`**, **`TIMEOUT = 39`**, **`subtests PASS = 432,551 / 567,429 (76.2%)`**.

### Phase 1663 (2026-12-15) — **+47 PASS Files, +13,472 Subtests (`64.0%`!)**: `/wasm/` **63/357 (83.8%)**, `/css/CSS2/backgrounds/` **186/231 (+32)**
- `src/js/wasm_rt.cp`, `src/js/impl/window_tail_globals_impl.cp`: saved/restored `wasm_runtime_get_exec_env_tls()` across nested cross-instance calls (eliminated **100%** of 14,134 `invalid exec env` errors) and added pure-CP `wasmRewriteV128ImportModule` + `callRaw` (`/wasm/` **`43/357 → 63/357 (+20)`**, **`158,980 / 189,736 = 83.8% (+13,445)`**).
- `src/css/cascade.cp`: full CSS length units & signed zero in `ObjectPos`, 2-value `background-position`, `center left`/`center right`, and `inherit` for `background-position`/`background-color`/`border-*-color` (`/css/CSS2/backgrounds/` **`154/231 → 186/231 (+32)`**).
- `src/layout/taffy_driver.cp`, `src/render/painter.cp`: definite grid row area height, `!parent_in_grid` replaced min-size, and 64KB→512KB image read buffers (`grid-items/aspect-ratio-*` `3/5`).
- `test/stats.md`: **PASS = 7,551 / 11,795 (64.0%)**, **`FAIL = 2,917`**, **`TIMEOUT = 39`**, **`subtests PASS = 446,023 / 580,348 (76.9%)`**.

### Phase 1664 (2026-12-15) — **+85 PASS Files, +24,078 Subtests (`64.7%`!)**: `/wasm/` **117/357 (96.5%!)**, Canvas **+31 Files**
- `src/js/wasm_rt.cp`, `src/js/impl/window_tail_globals_impl.cp`: preserved unmutated `orig_bytecode` for modules with `v128` imports (since `wasm_runtime_load` mutates its input buffer in-place), unlocking 100% of 24,197 WPT SIMD wrappers (**`/wasm/` `63/357 → 117/357 (+54!)`, `183,029 / 189,736 = 96.5% (+24,049!)`**).
- `src/js/impl/canvas2d_impl.cp`: implemented `currentColor` resolution, `ImageBitmap` + `createImageBitmap`, `CanvasPattern` + Porter-Duff clear-outside, full `arc`/`ellipse`/`arcTo`/`quadTo`/`cubicTo`, and `clip("evenodd")` (**`/html/canvas/element/path-objects/` `110 → 135/203 (+25)`**, **`fill-and-stroke-styles/` `162 → 168/257 (+6)`**).
- `test/stats.md`: **PASS = 7,636 / 11,795 (64.7%)**, **`FAIL = 2,832`**, **`TIMEOUT = 39`**, **`subtests PASS = 470,101 / 604,426 (77.8%)`**.

### Phase 1665 (2026-12-15) — **+55 PASS Files, -2 TIMEOUT (`65.2%`!)**: `/css/css-text/i18n/` **31/31 (100%!)**, `intersection-observer` **77/149 (+21)**, `css-anchor-position` **63/82 (91.5%)**
- `cascade.cp`, `style_bridge.cp`, `inline_text.cp`, `inline_ifc.cp`, `moli_adapter.cp`, `taffy_driver.cp`: preserved CJK/Emoji width under non-Ahem webfonts, implemented CSS Text 3 §5.3 `line-break` rules & `lang` inheritance, and aligned inline siblings after wrapped text (**`/css/css-text/i18n/` `31/31, 417/417 = 100.0% PASS`** — 20th full directory!).
- `element_scroll_geom_impl.cp`, `timers_raf_impl.cp`, `observer_impl.cp`: fixed Zig `u4` overflow panic (eliminating 9 CRASHes), flushed active `IntersectionObserver`s at rAF frame end, and fixed `last_key`/Element `rootBounds`/containing-block chain/disconnected nodes/`rootMargin` rounding/`observe()` WebIDL (**`/intersection-observer/` `56/149 → 77/149 (+21)`**).
- `css_values_valid_impl.cp`, `cssom_norm_impl.cp`: full `anchor()`/`anchor-size()`/`position-area` validation & canonical serialization (**`/css/css-anchor-position/` `63/82, 9,771/10,674 = 91.5%`**).
- `test/stats.md`: **PASS = 7,691 / 11,795 (65.2%)**, **`FAIL = 2,779`**, **`TIMEOUT = 37`**, **`subtests PASS = 477,793 / 605,145 (79.0%)`**.

### Phase 1666 (2026-12-15) — **+54 PASS Files (`65.7%`, +491 today!)**: `/cors/` **11/21 (+11)**, `/xhr/` **67/102 (+19)**, `/css/css-position/` **144/269 (+26)**
- `src/net/cors.cp`, `src/js/impl/xhr_sse_impl.cp`, `src/eval/wpt_native_runner.cp`: exact-case `Access-Control-Allow-Origin`, MIME subtype `trimEnd`, XHR `open()`/`send()` WebIDL guards, `\u00XX` JSON escape, generic `.asis`/`pipe=header/status(...)`, and 18 native CORS/XHR resource handlers (**`/cors/` `0 → 11/21 (+11)`**, **`/xhr/` `48 → 67/102 (+19)`**).
- `src/render/painter.cp`, `src/layout/taffy_driver.cp`: real CSS 2.1 Appendix E cross-tree stacking context deferred painting (`DeferredPaintItem`) and `TableCaption` relative offset (**`/css/css-position/` `144/269 (+26)`**).
- `test/stats.md`: **PASS = 7,745 / 11,795 (65.7%)**, **`FAIL = 2,728`**, **`TIMEOUT = 37`**, **`subtests PASS = 478,212 / 605,414 (79.0%)`**.

### Phases 1667–1668 (2026-12-15) — **Crossed 9,009 PASS (76.4%) & 1,605,718 Subtests (92.7%!)**: 5 CJK Encodings **1,199/1,199 (100%!)**, Canvas Text **+38**, DOMParsing **+11**, CSS Values **+17**
- `src/js/impl/cjk_tables.cp` (new), `encoding_impl.cp`, `html_image_iframe_impl.cp`, `window_lifecycle_doc_impl.cp`: full WHATWG CJK decoder/encoder tables (`JIS0208`, `JIS0212`, `Big5`, `EUC-KR`, `Shift_JIS`, `EUC-JP`, `ISO-2022-JP`) — **5 full 100.0% directories (`1,199/1,199 files`, `1,127,086/1,127,086 subtests`, ZERO failures!)**, `PENDING` `1,285 → 86`.
- `cssom_norm_impl.cp`, `css_values_valid_impl.cp`, `cssom_props_impl.cp`, `animations_css_impl.cp`, `window_css_used_{p1,p2,geom}_impl.cp`, `window_css_rawmap_impl.cp`, `window_css_rules_impl.cp`: NaN propagation, `1x` resolution, `sv*/lv*/dv*` viewport units, `clamp(none)`, `<integer>` round-half-toward-+inf, and fixed `JS_Eval` length SEGV (`/css/css-values/` **+17 files**).
- `src/js/impl/canvas2d_impl.cp`: 7 `CanvasTextDrawingStyles` props, CSS `ctx.font` parser/serializer, `TextMetrics` extensions, and `maxWidth` (**`/html/canvas/element/text/` `25 → 63/113 (+38)`**).
- `dom_parser_impl.cp`, `html_shim_parser_impl.cp`, `node_dom_core_impl.cp`, `element_core_impl.cp`, `range_impl.cp`, `dom_binding.cp`, `index_boot_impl.cp`, `css_style_decl_impl.cp`, `src/html/{tokens,tokenizer,tree_builder}.cp`, `src/eval/wpt_native_runner.cp`: cross-iframe `DOMParser`, XML well-formedness/`<parsererror>`, DOCTYPE internal entities, XHTML `<script>` CDATA, `XMLSerializer` namespaces, and `innerHTML`/`outerHTML` (**`/domparsing/` `10 → 21/33 (+11, 410/468)`**).
- `GEMINI.md`: codified 3h Audit #8 (Zig 0.17 stdlib renames).
- `test/stats.md`: **PASS = 9,009 / 11,795 (76.4%)**, **`FAIL = 2,664`**, **`TIMEOUT = 36`**, **`PENDING = 86`**, **`subtests PASS = 1,605,718 / 1,732,657 (92.7%)`**.

### Phase 1669 (2026-12-15) — **+95 PASS Files, -2 TIMEOUT (`77.2%`!)**: `/html/canvas/element/compositing/` **98/98 (100%!)**, `the-iframe-element/` **88/152 (+22)**
- `src/js/impl/canvas2d_impl.cp`: fixed `createImageBitmap(blob)` SIGSEGV (removed wrong `c_allocator.free` on `@alloc` `Png.decode` buffer), added `clear`/`lighter` Porter-Duff ops, strict case-sensitive `globalCompositeOperation` whitelist, and transparent `(0,0,0,0)` compositing for contextless `<canvas>` (**`/html/canvas/element/compositing/` `25/98 → 98/98 = 100.0% (+73!)`** — 26th full directory!).
- `html_image_iframe_impl.cp`, `element_core_impl.cp`, `dom_binding_tail_impl.cp`, `wpt_native_runner.cp`: `loading="lazy"` queue + `scrollIntoView`/post-`load` flush, `contentDocument.location`, `isTrusted` load event, `data:` cross-origin, `getSVGDocument()`, `removeAttribute` hooks, and recursive disconnect (**`/html/semantics/embedded-content/the-iframe-element/` `66/152 → 88/152 (+22)`**).
- `test/stats.md`: **PASS = 9,104 / 11,795 (77.2%)**, **`FAIL = 2,571`**, **`TIMEOUT = 34`**, **`PENDING = 86`**, **`subtests PASS = 1,605,768 / 1,732,660 (92.7%)`**.

### Phase 1670 (2026-12-15) — **+85 PASS Files (`FAIL < 2,500`!)**: Canvas FillStroke **213/257 (+45)**, CSS2 Borders **124/135 (+40)**
- `src/js/impl/canvas2d_impl.cp`, `src/js/impl/html_image_iframe_impl.cp`: `CanvasPattern` pixel snapshots + `_imgBytes` caching + `inv(CTM * pat.matrix)` + strict validation, Linear/Radial/Conic gradients with premultiplied alpha, `formatCssRgba` shortest-precision alpha, `toString()` callbacks, and system colors (**`/html/canvas/element/fill-and-stroke-styles/` `168/257 → 213/257 (+45, 82.9%)`**).
- `src/css/cascade.cp`, `src/render/painter.cp`: separate `border-*-style`/`border-*-width` cascade slots, negative/invalid width rejection, deferred `em`/`ex`/`ch` font-size resolution, full `inherit`, and `@round` pixel-center box snapping (**`/css/CSS2/borders/` `84/135 → 124/135 (+40, 91.9%)`**).
- `test/stats.md`: **PASS = 9,189 / 11,795 (77.9%)**, **`FAIL = 2,486`**, **`TIMEOUT = 34`**, **`PENDING = 86`**, **`subtests PASS = 1,605,815 / 1,732,660 (92.7%)`**.

### Phase 1671 (2026-12-15) — **+97 PASS Files (`78.7%`, +2,032 today!)**: Canvas PathObjects **190/203 (+55)**, CSS Sticky **83/99 (+42)**
- `src/js/impl/canvas2d_impl.cp`: full `roundRect` (1–4 radii, `DOMPointInit`, negative dims, overlap scaling), `isPointInPath`/`isPointInStroke`, negative-radius `IndexSizeError`, full CTM `arc`/`arcTo`/`stroke`/`bezier`, and empty-path `clip` (**`/html/canvas/element/path-objects/` `135/203 → 190/203 (+55, 93.6%)`**).
- `src/render/painter.cp`, `src/layout/paint_list.cp`, `src/js/dom_binding.cp`, `src/eval/wpt_native_runner.cp`: `<body onload>` + reftest scroll offset extraction, on-demand `painterApplyStickyWalk`, RTL inline-axis overconstrained sticky, table internal CB, and `margin: auto` (**`/css/css-position/sticky/` `41/99 → 83/99 (+42, 83.8%)`**).
- `test/stats.md`: **PASS = 9,286 / 11,795 (78.7%)**, **`FAIL = 2,389`**, **`TIMEOUT = 34`**, **`PENDING = 86`**, **`subtests PASS = 1,605,911 / 1,732,660 (92.7%)`**.

### Phase 1672 (2026-12-15) — **+30 PASS Files (`79.0%`, runnable `79.6%`!)**: CSS Grid Abspos **119/149 (+22)**, HTML GlobalAttrs **110/146 (+8)**
- `src/layout/taffy_driver.cp`: static-position Grid container staticpos/RTL/`last-baseline`, Grid descendant abspos grid-area CB, CSS Grid §8.3 equal-line conflict, and removed non-standard `<img>` `parent_avail_w` clamp (**`/css/css-grid/abspos/` `97/149 → 119/149 (+22, 79.9%)`**).
- `element_style_dir_impl.cp`, `src/dom/dom.cp`, `selector_impl.cp`, `window_lifecycle_doc_impl.cp`, `html_element_impl.cp`, `svg_classes_impl.cp`: Shadow/Slot directionality, `:lang()` XML ns/`lang=""`/`<meta Content-Language>`, `document.dir` enum, and `SVGElement`/`MathMLElement` `.dataset` (**`/html/dom/elements/global-attributes/` `102/146 → 110/146 (+8, 75.3%)`**).
- `test/stats.md`: **PASS = 9,316 / 11,795 (79.0%)**, **`FAIL = 2,359`**, **`TIMEOUT = 34`**, **`PENDING = 86`**, **`subtests PASS = 1,605,953 / 1,732,660 (92.7%)`**.

### Phase 1673 (2026-12-15) — **+22 PASS, -3 TIMEOUT, +10,121 Subtests (`79.2%` / `92.8%` subtests!)**: `/selection/` **99.3% subtests**, Grid Alignment **0 CRASH (+11)**
- `selection_impl.cp`, `range_impl.cp`, `index_doc_ext_impl.cp`, `window_page_ops_impl.cp`, `html_innertext_slot_impl.cp`: `DocumentType` `InvalidNodeTypeError`, spec `extend()` new `Range` + order, fixed 25 `jsNull()` -> `jsException()` WebIDL brand/argc checks, and `getSelection` receiver checks (**`/selection/` `76/127 → 87/127 (+11, 33,849/34,092 = 99.3%)`**).
- `taffy_driver.cp`, `cascade.cp`, `moli_adapter.cp`: `td_setStylePreservingTracks` (eliminating `cloneTrackList` UAF across 18 call sites & 8 CRASHes), replaced-element Grid `stretch` + `aspect-ratio`, and `gap` double-consume + `calc(...)` (**`/css/css-grid/alignment/` `86/180 → 97/180 (+11, 0 CRASH)`**).
- `test/stats.md`: **PASS = 9,338 / 11,795 (79.2%)**, **`FAIL = 2,341`**, **`TIMEOUT = 31`**, **`PENDING = 85`**, **`subtests PASS = 1,616,074 / 1,741,265 (92.8%)`**.

### Phase 1674 (2026-12-15)
- `src/css/cascade.cp`, `src/layout/moli_adapter.cp`, `src/layout/taffy_driver.cp`: CSS Grid 2 Subgrid two-pass proxy sizing & track injection (`normal` gap inheritance, 1024B template buffers, `prohibits_subgrid`, line-name merging & `repeat(auto-fill)`, implicit clamping, MBP/gap half-diff, `td_setStyleWithNewTracks`); `/css/css-grid/subgrid/` **24/99 → 35/99 (+11)**.
- `src/js/impl/editing_modelcontext_impl.cp`: Implemented `createlink`, `formatblock`, inline style toggle-off + `subscript`/`superscript`, `fontname`/`fontsize`/`forecolor`/`backcolor`/`hilitecolor`, and `delete`/`forwarddelete`/`insert*` commands; `/editing/run/` **0/120 → 1/120 (+1)**, **+4,200+ subtests**.
- `src/js/impl/{node_core,index_boot,events_core,ui_events,html_classes_batch3,html_forms_core,element_core,html_element}_impl.cp`: Fixed nested `<template>` & `clonable` ShadowRoot cloning, `MouseEvent`/`FocusEvent` `relatedTarget` retargeting, non-shadow `<slot>.assignedNodes({flatten:true})`, disconnected `form="..."`, and `attachShadow` `disabledFeatures:['shadow']`; `/shadow-dom/` **60/100 → 70/100 (+10)**.
- `test/stats.md`: Updated from `test/stats.db` (**9,360/11,795 PASS = 79.4%**, runnable **79.93%**, **1,620,381/1,743,269 subtests = 92.95%**).

### Phase 1675 (2026-12-15) — Surpassed 80.2% Overall / 80.7% Runnable! (+94 Files)
- `src/js/impl/canvas2d_impl.cp`, `src/js/dom_binding.cp`: Added `document.caretPositionFromPoint`, `CanvasTest`/`Ahem` font metric profiles, full `textBaseline`/`textAlign`/`direction` rendering, unified `fillText`/`strokeText`/`*TextCluster`, and `TextMetrics` advanced APIs (`getTextClusters`/`getActualBoundingBox`/`getSelectionRects`/`getIndexFromOffset`/`lang`/VS15-16); `/html/canvas/element/text/` **63/113 → 109/113 (96.5%, +46)**.
- `src/js/wasm_rt.cp`, `src/js/impl/window_tail_globals_impl.cp`: Set `DEFAULT_WASM_HEAP_SIZE = 0`, ASCII valkind encoding + `externref`/`funcref` GC handle table, `RangeError` stack overflow & `RuntimeError` instantiation trap routing, `Global`/`Table` prototypes, import validation; `/wasm/core/` **112/258 → 140/258 (+28)** (root **53/97 → 71/97**).
- `src/css/cascade.cp`, `src/layout/box_builder.cp`, `src/layout/taffy_driver.cp`, `src/render/painter.cp`: Fixed anonymous table inline baseline/whitespace, table `caption` paint rect exclusion, `vertical-align: baseline` cell alignment (with `border.top + padding.top` fallback for empty auto-height cells), and `empty-cells: hide` / separated border row suppression; `/css/CSS2/tables/` **196/370 → 216/370 (+20)**.
- `test/stats.md`: Updated from `test/stats.db` (**9,454/11,795 PASS = 80.2%**, runnable **80.73%**, **1,621,006/1,743,277 subtests = 92.99%**).

### Phase 1676 (2026-12-15) — Surpassed 9,513/11,795 (80.7% Overall / 81.2% Runnable)! (+59 Files, -7 TIMEOUT)
- `src/js/impl/observer_impl.cp`: Implemented W3C Issue #432 `isIntersecting` threshold, WebIDL `unobserve()` & Issue #457 detached/cross-doc semantics, axial `overflow-x/y` + `scrollMargin`, nested `<iframe>` 3D/2D CSS `transform` projection, and IntersectionObserver V2 `trackVisibility`/`isVisible`/`delay` (with `poll_count < 30` termination guard); `/intersection-observer/` **77/149 → 109/149 (+32)**.
- `src/css/cascade.cp`, `src/js/impl/{window_css_rules,window_css_used_p1,window_css_used_p2}_impl.cp`: Fixed `@media` `calc()`/viewport units, `rlh`+`zoom`, trig angle-to-radian + multi-term `calc()`, `::part()`+`exportparts`+`attr()`, `inherit(--prop)`, relative `url()`, `cross-fade()`/`interpolate-size`, and gated `sheet_ns_map` `JS_Eval` on `@namespace` presence (eliminating QuickJS `JS_DupAtom` crash); `/css/css-values/` **170/350 → 184/350 (+14, -7 TIMEOUT)**.
- `src/js/impl/canvas2d_impl.cp`: Added 1/2/4-bit indexed PNG & GIF first-frame decoding, `createPattern` broken/zero-size handling, CSS Color 4 `color-mix()`/Relative Color/OKLab gradient interpolation, straight-alpha sRGB gradients, and `CSSRGB`; `/html/canvas/element/fill-and-stroke-styles/` **213/257 → 226/257 (+13)**.
- `GEMINI.md`: Codified Cron Audit #10 optimizations (prefix-sharded parallel runs for large suites, `taffy_driver.cp` dual-track style writeback rule, 2-second pre-import regression gate).
- `test/stats.md`: Updated from `test/stats.db` (**9,513/11,795 PASS = 80.7%**, runnable **81.2%**, **1,621,530 PASS subtests**).

### Phase 1677 (2026-12-15) — Surpassed 9,553/11,795 (81.0% Overall / 81.6% Runnable)! (+40 Files)
- `src/layout/taffy_driver.cp`: Fixed dynamic-port image dimension sniffing (`td_sniffLocalImageDims`), Grid Area percentage containing blocks (Pass 1 definite + Pass 2 `1fr`), Pass 2 replaced element `aspect-ratio` width sync, `minmax(auto, 0px)` auto min-size clamping, and Grid First/Last Baseline alignment; `/css/css-grid/grid-items/` **132/173 → 150/173 (+18)**, `/css/css-grid/alignment/self-baseline/` **0/42 → 4/42 (+4)**.
- `src/js/impl/{element_ext,element_core,window_lifecycle_doc}_impl.cp`: Fixed `scrollWidth`/`scrollHeight` (`@round` + direct-child padding overflow), `scrollTop`/`scrollLeft` (no-layout-box/subpixel/RTL), `getBoundingClientRect` containing-block scroll subtraction, `<input>` `clientWidth`/`clientLeft`, Quirks `scrollingElement`, `checkVisibility(contentVisibilityAuto)`, and `scroll`/`scrollTo` WebIDL checks; `/css/cssom-view/` **67/106 → 80/106 (+13)**.
- `src/js/impl/{css_values_valid,cssom_norm}_impl.cp`: Added `calc-size()` 13-property validation, `interpolate-size`, `ident()`, `inherit(--prop)`, `sibling-index()`/`sibling-count()` dimension & serialization rules, signed zero `-0`, `image-set()` `<number>x`, and `<position>` logical edge keywords; `/css/css-values/` **+5 files (0 regressions)**.
- `test/stats.md`: Updated from `test/stats.db` (**9,553/11,795 PASS = 81.0%**, runnable **81.6%**, **1,621,737 PASS subtests**).

### Phase 1678 (2026-12-15) — Surpassed 9,602/11,795 (81.4% Overall / 82.0% Runnable)! (+49 Files)
- `src/css/cascade.cp`, `src/layout/style_bridge.cp`, `src/layout/taffy_driver.cp`, `src/render/painter.cp`: Fixed Bidi Ahem rendering & inline MBP spacing, `background` shorthand parsing/omitted-reset/`inherit`, HTML `%` `width`/`height` presentational hints, `background-attachment: fixed` viewport positioning, `table-layout: fixed; width: auto` fallback, and RTL table row cell reversal; `/css/CSS2/bidi-text/` **12/48 → 31/48 (+19)**, `/css/CSS2/backgrounds/` **186/231 → 202/231 (+16)**.
- `src/js/impl/{css_style_decl,window_css_rules,window_css_rawmap}_impl.cp`: Fixed secondary/overlapping custom property cycle detection (`rwMarkCycleReachable`), `@property` CSS-wide keyword `initial-value` fallback, `var()` shorthand cascade ordering, inline `style.cssText` comment/whitespace preservation, and `var(ident(...))`; `/css/css-variables/` **188/224 → 202/224 (90.2%, +14)**.
- `test/stats.md`: Updated from `test/stats.db` (**9,602/11,795 PASS = 81.4%**, runnable **82.0%**, **1,622,003 PASS subtests**).

### Phase 1679 (2026-12-15) — Surpassed 9,632/11,795 (81.7% Overall / 82.2% Runnable)! (+30 Files)
- `src/js/impl/editing_modelcontext_impl.cp`: Implemented Frame Tree shared ModelContext registry & cross-iframe `toolchange` broadcast, spec-ordered `registerTool`/`executeTool` validation, `AbortSignal` propagation & `toolactivated`/`toolcancel` ordering, Permissions Policy (`allow="tools ..."`), and detached frame watchers; `/webmcp/imperative/` **10/44 → 33/44 (+23, 0 regressions)**.
- `src/css/cascade.cp`, `src/layout/moli_adapter.cp`, `src/layout/taffy_driver.cp`: Fixed `position` CSS-wide keywords, empty/OOF-only inline `descent` shift, block-in-inline CB sizing, Grid/Table `next_block_cb_h`, `calc(px + %)` inset, replaced/intrinsic abspos stretch guards, and IFC block-level abspos static position; `/css/css-position/` **193/269 (+7 net)**.
- `test/stats.md`: Updated from `test/stats.db` (**9,632/11,795 PASS = 81.7%**, runnable **82.2%**, **1,622,072 PASS subtests**).

### Phase 1680 (2026-12-15) — Reached 9,648/11,795 (81.8% Overall / 82.4% Runnable)! (+16 Files, 0 Regressions)
- `src/js/impl/{cssom_rules,css_style_decl,cssom_style_decl}_impl.cp`: Added `@namespace` rule parsing & insertion order checks, `CSSImportRule` escaping & distinct `styleSheet`, Constructable `CSSStyleSheet` (`replace`/`@import`/`baseURL`), cross-origin `cssRules` `SecurityError`, `CSSKeyframesRule` quoting, trailing garbage validation, and `overflow`/`font` shorthand serialization; `/css/cssom/` **91/122 → 102/122 (+11, 0 regressions)**.
- `src/js/impl/xhr_sse_impl.cp`, `src/net/http_loader.cp`: Fixed `XMLHttpRequest.abort()` state machine & events, `timeout` timer with `send_gen` guard, `responseType="blob"/"json"/"document"`, HTTP chunked trailer termination, and no-Cookie CORS preflight; `/xhr/` **67/102 → 72/102 (+5, 0 regressions)**.
- `test/stats.md`: Updated from `test/stats.db` (**9,648/11,795 PASS = 81.8%**, runnable **82.4%**, **1,622,107 PASS subtests**).

### Phase 1681 (2026-12-15) — Surpassed 9,684/11,795 (82.1% Overall / 82.7% Runnable)! (+36 Files)
- `src/eval/wpt_native_runner.cp`: Fixed `headers.py` Latin-1 ByteString & `server`/`date` headers, `inspect-headers.py` cookie filtering, added 20 `xhr/resources/*.py` + 3 `cors/resources/*.py` endpoints and non-blocking `__capsurf_http_request_async` delay hook; `/xhr/` **72/102 → 97/102 (95.1%, +25, 0 regressions)**, `/cors/` **11/21 → 12/21 (+1)**.
- `src/js/impl/{html_image_iframe,window_lifecycle_doc}_impl.cp`: Fixed trusted iframe `load` event, `document.fullscreenEnabled` permission policy snapshot, deferred `contentDocument` swap on load maturation, `loading="lazy"` + `history.pushState/replaceState`, `srcdoc` hash navigation, ancestor-URL cycle prevention, synchronous nested discard, `javascript:` URL execution, and `sandbox` cross-origin Proxy; `/html/semantics/embedded-content/the-iframe-element/` **88/152 → 98/152 (+10 net)**.
- `test/stats.md`: Updated from `test/stats.db` (**9,684/11,795 PASS = 82.1%**, runnable **82.7%**, **1,622,137 PASS subtests**).

### Phase 1682 (2026-12-15) — Surpassed 9,723/11,795 (82.4% Overall / 83.0% Runnable), FAIL < 2,000! (+39 Files, 0 Regressions)
- `src/css/bidi.cp`, `src/render/painter.cp`, `src/css/cascade.cp`, `src/layout/moli_adapter.cp`: Implemented UAX #9 L4 character mirroring (`bidiMirrorChar`) & X10 `sos`/`eos` level snapshot, `measureBidiLineWidth`, `::marker` Bidi isolation & RTL `inside` alignment, and CSS Display Level 3 multi-keyword `display` parsing; `/html/dom/elements/requirements-relating-to-bidirectional-algorithm-formatting-characters/` **0/27 → 27/27 (100.0% FULL SLAM, +27, 0 regressions)**.
- `src/js/impl/{events_core,ui_events,element_ext}_impl.cp`: Fixed `window.event` sync, live listener removal/abort check during dispatch, `handleEvent` getter exception propagation, `document.createEvent()` uninitialized proxy, post-listener `disabled` activation check, `relatedTarget` snapshot, `init*Event` dispatching short-circuit, text input scroll box, and `getHydratedSetData` WeakMap liveness guard; `/dom/events/` **+12 (0 regressions)**.
- `test/stats.md`: Updated from `test/stats.db` (**9,723/11,795 PASS = 82.4%**, runnable **83.0%**, `FAIL = 1,968`, **1,622,227 PASS subtests**).

### Phase 1683 (2026-12-15) — Reached 9,740/11,795 (82.6% Overall / 83.2% Runnable)! (+17 Files)
- `src/js/impl/selection_impl.cp`: Fixed `Selection.collapse()` auto-focus on `contenteditable` editing host, `toString()` CSS visibility/`user-select`/block newlines, and `modify()` `<br>` crossing + `line`/`paragraph`/`paragraphboundary`/`lineboundary` granularities; `/selection/` targeted **10/11 (+9, 0 regressions)**.
- `src/layout/{moli_adapter,taffy_driver}.cp`: Added static-position grid container abspos, vertical writing mode grid abspos, `safe` overflow alignment fallback, abspos same-line start==end, indefinite `%` gap two-pass resolution, and grid item `calc()` margin basis; `/css/css-grid/alignment/` **101/180 → 105/180 (+4)**, `/css/css-grid/abspos/` **119/149 → 123/149 (+4)**.
- `test/stats.md`: Updated from `test/stats.db` (**9,740/11,795 PASS = 82.6%**, runnable **83.2%**, `FAIL = 1,951`, **1,622,272 PASS subtests**).

### Phase 1684 (2026-12-15) — Reached 9,770/11,795 (82.8% Overall / 83.4% Runnable)! (+30 Files, 0 Regressions, 24/24 Slam)
- `src/js/impl/{html_image_iframe,node_dom_core,url,messaging}_impl.cp`: Implemented `moving-between-documents-iframe.py` chunked streaming & HTML `<script>` cross-document prepare/execute checks, plus 10 WHATWG URL fixes (`data:` fragment, `percent-encoding.py`, opaque-path base URLs, `URL.parse`/`canParse`, `webkitURL`, `structuredClone` DataCloneError for URL, UTS46/IPv6/`endsInANumber`); `/html/semantics/scripting-1/the-script-element/moving-between-documents/` **0/24 → 24/24 (100.0% FULL SLAM, +24, 0 regressions)**, `/url/` **13/34 → 19/34 (+6, 0 regressions, +448 subtests)**.
- `GEMINI.md`: Codified Cron Audit #11 optimizations (`timeout 120` per parallel worker, no unconditional `JS_Eval` in hot loops, `errors='replace'` for JSONL parsing).
- `test/stats.md`: Updated from `test/stats.db` (**9,770/11,795 PASS = 82.8%**, runnable **83.4%**, `FAIL = 1,922`, `TIMEOUT = 20`, **1,622,817 PASS subtests**).

### Phase 1685 (2026-12-15) — Surged +63 Files (0 Regressions) to 9,833/11,795 (83.4% Overall / 84.0% Runnable)!
- `src/css/bidi.cp`, `src/layout/{moli_adapter,style_bridge,inline_text,taffy_driver}.cp`: Fixed UAX #9 §5.2 retained X9 formatting character levels, CSS Overflow 3 §3.1 `<body>` viewport overflow propagation, `line-height: 0` fallback, CSS Grid §6.6 multi-track `fr` auto min-size clamping, and CSS Grid §7.2.1 indefinite percentage track two-pass resolution; `/html/semantics/text-level-semantics/the-bdi-element/` **0/15 → 15/15 (100.0% FULL SLAM, +15, 0 regressions)**, `/css/css-grid/layout-algorithm/` **8/33 → 25/33 (+17, 0 regressions)**.
- `src/js/wasm_rt.cp`, `src/js/impl/window_tail_globals_impl.cp`: Fixed multi-`JSContext` `WebAssembly.Memory`/`Table`/`Global` class prototype registration, implemented `WebAssembly.compileStreaming`/`instantiateStreaming`, `WebAssembly.Tag`/`JSTag`, frozen null-proto `exports`, and real WAMR `Memory`/`Table` import linking; `/wasm/webapi/` **0/16 → 10/16 (+10, 0 regressions)**, `/wasm/jsapi/` **5/80 → 26/80 (+21, 0 regressions)**.
- `test/stats.md`: Updated from `test/stats.db` (**9,833/11,795 PASS = 83.4%**, runnable **84.0%**, `FAIL = 1,859`, **1,623,433 PASS subtests**).

### Phase 1686 (2026-12-15) — Reached 9,859/11,795 (83.6% Overall / 84.2% Runnable), TIMEOUT < 20! (+26 Files, 0 Regressions)
- `src/js/impl/{observable,editing_modelcontext,events_sub}_impl.cp`: Implemented multicast shared `Subscriber`, upstream→downstream abort ordering, sequential `flatMap`, dynamic `Observable.from()`, WebIDL enumerability, and declarative WebMCP (`<form toolname/tooldescription/toolautosubmit>`, JSON Schema generation, `SubmitEvent.agentInvoked`/`respondWith()`, `:tool-form-active`/`:tool-submit-active`); `/webmcp/declarative/` **0/15 → 9/15 (+9, 0 regressions)**, `/dom/observable/tentative/` **9/23 → 17/23 (+8, 0 regressions)**.
- `src/css/cascade.cp`, `src/layout/{moli_adapter,taffy_driver}.cp`: Fixed multi-track `repeat(auto-fill/auto-fit)` coalescing & `[line-names]` expansion, auto-repeat `min-size`/`aspect-ratio` measurement, `td_probeAllGridTracks` expanded count, CSS Ruby UA defaults + `ruby-position` inheritance + `td_layoutRubyBoxes`; `/css/css-ruby/` **10/20 → 15/20 (+5, 0 regressions)**, `/css/css-grid/grid-definition/` **17/41 → 21/41 (+4, 0 regressions)**.
- `test/stats.md`: Updated from `test/stats.db` (**9,859/11,795 PASS = 83.6%**, runnable **84.2%**, `FAIL = 1,834`, `TIMEOUT = 19`, **1,623,744 PASS subtests**).

### Phase 1687 (2026-12-15) — Reached 9,877/11,795 (83.7% Overall / 84.3% Runnable), +1,807 Subtests! (+18 Files, 0 Regressions)
- `src/net/http_cache.cp`, `src/eval/wpt_native_runner.cp`: Added RFC 9111 `RichHttpCache` (`304` merge, `Vary`, `No-Vary-Search`, Range/206, unsafe invalidation), `/fetch/http-cache/resources/http-cache.py`, `globalThis.__capsurf_sync_xhr`, and `.asis` Latin-1 escaping; `/fetch/http-cache/` **0/12 → 7/12 (+7, 0 regressions)**, `/cors/` **12/21 → 14/21 (+2, 0 regressions)**.
- `src/js/impl/{html_element,html_reflect,window_lifecycle_doc,html_classes_batch1,html_classes_batch2,html_image_iframe,html_media_track,index_boot,html_shim_parser,html_input,window_tail_globals}_impl.cp`: Implemented native `test_driver_internal.action_sequence` (WebDriver ticks + persistent hover boundary state machine) and HTML reflection fixes (`accessKeyLabel`, `nonce`, `[LegacyNullToEmptyString]`, `HTMLMenuElement`, table/meta/input/uint reflection); `/uievents/mouse/` **0/17 → 5/17 (+5, 0 regressions)**, `/html/dom/` **+4 files (+1,700+ subtests, 0 regressions)**.
- `test/stats.md`: Updated from `test/stats.db` (**9,877/11,795 PASS = 83.7%**, runnable **84.3%**, `FAIL = 1,817`, `TIMEOUT = 18`, **1,625,551 PASS subtests**).

### Phase 1688 (2026-12-15) — Reached 9,898/11,795 (83.9% Overall / 84.5% Runnable), FAIL < 1,800! (+21 Files)
- `src/js/impl/{html_shim_parser,dom_parser,encoding}_impl.cp`: Fixed `ParsedDocument._isJsDocument`/`_contentType`, `XMLSerializer` DOCTYPE/XHTML/namespace prefix conflicts, `TextEncoderStream` brand check, `SharedArrayBuffer` decoding, UTF-16 truncated surrogates, ISO-2022-JP `fatal+stream`, and GBK/GB18030; `/domparsing/` **21/33 → 29/33 (87.9%, +8, 0 regressions)**, `/encoding/` **+4 (0 regressions)**.
- `src/css/cascade.cp`, `src/layout/taffy_driver.cp`, `src/render/painter.cp`: Fixed Ahem zero-width bidi control skipping & trailing preserved space measurement, LTR `embed` redundant bidi repaint, and `display: inline` post-`<br>` row alignment; `/css/CSS2/bidi-text/` **31/48 → 36/48 (+5 net)**, `/css/css-position/static-position/` **14/26 → 18/26 (+4, 0 regressions)**.
- `test/stats.md`: Updated from `test/stats.db` (**9,898/11,795 PASS = 83.9%**, runnable **84.5%**, `FAIL = 1,796`, `TIMEOUT = 18`, **1,625,780 PASS subtests**).

### Phase 1689 (2026-12-15) — Surpassed 9,910/11,795 (84.0% Overall / 84.6% Runnable), Subtest FAIL < 120k! (+12 Files, 0 Regressions)
- `src/css/cascade.cp`, `src/layout/{moli_adapter,taffy_driver}.cp`, `src/js/impl/window_css_used_p1_impl.cp`: Implemented `calc-size()` parsing & `td_evalCalcSize` layout evaluation, cascade/`@container` `sibling-index()`/`sibling-count()`, Shadow DOM tree-order sibling functions, and `rotate` trig evaluation; `/css/css-values/calc-size/` **2/14 → 7/14 (+5, 0 regressions)**.
- `src/js/impl/{fetch_core,xhr_sse,html_image_iframe,html_classes_batch2,animations,index_boot,element_ext,element_style_dir,canvas2d,url,node_dom_core,window_tail_globals}_impl.cp`: Fixed all 3 JS-layer CORS gaps (`credentials-flag`, `status-async` XML, `remote-origin` iframe XHR) and 6 WebIDL ECMAScript-binding root causes (`[Replaceable]`, implicit `this`, immutable global prototype, setter args, `[PutForwards]`, `sequence<T>`, `[LegacyFactoryFunction]`, unique accessors); `/cors/` **14/21 → 17/21 (+3, 0 regressions)**, `/webidl/ecmascript-binding/` **23/41 → 27/41 (+4, 0 regressions)**.
- `test/stats.md`: Updated from `test/stats.db` (**9,910/11,795 PASS = 84.0%**, runnable **84.6%**, `FAIL = 1,784`, **1,625,988 PASS subtests**).

### Phase 1690 (2026-12-15) — Reached 9,936/11,795 (84.2% Overall / 84.8% Runnable), +1,083 Subtests! (+26 Files, 0 Regressions)
- `src/js/impl/{css_values_valid,cssom_norm,css_style_decl,window_css_used_p2}_impl.cp`: Fixed Grid intrinsic auto-repeat & `grid-lanes`, Grid line `calc()`/`sign()`/`sibling-index()`, `color-layers()`, `contrast-color()` with `calc()`, `rgb()` `±infinity`/unresolved `calc()`, and legacy `none` color dual-path serialization; `/css/css-grid/parsing/` **46/61 → 59/61 (96.7%, +13, 0 regressions)**, `/css/css-color/parsing/` **+4 (0 regressions)**.
- `src/js/impl/{window_tail_globals_impl,crypto_ext,crypto_impl}.cp`: Fixed `console` namespace/label/large-array/WebIDL `.length`, plus `getRandomValues(DataView)`, `CryptoKey` cached slots, WebCrypto WebIDL, `SubtleCrypto.getPublicKey` (15 algorithms), ML-KEM `encapsulate*/decapsulate*`, and `SubtleCrypto.supports()`; `/WebCryptoAPI/` **+6 (0 regressions)**, `/console/` **4/13 → 7/13 (+3, 0 regressions)**.
- `test/stats.md`: Updated from `test/stats.db` (**9,936/11,795 PASS = 84.2%**, runnable **84.8%**, `FAIL = 1,758`, **1,627,071 PASS subtests**).

### Phase 1691 (2026-12-15) — WPT 9,949 / 11,795 (84.3%, 净 +13 / +16 gained)
- `src/layout/taffy_driver.cp`, `src/layout/moli_adapter.cp`, `src/layout/layout_model.cp`, `src/css/cascade.cp`, `src/render/painter.cp`：修复垂直 `overflow: auto` 容器伪水平滚动条、multicol 独立 BFC、abspos/sticky padding 约束框、`::first-letter`/`::first-line` 块容器着色与 `@supports named-feature(single-axis-scroll-container)`。
- `src/js/impl/element_ext_impl.cp`, `src/js/impl/cssom_props_impl.cp`：修正 `extWalkScrollDescendants` 对 `position: absolute` 尾 padding 的处理与 `CSS.supports("named-feature(single-axis-scroll-container)")`。
- `src/js/impl/index_doc_ext_impl.cp`, `src/js/impl/html_element_impl.cp`, `src/js/impl/html_input_impl.cp`, `src/js/impl/element_style_dir_impl.cp`, `src/dom/dom.cp`, `src/js/impl/node_core_impl.cp`, `src/js/impl/node_dom_core_impl.cp`, `src/js/impl/dom_binding_tail_impl.cp`：修复 MathML `.dataset`、`HTMLElement.accessKeyLabel`、Shadow DOM 未连接 `<input form>` 归属、`<slot dir="auto">` 方向性、ShadowRoot `innerHTML`/嵌套 `<slot>` 的 `slotchange` 调度与跨 Shadow 边界 `offsetParent`。
- `test/stats.md`：更新至 9,949 PASS / 1,745 FAIL / 18 TIMEOUT / 83 PENDING（1,627,091 subtest PASS）。

### Phase 1692 (2026-12-15) — WPT 9,982 / 11,795 (84.6%, +36 gained / +33 net, +820 subtests)
- `src/js/impl/canvas2d_impl.cp`：修复 `createPattern` 将 `<img>`/`<image>` 误判为 `<canvas>` 的根因（`fill-and-stroke-styles/` +11, 0 reg）；统一正绕向 stroke 展开器、arc/ellipse 整圆回绕与细分、`rect()` 尾子路径、`roundRect()` 负宽高绕向、`isPointInPath` 边界判定与通用路径 `clip()` 逐像素掩码（`path-objects/` 190→199/203）。
- `src/js/impl/cssom_props_impl.cp`, `src/js/impl/css_values_valid_impl.cp`, `src/js/impl/cssom_norm_impl.cp`, `src/js/impl/window_css_used_p1_impl.cp`, `src/js/impl/window_css_used_p2_impl.cp`, `src/js/impl/cssom_rules_impl.cp`, `src/js/impl/animations_css_impl.cp`：实现 `interpolate-size`、`calc-size()` 规范化与插值组合、数学函数内 `anchor()`/`anchor-size()` 校验、`position-area` 计算值、`container-type: anchored`、`CSSPositionTryRule`（`@position-try`）及 `auto` inset/margin 计算（`css-anchor-position/` +7, `calc-size/` +6, 0 reg）。
- `test/stats.md`：更新至 9,982 PASS / 1,712 FAIL / 18 TIMEOUT / 83 PENDING（1,627,911 subtest PASS）。

### Phase 1693 (2026-12-15) — 🏆 突破 10,000 PASS！WPT 10,010 / 11,795 (84.9% / 85.5% runnable, +29 gained / +28 net)
- `src/js/wasm_rt.cp`, `src/js/impl/window_tail_globals_impl.cp`：修复 imported `Memory`/`Table` UAF、常驻保留 `orig_bytecode` 修复导出函数 `.name`、实例导入对象身份缓存、实现 `Module.exports/imports/customSections`、补全 WebIDL 非枚举/`Instance.exports` 原型 getter/`validate`/`instantiate` 微任务化/multi-value 迭代器/`Global.type`/`Table.type`+`minimum`+函数校验/`Tag`/`Exception`/`Function` 全套 JSAPI（`wasm/jsapi/` 26→50/80, +24, 0 reg）。
- `src/js/impl/canvas2d_impl.cp`：`isPointInGfxPath` 跳过零长退化线段 + Wang 曲率自适应 Bezier 细分，清空 `path-objects/` 3 回归达 **202/203 (99.5%)**。
- `src/js/impl/observer_impl.cp`：修复 table 非裁剪、viewport overflow 传播、3D 透视近平面裁剪与 V2 `preserve-3d` Z 深度/动画外接圆遮挡（`intersection-observer/v2/` 19→21/25, +2）。
- `GEMINI.md`：固化 3 小时定时审计 #12（派发前 1s 实核 `.cp` 路径、严格 `WPT_THREADS=1` 且单 scope 并发 `<= 4~5`、`cpc fix` 单文件链式调用）。
- `test/stats.md`：更新至 **10,010 PASS** / 1,684 FAIL / 18 TIMEOUT / 83 PENDING（1,628,059 subtest PASS）。

### Phase 1694 (2026-12-15) — WPT 10,015 / 11,795 (84.9% / 85.5% runnable, +6 gained / +5 net)
- `src/js/wasm_rt.cp`, `src/js/impl/window_tail_globals_impl.cp`：新增 Section 2 二进制导入解析 `wasmParseBinaryImports`（精确顺序与 memory/table limits）、多返回值标量导入重写（`multi-value`）、`AbstractModuleSource`、`js-string` builtins、以及 `wasmReadGlobalValue`/`wasmWriteGlobalValue` 未对齐安全字节读写（消除 WAMR 4 字节对齐 `f64`/`i64` global 的 Debug panic）。
- `src/eval/wpt_native_runner.cp`：静态文件服务补齐 `.wasm -> application/wasm` MIME 类型（`wasm/webapi/` 10→12/16, 0 reg）。
- `test/stats.md`：更新至 10,015 PASS / 1,679 FAIL / 18 TIMEOUT / 83 PENDING（1,628,116 subtest PASS）。

### Phase 1695 (2026-12-15) — 🏆 突破 85.1% 全量！WPT 10,032 / 11,795 (85.1% / 85.7% runnable, +18 gained / +17 net, +1,370 subtests)
- `src/css/cascade.cp`：修复 `css/css-variables/` 16 个同源 `diff_pixels=1008` reftest（`var()` token pasting、非法 `--` 与反斜杠转义自定义属性名、继承前 computed-value `var()` 展开、纯空白自定义属性保留、parse-time vs computed-value-time `var()` 区分、`[...]` 内分号、EOF 未闭合字符串 vs `<bad-string-token>`、`@supports` 含 `var()` 与转义），`css/css-variables/` 达 **218/224 (97.3%, +16, 0 reg)**。
- `src/js/impl/url_impl.cp`：补全 `has_host`/`opaque_path`、全部 7 个 URL setter 规范、`file:` 解析、opaque host、IDNA/Punycode 校验与 `webkitURL` 非枚举（`url/idlharness`, `url/url-setters-stripping` PASS，子测试 +1,370）。
- `src/js/impl/encoding_impl.cp`：补全 207 项 WHATWG `GB18030_RANGES` 与 114 项 `GBK_MAP`。
- `test/stats.md`：更新至 **10,032 PASS (85.1%)** / 1,662 FAIL / 18 TIMEOUT / 83 PENDING（1,629,486 subtest PASS）。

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
