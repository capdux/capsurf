# CapSurf 测试统计汇总（由 `test/stats.db` 自动生成，请勿手改）

> 更新时间：`2026-12-14T17:06:48Z` | 数据源：`test/stats.db` (SQLite) | 管理脚本：`python3 scripts/stats_db.py`

## 1. WPT 全局精确去重汇总（按文件唯一主键 `suite, path`，零父子重叠）

| 指标 | 数量 | 占比 |
|---|---:|---:|
| 清单总文件数 | **11795** | 100.0% |
| `PASS`（已确认全绿文件） | **7200** | 61.0% |
| `FAIL`（逐文件实测失败） | **3259** | 27.6% |
| `UPSTREAM_BUG`（上游缺陷） | **0** | 0.0% |
| `PENDING`（待逐文件入库） | **1288** | 10.9% |
| 逐测试点（`test_subtests`） | **292360/512027** | 57.1% |

## 2. 历史目录级快照（来自 `dir_snapshots`，已按唯一目录去重）

| 目录 | 通过/总数 | 最新 Phase | 备注 |
|---|---:|---:|---|
| `/svg/shapes/` | **28/28** | Phase 1613 | Phase 1613 `painter.cp` 为 `<svg>` 非 CSS px 尺寸应用 `eff_zoom` 缩放（`pathlength-005.html` 全绿，1.80s！） / **100% 满贯收官!** |
| `/html/dom/elements/the-innertext-and-outertext-properties/` | **20/20** | Phase 1611 | Phase 1611 `html_innertext_slot_impl.cp` 补齐 `<rp>` 默认 `display:none`（`getter.html` **276/276** 全绿，全目录 **100.0%**!） / **100% 满贯收官!** |
| `/html/semantics/embedded-content/the-img-element/` | **5/5** | Phase 1609 | Phase 1609 `html_image_iframe_impl.cp` 具备 `viewBox` + 单轴显式 px 时两轴均除 `density`（**277 → 285/285**，全目录 **100.0%**!） / **100% 满贯收官!** |
| `/selection/shadow-dom/` | **16/19** | Phase 1606 | Phase 1606 `range_impl.cp`/`selection_impl.cp` 修复跨 shadow `setStart`/`setEnd` 塌缩（**50 → 51/58**）；余 3 项为 variant 清单与 tentative 规范冲突 / 3 项 tentative/variant |
| `/css/CSS2/abspos/` | **10/10** | Phase 1596 | Phase 1596 `painter.cp` CSS 2.1 附录 E 四层绘制顺序修复（`static-inside-table-cell.html` 全绿） / **100% 满贯收官!** |
| `/FileAPI/file/` | **5/5** | Phase 1595 | Phase 1595 `request_response_impl.cp` multipart CRLF/转义 + `wpt_native_runner.cp` `/echo-content.py` 本地路由（**+4/+46**） / **100% 满贯收官!** |
| `/html/semantics/forms/form-submission-0/` | **5/5** | Phase 1595 | Phase 1595 `formdata_filereader_impl.cp` CESU-8 孤立代理项转 U+FFFD（`form-data-set-usv.html` 全绿） / **100% 满贯收官!** |
| `/html/semantics/forms/the-textarea-element/` | **17/17** | Phase 1594 | Phase 1594 `src/html/entities.cp` 补齐命名实体 `&lrm;`/`&rlm;`（`textarea-newline-bidi.html` 全绿） / **100% 满贯收官!** |
| `/css/css-animations/` | **58/58** | Phase 1593 | Phase 1593 复扫 `WPT_THREADS=1` **58/58 全绿 (11.9s)** / **100% 满贯收官!** |
| `/html/browsers/history/` | **17/18** | Phase 1593 | Phase 1593 修复 `document_location.html` `[LegacyUnforgeable]` getter/setter 去重缓存（16→17/18） / 仅余 `navigation-in-onload.html`（需 popup `<body onload>` + 表单替换导航） |
| `/encoding/streams/` | **14/14** | Phase 1592 | Phase 1592 补齐 `TextEncoderStream`/`TextDecoderStream` 原型 getter、iframe 跨 realm 构造器包装与 `makeReadResultForStream`（`realms.window.html` **12/12** 全绿） / **100% 满贯收官!** |
| `/svg/geometry/` | **22/22** | Phase 1591 | Phase 1591 复扫 **22/22 全绿 (1,642ms)** / **100% 满贯收官!** |
| `/css/css-syntax/` | **23/24** | Phase 1591 | `input-preprocessing` (`\ud800`->`\ufffd`) 与 `charset/*` 7 项全部转绿 / `non-ascii-codepoints` (上游 WPT L73-74 缺逗号笔误) |
| `/css/css-ui/` | **44/47** | Phase 1591 | 复扫确认剩余 3 项均为上游 WPT 缺陷/矛盾：`cursor-computed` 漏 `)` 与笔误、`outline-color-computed` 状态泄漏、`canonical-order-outline-sub-properties-001` 与 `outline-invalid` 对 `invert` 矛盾 / **引擎 100%!** |
| `/css/css-images/parsing/` | **24/24** | Phase 1590 | `isValidGradientFull` + `normalizeGradientFn` 全绿 / **100% 满贯收官!** |
| `/css/css-masking/` | **159/159** | Phase 1589 | **6 子目录 100% 通关**：`clip/` **9/9**、`parsing/` **28/28**、`clip-rule/` **1/1**、`hit-test/` **5/5**、`mask-image/` **53/53**、`clip-path/` **61/61**；`animations/`: **`clip-composition` 72/72**、**`mask-no-interpolation` 42/42**、**`geometry-box` 14 |
| `/css/css-masking/clip-path/` | **61/61** | Phase 1589 | Phase 1589 **`interpolation.html` (3/3)** & **`clip-path-svg-text-backdrop-filter.html` (1/1)** 双全绿（收紧 `elMayHaveAnimOrTrans` 快照捕获 + `ClipPathKind.Url` + `PROP_BACKDROP_FILTER`） / **100% 满贯收官!** |
| `/css/css-backgrounds/` | **115/115** | Phase 1588 | Phase 1588 (`background-shorthand-serialization`, `border-image-{outset,slice}-computed` 全绿 **3/3, 25/25**，100% 满贯收官!) |
| `/css/css-shapes/` | **70/70** | Phase 1587 | Phase 1587 (`shape-function-computed` **35/35**, `shape-function-valid` **51/51** 全绿，回归 100%) |
| `/css/css-color-adjust/` | **22/36** | Phase 1581 | Phase 1581 **`color-scheme-iframe-dynamic`** 全绿（`21→22/36, +2` 子测，`dtlUsedColorSchemeDark` 查询 `matchMedia`）；Phase 1580 `preferred-change-same-origin` 全绿 / 余 14 项 `color-scheme-iframe-*` |
| `/css/css-variables/` | **222/224** | Phase 1576 | Phase 1576 `variable-presentation-attribute` **35→37/48 (+2, 累计 +6!)**（`baseline-shift` & `color-interpolation-filters` 转绿）；Phase 1574 `#box1..3`/`#test4` 全绿 / `variable-presentation-attribute` (37/48)、`test_variable_legal_values` (19/23) |
| `/css/css-position/static-position/` | **14/26** | Phase 1575 | Phase 1575 **全部 12/12 `inline-level-absolute-in-block-level-context-001..012` 通关！**（`+8`，`cascade.cp` `PROP_TEXT_ALIGN`/`CssTextAlign` + `moli_adapter.cp` 百分比 `transform_tx`/`transform_ty` 回填 `lbox.transform_matrix`） / 余 `htb-*`(4)、`vlr/vrl |
| `/css/filter-effects/` | **146/164** | Phase 1572 | Phase 1572 **`filter-cb-abspos-inline-001` (1/1, 82ms)** 通过（`cascade.cp` `PROP_FILTER` + `moli_adapter.cp` 透传 `has_filter_effect`）；Phase 1556 **`backdrop-filter-opacity-rounded-clip` (1/1, 83ms)** 通过 / 余 18 项集中于 `backdrop-filter` 像素合成 |
| `/css/css-conditional/` | **135/135** | Phase 1570 | Phase 1570 **`multiple-conditions-001` (1/1, 93ms)** 全绿通关（`wpt_native_runner.cp` 修复顶层注释节点 `doc.root_element` 收集）；全目录 **100% 通关不再重测！** / **0 项（100% 通关）** |
| `/css/css-grid/parsing/` | **51/61** | Phase 1570 | Phase 1570 **`grid-content-sized-columns-resolution` (42/42, 100%!)**（补齐 `min-content`/`max-content` `tr.intrinsic_limit`）；Phase 1569 按 span 分组四阶段分配 / 仅余 10 项 `.tentative` |
| `/css/css-lists/` | **129/182** | Phase 1564 | Phase 1564 校准实测 **129/182** 并补齐 `::before`/`::after` `counter-reset`/`counter-set`（`counters-scope-001..004` 误差全面下降）；Phase 1563 `marker-quotes` & `marker-counter` 双全绿 / `counter-001..004`、`counter-set-001/002`、`counters-001..004` |
| `/css/css-easing/` | **7/7** | Phase 1555 | Phase 1555 **`step-jump-both/end/none/start`** 4 项全绿（`PROP_ANIMATION_FILL_MODE` 结束态回落），**全目录 7/7 (100%) 通关不再重测** / — |
| `/css/css-scrollbars/` | **57/57** | Phase 1553 | Phase 1553 **`scrollbar-width-003`** & **`scrollbar-width-004`** 双全绿（RTL 左侧溢出 `scrollWidth` + `vertical-rl` 右对齐），**全目录 57/57 (100%) 通关不再重测** / — |
| `/css/css-typed-om/` | **254/256** | Phase 1551 | Phase 1551 **`background-size` (35/35, 528ms)** 全绿（`isLengthOrPercentOnlyProperty` 补齐）；Phase 1549 **+3**；Phase 1548 **+6**；Phase 1547 **+10** / 仅余 2 项上游 harness `<position>`（不再重测） |
| `/css/css-properties-values-api/` | **101/124** | Phase 1551 | Phase 1551 **`registered-property-computation-color-004` (1/1)**、**`-006` (1/1)**、**`custom-property-animation-used-in-shorthand` (1/1)** 三全绿（`CssRuleKind.Property` + `background-color: currentcolor` + `__capsurf_syncAtProperties`） / — |
| `/dom/nodes/` | **237/251** | Phase 1543 | Phase 1543 **`insertion-removing-steps/Node-appendChild-script-and-style` 5/5 (139ms)** 全绿；Phase 1542 **`Document-createEvent.https` 279/279** & **`query-target-in-load-event` 1/1** / `contenttype_datauri_02`, `remove-and-adopt-thcrash` (1/ |
| `/css/css-cascade/` | **90/90** | Phase 1538 | Phase 1538 **`all-prop-revert-layer` (323/323, 21.4s)** & **`all-prop-001` (1/1, 70ms)** 双全绿（`window_css_gcs_impl` 补齐 9 项 SVG 初始值 + `ulimit -s 65536`），**全目录 90/90 (100%) 通关不再重测** / — |
| `/css/css-display/` | **51/52** | Phase 1537 | Phase 1537 **`display-contents-before-after-002` (1/1, 96ms)** & **`display-contents-whitespace-inside-inline` (1/1, 69ms)** 双全绿；Phase 1524 `display-contents-inline-001` (1/1) / 仅余 `testdriver` 交互项 |
| `/css/css-conditional/container-queries/` | **53/67** | Phase 1516 | Phase 1516 `cascade.cp` `container_rules` 扩至 64（**`font-relative-units` 全绿**）+ `selection_impl.cp` `@tls` 零崩溃；余 14 项 |
| `/css/css-color/` | **53/56** | Phase 1514 | Phase 1514 **`color-computed-rgb` 94/99 (+12)**；Phase 1513 **`color-computed-hsl` (3,753/3,753)** & **`color-computed-hwb` (56/56)** 双全绿 / `color-computed-color-mix-function` (868/956)、`color-computed-relative-color` (1,101/1,169)、`color-co |
| `/css/css-flexbox/` | **261/261** | Phase 1478 | `inline-flexbox-vertical-rl-image-flexitem-crash-print` (**1/1** `content: url(...)` + GIF 解码全绿)，**全目录 261/261 (100%) 通关不再重测** / — |
| `/css/css-values/hypot-` | **3/3** | Phase 1477 | `hypot-pow-sqrt-computed` **53/53** (`z-index: sqrt(sibling-index())`) 转绿，已全过不再重测 / — |
| `/css/css-values/signs-abs-computed` | **1/1** | Phase 1475 | `rotate` 数学函数保留元素 `font_size` 求值 (+2)，已全过不再重测 / — |
| `/dom/ranges/` | **30/36** | Phase 1472 | Phase 1472 `detachChildInternal` 同步清理 `_doctype`（**`Range-mutations-replaceChild` 60/60 全绿**，非 iframe 31 项全绿） / 5 项 iframe/async 测试 |
| `/css/css-text/tab-size/tab-size-inheritance-001` | **1/1** | Phase 1468 | 等宽字体度量与 IFC `.Baseline` 叶子文本 `descent` 对齐修复 / — |
| `/streams/readable-byte-streams/` | **10/10** | Phase 1466 | Phase 1466 修复已释放锁 `byob_requests[0]` 与 default `read_requests` 竞态（`general.any.html` 全绿），**全目录 100% 达成不再重测** |
| `/css/css-values/minmax-` | **19/19** | Phase 1465 | `minmax-length-percent-serialize` 转绿 (+1/+2)，已全过不再重测 / — |
| `/css/cssom-view/dom-element-scroll` | **1/1** | Phase 1465 | `overflow: visible` 无 scrolling box 时 `scrollTop`/`scrollLeft` 归零 / — |
| `/css/css-values/tree-counting/` | **11/23** | Phase 1464 | `palette-mix` 与 `rotate` 转绿 (+2 文件/+4 子测)；仅余 `registered-properties-dynamic` (`--time`/`--angle` `calc`) |
| `/css/css-values/urls/url-request-modifiers-font-face-parsing` | **1/1** | Phase 1463 | `@font-face` `src` 重复 modifier 校验转绿 / — |
| `/encoding/` | **30/49** | Phase 1457 | Phase 1457 修复 `xhr_sse_impl.cp` `overrideMimeType`/BOM/`Replacement` 与 `encodeInto` detached buffer：`replacement-encodings` **12/12**、`encodeInto` **111/111** 全绿（**+2 文件全绿**） |
| `/WebCryptoAPI/digest/` | **5/5** | Phase 1452 | Phase 1452 接入 Zig `std.crypto.hash.sha3` 补齐 `SHA3-256/384/512`、`cSHAKE128/256`、`TurboSHAKE128/256`、`KT128/256`（**+4/+419**），全量收官（已全过不再重测） |
| `/WebCryptoAPI/derive_bits_keys/` | **18/19** | Phase 1452 | Phase 1452 接入 OpenSSL `PKCS5_PBKDF2_HMAC` 与 `deriveKey` KDF 目标（`hkdf` **3,661/3,661**、`pbkdf2` **9/9 8,640/8,640**、`ecdh_*` **2/2 71/71**、`cfrg_curves_*` **4/4 70/70**、`derive_key_and_encrypt` **1/1 5/5** 非 tentative 全绿）；仅余 `argon2.tentativ |
| `/WebCryptoAPI/encrypt_decrypt/` | **7/7** | Phase 1449 | Phase 1449 修复 OpenSSL 3.5.9 OCB 解密 `EVP_CTRL_AEAD_SET_TAG` 两段调用顺序，`aes_ocb.tentative` 全绿（**+1/+48**），全量收官（已全过不再重测） |
| `/css/css-values/round-` | **4/4** | Phase 1447 | `round-mod-rem-serialize` (`calc(NaN)`/`calc(±inf)` -> `matrix(0,...)`) 转绿 (+1/+3)，已全过不再重测 / — |
| `/WebCryptoAPI/import_export/` | **20/20** | Phase 1446 | Phase 1446 修复 EC JWK 私钥长度校验与 P-521 压缩点 `EC_POINT_oct2point` 解压（**+3/+56**），全量收官（已全过不再重测） |
| `/css/css-fonts/parsing/` | **82/82** | Phase 1446 | `font-valid` (`caption`/`icon`) 转绿 (+1/+6)，已全过不再重测 / — |
| `/WebCryptoAPI/generateKey/` | **38/38** | Phase 1444 | Phase 1444 修复 `P-521` SEC1、`Ed25519`/`X25519`/`X448` PKCS8/SPKI/JWK `"x"` 与 `ML-DSA` `"pub"`，全量收官（已全过不再重测） |
| `/WebCryptoAPI/wrapKey_unwrapKey/` | **1/1** | Phase 1444 | Phase 1444 修复非可提取 `Ed25519` 私钥 `pkcs8`/`jwk` unwrap，全量收官（已全过不再重测） |
| `/WebCryptoAPI/sign_verify/` | **9/9** | Phase 1443 | Phase 1443 补齐 ECDSA SHA-1、RSA-PSS/PKCS1-v1_5 SHA-1 降级回退与 KMAC `outputLength` 校验，全量收官（已全过不再重测） |
| `/css/css-content/` | **9/9** | Phase 1443 | Phase 1443 补齐 `counter()` 空 `symbols()` 拦截，全量收官（已全过不再重测） |
| `/css/css-multicol/` | **32/32** | Phase 1441 | `column-pseudo-valid` 链式伪元素转绿，已全过不再重测 / — |
| `/compression/` | **19/19** | Phase 1440 | Phase 1440 修复 Brotli 单符号前缀码 `NSYM=0` 0-bit 编码，全量收官（已全过不再重测） |
| `/css/css-logical/` | **58/58** | Phase 1438 | `border-{block,inline}-color-invalid` 拦截混用 `rgb()`，已全过不再重测 / — |
| `/css/css-overscroll-behavior/` | **2/2** | Phase 1437 | 已全过不再重测 / — |
| `/css/css-transitions/` | **20/20** | Phase 1437 | `all-interpolates-same-as-explicit-property` (`125%`) 转绿，已全过不再重测 / — |
| `/css/css-backgrounds/parsing/` | **74/74** | Phase 1433 | `border-image-outset-computed` (`sign(2cqw - 10px)`) 转绿，已全过不再重测 / — |
| `/css/css-tables/` | **18/18** | Phase 1432 | `table-row-group-color-inheritance-001` 转绿，已全过不再重测 / — |
| `/css/css-ui/parsing/` | **36/39** | Phase 1432 | `cursor-computed` 渐变放行（+1 子测） / 3 项 WPT 上游拼写/遗留 `invert`/`outline-color` 隔离 |
| `/svg/coordinate-systems/` | **8/15** | Phase 1429 | Phase 1429 复测 `8/15 (8/15 subtests)`（`url(#pattern)` 未命中渐变返回透明） |
| `/css/css-masking/parsing/` | **28/28** | Phase 1428 | `mask-image-computed` 转绿，已全过不再重测 / — |
| `/css/css-shapes/parsing/` | **13/13** | Phase 1427 | `shape-outside-computed` (`sign(1em - 1px)`) 转绿，已全过不再重测 / — |
| `/css/css-overflow/parsing/` | **32/32** | Phase 1426 | `scroll-buttons-{valid,invalid}` 转绿，已全过不再重测 / — |
| `/css/css-transforms/parsing/` | **28/28** | Phase 1426 | `scale-parsing-valid` (`normScaleTokens`) 转绿，已全过不再重测 / — |
| `/css/selectors/` | **45/67** | Phase 1424 | `dir-selector-querySelector` (`:dir()` 语法校验) 转绿 / `dir-style-{01a,01b,04}` (reftest) |
| `/dom/observable/` | **14/23** | Phase 1424 | Phase 1424 修复 `Subscriber.length == 0`、`take`/`drop` 负数回绕、`from` 禁字符串与 `error` 透传（**+2/+6**） |
| `/custom-elements/` | **17/17** | Phase 1423 | Phase 1423 注册 `HTMLUnknownElement` 并补齐 `Node`/`Element.prototype.ownerDocument` getter（**+2/+10**，已全过不再重测） |
| `/urlpattern/` | **2/5** | Phase 1422 | Phase 1422 基于 `cap:url/pattern` 原生实装 `URLPattern` 类（**+2/+314**）；余 `baseURL` search/empty group 校验 |
| `/fetch/origin/` | **1/1** | Phase 1421 | Phase 1421 补齐导航 `Origin` 区分、`redirect-and-stash.py` 与 iframe 表单 POST（**+1/+39**，已全过不再重测） |
| `/import-maps/` | **17/17** | Phase 1421 | Phase 1421 实装 `?pipe=sub` `{{GET[k]}}`、`@tls` Import Maps 解析与 CSP 校验（**+17/+23**，已全过不再重测） |
| `/wasm/jsapi/memory/` | **11/11** | Phase 1421 | Phase 1421 实装 `WebAssembly.Memory` 原型链、`grow`/`buffer`/`toFixedLengthBuffer`/`toResizableBuffer`（**+11/+54**，已全过不再重测） |
| `/cors/` | **0/21** | Phase 1421 | Phase 1421 补齐预检/暴露头/Tainted Origin/同步 XHR 头（**+134 子测**）；余 `.py`/`.asis` 服务端端点 |
| `/css/css-box/` | **33/33** | Phase 1419 | `width-invalid.html` (13/13) 全绿 / — |
| `/css/css-contain/` | **69/69** | Phase 1419 | `contain-paint-049` & `content-visibility-hidden-*` 全绿 / — |
| `/css/css-sizing/` | **32/32** | Phase 1419 | `intrinsic-percent-replaced-{028,033}` 全绿 / — |
| `/css/css-break/` | **164/209** | Phase 1418 | `parsing/` 18/18 全绿 / 45 项 print/fragmentation reftest |
| `/css/css-position/` | **108/269** | Phase 1418 | `parsing/` 22/22, `inheritance` 12/12 / `sticky/*`、`static-position/*`、`multicol/*` |
| `/webmessaging/broadcastchannel/` | **4/12** | Phase 1309 | Phase 1309 CP `@tls` 跨 Worker `BroadcastChannel` 路由表 + Worker `Event.isTrusted` 注入（+1 文件） |
| `/WebCryptoAPI/getRandomValues` | **3/3** | Phase 1306 | Phase 1306-1308 (`cap:crypto` 零拷贝原生接入 + `TypeMismatchError`/`detached`/`getAlgName` 全绿) |
| `/shadow-dom/` | **64/100** | Phase 1304 | Phase 1304 修复 `DocumentFragment.removeChild` `isConnected`、非 shadow `<template>` 递归与 `clonable` 浅克隆；`ShadowRoot-interface` **12/12**、`HTMLSlotElement-interface` **18/18**、`form-control-form-attribute` **3/3**、`getElementById-dynamic-001` ** |
| `/fetch/orb/` | **1/5** | Phase 1303 | Phase 1303 补齐 ORB `application/json`/`text/xml`/`application/xml` 拦截（**+7 子测**） |
| `/html/webappapis/scripting/` | **13/21** | Phase 1300 | Phase 1300 补齐 `onpagereveal`/`onpageswap` 与无 `defaultView` 禁用内联事件编译（`uncompiled_event_handler_with_scripting_disabled` 通过）；余 `beforematch`/`beforetoggle`/`reporterror` |
| `/css/css-grid/grid-model/` | **45/55** | Phase 1299 | Phase 1299 修复 `ContentBox` 绝对定位 `min/max` 补齐 `pad_bdr`（`grid-box-sizing-001` 24/24）与根滚动条仅缩减 `html`/`body`（`grid-min-max-height-001` 12/12） |
| `/html/semantics/grouping-content/` | **24/27** | Phase 1298 | Phase 1298 修复 `cascade.cp` 祖先列表查找与 `box_builder.cp` 非列表容器透传计数器及 `painter.cp` `<pre>` 换行（`list-owner-ul/ol`、`not-being-rendered`、`reversed-1d`、`pre-reftest-001` 通过） |
| `/html/infrastructure/` | **14/22** | Phase 1298 | Phase 1298 补齐 `HTMLQuoteElement.cite` URL 解析与 `pipe=sub` `?encoding=` 参数替换（`utf-8?include=scheme` 通过） |
| `/css/css-counter-styles/` | **11/11** | Phase 1293 | Phase 1293 (`WebIDLParser.js` -> `webidl2.js` 映射，全绿) |
| `/css/cssom/` | **114/121** | Phase 1293 | Phase 1293 修复 `constructRule` `@namespace` `nsOpts` 与 reftest `[id]` 全局挂载（`selectorText-namespace` 5/5、`ruleTypeAndOrder` 7/7、`restyle-001` 1/1、`style-attr-clone` 1/1 通过）；余 7 项 |
| `/css/css-fonts/` | **114/121** | Phase 1292 | Phase 1292 修复 `inheritance` (39/39)、`font-computed` (315/315)、`font-stretch-alias` (1/1)、`math-style-001` (1/1)、`test_font_family_parsing` (1,742/2,232) |
| `/css/CSS2/normal-flow/` | **16/16** | Phase 1290 | Phase 1290 (`display: flow-root` BFC 建立，全绿) |
| `/css/css-color/parsing/color-invalid*` | **12/12** | Phase 1289 | Phase 1289 |
| `/html/syntax/parsing/` | **5/12** | Phase 1289 | Phase 1289 修复 `js_element_get_tag_name` 对 `<foreignObject>` 自身提前 break（`foreign-01.html` **37/37** 全绿）；余 `altGlyph` 1/2、实体与片段 |
| `/css/css-display/animations/` | **2/2** | Phase 1288 | Phase 1288 |
| `/css/css-display/focus/` | **1/1** | Phase 1288 | Phase 1288 |
| `/css/css-display/reading-flow/` | **6/6** | Phase 1288 | Phase 1288 |
| `/css/css-flexbox/alignment/` | **1/1** | Phase 1288 | Phase 1288 |
| `/css/css-flexbox/balance/` | **3/3** | Phase 1288 | Phase 1288 |
| `/css/css-flexbox/getcomputedstyle/` | **74/74** | Phase 1288 | Phase 1288 |
| `/css/css-flexbox/intrinsic-size/` | **4/4** | Phase 1288 | Phase 1288 |
| `/html/semantics/embedded-content/media-elements/` | **40/40** | Phase 1288 | Phase 1288 |
| `/html/semantics/tabular-data/` | **11/11** | Phase 1286 | Phase 1286 |
| `/html/semantics/forms/the-label-element/` | **7/7** | Phase 1284 | Phase 1284 |
| `/html/semantics/forms/constraints/` | **12/12** | Phase 1283 | Phase 1283 |
| `/html/webappapis/timers/` | **10/10** | Phase 1281 | Phase 1281 |
| `/selection/textcontrols/` | **5/5** | Phase 1281 | Phase 1281 |
| `/html/webappapis/system-state-and-capabilities/` | **6/6** | Phase 1280 | Phase 1280 |
| `/uievents/legacy-domevents-tests/` | **4/4** | Phase 1280 | Phase 1280 |
| `/webidl/ecmascript-binding/es-exceptions/` | **6/6** | Phase 1280 | Phase 1280 |
| `/webmessaging/multi-globals/` | **4/4** | Phase 1280 | Phase 1280 |
| `/uievents/keyboard/` | **5/5** | Phase 1279 | Phase 1279 |
| `/selection/caret/` | **4/7** | Phase 1279 | Phase 1279 补 `action_sequence` `key` 动作（**+6 子测**）；余 `contenteditable` 方向键与 `after-designMode-off` reftest |
| `/webmessaging/without-ports/` | **29/29** | Phase 1277 | Phase 1277 |
| `/FileAPI/FileReader/` | **1/1** | Phase 1276 | Phase 1276 |
| `/FileAPI/url/` | **3/3** | Phase 1276 | Phase 1276 |
| `/fetch/h1-parsing/` | **3/3** | Phase 1276 | Phase 1276 |
| `/fetch/redirects/` | **1/1** | Phase 1276 | Phase 1276 |
| `/fetch/api/basic/` | **31/31** | Phase 1275 | Phase 1275 |
| `/fetch/api/body/` | **2/2** | Phase 1275 | Phase 1275 |
| `/fetch/security/` | **1/1** | Phase 1275 | Phase 1275 |
| `/fetch/stale-while-revalidate/` | **1/1** | Phase 1275 | Phase 1275 |
| `/streams/piping/` | **13/13** | Phase 1275 | Phase 1275 |
| `/fetch/api/cors/` | **22/22** | Phase 1274 | Phase 1274 |
| `/fetch/api/redirect/` | **15/15** | Phase 1274 | Phase 1274 |
| `/fetch/cross-origin-resource-policy/` | **4/4** | Phase 1274 | Phase 1274 |
| `/fetch/metadata/` | **3/3** | Phase 1274 | Phase 1274 |
| `/fetch/api/abort/` | **3/3** | Phase 1273 | Phase 1273 |
| `/fetch/content-type/` | **4/4** | Phase 1273 | Phase 1273 |
| `/fetch/content-length/` | **3/3** | Phase 1271 | Phase 1271 |
| `/fetch/data-urls/` | **2/2** | Phase 1270 | Phase 1270 |
| `/fetch/range/` | **4/4** | Phase 1269 | Phase 1269 |
| `/fetch/api/credentials/` | **3/3** | Phase 1268 | Phase 1268 |
| `/fetch/nosniff/` | **1/1** | Phase 1268 | Phase 1268 |
| `/fetch/api/policies/` | **4/4** | Phase 1267 | Phase 1267 |
| `/webstorage/` | **3/3** | Phase 1266 | Phase 1266 |
| `/close-watcher/` | **0/3** | Phase 1266 | Phase 1266 摸底；`CloseWatcher` 接口未定义 |
| `/mimesniff/` | **0/1** | Phase 1266 | Phase 1266 摸底；MIME 嗅探与脚本类型匹配 |
| `/wasm/core/bulk-memory/` | **0/8** | Phase 1265 | Phase 1265 摸底；WASM `bulk-memory` 指令校验与越界陷阱 |
| `/fetch/api/response/` | **28/28** | Phase 1264 | Phase 1264 |
| `/fetch/api/request/` | **25/25** | Phase 1263 | Phase 1263 |
| `/uievents/click/` | **0/7** | Phase 1261 | Phase 1261 摸底；`testdriver` 点击/辅助键派发 |
| `/uievents/textInput/` | **0/7** | Phase 1261 | Phase 1261 摸底；`TextEvent` / `beforeinput` 输入事件 |
| `/fetch/api/headers/` | **12/12** | Phase 1256 | Phase 1256 |
| `/dom/abort/` | **7/7** | Phase 1254 | Phase 1254 |
| `/html/webappapis/microtask-queuing/` | **3/3** | Phase 1254 | Phase 1254 |
| `/webmessaging/message-channels/` | **7/14** | Phase 1254 | Phase 1254 `MessagePort` `onclose` 派发、`postMessage` options/iterable 区分、`userActivation` 与 `FRAME_WINDOW_GLOBALS` 补 `MessageChannel`/`MessagePort`（**+2/+5**） |
| `/workers/` | **81/81** | Phase 1253 | Phase 1253 |
| `/workers/constructors/` | **7/7** | Phase 1252 | Phase 1252 |
| `/workers/interfaces/` | **29/29** | Phase 1252 | Phase 1252 |
| `/workers/semantics/` | **2/2** | Phase 1252 | Phase 1252 |
| `/WebCryptoAPI/serialization/` | **19/19** | Phase 1251 | Phase 1251 |
| `/html/semantics/embedded-content/the-iframe-element/` | **61/152** | Phase 1250 | Phase 1250 摸底；余 `loading="lazy"`(17)、跨源/权限(6)、`load` `isTrusted`(3)、`.py`/URL(2) |
| `/webmcp/` | **9/60** | Phase 1250 | Phase 1250 摸底；余 `executeTool`/`toolchange` 挂起(18)、detached frame(5)、错误类型(4)、WebIDL2/Harness(3) |
| `/dom/nodes/insertion-removing-steps/` | **8/8** | Phase 1248 | Phase 1248 |
| `/html/semantics/forms/form-control-infrastructure/` | **2/2** | Phase 1248 | Phase 1248 |
| `/dom/nodes/moveBefore/` | **4/4** | Phase 1247 | Phase 1247 |
| `/html/semantics/forms/resetting-a-form/` | **4/4** | Phase 1247 | Phase 1247 |
| `/html/semantics/forms/the-legend-element/` | **2/2** | Phase 1246 | Phase 1246 |
| `/html/semantics/forms/the-option-element/` | **7/7** | Phase 1246 | Phase 1246 |
| `/html/semantics/forms/attributes-common-to-form-controls/` | **8/8** | Phase 1245 | Phase 1245 |
| `/html/semantics/forms/the-datalist-element/` | **3/3** | Phase 1245 | Phase 1245 |
| `/html/semantics/forms/the-meter-element/` | **2/2** | Phase 1245 | Phase 1245 |
| `/html/semantics/forms/the-progress-element/` | **4/4** | Phase 1244 | Phase 1244 |
| `/html/semantics/forms/the-input-element/` | **88/103** | Phase 1244 | Phase 1244 补齐 `alpha`/`colorSpace`、`multiple` 变动重清洗 `email`、`cloneNode` 复制 `_indeterminate` 与 `DataTransfer.files` 缓存（**+3/+4**） |
| `/html/semantics/forms/the-output-element/` | **2/2** | Phase 1243 | Phase 1243 |
| `/streams/readable-streams/` | **18/18** | Phase 1243 | Phase 1243 |
| `/streams/transform-streams/` | **11/11** | Phase 1243 | Phase 1243 |
| `/dom/events/non-cancelable-when-passive/` | **7/7** | Phase 1241 | Phase 1241 |
| `/html/semantics/embedded-content/the-canvas-element/` | **1/1** | Phase 1241 | Phase 1241 |
| `/encoding/legacy-mb-schinese/` | **0/4** | Phase 1240 | Phase 1240 摸底；`gb18030`/`gbk` 编解码码表缺失 |
| `/streams/queuing-strategies.any.html` | **1/1** | Phase 1239 | Phase 1239 |
| `/streams/transferable/` | **1/1** | Phase 1239 | Phase 1239 |
| `/streams/writable-streams/` | **15/15** | Phase 1237 | Phase 1237 |
| `/fetch/http-cache/` | **0/12** | Phase 1235 | Phase 1235 摸底；`.py` 服务端处理器 (`http-cache.py`) 未执行 |
| `/uievents/order-of-events/` | **3/16** | Phase 1234 | Phase 1234 摸底；焦点/鼠标/滚轮异步事件超时(10) 与 `action_sequence()` 未实现(2) |
| `/intersection-observer/v2/` | **12/38** | Phase 1233 | Phase 1233 摸底；动态遮挡/滤镜/阴影重通知、SVG 滤镜遮挡与跨域 iframe 超时 |
| `/webmessaging/with-options/` | **9/9** | Phase 1232 | Phase 1232 |
| `/webmessaging/with-ports/` | **24/24** | Phase 1232 | Phase 1232 |
| `/selection/contenteditable/` | **1/8** | Phase 1232 | Phase 1232 摸底；`Selection.modify()` 边界、`action_sequence()`、`collapse()` 与 `focus()` 初选区 |
| `/fetch/content-encoding/` | **0/10** | Phase 1230 | Phase 1230 摸底；`br`/`gzip`/`zstd` 响应解码、坏压缩体拒绝及 `byob` 读取 |
| `/wasm/webapi/` | **0/16** | Phase 1229 | Phase 1229 摸底；`WebAssembly.compileStreaming` 缺失、`instantiateStreaming` 被禁用与 `WebIDL2` |
| `/FileAPI/reading-data-section/` | **12/12** | Phase 1227 | Phase 1227 |
| `/FileAPI/blob/` | **11/11** | Phase 1226 | Phase 1226 |
| `/xhr/formdata/` | **13/13** | Phase 1224 | Phase 1224 |
| `/uievents/mouse/` | **0/17** | Phase 1224 | Phase 1224 摸底；`action_sequence()` 未实现(12) 及异步鼠标事件超时(5) |
| `/html/semantics/forms/the-button-element/` | **16/16** | Phase 1221 | Phase 1221 |
| `/console/` | **5/13** | Phase 1221 | Phase 1221 摸底；WebDriver BiDi、`console` 命名空间描述符、`large-array` OOM 与 `WebIDL2` |
| `/domxpath/` | **28/28** | Phase 1220 | Phase 1220 |
| `/html/webappapis/animation-frames/` | **8/8** | Phase 1220 | Phase 1220 |
| `/hr-time/` | **3/14** | Phase 1220 | Phase 1220 摸底；`crossOriginIsolated`、异步计时/`timeOrigin` 与 `WebIDL2` |
| `/performance-timeline/` | **4/21** | Phase 1220 | Phase 1220 摸底；`PerformanceObserver` 回调/`takeRecords`/`observe`、`resource` 条目与 `WebIDL2` |
| `/user-timing/` | **17/36** | Phase 1219 | Phase 1219 摸底；`PerformanceMark`/`PerformanceMeasure` L3 参数与异常、`detail` 结构化克隆及 `PerformanceObserver` `buffered` |
| `/url/` | **14/34** | Phase 1219 | Phase 1219 摸底；特殊协议相对解析/`origin`/设协议限制、`<a>.username`、IDNA 与 `URLSearchParams` |
| `/dom/nodes/Document-contentType/` | **15/15** | Phase 1218 | Phase 1218 |
| `/quirks/` | **22/51** | Phase 1218 | Phase 1218 摸底；reftest(19)、`hashless-hex-color`/`unitless-length` 非怪异拒绝及怪异行高/百分比高度 |
| `/domparsing/` | **14/33** | Phase 1218 | Phase 1218 摸底；`DOMParser` `<parsererror>`/CDATA/URL、`XMLSerializer` `xmlns` 及 `ParsedElement` |
| `/css/css-grid/grid-lanes/` | **10/14** | Phase 1217 | Phase 1217 摸底；`grid-lanes` shorthand 计算/序列化/valid 及 `grid-lanes-direction` 序列顺序 |
| `/html/webappapis/` | **33/56** | Phase 1217 | Phase 1217 摸底；`Atomics.waitAsync`、event-handler reftest、`navigator`/`.py`、`document.write` in module、`reportError`/`queueMicrotask` |
| `/html/syntax/` | **6/18** | Phase 1217 | Phase 1217 摸底；`html5lib_url` (`dataset` TypeError)、SVG 大小写、命名字符实体与片段序列化 |
| `/css/css-values/urls/` | **10/20** | Phase 1215 | Phase 1215 摸底；URL 请求修饰符与自定义属性相对 URL 解析 |
| `/html/semantics/forms/the-fieldset-element/` | **8/8** | Phase 1214 | Phase 1214 |
| `/html/semantics/forms/textfieldselection/` | **7/14** | Phase 1214 | Phase 1214 修复 `focus()` 选区保留（`selection-start-end` 升至 **37/45**）；余 `onselect`/`textarea` `select()` 队列与 `selection.html` |
| `/html/canvas/element/the-canvas-state/` | **23/23** | Phase 1213 | Phase 1213 |
| `/html/semantics/permission-element/` | **3/11** | Phase 1213 | Phase 1213 摸底；`font-weight`/`word-spacing` 限幅与 `border-image` 禁用 |
| `/html/canvas/element/line-styles/` | **33/33** | Phase 1212 | Phase 1212 |
| `/html/canvas/element/transformations/` | **22/22** | Phase 1212 | Phase 1212 |
| `/html/semantics/forms/the-select-element/` | **45/54** | Phase 1212 | Phase 1212 补齐 `HTMLSelectElement` 索引代理与 `computeSelectedIndex` 重置（+3/+6，JS 测试全绿）；仅余 9 项 reftest |
| `/html/canvas/element/pixel-manipulation/` | **71/71** | Phase 1211 | Phase 1211 |
| `/html/semantics/scripting-1/` | **2/58** | Phase 1211 | Phase 1211 摸底；动态 `import()` / JSON 模块与 `importScripts` |
| `/html/browsers/` | **24/35** | Phase 1210 | Phase 1210 修复 `popstate` `PopStateEvent`/`_isTrusted`、`window.length` 与 `contentWindow` getter（+1/+7）；余 `<object>`/`window.open` 子上下文 |
| `/html/semantics/forms/the-form-element/` | **15/15** | Phase 1209 | Phase 1209 |
| `/html/canvas/element/drawing-rectangles-to-the-canvas/` | **32/32** | Phase 1208 | Phase 1208 |
| `/css/CSS2/bidi-text/` | **6/48** | Phase 1208 | Phase 1208 摸底；`bidi-box-model-*.xht` reftest |
| `/html/dom/render-blocking/` | **13/13** | Phase 1207 | Phase 1207 |
| `/css/css-color/parsing/` | **29/43** | Phase 1207 | Phase 1207 修复 `tryNativeComputedProp` `sign(` 绕行（`color-computed-color-function` **468/468**、`color-computed-lab` **120/120** 全绿）；余 `alpha(from)`/`color-layers`/`hsl(none)` 等 |
| `/css/printing/` | **9/18** | Phase 1206 | Phase 1206 摸底；打印动画与背景图 reftest |
| `/html/semantics/text-level-semantics/` | **8/23** | Phase 1205 | Phase 1205 摸底；`<bdi>` / `unicode-bidi: isolate` 双向隔离渲染 |
| `/css/CSS2/floats/` | **13/13** | Phase 1204 | Phase 1204 |
| `/css/css-values/calc-size/` | **2/32** | Phase 1204 | Phase 1204 摸底；`calc-size()` 与 `interpolate-size` 插值及 `flex-basis` 解析 |
| `/css/css-display/parsing/` | **5/5** | Phase 1203 | Phase 1203 |
| `/css/css-borders/corner-shape/` | **5/52** | Phase 1203 | Phase 1203 摸底；`corner-shape` 解析/计算样式及渲染 |
| `/css/css-inline/text-box-trim/parsing/` | **3/3** | Phase 1202 | Phase 1202 补齐 `text-box-trim` 关键字白名单（`none \ / trim-start \ / trim-end \ / trim-both`） |
| `/css/css-scroll-snap/scroll-initial-target/parsing/` | **1/1** | Phase 1202 | Phase 1202 补齐 `scroll-initial-target` 计算样式支持 |
| `/css/css-viewport/zoom/parsing/` | **3/3** | Phase 1202 | Phase 1202 |
| `/css/selectors/parsing/` | **16/16** | Phase 1202 | Phase 1202 修复 `:host(:is(...))`/`:host(:not(.a .b))`、`:has-slotted(div + div)` 与 `:heading` 仅整数校验（`wpt-tests.json` 16/16 全绿） |
| `/css/css-logical/parsing/` | **54/54** | Phase 1201 | Phase 1201 |
| `/css/css-sizing/contain-intrinsic-size/parsing/` | **3/3** | Phase 1201 | Phase 1201 |
| `/css/css-text-decor/text-shadow/parsing/` | **3/3** | Phase 1201 | Phase 1201 |
| `/css/css-box/parsing/` | **29/29** | Phase 1200 | Phase 1200 |
| `/css/css-contain/content-visibility/parsing/` | **3/3** | Phase 1200 | Phase 1200 |
| `/css/css-sizing/aspect-ratio/parsing/` | **3/3** | Phase 1200 | Phase 1200 |
| `/css/css-borders/tentative/parsing/` | **45/45** | Phase 1199 | Phase 1199 |
| `/css/css-content/parsing/` | **4/4** | Phase 1199 | Phase 1199 |
| `/css/css-navigation/tentative/parsing/` | **1/9** | Phase 1199 | Phase 1199 摸底；`@location`/`@navigation` 序列化与 `:link-to()` |
| `/css/css-size-adjust/parsing/` | **3/3** | Phase 1198 | Phase 1198 |
| `/css/css-sizing/parsing/` | **19/19** | Phase 1198 | Phase 1198 |
| `/css/css-tables/parsing/` | **15/15** | Phase 1198 | Phase 1198 |
| `/css/css-animations/parsing/` | **39/42** | Phase 1198 | Phase 1198 修复 `keyframe-selectors` `_isValidCalcSyntax`、`animation-range` 简写全链路与 `@keyframes` 空块（+2 文件 / +42 子测） |
| `/css/css-forms/parsing/` | **3/3** | Phase 1197 | Phase 1197 |
| `/css/css-grid/grid-lanes/tentative/parsing/` | **10/16** | Phase 1197 | Phase 1197 摸底；`grid-lanes` 简写、`grid-lanes-direction` 序与 `subgrid` |
| `/css/css-transitions/parsing/` | **18/18** | Phase 1196 | Phase 1196 |
| `/css/css-contain/parsing/` | **4/4** | Phase 1195 | Phase 1195 |
| `/css/css-pseudo/parsing/` | **5/5** | Phase 1195 | Phase 1195 |
| `/css/cssom-view/parsing/` | **3/3** | Phase 1195 | Phase 1195 |
| `/css/css-ruby/parsing/` | **8/8** | Phase 1194 | Phase 1194 |
| `/css/css-rhythm/parsing/` | **5/15** | Phase 1194 | Phase 1194 摸底；`block-step*` 解析与计算样式未接入 |
| `/css/compositing/parsing/` | **10/10** | Phase 1193 | Phase 1193 |
| `/css/css-inline/parsing/` | **15/15** | Phase 1193 | Phase 1193 |
| `/css/css-text/parsing/` | **86/86** | Phase 1193 | Phase 1193 |
| `/css/css-gaps/parsing/` | **16/50** | Phase 1193 | Phase 1193 摸底；`repeat(...)`/多值 `column-rule-*` 与 `rule-color`/`rule-width` 简写 |
| `/css/css-text-decor/parsing/` | **31/31** | Phase 1192 | Phase 1192 |
| `/css/css-view-transitions/parsing/` | **12/12** | Phase 1192 | Phase 1192 |
| `/css/css-writing-modes/parsing/` | **15/15** | Phase 1192 | Phase 1192 |
| `/css/css-break/parsing/` | **18/18** | Phase 1191 | Phase 1191 |
| `/css/css-position/parsing/` | **22/22** | Phase 1191 | Phase 1191 |
| `/css/mediaqueries/` | **38/92** | Phase 1191 | Phase 1191 落地 `CSSCustomMediaRule` (`@custom-media`) 并补齐 `dynamic-range`/`forced-colors`/`inverted-colors` 布尔上下文、`display-state` 与 `display-mode: unframed`（+6 文件 / +28 子测） |
| `/css/css-anchor-position/parsing/` | **10/10** | Phase 1190 | Phase 1190 |
| `/css/filter-effects/parsing/` | **15/15** | Phase 1190 | Phase 1190 |
| `/css/motion/parsing/` | **14/20** | Phase 1190 | Phase 1190 清理重复 `offset` 分支、支持 `ray(at ...)` 与 `path(nonzero)` 拒绝（+26 子测） |
| `/css/css-multicol/parsing/` | **31/31** | Phase 1189 | Phase 1189 |
| `/css/css-page/parsing/` | **11/11** | Phase 1189 | Phase 1189 |
| `/css/css-scroll-snap/parsing/` | **25/25** | Phase 1189 | Phase 1189 |
| `/css/css-gcpm/` | **20/20** | Phase 1188 | Phase 1188 |
| `/css/geometry/` | **16/26** | Phase 1188 | Phase 1188 修复 `DOMMatrix` 空白串/`calc()`/`90°` 零误差、`DOMQuad` 参数校验、`multiply`/`matrixTransform` `.length` 及 `canvas2d` `DOMMatrix2DInit` 校验（+22 子测） |
| `/css/css-image-animation/` | **13/23** | Phase 1188 | Phase 1188 摸底；`image-animation` paused/stopped reftest 与 `:animated-image` |
| `/css/css-navigation/` | **5/28** | Phase 1188 | Phase 1188 摸底；`@navigation`/`link-to()`/`crossdoc-*` |
| `/css/css-cascade/parsing/` | **5/5** | Phase 1187 | Phase 1187 |
| `/css/css-lists/parsing/` | **23/23** | Phase 1187 | Phase 1187 |
| `/css/css-forms/` | **11/30** | Phase 1186 | Phase 1186 摸底；`appearance: base` 表单控件渲染与默认样式 |
| `/css/css-align/` | **119/119** | Phase 1185 | Phase 1185 |
| `/css/css-fonts/variations/` | **23/34** | Phase 1185 | Phase 1185 修复 `cascade.cp` `font` 简写跳过角度 token 避免覆盖 `font-size`（+4 子测：`font-shorthand` `oblique ±45deg` 通过） |
| `/css/css-transforms/skewY/` | **1/6** | Phase 1185 | Phase 1185 摸底；SVG `skewY` reftest 差异 |
| `/css/css-transforms/transform-origin/` | **0/81** | Phase 1185 | Phase 1185 摸底；SVG `transform-origin` reftest 差异 |
| `/css/css-flexbox/parsing/` | **27/27** | Phase 1184 | Phase 1184 |
| `/css/css-transforms/skewX/` | **1/7** | Phase 1184 | Phase 1184 摸底；`skewX` 矩阵变换 reftest |
| `/css/css-masking/mask-image/` | **17/119** | Phase 1183 | Phase 1183 摸底；`mask-clip` / `backdrop-filter` reftest |
| `/css/css-transforms/matrix/` | **0/69** | Phase 1183 | Phase 1183 摸底；69 项 SVG `transform="matrix(...)"` reftest |
| `/css/css-page/` | **57/150** | Phase 1182 | Phase 1182 摸底（共 260 项）；分页/背景打印 reftest |
| `/css/css-nesting/` | **10/43** | Phase 1182 | Phase 1182 摸底；嵌套条件规则与 `cssText` 序列化 |
| `/css/css-images/` | **74/150** | Phase 1181 | Phase 1181 摸底（共 523 项）；`image-orientation`/`object-position` 插值与渐变 `currentcolor` reftest |
| `/css/css-grid/grid-definition/` | **24/76** | Phase 1181 | Phase 1181 摸底；`fr` 轨道尺寸、`auto-fill` 与命名线 |
| `/css/css-gaps/` | **36/150** | Phase 1181 | Phase 1181 摸底（共 518 项）；`column-rule-*`/`row-rule-*` 插值与 `repeat(...)` 序列化 |
| `/css/css-scroll-snap/` | **47/150** | Phase 1180 | Phase 1180 摸底（共 203 项）；捕捉偏移计算与 `action_sequence` |
| `/css/css-env/` | **10/10** | Phase 1179 | Phase 1179 |
| `/css/css-will-change/` | **26/53** | Phase 1179 | Phase 1179 摸底；`will-change` 作为 abspos/fixedpos 包含块 |
| `/css/css-inline/` | **35/150** | Phase 1179 | Phase 1179 摸底（共 244 项）；`alignment-baseline` reftest 与离散过渡 |
| `/css/css-grid/abspos/` | **112/134** | Phase 1177 | Phase 1177 摸底（共 215 项，前 150 中 16 项 `orthogonal-*` 超时）；静态位置与网格区域尺寸 |
| `/css/css-grid/layout-algorithm/` | **16/66** | Phase 1177 | Phase 1177 摸底；基线对齐固有尺寸与轨道弹性计算 |
| `/css/css-view-transitions/` | **10/150** | Phase 1177 | Phase 1177 摸底（共 504 项）；视图过渡伪元素渲染 reftest |
| `/css/css-pseudo/` | **58/150** | Phase 1175 | Phase 1175 摸底（共 359 项）；`Element.pseudo()`/`CSSPseudoElement` 与 `::selection` |
| `/css/css-values/` | **55/150** | Phase 1175 | Phase 1175 摸底（共 504 项）；`attr()` 类型求值与 `calc()` 插值 |
| `/css/css-transforms/animation/` | **14/64** | Phase 1174 | Phase 1174 摸底；`transform`/`perspective`/`rotate` 合成与 OOM |
| `/css/css-text-decor/` | **106/150** | Phase 1173 | Phase 1173 摸底（共 444 项）；装饰线重绘 invalidation reftest 与插值单位 |
| `/css/css-overflow/` | **37/150** | Phase 1173 | Phase 1173 摸底（共 866 项）；滚动条占位与 `overflow: clip` reftest |
| `/css/css-writing-modes/` | **61/150** | Phase 1172 | Phase 1172 摸底（共 541 项）；竖排布局与 `available-size` reftest |
| `/css/css-transforms/rotate/` | **5/14** | Phase 1169 | Phase 1169 摸底；9 项 SVG `transform="rotate(...)"` reftest 像素差异 |
| `/css/css-transforms/translate/` | **1/19** | Phase 1169 | Phase 1169 摸底；18 项 SVG `transform="translate(...)"` reftest 像素差异 |
| `/css/css-transforms/scale/` | **0/16** | Phase 1169 | Phase 1169 摸底；16 项 SVG `transform="scale(...)"` reftest 像素差异 |
| `/css/css-text/text-align/` | **38/114** | Phase 1168 | Phase 1168 摸底；`text-align-end` / `text-align-last` reftest |
| `/css/css-text/text-justify/` | **7/22** | Phase 1168 | Phase 1168 摸底；两端对齐 reftest 与 `distribute` 别名 |
| `/css/css-text/white-space/` | **84/456** | Phase 1168 | Phase 1168 摸底；`break-spaces` 等换行 reftest 像素差异 |
| `/css/css-text/word-spacing/` | **4/8** | Phase 1167 | Phase 1167 摸底；4 项 reftest 词距像素差异 |
| `/css/css-text/text-indent/` | **10/28** | Phase 1167 | Phase 1167 摸底；reftest 首行缩进像素差异与 `percentage-value-intrinsic-size` |
| `/css/css-text/letter-spacing/` | **10/33** | Phase 1167 | Phase 1167 摸底；23 项 reftest 字距像素差异 |
| `/css/css-text/word-break/` | **52/138** | Phase 1166 | Phase 1166 摸底；86 项 reftest 断词像素差异 |
| `/css/css-text/hyphens/` | **10/62** | Phase 1166 | Phase 1166 摸底；52 项 reftest 连字符像素差异 |
| `/css/css-text/line-break/` | **5/85** | Phase 1166 | Phase 1166 摸底；80 项 reftest 禁则换行像素差异 |
| `/css/css-contain/content-visibility/` | **77/150** | Phase 1165 | Phase 1165 摸底（共 243 项）；reftest 与 hit-test 隐藏跳过 |
| `/css/css-text/overflow-wrap/` | **19/58** | Phase 1165 | Phase 1165 摸底；`overflow-wrap` 断行 reftest |
| `/css/css-device-adapt/` | **7/7** | Phase 1164 | Phase 1164 |
| `/css/css-images/gradient/` | **42/78** | Phase 1164 | Phase 1164 摸底；`conic-gradient` 与 Color 4 色域渐变 reftest |
| `/css/css-text/text-transform/` | **16/114** | Phase 1164 | Phase 1164 摸底；`text-transform` 渲染与 `innerText` |
| `/dom/events/scrolling/` | **4/38** | Phase 1164 | Phase 1164 摸底；`scrollend` 事件与 `testdriver action_sequence` |
| `/css/css-color-hdr/` | **4/4** | Phase 1163 | Phase 1163 |
| `/css/css-paint-api/` | **77/118** | Phase 1163 | Phase 1163 摸底；`CSS.paintWorklet` 与 `paint()` 绘制 |
| `/css/css-layout-api/` | **20/150** | Phase 1163 | Phase 1163 摸底；`CSS.layoutWorklet` 与 `display: layout(...)` |
| `/css/css-speech/` | **11/11** | Phase 1162 | Phase 1162 |
| `/css/css-size-adjust/` | **4/5** | Phase 1162 | Phase 1162 补齐 `text-size-adjust` 继承/初始值/`none->100%`/语法校验与 `calc` 化简（+4 文件）；仅余 `animations/` QuickJS OOM |
| `/css/css-viewport/` | **48/143** | Phase 1162 | Phase 1162 摸底；`zoom` 缩放渲染与 `computedStyle.zoom` |
| `/css/css-zoom/` | **1/1** | Phase 1161 | Phase 1161 |
| `/css/css-style-attr/` | **10/20** | Phase 1161 | Phase 1161 摸底；内联 `style` 级联/花括号容错 reftest |
| `/css/css-round-display/` | **15/15** | Phase 1160 | Phase 1160 |
| `/css/css-mixins/` | **1/55** | Phase 1160 | Phase 1160 摸底；`@function`/`@mixin` 求值与 `CSSFunctionRule` |
| `/css/css-exclusions/` | **0/12** | Phase 1160 | Phase 1160 摸底；`wrap-flow`/`wrap-through` 排斥区布局 |
| `/css/css-motion-path/` | **1/1** | Phase 1159 | Phase 1159 |
| `/css/cssom-view/` | **54/150** | Phase 1159 | Phase 1159 摸底（共 247 项）；`getBoundingClientRect`/命中测试/`GeometryUtils`/`MediaQueryList` |
| `/css/css-rhythm/` | **8/35** | Phase 1159 | Phase 1159 摸底；`block-step-*` 属性解析与块级步进布局 |
| `/css/css-font-loading/` | **10/33** | Phase 1158 | Phase 1158 摸底；`FontFaceSet` CSS-connected 与描述符校验 |
| `/css/css-highlight-api/` | **28/124** | Phase 1158 | Phase 1158 摸底；主要为 `::highlight()` 绘制 reftest (87) 及 `highlightsFromPoint` 等 JS API |
| `/css/compositing/` | **37/92** | Phase 1157 | Phase 1157 摸底；余 `mix-blend-mode` 等 52 项 reftest + 3 项 JS 测试 |
| `/css/css-forced-color-adjust/` | **4/4** | Phase 1156 | Phase 1156 |
| `/css/css-namespaces/` | **7/24** | Phase 1156 | Phase 1156 摸底；余 17 项为 XML 命名空间 reftest |
| `/css/css-shadow/` | **41/150** | Phase 1156 | Phase 1156 摸底（共 207 项） |
| `/css/css-scroll-anchoring/` | **1/1** | Phase 1155 | Phase 1155 |
| `/css/css-anchor-position/` | **59/82** | Phase 1155 | Phase 1155 摸底；余 `anchor()`/`@position-try`/auto-inset 解析 |
| `/css/css-values/vh-` | **12/12** | Phase 1143 | Phase 1143B |
| `/dom/collections/` | **11/11** | Phase 1136 | Phase 1136 (Release) |
| `/dom/traversal/` | **17/17** | Phase 1130 | Phase 1130 |
| `/html/semantics/selectors/` | **4/4** | Phase 1121 | Phase 1121 |
| `/css/css-transforms/` | **31/31** | Phase 1118 | Phase 1118 |
| `/dom/lists/` | **5/5** | Phase 1115 | Phase 1115 |
| `/html/dom/documents/` | **32/32** | Phase 1105 | Phase 1105 |
| `/css/css-borders/` | **30/30** | Phase 1077 | Phase 1077–1106 |
| `/css/css-flexbox/abspos/` | **28/28** | Phase 1077 | Phase 1077–1106 |
| `/css/css-align/parsing/` | **50/50** | Phase 0 | 历史基线确认 |
| `/css/css-text/` | **91/121** | Phase 0 | `i18n` 日/中/德禁则换行 |
| `/html/semantics/document-metadata/` | **18/28** | Phase 0 | `color-scheme` / `<link>` 非 OK 状态 |
| `/dom/events/` | **76/129** | Phase 0 | `scrollend` / `testdriver` 手势 |
| `/css/css-grid/grid-items/` | **101/173** | Phase 0 | 百分比 margin/padding / `min-width: auto` |
| `/css/css-ruby/` | **11/20** | Phase 0 | `ruby-position` / overhang / `<br clear=all>` |
| `/css/css-grid/placement/` | **9/18** | Phase 0 | `grid-auto-flow` / 跨行定位 |
| `/css/css-grid/alignment/` | **82/180** | Phase 0 | 网格项对齐 |
| `/css/css-grid/subgrid/` | **45/99** | Phase 0 | 单轴 `subgrid` / `gap` 继承 |
| `/html/dom/elements/` | **80/195** | Phase 0 | Shadow DOM/`slot` 跨边界 `dir` 传播（`dir-shadow-01..22` 等）为主因 |
| `/webidl/ecmascript-binding/` | **15/41** | Phase 0 | `document.all` `this` / `allow-resizable` |
