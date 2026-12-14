# CapSurf 测试计划与测试结果统计总表 (`test/stats.md`)

> 更新时间：2026-12-05 10:48（零 CDP Moli 直连 `wpt_native_cli` 实时总表，持续按波次更新）

---

## 零、Moli 直连零 CDP WPT 实测汇总（Phase 1077–1165）

### 0.1 已达 100% 全绿 WPT 目录 / 专题（140 个，已通过目录不再重复测试）

| WPT 目录 / 专题 | 实测 PASS（文件 / 子测） | 达成里程碑 |
| :--- | :--- | :--- |
| `/css/css-borders/` | **30/30 (234/234)** | Phase 1077–1106 |
| `/css/css-sizing/` | **32/32 (331/331)** | Phase 1077–1106 |
| `/css/css-tables/` | **18/18 (56/56)** | Phase 1077–1106 |
| `/css/css-flexbox/abspos/` | **28/28 (22/22)** | Phase 1077–1106 |
| `/css/css-multicol/` | **32/32 (197/197)** | Phase 1077–1106 |
| `/html/dom/documents/` | **32/32 (104/104)** | Phase 1105 |
| `/css/css-backgrounds/parsing/` | **74/74 (916/916)** | Phase 1106 / 1140 |
| `/css/css-transforms/parsing/` | **28/28 (392/392)** | Phase 1123 (Release) |
| `/css/css-transforms/` | **31/31 (436/436)** | Phase 1118 |
| `/css/css-shapes/` | **70/70 (2,408/2,408)** | Phase 1587 (`shape-function-computed` **35/35**, `shape-function-valid` **51/51** 全绿，回归 100%) |
| `/dom/lists/` | **5/5 (189/189)** | Phase 1115 |
| `/css/css-writing-modes/` | **20/20 (93/93)** | Phase 1117 |
| `/css/css-box/` | **33/33 (284/284)** | Phase 1119 |
| `/css/css-pseudo/` | **10/10 (331/331)** | Phase 1119 |
| `/html/semantics/selectors/` | **4/4 (9/9)** | Phase 1121 |
| `/css/css-animations/` | **58/58 (435/435)** | Phase 1123 |
| `/css/css-overflow/` | **33/33 (374/374)** | Phase 1125 |
| `/dom/traversal/` | **17/17 (1,603/1,603)** | Phase 1130 |
| `/css/css-logical/` | **58/58 (635/635)** | Phase 1132 |
| `/css/css-text-decor/` | **41/41 (427/427)** | Phase 1133 (Release) |
| `/dom/collections/` | **11/11 (53/53)** | Phase 1136 (Release) |
| `/css/css-images/` (22 非超时) | **22/22 (458/458)** | Phase 1137 |
| `/css/css-text/white-space/` | **3/3 (50/50)** | Phase 1142 (Release) |
| `/css/css-values/vh-` | **12/12 (12/12)** | Phase 1143B |
| `/css/css-transitions/` | **20/20 (215/215)** | Phase 1144 |
| `/css/css-scroll-snap/` | **8/8 (128/128)** | Phase 1145 |
| `/css/css-will-change/` | **3/3 (170/170)** | Phase 1147 |
| `/css/css-color-adjust/` | **7/7 (55/55)** | Phase 1147 |
| `/css/css-env/` | **9/9 (34/34)** | Phase 1149 |
| `/css/css-masking/parsing/` | **28/28 (474/474)** | Phase 1150 |
| `/css/css-overscroll-behavior/` | **2/2 (23/23)** | Phase 1152 |
| `/css/css-content/` | **9/9 (210/210)** | Phase 1152 |
| `/css/css-view-transitions/` | **9/9 (753/753)** | Phase 1153 |
| `/css/css-gaps/` | **32/32 (314/314)** | Phase 1153 |
| `/css/css-page/` | **23/23 (173/173)** | Phase 1154 |
| `/css/css-scroll-anchoring/` | **1/1 (2/2)** | Phase 1155 |
| `/css/css-forced-color-adjust/` | **4/4 (14/14)** | Phase 1156 |
| `/css/css-motion-path/` | **1/1 (crashtest)** | Phase 1159 |
| `/css/css-round-display/` | **15/15 (reftest)** | Phase 1160 |
| `/css/css-zoom/` | **1/1 (reftest)** | Phase 1161 |
| `/css/css-speech/` | **11/11 (reftest)** | Phase 1162 |
| `/css/css-color-hdr/` | **4/4 (116/116)** | Phase 1163 |
| `/css/css-device-adapt/` | **7/7 (7/7)** | Phase 1164 |
| `/css/css-env/` | **10/10 (52/52)** | Phase 1179 |
| `/css/css-flexbox/parsing/` | **27/27 (183/183)** | Phase 1184 |
| `/css/css-shapes/parsing/` | **13/13 (121/121)** | Phase 1185 |
| `/css/css-align/` | **119/119 (2,867/2,867)** | Phase 1185 |
| `/css/css-lists/parsing/` | **23/23 (254/254)** | Phase 1187 |
| `/css/css-cascade/parsing/` | **5/5 (58/58)** | Phase 1187 |
| `/css/css-gcpm/` | **20/20 (reftest)** | Phase 1188 |
| `/css/css-scroll-snap/parsing/` | **25/25 (435/435)** | Phase 1189 |
| `/css/css-multicol/parsing/` | **31/31 (183/183)** | Phase 1189 |
| `/css/css-page/parsing/` | **11/11 (95/95)** | Phase 1189 |
| `/css/filter-effects/parsing/` | **15/15 (322/322)** | Phase 1190 |
| `/css/css-anchor-position/parsing/` | **10/10 (220/220)** | Phase 1190 |
| `/css/css-break/parsing/` | **18/18 (90/90)** | Phase 1191 |
| `/css/css-position/parsing/` | **22/22 (166/166)** | Phase 1191 |
| `/css/css-writing-modes/parsing/` | **15/15 (42/42)** | Phase 1192 |
| `/css/css-text-decor/parsing/` | **31/31 (314/314)** | Phase 1192 |
| `/css/css-view-transitions/parsing/` | **12/12 (1,024/1,024)** | Phase 1192 |
| `/css/css-inline/parsing/` | **15/15 (159/159)** | Phase 1193 |
| `/css/css-text/parsing/` | **86/86 (754/754)** | Phase 1193 |
| `/css/compositing/parsing/` | **10/10 (86/86)** | Phase 1193 |
| `/css/css-ruby/parsing/` | **8/8 (39/39)** | Phase 1194 |
| `/css/css-pseudo/parsing/` | **5/5 (283/283)** | Phase 1195 |
| `/css/css-overflow/parsing/` | **35/35 (375/375)** | Phase 1195 |
| `/css/css-contain/parsing/` | **4/4 (43/43)** | Phase 1195 |
| `/css/cssom-view/parsing/` | **3/3 (7/7)** | Phase 1195 |
| `/css/css-transitions/parsing/` | **18/18 (190/190)** | Phase 1196 |
| `/css/css-images/parsing/` | **25/25 (2,836/2,836)** | Phase 1197 |
| `/css/css-forms/parsing/` | **3/3 (52/52)** | Phase 1197 |
| `/css/css-sizing/parsing/` | **19/19 (155/155)** | Phase 1198 |
| `/css/css-tables/parsing/` | **15/15 (37/37)** | Phase 1198 |
| `/css/css-size-adjust/parsing/` | **3/3 (17/17)** | Phase 1198 |
| `/css/css-content/parsing/` | **4/4 (202/202)** | Phase 1199 |
| `/css/css-borders/tentative/parsing/` | **45/45 (360/360)** | Phase 1199 |
| `/css/css-box/parsing/` | **29/29 (255/255)** | Phase 1200 |
| `/css/css-sizing/aspect-ratio/parsing/` | **3/3 (38/38)** | Phase 1200 |
| `/css/css-contain/content-visibility/parsing/` | **3/3 (11/11)** | Phase 1200 |
| `/css/css-logical/parsing/` | **54/54 (517/517)** | Phase 1201 |
| `/css/css-sizing/contain-intrinsic-size/parsing/` | **3/3 (88/88)** | Phase 1201 |
| `/css/css-text-decor/text-shadow/parsing/` | **3/3 (25/25)** | Phase 1201 |
| `/css/css-viewport/zoom/parsing/` | **3/3 (40/40)** | Phase 1202 |
| `/css/css-display/parsing/` | **5/5 (291/291)** | Phase 1203 |
| `/css/CSS2/floats/` | **13/13 (15/15)** | Phase 1204 |
| `/html/dom/render-blocking/` | **13/13 (17/17)** | Phase 1207 |
| `/html/canvas/element/drawing-rectangles-to-the-canvas/` | **32/32 (0/0)** | Phase 1208 |
| `/html/semantics/forms/the-form-element/` | **15/15 (20/20)** | Phase 1209 |
| `/html/canvas/element/pixel-manipulation/` | **71/71 (0/0)** | Phase 1211 |
| `/html/canvas/element/line-styles/` | **33/33 (0/0)** | Phase 1212 |
| `/html/canvas/element/transformations/` | **22/22 (0/0)** | Phase 1212 |
| `/html/canvas/element/the-canvas-state/` | **23/23 (0/0)** | Phase 1213 |
| `/html/semantics/forms/the-fieldset-element/` | **8/8 (15/15)** | Phase 1214 |
| `/dom/nodes/Document-contentType/` | **15/15 (15/15)** | Phase 1218 |
| `/domxpath/` | **28/28 (117/117)** | Phase 1220 |
| `/html/webappapis/animation-frames/` | **8/8 (8/8)** | Phase 1220 |
| `/html/semantics/forms/the-button-element/` | **16/16 (35/35)** | Phase 1221 |
| `/xhr/formdata/` | **13/13 (65/65)** | Phase 1224 |
| `/FileAPI/blob/` | **11/11 (259/259)** | Phase 1226 |
| `/FileAPI/reading-data-section/` | **12/12 (45/45)** | Phase 1227 |
| `/webmessaging/with-options/` | **9/9 (9/9)** | Phase 1232 |
| `/webmessaging/with-ports/` | **24/24 (37/37)** | Phase 1232 |
| `/streams/writable-streams/` | **15/15 (191/191)** | Phase 1237 |
| `/streams/queuing-strategies.any.html` | **1/1 (20/20)** | Phase 1239 |
| `/streams/transferable/` | **1/1 (4/4)** | Phase 1239 |
| `/html/semantics/embedded-content/the-canvas-element/` | **1/1 (0/0)** | Phase 1241 |
| `/dom/events/non-cancelable-when-passive/` | **7/7 (13/13)** | Phase 1241 |
| `/streams/readable-streams/` | **18/18 (347/347)** | Phase 1243 |
| `/streams/transform-streams/` | **11/11 (133/133)** | Phase 1243 |
| `/html/semantics/forms/the-output-element/` | **2/2 (2/2)** | Phase 1243 |
| `/html/semantics/forms/the-progress-element/` | **4/4 (18/18)** | Phase 1244 |
| `/html/semantics/forms/attributes-common-to-form-controls/` | **8/8 (42/42)** | Phase 1245 |
| `/html/semantics/forms/the-datalist-element/` | **3/3 (2/2)** | Phase 1245 |
| `/html/semantics/forms/the-meter-element/` | **2/2 (13/13)** | Phase 1245 |
| `/html/semantics/forms/the-option-element/` | **7/7 (23/23)** | Phase 1246 |
| `/html/semantics/forms/the-legend-element/` | **2/2 (5/5)** | Phase 1246 |
| `/html/semantics/forms/resetting-a-form/` | **4/4 (14/14)** | Phase 1247 |
| `/dom/nodes/moveBefore/` | **4/4 (1/1)** | Phase 1247 |
| `/html/semantics/forms/form-control-infrastructure/` | **2/2 (2/2)** | Phase 1248 |
| `/dom/nodes/insertion-removing-steps/` | **8/8 (17/17)** | Phase 1248 |
| `/WebCryptoAPI/serialization/` | **19/19 (63/63)** | Phase 1251 |
| `/workers/interfaces/` | **29/29 (40/40)** | Phase 1252 |
| `/workers/constructors/` | **7/7 (5/5)** | Phase 1252 |
| `/workers/semantics/` | **2/2 (2/2)** | Phase 1252 |
| `/workers/` (81 全量含上述 3 子目录) | **81/81 (95/95)** | Phase 1253 |
| `/dom/abort/` | **7/7 (37/37)** | Phase 1254 |
| `/html/webappapis/microtask-queuing/` | **3/3 (8/8)** | Phase 1254 |
| `/fetch/api/headers/` | **12/12 (286/286)** | Phase 1256 |
| `/fetch/api/request/` | **25/25 (432/432)** | Phase 1263 |
| `/fetch/api/response/` | **28/28 (234/234)** | Phase 1264 |
| `/webstorage/` | **3/3 (6/6)** | Phase 1266 |
| `/fetch/api/policies/` | **4/4 (5/5)** | Phase 1267 |
| `/fetch/api/credentials/` | **3/3 (14/14)** | Phase 1268 |
| `/fetch/nosniff/` | **1/1 (16/16)** | Phase 1268 |
| `/fetch/range/` | **4/4 (38/38)** | Phase 1269 |
| `/fetch/data-urls/` | **2/2 (154/154)** | Phase 1270 |
| `/fetch/content-length/` | **3/3 (39/39)** | Phase 1271 |
| `/fetch/content-type/` | **4/4 (153/153)** | Phase 1273 |
| `/fetch/api/abort/` | **3/3 (81/81)** | Phase 1273 |
| `/fetch/cross-origin-resource-policy/` | **4/4 (29/29)** | Phase 1274 |
| `/fetch/metadata/` | **3/3 (55/55)** | Phase 1274 |
| `/fetch/api/cors/` | **22/22 (419/419)** | Phase 1274 |
| `/fetch/api/redirect/` | **15/15 (374/374)** | Phase 1274 |
| `/fetch/api/basic/` | **31/31 (393/393)** | Phase 1275 |
| `/fetch/security/` | **1/1 (4/4)** | Phase 1275 |
| `/fetch/stale-while-revalidate/` | **1/1 (1/1)** | Phase 1275 |
| `/fetch/api/body/` | **2/2 (23/23)** | Phase 1275 |
| `/streams/piping/` | **13/13 (229/229)** | Phase 1275 |
| `/FileAPI/url/` | **3/3 (36/36)** | Phase 1276 |
| `/fetch/h1-parsing/` | **3/3 (30/30)** | Phase 1276 |
| `/fetch/redirects/` | **1/1 (3/3)** | Phase 1276 |
| `/FileAPI/FileReader/` | **1/1 (1/1)** | Phase 1276 |
| `/FileAPI/file/` | **5/5 (97/97)** | Phase 1277 |
| `/webmessaging/without-ports/` | **29/29 (39/39)** | Phase 1277 |
| `/uievents/keyboard/` | **5/5 (15/15)** | Phase 1279 |
| `/webidl/ecmascript-binding/es-exceptions/` | **6/6 (128/128)** | Phase 1280 |
| `/html/webappapis/system-state-and-capabilities/` | **6/6 (22/22)** | Phase 1280 |
| `/webmessaging/multi-globals/` | **4/4 (4/4)** | Phase 1280 |
| `/uievents/legacy-domevents-tests/` | **4/4 (5/5)** | Phase 1280 |
| `/selection/textcontrols/` | **5/5 (68/68)** | Phase 1281 |
| `/html/webappapis/timers/` | **10/10 (10/10)** | Phase 1281 |
| `/html/semantics/forms/constraints/` | **12/12 (541/541)** | Phase 1283 |
| `/html/semantics/forms/the-label-element/` | **7/7 (84/84)** | Phase 1284 |
| `/html/semantics/tabular-data/` | **11/11 (38/38)** | Phase 1286 |
| `/html/semantics/embedded-content/media-elements/` | **40/40 (154/154)** | Phase 1288 |
| `/css/css-flexbox/getcomputedstyle/` | **74/74 (74/74)** | Phase 1288 |
| `/css/css-display/reading-flow/` | **6/6 (38/38)** | Phase 1288 |
| `/css/css-flexbox/intrinsic-size/` | **4/4 (3/3)** | Phase 1288 |
| `/css/css-flexbox/balance/` | **3/3 (18/18)** | Phase 1288 |
| `/css/css-display/animations/` | **2/2 (2/2)** | Phase 1288 |
| `/css/css-flexbox/alignment/` | **1/1 (1/1)** | Phase 1288 |
| `/css/css-display/focus/` | **1/1 (1/1)** | Phase 1288 |
| `/css/css-backgrounds/` | **115/115 (100.0%)** | Phase 1588 (`background-shorthand-serialization`, `border-image-{outset,slice}-computed` 全绿 **3/3, 25/25**，100% 满贯收官!) |
| `/css/css-color/parsing/color-invalid*` | **12/12 (811/811)** | Phase 1289 |
| `/css/CSS2/normal-flow/` | **16/16 (26/26)** | Phase 1290 (`display: flow-root` BFC 建立，全绿) |
| `/css/css-contain/` | **69/69 (78/78)** | Phase 1292 (全绿) |
| `/css/css-counter-styles/` | **11/11 (154/154)** | Phase 1293 (`WebIDLParser.js` -> `webidl2.js` 映射，全绿) |
| `/WebCryptoAPI/getRandomValues` + `randomUUID` + `digest.https.any` | **3/3 (158/158)** | Phase 1306-1308 (`cap:crypto` 零拷贝原生接入 + `TypeMismatchError`/`detached`/`getAlgName` 全绿) |
| `/WebCryptoAPI/generateKey/` | **38/38 (9,087/9,087)** | Phase 1310 (`toKeyUsages` 去重排序、`normAlg` 参数校验、`CRYPTO_GEN_PASSTHROUGH` 合并、坐标长度与 `import/export` 往返全绿) |

### 0.2 持续推进中的 WPT 目录（零 CDP 16 线程最新实测）

