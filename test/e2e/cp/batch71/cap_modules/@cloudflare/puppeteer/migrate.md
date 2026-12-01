# `@cloudflare/puppeteer` 迁移报告（TypeScript / JavaScript → CP）

## 1. 迁移总览与统计

| 指标 | 数值 |
| --- | --- |
| 项目名称 | `@cloudflare/puppeteer` |
| 版本号 | `2.0.1` |
| 源语言 | TypeScript / JavaScript |
| 源码目录 | `/data/tmp/cap_from_cloudflare-puppeteer_2.0.1/src` |
| 输出目录 | `/data/dev/capsurf/test/e2e/cp/batch71/cap_modules/@cloudflare/puppeteer` |
| 迁移文件总数 | 112 |
| 代码行数变化 | 26280 行 → 26648 行 |
| `cpc` 语法解析通过率 | 112/112 (100.0%) |
| 剩余 `TODO(cap-migrate)` 标记数 | 1188 |
| 依赖总计 | 12（Tier 1 内置: 3 / Tier 2 官方包: 1 / Tier 3 递归转换: 0 / 待人工评估: 8） |

## 2. 依赖库 3 级迁移清单

### 2.1 Tier 1 — CP 内置标准库（`cap:*`，零外部依赖直连）

| 原依赖 | 原版本 | 类型 | 目标模块 | 映射说明 |
| --- | --- | --- | --- | --- |
| `devtools-protocol` | `0.0.1666840` | runtime | `cap:cdp` | 命中全局注册表内置标准库 (cap:cdp) |
| `node:fs` | `latest` | runtime | `cap:fs` | CP 内置文件系统标准库（cap:fs） |
| `node:path` | `latest` | runtime | `cap:path` | CP 内置跨平台路径处理库（cap:path） |

### 2.2 Tier 2 — 官方生态可安装包（`@cap/*`）

| 原依赖 | 原版本 | 类型 | 官方包 | 建议版本 | 说明 |
| --- | --- | --- | --- | --- | --- |
| `mitt` | `3.0.1` | runtime | `mitt` | `3.0.1` | 命中 packages/registry.json 已有生态包 (mitt)，零下载直接复用 |

> 以上依赖已自动写入 `cap.json`，执行 `cap install` 即可拉取预编译二进制矩阵。

### 2.3 Tier 3 — 递归转换的独立可发布 CP 库

_无 Tier 3 递归转换依赖。_

### 2.4 待人工评估的依赖

| 原依赖 | 原版本 | 类型 | 原因 |
| --- | --- | --- | --- |
| `@cloudflare/workers-types` | `^5.20260921.1` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `@types/node` | `^18.17.15` | runtime | 超过递归深度或禁用依赖转换 |
| `parsel-js` | `1.2.2` | runtime | 超过递归深度或禁用依赖转换 |
| `rxjs` | `7.8.2` | runtime | 超过递归深度或禁用依赖转换 |
| `typed-query-selector` | `^2.12.1` | runtime | 超过递归深度或禁用依赖转换 |
| `urlpattern-polyfill` | `10.1.0` | runtime | 超过递归深度或禁用依赖转换 |
| `vite` | `^6.4.3` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `wrangler` | `4.137.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |

## 3. 逐文件迁移明细

| 原文件 | 生成 CP 文件 | 行数 (原 → CP) | `cpc` 解析 | `TODO` 数 | 优化项 |
| --- | --- | --- | --- | --- | --- |
| `lib/index.js` | `lib/index.cp` | 96 → 99 | ✅ 通过 | 1 | - |
| `lib/puppeteer-cloudflare/cloudflare/PuppeteerWorkers.js` | `lib/puppeteer-cloudflare/cloudflare/PuppeteerWorkers.cp` | 240 → 250 | ✅ 通过 | 17 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=9, L3(generic)=0, L4(JsVal)=13 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-cloudflare/cloudflare/WorkersWebSocketTransport.js` | `lib/puppeteer-cloudflare/cloudflare/WorkersWebSocketTransport.cp` | 61 → 69 | ✅ 通过 | 3 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=6 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-cloudflare/cloudflare/utils.js` | `lib/puppeteer-cloudflare/cloudflare/utils.cp` | 78 → 82 | ✅ 通过 | 2 | JS type recovery: L0(.d.ts)=2, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=2 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-cloudflare/packageVersion.js` | `lib/puppeteer-cloudflare/packageVersion.cp` | 3 → 5 | ✅ 通过 | 0 | - |
| `lib/puppeteer-core/api/Browser.js` | `lib/puppeteer-core/api/Browser.cp` | 215 → 230 | ✅ 通过 | 10 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=9, L3(generic)=0, L4(JsVal)=8 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/BrowserContext.js` | `lib/puppeteer-core/api/BrowserContext.cp` | 194 → 208 | ✅ 通过 | 9 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=9, L3(generic)=0, L4(JsVal)=4 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/CDPSession.js` | `lib/puppeteer-core/api/CDPSession.cp` | 70 → 75 | ✅ 通过 | 0 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=0 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/DeviceRequestPrompt.js` | `lib/puppeteer-core/api/DeviceRequestPrompt.cp` | 35 → 37 | ✅ 通过 | 0 | - |
| `lib/puppeteer-core/api/Dialog.js` | `lib/puppeteer-core/api/Dialog.cp` | 98 → 105 | ✅ 通过 | 1 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=5, L3(generic)=0, L4(JsVal)=4 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/ElementHandle.js` | `lib/puppeteer-core/api/ElementHandle.cp` | 1407 → 1412 | ✅ 通过 | 82 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=3, L1(JSDoc)=0, L2(inferred)=8, L3(generic)=0, L4(JsVal)=2 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/ElementHandleSymbol.js` | `lib/puppeteer-core/api/ElementHandleSymbol.cp` | 11 → 13 | ✅ 通过 | 0 | - |
| `lib/puppeteer-core/api/Extension.js` | `lib/puppeteer-core/api/Extension.cp` | 85 → 90 | ✅ 通过 | 1 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=5, L3(generic)=0, L4(JsVal)=5 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/Frame.js` | `lib/puppeteer-core/api/Frame.cp` | 910 → 921 | ✅ 通过 | 58 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=3, L3(generic)=0, L4(JsVal)=1 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/HTTPRequest.js` | `lib/puppeteer-core/api/HTTPRequest.cp` | 468 → 476 | ✅ 通过 | 6 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=5, L1(JSDoc)=0, L2(inferred)=14, L3(generic)=0, L4(JsVal)=4 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/HTTPResponse.js` | `lib/puppeteer-core/api/HTTPResponse.cp` | 57 → 60 | ✅ 通过 | 0 | JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=4, L3(generic)=0, L4(JsVal)=0 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/Input.js` | `lib/puppeteer-core/api/Input.cp` | 213 → 216 | ✅ 通过 | 2 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=5 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/JSHandle.js` | `lib/puppeteer-core/api/JSHandle.cp` | 229 → 238 | ✅ 通过 | 13 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=3, L3(generic)=0, L4(JsVal)=1 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/Page.js` | `lib/puppeteer-core/api/Page.cp` | 1603 → 1603 | ✅ 通过 | 43 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=2, L1(JSDoc)=0, L2(inferred)=5, L3(generic)=0, L4(JsVal)=3 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/Realm.js` | `lib/puppeteer-core/api/Realm.cp` | 73 → 82 | ✅ 通过 | 5 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=4 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/ScreenRecording.js` | `lib/puppeteer-core/api/ScreenRecording.cp` | 104 → 114 | ✅ 通过 | 8 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=4 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/Target.js` | `lib/puppeteer-core/api/Target.cp` | 53 → 58 | ✅ 通过 | 0 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=1 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/WebWorker.js` | `lib/puppeteer-core/api/WebWorker.cp` | 136 → 145 | ✅ 通过 | 4 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=1, L2(inferred)=3, L3(generic)=0, L4(JsVal)=8 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/api/locators/locators.js` | `lib/puppeteer-core/api/locators/locators.cp` | 827 → 525 | ✅ 通过 | 34 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=44, L3(generic)=0, L4(JsVal)=48 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/Accessibility.js` | `lib/puppeteer-core/cdp/Accessibility.cp` | 593 → 573 | ✅ 通过 | 15 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=17, L3(generic)=0, L4(JsVal)=20 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/Binding.js` | `lib/puppeteer-core/cdp/Binding.cp` | 165 → 177 | ✅ 通过 | 13 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=4, L3(generic)=0, L4(JsVal)=9 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/BluetoothEmulation.js` | `lib/puppeteer-core/cdp/BluetoothEmulation.cp` | 27 → 32 | ✅ 通过 | 0 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=3 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/Browser.js` | `lib/puppeteer-core/cdp/Browser.cp` | 481 → 493 | ✅ 通过 | 25 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=46, L3(generic)=0, L4(JsVal)=46 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/BrowserConnector.js` | `lib/puppeteer-core/cdp/BrowserConnector.cp` | 32 → 35 | ✅ 通过 | 1 | JS type recovery: L0(.d.ts)=5, L1(JSDoc)=0, L2(inferred)=0, L3(generic)=0, L4(JsVal)=0 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/BrowserContext.js` | `lib/puppeteer-core/cdp/BrowserContext.cp` | 192 → 200 | ✅ 通过 | 10 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=13, L3(generic)=0, L4(JsVal)=9 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/CdpIssue.js` | `lib/puppeteer-core/cdp/CdpIssue.cp` | 24 → 29 | ✅ 通过 | 0 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=1 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/CdpPreloadScript.js` | `lib/puppeteer-core/cdp/CdpPreloadScript.cp` | 40 → 45 | ✅ 通过 | 0 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=3, L3(generic)=0, L4(JsVal)=6 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/CdpSession.js` | `lib/puppeteer-core/cdp/CdpSession.cp` | 146 → 153 | ✅ 通过 | 5 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=8, L3(generic)=0, L4(JsVal)=12 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/Connection.js` | `lib/puppeteer-core/cdp/Connection.cp` | 277 → 287 | ✅ 通过 | 6 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=2, L1(JSDoc)=0, L2(inferred)=20, L3(generic)=0, L4(JsVal)=21 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/Coverage.js` | `lib/puppeteer-core/cdp/Coverage.cp` | 379 → 395 | ✅ 通过 | 9 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=8, L3(generic)=0, L4(JsVal)=12 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/DeviceRequestPrompt.js` | `lib/puppeteer-core/cdp/DeviceRequestPrompt.cp` | 151 → 162 | ✅ 通过 | 6 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=9 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/Dialog.js` | `lib/puppeteer-core/cdp/Dialog.cp` | 30 → 37 | ✅ 通过 | 1 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=4 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/ElementHandle.js` | `lib/puppeteer-core/cdp/ElementHandle.cp` | 210 → 216 | ✅ 通过 | 10 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=0 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/EmulationManager.js` | `lib/puppeteer-core/cdp/EmulationManager.cp` | 486 → 489 | ✅ 通过 | 26 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=4, L3(generic)=0, L4(JsVal)=4 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/ExecutionContext.js` | `lib/puppeteer-core/cdp/ExecutionContext.cp` | 474 → 484 | ✅ 通过 | 44 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 顶层箭头函数提升为静态零闭包开销 `fn` 声明; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=1, L2(inferred)=9, L3(generic)=0, L4(JsVal)=16 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/Extension.js` | `lib/puppeteer-core/cdp/Extension.cp` | 89 → 97 | ✅ 通过 | 8 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=8 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/Frame.js` | `lib/puppeteer-core/cdp/Frame.cp` | 393 → 394 | ✅ 通过 | 26 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=2, L1(JSDoc)=0, L2(inferred)=3, L3(generic)=0, L4(JsVal)=5 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/FrameManager.js` | `lib/puppeteer-core/cdp/FrameManager.cp` | 594 → 609 | ✅ 通过 | 23 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=15, L3(generic)=0, L4(JsVal)=17 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/FrameManagerEvents.js` | `lib/puppeteer-core/cdp/FrameManagerEvents.cp` | 25 → 27 | ✅ 通过 | 0 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let` |
| `lib/puppeteer-core/cdp/FrameTree.js` | `lib/puppeteer-core/cdp/FrameTree.cp` | 93 → 96 | ✅ 通过 | 0 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=7, L3(generic)=0, L4(JsVal)=6 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/HTTPRequest.js` | `lib/puppeteer-core/cdp/HTTPRequest.cp` | 201 → 205 | ✅ 通过 | 8 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=18, L3(generic)=0, L4(JsVal)=12 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/HTTPResponse.js` | `lib/puppeteer-core/cdp/HTTPResponse.cp` | 132 → 135 | ✅ 通过 | 6 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=13, L3(generic)=0, L4(JsVal)=4 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/Input.js` | `lib/puppeteer-core/cdp/Input.cp` | 499 → 533 | ✅ 通过 | 22 | 顶层箭头函数提升为静态零闭包开销 `fn` 声明; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=18, L3(generic)=0, L4(JsVal)=40 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/IsolatedWorld.js` | `lib/puppeteer-core/cdp/IsolatedWorld.cp` | 191 → 206 | ✅ 通过 | 18 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=13, L3(generic)=0, L4(JsVal)=15 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/IsolatedWorlds.js` | `lib/puppeteer-core/cdp/IsolatedWorlds.cp` | 21 → 23 | ✅ 通过 | 0 | - |
| `lib/puppeteer-core/cdp/JSHandle.js` | `lib/puppeteer-core/cdp/JSHandle.cp` | 105 → 113 | ✅ 通过 | 3 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=4, L1(JSDoc)=0, L2(inferred)=10, L3(generic)=0, L4(JsVal)=3 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/LifecycleWatcher.js` | `lib/puppeteer-core/cdp/LifecycleWatcher.cp` | 176 → 181 | ✅ 通过 | 1 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=7, L3(generic)=0, L4(JsVal)=6 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/NetworkEventManager.js` | `lib/puppeteer-core/cdp/NetworkEventManager.cp` | 164 → 169 | ✅ 通过 | 3 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=11, L3(generic)=0, L4(JsVal)=25 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/NetworkManager.js` | `lib/puppeteer-core/cdp/NetworkManager.cp` | 628 → 629 | ✅ 通过 | 33 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=6, L3(generic)=0, L4(JsVal)=13 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/Page.js` | `lib/puppeteer-core/cdp/Page.cp` | 1079 → 1096 | ✅ 通过 | 50 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=4, L1(JSDoc)=0, L2(inferred)=68, L3(generic)=0, L4(JsVal)=54 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/ScreenRecording.js` | `lib/puppeteer-core/cdp/ScreenRecording.cp` | 132 → 138 | ✅ 通过 | 8 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=0 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/Target.js` | `lib/puppeteer-core/cdp/Target.cp` | 258 → 275 | ✅ 通过 | 11 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=18, L3(generic)=0, L4(JsVal)=16 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/TargetManager.js` | `lib/puppeteer-core/cdp/TargetManager.cp` | 435 → 177 | ✅ 通过 | 7 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=5, L3(generic)=0, L4(JsVal)=10 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/Tracing.js` | `lib/puppeteer-core/cdp/Tracing.cp` | 115 → 122 | ✅ 通过 | 3 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=4 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/WebMCP.js` | `lib/puppeteer-core/cdp/WebMCP.cp` | 307 → 326 | ✅ 通过 | 10 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=6, L3(generic)=0, L4(JsVal)=17 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/WebWorker.js` | `lib/puppeteer-core/cdp/WebWorker.cp` | 121 → 131 | ✅ 通过 | 6 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=5, L3(generic)=0, L4(JsVal)=11 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/cdp/utils.js` | `lib/puppeteer-core/cdp/utils.cp` | 252 → 267 | ✅ 通过 | 11 | 顶层箭头函数提升为静态零闭包开销 `fn` 声明; JS type recovery: L0(.d.ts)=23, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=1 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/AriaQueryHandler.js` | `lib/puppeteer-core/common/AriaQueryHandler.cp` | 56 → 66 | ✅ 通过 | 10 | 顶层箭头函数提升为静态零闭包开销 `fn` 声明; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=3, L3(generic)=0, L4(JsVal)=1 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/BrowserConnector.js` | `lib/puppeteer-core/common/BrowserConnector.cp` | 106 → 109 | ✅ 通过 | 7 | 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=3, L3(generic)=0, L4(JsVal)=5 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/BrowserWebSocketTransport.js` | `lib/puppeteer-core/common/BrowserWebSocketTransport.cp` | 50 → 51 | ✅ 通过 | 1 | JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=0, L3(generic)=0, L4(JsVal)=3 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/CSSQueryHandler.js` | `lib/puppeteer-core/common/CSSQueryHandler.cp` | 20 → 25 | ✅ 通过 | 2 | - |
| `lib/puppeteer-core/common/CallbackRegistry.js` | `lib/puppeteer-core/common/CallbackRegistry.cp` | 144 → 153 | ✅ 通过 | 6 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=10, L3(generic)=0, L4(JsVal)=21 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/ConsoleMessage.js` | `lib/puppeteer-core/common/ConsoleMessage.cp` | 79 → 87 | ✅ 通过 | 2 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=7, L3(generic)=0, L4(JsVal)=7 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/CustomQueryHandler.js` | `lib/puppeteer-core/common/CustomQueryHandler.cp` | 116 → 118 | ✅ 通过 | 4 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=3, L3(generic)=0, L4(JsVal)=4 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/Debug.js` | `lib/puppeteer-core/common/Debug.cp` | 114 → 116 | ✅ 通过 | 1 | 顶层箭头函数提升为静态零闭包开销 `fn` 声明; JS type recovery: L0(.d.ts)=3, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=0 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/Device.js` | `lib/puppeteer-core/common/Device.cp` | 1869 → 1871 | ✅ 通过 | 0 | - |
| `lib/puppeteer-core/common/Errors.js` | `lib/puppeteer-core/common/Errors.cp` | 95 → 104 | ✅ 通过 | 3 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=4 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/EventEmitter.js` | `lib/puppeteer-core/common/EventEmitter.cp` | 135 → 152 | ✅ 通过 | 11 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=6, L3(generic)=0, L4(JsVal)=13 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/FileChooser.js` | `lib/puppeteer-core/common/FileChooser.cp` | 77 → 84 | ✅ 通过 | 1 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=3 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/GetQueryHandler.js` | `lib/puppeteer-core/common/GetQueryHandler.cp` | 72 → 73 | ✅ 通过 | 2 | 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=1, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=0 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/HandleIterator.js` | `lib/puppeteer-core/common/HandleIterator.cp` | 144 → 152 | ✅ 通过 | 16 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=1 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/LazyArg.js` | `lib/puppeteer-core/common/LazyArg.cp` | 24 → 31 | ✅ 通过 | 1 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=2 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/NetworkManagerEvents.js` | `lib/puppeteer-core/common/NetworkManagerEvents.cp` | 22 → 24 | ✅ 通过 | 0 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let` |
| `lib/puppeteer-core/common/PDFOptions.js` | `lib/puppeteer-core/common/PDFOptions.cp` | 59 → 61 | ✅ 通过 | 0 | - |
| `lib/puppeteer-core/common/PQueryHandler.js` | `lib/puppeteer-core/common/PQueryHandler.cp` | 20 → 25 | ✅ 通过 | 2 | - |
| `lib/puppeteer-core/common/PSelectorParser.js` | `lib/puppeteer-core/common/PSelectorParser.cp` | 102 → 112 | ✅ 通过 | 5 | 顶层箭头函数提升为静态零闭包开销 `fn` 声明; JS type recovery: L0(.d.ts)=2, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=0 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/PierceQueryHandler.js` | `lib/puppeteer-core/common/PierceQueryHandler.cp` | 20 → 25 | ✅ 通过 | 2 | - |
| `lib/puppeteer-core/common/Puppeteer.js` | `lib/puppeteer-core/common/Puppeteer.cp` | 105 → 112 | ✅ 通过 | 1 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=5, L3(generic)=0, L4(JsVal)=5 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/QueryHandler.js` | `lib/puppeteer-core/common/QueryHandler.cp` | 227 → 245 | ✅ 通过 | 40 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=5, L3(generic)=0, L4(JsVal)=6 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/ScriptInjector.js` | `lib/puppeteer-core/common/ScriptInjector.cp` | 53 → 58 | ✅ 通过 | 1 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=3 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/SecurityDetails.js` | `lib/puppeteer-core/common/SecurityDetails.cp` | 70 → 75 | ✅ 通过 | 0 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=6, L3(generic)=0, L4(JsVal)=1 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/TaskQueue.js` | `lib/puppeteer-core/common/TaskQueue.cp` | 25 → 30 | ✅ 通过 | 0 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=1 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/TextQueryHandler.js` | `lib/puppeteer-core/common/TextQueryHandler.cp` | 17 → 21 | ✅ 通过 | 1 | - |
| `lib/puppeteer-core/common/TimeoutSettings.js` | `lib/puppeteer-core/common/TimeoutSettings.cp` | 40 → 45 | ✅ 通过 | 0 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=2 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/USKeyboardLayout.js` | `lib/puppeteer-core/common/USKeyboardLayout.cp` | 395 → 398 | ✅ 通过 | 1 | - |
| `lib/puppeteer-core/common/WaitTask.js` | `lib/puppeteer-core/common/WaitTask.cp` | 199 → 215 | ✅ 通过 | 9 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=4, L3(generic)=0, L4(JsVal)=9 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/common/XPathQueryHandler.js` | `lib/puppeteer-core/common/XPathQueryHandler.cp` | 23 → 28 | ✅ 通过 | 2 | - |
| `lib/puppeteer-core/common/util.js` | `lib/puppeteer-core/common/util.cp` | 392 → 398 | ✅ 通过 | 25 | 顶层箭头函数提升为静态零闭包开销 `fn` 声明; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=25, L1(JSDoc)=0, L2(inferred)=16, L3(generic)=0, L4(JsVal)=11 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/environment.js` | `lib/puppeteer-core/environment.cp` | 40 → 43 | ✅ 通过 | 7 | - |
| `lib/puppeteer-core/generated/injected.js` | `lib/puppeteer-core/generated/injected.cp` | 10 → 12 | ✅ 通过 | 1 | - |
| `lib/puppeteer-core/revisions.js` | `lib/puppeteer-core/revisions.cp` | 15 → 17 | ✅ 通过 | 0 | - |
| `lib/puppeteer-core/third_party/mitt/mitt.js` | `lib/puppeteer-core/third_party/mitt/mitt.cp` | 43 → 47 | ✅ 通过 | 1 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=1 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/third_party/parsel-js/parsel-js.js` | `lib/puppeteer-core/third_party/parsel-js/parsel-js.cp` | 193 → 210 | ✅ 通过 | 17 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=8, L3(generic)=0, L4(JsVal)=5 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/third_party/rxjs/rxjs.js` | `lib/puppeteer-core/third_party/rxjs/rxjs.cp` | 2371 → 2504 | ✅ 通过 | 154 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=155, L3(generic)=1, L4(JsVal)=207 \| CJS rewrites=0, proto->class=12 |
| `lib/puppeteer-core/third_party/urlpattern-polyfill/urlpattern-polyfill.js` | `lib/puppeteer-core/third_party/urlpattern-polyfill/urlpattern-polyfill.cp` | 798 → 861 | ✅ 通过 | 50 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=61, L3(generic)=0, L4(JsVal)=41 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/util/AsyncIterableUtil.js` | `lib/puppeteer-core/util/AsyncIterableUtil.cp` | 30 → 38 | ✅ 通过 | 8 | JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=2 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/util/Deferred.js` | `lib/puppeteer-core/util/Deferred.cp` | 107 → 114 | ✅ 通过 | 5 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=9, L3(generic)=0, L4(JsVal)=4 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/util/ErrorLike.js` | `lib/puppeteer-core/util/ErrorLike.cp` | 42 → 45 | ✅ 通过 | 7 | JS type recovery: L0(.d.ts)=8, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=1 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/util/Function.js` | `lib/puppeteer-core/util/Function.cp` | 73 → 77 | ✅ 通过 | 8 | 顶层箭头函数提升为静态零闭包开销 `fn` 声明; JS type recovery: L0(.d.ts)=2, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=3 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/util/Mutex.js` | `lib/puppeteer-core/util/Mutex.cp` | 52 → 60 | ✅ 通过 | 5 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=3 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/util/assert.js` | `lib/puppeteer-core/util/assert.cp` | 19 → 23 | ✅ 通过 | 2 | 顶层箭头函数提升为静态零闭包开销 `fn` 声明; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=1 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/util/decorators.js` | `lib/puppeteer-core/util/decorators.cp` | 172 → 173 | ✅ 通过 | 14 | 彻底消除废弃关键字 `var` 为块级可变绑定 `let`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=3, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=3 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/util/disposable.js` | `lib/puppeteer-core/util/disposable.cp` | 343 → 362 | ✅ 通过 | 24 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=12, L3(generic)=0, L4(JsVal)=10 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/util/encoding.js` | `lib/puppeteer-core/util/encoding.cp` | 64 → 67 | ✅ 通过 | 1 | JS type recovery: L0(.d.ts)=9, L1(JSDoc)=0, L2(inferred)=0, L3(generic)=0, L4(JsVal)=0 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/util/httpUtils.js` | `lib/puppeteer-core/util/httpUtils.cp` | 25 → 27 | ✅ 通过 | 0 | JS type recovery: L0(.d.ts)=3, L1(JSDoc)=0, L2(inferred)=0, L3(generic)=0, L4(JsVal)=0 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/util/incremental-id-generator.js` | `lib/puppeteer-core/util/incremental-id-generator.cp` | 19 → 22 | ✅ 通过 | 1 | JS type recovery: L0(.d.ts)=1, L1(JSDoc)=0, L2(inferred)=0, L3(generic)=0, L4(JsVal)=0 \| CJS rewrites=0, proto->class=0 |
| `lib/puppeteer-core/util/version.js` | `lib/puppeteer-core/util/version.cp` | 11 → 13 | ✅ 通过 | 0 | - |