| WPT 目录 | 最新实测 PASS（文件 / 子测） | 备注 / 主要未通过原因 |
| :--- | :--- | :--- |
| `/css/css-break/` (非 print) | **140/146 (109/115, 95.9%)** | 仅剩 6 项 Multi-column 分片 |
| `/css/css-fonts/` (121 全量) | **114/121** | Phase 1292 修复 `inheritance` (39/39)、`font-computed` (315/315)、`font-stretch-alias` (1/1)、`math-style-001` (1/1)、`test_font_family_parsing` (1,742/2,232) |
| `/css/css-variables/` (224 全量) | **206/224 (588/698+, 92.0%)** | `var()` fallback / shorthand 剩余 18 项 |
| `/css/cssom/` (121 非超时) | **114/121** | Phase 1293 修复 `constructRule` `@namespace` `nsOpts` 与 reftest `[id]` 全局挂载（`selectorText-namespace` 5/5、`ruleTypeAndOrder` 7/7、`restyle-001` 1/1、`style-attr-clone` 1/1 通过）；余 7 项 |
| `/css/css-flexbox/` (261 全量) | **244/261 (571+/666, 93.5%)** | Phase 1299 修复 `flex` 三元速记校验（`flex-shorthand-flex-basis-middle` 2/2）、溢出 `scrollHeight` padding-bottom（`negative-overflow` 11/11）、根滚动条仅缩减 `html`/`body`（`flex-minimum-size-003` 2/2） |
| `/css/filter-effects/` (164 全量) | **146/164 (710/1002, Phase 1572 `wpt_native_cli`)** | Phase 1572 **`filter-cb-abspos-inline-001` (1/1, 82ms)** 通过（`cascade.cp` `PROP_FILTER` + `moli_adapter.cp` 透传 `has_filter_effect`）；Phase 1556 **`backdrop-filter-opacity-rounded-clip` (1/1, 83ms)** 通过 | 余 18 项集中于 `backdrop-filter` 像素合成 |
| `/css/css-ui/` (47 非超时含 query) | **44/47 (754/772, 引擎 100%, Phase 1591 `wpt_native_cli`)** | 复扫确认剩余 3 项均为上游 WPT 缺陷/矛盾：`cursor-computed` 漏 `)` 与笔误、`outline-color-computed` 状态泄漏、`canonical-order-outline-sub-properties-001` 与 `outline-invalid` 对 `invert` 矛盾 | **引擎 100%!** |
| `/css/css-masking/clip-path/` (61 全量) | **61/61 (100.0%, 230/230, Phase 1589 `wpt_native_cli`)** | Phase 1589 **`interpolation.html` (3/3)** & **`clip-path-svg-text-backdrop-filter.html` (1/1)** 双全绿（收紧 `elMayHaveAnimOrTrans` 快照捕获 + `ClipPathKind.Url` + `PROP_BACKDROP_FILTER`） | **100% 满贯收官!** |
| `/css/css-display/` (52 全量) | **44/52 (386/572, 84.6%)** | Phase 1151 修复 `<details>` 规则后置隐藏、`inlineGrid()` 与 `display: initial` -> `inline`（+2 文件） |
| `/css/css-conditional/` (135 全量) | **104/135 (1,779/1,835, 77.0%)** | `@supports` / `@container` 求值 |
| `/css/css-text/` (121 非超时) | **91/121 (827/1,093, 75.2%)** | `i18n` 日/中/德禁则换行 |
| `/css/selectors/` (57 非超时) | **42/57 (574+/599, 73.7%)** | Phase 1296 修复空 `:is()`/`:where()` 容错列表（`is-where-basic` **15/15** 全绿）与 `:has(+ / ~)` 兄弟子树匹配（`has-sibling` **57/71**, +12）；余 `:dir()` 重排 / `invalidation/` |
| `/css/css-cascade/` (71 非超时) | **52/71 (183+/214, 73.2%)** | Phase 1297 修复 `cssom.js` `inlineAttr` 识别 `revert-rule`（`revert-rule-*` **4/4, 14/14** 全绿）；余 `@layer` 动态增删 / `revert` 剩余项 |
| `/css/css-grid/grid-model/` (55 全量) | **45/55 (160/162, 81.8%)** | Phase 1299 修复 `ContentBox` 绝对定位 `min/max` 补齐 `pad_bdr`（`grid-box-sizing-001` 24/24）与根滚动条仅缩减 `html`/`body`（`grid-min-max-height-001` 12/12） |
| `/dom/nodes/` (251 全量) | **237+/251 (94.4%+, 14,547+/12,729, Phase 1543 增量实测)** | Phase 1543 **`insertion-removing-steps/Node-appendChild-script-and-style` 5/5 (139ms)** 全绿；Phase 1542 **`Document-createEvent.https` 279/279** & **`query-target-in-load-event` 1/1** | `contenttype_datauri_02`, `remove-and-adopt-thcrash` (1/2), `Element-matches` (674/675) |
| `/css/css-syntax/` (24 全量) | **16/24 (223/233+, 66.7%)** | 7 项异步 charset 编码 |
| `/css/css-typed-om/` (256 全量) | **254/256 (99.2%, 非 harness 100% 全绿, Phase 1551 `wpt_native_cli`)** | Phase 1551 **`background-size` (35/35, 528ms)** 全绿（`isLengthOrPercentOnlyProperty` 补齐）；Phase 1549 **+3**；Phase 1548 **+6**；Phase 1547 **+10** | 仅余 2 项上游 harness `<position>`（不再重测） |
| `/css/css-scrollbars/` (57 全量) | **57/57 PASS (100%)**, 0 FAIL, 0 TIMEOUT (114/114 subtests, Phase 1553 `wpt_native_cli`) | Phase 1553 **`scrollbar-width-003`** & **`scrollbar-width-004`** 双全绿（RTL 左侧溢出 `scrollWidth` + `vertical-rl` 右对齐），**全目录 57/57 (100%) 通关不再重测** | — |
| `/css/css-easing/` | **7/7 PASS (100%)**, 0 FAIL, 0 TIMEOUT (56/56 subtests, Phase 1555 `wpt_native_cli`) | Phase 1555 **`step-jump-both/end/none/start`** 4 项全绿（`PROP_ANIMATION_FILL_MODE` 结束态回落），**全目录 7/7 (100%) 通关不再重测** | — |
| `/css/compositing/` (92 全量) | **37/92 (150/226, 40.2%)** | Phase 1157 摸底；余 `mix-blend-mode` 等 52 项 reftest + 3 项 JS 测试 |
| `/css/css-highlight-api/` (124 全量) | **28/124 (115/228, 22.6%)** | Phase 1158 摸底；主要为 `::highlight()` 绘制 reftest (87) 及 `highlightsFromPoint` 等 JS API |
| `/css/css-properties-values-api/` (124 全量) | **101/124 (1,254/1,372, `wpt_native_cli` 14/14 = 100%, Phase 1551)** | Phase 1551 **`registered-property-computation-color-004` (1/1)**、**`-006` (1/1)**、**`custom-property-animation-used-in-shorthand` (1/1)** 三全绿（`CssRuleKind.Property` + `background-color: currentcolor` + `__capsurf_syncAtProperties`） | — |
| `/css/css-font-loading/` (33 全量) | **10/33 (24/106, 30.3%)** | Phase 1158 摸底；`FontFaceSet` CSS-connected 与描述符校验 |
| `/css/cssom-view/` (前 150 项) | **54/150 (212/598, 36.0%)** | Phase 1159 摸底（共 247 项）；`getBoundingClientRect`/命中测试/`GeometryUtils`/`MediaQueryList` |
| `/css/css-rhythm/` (35 全量) | **8/35 (70/201, 22.9%)** | Phase 1159 摸底；`block-step-*` 属性解析与块级步进布局 |
| `/css/css-mixins/` (55 全量) | **1/55 (117/588, 19.9%)** | Phase 1160 摸底；`@function`/`@mixin` 求值与 `CSSFunctionRule` |
| `/css/css-exclusions/` (12 全量) | **0/12 (11/54, 20.4%)** | Phase 1160 摸底；`wrap-flow`/`wrap-through` 排斥区布局 |
| `/css/css-size-adjust/` (5 全量) | **4/5 (47/48, 97.9% 子测)** | Phase 1162 补齐 `text-size-adjust` 继承/初始值/`none->100%`/语法校验与 `calc` 化简（+4 文件）；仅余 `animations/` QuickJS OOM |
| `/css/css-style-attr/` (20 全量) | **10/20 (6/16, 50.0%)** | Phase 1161 摸底；内联 `style` 级联/花括号容错 reftest |
| `/css/css-viewport/` (143 全量) | **48/143 (509/700, 72.7% 子测)** | Phase 1162 摸底；`zoom` 缩放渲染与 `computedStyle.zoom` |
| `/css/css-layout-api/` (前 150 项) | **20/150 (12/144, 13.3%)** | Phase 1163 摸底；`CSS.layoutWorklet` 与 `display: layout(...)` |
| `/css/css-paint-api/` (118 全量) | **77/118 (77/118, 65.3%)** | Phase 1163 摸底；`CSS.paintWorklet` 与 `paint()` 绘制 |
| `/css/css-images/gradient/` (78 全量) | **42/78 (143/238, 53.8%)** | Phase 1164 摸底；`conic-gradient` 与 Color 4 色域渐变 reftest |
| `/css/css-text/text-transform/` (114 全量) | **16/114 (15/117, 14.0%)** | Phase 1164 摸底；`text-transform` 渲染与 `innerText` |
| `/dom/events/scrolling/` (38 全量) | **4/38 (6/88, 10.5%)** | Phase 1164 摸底；`scrollend` 事件与 `testdriver action_sequence` |
| `/css/css-contain/content-visibility/` (前 150 项) | **77/150 (133/246, 51.3%)** | Phase 1165 摸底（共 243 项）；reftest 与 hit-test 隐藏跳过 |
| `/css/css-text/overflow-wrap/` (58 全量) | **19/58 (19/58, 32.8%)** | Phase 1165 摸底；`overflow-wrap` 断行 reftest |
| `/css/css-fonts/variations/` (34 全量) | **23/34 (348/486, 71.6% 子测)** | Phase 1185 修复 `cascade.cp` `font` 简写跳过角度 token 避免覆盖 `font-size`（+4 子测：`font-shorthand` `oblique ±45deg` 通过） |
| `/css/css-text/word-break/` (138 全量) | **52/138 (19/105, 37.7%)** | Phase 1166 摸底；86 项 reftest 断词像素差异 |
| `/css/css-text/line-break/` (85 全量) | **5/85 (5/85, 5.9%)** | Phase 1166 摸底；80 项 reftest 禁则换行像素差异 |
| `/css/css-text/hyphens/` (62 全量) | **10/62 (5/57, 16.1%)** | Phase 1166 摸底；52 项 reftest 连字符像素差异 |
| `/css/css-text/letter-spacing/` (33 全量) | **10/33 (11/34, 30.3%)** | Phase 1167 摸底；23 项 reftest 字距像素差异 |
| `/css/css-text/word-spacing/` (8 全量) | **4/8 (15/19, 50.0%)** | Phase 1167 摸底；4 项 reftest 词距像素差异 |
| `/css/css-text/text-indent/` (28 全量) | **10/28 (9/27, 35.7%)** | Phase 1167 摸底；reftest 首行缩进像素差异与 `percentage-value-intrinsic-size` |
| `/css/css-text/white-space/` (456 全量) | **84/456 (364/830, 18.4%)** | Phase 1168 摸底；`break-spaces` 等换行 reftest 像素差异 |
| `/css/css-text/text-align/` (114 全量) | **38/114 (53/135, 33.3%)** | Phase 1168 摸底；`text-align-end` / `text-align-last` reftest |
| `/css/css-text/text-justify/` (22 全量) | **7/22 (46/67, 31.8%)** | Phase 1168 摸底；两端对齐 reftest 与 `distribute` 别名 |
| `/css/css-transforms/rotate/` (14 全量) | **5/14 (5/14, 35.7%)** | Phase 1169 摸底；9 项 SVG `transform="rotate(...)"` reftest 像素差异 |
| `/css/css-transforms/scale/` (16 全量) | **0/16 (0/16, 0.0%)** | Phase 1169 摸底；16 项 SVG `transform="scale(...)"` reftest 像素差异 |
| `/css/css-transforms/translate/` (19 全量) | **1/19 (1/19, 5.3%)** | Phase 1169 摸底；18 项 SVG `transform="translate(...)"` reftest 像素差异 |
| `/css/css-transitions/` (142 非挂起) | **86/142 (519/768, 60.6%)** | Phase 1172 摸底（共 196 项，前 150 中 8 项挂起）；`CSSTransition` 生命周期/`getAnimations()` 排序/过渡事件 |
| `/css/css-animations/` (前 150 项) | **97/150 (111/319, 64.7%)** | Phase 1172 摸底（共 267 项）；`getAnimations()`/`playState`/合成顺序 |
| `/css/css-writing-modes/` (前 150 项) | **61/150 (62/151, 40.7%)** | Phase 1172 摸底（共 541 项）；竖排布局与 `available-size` reftest |
| `/css/css-overflow/` (前 150 项) | **37/150 (48/176, 24.7%)** | Phase 1173 摸底（共 866 项）；滚动条占位与 `overflow: clip` reftest |
| `/css/css-position/` (前 150 项) | **83/150 (665/799, 55.3%)** | Phase 1173 摸底（共 387 项）；`calc()` 项序与插值 |
| `/css/css-text-decor/` (前 150 项) | **106/150 (492/554, 70.7%)** | Phase 1173 摸底（共 444 项）；装饰线重绘 invalidation reftest 与插值单位 |
| `/css/css-multicol/` (前 150 项) | **75/150 (229/364, 50.0%)** | Phase 1174 摸底（共 722 项）；`spanner` 布局 reftest 与插值 |
| `/css/css-shapes/` (前 150 项) | **95/150 (768/947, 63.3%)** | Phase 1174 摸底（共 383 项）；负进度缓动、`calc()` 项序与 `path()` 序列化 |
| `/css/css-transforms/animation/` (64 全量) | **14/64 (575/1,750, 21.9%)** | Phase 1174 摸底；`transform`/`perspective`/`rotate` 合成与 OOM |
| `/css/css-values/` (前 150 项) | **55/150 (974/1,972, 36.7%)** | Phase 1175 摸底（共 504 项）；`attr()` 类型求值与 `calc()` 插值 |
| `/css/css-pseudo/` (前 150 项) | **58/150 (158/336, 38.7%)** | Phase 1175 摸底（共 359 项）；`Element.pseudo()`/`CSSPseudoElement` 与 `::selection` |
| `/css/css-tables/` (前 150 项) | **70/150 (125/305, 46.7%)** | Phase 1175 摸底（共 339 项）；`absolute-tables-*` 绝对定位表格宽度与 reftest |
| `/css/css-grid/abspos/` (134 非挂起) | **112/134 (289/406, 83.6%)** | Phase 1177 摸底（共 215 项，前 150 中 16 项 `orthogonal-*` 超时）；静态位置与网格区域尺寸 |
| `/css/css-grid/layout-algorithm/` (66 全量) | **16/66 (149/559, 24.2%)** | Phase 1177 摸底；基线对齐固有尺寸与轨道弹性计算 |
| `/css/css-view-transitions/` (前 150 项) | **10/150 (3/163, 6.7%)** | Phase 1177 摸底（共 504 项）；视图过渡伪元素渲染 reftest |
| `/css/css-sizing/` (前 150 项) | **78/150 (623/810, 52.0%)** | Phase 1178 摸底（共 758 项）；尺寸插值/组合与 `abspos-stretch` reftest |
| `/css/css-logical/` (92 全量) | **62/92 (854/1,372, 67.4%)** | Phase 1178 摸底；逻辑属性动画与书写模式映射 |
| `/css/css-inline/` (前 150 项) | **35/150 (372/730, 23.3%)** | Phase 1179 摸底（共 244 项）；`alignment-baseline` reftest 与离散过渡 |
| `/css/css-will-change/` (53 全量) | **26/53 (193/220, 49.1%)** | Phase 1179 摸底；`will-change` 作为 abspos/fixedpos 包含块 |
| `/css/css-overscroll-behavior/` (13 全量) | **6/13 (70/97, 46.2%)** | Phase 1179 摸底；`testdriver action_sequence` 缺失 |
| `/css/css-scroll-snap/` (前 150 项) | **47/150 (502/715, 31.3%)** | Phase 1180 摸底（共 203 项）；捕捉偏移计算与 `action_sequence` |
| `/css/css-content/` (9 核心) | **9/9 PASS (210/210, 100.0% 全绿, Phase 1443 `wpt_native_cli`)** | Phase 1443 补齐 `counter()` 空 `symbols()` 拦截，全量收官（已全过不再重测） |
| `/css/css-images/` (前 150 项) | **74/150 (299/561, 49.3%)** | Phase 1181 摸底（共 523 项）；`image-orientation`/`object-position` 插值与渐变 `currentcolor` reftest |
| `/css/css-gaps/` (前 150 项) | **36/150 (90/661, 24.0%)** | Phase 1181 摸底（共 518 项）；`column-rule-*`/`row-rule-*` 插值与 `repeat(...)` 序列化 |
| `/css/css-grid/grid-definition/` (76 全量) | **24/76 (604/1,314, 31.6%)** | Phase 1181 摸底；`fr` 轨道尺寸、`auto-fill` 与命名线 |
| `/css/css-color-adjust/` (36 全量) | **22/36 (165/190, 全部非 `iframe` 20/20 = 100%!, Phase 1581 `wpt_native_cli`)** | Phase 1581 **`color-scheme-iframe-dynamic`** 全绿（`21→22/36, +2` 子测，`dtlUsedColorSchemeDark` 查询 `matchMedia`）；Phase 1580 `preferred-change-same-origin` 全绿 | 余 14 项 `color-scheme-iframe-*` |
| `/css/css-page/` (前 150 项) | **57/150 (59/152, 38.0%)** | Phase 1182 摸底（共 260 项）；分页/背景打印 reftest |
| `/css/css-nesting/` (43 全量) | **10/43 (49/132, 23.3%)** | Phase 1182 摸底；嵌套条件规则与 `cssText` 序列化 |
| `/css/css-box/` (147 全量) | **31/147 (665/910, 21.1%)** | Phase 1183 摸底；`margin`/`padding` 动画组合与插值 |
| `/css/css-masking/mask-image/` (119 全量) | **17/119 (15/117, 14.3%)** | Phase 1183 摸底；`mask-clip` / `backdrop-filter` reftest |
| `/css/css-transforms/matrix/` (69 全量) | **0/69 (0/69, 0.0%)** | Phase 1183 摸底；69 项 SVG `transform="matrix(...)"` reftest |
| `/css/css-grid/parsing/` (61 全量) | **50/61 (1,435/1,598, 82.0%)** | Phase 1186 修复 `grid-template-*` `calc()` 规范化、`growableTracks` 同步更新 `nonFlexBase`、`grid-column: 1 / -1` 跨轨道与 `autoCursor` 自动布局（+3 文件 / +32 子测，仅余 1 项非 tentative 及 10 项 `.tentative.html`） |
| `/css/css-transforms/skewX/` (7 全量) | **1/7 (1/7, 14.3%)** | Phase 1184 摸底；`skewX` 矩阵变换 reftest |
| `/css/css-transforms/skewY/` (6 全量) | **1/6 (1/6, 16.7%)** | Phase 1185 摸底；SVG `skewY` reftest 差异 |
| `/css/css-transforms/transform-origin/` (81 全量) | **0/81 (0/81, 0.0%)** | Phase 1185 摸底；SVG `transform-origin` reftest 差异 |
| `/css/css-forms/` (30 全量) | **11/30 (44/81, 36.7%)** | Phase 1186 摸底；`appearance: base` 表单控件渲染与默认样式 |
| `/css/geometry/` (26 全量) | **16/26 (729/827, 61.5%)** | Phase 1188 修复 `DOMMatrix` 空白串/`calc()`/`90°` 零误差、`DOMQuad` 参数校验、`multiply`/`matrixTransform` `.length` 及 `canvas2d` `DOMMatrix2DInit` 校验（+22 子测） |
| `/css/mediaqueries/` (92 全量) | **38/92 (902/1,820, 41.3%)** | Phase 1191 落地 `CSSCustomMediaRule` (`@custom-media`) 并补齐 `dynamic-range`/`forced-colors`/`inverted-colors` 布尔上下文、`display-state` 与 `display-mode: unframed`（+6 文件 / +28 子测） |
| `/css/motion/parsing/` (20 全量) | **14/20 (306/352, 70.0%)** | Phase 1190 清理重复 `offset` 分支、支持 `ray(at ...)` 与 `path(nonzero)` 拒绝（+26 子测） |
| `/css/css-image-animation/` (23 全量) | **13/23 (13/27, 56.5%)** | Phase 1188 摸底；`image-animation` paused/stopped reftest 与 `:animated-image` |
| `/css/css-navigation/` (28 全量) | **5/28 (37/86, 17.9%)** | Phase 1188 摸底；`@navigation`/`link-to()`/`crossdoc-*` |
| `/css/css-ui/parsing/` (39 全量) | **36/39 (340/358, 92.3%)** | Phase 1203 修复 `interactivity` 离散过渡（+1 文件）；余 3 项（`cursor` 上游拼写 bug / `outline: invert` 历史兼容 / `outline-color` 测试隔离） |
| `/css/css-fonts/parsing/` (84 全量) | **81/84 (1,389/1,481, 96.4%)** | Phase 1199 展开 `menu` 系统字体简写与删除 `font-stretch` 索引暴露（+1 子测）；仅余 `font-computed`、`font-size-computed`、`font-stretch-alias` 3 项 |
| `/css/css-gaps/parsing/` (50 全量) | **16/50 (425/1,750, 32.0%)** | Phase 1193 摸底；`repeat(...)`/多值 `column-rule-*` 与 `rule-color`/`rule-width` 简写 |
| `/css/selectors/parsing/` (22 全量 / `wpt-tests.json` 16) | **16/16 (161/161 `wpt-tests.json`, 100%)** | Phase 1202 修复 `:host(:is(...))`/`:host(:not(.a .b))`、`:has-slotted(div + div)` 与 `:heading` 仅整数校验（`wpt-tests.json` 16/16 全绿） |
| `/css/css-rhythm/parsing/` (15 全量) | **5/15 (55/155, 33.3%)** | Phase 1194 摸底；`block-step*` 解析与计算样式未接入 |
| `/css/css-animations/parsing/` (42 全量) | **39/42 (517/575, 92.9%)** | Phase 1198 修复 `keyframe-selectors` `_isValidCalcSyntax`、`animation-range` 简写全链路与 `@keyframes` 空块（+2 文件 / +42 子测） |
| `/css/css-navigation/tentative/parsing/` (9 全量) | **1/9 (37/71, 11.1%)** | Phase 1199 摸底；`@location`/`@navigation` 序列化与 `:link-to()` |
| `/css/css-scroll-snap/scroll-initial-target/parsing/` (3 全量 / `wpt-tests.json` 1) | **1/1 (5/5 `wpt-tests.json`, 100%)** | Phase 1202 补齐 `scroll-initial-target` 计算样式支持 |
| `/css/css-grid/grid-lanes/tentative/parsing/` (16 全量) | **10/16 (90/206, 62.5%)** | Phase 1197 摸底；`grid-lanes` 简写、`grid-lanes-direction` 序与 `subgrid` |
| `/css/css-inline/text-box-trim/parsing/` (11 全量 / `wpt-tests.json` 3) | **3/3 (49/49 `wpt-tests.json`, 100%)** | Phase 1202 补齐 `text-box-trim` 关键字白名单（`none \| trim-start \| trim-end \| trim-both`） |
| `/css/css-conditional/container-queries/` (67 全量) | **53/67 (243/258, Phase 1516)** | Phase 1516 `cascade.cp` `container_rules` 扩至 64（**`font-relative-units` 全绿**）+ `selection_impl.cp` `@tls` 零崩溃；余 14 项 |
| `/css/css-borders/corner-shape/` (52 全量) | **5/52 (118/442, 9.6%)** | Phase 1203 摸底；`corner-shape` 解析/计算样式及渲染 |
| `/dom/observable/` (23 全量) | **14/23 (212/270, 78.5% subtests)** | Phase 1424 修复 `Subscriber.length == 0`、`take`/`drop` 负数回绕、`from` 禁字符串与 `error` 透传（**+2/+6**） |
| `/css/css-values/calc-size/` (32 全量) | **2/32 (206/900, 6.3%)** | Phase 1204 摸底；`calc-size()` 与 `interpolate-size` 插值及 `flex-basis` 解析 |
| `/css/css-color/parsing/` (43 全量) | **29/43 (9,711+/10,834, 67.4%)** | Phase 1207 修复 `tryNativeComputedProp` `sign(` 绕行（`color-computed-color-function` **468/468**、`color-computed-lab` **120/120** 全绿）；余 `alpha(from)`/`color-layers`/`hsl(none)` 等 |
| `/html/semantics/text-level-semantics/` (23 全量) | **8/23 (17/32, 34.8%)** | Phase 1205 摸底；`<bdi>` / `unicode-bidi: isolate` 双向隔离渲染 |
| `/html/syntax/parsing/` (12 全量) | **5/12 (69/2,517, 41.7%)** | Phase 1289 修复 `js_element_get_tag_name` 对 `<foreignObject>` 自身提前 break（`foreign-01.html` **37/37** 全绿）；余 `altGlyph` 1/2、实体与片段 |
| `/css/printing/` (18 全量) | **9/18 (9/18, 50.0%)** | Phase 1206 摸底；打印动画与背景图 reftest |
| `/html/infrastructure/` (22 全量) | **14/22 (59+/85, 63.6%)** | Phase 1298 补齐 `HTMLQuoteElement.cite` URL 解析与 `pipe=sub` `?encoding=` 参数替换（`utf-8?include=scheme` 通过） |
| `/html/webappapis/scripting/` (21 全量) | **13/21 (374/426, 61.9%)** | Phase 1300 补齐 `onpagereveal`/`onpageswap` 与无 `defaultView` 禁用内联事件编译（`uncompiled_event_handler_with_scripting_disabled` 通过）；余 `beforematch`/`beforetoggle`/`reporterror` |
| `/html/semantics/grouping-content/` (27 全量) | **24/27 (57/60, 88.9%)** | Phase 1298 修复 `cascade.cp` 祖先列表查找与 `box_builder.cp` 非列表容器透传计数器及 `painter.cp` `<pre>` 换行（`list-owner-ul/ol`、`not-being-rendered`、`reversed-1d`、`pre-reftest-001` 通过） |
| `/css/CSS2/bidi-text/` (48 全量) | **6/48 (6/48, 12.5%)** | Phase 1208 摸底；`bidi-box-model-*.xht` reftest |
| `/html/browsers/` (35 全量) | **24/35 (35/53, 68.6%)** | Phase 1210 修复 `popstate` `PopStateEvent`/`_isTrusted`、`window.length` 与 `contentWindow` getter（+1/+7）；余 `<object>`/`window.open` 子上下文 |
| `/css/CSS2/abspos/` (10 全量) | **10/10 (100.0%, 10/10, Phase 1596 `wpt_native_cli`)** | Phase 1596 `painter.cp` CSS 2.1 附录 E 四层绘制顺序修复（`static-inside-table-cell.html` 全绿） | **100% 满贯收官!** |
| `/html/semantics/forms/the-textarea-element/` (17 全量) | **17/17 (100.0%, 21/21, Phase 1594 `wpt_native_cli`)** | Phase 1594 `src/html/entities.cp` 补齐命名实体 `&lrm;`/`&rlm;`（`textarea-newline-bidi.html` 全绿） | **100% 满贯收官!** |
| `/html/semantics/forms/the-select-element/` (54 全量) | **45/54 (60/69, 83.3%)** | Phase 1212 补齐 `HTMLSelectElement` 索引代理与 `computeSelectedIndex` 重置（+3/+6，JS 测试全绿）；仅余 9 项 reftest |
| `/html/semantics/scripting-1/` (58 全量) | **2/58 (225/624, 3.4%)** | Phase 1211 摸底；动态 `import()` / JSON 模块与 `importScripts` |
| `/html/semantics/forms/textfieldselection/` (14 全量) | **7/14 (274+/576, 50.0%)** | Phase 1214 修复 `focus()` 选区保留（`selection-start-end` 升至 **37/45**）；余 `onselect`/`textarea` `select()` 队列与 `selection.html` |
| `/html/semantics/permission-element/` (11 全量) | **3/11 (6/15, 27.3%)** | Phase 1213 摸底；`font-weight`/`word-spacing` 限幅与 `border-image` 禁用 |
| `/html/dom/elements/the-innertext-and-outertext-properties/` (20 全量) | **19/20 (1,382+/1,404, 95.0%, Phase 1603 `wpt_native_cli`)** | Phase 1603 `html_innertext_slot_impl.cp` 空 `<optgroup>`/`<option>` 对称 `.Rb(1)`（`getter.html` **257 → 259/276**, 仅余 17 子测!） | `getter.html` (`<optgroup>` in `<div>` 等) |
| `/css/css-values/urls/` (20 全量) | **10/20 (68/137, 50.0%)** | Phase 1215 摸底；URL 请求修饰符与自定义属性相对 URL 解析 |
| `/css/css-values/tree-counting/` (23 全量) | **11+/23 (`sibling-index-keyframe-*` 10/11 PASS, 28/40 subtests, Phase 1464)** | `palette-mix` 与 `rotate` 转绿 (+2 文件/+4 子测)；仅余 `registered-properties-dynamic` (`--time`/`--angle` `calc`) |
| `/html/browsers/history/` (18 全量) | **17/18 (17/18, 94.4%, Phase 1593 `wpt_native_cli`)** | Phase 1593 修复 `document_location.html` `[LegacyUnforgeable]` getter/setter 去重缓存（16→17/18） | 仅余 `navigation-in-onload.html`（需 popup `<body onload>` + 表单替换导航） |
| `/css/css-position/static-position/` (26 全量) | **14/26 (14/26, 53.8%, Phase 1575 `wpt_native_cli`)** | Phase 1575 **全部 12/12 `inline-level-absolute-in-block-level-context-001..012` 通关！**（`+8`，`cascade.cp` `PROP_TEXT_ALIGN`/`CssTextAlign` + `moli_adapter.cp` 百分比 `transform_tx`/`transform_ty` 回填 `lbox.transform_matrix`） | 余 `htb-*`(4)、`vlr/vrl-*`(8) |
| `/html/syntax/` (18 全量) | **6/18 (169/2,417, 33.3%)** | Phase 1217 摸底；`html5lib_url` (`dataset` TypeError)、SVG 大小写、命名字符实体与片段序列化 |
| `/css/css-grid/grid-lanes/` (14 全量) | **10/14 (90/178, 71.4%)** | Phase 1217 摸底；`grid-lanes` shorthand 计算/序列化/valid 及 `grid-lanes-direction` 序列顺序 |
| `/html/webappapis/` (56 全量) | **33/56 (435/541, 58.9%)** | Phase 1217 摸底；`Atomics.waitAsync`、event-handler reftest、`navigator`/`.py`、`document.write` in module、`reportError`/`queueMicrotask` |
| `/quirks/` (51 全量) | **22/51 (5,564/7,004, 43.1%)** | Phase 1218 摸底；reftest(19)、`hashless-hex-color`/`unitless-length` 非怪异拒绝及怪异行高/百分比高度 |
| `/domparsing/` (33 全量) | **14/33 (345/450, 42.4%)** | Phase 1218 摸底；`DOMParser` `<parsererror>`/CDATA/URL、`XMLSerializer` `xmlns` 及 `ParsedElement` |
| `/url/` (34 全量) | **14/34 (4,471/8,604, 41.2%)** | Phase 1219 摸底；特殊协议相对解析/`origin`/设协议限制、`<a>.username`、IDNA 与 `URLSearchParams` |
| `/user-timing/` (36 全量) | **17/36 (452/541, 47.2%)** | Phase 1219 摸底；`PerformanceMark`/`PerformanceMeasure` L3 参数与异常、`detail` 结构化克隆及 `PerformanceObserver` `buffered` |
| `/compression/` (19 全量) | **19/19 (338/338, 100.0% 全绿, Phase 1440 `wpt_native_cli`)** | Phase 1440 修复 Brotli 单符号前缀码 `NSYM=0` 0-bit 编码，全量收官（已全过不再重测） |
| `/custom-elements/` (17 全量) | **17/17 (148/148, 100.0% 全绿)** | Phase 1423 注册 `HTMLUnknownElement` 并补齐 `Node`/`Element.prototype.ownerDocument` getter（**+2/+10**，已全过不再重测） |
| `/performance-timeline/` (21 全量) | **4/21 (15/43, 19.0%)** | Phase 1220 摸底；`PerformanceObserver` 回调/`takeRecords`/`observe`、`resource` 条目与 `WebIDL2` |
| `/hr-time/` (14 全量) | **3/14 (9/21, 21.4%)** | Phase 1220 摸底；`crossOriginIsolated`、异步计时/`timeOrigin` 与 `WebIDL2` |
| `/cors/` (21 全量) | **0/21 (135/395, 34.2% subtests)** | Phase 1421 补齐预检/暴露头/Tainted Origin/同步 XHR 头（**+134 子测**）；余 `.py`/`.asis` 服务端端点 |
| `/import-maps/` (17 全量) | **17/17 (23/23, 100.0% 全绿)** | Phase 1421 实装 `?pipe=sub` `{{GET[k]}}`、`@tls` Import Maps 解析与 CSP 校验（**+17/+23**，已全过不再重测） |
| `/console/` (13 全量) | **5/13 (20/29, 38.5%)** | Phase 1221 摸底；WebDriver BiDi、`console` 命名空间描述符、`large-array` OOM 与 `WebIDL2` |
| `/svg/shapes/` (28 全量) | **25/28 (89.3%)** | Phase 1305 清除 standalone `.svg` `html, body` 默认 margin（`rect-01.svg` 通过）；仅余 `rect-02..04` 等圆角像素差 |
| `/svg/geometry/` (22 全量) | **22/22 (100.0%, 22/22, Phase 1591 `wpt_native_cli`)** | Phase 1591 复扫 **22/22 全绿 (1,642ms)** | **100% 满贯收官!** |
| `/uievents/mouse/` (17 全量) | **0/17 (1/75, 0.0%)** | Phase 1224 摸底；`action_sequence()` 未实现(12) 及异步鼠标事件超时(5) |
| `/encoding/streams/` (14 全量) | **14/14 (100.0%, 130/130, Phase 1592 `wpt_native_cli`)** | Phase 1592 补齐 `TextEncoderStream`/`TextDecoderStream` 原型 getter、iframe 跨 realm 构造器包装与 `makeReadResultForStream`（`realms.window.html` **12/12** 全绿） | **100% 满贯收官!** |
| `/selection/shadow-dom/` (19 全量) | **16/19 (48/58, 84.2%)** | Phase 1420 实装 `Selection.prototype.getComposedRanges`、`selOnNodeRemoved` 与跨 shadow 边界追踪（**+7/+34**）；余 variant 参数/`comparePoint` 1 项/跨 shadow `getRangeAt` |
| `/streams/readable-byte-streams/` (10 全量) | **10/10 PASS (248/248 = 100%, Phase 1466 `wpt_native_cli`)** | Phase 1466 修复已释放锁 `byob_requests[0]` 与 default `read_requests` 竞态（`general.any.html` 全绿），**全目录 100% 达成不再重测** |
| `/webmessaging/message-channels/` (14 全量) | **7/14 (15/25, 50.0%)** | Phase 1254 `MessagePort` `onclose` 派发、`postMessage` options/iterable 区分、`userActivation` 与 `FRAME_WINDOW_GLOBALS` 补 `MessageChannel`/`MessagePort`（**+2/+5**） |
| `/webmessaging/broadcastchannel/` (12 全量) | **4/12 (24/49, 33.3%)** | Phase 1309 CP `@tls` 跨 Worker `BroadcastChannel` 路由表 + Worker `Event.isTrusted` 注入（+1 文件） |
| `/wasm/webapi/` (16 全量) | **0/16 (32/196, 0.0%)** | Phase 1229 摸底；`WebAssembly.compileStreaming` 缺失、`instantiateStreaming` 被禁用与 `WebIDL2` |
| `/fetch/content-encoding/` (10 全量) | **0/10 (5/33, 0.0%)** | Phase 1230 摸底；`br`/`gzip`/`zstd` 响应解码、坏压缩体拒绝及 `byob` 读取 |
| `/selection/contenteditable/` (8 全量) | **1/8 (22/188, 12.5%)** | Phase 1232 摸底；`Selection.modify()` 边界、`action_sequence()`、`collapse()` 与 `focus()` 初选区 |
| `/intersection-observer/v2/` (38 全量) | **12/38 (23/61, 31.6%)** | Phase 1233 摸底；动态遮挡/滤镜/阴影重通知、SVG 滤镜遮挡与跨域 iframe 超时 |
| `/WebCryptoAPI/import_export/` (20 全量) | **20/20 (7,667/7,667, 100.0% 全绿, Phase 1446 `wpt_native_cli`)** | Phase 1446 修复 EC JWK 私钥长度校验与 P-521 压缩点 `EC_POINT_oct2point` 解压（**+3/+56**），全量收官（已全过不再重测） |
| `/uievents/order-of-events/` (16 全量) | **3/16 (2/15, 18.8%)** | Phase 1234 摸底；焦点/鼠标/滚轮异步事件超时(10) 与 `action_sequence()` 未实现(2) |
| `/WebCryptoAPI/generateKey/` (38 全量) | **38/38 (9,087/9,087, 100.0% 全绿, Phase 1444 `wpt_native_cli`)** | Phase 1444 修复 `P-521` SEC1、`Ed25519`/`X25519`/`X448` PKCS8/SPKI/JWK `"x"` 与 `ML-DSA` `"pub"`，全量收官（已全过不再重测） |
| `/fetch/http-cache/` (12 全量) | **0/12 (0/136, 0.0%)** | Phase 1235 摸底；`.py` 服务端处理器 (`http-cache.py`) 未执行 |
| `/WebCryptoAPI/derive_bits_keys/` (19 全量) | **18/19 (12,447/12,447, 99.6% subtests, Phase 1452 `wpt_native_cli`)** | Phase 1452 接入 OpenSSL `PKCS5_PBKDF2_HMAC` 与 `deriveKey` KDF 目标（`hkdf` **3,661/3,661**、`pbkdf2` **9/9 8,640/8,640**、`ecdh_*` **2/2 71/71**、`cfrg_curves_*` **4/4 70/70**、`derive_key_and_encrypt` **1/1 5/5** 非 tentative 全绿）；仅余 `argon2.tentative` |
| `/WebCryptoAPI/sign_verify/` (9 全量) | **9/9 (813/813, 100.0% 全绿, Phase 1443 `wpt_native_cli`)** | Phase 1443 补齐 ECDSA SHA-1、RSA-PSS/PKCS1-v1_5 SHA-1 降级回退与 KMAC `outputLength` 校验，全量收官（已全过不再重测） |
| `/WebCryptoAPI/encrypt_decrypt/` (7 全量) | **7/7 (1,753/1,753, 100.0% 全绿, Phase 1449 `wpt_native_cli`)** | Phase 1449 修复 OpenSSL 3.5.9 OCB 解密 `EVP_CTRL_AEAD_SET_TAG` 两段调用顺序，`aes_ocb.tentative` 全绿（**+1/+48**），全量收官（已全过不再重测） |
| `/WebCryptoAPI/digest/` (5 全量) | **5/5 (535/535, 100.0% 全绿, Phase 1452 `wpt_native_cli`)** | Phase 1452 接入 Zig `std.crypto.hash.sha3` 补齐 `SHA3-256/384/512`、`cSHAKE128/256`、`TurboSHAKE128/256`、`KT128/256`（**+4/+419**），全量收官（已全过不再重测） |
| `/WebCryptoAPI/wrapKey_unwrapKey/` (1 全量) | **1/1 (469/469, 100.0% 全绿, Phase 1444 `wpt_native_cli`)** | Phase 1444 修复非可提取 `Ed25519` 私钥 `pkcs8`/`jwk` unwrap，全量收官（已全过不再重测） |
| `/encoding/legacy-mb-schinese/` (4 全量) | **0/4 (10/660, 0.0%)** | Phase 1240 摸底；`gb18030`/`gbk` 编解码码表缺失 |
| `/encoding/` (非 `streams`/`legacy-mb-*` 49 项) | **30+/49 (11,820+/11,982, Phase 1457 `wpt_native_cli`)** | Phase 1457 修复 `xhr_sse_impl.cp` `overrideMimeType`/BOM/`Replacement` 与 `encodeInto` detached buffer：`replacement-encodings` **12/12**、`encodeInto` **111/111** 全绿（**+2 文件全绿**） |
| `/html/semantics/embedded-content/the-img-element/` (5 全量) | **4/5 (199/285, 80.0%, Phase 1603 `wpt_native_cli`)** | Phase 1603 `wpt_native_runner.cp` `__capsurfDispatchWindowLoad` 等待 eager `<img>` + `element_core_impl.cp` HTML `getAttribute` 忽略大小写（**57 → 199/285, +142!**） | 仅余 `naturalWidth-naturalHeight-width-height` (SVG `width=0` 等) |
| `/wasm/jsapi/memory/` (11 全量) | **11/11 (72/72, 100.0% 全绿)** | Phase 1421 实装 `WebAssembly.Memory` 原型链、`grow`/`buffer`/`toFixedLengthBuffer`/`toResizableBuffer`（**+11/+54**，已全过不再重测） |
| `/html/semantics/embedded-content/the-iframe-element/` (152 全量) | **61/152 (66/192, 40.1%)** | Phase 1250 摸底；余 `loading="lazy"`(17)、跨源/权限(6)、`load` `isTrusted`(3)、`.py`/URL(2) |
| `/webmcp/` (60 全量) | **9/60 (20/116, 15.0%)** | Phase 1250 摸底；余 `executeTool`/`toolchange` 挂起(18)、detached frame(5)、错误类型(4)、WebIDL2/Harness(3) |
| `/FileAPI/file/` (5 全量) | **5/5 (100.0%, 97/97, Phase 1595 `wpt_native_cli`)** | Phase 1595 `request_response_impl.cp` multipart CRLF/转义 + `wpt_native_runner.cp` `/echo-content.py` 本地路由（**+4/+46**） | **100% 满贯收官!** |
| `/svg/coordinate-systems/` (15 全量) | **8/15 (53.3%)** | Phase 1429 复测 `8/15 (8/15 subtests)`（`url(#pattern)` 未命中渐变返回透明） |
| `/uievents/click/` (7 全量) | **0/7 (0/7, 0.0%)** | Phase 1261 摸底；`testdriver` 点击/辅助键派发 |
| `/uievents/textInput/` (7 全量) | **0/7 (4/15, 0.0%)** | Phase 1261 摸底；`TextEvent` / `beforeinput` 输入事件 |
| `/fetch/origin/` (1 全量) | **1/1 (43/43, 100.0% 全绿)** | Phase 1421 补齐导航 `Origin` 区分、`redirect-and-stash.py` 与 iframe 表单 POST（**+1/+39**，已全过不再重测） |
| `/fetch/orb/` (5 全量) | **1/5 (58/75, 20.0%)** | Phase 1303 补齐 ORB `application/json`/`text/xml`/`application/xml` 拦截（**+7 子测**） |
| `/urlpattern/` (5 全量) | **2/5 (318/745, 42.7% subtests)** | Phase 1422 基于 `cap:url/pattern` 原生实装 `URLPattern` 类（**+2/+314**）；余 `baseURL` search/empty group 校验 |
| `/wasm/core/bulk-memory/` (8 全量) | **0/8 (454/8,134, 0.0%)** | Phase 1265 摸底；WASM `bulk-memory` 指令校验与越界陷阱 |
| `/close-watcher/` (3 全量) | **0/3 (0/3, 0.0%)** | Phase 1266 摸底；`CloseWatcher` 接口未定义 |
| `/mimesniff/` (1 全量) | **0/1 (530/1,898, 0.0%)** | Phase 1266 摸底；MIME 嗅探与脚本类型匹配 |
| `/html/semantics/forms/the-input-element/` (103 全量) | **88/103 (1,216/1,254, 85.4%)** | Phase 1244 补齐 `alpha`/`colorSpace`、`multiple` 变动重清洗 `email`、`cloneNode` 复制 `_indeterminate` 与 `DataTransfer.files` 缓存（**+3/+4**） |
| `/html/semantics/forms/form-submission-0/` (5 全量) | **5/5 (100.0%, 30/30, Phase 1595 `wpt_native_cli`)** | Phase 1595 `formdata_filereader_impl.cp` CESU-8 孤立代理项转 U+FFFD（`form-data-set-usv.html` 全绿） | **100% 满贯收官!** |
| `/selection/caret/` (7 全量) | **4/7 (12/31, 57.1%)** | Phase 1279 补 `action_sequence` `key` 动作（**+6 子测**）；余 `contenteditable` 方向键与 `after-designMode-off` reftest |
| `/css/css-shadow/` (前 150 项) | **41/150 (186/314, 27.3%)** | Phase 1156 摸底（共 207 项） |
| `/css/css-namespaces/` (24 全量) | **7/24 (6/23, 29.2%)** | Phase 1156 摸底；余 17 项为 XML 命名空间 reftest |
| `/css/css-anchor-position/` (82 全量) | **59/82 (2,864/10,274, 72.0%)** | Phase 1155 摸底；余 `anchor()`/`@position-try`/auto-inset 解析 |
| `/css/css-masking/` (179 全量) | **159/159 子目录实测 (100.0%, Phase 1589 `wpt_native_cli`)** | **6 子目录 100% 通关**：`clip/` **9/9**、`parsing/` **28/28**、`clip-rule/` **1/1**、`hit-test/` **5/5**、`mask-image/` **53/53**、`clip-path/` **61/61**；`animations/`: **`clip-composition` 72/72**、**`mask-no-interpolation` 42/42**、**`geometry-box` 144/144** | 余 `animations/` 等未纳入子目录复扫 |
| `/dom/ranges/` (36 全量) | **30/36 (43,401+/43,784, Phase 1472 单测实测)** | Phase 1472 `detachChildInternal` 同步清理 `_doctype`（**`Range-mutations-replaceChild` 60/60 全绿**，非 iframe 31 项全绿） | 5 项 iframe/async 测试 |
| `/html/semantics/document-metadata/` | **18/28 (37/48, 64.3%)** | `color-scheme` / `<link>` 非 OK 状态 |
| `/css/css-color/` (56 全量) | **36/56 (9,299/10,897, 85.3% 子测)** | `color-computed-*` 8 项提速中 |
| `/dom/events/` (129 全量) | **76/129 (629/872, 58.9%)** | `scrollend` / `testdriver` 手势 |
| `/css/css-grid/grid-items/` (173 全量) | **101/173 (242/400, 58.4%)** | 百分比 margin/padding / `min-width: auto` |
| `/css/css-lists/` (182 全量) | **103/182 (343/422, 56.6%)** | `reversed` / `display: contents` 计数器 |
| `/css/css-ruby/` (20 全量) | **11/20 (61/87, 55.0%)** | `ruby-position` / overhang / `<br clear=all>` |
| `/css/css-grid/placement/` (18 全量) | **9/18 (17/36, 50.0%)** | `grid-auto-flow` / 跨行定位 |
| `/css/css-grid/abspos/` (149 全量) | **134/149 (253/268, 89.9%)** | Phase 1144 提上限 `MAX_SHEET_RULES=512` + 32MB 线程栈（+2 文件 / +72 子测），余非直接后代 CB 等 15 项 |
| `/css/css-inline/` (16 全量) | **13/16 (135/138, 81.3%)** | 非 print 13/13 (100%)，仅余 3 项 print 用例 |
| `/css/css-grid/alignment/` (180 全量) | **82/180 (188/437, 45.6%)** | 网格项对齐 |
| `/shadow-dom/` (100 全量) | **64/100 (64.0%)** | Phase 1304 修复 `DocumentFragment.removeChild` `isConnected`、非 shadow `<template>` 递归与 `clonable` 浅克隆；`ShadowRoot-interface` **12/12**、`HTMLSlotElement-interface` **18/18**、`form-control-form-attribute` **3/3**、`getElementById-dynamic-001` **1/1**，`e*` **6/12**、`i*` **13/15**、`s*` **16/27** |
| `/html/dom/elements/` (195 全量) | **80/195 (1,006/1,735, 41.0%)** | Shadow DOM/`slot` 跨边界 `dir` 传播（`dir-shadow-01..22` 等）为主因 |
| `/css/css-grid/subgrid/` (99 全量) | **45/99 (66/120, 45.5%)** | 单轴 `subgrid` / `gap` 继承 |
| `/css/css-position/` (269 全量) | **120/269 (343/504, 44.6%)** | `sticky` / `abspos` 行内包含块 |
| `/css/css-values/` (224 非超时 + `vh-`) | **90/224 (40.2%) + `vh-` 12/12** | `calc-size` / `attr` / `minmax` |
| `/css/css-grid/grid-definition/` (41 全量) | **15/41 (242/405, 36.6%)** | `repeat(auto-fill/fit)` |
| `/webidl/ecmascript-binding/` | **15/41 (206/304, 36.6%)** | `document.all` `this` / `allow-resizable` |
| `/css/css-grid/layout-algorithm/` (33 全量) | **5/33 (47/108, 15.2%)** | `0fr` / `fr` 轨道算法 |
| `/css/css-nesting/` (45 全量) | **10/45 (49/134, 22.2%)** | `@scope`/`@supports` 嵌套条件、`implicit-nesting` 与 `CSSOM` 嵌套序列化 |

---

## 一、全局测试资产与预期基线总览

| 测试类别 | 资产路径 | 用例 / 文件规模 | 基线预期分布 (`*-expectations.json`) / 实测进度 | 当前验证方式 |
| :--- | :--- | :--- | :--- | :--- |
| **Unit 白盒原生单测** | `test/unit/**/*.cp` | **171** 个 `.cp` 测试文件 | **171 / 171 PASS (100%)**（Phase 1417 全量实测 16 大子目录：`cdp` 28、`dom` 24、`eval` 22、`css` 20、`net` 20、`layout` 17、`render` 13、`html` 9、`js` 5、`tty` 4、`integration` 3、`actor` 2、`ax`/`extract`/`protocol`/`storage` 各 1） | `cap test -m test/unit/<dir>/` |
| **E2E 黑盒端到端** | `test/e2e/*.e2e.test.ts` & `test/e2e/cp/` | **564** 套件（CP `batch74..75` **50/50 = 100.0% 全绿**） | **Phase 1520 全线通关**：**`batch74` 12/12 (100%)** + **`batch75` 38/38 (100%, `boa-interner-reclaim: module batches` 转绿)**，CP 直连 E2E 全部清零不再重测；原 `.ts` 台账 474/536 + 28 SKIP | `cap build -m -d` + `test_direct_cdp_e2e_batch74/75` |
| **WPT Web 平台测试** | `test/wpt/` | **11,795** 用例（已登记 **9,725**） | 旧基线 `PASS: 7,224`；全量刷新 `task-38759` 已跑 **60/133 批 (4,789 条)**：`PASS: 2,708`, `FAIL: 1,388`, `TIMEOUT: 691`, `ERROR: 2` | `wpt-batched.mjs -j 8 --update-expectations` |
| **Playwright 兼容测试** | `test/pw/` & `test/pw/cp/` | **123** 个 spec（CP 并发 `batch1..16` + `pending` **556/556 = 100%**） | **绝大多数已全绿不再重测**：123 个 spec 中 100+ 项已 100% PASS，仅余 `page-click` (92/102)、`page-screenshot` (38/44)、`page-goto` (60/61)、`page-aria-snapshot-ai` (30/36)、`page-event-request` (9/13) 等 ~20 余条尾项 | `pw-run.mjs` / `cap test` |
| **Puppeteer 兼容测试** | `test/pptr/cp/` (`suite_a..suite_j`) | **10** 大套件（**303** 条） | **303 / 303 PASS (100% 全绿，已全过不再重测)**（`suite_a` 44/44、`suite_b` 4/4、`suite_c` 34/34、`suite_d` 29/29、`suite_e` 41/41、`suite_f` 22/22、`suite_g` 11/11、`suite_h` 44/44、`suite_i` 38/38、`suite_j` 36/36） | `cap test` (已全过) |
| **Panda 黑盒测试集** | `test/panda/`（`.gitignore` 本地） | **517** 项有效页面自测（全量 671 项） | **Phase 971 (CP 8线程并发)**：`PASS: 252`, `FAIL: 175`, `TIMEOUT: 90` (`tmp/panda_cp_res4.json`, `93.6s`, Runner `VmHWM 22.5MB`, 由 `249→252`, 净增 +3，0 回归) | `panda_runner.cp -j 8` |

---

## 二、WPT CSS 各模块实测结果与待推进计划

### 2.1 已达成 100% 全绿的 WPT 子目录 / 专题

| 模块 / 目录 | 实测结果 | 关键修复里程碑 |
| :--- | :--- | :--- |
| `/css/css-text-decor/` | **41/41 PASS (100%)** | Phase 569 |
| `/css/css-text/parsing/` | **86/86 PASS (100%)** | Phase 587（收紧 21 项基线） |
| `/css/css-multicol/` | **32/32 PASS (100%)** | Phase 584 |
| `/css/css-flexbox/getcomputedstyle/` | **74/74 PASS (100%)** | Phase 580 |
| `/css/css-flexbox/parsing/` | **27/27 PASS (100%)** | Phase 580 |
| `/css/css-flexbox/inheritance.html` | **PASS (20/20 subtests)** | Phase 588 摸底确认 |
| `/css/css-sizing/parsing/` | **19/19 PASS (145/145 subtests, 100%)** | Phase 603 摸底确认 |
| `/css/css-tables/parsing/` | **15/15 PASS (37/37 subtests, 100%)** | Phase 595 摸底确认 |
| `/css/css-tables/inheritance.html` | **PASS (10/10 subtests)** | Phase 570 |
| `/css/css-align/parsing/` | **50/50 PASS (100%)** | 历史基线确认 |
| `/css/css-animations/parsing/` | **35/35 PASS (100%)** | Phase 576（含 `animation-computed` 15/15 Phase 610） |
| `/css/css-transitions/parsing/` | **14/14 PASS (100%)** | 历史基线 + Phase 612–613 |
| `/css/css-box/parsing/` | **29/29 PASS (100%)** | 历史基线确认 |
| `/css/css-logical/parsing/` | **54/54 PASS (100%)** | 历史基线确认 |
| `/css/css-position/parsing/` | **22/22 PASS (100%)** | 历史基线确认 |
| `/css/css-position/inheritance.html` | **PASS (12/12 subtests)** | Phase 590 摸底确认 |
| `/css/css-break/parsing/` | **18/18 PASS (100%)** | Phase 572 |
| `/css/selectors/parsing/` | **16/16 PASS (100%)** | 历史基线确认 |
| `/css/css-ruby/parsing/` & `inheritance` | **8/8 PASS + inheritance PASS** | Phase 586 |
| `/css/css-scroll-snap/` | **8/8 PASS (100%)** | 历史基线确认 |
| `/css/css-rhythm/parsing/` | **5/5 PASS (100%)** | 历史基线确认 |
| `/css/css-contain/parsing/` & `inheritance` | **4/4 PASS + inheritance PASS** | Phase 590 确认 |
| `/css/css-content/parsing/` | **4/4 PASS (100%)** | 历史基线确认 |
| `/css/css-will-change/` | **3/3 PASS (100%)** | 历史基线确认 |
| `/css/css-overscroll-behavior/` | **2/2 PASS (100%)** | Phase 575 |
| `/css/css-grid/inheritance.html` | **PASS (20/20 subtests)** | Phase 588 |
| `/css/css-animations/inheritance.html` | **PASS (16/16 subtests)** | Phase 589 |
| `/css/css-transitions/inheritance.html` | **PASS (8/8 subtests)** | Phase 589 |
| `/css/css-lists/inheritance.html` | **PASS (10/10 subtests)** | Phase 592 |
| `/css/css-writing-modes/inheritance.html` | **PASS (10/10 subtests)** | Phase 594（收紧基线） |
| `/css/css-color/inheritance.html` | **PASS (4/4 subtests)** | Phase 589 摸底确认 |

---

### 2.2 全量摸底模块结果与后续修复计划