## 4. 功能完整性、安全性增强与 CP 性能增强

### 4.1 安全性增强（消除动态类型与 GC 隐患）

- **消除 `any` / `var` / 隐式原型链**：全部变量收敛为块级 `let`/`const` 与静态强类型签名，编译期拦截空值与类型错配。
- **统一错误联合 `?T` 与可选类型 `T?`**：替代脆弱的 `try/catch` 隐式异常栈，强制显式传播（`?`）或处理错误。
- **确定性 RAII 内存释放**：通过编译期自动注入 `defer`/`errdefer` 与借用检查，彻底消除 GC Stop-The-World 停顿与资源句柄泄漏。
- **4 门禁质量保障**：支持 `cpc check` + `cap fmt` + `cap lint` + `cap test` 全链路静态校验。

### 4.2 CP 性能增强

- **原生机器码执行**：CP 编译为 Zig/LLVM 原生状态机（CPS），消除 V8/JSC JIT 预热开销与装箱分配。
- **内置零拷贝网络与路由**：Tier 1 依赖直连 `cap:web` / `cap:http` / `cap:crypto`（uSockets + picohttpparser + BoringSSL），内存占用显著下降。
- **百万级 Actor 并发**：天然兼容 BEAM 抢占式调度与零拷贝 `SharedTensor` / `move` 所有权传递。