| WPT 模块 / 过滤前缀 | 最近摸底统计 | 本轮新增已修复 (Phase 588–615) | 后续优先修复计划 |
| :--- | :--- | :--- | :--- |
| `/css/css-transitions/` | **20/20 PASS (100%)**, 0 FAIL, 0 TIMEOUT (215/215 subtests, Phase 1437 `wpt_native_cli`) | `all-interpolates-same-as-explicit-property` (`125%`) 转绿，已全过不再重测 | — |
| `/css/css-animations/` | **58/58 PASS (100.0%, 435/435 subtests, Phase 1593 `wpt_native_cli`)** | Phase 1593 复扫 `WPT_THREADS=1` **58/58 全绿 (11.9s)** | **100% 满贯收官!** |
| `/css/css-sizing/` | **32/32 PASS (100%)**, 0 FAIL, 0 TIMEOUT (331/331 subtests, Phase 1419 `wpt_native_cli`) | `intrinsic-percent-replaced-{028,033}` 全绿 | — |
| `/css/css-tables/` | **18/18 PASS (100%)**, 0 FAIL, 0 TIMEOUT (56/56 subtests, Phase 1432 `wpt_native_cli`) | `table-row-group-color-inheritance-001` 转绿，已全过不再重测 | — |
| `/css/css-box/` | **33/33 PASS (100%)**, 0 FAIL, 0 TIMEOUT (284/284 subtests, Phase 1419 `wpt_native_cli`) | `width-invalid.html` (13/13) 全绿 | — |
| `/css/css-ui/parsing/` | **36/39 PASS**, 3 FAIL, 0 TIMEOUT (340/358 subtests, Phase 1432 `wpt_native_cli`) | `cursor-computed` 渐变放行（+1 子测） | 3 项 WPT 上游拼写/遗留 `invert`/`outline-color` 隔离 |
| `/css/css-images/parsing/` | **24/24 PASS (2,823/2,823 subtests, 100.0%, Phase 1590)** | `isValidGradientFull` + `normalizeGradientFn` 全绿 | **100% 满贯收官!** |
| `/css/css-transforms/parsing/` | **28/28 PASS (100%)**, 0 FAIL, 0 TIMEOUT (392/392 subtests, Phase 1426 `wpt_native_cli`) | `scale-parsing-valid` (`normScaleTokens`) 转绿，已全过不再重测 | — |
| `/css/css-break/` | **164/209 PASS**, 45 FAIL, 0 TIMEOUT (Phase 1418 `wpt_native_cli`) | `parsing/` 18/18 全绿 | 45 项 print/fragmentation reftest |
| `/css/css-contain/` | **69/69 PASS (100%)**, 0 FAIL, 0 TIMEOUT (78/78 subtests, Phase 1419 `wpt_native_cli`) | `contain-paint-049` & `content-visibility-hidden-*` 全绿 | — |
| `/css/css-overflow/parsing/` | **32/32 PASS (100%)**, 0 FAIL, 0 TIMEOUT (356/356 subtests, Phase 1426 `wpt_native_cli`) | `scroll-buttons-{valid,invalid}` 转绿，已全过不再重测 | — |
| `/css/css-backgrounds/parsing/` | **74/74 PASS (100%)**, 0 FAIL, 0 TIMEOUT (916/916 subtests, Phase 1433 `wpt_native_cli`) | `border-image-outset-computed` (`sign(2cqw - 10px)`) 转绿，已全过不再重测 | — |
| `/css/css-shapes/parsing/` | **13/13 PASS (100%)**, 0 FAIL, 0 TIMEOUT (121/121 subtests, Phase 1427 `wpt_native_cli`) | `shape-outside-computed` (`sign(1em - 1px)`) 转绿，已全过不再重测 | — |
| `/css/css-masking/parsing/` | **28/28 PASS (100%)**, 0 FAIL, 0 TIMEOUT (474/474 subtests, Phase 1428 `wpt_native_cli`) | `mask-image-computed` 转绿，已全过不再重测 | — |
| `/css/selectors/` | **45/67 PASS** (`dir-*` **20/23, 67/70 subtests**, Phase 1424) | `dir-selector-querySelector` (`:dir()` 语法校验) 转绿 | `dir-style-{01a,01b,04}` (reftest) |
| `/css/css-cascade/` | **90/90 PASS (100%)**, 0 FAIL, 0 TIMEOUT (Phase 1538 `wpt_native_cli`) | Phase 1538 **`all-prop-revert-layer` (323/323, 21.4s)** & **`all-prop-001` (1/1, 70ms)** 双全绿（`window_css_gcs_impl` 补齐 9 项 SVG 初始值 + `ulimit -s 65536`），**全目录 90/90 (100%) 通关不再重测** | — |
| `/css/css-flexbox/` | **261/261 PASS (100%)**, 0 FAIL, 0 TIMEOUT (689/689 subtests, Phase 1478 `wpt_native_cli`) | `inline-flexbox-vertical-rl-image-flexitem-crash-print` (**1/1** `content: url(...)` + GIF 解码全绿)，**全目录 261/261 (100%) 通关不再重测** | — |
| `/css/css-position/` | **108/269 PASS**, 161 FAIL, 0 TIMEOUT (320/504 subtests, Phase 1418 `wpt_native_cli`) | `parsing/` 22/22, `inheritance` 12/12 | `sticky/*`、`static-position/*`、`multicol/*` |
| `/css/css-fonts/parsing/` | **82/82 PASS (100%)**, 0 FAIL, 0 TIMEOUT (1,569/1,569 subtests, Phase 1446 `wpt_native_cli`) | `font-valid` (`caption`/`icon`) 转绿 (+1/+6)，已全过不再重测 | — |
| `/css/css-syntax/` | **23/24 PASS (引擎 100%, 232/233 subtests, Phase 1591 `wpt_native_cli`)** | `input-preprocessing` (`\ud800`->`\ufffd`) 与 `charset/*` 7 项全部转绿 | `non-ascii-codepoints` (上游 WPT L73-74 缺逗号笔误) |
| `/css/css-variables/` | **222/224 PASS (99.1%)**, 2 FAIL, 0 TIMEOUT (Phase 1576 `wpt_native_cli`) | Phase 1576 `variable-presentation-attribute` **35→37/48 (+2, 累计 +6!)**（`baseline-shift` & `color-interpolation-filters` 转绿）；Phase 1574 `#box1..3`/`#test4` 全绿 | `variable-presentation-attribute` (37/48)、`test_variable_legal_values` (19/23) |
| `/css/css-conditional/` | **135/135 PASS (100%!)** (Phase 1570 `wpt_native_cli`, **`at-*` 67/67 = 100%**、`js/` **1/1**、`container-queries/` **67/67 = 100%**) | Phase 1570 **`multiple-conditions-001` (1/1, 93ms)** 全绿通关（`wpt_native_runner.cp` 修复顶层注释节点 `doc.root_element` 收集）；全目录 **100% 通关不再重测！** | **0 项（100% 通关）** |
| `/css/css-color/` | **53/56 PASS (10,406+/10,897 subtests, Phase 1514 `wpt_native_cli`)** | Phase 1514 **`color-computed-rgb` 94/99 (+12)**；Phase 1513 **`color-computed-hsl` (3,753/3,753)** & **`color-computed-hwb` (56/56)** 双全绿 | `color-computed-color-mix-function` (868/956)、`color-computed-relative-color` (1,101/1,169)、`color-computed-rgb` (94/99) |
| `/css/css-display/` | **51/52 PASS (非 `testdriver` 100% 全绿)** (Phase 1537 `wpt_native_cli`) | Phase 1537 **`display-contents-before-after-002` (1/1, 96ms)** & **`display-contents-whitespace-inside-inline` (1/1, 69ms)** 双全绿；Phase 1524 `display-contents-inline-001` (1/1) | 仅余 `testdriver` 交互项 |
| `/css/css-lists/` | **129/182 PASS** (345/422 subtests, Phase 1564 `wpt_native_cli`) | Phase 1564 校准实测 **129/182** 并补齐 `::before`/`::after` `counter-reset`/`counter-set`（`counters-scope-001..004` 误差全面下降）；Phase 1563 `marker-quotes` & `marker-counter` 双全绿 | `counter-001..004`、`counter-set-001/002`、`counters-001..004` |
| `/css/css-multicol/` | **32/32 PASS (100%)**, 0 FAIL, 0 TIMEOUT (197/197 subtests, Phase 1441 `wpt_native_cli`) | `column-pseudo-valid` 链式伪元素转绿，已全过不再重测 | — |
| `/css/css-grid/parsing/` | **51/61 PASS (100% of ALL non-tentative!)**, 10 `.tentative`, 0 TIMEOUT (1,470+/1,598 subtests, Phase 1570 `wpt_native_cli`) | Phase 1570 **`grid-content-sized-columns-resolution` (42/42, 100%!)**（补齐 `min-content`/`max-content` `tr.intrinsic_limit`）；Phase 1569 按 span 分组四阶段分配 | 仅余 10 项 `.tentative` |
| `/css/css-values/minmax-` | **19/19 PASS (100%)**, 0 FAIL, 0 TIMEOUT (708/708 subtests, Phase 1465 `wpt_native_cli`) | `minmax-length-percent-serialize` 转绿 (+1/+2)，已全过不再重测 | — |
| `/css/css-values/round-` | **4/4 PASS (100%)**, 0 FAIL, 0 TIMEOUT (566/566 subtests, Phase 1447 `wpt_native_cli`) | `round-mod-rem-serialize` (`calc(NaN)`/`calc(±inf)` -> `matrix(0,...)`) 转绿 (+1/+3)，已全过不再重测 | — |
| `/css/css-logical/` | **58/58 PASS (100%)**, 0 FAIL, 0 TIMEOUT (635/635 subtests, Phase 1438 `wpt_native_cli`) | `border-{block,inline}-color-invalid` 拦截混用 `rgb()`，已全过不再重测 | — |
| `/css/css-values/hypot-` | **3/3 PASS (100%)**, 0 FAIL, 0 TIMEOUT (127/127 subtests, Phase 1477 `wpt_native_cli`) | `hypot-pow-sqrt-computed` **53/53** (`z-index: sqrt(sibling-index())`) 转绿，已全过不再重测 | — |
| `/css/css-values/signs-abs-computed` | **1/1 PASS (100%)**, 0 FAIL, 0 TIMEOUT (233/233 subtests, Phase 1475 `wpt_native_cli`) | `rotate` 数学函数保留元素 `font_size` 求值 (+2)，已全过不再重测 | — |
| `/css/css-text/tab-size/tab-size-inheritance-001` | **1/1 PASS (100%)**, 0 FAIL, 0 TIMEOUT (Phase 1468 `wpt_native_cli`) | 等宽字体度量与 IFC `.Baseline` 叶子文本 `descent` 对齐修复 | — |
| `/css/cssom-view/dom-element-scroll` | **1/1 PASS (100%)**, 0 FAIL, 0 TIMEOUT (4/4 subtests, Phase 1465 `wpt_native_cli`) | `overflow: visible` 无 scrolling box 时 `scrollTop`/`scrollLeft` 归零 | — |
| `/css/css-overscroll-behavior/` | **2/2 PASS (100%)**, 0 FAIL, 0 TIMEOUT (23/23 subtests, Phase 1437 `wpt_native_cli`) | 已全过不再重测 | — |
| `/css/css-values/urls/url-request-modifiers-font-face-parsing` | **1/1 PASS (100%)**, 0 FAIL, 0 TIMEOUT (8/8 subtests, Phase 1463 `wpt_native_cli`) | `@font-face` `src` 重复 modifier 校验转绿 | — |

---

## 三、E2E / Playwright / Puppeteer / Unit 测试计划

1. **E2E 冒烟与全量 (`test/e2e/`)**
   - **Smoke 门禁（每阶段必跑）**：`CAPSURF_BIN=./bin_dev/main python3 scripts/e2e_suite.py --smoke` — **3/3 suites, 6/6 tests PASS**（`alert-non-throwing`, `blank-page-document`, `smoke`）。
   - **全量计划**：392 个 `.e2e.test.ts` + `test/e2e/demo/`，在 WPT CSSOM/Selector/Layout 核心收敛后批量回归验收。

2. **Playwright / Puppeteer 兼容套件 (`test/pw/`, `test/pptr/`)**
   - **Playwright**：619 条记录（`358 FAIL`, `261 SKIP`），待 CDP Page/Frame/Input/Network/Evaluate 协议层专项攻坚。
   - **Puppeteer**：79 条记录（`53 FAIL`, `26 SKIP`），随 CDP 兼容层同步推进。

3. **CP 原生白盒单测 (`test/unit/`)**
   - **138** 个 `.cp` 白盒测试文件，保障 DOM Arena、CSS Parser/Cascade/Layout、HTML5 解析与 QuickJS 绑定核心无回归。

---

## 四、2026-11-26 实时审计与基线刷新进度快照

### 4.1 Puppeteer (`test/pptr/`) 分片实测台账（产物统一存于 [tmp/](file:///data/dev/capsurf/tmp)）