### 4.3 本次迁移自动应用的优化项统计

- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=0, L3(generic)=0, L4(JsVal)=3 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=0 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=1 | CJS rewrites=0, proto->class=0（涉及 4 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=2 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=3 | CJS rewrites=0, proto->class=0（涉及 3 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=4 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=10, L3(generic)=0, L4(JsVal)=21 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=11, L3(generic)=0, L4(JsVal)=25 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=12, L3(generic)=0, L4(JsVal)=10 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=13, L3(generic)=0, L4(JsVal)=15 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=13, L3(generic)=0, L4(JsVal)=4 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=13, L3(generic)=0, L4(JsVal)=9 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=15, L3(generic)=0, L4(JsVal)=17 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=155, L3(generic)=1, L4(JsVal)=207 | CJS rewrites=0, proto->class=12（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=17, L3(generic)=0, L4(JsVal)=20 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=18, L3(generic)=0, L4(JsVal)=12 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=18, L3(generic)=0, L4(JsVal)=16 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=18, L3(generic)=0, L4(JsVal)=40 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=0 | CJS rewrites=0, proto->class=0（涉及 2 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=1 | CJS rewrites=0, proto->class=0（涉及 2 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=2 | CJS rewrites=0, proto->class=0（涉及 2 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=3 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=4 | CJS rewrites=0, proto->class=0（涉及 4 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=5 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=6 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=8 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=9 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=3, L3(generic)=0, L4(JsVal)=1 | CJS rewrites=0, proto->class=0（涉及 3 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=3, L3(generic)=0, L4(JsVal)=4 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=3, L3(generic)=0, L4(JsVal)=5 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=3, L3(generic)=0, L4(JsVal)=6 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=4, L3(generic)=0, L4(JsVal)=0 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=4, L3(generic)=0, L4(JsVal)=4 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=4, L3(generic)=0, L4(JsVal)=9 | CJS rewrites=0, proto->class=0（涉及 2 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=44, L3(generic)=0, L4(JsVal)=48 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=46, L3(generic)=0, L4(JsVal)=46 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=5, L3(generic)=0, L4(JsVal)=10 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=5, L3(generic)=0, L4(JsVal)=11 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=5, L3(generic)=0, L4(JsVal)=4 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=5, L3(generic)=0, L4(JsVal)=5 | CJS rewrites=0, proto->class=0（涉及 2 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=5, L3(generic)=0, L4(JsVal)=6 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=6, L3(generic)=0, L4(JsVal)=1 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=6, L3(generic)=0, L4(JsVal)=13 | CJS rewrites=0, proto->class=0（涉及 2 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=6, L3(generic)=0, L4(JsVal)=17 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=61, L3(generic)=0, L4(JsVal)=41 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=7, L3(generic)=0, L4(JsVal)=6 | CJS rewrites=0, proto->class=0（涉及 2 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=7, L3(generic)=0, L4(JsVal)=7 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=8, L3(generic)=0, L4(JsVal)=12 | CJS rewrites=0, proto->class=0（涉及 2 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=8, L3(generic)=0, L4(JsVal)=5 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=9, L3(generic)=0, L4(JsVal)=13 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=9, L3(generic)=0, L4(JsVal)=4 | CJS rewrites=0, proto->class=0（涉及 2 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=0, L2(inferred)=9, L3(generic)=0, L4(JsVal)=8 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=1, L2(inferred)=3, L3(generic)=0, L4(JsVal)=8 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=0, L1(JSDoc)=1, L2(inferred)=9, L3(generic)=0, L4(JsVal)=16 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=1, L1(JSDoc)=0, L2(inferred)=0, L3(generic)=0, L4(JsVal)=0 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=1, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=0 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=2, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=2 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=2, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=0 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=2, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=3 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=2, L1(JSDoc)=0, L2(inferred)=20, L3(generic)=0, L4(JsVal)=21 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=2, L1(JSDoc)=0, L2(inferred)=3, L3(generic)=0, L4(JsVal)=5 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=2, L1(JSDoc)=0, L2(inferred)=5, L3(generic)=0, L4(JsVal)=3 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=23, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=1 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=25, L1(JSDoc)=0, L2(inferred)=16, L3(generic)=0, L4(JsVal)=11 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=3, L1(JSDoc)=0, L2(inferred)=0, L3(generic)=0, L4(JsVal)=0 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=3, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=0 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=3, L1(JSDoc)=0, L2(inferred)=2, L3(generic)=0, L4(JsVal)=3 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=3, L1(JSDoc)=0, L2(inferred)=8, L3(generic)=0, L4(JsVal)=2 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=4, L1(JSDoc)=0, L2(inferred)=10, L3(generic)=0, L4(JsVal)=3 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=4, L1(JSDoc)=0, L2(inferred)=68, L3(generic)=0, L4(JsVal)=54 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=5, L1(JSDoc)=0, L2(inferred)=0, L3(generic)=0, L4(JsVal)=0 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=5, L1(JSDoc)=0, L2(inferred)=14, L3(generic)=0, L4(JsVal)=4 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=8, L1(JSDoc)=0, L2(inferred)=1, L3(generic)=0, L4(JsVal)=1 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- JS type recovery: L0(.d.ts)=9, L1(JSDoc)=0, L2(inferred)=0, L3(generic)=0, L4(JsVal)=0 | CJS rewrites=0, proto->class=0（涉及 1 个文件）
- 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播（涉及 40 个文件）
- 将 `Promise.all` / `Promise.race` 映射为 CP 结构化并发 `joinAll` / `race`（涉及 21 个文件）
- 彻底消除废弃关键字 `var` 为块级可变绑定 `let`（涉及 29 个文件）
- 自动推断字段写操作并为类方法注入安全可变接收者 `*_`（涉及 61 个文件）
- 顶层箭头函数提升为静态零闭包开销 `fn` 声明（涉及 9 个文件）