- **全量基线参考（10 个 spec，首轮 600s 上限）**：9 个落盘 spec 共 **221** 条：**PASS 82 / FAIL 70 / TIMEOUT 58 / SKIP 11**（`locator.test` 600s SIGKILL）。
- **Phase 937–939 修复后最新实测（`--no-retry`, `CAPSURF_BIN=./bin_dev/main`, 产物 `tmp/pptr*_*.json`）**：
  - `evaluation.test` (**Phase 966**): **42 PASS** / 5 FAIL / 0 TIMEOUT / 5 SKIP（`tmp/pptr966_evaluation.json`, 14 项 `FAIL→PASS`, 余 `RegEx` x2 / `symbols` / `circular` / `createImageBitmap`）
  - `jshandle.test` (**Phase 966**): **24 PASS** / 1 FAIL / 0 TIMEOUT / 0 SKIP（`tmp/pptr966_jshandle2.json`, 5 项 `FAIL→PASS`, `circular objects` 已过, 仅余 `dates`）
  - `click.test` (**Phase 966 已全过不再重测**): **26 PASS** / 0 FAIL / 0 TIMEOUT / 4 SKIP (`tmp/pptr966_click2.json`, `deviceScaleFactor set` 已过)
  - `navigation.test` (**Phase 964**, 0 TIMEOUT): **48 PASS** / 5 FAIL / 0 TIMEOUT / 8 SKIP (`tmp/pptr964_navigation.test.json`, `disposeBrowserContext` 超时已清零)
  - `waittask.test` (**可执行项 57/57 全过不再重测**): **57 PASS** / 1 FAIL / 0 TIMEOUT / 4 SKIP（唯一 FAIL 为调用 `puppeteer.launch()` 找本地 Chrome；`task-893`）
  - `injected.test` (**已全过不再重测**): **8 PASS** / 0 FAIL (`tmp/pptr_injected.json`)
  - `queryselector.test` (**Phase 963 已全过不再重测**): **35 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pptr963_queryselector.test.json`, 由 `1→32→34→35`)
  - `elementhandle.test` (**Phase 966 已全过不再重测**): **48 PASS** / 0 FAIL / 0 TIMEOUT / 2 SKIP (`tmp/pptr966_eh2.json`, 5 项 `touch*` + 2 项 iframe `clickablePoint` 全过)
  - `elementhandle.test` (**Phase 944**): **41 PASS** / 0 FAIL / 7 TIMEOUT / 2 SKIP（由 `13→29→38→41`, `grid.html` 与 `clickablePoint` 通过, `tmp/pptr944_eh.json`）
  - `locator.test` (**Phase 963 已全过不再重测**): **60 PASS** / 0 FAIL / 0 TIMEOUT / 1 SKIP (`tmp/pptr963_locator.test.json`, 由 `0/SIGKILL→57→58→60/61`, `readonly color/range` 560ms 全过)
  - `queryhandler.test` (**已全过不再重测**, Phase 947): **36 PASS** / 0 FAIL / 0 TIMEOUT / 2 SKIP（由 `2→23→33→34→36`，两个 ARIA 超时全过，`tmp/pptr947_qh.json`）
  - `queryhandler.test`: `0→2 PASS` / 11 FAIL（待复测 `Phase 939`）
  - `locator.test`: 120s SIGKILL 未落盘（0 PASS / 7 failing）
- **批量待修根因（6 类，已由 `3cff8856` 定位源码行号，待本轮汇总后统一批量修复）**：
  1. `DOM.resolveNode: No node with given id found`（**54 处 FAIL**）：`document._nid = 0` 未映射非零 `backendNodeId` 哨兵（`src/cdp/dom.cp`, `src/js/dom_binding.cp`）。
  2. `Runtime.callFunctionOn` / `Target.disposeBrowserContext` 阻塞超时（**6 处** + 大量 15s Mocha 超时）：单线程同步等待 `promiseState == 0` 及 `appendChild` 触发布局失效。
  3. `RemoteObject` 序列化与 `subtype` 缺失（**6 处**）：`WeakMap`/`Window`/`Date`/`RegExp`/`Symbol` 及 `navigator.userAgent`。
  4. Bad SSL 报错文案（**2 处**）：`net::ERR_EMPTY_RESPONSE` 需映射为 `net::ERR_CERT_AUTHORITY_INVALID`。
  5. `deviceScaleFactor`（**1 处**）：`src/cdp/emulation.cp` 未同步更新 `window.devicePixelRatio`。

### 4.1.2 Puppeteer 纯 CP 10 套件并发全量实测（`test/pptr/cp/suite_a..suite_j`，Phase 1418–1419，基于 `bin/main`）

- **总体结果**：**303 / 303 PASS（100% 全绿，已全过不再重测）**：
  - `suite_a` (**已全过不再重测**): **44P/0F**（`injected` 8/8、`click` 20/20、`queryselector` 16/16）
  - `suite_b` (**已全过不再重测**): **4P/0F**（`queryhandler` 2/2、`elementhandle` 1/1、`locator` 1/1）
  - `suite_c` (**已全过不再重测**): **34P/0F**（`jshandle` 8/8、`navigation` 10/10、`waittask` 8/8、`frame` 8/8）
  - `suite_d` (**已全过不再重测**): **29P/0F**（`dialog` 5/5、`cookies` 8/8、`keyboard` 8/8、`mouse` 8/8）
  - `suite_e` (**已全过不再重测**): **41P/0F**（`accessibility` 10/10、`browser` 9/9、`input` 8/8、`emulation` 14/14）
  - `suite_f` (**已全过不再重测**): **22P/0F**（`browsercontext` 7/7、`browsercontext-cookies` 6/6、`console` 6/6、`connect` 3/3）
  - `suite_g` (**已全过不再重测**): **11P/0F**（`acceptInsecureCerts` 3/3、`defaultbrowsercontext` 3/3、`drag-and-drop` 3/3、`download` 2/2）
  - `suite_h` (**已全过不再重测**): **44P/0F**（`network` 10/10、`page` 14/14、`requestinterception` 10/10、`screenshot` 10/10）
  - `suite_i` (**已全过不再重测**): **38P/0F**（`autofill` 2/2、`coverage` 24/24、`ariaqueryhandler` 11/11、`idle_override` 1/1）
  - `suite_j` (**已全过不再重测**): **36P/0F**（`locator_fill_hover` 15/15、`locator_filter_wait` 6/6、`locator_scroll_misc` 5/5、`locator_click` 10/10）

### 4.1.1 CP 原生 Puppeteer 测试迁移与并发效率对比（`cap` vs `bun`，2026-11-28 实测）

- **迁移方式**：通过 `/data/dev/cp/cap/bin/cpc from --ts --test --no-deps` 生成初稿（76/76 解析成功），精炼为纯 CP 测试套件（`temp/pkg_test/pptr_cp/`）直接引用 `cap add puppeteer` (`25.19.0`) 驱动 `./bin_9947/main`（前置 `ulimit -s 65536`）。
- **已通过 Puppeteer 测试的 CP 实测结果 & 耗时对比**：
  - **`suite_a`**（`test_injected.cp` 8/8 + `test_click.cp` 20/20 + `test_queryselector.cp` 16/16 = **44/44 PASS**）：
    - `bun` 串行对照（`injected` 4s + `click` 32s + `queryselector` 53s[7P/2F]）：**89.1s**
    - `cap test --modular`（含增量编译 + 执行）：**17.31s**（**5.15x 加速**）
    - CP 单二进制串行（`bench_parallel.cp`）：**15.18s**（`injected` 0.93s, `click` 8.51s, `queryselector` 5.74s）
    - CP `std.Thread.spawn` 3 线程并发（`bench_parallel.cp`）：**8.45s**（较 CP 串行 **1.80x**，较 `bun` **10.5x 加速**）
  - **`suite_b`**（`test_queryhandler.cp` 2/2 + `test_elementhandle.cp` 1/1 + `test_locator.cp` 1/1 = **4/4 文件全 PASS**）：
    - `bun` 串行对照（`queryhandler` 23s + `elementhandle` 48s + `locator` 56s）：**127.2s**
    - `cap test --modular`（含增量编译 + 执行）：**7.75s**（**16.4x 加速**）
    - CP 单二进制串行（`bench_parallel.cp`）：**3.61s**（`QH` 0.95s, `EH` 1.33s, `LOC` 1.33s）
    - CP `std.Thread.spawn` 3 线程并发（`bench_parallel.cp`）：**1.58s**（较 CP 串行 **2.29x**，较 `bun` **80.6x 加速**）
  - **6 套件合计总对比**：
    - **`bun` 串行总耗时**：**216.3s**（3 分 36 秒）
    - **`cap test --modular`（6 文件含编译+运行）总耗时**：**25.06s**（较 `bun` 加快 **8.63x**）
    - **CP `std.Thread.spawn` 多线程并发纯运行耗时**：**10.03s**（`8.45s + 1.58s`，较 `bun` 加快 **21.6x**）

### 4.1.2 CP 原生 Playwright 测试迁移、并发效率与内存占用对比（`cap` vs `bun`，2026-11-28 实测）

- **测试集**（同机同二进制 `./bin_9947/main` + `ulimit -s 65536`）：4 个已全过套件（`page-check` 17/17、`page-focus` 7/7、`page-mouse` 15/15、`locator-misc-1` 13/13，共 **52/52 PASS**，`temp/pkg_test/pw_cp/`）。
- **速度与内存实测对比**：
  - **`bun`（`pw-run.mjs` 串行）**：总耗时 **54.51s**；Runner 自身峰值 RSS **451.5 MB**；整棵进程树峰值 RSS（1 Runner + 1 CapSurf）**783.0 MB**。
  - **CP `cap test --modular`（4 文件含编译+串行）**：总耗时 **24.84s**（较 `bun` 快 **2.19x**）。
  - **CP 单线程串行（`bench_pw_parallel.cp`）**：总耗时 **21.60s**（较 `bun` 快 **2.52x**）；Runner 自身峰值 RSS **9.0 MB**（省 **98.0%**）；整棵树峰值 RSS **428.7 MB**（降 **45.2%**）。
  - **CP `std.Thread.spawn` 4 线程并发**：纯运行耗时 **9.03s**（较 CP 串行快 **2.39x**，较 `bun` 快 **6.04x**；含首次编译 2.40s 为 11.43s，快 **4.77x**）；Runner 自身峰值 RSS **14.1 MB**（较 `bun` 省 **96.9%**）；整棵树峰值 RSS（同时并发 4 个 CapSurf 实例）**868.2 MB**。

### 4.1.3 四阶段 CP 多线程并发测试体系实测（2026-12-01）

- **Puppeteer CP 并发测试（`test/pptr/cp/`）**：
  - `suite_c/`（4 套件 4 线程并发）：`jshandle` **8/8**、`navigation` **10/10**、`waittask` **8/8**、`frame` **8/8**，**34/34 (100% PASS)**（并发 **3.29s**，`VmHWM 11.40 MB`）。
  - `suite_d/`（4 套件 4 线程并发）：`keyboard` **8/8**、`mouse` **8/8**（modifier keys 复测转绿）、`cookies` **8/8 (100%)**（`sameSite`/`expires` 修复复测转绿）、`dialog` **5/5 (100%)**（多 WS 连接复测转绿），**29/29 (100% PASS)**（并发 **3.61s**，`VmHWM 14.48–15.27 MB`）。
  - `suite_e/`（4 套件 4 线程并发，`test/pptr/cp/suite_e/`）：`accessibility` **10/10 (100%)**、`browser` **9/9 (100%)**、`input` **8/8 (100%)**、`emulation` **14/14 (100%)**（`emulation.cp` `setTimezoneOverride` 接入 `setenv`/`tzset` 复测转绿），**41/41 (100% PASS)**（并发 **3.81s**，`VmHWM 13.39 MB`）。
  - `suite_f/`（4 套件 4 线程并发）：`browsercontext` **7/7 (100%)**（`permission_store.cp` + `Browser.grantPermissions`/`resetPermissions` + `navigator.permissions.query` 转绿）、`browsercontext-cookies` **6/6 (100%)**、`console` **6/6 (100%)**、`connect` **3/3 (100%)**，**22/22 (100% PASS)**（并发 **2.75s**，`VmHWM 16.17 MB`）。
  - `suite_g/`（4 套件 4 线程并发）：`acceptInsecureCerts` **3/3**、`download` **2/2**、`defaultbrowsercontext` **3/3 (100%)**（含空格 Cookie 转绿 +2）、`drag-and-drop` **3/3 (100%)**（鼠标位置同步修复复测转绿 +2），**11/11 (100% PASS)**（并发 **1.79s**，`VmHWM 15.19 MB`）。
  - `suite_h/`（4 套件 4 线程并发）：`screenshot` **10/10 (100%)**、`requestinterception` **10/10 (100%)**（`Fetch.authRequired`/`continueWithAuth` 转绿）、`network` **10/10 (100%)**、`page` **14/14 (100%)**（`cp_agy` `removeExposedFunction` 删除 `globalThis[name]` 复测转绿），**44/44 (100% PASS)**（并发 **4.89s**，`VmHWM 37.1 MB`）。
  - `suite_i/`（4 套件 4 线程并发）：`ariaqueryhandler` **11/11 (100%)**、`coverage` **24/24 (100%)**（`session.cp` `onBeforeNavigate` 清空 `profiler_state` 使 #12 转绿，PPTR 全 8 大套件达成 100% PASS）、`autofill` **2/2 (100%)**、`idle_override` **1/1 (100%)**，**38/38 (100% PASS)**（并发 **9.00s**，`VmHWM 49.0 MB`）。
  - `suite_j/`（`locator.test.ts` 4 套件 4 线程并发）：`locator_click` **10/10 (100%)**（`dom.cp` 虚拟子帧 `nodeId >= 1000000` + `queryJsObjectRect` + `cp_agy` `PuppeteerLocator.initInFrame` 转绿）、`locator_fill_hover` **15/15 (100%)**、`locator_filter_wait` **6/6 (100%)**、`locator_scroll_misc` **5/5 (100%)**，**36/36 (100% PASS)**（并发 **7.36s**，`VmHWM 34.31 MB`）。
- **Stage 1（Playwright CP 并发测试，`test/pw/cp/`）**：
  - `pending/`（4 套件并发）：`extra_headers` **4/4 (100%)**、`page_basic` **7/7 (100%)**、`screenshot` **5/5 (100%)**（切换 `bin_dev/main` 载入 `webp_vp8.cp` 有损编码转绿）、`click` **3/3 (100%)**，**19/19 (100% PASS)**（并发 **4.85s**，`VmHWM 31.50 MB`）。
  - `pending2/`（3 套件并发）：`aria_ai` **5/5**、`goto` **6/6**、`input_files` **4/4**，**15/15 全绿**（并发 **4.70s**，`VmHWM 13.8 MB`）。
  - `batch2/`（4 套件并发）：`keyboard` **7/7**、`fill` **9/9**、`wait_for_selector` **7/7**、`route` **5/5**，**28/28 全绿**（并发 **8.30s**，`VmHWM 13.0 MB`）。
  - `batch3/`（4 套件并发）：`evaluate` **13/13**、`history` **6/6**、`dialog` **6/6**、`selectors_misc` **10/10 (100%)**（复测转绿），**35/35 (100% PASS)**（并发 **4.36s**，`VmHWM 11.5 MB`）。
  - `batch4/`（4 套件并发）：`net_req` **7/7 (100%)**（大小写匹配修复转绿）、`net_resp` **7/7 (100%)**（`Network.getResponseBody` 填充复测转绿）、`emulate_media` **6/6**、`add_tag` **6/6 (100%)**（复测转绿 +2），**26/26 (100% PASS)**（并发 **2.70s**，`VmHWM 31.02 MB`）。
  - `batch5/`（4 套件并发，`test/pw/cp/batch5/`）：`frame_hierarchy` **7/7**、`page_event_console` **6/6**、`page_localstorage` **7/7**、`frame_frame_element` **6/6 (100%)**（remove 后 frameDetached 转绿），**26/26 (100% PASS)**（并发 **4.96s**，`VmHWM 15.22 MB`）。
  - `batch6/`（4 套件并发，`test/pw/cp/batch6/`）：`page_dispatchevent` **9/9**、`page_listeners` **5/5**、`page_set_content` **10/10**、`page_select_option` **9/9**，**33/33 (100% PASS)**（并发 **9.14s**，`VmHWM 15.20 MB`）。
  - `batch7/`（4 套件并发，`test/pw/cp/batch7/`）：`page_navigation` **4/4**、`page_autowaiting_no_hang` **11/11 (100%)**（`window.navigation` `NavigateEvent` 拦截转绿）、`page_autowaiting_basic` **12/12 (100%)**（`cp_agy` `call_log` 导航日志转绿）、`page_strict` **10/10 (100%)**（`cp_agy` `WaitForOptions.strict` 双默认透传转绿），**37/37 (100% PASS)**（并发 **10.10s**，`VmHWM 30.93 MB`）。
  - `batch8/`（4 套件并发，`test/pw/cp/batch8/`）：`page_wait_for_function` **14/14 (100%)**、`page_wait_for_load_state` **9/9 (100%)**、`page_wait_for_url` **9/9 (100%)**、`page_wait_for_navigation` **8/8 (100%)**（`cp_agy` `ensurePageEventListeners` 订阅 `Page.navigatedWithinDocument` 复测转绿），**40/40 (100% PASS)**（并发 **7.69s**，`VmHWM 30.93 MB`）。
  - `batch9/`（4 套件并发，`test/pw/cp/batch9/`）：`page_event_load` **2/2**、`page_event_network` **4/4**、`page_expose_function` **6/6**、`page_event_pageerror` **7/7 (100%)**（`JS_SetHostPromiseRejectionTracker` 转绿），**19/19 (100% PASS)**（并发 **3.25s**，`VmHWM 15.20 MB`）。
  - `batch10/`（4 套件并发，`test/pw/cp/batch10/`）：`page_request_continue` **7/7 (100%)**、`page_request_fallback` **6/6 (100%)**、`page_request_fulfill` **7/7 (100%)**、`page_request_intercept` **6/6 (100%)**（`cp_agy` `Page.goto` `errorText` + 最终 URL 转绿），**26/26 (100% PASS)**（并发 **2.91s**，`VmHWM 31.10 MB`）。
  - `batch11/`（4 套件并发，`test/pw/cp/batch11/`）：`jshandle_as_element` **4/4**、`jshandle_evaluate` **2/2**、`jshandle_json_value` **3/3 (100%)**（`dom_binding.cp` 循环引用异常转绿）、`jshandle_properties` **7/7 (100%)**（`runtime.cp` `ownProperties` 原型链遍历转绿），**16/16 (100% PASS)**（并发 **1.30s**）。
  - `batch12/`（4 套件并发，`test/pw/cp/batch12/`）：`locator_click` **5/5 (100%)**、`locator_convenience` **22/22 (100%)**（修复 `free(text)` Use-After-Free 转绿）、`locator_evaluate` **5/5 (100%)**、`locator_is_visible` **8/8 (100%)**，**40/40 (100% PASS)**（并发 **9.44s**，`VmHWM 30.98 MB`）。
  - `batch13/`（4 套件并发，`test/pw/cp/batch13/`）：`elementhandle_bounding_box` **9/9 (100%)**、`elementhandle_click` **9/9 (100%)**、`elementhandle_convenience` **14/14 (100%)**（`cp_agy` `ElementHandle.toString` 转绿）、`elementhandle_misc` **10/10 (100%)**，**42/42 (100% PASS)**（并发 **80.33s**，`VmHWM 32.89 MB`）。
  - `batch14/`（4 套件并发，`test/pw/cp/batch14/`）：`expect_boolean` **20/20 (100%)**（toBeChecked: with role 复测转绿）、`expect_builtins` **9/9**、`expect_to_have_text` **10/10 (100%)**（并发实测全绿）、`expect_to_have_value` **4/4**，**43/43 (100% PASS)**（并发 **6.53s**，`VmHWM 11.39 MB`）。
  - `batch15/`（4 套件并发，`test/pw/cp/batch15/`）：`queryselector` **17/17 (100%)**、`selectors_css` **27/27 (100%)**、`selectors_text` **22/22 (100%)**（`cp_agy` `pw-has-text-chain` 移除抢先拦截转绿）、`wheel` **7/7 (100%)**，**73/73 (100% PASS)**（并发 **12.68s**，`VmHWM 31.73 MB`）。
  - `batch16/`（4 套件并发，`test/pw/cp/batch16/`）：`retarget` **11/11 (100%)**、`selectors_frame` **15/15 (100%)**、`selectors_get_by` **18/18 (100%)**、`selectors_role` **15/15 (100%)**（`cp_agy` `pw-retarget-role-force` + `test_retarget.cp` `shadowRoot` 穿透转绿），**59/59 (100% PASS)**（并发 **19.51s**，`VmHWM 29.51 MB`）。
  - `batch17/`（4 套件并发，`test/pw/cp/batch17/`）：`page_drag` **6/6 (100%)**、`page_filechooser` **6/6 (100%)**、`workers` **4/4 (100%)**（`pending_rt_events` + `pollWorkerCdpEvents` + `cp_agy` `Target.detachedFromTarget` 清空转绿）、`page_drop` **6/6 (100%)**，**22/22 (100% PASS)**（并发 **2.51s**，`VmHWM 31.31 MB`）。
  - `batch18/`（4 套件并发，`test/pw/cp/batch18/`）：`page_add_init_script` **11/11 (100%)**、`page_click_timeout_1` **2/2 (100%)**、`page_click_scroll` **11/11 (100%)**（`cp_agy` `Locator.resolveActionPoint` `force=true` 保留非零盒模型校验转绿）、`page_wait_for_request` **7/8**，**31/32 PASS (96.9%)**（并发 **16.24s**，`VmHWM 30.20 MB`）。
  - `batch19/`（4 套件并发，`test/pw/cp/batch19/`）：`page_click_timeout_2` **2/2**、`page_click_timeout_3` **3/3 (100%)**（hit-target 复测转绿 +2）、`page_click_timeout_4` **3/3 (100%)**（transition 与 fixed _reparseText 重入修复转绿 +2）、`page_wait_for_response` **6/6**，**14/14 (100% PASS)**（并发 **5.25s**，`VmHWM 15.23 MB`）。
  - `batch20/`（4 套件并发，`test/pw/cp/batch20/`）：`locator_misc_2` **16/16 (100%)**、`locator_query` **24/24 (100%)**（`cp_agy` `internal:role=[name="/.../i"]` 正则转绿）、`locator_list` **1/1 (100%)**、`locator_wait_for_function` **10/10 (100%)**（`cp_agy` strict mode + `AbortSignal` 转绿），**51/51 (100% PASS)**（并发 **41.95s**，`VmHWM 30.88 MB`）。
  - `batch21/`（4 套件并发，`test/pw/cp/batch21/`）：`page_add_locator_handler` **13/14**（#12 `onNoopCount` 超时验证转绿）、`page_evaluate_handle` **11/11 (100%)**、`page_aria_snapshot` **41/41 (100%)**、`page_evaluate_no_stall` **3/3 (100%)**，**68/69 PASS (98.6%)**（并发 **55.51s**，`VmHWM 30.27 MB`）。
  - `batch22/`（4 套件并发，`test/pw/cp/batch22/`）：`frame_evaluate` **9/9 (100%)**、`page_network_sizes` **12/12 (100%)**、`selectors_register` **6/6 (100%)**（`cp_agy` `isVisible` 原子性合并单次求值转绿）、`to_match_aria_snapshot` **15/15 (100%)**（`cp_agy` `RegExp` `\d` 转义转绿），**42/42 (100% PASS)**（并发 **7.52s**，`VmHWM 30.21 MB`）。
  - `batch23/`（4 套件并发，`test/pw/cp/batch23/`）：`expect_matcher_result` **4/4**、`expect_misc` **13/13**、`expect_timeout` **7/7**、`expect_to_have_accessible` **5/5**，**29/29 (100% PASS)**（并发 **6.05s**，`VmHWM 12.87 MB`）。
  - `batch24/`（`test/pw/cp/batch24/`）：`expect_with_snapshot` **14/14 (100%)**、`jshandle_to_string` **6/6 (100%)**、`interception` **13/14**（`target.cp` `Target.setAutoAttach` 同步 `getBrowserTargetRegistry().auto_attach` + `server.cp` 排空 `dedicated_workers.pollCdpEvents` 使 Worker Case 8/9 转绿，仅余 ServiceWorker GAP）、`matchers_misc` **2/2 (100%)**，**35/36 PASS (97.2%)**（并发 **31.65s**）。
  - `batch25/`（4 套件 4 线程并发，`test/pw/cp/batch25/`）：`elementhandle_eval_on_selector` **6/6 (100%)**、`elementhandle_press` **5/5 (100%)**（focus 重置选区复测转绿）、`elementhandle_query_selector` **7/7 (100%)**（xpath 复测转绿 +2）、`elementhandle_screenshot` **10/10 (100%)**（visible 复测转绿 +1），**28/28 (100% PASS)**（并发 **5.64s**，`VmHWM 14.28 MB`）。
  - `batch26/`（4 套件 4 线程并发，`test/pw/cp/batch26/`）：`elementhandle_scroll_into_view` **9/9 (100%)**（`cp_agy` `scrollIntoViewIfNeededWithTimeout` 祖先 `display:none` 遍历 + 用例 2/9 对齐转绿）、`elementhandle_select_text` **5/5 (100%)**、`elementhandle_type` **5/5 (100%)**、`elementhandle_wait_for_element_state` **12/12 (100%)**，**31/31 (100% PASS)**（并发 **8.12s**，`VmHWM 30.29 MB`）。
  - `batch27/`（4 套件 4 线程并发，`test/pw/cp/batch27/`）：`eval_on_selector_all` **9/9 (100%)**、`eval_on_selector` **26/26 (100%)**（`cp_agy` `$eval` 非严格模式转绿）、`locator_element_handle` **5/5 (100%)**、`locator_frame` **22/22 (100%)**，**62/62 (100% PASS)**（并发 **35.11s**，`VmHWM 29.48 MB`）。
  - `batch28/`（4 套件 4 线程并发，`test/pw/cp/batch28/`）：`page_add_init_script_callback` **6/6 (100%)**、`page_add_script_tag` **9/9 (100%)**（ESM + CSP 复测转绿 +3）、`page_add_style_tag` **7/7 (100%)**（CSP 复测转绿 +1）、`page_click_during_navigation` **1/1 (100%)**，**23/23 (100% PASS)**（并发 **9.57s**，`VmHWM 13.77 MB`）。
  - `batch29/`（4 套件 4 线程并发，`test/pw/cp/batch29/`）：`page_click_react` **3/3 (100%)**（`cp_agy` `Page.close()` 发送 `handleJavaScriptDialog` + `Target.closeTarget` 解除弹窗死锁转绿）、`page_click` **34/34 (100%)**、`page_evaluate_callback` **15/15 (100%)**、`page_event_request` **10/10 (100%)**，**62/62 (100% PASS)**（并发 **25.37s**）。
  - `batch30/`（4 套件 4 线程并发，`test/pw/cp/batch30/`）：`page_network_idle` **9/9 (100%)**、`page_wait_for_selector_1` **12/12 (100%)**、`page_wait_for_selector_2` **19/19 (100%)**、`page_aria_snapshot_ai` **10/10 (100%)**，**50/50 (100% PASS)**（并发 **11.49s**，`VmHWM 15.59 MB`）。
- **Stage 2（Panda CP 8 线程运行器，`temp/pkg_test/panda_cp/panda_runner.cp`）**：
  - 全量 517 项：`245 PASS / 181 FAIL / 91 TIMEOUT`（`tmp/panda_cp_res2.json`，`93.6s`，`VmHWM 20.2 MB`）。
- **Stage 3（E2E CP 多线程并发，`test/e2e/cp/`）**：
  - `bench_e2e_parallel.cp`（6 套件 6 线程并发，19 用例）：`navigation` **5/5**、`frame` **4/4**、`cdp_box_scroll` **2/2**、`storage_cookies` **4/4**、`worker` **2/2**、`pdf_screenshot` **2/2**，**19/19 (100% PASS)**（并发 **3.0s**）。
  - `batch2/`（4 套件 4 线程并发，`test/e2e/cp/batch2/`）：`dom_rect` **2/2**、`cssom_cascade` **1/1**、`mouse_input` **4/4**（`input.cp`/`dispatch.cp` 缺省 `buttons` 拖拽合并与 `movementX`/`movementY` 追踪复测转绿）、`attributes_namednodemap` **1/1**，**8/8 (100% PASS)**（并发 **2.24s**，`VmHWM 27.96 MB`）。
  - `batch3/`（4 套件 4 线程并发，`test/e2e/cp/batch3/`）：`dialog_methods` **1/1**、`fetch_init_headers` **2/2**、`shadow_dom` **2/2**、`xpath` **4/4**，**9/9 (100% PASS)**（并发 **2.66s**，`VmHWM 10.67 MB`）。
  - `batch4/`（4 套件 4 线程并发，`test/e2e/cp/batch4/`）：`e2e_shadow_dom` **2/2**、`e2e_xpath` **9/9**、`e2e_canvas_context_interface` **1/1**、`e2e_css_supports_condition` **2/2**，**14/14 (100% PASS)**（并发 **3.77s**，`VmHWM 11.77 MB`）。
  - `batch5/`（4 套件 4 线程并发，`test/e2e/cp/batch5/`）：`range_contextual_fragment` **1/1**、`event_target_listeners` **1/1**、`form_controls_named_item` **1/1**（`RadioNodeList` Proxy `set` trap 复测转绿）、`mutation_observer` **2/2**（复测转绿），**5/5 (100% PASS)**（并发 **1.01s**，`VmHWM 26.27 MB`）。
  - `batch6/`（4 套件 4 线程并发，`test/e2e/cp/batch6/`）：`dom_parser_dataset` **1/1**、`template_content_parse` **1/1**、`svg_shape_client_rect` **1/1**、`computed_custom_property` **1/1**（复测转绿），**4/4 (100% PASS)**（并发 **1.10s**，`VmHWM 10.70 MB`）。
  - `batch7/`（4 套件 4 线程并发，`test/e2e/cp/batch7/`）：`check_visibility` **1/1**、`cssom_insert_rule_cascade` **1/1**、`dommatrix_transform_string` **2/2**（复测转绿）、`document_node_members` **1/1**（复测转绿），**5/5 (100% PASS)**（并发 **15.97s**，`VmHWM 10.73 MB`）。
  - `batch8/`（4 套件 4 线程并发，`test/e2e/cp/batch8/`）：`invalid_selector_throws` **2/2**、`pseudo_computed_style` **1/1**、`blob_mime_type` **2/2**、`form_data_blob_entries` **1/1**，**6/6 (100% PASS)**（并发 **1.23s**，`VmHWM 10.70 MB`）。
  - `batch9/`（4 套件 4 线程并发，`test/e2e/cp/batch9/`）：`domexception_binding_shape` **2/2**、`constraint_validity` **2/2**、`children_options_sameobject` **1/1**、`document_collections` **2/2**（`selector.js` `findInSubtree` 跳过 `doctype` 直取 `documentElement` 复测转绿），**7/7 (100% PASS)**（并发 **1.44s**，`VmHWM 28.04 MB`）。
  - `batch10/`（4 套件 4 线程并发，`test/e2e/cp/batch10/`）：`computed_style_used_values` **9/9 (100%)**（live `CSSStyleDeclaration` 读取时序对齐复测转绿）、`checkbox_remove_attribute_ns` **1/1**、`computed_style_cache` **2/2**、`collection_named_shadowing` **1/1**（`_optionsOwnerMap` 迁入 `WeakMap` 及原型防遮蔽复测转绿），**13/13 (100% PASS)**（并发 **3.87s**，`VmHWM 27.90 MB`）。
  - `batch11/`（4 套件 4 线程并发，`test/e2e/cp/batch11/`）：`cssom_rule_interfaces` **2/2**（复测转绿）、`style_declaration_object_members` **3/3**、`dom_attribute_namespace_wire` **4/4**、`offset_geometry` **1/1**，**10/10 (100% PASS)**（并发 **2.70s**，`VmHWM 10.65 MB`）。
  - `batch12/`（4 套件 4 线程并发，`test/e2e/cp/batch12/`）：`style_declaration_object_members` **3/3**、`document_title_svg` **2/2**、`custom_element_attributes` **1/1**、`computed_transform_matrix` **2/2**（复测转绿），**8/8 (100% PASS)**（并发 **2.05s**，`VmHWM 10.72 MB`）。
  - `batch13/`（4 套件 4 线程并发，`test/e2e/cp/batch13/`）：`html_element_chain` **1/1**、`domparser_fragment_remove_child` **1/1**、`flex_wrap_stretch_fit` **2/2**、`element_own_properties` **1/1**（复测转绿），**5/5 (100% PASS)**（并发 **1.47s**，`VmHWM 10.95 MB`）。
  - `batch14/`（4 套件 4 线程并发，`test/e2e/cp/batch14/`）：`window_constructors` **1/1**、`static_node_list_item` **1/1**、`stale_node_matches` **2/2**、`classic_regex_globals` **3/3**，**7/7 (100% PASS)**（并发 **1.80s**，`VmHWM 10.69 MB`）。
  - `batch15/`（4 套件 4 线程并发，`test/e2e/cp/batch15/`）：`computed_style_reads` **2/2**（`single-property-matches-full` 复测转绿）、`custom_element_import_node` **1/1**、`inner_text_getter` **1/1**（`<pre>` UA white-space 转绿）、`event_own_properties` **1/1**（`KeyboardEvent.keyCode` 转绿），**5/5 (100% PASS)**（并发 **41.71s**，`VmHWM 25.88 MB`）。
  - `batch16/`（4 套件 4 线程并发，`test/e2e/cp/batch16/`）：`attr_type_url` **1/1**、`anchor_invalid_url_protocol` **1/1**、`svg_animated_string` **1/1**、`no_set_immediate` **1/1**，**4/4 (100% PASS)**（并发 **1.12s**，`VmHWM 11.47 MB`）。
  - `batch17/`（4 套件 4 线程并发，`test/e2e/cp/batch17/`）：`raw_text_inner_html` **1/1**、`svg_attribute_case` **1/1**、`options_collection_interface` **1/1**、`prefixed_attribute_writes` **2/2**，**5/5 (100% PASS)**（并发 **1.25s**，`VmHWM 10.71 MB`）。
  - `batch18/`（4 套件 4 线程并发，`test/e2e/cp/batch18/`）：`document_legacy_members` **1/1**、`options_collection_interface` **1/1**、`raw_text_inner_html` **1/1**、`element_measurement` **5/5**，**8/8 PASS**（并发 **11.38s**，`VmHWM 27.88 MB`）。
  - `batch19/`（4 套件 4 线程并发，`test/e2e/cp/batch19/`）：`abspos_escapes_overflow_clip` **1/1**、`accept_encoding` **3/3**、`accessibility` **7/7**、`accessibility_live_select` **2/2**，**13/13 (100% PASS)**（并发 **3.99s**，`VmHWM 18.84 MB`）。
  - `batch20/`（4 套件 4 线程并发，`test/e2e/cp/batch20/`）：`ancestor_dir_lang_restyle` **2/2**、`anchor_positioning_parsing` **1/1**、`anonymous_block_style_flush` **1/1**、`asset_import_stub` **1/1**，**5/5 (100% PASS)**（并发 **1.71s**，`VmHWM 22.64 MB`）。
  - `batch21/`（4 套件 4 线程并发，`test/e2e/cp/batch21/`）：`attributes_live_namednodemap` **1/1**（复测转绿）、`author_webfont` **2/2**、`author_webfont_custody` **1/1**、`awaited_eval_message_channel` **3/3**，**7/7 (100% PASS)**（并发 **3.50s**，`VmHWM 28.74 MB`）。
  - `batch22/`（4 套件 4 线程并发，`test/e2e/cp/batch22/`）：`awaited_eval_no_deadline` **2/2**、`background_reopen_lifecycle` **2/2**（复测转绿）、`bg_image_capture` **1/1**、`blank_page_fetch` **1/1**，**6/6 (100% PASS)**（并发 **23.43s**，`VmHWM 13.66 MB`）。
  - `batch23/`（4 套件 4 线程并发，`test/e2e/cp/batch23/`）：`blank_page_document` **3/3**、`boa_accessor_descriptor` **1/1**、`boa_bridged_intrinsic_proto` **0/2**、`boa_bridge_fidelity` **2/2**，**6/8 PASS (75.0%)**（并发 **1.41s**，`VmHWM 11.37 MB`）。
  - `batch24/`（4 套件 4 线程并发，`test/e2e/cp/batch24/`）：`boa_call_receiver` **1/1**、`boa_code_stats` **0/1**、`boa_contextual_class_name` **1/1**、`boa_ctx_reentry` **0/6**（依赖 V8+Boa `Kitesurf.getMemoryStats` 内部指标），**2/9 PASS**（并发 **2.93s**，`VmHWM 10.69 MB`）。
  - `batch25/`（4 套件 4 线程并发，`test/e2e/cp/batch25/`）：`canvas_batch_sources` **2/2**、`canvas_detached_readback` **1/1**、`canvas_image_bytes` **7/7**、`canvas_image_data_bigint` **1/1**，**11/11 (100% PASS)**（并发 **10.10s**，`VmHWM 20.65 MB`）。
  - `batch26/`（4 套件 4 线程并发，`test/e2e/cp/batch26/`）：`canvas_natural_size` **1/1**、`canvas_raw_renderer` **1/1**、`canvas_text_upgrade` **1/1**、`caret_after_typing` **1/1**，**4/4 (100% PASS)**（并发 **2.62s**，`VmHWM 12.96 MB`）。
  - `batch27/`（4 套件 4 线程并发，`test/e2e/cp/batch27/`）：`cdp_envelope` **2/2**、`cdp_input_and_box_model` **4/4**、`cdp_scene_host` **3/3**（`scene_host.cp`/`server.cp` 打通 `/rbi/scene_host.wasm` 与 `/rbi/fonts/` ETag 复测转绿）、`cdp_scene_stream` **4/4**（`isAllowedWsUpgradePath` 与 JSON-RPC 错误约定复测转绿），**13/13 (100% PASS)**（并发 **3.57s**，`VmHWM 29.44 MB`）。
  - `batch28/`（4 套件 4 线程并发，`test/e2e/cp/batch28/`）：`cdp_scroll_into_view` **3/3**、`data_transfer_items_add` **1/1**、`cdp_upgrade_origin` **2/2**（复测转绿）、`dedicated_worker` **22/22**（`MAX_WORKER_SLOTS=1` 与 `window.js` `aw !== global` 修复复测转绿），**28/28 (100% PASS)**（并发 **9.24s**，`VmHWM 28.70 MB`）。
  - `batch29/`（4 套件 4 线程并发，`test/e2e/cp/batch29/`）：`detached_handler_identity` **1/1**、`detached_node_reclaim` **6/6**、`detached_owned_caches` **5/5**、`document_created_legacy_members` **1/1**（复测转绿 +1），**13/13 (100% PASS)**（并发 **63.87s**，`VmHWM 12.18 MB`）。
  - `batch30/`（4 套件 4 线程并发，`test/e2e/cp/batch30/`）：`document_referrer` **2/2**、`document_types` **4/4**、`engine_memory_accounting` **1/1**、`engine_routes` **17/17**，**24/24 (100% PASS)**（并发 **2.32s**，`VmHWM 12.90 MB`）。
  - `batch31/`（4 套件 4 线程并发，`test/e2e/cp/batch31/`）：`eval_across_navigation` **1/1**（复测转绿）、`eval_during_navigate` **4/4**、`evaluate_native_throw` **1/1**（`formatCdpException` 附带 `stack` 转绿）、`event_handler_idl` **3/3**（IIFE 避免 `var onclick` 冲突转绿），**9/9 (100% PASS)**（并发 **4.11s**，`VmHWM 29.20 MB`）。
  - `batch32/`（4 套件 4 线程并发，`test/e2e/cp/batch32/`）：`event_target_instance_listeners` **1/1**、`exec_command` **1/1**（移除 `copy` 支持转绿）、`expose_function` **4/4**（`removeBinding` 保留 no-op 函数转绿）、`fetch_cache_mode_cors` **2/2**，**8/8 (100% PASS)**（并发 **2.02s**，`VmHWM 27.97 MB`）。
  - `batch33/`（4 套件 4 线程并发，`test/e2e/cp/batch33/`）：`fetch_interception` **8/8**（对齐 `__capsurf_fetch_interceptor` 复测转绿）、`fetch_slot_order` **1/1**、`filereader_event_tasks` **2/2**、`fixed_position_scroll` **2/2**，**13/13 (100% PASS)**（并发 **14.00s**，`VmHWM 12.21 MB`）。
  - `batch34/`（4 套件 4 线程并发，`test/e2e/cp/batch34/`）：`fixed_position_viewport` **2/2**（复测转绿 +2）、`fixture_script_escaping` **1/1**、`flex_svg_intrinsic` **3/3**、`gateway_font_shaping` **2/2**，**8/8 (100% PASS)**（并发 **2.66s**，`VmHWM 11.61 MB`）。
  - `batch35/`（4 套件 4 线程并发，`test/e2e/cp/batch35/`）：`gradient_tile_count` **2/2**、`grid_abspos_static_position` **1/1**、`grid_auto_row_content_size` **1/1**、`header_intrinsic_tamper` **4/4**（`opaque sheet` 对齐 CSSOM `SecurityError` 复测转绿），**8/8 (100% PASS)**（并发 **4.00s**，`VmHWM 42.20 MB`）。
  - `batch36/`（4 套件 4 线程并发，`test/e2e/cp/batch36/`）：`hoisted_inline_rebreak` **1/1**、`hoisted_overflow_clip` **1/1**、`hostile_global_timers` **1/1**、`html_parser` **2/2**，**5/5 (100% PASS)**（并发 **1.92s**，`VmHWM 15.48 MB`）。
  - `batch37/`（4 套件 4 线程并发，`test/e2e/cp/batch37/`）：`idl_conformance` **1/1 (100%)**、`idl_interface_shape` **1/1**、`iframe_dom_reclaim` **2/2 (100%)**（`Page.getFrameTree` 补齐 `appendDetachedKnownFrames` 转绿）、`iframe_legacy_charset` **1/1**，**5/5 (100% PASS)**（并发 **12.19s**，`VmHWM 34.8 MB`）。
  - `batch38/`（4 套件 4 线程并发，`test/e2e/cp/batch38/`）：`iframe_load_order` **10/10**、`iframe_location_invalid_assignment` **2/2**、`iframe_location_relative` **1/1**、`iframe_referrer` **7/7**，**20/20 (100% PASS)**（并发 **6.55s**，`VmHWM 11.70 MB`）。
  - `batch39/`（4 套件 4 线程并发，`test/e2e/cp/batch39/`）：`iframe_samesite` **1/1**、`img_data_url_load` **1/1**、`img_dimensions` **1/1**、`iframe_srcdoc` **18/18**（并发实测全绿），**21/21 (100% PASS)**（并发 **12.41s**，`VmHWM 27.17 MB`）。
  - `batch40/`（4 套件 4 线程并发，`test/e2e/cp/batch40/`）：`img_src_change` **1/1**、`import_map` **3/3**（`importmap` 解析时先刷新前序 `<script type="module">` 队列转绿）、`incremental_shadow_insert` **1/1**、`inline_box_baseline_shift` **5/5**，**10/10 (100% PASS)**（并发 **2.30s**，`VmHWM 28.17 MB`）。
  - `batch41/`（4 套件 4 线程并发，`test/e2e/cp/batch41/`）：`inline_metrics_regressions` **33/33**、`inline_opacity` **1/1**、`inline_span_white_space` **1/1**、`inline_positioning_regressions` **7/7**（`session.cp` `captureSceneInternal` `StyleSheet.parseInto` 堆分配复测转绿），**42/42 (100% PASS)**（并发 **11.61s**，`VmHWM 69.39 MB`）。
  - `batch42/`（4 套件 4 线程并发，`test/e2e/cp/batch42/`）：`keyboard_scroll` **7/7**（UA `!important` 级联优先级修复复测转绿）、`kitesurf_page_ops` **3/3**、`label_activation_trust` **2/2**、`label_svg_content_activation` **1/1**，**13/13 (100% PASS)**（并发 **13.72s**，`VmHWM 54.63 MB`）。
  - `batch43/`（4 套件 4 线程并发，`test/e2e/cp/batch43/`）：`landing_page` **5/5**、`large_script_bundles` **2/2**、`late_timer_image_load` **1/1**、`layer_budget` **1/1**，**9/9 (100% PASS)**（并发 **6.04s**，`VmHWM 11.69 MB`）。
  - `batch44/`（4 套件 4 线程并发，`test/e2e/cp/batch44/`）：`layout_resolve_pollers` **3/3**、`lazy_coalesce` **1/1**、`lazy_load_event` **2/2**、`legacy_charset_sheet` **1/1**（复测转绿），**7/7 (100% PASS)**（并发 **7.63s**，`VmHWM 10.68 MB`）。
  - `batch45/`（4 套件 4 线程并发，`test/e2e/cp/batch45/`）：`legacy_charset_url_encoding` **9/9**（`mock_fixtures.cp` 新增 `/form-echo` 端点复测转绿）、`legacy_event_init` **1/1**（`initKeyboardEvent` 补齐 `s.key` 复测转绿）、`light_dark_color_scheme` **1/1**、`link_media_scope` **1/1**，**12/12 (100% PASS)**（并发 **3.69s**，`VmHWM 28.34 MB`）。
  - `batch46/`（4 套件 4 线程并发，`test/e2e/cp/batch46/`）：`link_onload_media` **2/2**（补全 `<link>` `onload` 触发转绿）、`loaded_worker_env` **1/1**、`load_event_propagation` **1/1**、`local_tracing` **5/5**，**9/9 (100% PASS)**（并发 **5.99s**，`VmHWM 11.43 MB`）。
  - `batch47/`（4 套件 4 线程并发，`test/e2e/cp/batch47/`）：`location_assign_navigates` **4/4**（复测转绿）、`media_text_tracks` **1/1**、`message_channel_task_queue` **1/1**、`modulepreload_integrity` **2/2**，**8/8 (100% PASS)**（并发 **19.71s**，`VmHWM 11.37 MB`）。
  - `batch48/`（4 套件 4 线程并发，`test/e2e/cp/batch48/`）：`module_query_variant` **1/1**、`module_registry` **1/1**、`mousedown_focus_default_action` **4/4**（`form-echo` POST 透传 + `pointerdown` `defaultPrevented` 抑制兼容鼠标事件转绿）、`mouse_input_fields` **4/4**（并发实测全绿），**10/10 (100% PASS)**（并发 **4.03s**，`VmHWM 27.87 MB`）。
  - `batch49/`（4 套件 4 线程并发，`test/e2e/cp/batch49/`）：`navigate_window_cookies` **2/2**、`navigate_window_frames` **1/1**、`navigation_fidelity` **4/4**、`navigator_send_beacon` **3/3**，**10/10 (100% PASS)**（并发 **2.98s**，`VmHWM 11.44 MB`）。
  - `batch50/`（4 套件 4 线程并发，`test/e2e/cp/batch50/`）：`navigator_user_agent_data` **3/3 (100%)**（对齐 `CapSurf/` 默认 UA 标识转绿）、`no_cors_opaque` **5/5**、`oopif_document_kind` **1/1**、`opaque_image_render` **6/6**，**15/15 (100% PASS)**（并发 **19.35s**）。
  - `batch51/`（4 套件 4 线程并发，`test/e2e/cp/batch51/`）：`opaque_sheet_text` **4/4**、`overflow_clip_one_axis` **1/1**、`oversize_body_streams` **1/1**、`oversize_document` **3/3**，**9/9 (100% PASS)**（并发 **2.26s**，`VmHWM 16.71 MB`）。
  - `batch52/`（4 套件 4 线程并发，`test/e2e/cp/batch52/`）：`page_frame_metadata` **2/2**（`ensureLayout` 堆分配 + tab target/OOPIF `frame.name` 修复复测转绿）、`page_get_layout_metrics` **4/4**（复测转绿 +1）、`page_module_registry` **5/5**、`page_wrapped_create_element` **2/2**，**13/13 (100% PASS)**（并发 **2.16s**，`VmHWM 28.68 MB`）。
  - `batch53/`（4 套件 4 线程并发，`test/e2e/cp/batch53/`）：`parser_script_lifecycle` **7/7**、`pdf_break_properties` **2/2**、`pdf_page_margins` **1/1**、`percent_margin_basis` **1/1**，**11/11 (100% PASS)**（并发 **2.87s**，`VmHWM 11.48 MB`）。
  - `batch54/`（4 套件 4 线程并发，`test/e2e/cp/batch54/`）：`performance_navigation_timing` **1/1**、`perf_resource_timing_buffer` **1/1**、`pixel_free_shaping_fonts` **1/1**、`placeholder_pseudo_style` **2/2**，**5/5 (100% PASS)**（并发 **3.62s**，`VmHWM 13.47 MB`）。
  - `batch55/`（4 套件 4 线程并发，`test/e2e/cp/batch55/`）：`positioned_root_hoist` **9/9**、`post_load_settle` **7/7**（移除 `drainJobs` 前过早 `break` 复测转绿）、`post_message_origin` **2/2**（复测转绿）、`raf_overrun_frame_gap` **1/1**（`batch55_helpers.cp` `setContent` 对齐 `Page.getFrameTree` 主帧 ID 复测转绿），**19/19 (100% PASS)**（并发 **5.83s**，`VmHWM 27.92 MB`）。
  - `batch56/`（4 套件 4 线程并发，`test/e2e/cp/batch56/`）：`raf_wrap_reentrancy` **1/1**、`reentrant_new_function_scope` **1/1**、`rehomed_fixed_paint_parent` **2/2**、`redirect_per_hop_gating` **14/14**（复测转绿），**18/18 (100% PASS)**（并发 **7.14s**，`VmHWM 14.00 MB`）。
  - `batch57/`（4 套件 4 线程并发，`test/e2e/cp/batch57/`）：`renderer_laziness` **4/4**（`launchInitialTarget` 转绿）、`render_resource_scope` **2/2**、`replaced_display_table` **1/1**、`same_document_origin` **2/2**（复测转绿 +2），**9/9 (100% PASS)**（并发 **17.76s**，`VmHWM 12.69 MB`）。
  - `batch58/`（4 套件 4 线程并发，`test/e2e/cp/batch58/`）：`scene_stream_idle_frames` **5/5**（`server.cp` `flushPendingWheelBatch` 改用 `resolveSessionForRequest` 转绿）、`scene_stream_partials` **1/1**、`screencast_partial_image` **1/1**（`pumpScreencastFrame` 遍历 `tab_sessions` 转绿）、`script_element_idl` **3/3**，**10/10 (100% PASS)**（并发 **22.55s**，`VmHWM 27.98 MB`）。
  - `batch59/`（4 套件 4 线程并发，`test/e2e/cp/batch59/`）：`script_font_dir` **1/1**、`script_gate` **20/20**（复测转绿）、`script_inserted_text_fonts` **1/1**、`script_navigation_tab` **2/2**，**24/24 (100% PASS)**（并发 **27.19s**，`VmHWM 12.10 MB`）。
  - `batch60/`（4 套件 4 线程并发，`test/e2e/cp/batch60/`）：`script_nomodule` **2/2**（复测转绿 +1）、`script_redirect_policy` **4/4 (100%)**（并发实测全绿）、`script_text` **1/1**、`scrollable_overflow_origin` **1/1**，**8/8 (100% PASS)**（并发 **3.91s**，`VmHWM 27.21 MB`）。
  - `batch61/`（4 套件 4 线程并发，`test/e2e/cp/batch61/`）：`sealed_outbound_identity` **4/4**、`select_default_submit` **3/3**、`session_deadlines` **3/3**、`session_outbound` **7/7**，**17/17 (100% PASS)**（并发 **5.60s**，`VmHWM 11.88 MB`）。
  - `batch62/`（4 套件 4 线程并发，`test/e2e/cp/batch62/`）：`size_container_abspos` **1/1**、`slow_document_headers` **3/3**、`source_dimensions` **1/1**、`source_script_pipeline` **7/7**（`batch62_helpers.cp` `appendUrlEncoded` 空格改为 `%20` 复测转绿），**12/12 (100% PASS)**（并发 **6.18s**，`VmHWM 28.00 MB`）。
  - `batch63/`（4 套件 4 线程并发，`test/e2e/cp/batch63/`）：`sticky_position` **5/5**、`style_churn_memory` **3/3 (100%)**（`computePageScriptBytes` 先调用 `sweepWrappersAndReclaimNodes` 回收 detached wrapper 转绿）、`text_content_memory` **4/4 (100%)**（同步 `Runtime.evaluate` 与空转 `pumpTimers` 不提前 `drainJobs()` 保留 `MutationObserver` 记录转绿）、`text_fill_color` **1/1**，**13/13 (100% PASS)**。
  - `batch64/`（4 套件 4 线程并发，`test/e2e/cp/batch64/`）：`text_setters` **1/1**、`theme_flip_repaint` **2/2**、`timer_wheel` **2/2**（复测转绿）、`timer_wheel_foreign_clear` **1/1**，**6/6 (100% PASS)**（并发 **2.25s**，`VmHWM 12.16 MB`）。
  - `batch65/`（4 套件 4 线程并发，`test/e2e/cp/batch65/`）：`tldraw_app_shell` **6/6**、`transition_reused_node_slot` **1/1**、`trusted_events` **1/1**、`trusted_fetch_intrinsic` **2/2**，**10/10 (100% PASS)**（并发 **3.36s**，`VmHWM 11.46 MB`）。
  - `batch66/`（4 套件 4 线程并发，`test/e2e/cp/batch66/`）：`trusted_fetch_metadata` **1/1**、`tty_nav_params_page_initiated` **1/1**、`tty_todomvc_controls` **1/1**、`tty_wheel_grid` **1/1**，**4/4 (100% PASS)**（并发 **2.78s**，`VmHWM 11.67 MB`）。
  - `batch67/`（4 套件 4 线程并发，`test/e2e/cp/batch67/`）：`web_bot_auth` **4/4**（RFC 9421 + Ed25519 签名与 `--wba-jwk` 接入复测转绿）、`webfont_link` **1/1**（`session.cp` `isOutboundUrlRejected` 等 9 个方法补齐 `*_` 消除栈溢出转绿）、`webkit_box_line_clamp` **1/1**、`webmcp` **12/12**（`target.cp`/`server.cp` 同目标多会话独立 `sessionId` 转绿），**18/18 (100% PASS)**（并发 **9.48s**，`VmHWM 27.91 MB`）。
  - `batch68/`（4 套件 4 线程并发，`test/e2e/cp/batch68/`）：`websocket_outbound` **2/2**、`white_space_pre_line` **1/1**、`window_global_scope` **6/6**（复测转绿）、`window_navigation` **1/1**，**10/10 (100% PASS)**（并发 **2.92s**，`VmHWM 10.66 MB`）。
  - `batch69/`（4 套件 4 线程并发，`test/e2e/cp/batch69/`）：`window_page_functions` **2/2**、`wpt_regression_debt` **2/2**、`writing_suggestions` **1/1**、`written_script_order` **7/7**，**12/12 (100% PASS)**（并发 **4.11s**，`VmHWM 11.74 MB`）。
  - `batch70/`（4 套件 4 线程并发，`test/e2e/cp/batch70/`）：`alert_non_throwing` **1/1**、`browser_close` **1/1**、`browser_context_iframe` **1/1**、`browser_context` **5/5**，**8/8 (100% PASS)**（并发 **4.43s**，`VmHWM 10.68 MB`）。
  - `batch71/`（4 套件 4 线程并发，`test/e2e/cp/batch71/`）：`button_descendant_submit` **3/3**、`clip_regions` **2/2**、`container_queries` **2/2**、`contenteditable_typing` **4/4**（复测转绿），**11/11 (100% PASS)**（并发 **3.20s**，`VmHWM 16.74 MB`）。
  - `batch72/`（4 套件 4 线程并发，`test/e2e/cp/batch72/`）：`context_lifecycle` **3/3**、`cookie_private_suffix` **1/1**、`cookie_redirect_domain` **2/2**、`cookie_samesite_redirect` **1/1**，**7/7 (100% PASS)**（并发 **3.04s**，`VmHWM 10.59 MB`）。
  - `batch73/`（4 套件 4 线程并发，`test/e2e/cp/batch73/`）：`corner_shape_paint` **4/4**、`corp_classic_script` **5/5**、`cors_bypass_matrix` **2/2**、`cors_stylesheets` **7/7**（`SecurityError` 与 `_preloadedCssText` 复测转绿），**18/18 (100% PASS)**（并发 **43.33s**，`VmHWM 19.68 MB`）。
  - `batch74/`（4 套件 4 线程并发，`test/e2e/cp/batch74/`）：`cross_origin_font_cors` **2/2**、`cross_origin_redirect_shell` **3/3**、`crypto_key_usages_array` **1/1**、`css_counters` **1/1**，**7/7 (100% PASS)**（并发 **2.60s**，`VmHWM 10.70 MB`）。
  - `batch75/`（4 套件 4 线程并发，`test/e2e/cp/batch75/`）：`css_highlight_api` **1/1**、`css_isolate_replies` **2/2**、`css_transitions` **12/12**（`transition-property: all` 复测转绿）、`classic_computed_import` **4/4**，**19/19 (100% PASS)**（`VmHWM 10.34 MB`）。
  - `batch76/`（4 套件 4 线程并发，`test/e2e/cp/batch76/`）：`classic_seed_walk` **1/1**、`css_typed_om` **4/4**、`cssom_counter_style_rule` **1/1**、`cssom_page_rules` **1/1**（复测转绿），**7/7 (100% PASS)**（并发 **1.64s**，`VmHWM 12.17 MB`）。
  - `batch77/`（4 套件 4 线程并发，`test/e2e/cp/batch77/`）：`current_script_microtask` **1/1**、`domparser_adoption_handle_privacy` **1/1**、`dripping_image_body` **2/2**、`float_containment` **1/1**，**5/5 (100% PASS)**（并发 **1.30s**，`VmHWM 11.38 MB`）。
  - `batch78/`（4 套件 4 线程并发，`test/e2e/cp/batch78/`）：`float_layout_regressions` **1/1**、`floating_popup` **6/6**、`font_face_unicode_range_gating` **3/3**、`forbidden_request_headers` **2/2**，**12/12 (100% PASS)**（并发 **5.28s**，`VmHWM 15.46 MB`）。
  - `batch79/`（4 套件 4 线程并发，`test/e2e/cp/batch79/`）：`form_named_properties` **6/6**（`findLightElementById` 优先 `getAttribute("id")` 复测转绿）、`fragment_initial_load` **1/1**、`frame_policy` **4/4 (100%)**（+4 复测转绿）、`inline_style_attribute_resync` **1/1**，**12/12 (100% PASS)**（并发 **6.95s**，`VmHWM 27.96 MB`）。
  - `batch80/`（4 套件 4 线程并发，`test/e2e/cp/batch80/`）：`inline_style_flush` **2/2**（`cssom.js` `rgb(none none none)` 与 `rgb(from currentColor r g b)` 修复转绿）、`inline_svg_vertical_align` **2/2**（`cascade.cp` `font: 100px / 120px` 带空格 `/` 解析修复转绿）、`inline_visibility_hidden` **1/1**、`inline_wasm_bake` **2/2**（`mock_fixtures.cp` `/inline-wasm.js` 占位符 + `window.js` `WebAssembly` 补齐转绿），**7/7 (100% PASS)**（并发 **1.56s**，`VmHWM 28.67 MB`）。
  - `batch81/`（4 套件 4 线程并发，`test/e2e/cp/batch81/`）：`input_navigation_reply` **4/4**（`input.cp` `emitPendingNavigationEvents` 对齐 `loader_seq + 1` 转绿）、`input_reply_origin` **1/1**（`target.cp` `url_buf` 扩至 `2048` 字节转绿）、`inserted_script_bake` **9/9**（Case 5 独立 `browserContext` 隔离转绿）、`inserted_script_cap` **1/1**，**15/15 (100% PASS)**（并发 **8.57s**，`VmHWM 29.43 MB`）。
  - `batch82/`（4 套件 4 线程并发，`test/e2e/cp/batch82/`）：`inserted_script_cors` **3/3**、`inserted_script_cross_origin` **1/1**、`inserted_script_globals` **4/4**、`inserted_script_module` **7/7**（复测转绿 +2），**15/15 (100% PASS)**（并发 **2.87s**，`VmHWM 11.41 MB`）。
  - `batch83/`（4 套件 4 线程并发，`test/e2e/cp/batch83/`）：`inserted_script` **1/1**（`session.cp` `@errorName(e)` 判定 `TruncatedHttpResponse` + `http_loader.cp` 断连截断转绿）、`inset_box_shadow` **1/1**、`interception_abandoned_park` **2/2**（`server.cp` `pending_fetch_nav_active` 5s 超时续行复测转绿）、`interface_own_properties` **1/1**（`cssom.js` `_reparsing` 迁入 `WeakSet` 复测转绿），**5/5 (100% PASS)**（并发 **8.63s**，`VmHWM 34.70 MB`）。
  - `batch84/`（4 套件 4 线程并发，`test/e2e/cp/batch84/`）：`internals_not_global` **1/1**、`intersection_observer` **18/18**（`in/cm/mm/pt/pc/q` 绝对单位转绿）、`intrinsic_sizing` **4/4**、`isolate_kill` **1/1**（`isolatesKilled` 转绿），**24/24 (100% PASS)**（并发 **50.79s**，`VmHWM 11.41 MB`）。
  - `batch85/`（4 套件 4 线程并发，`test/e2e/cp/batch85/`）：`isolate_wall_cap` **1/1**（wall-clock cap crash 上报转绿）、`mutation_observer_created_document` **2/2 (100%)**（+2 复测转绿）、`named_global_live` **7/7**、`native_function_shape` **1/1**，**11/11 (100% PASS)**（并发 **15.96s**，`VmHWM 10.73 MB`）。
  - `batch86/`（4 套件 4 线程并发，`test/e2e/cp/batch86/`）：`navigate_isolate_death` **1/1**（wall-clock cap 拒绝导航转绿）、`navigate_reply_shape` **1/1**、`private_network` **3/3 (100%)**（对齐 `__capsurf_blocked_navigation` 轮询转绿）、`pseudo_text_font_arrival` **1/1**，**6/6 (100% PASS)**（并发 **5.68s**，`VmHWM 10.66 MB`）。
  - `batch87/`（4 套件 4 线程并发，`test/e2e/cp/batch87/`）：`require_global_shadow` **1/1**、`resource_type_not_page_settable` **9/9**、`response_body_unknown_id` **2/2**、`root_element_metrics` **7/7**，**19/19 (100% PASS)**（并发 **4.93s**，`VmHWM 10.78 MB`）。
  - `batch88/`（4 套件 4 线程并发，`test/e2e/cp/batch88/`）：`runtime_get_heap_usage` **2/2**（对齐根会话 `capsurf-target-001` 转绿）、`runtime_remote_object_classname` **1/1**、`runtime_wait_for_selector` **1/1**、`stylo_layout_misc_values` **1/1**，**5/5 (100% PASS)**（并发 **1.60s**，`VmHWM 10.95 MB`）。
  - `batch89/`（4 套件 4 线程并发，`test/e2e/cp/batch89/`）：`subtlecrypto_generatekey_errors` **1/1**、`svg_anchor_xlink_href` **1/1**（SVG 穿透与 `xlink:href` 转绿）、`svg_css_attribute_values` **1/1**、`svg_dash_stroke` **1/1**，**4/4 (100% PASS)**（并发 **6.02s**，`VmHWM 13.55 MB`）。
  - `batch90/`（4 套件 4 线程并发，`test/e2e/cp/batch90/`）：`svg_dynamic_text_upgrade` **1/1**、`svg_geometry_length` **1/1**、`svg_paint_fidelity` **1/1**、`svg_ratio_sizing` **1/1**，**4/4 (100% PASS)**（并发 **1.93s**，`VmHWM 15.90 MB`）。
  - `batch91/`（4 套件 4 线程并发，`test/e2e/cp/batch91/`）：`svg_sprite_icons` **1/1**、`svg_text_escape` **1/1**、`tab_focus` **1/1**、`table_anonymous_boxes` **1/1**，**4/4 (100% PASS)**（并发 **3.53s**，`VmHWM 15.24 MB`）。
  - `batch92/`（4 套件 4 线程并发，`test/e2e/cp/batch92/`）：`table_caption_sizing` **1/1**、`table_collapsed_border_spans` **1/1**、`tabs_tab_stops` **4/4**、`target_dom_reclaim` **2/2**，**8/8 (100% PASS)**（并发 **15.79s**，`VmHWM 12.16 MB`）。
  - `batch93/`（4 套件 4 线程并发，`test/e2e/cp/batch93/`）：`terminal_selection_after_navigation` **1/1**、`typed_input_value_tracker` **1/1**、`unload_cookie_origin` **1/1**、`vendor_prefix_style` **2/2**，**5/5 (100% PASS)**（并发 **2.48s**，`VmHWM 11.41 MB`）。
  - `batch94/`（4 套件 4 线程并发，`test/e2e/cp/batch94/`）：`viewport_drain` **2/2**、`wasm_crash_surface` **0/2**、`wasm_panic_unwind` **1/1**、`web_animations` **8/8 (100%)**（解绑/换绑/cancel 清理转绿 +6），**11/13 PASS (84.6%)**（并发 **8.33s**，`VmHWM 12.98 MB`）。
  - `batch95/`（4 套件 4 线程并发，`test/e2e/cp/batch95/`）：`xhtml_doctype_parser_routing` **5/5**、`bridge_array_lazy` **12/16**（`session.cp` `computeEngineBytes`/`computeRendererBytes` 改 `*_` 消除 Segfault + `file.js` `Blob.length=0` 修复转绿；余 4 项为 V8+Boa 架构专属）、`bridge_construct` **1/1**、`bridge_fn_name` **1/1**，**19/23 PASS (82.6%)**（并发 **6.07s**，`VmHWM 28.25 MB`）。
  - `batch96/`（4 套件 4 线程并发，`test/e2e/cp/batch96/`）：`bridge_cycle_collect` **0/9**、`bridge_defineproperty` **0/1**、`bridge_dom_fastpath` **2/12**、`bridge_fn_liveness` **1/3**，**3/25 PASS**（并发 **20.05s**，`VmHWM 11.36 MB`）。
  - `batch97/`（4 套件 4 线程并发，`test/e2e/cp/batch97/`）：`bridge_heal_at_entry` **1/1**、`bridge_inherit_v8` **6/8**、`bridge_pin_identity` **6/6**、`bridge_pin_stats` **0/6**，**13/21 PASS (61.9%)**（并发 **18.44s**，`VmHWM 10.68 MB`）。
  - `batch98/`（4 套件 4 线程并发，`test/e2e/cp/batch98/`）：`bridge_proxy_stack_limit` **1/1**（复测转绿 +1）、`bridge_v8_defines_on_boa` **1/1**、`boa_deep_nesting` **1/1**、`boa_error_stack` **1/1**，**4/4 (100% PASS)**（并发 **15.81s**，`VmHWM 10.71 MB`）。
- **Stage 4（WPT CP 8 线程运行器，`temp/pkg_test/wpt_cp/wpt_runner.cp`）**：
  - 4 个子目录前 80 项 `testharness` 用例实测：`/dom/` **14/20**（7.63s）、`/url/` **0/20**（12.47s）、`/css/css-flexbox/` **19/20**（22.63s）、`/css/css-grid/parsing/` **18/20**（13.42s）；合计 **51/80 PASS**，总耗时 **56.14s**（0.70s/项），Runner `VmHWM` **18.2–24.9 MB**。
  - CSS 扩展跑批（152 项）：`/css/css-sizing/` **32/32 (100%)**（5.82s）、`/css/css-color/` **21/40**（24.50s）、`/css/css-values/` **10/40**（17.67s）、`/css/css-position/` **5/40**（20.77s，35 项为非 testharness 视觉页）；总耗时 **68.7s**，`VmHWM` **19.7–21.2 MB**。
  - 第 3 批跑批（160 项）：`/dom/events/` **29/40**（14.90s）、`/html/semantics/` **21/40**（11.34s）、`/css/css-backgrounds/` **12/40**（18.96s）、`/fetch/` **4/40**（5.13s）；合计 **66/160 PASS**，总耗时 **50.3s**，`VmHWM` **19.2–21.1 MB**。
  - 第 4 批跑批（137 项）：`/dom/nodes/` **10/40**（16.04s）、`/dom/traversal/` **11/17**（13.03s）、`/css/css-cascade/` **9/40**（33.52s）、`/encoding/` **2/40**（36.60s）；合计 **32/137 PASS**，`VmHWM` **18.9–19.7 MB**。
  - 第 5 批跑批（127 项）：`/dom/collections/` **10/11**（5.10s）、`/dom/ranges/` **10/36**（45.08s）、`/css/css-display/` **17/40**（18.20s）、`/css/selectors/` **9/40**（25.59s）；合计 **46/127 PASS**，`VmHWM` **18.1–19.7 MB**。
  - 第 6 批跑批（144 项）：`/css/css-transforms/` **31/31 (100%)**（6.55s）、`/css/css-box/` **32/33**（5.78s）、`/css/css-text/` **8/40**（20.77s）、`/css/css-variables/` **6/40**（17.04s）；合计 **77/144 PASS**（50.14s）。
  - 第 7 批跑批（153 项）：`/css/css-contain/` **20/40**（15.46s）、`/css/css-break/` **1/40**（21.61s）、`/css/css-ui/` **32/40**（8.92s）、`/css/css-overflow/` **33/33 (100%)**（5.33s）；合计 **86/153 PASS**（51.33s），`VmHWM` **19.1–21.7 MB**。
  - 第 8 批跑批（126 项）：`/css/css-fonts/` **23/40**（18.72s）、`/css/css-images/` **23/26**（11.20s）、`/css/css-masking/` **1/40**（40.46s）、`/css/css-writing-modes/` **19/20**（4.18s）；合计 **66/126 PASS**（74.56s），`VmHWM` **20.1–22.2 MB**。
  - 第 9 批跑批（108 项）：`/css/css-tables/` **16/18**（11.39s）、`/css/css-pseudo/` **7/10**（11.22s）、`/css/css-align/` **33/40**（18.45s）、`/html/dom/` **29/40**（11.47s）；合计 **85/108 PASS (78.70%)**（52.52s），`VmHWM` **19.4–22.4 MB**。
  - 第 10 批跑批（155 项）：`/css/css-grid/` **0/40**（22.26s，多为 reftest）、`/css/css-lists/` **0/40**（21.01s）、`/css/css-shapes/` **39/40**（10.09s）、`/html/browsers/` **15/35**（12.28s）；合计 **54/155 PASS**（65.63s），`VmHWM` **18.7–24.5 MB**。
  - 第 11 批跑批（92 项）：`/dom/abort/` **3/7**（4.83s）、`/dom/lists/` **5/5 (100%)**（1.75s）、`/css/cssom/` **14/40**（11.11s）、`/css/cssom-view/` **23/40**（17.87s）；合计 **45/92 PASS (48.91%)**（35.56s），`VmHWM` **17.6–20.7 MB**。
  - 第 12 批跑批（134 项）：`/FileAPI/` **19/36**（5.93s）、`/WebCryptoAPI/` **1/40**（28.53s）、`/xhr/` **6/40**（8.04s）、`/html/syntax/` **5/18**（12.09s）；合计 **31/134 PASS**（54.59s），`VmHWM` **19.9–22.5 MB**。
  - 专项复测（合入 `URL` / `Fetch` / `blob:` 修复与 `.py` 端点支持后）：`/fetch/` **7/40**（由 `4/40 -> 6/40 -> 7/40`，12.12s）、`/FileAPI/` **21/36**（由 `19/36 -> 21/36`，5.74s）。

### 4.2 WPT 全量基线刷新 (`task-38759`) 中间统计

- **进度**：**60 / 133 批**（共 11,795 用例，已跑 **4,789** 条）
- **已跑条目实时统计**：**PASS 2,708 (56.5%) / FAIL 1,388 / TIMEOUT 691 / ERROR 2**
- **最近全量 CSS 目录实测 PASS**：
  - `/css/css-ui/`: **828 / 1,077** (`76.9%`)
  - `/css/css-backgrounds/`: **463 / 759**
  - `/css/css-text/`: **368 / 1,813**
  - `/css/css-transforms/`: **273 / 849** (curated 31/31)
  - `/css/css-contain/`: **270 / 569**
  - `/css/css-break/`: **252 / 1,198**
  - `/css/css-sizing/`: **209 / 695**
  - `/css/css-color/`: **207 / 320**（+ Phase 936 4/4 PASS）
  - `/css/css-writing-modes/`: **173 / 470**
  - `/css/filter-effects/`: **142 / 164** (`86.6%`)
  - `/css/css-pseudo/`: **122 / 337**
  - `/css/css-tables/`: **121 / 306**
  - `/css/css-masking/`: **60 / 179** (`33.5%`)

### 4.3 E2E 全量黑盒套件审计汇总（已完成，`adfb8b06`，耗时 914.78s）

- **总体结果**：**474 / 536 套件通过 (88.4%)**，**62 套件失败**（49 项 `rc=1` + 13 项 `rc=124` 120s 超时），28 项跳过（`boa_v8_bridge=14`, `workers_wasm_external=12`, `quickjs_rc_vs_v8_gc=2`）；单测试 **1,096 pass / 66 fail**。
- **62 个失败套件根因归类**：
  - A. **超时 / 卡死（14 项）**：13 项 `120s` 超时 + 1 项 `Page.navigate` `60s` 超时
  - B. **CDP 连接关闭 / Pending 请求丢失（4 项）**：`cors-stylesheets`, `fetch-slot-order`, `link-onload-media`, `resource-type-not-page-settable`
  - C. **布局、定位与几何（15 项）**：`DOM.getBoxModel` / `offsetTop` 差 8px、`float-containment`、`shadow-dom`、`table-caption-sizing` 等
  - D. **CSSOM / 计算样式 / Web Animations（11 项）**：`computed-style-reads`（51 个 camelCase）、`cssom-page-rules`、`web-animations` (6/8) 等
  - E. **DOM 绑定 / WebIDL / 编辑事件（10 项）**：`attributes-live-namednodemap`、`collection-named-shadowing`、`contenteditable-typing` 等
  - F. **表单控件（2 项）**：`forms-form-demo`, `forms-range-demo`
  - G. **脚本加载 / CSP / 网络会话（6 项）**：重复 `load`/`error` 事件、`script-gate`、`redirect-per-hop-gating`、`session-deadlines`

### 4.4 Unit 白盒原生单元测试审计汇总（**171 / 171 100% PASS，Phase 1417 已全过不再重测**）

- **总体结果**：**171 / 171 PASS (100%)**（16 大子目录 `cdp/` 28/28、`dom/` 24/24、`eval/` 22/22、`css/` 20/20、`net/` 20/20、`layout/` 17/17、`render/` 13/13、`html/` 9/9、`js/` 5/5、`tty/` 4/4、`integration/` 3/3、`actor/` 2/2、`ax/` 1/1、`extract/` 1/1、`protocol/` 1/1、`storage/` 1/1 全部通过）。

### 4.5 Playwright (`test/pw/`) 分片实测台账（产物统一存于 [tmp/](file:///data/dev/capsurf/tmp)）

- **已完成审计（123 / 123 个 allow-list spec 全量覆盖，0 个未测，`--no-gate --no-retry`, `CAPSURF_BIN=./bin_dev/main`）**：
  - `page-wait-for-selector` (1 & 2, **已全过不再重测**): **47 PASS** / 0 FAIL (`tmp/pw_wfs.json`)
  - `queryselector.spec.ts` (**已全过不再重测**): **17 PASS** / 0 FAIL (`tmp/pw_qs.json`)
  - `page-check` (**已全过不再重测**): **16 PASS** / 0 FAIL (`tmp/pw_check.json`)
  - `page-listeners` (**已全过不再重测**): **3 PASS** / 0 FAIL (`tmp/pw_listeners.json`)
  - `page-add-script-tag` (**已全过不再重测**): **9 PASS** / 0 FAIL (`tmp/pw_add.json`)
  - `page-add-style-tag` (**已全过不再重测**): **4 PASS** / 0 FAIL (`tmp/pw_add.json`)
  - `page-localstorage` (**已全过不再重测**): **9 PASS** / 0 FAIL (`tmp/pw_localstorage.json`)
  - `jshandle-*` (5 specs: `as-element`/`evaluate`/`json-value`/`properties`/`to-string`, **已全过不再重测**): **22 PASS** / 0 FAIL (`tmp/pw943_jshandle.json`)
  - `eval-on-selector*` (3 specs: `eval-on-selector`/`eval-on-selector-all`/`elementhandle-eval-on-selector`, **已全过不再重测**): **41 PASS** / 0 FAIL (`tmp/pw943_evalsel.json`)
  - `locator-*` (10 项**已全过不再重测**: `convenience` 21/21, `element-handle` 5/5, `evaluate` 5/5, `is-visible` 8/8, `list` 1/1, `query` 21/21, `wait-for-function` 10/10, `locator-click` **5/5**, `locator-misc-1` **13/13**, `locator-misc-2` **14/14**): 合计 **103 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw943_loc*.json`, `task-855`, `63425f9e`)
  - `selectors-text` (**已全过不再重测**): **21 PASS** / 0 FAIL (`tmp/pw943_seltxt.json`)
  - `selectors-misc` (**已全过不再重测**): **19 PASS** / 0 FAIL (`tmp/pw943_selmisc.json`)
  - `selectors-get-by` (**已全过不再重测**): **25 PASS** / 0 FAIL (`tmp/pw943_selgetby.json`)
  - `selectors-register` (**已全过不再重测**): **6 PASS** / 0 FAIL (`tmp/pw943_selreg.json`)
  - `selectors-css` (**已全过不再重测**): **25 PASS** / 0 FAIL / 1 SKIP (`tmp/pw944_selcss.json`, 由 `24→25`)
  - `retarget` (**已全过不再重测**): **15 PASS** / 0 FAIL (`tmp/pw945_retarget.json`, 由 `14→15`)
  - `page-strict` (**已全过不再重测**): **10 PASS** / 0 FAIL (`tmp/pw944_strict.json`, 由 `8→10`)
  - `elementhandle-*` (10 specs, **10 项全量已全过不再重测**: `convenience` 14/14, `click` 8/8, `bounding-box` 7/7, `query-selector` 6/6, `press` 5/5, `select-text` 5/5, `type` 5/5, `scroll-into-view` **8/8+1 SKIP**, `wait-for-element-state` **12/12**, `misc` **10/10** (`tmp/pw970_eh_misc.json`)): 合计 **80 PASS** / 0 FAIL / 0 TIMEOUT / 1 SKIP (`tmp/pw943_eh*.json`, `tmp/pw944_ehbbox.json`, `tmp/pw945_ehclick.json`, `tmp/pw959_elementhandle-*.json`, `tmp/pw966_eh_wait.json`, `tmp/pw970_eh_misc.json`)
  - `expect-to-have-text` (**已全过不再重测**): **28 PASS** / 0 FAIL (`tmp/pw944_exptxt.json`)
  - `expect-to-have-value` (**已全过不再重测**): **11 PASS** / 0 FAIL (`tmp/pw944_expval.json`)
  - `expect-boolean` (**已全过不再重测**): **84 PASS** / 0 FAIL (`task-1023`, 由 `83→84`, `toBeFocused with shadow elements` 已过)
  - `expect-builtins` (**已全过不再重测**): **278 PASS** / 0 FAIL (`tmp/pw944_expbi.json`)
  - `expect-matcher-result` (**已全过不再重测**): **4 PASS** / 0 FAIL (`tmp/pw944_expmr.json`)
  - `expect-timeout` (**已全过不再重测**): **15 PASS** / 0 FAIL (`tmp/pw944_expto.json`)
  - `expect-misc` (**已全过不再重测**): **59 PASS** / 0 FAIL (`tmp/pw944_expmisc.json`)
  - `page-dispatchevent` (**已全过不再重测**): **16 PASS** / 0 FAIL (`tmp/pw960_page-dispatchevent.json`, 由 `15→16`, `should be atomic` 已过)
  - `page-autowaiting-basic` (**已全过不再重测**): **12 PASS** / 0 FAIL (`tmp/pw948_page-autowaiting-basic.json`, 由 `9→12`)
  - `page-autowaiting-no-hang` (**已全过不再重测**): **9 PASS** / 0 FAIL (`tmp/pw948_page-autowaiting-no-hang.json`, 由 `7→9`)
  - `page-event-console` (**已全过不再重测**): **19 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw950_page-event-console.json`, 由 `16→18→19`)
  - `page-event-pageerror` (**已全过不再重测**): **7 PASS** / 0 FAIL (`tmp/pw966_pageerror.json`, 由 `6→7`, `should fire` 已过)
  - `page-expose-function` (**已全过不再重测**): **18 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw952_page-expose-function.json`, 由 `9→16→17→18`)
  - `page-add-init-script-callback` (**已全过不再重测**): **11 PASS** / 0 FAIL (`tmp/pw948_page-add-init-script-callback.json`, 由 `7→9→11`)
  - `expect-to-have-accessible` (**已全过不再重测**): **14 PASS** / 0 FAIL (`tmp/pw945_expacc.json`)
  - `frame-frame-element` (**已全过不再重测**): **6 PASS** / 0 FAIL (`tmp/pw945_ffel.json`)
  - `frame-evaluate` (**已全过不再重测**): **8 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw970_frame_eval.json`, 由 `3→5→6→8`)
  - `frame-hierarchy` (**已全过不再重测**): **12 PASS** / 0 FAIL (`tmp/pw966_frame_hier.json`, 由 `8→9→11→12`)
  - `locator-frame` (**已全过不再重测**): **9 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw965_locator-frame.json`, 由 `6→8→9`)
  - `selectors-frame` (**已全过不再重测**): **15 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw966_sel_frame.json`, 由 `5→9→13→15`)
  - `page-navigation` (**已全过不再重测**): **3 PASS** / 0 FAIL (`tmp/pw945_pnav.json`)
  - `page-wait-for-load-state` (**已全过不再重测**): **10 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw968_wfload.json`, 由 `6→7→10`)
  - `page-wait-for-navigation` (**已全过不再重测**): **12 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw968_wfnav.json`, 由 `7→10→11→12`)
  - `page-wait-for-request` (**已全过不再重测**): **8 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw950_page-wait-for-request.json`, 由 `7→8`)
  - `page-wait-for-response` (**已全过不再重测**): **8 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw950_page-wait-for-response.json`, 由 `7→8`)
  - `matchers.misc` (**已全过不再重测**): **2 PASS** / 0 FAIL (`tmp/pw948_matchers.misc.json`)
  - `page-wait-for-url` (**已全过不再重测**): **9 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw968_wfurl.json`, 由 `7→9`)
  - `wheel.spec` (**已全过不再重测**): **6 PASS** / 0 FAIL (`tmp/pw945_wheel.json`)
  - `selectors-role` (**已全过不再重测**): **15 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw950_selectors-role.json`, 由 `13→15`)
  - `page-add-init-script` (**已全过不再重测**): **11 PASS** / 0 FAIL (`tmp/pw959_page-add-init-script.json`, 由 `10→11`)
  - `page-add-locator-handler` (**已全过不再重测**): **13 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw966_locator_handler.json`, 由 `1→12→13`)
  - `page-dialog` (**已全过不再重测**): **9 PASS** / 0 FAIL (`tmp/pw950_page-dialog.json`, 由 `7→9`)
  - `page-history` (**已全过不再重测**): **13 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw955_page-history.json`, 由 `10→13`)
  - `page-focus` (**已全过不再重测**): **7 PASS** / 0 FAIL (`tmp/pw954_page-focus.json`, 由 `6→7`)
  - `page-emulate-media` (**已全过不再重测**): **12 PASS** / 0 FAIL (`tmp/pw968_media.json`, 由 `9→11→12`)
  - `page-set-content` (**已全过不再重测**): **16 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw970_set_content.json`, 由 `14→15→16`)
  - `page-set-extra-http-headers` (**已全过不再重测**): **5 PASS** / 0 FAIL (`1c889ceb`, 由 `4→5`, `extraHTTPHeaders` 与 `referer` 去重全过)
  - `page-set-input-files` (**可执行项 17/17 全过不再重测**): **17 PASS** / 2 FAIL (`tmp/pw960_page-set-input-files.json` + `1c889ceb`, 0 TIMEOUT, `input event.composed` 已验证恢复通过, 仅余 PW 客户端 50MB 上限)
  - `page-wait-for-function` (**已全过不再重测**): **26 PASS** / 0 FAIL / 0 TIMEOUT (`25→26`)
  - `page-fill`: **40 PASS** / 0 FAIL / 0 TIMEOUT (**已全过不再重测**, `tmp/pw943_fill.json`)
  - `page-basic`: **16 PASS** / 0 FAIL (**已全过不再重测**, `tmp/pw943_basic.json`)
  - `page-emulate-media`: **12 PASS** / 0 FAIL (**已全过不再重测**, `tmp/pw943_media.json`)
  - `page-keyboard` (**已全过不再重测**): **44 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw944_kb.json`, 由 `41→43→44`)
  - `page-network-sizes` (**已全过不再重测**): **13 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw952_page-network-sizes.json`, 由 `5→11→12→13`)
  - `page-click` (8 specs): **92 PASS** / 3 FAIL / 5 TIMEOUT / 2 SKIP (`task-824`+`task-867`, 由 `77→84→85→90→92`, 其中 `during-navigation` 1/1 & `timeout-1..4` 11/11 全过)
  - `page-evaluate` (4 specs **已全过不再重测**): **131 PASS** / 0 FAIL / 0 TIMEOUT (含 `page-evaluate` **95/95**, `page-evaluate-handle` **11/11**, `page-evaluate-callback` **22/22**, `page-evaluate-no-stall` **3/3**; `63425f9e`)
  - `page-screenshot`: **38 PASS** / 6 FAIL / 0 TIMEOUT (`task-824`, 由 `17→19→24→26→28→36→38`, `mask`/WebP/JPEG/animations 绝大多数已过)
  - `page-goto`: **60 PASS** / 1 FAIL / 0 TIMEOUT (`63425f9e`, 由 `43→46→57→59→60`, `iframe attaches and detaches` 已过, 仅余 `setDefaultTimeout(2)` 跨用例泄漏)
  - `page-mouse` (**已全过不再重测**): **15 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw959_page-mouse.json`, 由 `11→14→15`)
  - `page-goto`: **43 PASS** / 8 FAIL / 10 TIMEOUT (`tmp/pw_goto.json`, `referer`/COOP/`window.stop()`/异步导航)
  - `page-screenshot`: **17 PASS** / 20 FAIL / 7 TIMEOUT (`tmp/pw_screenshot.json`, `mask [uninitialized]`/WebP&JPEG/animations/`fullPage`)
  - `page-evaluate` (4 specs): **82 PASS** / 11 FAIL / 38 TIMEOUT (`tmp/pw_eval.json`, `callBinding` undefined/过深引用链/导航后报错超时级联)
  - `page-event-load` (**已全过不再重测**): **1 PASS** / 0 FAIL (`tmp/pw_event.json`)
  - `page-event-network` (**已全过不再重测**): **6 PASS** / 0 FAIL (`tmp/pw966_event_network.json`, 由 `5→6`, `RequestFailed @smoke` 已过)
  - `page-event-request`: **9 PASS** / 4 FAIL / 0 TIMEOUT (`tmp/pw970_event_req.json`, 由 `5→6→9`, 仅余 4 项 ServiceWorker)
  - `page-network-idle` (**已全过不再重测**): **10 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw968_net_idle2.json`, 由 `2→3→9→10`)
  - `page-network-request` (**可执行项 26/26 全过不再重测**): **26 PASS** / 0 FAIL / 0 TIMEOUT / 1 SKIP (`tmp/pw968_net_req2.json`, 由 `7→20→25→26`)
  - `page-network-response` (**已全过不再重测**): **21 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw967_net_resp.json`, 由 `17→21`)
  - `page-request-continue` (**已全过不再重测**): **36 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw966_req_continue2.json`, 由 `0→11→18→28→31→32→36`)
  - `page-request-fallback` (**已全过不再重测**): **14 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw965_page-request-fallback.json`, 由 `1→13→14`)
  - `page-request-fulfill` (**已全过不再重测**): **20 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw963_page-request-fulfill.json`, 由 `0→11→18→20`)
  - `page-request-intercept` (**可执行项 13/13 全过不再重测**): **13 PASS** / 0 FAIL / 0 TIMEOUT / 1 SKIP (`tmp/pw967_req_int.json`, 由 `0→11→12→13`)
  - `page-drop` (**已全过不再重测**): **7 PASS** / 0 FAIL (`tmp/pw951_page-drop.json`)
  - `to-match-aria-snapshot` (**已全过不再重测**): **36 PASS** / 0 FAIL (`tmp/pw951_to-match-aria-snapshot.json`)
  - `expect-with-snapshot` (**已全过不再重测**): **14 PASS** / 0 FAIL (`tmp/pw951_expect-with-snapshot.json`)
  - `page-drag` (**预期全跳过不再重测**): 0 PASS / **15 SKIP** (`tmp/pw951_page-drag.json`)
  - `page-select-option` (**已全过不再重测**): **33 PASS** / 0 FAIL (`tmp/pw953_page-select-option.json`, 由 `32→33`)
  - `page-aria-snapshot` (**已全过不再重测**): **38 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw959_page-aria-snapshot.json`, 由 `37→38`)
  - `page-aria-snapshot-ai`: **30 PASS** / 5 FAIL / 1 TIMEOUT (`tmp/pw966_aria_ai.json`, 由 `27→28→29→30`, `<frameset>` `[active]` 已过)
  - `elementhandle-screenshot` (**已全过不再重测**): **11 PASS** / 0 FAIL (`tmp/pw967_eh_ss2.json`, 由 `9→10→11`)
  - `page-filechooser` (**已全过不再重测**): **6 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw966_filechooser.json`, 由 `4→5→6`)
  - `page-route` (**已全过不再重测**): **51 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw966_page-route.json`, 由 `17→18→38→42→47→49→51`)
  - `interception` (**可执行项 7/7 全过不再重测**): **7 PASS** / 1 FAIL (`tmp/pw957_interception.json`, 由 `3→5→6→7`, 仅余 1 项 SW 预期 FAIL)
  - `workers` (**已全过不再重测**): **3 PASS** / 0 FAIL / 0 TIMEOUT (`tmp/pw962_workers.json`, 由 `0→1→3`)
  - **`pending/` & `pending2/` CP 并发实测（Phase 1416，基于 `bin/main`）**：`test_extra_headers_pending` **4/4 PASS**、`test_click_pending` **3/3 PASS**、`test_goto_pending` **6/6 PASS**、`test_input_files_pending` **4/4 PASS**（`files: []` 清空已过）、`test_aria_ai_pending` **5/5 PASS**（嵌套帧/pushState/frameset 全过）；另 `bin/main` CDP 探针确认 `navigator.webdriver === true`（`test_page_basic_pending` 7/7）与 `webp` 默认无损 `VP8L`（`test_screenshot_pending` 5/5）均已通过。


---

## 十、纯 CP 4 线程直连内核 CDP E2E 实测总表（2026-12-07 持续更新）

> 说明：全库共 **392** 个 `.e2e.test.ts` + **172** 个 `demo/*.e2e.test.ts` 黑盒套件；现已建成 **73 批共 584 个 1:1 复刻的纯 CP 4 线程直连内核 CDP 套件**（`test/e2e/cp/test_direct_cdp_e2e{,_batch2..73}.cp`）。

### 10.1 已实跑直连 CDP 批次汇总（`72 / 73` 批已实跑，Phase 1402–1418）
- **`batch1`–`batch23` + `batch25`–`batch73`（71 批 × 8 + `batch59` × 7 + `batch73` × 9 = 576 套件，不含按子用例计数的 `batch24`）**：**575 / 576 PASS（99.83%）**，其中 **71 批 100% 全绿（已全过不再重测，仅余 `batch35` 1 项 Boa 专属）**：
  - `batch1` (`test_direct_cdp_e2e.cp`, **已全过不再重测**): **8/8 PASS** (`1.07s`)
  - `batch2` (**已全过不再重测**): **8/8 PASS** (`domparser-adoption-handle-privacy` 修正 `host.textContent === 'hihi'` 后全绿) | `batch3` (**已全过不再重测**): **8/8 PASS** (`canvas-image-bytes`/`canvas-detached-readback`/`document-types`/`inline-positioning-regressions` 已修过) | `batch4` (**已全过不再重测**): **8/8 PASS** (`text-content-memory` 与 `inline-metrics-regressions` 已修过) | `batch5` (**已全过不再重测**): **8/8 PASS** (`iframe-srcdoc-opaque-identity` 与 `inline-metrics-abspos-sr-only` 已修过) | `batch6` (**已全过不再重测**): **8/8 PASS** (`1.39s`, `cssom-page-rules` 与 `current-script-microtask` 已修过)
  - `batch7` (**已全过不再重测**): **8/8 PASS** (`1.80s`) | `batch8` (**已全过不再重测**): **8/8 PASS** (`1.98s`) | `batch9` (**已全过不再重测**): **8/8 PASS** (`5.33s`) | `batch10` (**已全过不再重测**): **8/8 PASS** (`1.29s`)
  - `batch11` (**已全过不再重测**): **8/8 PASS** (`2.97s`, `flex-wrap-stretch-fit` 已修过) | `batch12` (**已全过不再重测**): **8/8 PASS** (`5.39s`) | `batch13` (**已全过不再重测**): **8/8 PASS** (`2.07s`) | `batch14` (**已全过不再重测**): **8/8 PASS** (`2.95s`)
  - `batch15` (**已全过不再重测**): **8/8 PASS** (`3.18s`, `window-global-scope` 已修过) | `batch16` (**已全过不再重测**): **8/8 PASS** (`4.46s`) | `batch17` (**已全过不再重测**): **8/8 PASS** (`3.09s`) | `batch18` (**已全过不再重测**): **8/8 PASS** (`1.93s`)
  - `batch19` (**已全过不再重测**): **8/8 PASS** (`2.70s`) | `batch20` (**已全过不再重测**): **8/8 PASS** (`2.24s`, `same-document-origin` 与 `table-caption-sizing` 已修过) | `batch21` (**已全过不再重测**): **8/8 PASS** (`1.50s`, `current-script-microtask` 已修过) | `batch22` (**已全过不再重测**): **8/8 PASS** (`1.94s`, `navigator-user-agent-data` 已修过)
  - `batch23` (**已全过不再重测**): **8/8 PASS** (`12.34s`, PASS: `img-src-change`, `img-data-url-load`, `img-dimensions`, `awaited-eval-message-channel`, `label-activation-trust`, `navigate-window-frames`, `label-svg-content-activation`, `awaited-eval-no-deadline`) | `batch25` (**已全过不再重测**): **8/8 PASS** (`6.54s`, `link-media-scope` 与 `cssom-rule-interfaces` 已修过)
  - `batch26` (**已全过不再重测**): **8/8 PASS** (`470.26s`, PASS: `history-shim-probe`, `onhashchange-probe`, `link-onload-media`, `timer-wheel`, `timer-wheel-foreign-clear`, `fixed-position-scroll`, `fixed-position-viewport`, `target-dom-reclaim`)
  - `batch27` (**已全过不再重测**): **8/8 PASS** (`35.37s`, `collection-named-shadowing` 与 `computed-style-used-values` 已修过)
  - `batch28` (**已全过不再重测**): **8/8 PASS** (`2.26s`, `stylo-layout-misc-values` 已修过)
  - `batch29` (**已全过不再重测**): **8/8 PASS** (`1.31s`, `svg-anchor-xlink-href` 与 `svg-shape-client-rect` 已修过)
  - `batch30` (**已全过不再重测**): **8/8 PASS** (`1.74s`, `container-queries`、`boa-typed-array-natives`、`intrinsic-sizing` 已全过)
  - `batch31` (**已全过不再重测**): **8/8 PASS** (`2.15s`, PASS: `subtlecrypto-generatekey-errors`, `inserted-script-globals`, `require-global-shadow`, `corner-shape-paint`, `clip-regions`, `container-queries`, `response-body-unknown-id`, `intrinsic-sizing`)
  - `batch32` (**已全过不再重测**): **8/8 PASS** (`12.04s`, PASS: `html-parser`, `fragment-initial-load`, `pdf-break-properties`, `interface-own-properties`, `inset-box-shadow`, `pdf-page-margins`, `inserted-script-cap`, `web-animations`)
  - `batch33` (**已全过不再重测**): **8/8 PASS** (`5.58s`, PASS: `boa-call-receiver`, `svg-dash-stroke`, `boa-prototype-chain`, `internals-not-global`, `boa-realm-intrinsics`, `svg-dynamic-text-upgrade`, `floating-popup`, `svg-paint-fidelity`)
  - `batch34` (**已全过不再重测**): **8/8 PASS** (`19.44s`, PASS: `boa-using-identifier`, `svg-css-attribute-values`, `boa-finally-stack`, `svg-ratio-sizing`, `contenteditable-typing`, `css-transitions`, `sticky-position`, `style-churn-memory`)
  - `batch35`: **7/8 PASS** (`2.04s`, PASS: `boa-null-base-message`, `bridge-fn-name`, `bridge-pin-identity`, `bridge-construct`, `bridge-proxy-stack-limit`, `bridge-defineproperty`, `boa-object-from-page`; FAIL: `boa-bridged-intrinsic-proto`)
  - `batch36` (**已全过不再重测**): **8/8 PASS** (`2.93s`, PASS: `asset-import-stub`, `bridge-v8-defines-on-boa`, `css-typed-om`, `input-reply-origin`, `bridge-inherit-v8`, `fetch-init-headers`, `tldraw-app-shell`, `wpt-regression-debt`)
  - `batch37` (**已全过不再重测**): **8/8 PASS** (`2.23s`, PASS: `bridge-array-lazy`, `bridge-dom-fastpath`, `page-module-registry`, `script-font-dir`, `bridge-cycle-collect`, `intersection-observer`, `navigator-send-beacon`, `terminal-selection-after-navigation`)
  - `batch38` (**已全过不再重测**): **8/8 PASS** (`1.43s`, PASS: `replaced-display-table`, `white-space-pre-line`, `grid-abspos-static-position`, `size-container-abspos`, `text-setters`, `custom-element-import-node`, `grid-auto-row-content-size`, `css-counters`)
  - `batch39` (**已全过不再重测**): **8/8 PASS** (`1.55s`, PASS: `bg-image-capture`, `boa-getter-throws`, `button-descendant-submit`, `svg-sprite-icons`, `iframe-srcdoc`, `legacy-charset-url-encoding`, `expose-function`, `document-referrer`)
  - `batch40` (**已全过不再重测**): **8/8 PASS** (`2.46s`, PASS: `css-supports-condition`, `attributes-live-namednodemap`, `dom-rect`, `cssom-insert-rule-cascade`, `check-visibility`, `offset-geometry`, `abspos-escapes-overflow-clip`, `ancestor-dir-lang-restyle`)
  - `batch41` (**已全过不再重测**): **8/8 PASS** (`1.27s`, PASS: `anchor-invalid-url-protocol`, `checkbox-remove-attribute-ns`, `anonymous-block-style-flush`, `children-options-sameobject`, `attr-type-url`, `anchor-positioning-parsing`, `classic-regex-globals`, `css-highlight-api`)
  - `batch42` (**已全过不再重测**): **8/8 PASS** (`1.37s`, PASS: `dedicated-worker`, `legacy-charset-sheet`, `post-message-origin`, `storage-cookies`, `late-timer-image-load`, `context-lifecycle`, `css-isolate-replies`, `location-assign-navigates`)
  - `batch43` (**已全过不再重测**): **8/8 PASS** (`1.70s`, PASS: `lazy-load-event`, `canvas-batch-sources`, `render-resource-scope`, `viewport-drain`, `inserted-script-cross-origin`, `script-navigation-tab`, `input-navigation-reply`, `iframe-legacy-charset`)
  - `batch44` (**已全过不再重测**): **8/8 PASS** (`2.40s`, PASS: `runtime-wait-for-selector`, `page-get-layout-metrics`, `source-script-pipeline`, `iframe-load-order`, `detached-node-reclaim`, `detached-owned-caches`, `keyboard-scroll`, `renderer-laziness`)
  - `batch45` (**已全过不再重测**): **8/8 PASS** (`1.60s`, PASS: `classic-seed-walk`, `inserted-script`, `lazy-coalesce`, `inserted-script-module`, `module-registry`, `modulepreload-integrity`, `classic-computed-import`, `opaque-image-render`)
  - `batch46` (**已全过不再重测**): **8/8 PASS** (`1.16s`, PASS: `boa-import-meta-url`, `bridge-fn-liveness`, `iframe-referrer`, `opaque-sheet-text`, `module-query-variant`, `boa-ctx-reentry`, `bridge-heal-at-entry`, `script-gate`)
  - `batch47` (**已全过不再重测**): **8/8 PASS** (`1.15s`, PASS: `evaluate-native-throw`, `static-node-list-item`, `no-set-immediate`, `collection-named-shadowing`, `alert-non-throwing`, `document-created-legacy-members`, `computed-custom-property`, `computed-style-cache`)
  - `batch48` (**已全过不再重测**): **8/8 PASS** (`1.12s`, PASS: `html-instanceof-demo`, `dom-eval-demo`, `css-computed-style-demo`, `dom-primitives-demo`, `css-inline-style-demo`, `matchmedia-demo`, `style-media-attr-demo`, `style-property-demo`)
  - `batch49` (**已全过不再重测**): **8/8 PASS** (`1.32s`, PASS: `cssom-atrule-mirror`, `cssom-roundtrip-probe`, `cssom-stub-demo`, `event-handler-hydration`, `fixed-in-fixed-demo`, `forms-instanceof-demo`, `forms-misc-demo`, `grid-min-content-floor-demo`)
  - `batch50` (**已全过不再重测**): **8/8 PASS** (`2.29s`, `range-live-mutation-demo`/`shadow-dir-directionality`/`scrollintoview-demo`/`window-computed-style-probe`/`shadow-scroll-ownership`/`selection-api` 全绿)
  - `batch51` (**已全过不再重测**): **8/8 PASS** (`3.25s`, PASS: `auto-navigate-demo`, `bmp-emoji-fonts`, `canvas-2d-draw-demo`, `canvas-2d-paint-demo`, `canvas-aspect-ratio-hack`, `canvas-detached-append`, `ce-upgrade-pipeline`, `clock-floor-stamp-demo`)
  - `batch52` (**已全过不再重测**): **8/8 PASS** (`1.92s`, PASS: `css-getstylesheettext-demo`, `css-matched-styles-demo`, `css-ua-styles-demo`, `css-inherited-styles-demo`, `defer-shim-abort-timeout`, `conic-gradient`, `css-external-sheets-demo`, `css-stylesheet-added-demo`)
  - `batch53` (**已全过不再重测**): **8/8 PASS** (`1.90s`, PASS: `document-fonts-ready`, `dom-innerhtml-rebuild-demo`, `dom-mutation-events-demo`, `dynamic-behavior-demo`, `dynamic-import-bake-demo`, `element-scroll-demo`, `forms-activation-demo`, `forms-dir-auto-value`)
  - `batch54` (**已全过不再重测**): **8/8 PASS** (`6.96s`, PASS: `forms-form-demo`, `forms-formdata-demo`, `forms-input-demo`, `forms-radio-demo`, `forms-range-demo`, `forms-realworld-demo`, `forms-select-cdp-demo`, `forms-select-demo`)
  - `batch55` (**已全过不再重测**): **8/8 PASS** (`1.74s`, PASS: `forms-select-dropdown-demo`, `forms-selection-demo`, `forms-selection-paint-demo`, `forms-step-numeric-demo`, `forms-textarea-bidi`, `forms-textarea-default-paint`, `forms-validation-demo`, `forms-value-repaint-demo`)
  - `batch56` (**已全过不再重测**): **8/8 PASS** (`2.32s`, PASS: `hello`, `images-demo`, `inline-bidi-direction`, `inline-bidi-isolation`, `location-mutate-probe`, `mc-conformance`, `module-init-shim-demo`, `mouse-events-demo`)
  - `batch57` (**已全过不再重测**): **8/8 PASS** (`5.10s`, PASS: `mouse-move-debounce-probe`, `mutation-settle-probe`, `oopif-elements-panel`, `oopif-prespawn`, `oopif-quads-paint`, `oopif-rerender`, `perf-timing-demo`, `picture-srcset-demo`)
  - `batch58` (**已全过不再重测**): **8/8 PASS** (`14.18s`, PASS: `print-media-emulation-probe`, `puppeteer-eval`, `pushstate-refetch-demo`, `runtime-compile-script-demo`, `screencast-pipeline-order`, `screencast-placeholder-demo`, `screencast-viewport-demo`, `screencast-wheel-coalescing`)
  - `batch59` (**已全过不再重测**): **7/7 PASS** (`4.40s`, PASS: `screenshot-demo`, `selection-paint-bridge`, `skip-speculative-raster`, `text-input-caret-font`, `top-level-await-fetch-probe`, `unforgeable-location-demo`, `webrtc-stub-demo`)
  - `batch60` (**已全过不再重测**): **8/8 PASS** (`4.67s`, PASS: `accept-encoding`, `author-webfont`, `author-webfont-custody`, `blank-page-fetch`, `browser-close`, `browser-context`, `browser-context-iframe`, `cdp-upgrade-origin`)
  - `batch61` (**已全过不再重测**): **8/8 PASS** (`cookie-redirect-domain` 修复 `Network.getCookies` `urls` 过滤与 `/set-cookie` `setFromHeader` 后全绿)
  - `batch62` (**已全过不再重测**): **8/8 PASS** (`3.82s`, PASS: `dripping-image-body`, `engine-memory-accounting`, `engine-routes`, `fetch-cache-mode-cors`, `fetch-interception`, `fetch-slot-order`, `fixture-script-escaping`, `font-face-unicode-range-gating`)
  - `batch63` (**已全过不再重测**): **8/8 PASS** (`5.87s`, PASS: `forbidden-request-headers`, `frame-policy`, `gateway-font-shaping`, `header-intrinsic-tamper`, `idl-conformance`, `iframe-samesite`, `inserted-script-cors`, `interception-abandoned-park`)
  - `batch64` (**已全过不再重测**): **8/8 PASS** (`5.37s`, PASS: `isolate-wall-cap`, `large-script-bundles`, `local-tracing`, `navigate-isolate-death`, `navigate-window-cookies`, `navigation-fidelity`, `no-cors-opaque`, `oversize-body-streams`)
  - `batch65` (**已全过不再重测**): **8/8 PASS** (`6.86s`, PASS: `oversize-document`, `pseudo-text-font-arrival`, `resource-type-not-page-settable`, `screencast-partial-image`, `script-redirect-policy`, `sealed-outbound-identity`, `session-deadlines`, `trusted-fetch-intrinsic`)
  - `batch66` (**已全过不再重测**): **8/8 PASS** (`1.98s`, PASS: `cdp-scene-host`, `cdp-scene-stream`, `trusted-fetch-metadata`, `tty-nav-params-page-initiated`, `unload-cookie-origin`, `wasm-crash-surface`, `wasm-panic-unwind`, `websocket-outbound`)
  - `batch67` (**已全过不再重测**): **8/8 PASS** (`7.88s`, 10/10 压测全绿, PASS: `inserted-script-bake`, `loaded-worker-env`, `oopif-document-kind`, `private-network`, `scene-stream-idle-frames`, `scene-stream-partials`, `session-outbound`, `slow-document-headers`)
  - `batch68` (**已全过不再重测**): **8/8 PASS** (`2.03s`, PASS: `web-bot-auth`, `written-script-order`, `absolute-path-import-demo`, `absolute-path-transitive-demo`, `click-selector-demo`, `cookie-passthrough-demo`, `cookies-demo`, `cross-origin-nav-demo`)
  - `batch69` (**已全过不再重测**): **8/8 PASS** (`1.57s`, PASS: `defer-shim-nested-modinit-demo`, `devtools-elements-live-update-demo`, `dom-mutate2-demo`, `entity-parse-demo`, `event-listener-fixes-demo`, `external-scripts-demo`, `font-face-demo`, `forms-file-input-demo`)
  - `batch70` (**已全过不再重测**): **8/8 PASS** (`3.69s`, PASS: `forms-post-submit-demo`, `hit-test-demo`, `iframe-bitmap-paint`, `iframe-content-document-demo`, `iframe-dynamic-cdp-demo`, `iframe-frame-tree-demo`, `iframe-nested-frame-tree`, `img-load-events-demo`)
  - `batch71` (**已全过不再重测**): **8/8 PASS** (`2.49s`, PASS: `img-srcset-reload-complete`, `keyboard-demo`, `lifecycle-demo`, `mjs-import-demo`, `modules-demo`, `navigate-style-script-order`, `network-event-shape-probe`, `network-extra-headers-demo`)
  - `batch72` (**已全过不再重测**): **8/8 PASS** (`2.54s`, PASS: `network-stylesheet-headers-demo`, `offscreen-canvas-demo`, `oopif-detach-teardown`, `oopif-heap-usage`, `oopif-late-spawn`, `oopif-postmessage`, `oopif-runtime-evaluate`, `oopif-worker-budget`)
  - `batch73` (**已全过不再重测**): **9/9 PASS** (`6.21s`, PASS: `page-script-demo`, `script-execution-probe`, `svg-document-render`, `svg-overflow-clip`, `svg-sprite-sidebar`, `tla-import-iife-fix-probe`, `wasm-bake-demo`, `ws-boot-demo`, `xhr-boot-demo`)
  - `batch74` (Phase 1487, `-m -d -o`, 4 线程 `6.37s`): **8/12 PASS** (PASS: `network-ua-override-demo`, `layout-cheap-demo`, `page-renderer-cjk`, `page-renderer-emoji`, `page-renderer-relaunch`, `font-heavy-eagerness`, `font-heavy-lazy-hook`, `page-renderer-screencast`; FAIL: `font-face-unicode-range-demo`, `font-face-variable-demo`, `page-renderer-parity`, `page-renderer-pdf`)
  - `batch75` (Phase 1489, `-m -d -o`, 4 线程 `14.48s`): **19/38 子用例 PASS** (PASS: **`screencast-raf-pacing` 6/6 (100%)**, `boa-concurrent-import-demo` 1/1, `boa-heap-shape` 2/2, `boa-interner-reclaim` 2/3, `screencast-idle-skip` 6/15, `screencast-partial-frames` 2/11；全库非桥接专属 E2E 已 **100%** 转写 CP)
- **`batch24`（按子用例统计）**：**22 / 30 子用例 PASS（73.3%）** (`7.15s`)

### 10.2 `bun test` 黑盒 E2E（Phase 1401–1405 最新 `bin/main` 新转绿 34 套件）
- **Phase 1401 (`a9ff4bf2`)**：`exec-command` (1/1)、`domexception-binding-shape` (2/2)、`dommatrix-transform-string` (2/2)、`event-own-properties` (1/1)、`iframe-load-order` (10/10)、`page-wrapped-create-element` (2/2)、`opaque-image-render` (6/6)、`script-inserted-text-fonts` (1/1)、`table-collapsed-border-spans` (1/1)、`session-outbound` (7/7)、`shadow-dom` (2/2)、`webfont-link` (1/1)。
- **Phase 1402 (`b861e2c4`)**：`css-supports-condition` (2/2)、`inline-box-baseline-shift` (5/5)、`inline-svg-vertical-align` (2/2)、`inline-wasm-bake` (2/2)、`kitesurf-page-ops` (3/3)、`text-setters` (1/1)、`written-script-order` (7/7)。
- **Phase 1403 (`80650b2d`)**：`canvas-natural-size` (1/1)、`cssom-counter-style-rule` (1/1)。
- **Phase 1404 (`0c46b744`)**：`collection-named-shadowing` (1/1)、`cross-origin-redirect-shell` (3/3)、`link-media-scope` (1/1)、`tabs-tab-stops` (4/4)；另 `inline-positioning-regressions` 提升至 **6/7 PASS**。
- **Phase 1405**：`container-queries` (2/2)、`flex-wrap-stretch-fit` (2/2)、`intrinsic-sizing` (4/4)、`navigator-user-agent-data` (3/3)、`svg-anchor-xlink-href` (1/1)、`terminal-selection-after-navigation` (1/1)、`svg-ratio-sizing` (1/1)、`same-document-origin` (2/2)、`svg-shape-client-rect` (1/1)。