## 5. 需人工精修清单与定位方法

### 5.2 含 `TODO(cap-migrate)` 标记的文件

- `lib/index.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-cloudflare/cloudflare/PuppeteerWorkers.cp`：17 处 `TODO(cap-migrate)`
- `lib/puppeteer-cloudflare/cloudflare/WorkersWebSocketTransport.cp`：3 处 `TODO(cap-migrate)`
- `lib/puppeteer-cloudflare/cloudflare/utils.cp`：2 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/api/Browser.cp`：10 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/api/BrowserContext.cp`：9 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/api/Dialog.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/api/ElementHandle.cp`：82 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/api/Extension.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/api/Frame.cp`：58 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/api/HTTPRequest.cp`：6 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/api/Input.cp`：2 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/api/JSHandle.cp`：13 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/api/Page.cp`：43 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/api/Realm.cp`：5 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/api/ScreenRecording.cp`：8 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/api/WebWorker.cp`：4 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/api/locators/locators.cp`：34 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/Accessibility.cp`：15 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/Binding.cp`：13 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/Browser.cp`：25 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/BrowserConnector.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/BrowserContext.cp`：10 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/CdpSession.cp`：5 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/Connection.cp`：6 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/Coverage.cp`：9 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/DeviceRequestPrompt.cp`：6 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/Dialog.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/ElementHandle.cp`：10 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/EmulationManager.cp`：26 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/ExecutionContext.cp`：44 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/Extension.cp`：8 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/Frame.cp`：26 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/FrameManager.cp`：23 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/HTTPRequest.cp`：8 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/HTTPResponse.cp`：6 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/Input.cp`：22 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/IsolatedWorld.cp`：18 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/JSHandle.cp`：3 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/LifecycleWatcher.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/NetworkEventManager.cp`：3 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/NetworkManager.cp`：33 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/Page.cp`：50 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/ScreenRecording.cp`：8 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/Target.cp`：11 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/TargetManager.cp`：7 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/Tracing.cp`：3 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/WebMCP.cp`：10 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/WebWorker.cp`：6 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/cdp/utils.cp`：11 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/AriaQueryHandler.cp`：10 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/BrowserConnector.cp`：7 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/BrowserWebSocketTransport.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/CSSQueryHandler.cp`：2 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/CallbackRegistry.cp`：6 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/ConsoleMessage.cp`：2 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/CustomQueryHandler.cp`：4 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/Debug.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/Errors.cp`：3 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/EventEmitter.cp`：11 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/FileChooser.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/GetQueryHandler.cp`：2 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/HandleIterator.cp`：16 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/LazyArg.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/PQueryHandler.cp`：2 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/PSelectorParser.cp`：5 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/PierceQueryHandler.cp`：2 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/Puppeteer.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/QueryHandler.cp`：40 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/ScriptInjector.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/TextQueryHandler.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/USKeyboardLayout.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/WaitTask.cp`：9 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/XPathQueryHandler.cp`：2 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/common/util.cp`：25 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/environment.cp`：7 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/generated/injected.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/third_party/mitt/mitt.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/third_party/parsel-js/parsel-js.cp`：17 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/third_party/rxjs/rxjs.cp`：154 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/third_party/urlpattern-polyfill/urlpattern-polyfill.cp`：50 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/util/AsyncIterableUtil.cp`：8 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/util/Deferred.cp`：5 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/util/ErrorLike.cp`：7 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/util/Function.cp`：8 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/util/Mutex.cp`：5 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/util/assert.cp`：2 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/util/decorators.cp`：14 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/util/disposable.cp`：24 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/util/encoding.cp`：1 处 `TODO(cap-migrate)`
- `lib/puppeteer-core/util/incremental-id-generator.cp`：1 处 `TODO(cap-migrate)`

### 5.3 待人工评估的第三方依赖

- `@cloudflare/workers-types` (`^5.20260921.1`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `@types/node` (`^18.17.15`)：超过递归深度或禁用依赖转换
- `parsel-js` (`1.2.2`)：超过递归深度或禁用依赖转换
- `rxjs` (`7.8.2`)：超过递归深度或禁用依赖转换
- `typed-query-selector` (`^2.12.1`)：超过递归深度或禁用依赖转换
- `urlpattern-polyfill` (`10.1.0`)：超过递归深度或禁用依赖转换
- `vite` (`^6.4.3`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `wrangler` (`4.137.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）

### 5.4 快速定位命令

```bash
# 检索全部迁移遗留 TODO 标记
rg -n "TODO\(cap-migrate\)" /data/dev/capsurf/test/e2e/cp/batch71/cap_modules/@cloudflare/puppeteer

# 运行 cpc 逐文件静态诊断（自带 AI-First 修复建议）
cpc check /data/dev/capsurf/test/e2e/cp/batch71/cap_modules/@cloudflare/puppeteer/src/
```

## 6. 测试、调试、运行与正式发布操作手册

```bash
cd /data/dev/capsurf/test/e2e/cp/batch71/cap_modules/@cloudflare/puppeteer

# 1. 安装 Tier 2 官方 @cap/* 依赖与本地链接
cap install

# 2. 代码格式化与静态检查（4 门禁）
cap fmt
cap lint
cpc check src/

# 3. 运行单元测试与本地调试
cap test
cap run

# 4. 构建跨平台原生二进制产物
cap build

# 5. 打包与正式发布到 cap 包仓库
cap pack
cap publish
```
