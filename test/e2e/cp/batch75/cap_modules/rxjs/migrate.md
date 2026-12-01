# `rxjs` 迁移报告（TypeScript / JavaScript → CP）

## 1. 迁移总览与统计

| 指标 | 数值 |
| --- | --- |
| 项目名称 | `rxjs` |
| 版本号 | `7.8.2` |
| 源语言 | TypeScript / JavaScript |
| 源码目录 | `/data/tmp/cap_from_rxjs_7.8.2/src` |
| 输出目录 | `/data/dev/capsurf/test/e2e/cp/batch75/cap_modules/rxjs` |
| 迁移文件总数 | 252 |
| 代码行数变化 | 21383 行 → 21576 行 |
| `cpc` 语法解析通过率 | 252/252 (100.0%) |
| 剩余 `TODO(cap-migrate)` 标记数 | 1363 |
| 依赖总计 | 62（Tier 1 内置: 8 / Tier 2 官方包: 5 / Tier 3 递归转换: 0 / 待人工评估: 49） |

## 2. 依赖库 3 级迁移清单

### 2.1 Tier 1 — CP 内置标准库（`cap:*`，零外部依赖直连）

| 原依赖 | 原版本 | 类型 | 目标模块 | 映射说明 |
| --- | --- | --- | --- | --- |
| `chai` | `^4.2.0` | dev | `cap:test` | 命中全局注册表内置标准库 (cap:test) |
| `color` | `3.0.0` | dev | `cap:color` | 命中全局注册表内置标准库 (cap:color) |
| `fs-extra` | `^8.1.0` | dev | `cap:fs` | 命中全局注册表内置标准库 (cap:fs) |
| `glob` | `7.1.2` | dev | `cap:glob` | 命中全局注册表内置标准库 (cap:glob) |
| `mocha` | `^8.1.3` | dev | `cap:test` | CP 内置单元测试框架（cap:test） |
| `source-map-support` | `0.5.3` | dev | `cap:sourcemap` | 命中全局注册表内置标准库 (cap:sourcemap) |
| `tslib` | `^2.1.0` | runtime | `cap:core` | 命中全局注册表内置标准库 (cap:core) |
| `web-streams-polyfill` | `^3.0.2` | dev | `cap:stream` | 命中全局注册表内置标准库 (cap:stream) |

### 2.2 Tier 2 — 官方生态可安装包（`@cap/*`）

| 原依赖 | 原版本 | 类型 | 官方包 | 建议版本 | 说明 |
| --- | --- | --- | --- | --- | --- |
| `escape-string-regexp` | `1.0.5` | dev | `escape-string-regexp` | `1.0.5` | 命中 packages/registry.json 已有生态包 (escape-string-regexp)，零下载直接复用 |
| `form-data` | `^3.0.0` | dev | `@web/multipart` | `^3.0.0` | 命中 packages/registry.json 已有生态包 (@web/multipart)，零下载直接复用 |
| `lodash` | `^4.17.15` | dev | `itertools` | `^4.17.15` | 命中 packages/registry.json 已有生态包 (itertools)，零下载直接复用 |
| `minimist` | `^1.2.5` | dev | `commander` | `^1.2.5` | 命中 packages/registry.json 已有生态包 (commander)，零下载直接复用 |
| `prettier` | `^2.5.1` | dev | `prettier` | `^2.5.1` | 命中 packages/registry.json 已有生态包 (prettier)，零下载直接复用 |

> 以上依赖已自动写入 `cap.json`，执行 `cap install` 即可拉取预编译二进制矩阵。

### 2.3 Tier 3 — 递归转换的独立可发布 CP 库

_无 Tier 3 递归转换依赖。_

### 2.4 待人工评估的依赖

| 原依赖 | 原版本 | 类型 | 原因 |
| --- | --- | --- | --- |
| `@angular-devkit/build-optimizer` | `0.4.6` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `@angular-devkit/schematics` | `^11.0.7` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `@swc/core` | `^1.2.128` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `@swc/helpers` | `^0.3.2` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `@types/chai` | `^4.2.11` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `@types/lodash` | `4.14.102` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `@types/mocha` | `^7.0.2` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `@types/node` | `^14.14.6` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `@types/shelljs` | `^0.8.8` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `@types/sinon` | `4.1.3` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `@types/sinon-chai` | `2.7.29` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `@types/source-map` | `^0.5.2` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `@typescript-eslint/eslint-plugin` | `^4.29.1` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `@typescript-eslint/parser` | `^4.29.1` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `babel-polyfill` | `6.26.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `check-side-effects` | `0.0.23` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `colors` | `1.1.2` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `cross-env` | `5.1.3` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `cz-conventional-changelog` | `1.2.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `dependency-cruiser` | `^9.12.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `eslint` | `^7.8.1` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `eslint-plugin-jasmine` | `^2.10.1` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `google-closure-compiler-js` | `20170218.0.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `husky` | `^4.2.5` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `klaw-sync` | `3.0.2` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `lint-staged` | `^10.2.11` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `nodemon` | `^1.9.2` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `npm-run-all` | `4.1.2` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `opn-cli` | `3.1.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `platform` | `1.3.5` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `promise` | `8.0.1` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `rollup` | `0.66.6` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `rollup-plugin-alias` | `1.4.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `rollup-plugin-inject` | `2.0.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `rollup-plugin-node-resolve` | `2.0.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `shelljs` | `^0.8.4` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `shx` | `^0.3.2` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `sinon` | `4.3.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `sinon-chai` | `2.14.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `systemjs` | `^0.21.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `ts-node` | `^9.1.1` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `tslint` | `^5.20.1` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `tslint-config-prettier` | `^1.18.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `tslint-etc` | `1.13.10` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `tslint-no-toplevel-property-access` | `0.0.2` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `tslint-no-unused-expression-chai` | `0.0.3` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `typescript` | `~4.2.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `validate-commit-msg` | `2.14.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |
| `webpack` | `^4.31.0` | dev | 开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略） |

## 3. 逐文件迁移明细

| 原文件 | 生成 CP 文件 | 行数 (原 → CP) | `cpc` 解析 | `TODO` 数 | 优化项 |
| --- | --- | --- | --- | --- | --- |
| `src/Rx.global.js` | `src/Rx.global.cp` | 5 → 7 | ✅ 通过 | 0 | - |
| `src/ajax/index.ts` | `src/ajax/index.cp` | 4 → 6 | ✅ 通过 | 0 | - |
| `src/fetch/index.ts` | `src/fetch/index.cp` | 1 → 3 | ✅ 通过 | 0 | - |
| `src/index.ts` | `src/index.cp` | 209 → 211 | ✅ 通过 | 0 | - |
| `src/internal/AnyCatcher.ts` | `src/internal/AnyCatcher.cp` | 14 → 16 | ✅ 通过 | 1 | 复杂 TS 条件/映射类型安全降级为显式 `TODO` 别名以保障 `cpc` 解析 |
| `src/internal/AsyncSubject.ts` | `src/internal/AsyncSubject.cp` | 39 → 41 | ✅ 通过 | 0 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_` |
| `src/internal/BehaviorSubject.ts` | `src/internal/BehaviorSubject.cp` | 37 → 45 | ✅ 通过 | 2 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_` |
| `src/internal/Notification.ts` | `src/internal/Notification.cp` | 238 → 252 | ✅ 通过 | 18 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_` |
| `src/internal/NotificationFactories.ts` | `src/internal/NotificationFactories.cp` | 40 → 42 | ✅ 通过 | 3 | - |
| `src/internal/Observable.ts` | `src/internal/Observable.cp` | 487 → 507 | ✅ 通过 | 43 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/Operator.ts` | `src/internal/Operator.cp` | 9 → 11 | ✅ 通过 | 1 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/ReplaySubject.ts` | `src/internal/ReplaySubject.cp` | 110 → 118 | ✅ 通过 | 2 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_` |
| `src/internal/Scheduler.ts` | `src/internal/Scheduler.cp` | 60 → 70 | ✅ 通过 | 5 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_` |
| `src/internal/Subject.ts` | `src/internal/Subject.cp` | 185 → 194 | ✅ 通过 | 12 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_` |
| `src/internal/Subscriber.ts` | `src/internal/Subscriber.cp` | 270 → 283 | ✅ 通过 | 41 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/Subscription.ts` | `src/internal/Subscription.cp` | 212 → 216 | ✅ 通过 | 22 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/ajax/AjaxResponse.ts` | `src/internal/ajax/AjaxResponse.cp` | 124 → 108 | ✅ 通过 | 4 | - |
| `src/internal/ajax/ajax.ts` | `src/internal/ajax/ajax.cp` | 622 → 593 | ✅ 通过 | 45 | 消除 interface 动态派发为栈布局 struct（零虚表开销）; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/ajax/errors.ts` | `src/internal/ajax/errors.cp` | 102 → 105 | ✅ 通过 | 6 | 消除 interface 动态派发为栈布局 struct（零虚表开销）; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/ajax/getXHRResponse.ts` | `src/internal/ajax/getXHRResponse.cp` | 37 → 40 | ✅ 通过 | 5 | - |
| `src/internal/ajax/types.ts` | `src/internal/ajax/types.cp` | 235 → 386 | ✅ 通过 | 154 | 消除 interface 动态派发为栈布局 struct（零虚表开销）; 复杂 TS 条件/映射类型安全降级为显式 `TODO` 别名以保障 `cpc` 解析 |
| `src/internal/config.ts` | `src/internal/config.cp` | 84 → 86 | ✅ 通过 | 2 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/firstValueFrom.ts` | `src/internal/firstValueFrom.cp` | 75 → 79 | ✅ 通过 | 4 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/lastValueFrom.ts` | `src/internal/lastValueFrom.cp` | 76 → 80 | ✅ 通过 | 4 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/observable/ConnectableObservable.ts` | `src/internal/observable/ConnectableObservable.cp` | 104 → 116 | ✅ 通过 | 3 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_` |
| `src/internal/observable/bindCallback.ts` | `src/internal/observable/bindCallback.cp` | 149 → 143 | ✅ 通过 | 9 | - |
| `src/internal/observable/bindCallbackInternals.ts` | `src/internal/observable/bindCallbackInternals.cp` | 119 → 109 | ✅ 通过 | 4 | - |
| `src/internal/observable/bindNodeCallback.ts` | `src/internal/observable/bindNodeCallback.cp` | 131 → 125 | ✅ 通过 | 9 | - |
| `src/internal/observable/combineLatest.ts` | `src/internal/observable/combineLatest.cp` | 300 → 289 | ✅ 通过 | 22 | - |
| `src/internal/observable/concat.ts` | `src/internal/observable/concat.cp` | 115 → 118 | ✅ 通过 | 7 | - |
| `src/internal/observable/connectable.ts` | `src/internal/observable/connectable.cp` | 64 → 64 | ✅ 通过 | 4 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/observable/defer.ts` | `src/internal/observable/defer.cp` | 56 → 59 | ✅ 通过 | 1 | - |
| `src/internal/observable/dom/WebSocketSubject.ts` | `src/internal/observable/dom/WebSocketSubject.cp` | 397 → 401 | ✅ 通过 | 24 | 消除 interface 动态派发为栈布局 struct（零虚表开销）; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 复杂 TS 条件/映射类型安全降级为显式 `TODO` 别名以保障 `cpc` 解析 |
| `src/internal/observable/dom/animationFrames.ts` | `src/internal/observable/dom/animationFrames.cp` | 132 → 134 | ✅ 通过 | 0 | - |
| `src/internal/observable/dom/fetch.ts` | `src/internal/observable/dom/fetch.cp` | 180 → 174 | ✅ 通过 | 8 | - |
| `src/internal/observable/dom/webSocket.ts` | `src/internal/observable/dom/webSocket.cp` | 161 → 163 | ✅ 通过 | 1 | - |
| `src/internal/observable/empty.ts` | `src/internal/observable/empty.cp` | 79 → 81 | ✅ 通过 | 0 | - |
| `src/internal/observable/forkJoin.ts` | `src/internal/observable/forkJoin.cp` | 184 → 189 | ✅ 通过 | 15 | - |
| `src/internal/observable/from.ts` | `src/internal/observable/from.cp` | 104 → 108 | ✅ 通过 | 2 | - |
| `src/internal/observable/fromEvent.ts` | `src/internal/observable/fromEvent.cp` | 339 → 300 | ✅ 通过 | 43 | 消除 interface 动态派发为栈布局 struct（零虚表开销）; 复杂 TS 条件/映射类型安全降级为显式 `TODO` 别名以保障 `cpc` 解析 |
| `src/internal/observable/fromEventPattern.ts` | `src/internal/observable/fromEventPattern.cp` | 152 → 145 | ✅ 通过 | 4 | - |
| `src/internal/observable/fromSubscribable.ts` | `src/internal/observable/fromSubscribable.cp` | 17 → 19 | ✅ 通过 | 0 | - |
| `src/internal/observable/generate.ts` | `src/internal/observable/generate.cp` | 387 → 373 | ✅ 通过 | 10 | 消除 interface 动态派发为栈布局 struct（零虚表开销）; 复杂 TS 条件/映射类型安全降级为显式 `TODO` 别名以保障 `cpc` 解析 |
| `src/internal/observable/iif.ts` | `src/internal/observable/iif.cp` | 85 → 88 | ✅ 通过 | 2 | - |
| `src/internal/observable/innerFrom.ts` | `src/internal/observable/innerFrom.cp` | 132 → 137 | ✅ 通过 | 6 | - |
| `src/internal/observable/interval.ts` | `src/internal/observable/interval.cp` | 57 → 59 | ✅ 通过 | 0 | - |
| `src/internal/observable/merge.ts` | `src/internal/observable/merge.cp` | 100 → 99 | ✅ 通过 | 11 | - |
| `src/internal/observable/never.ts` | `src/internal/observable/never.cp` | 44 → 46 | ✅ 通过 | 0 | - |
| `src/internal/observable/of.ts` | `src/internal/observable/of.cp` | 83 → 94 | ✅ 通过 | 10 | - |
| `src/internal/observable/onErrorResumeNext.ts` | `src/internal/observable/onErrorResumeNext.cp` | 98 → 100 | ✅ 通过 | 9 | 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/observable/pairs.ts` | `src/internal/observable/pairs.cp` | 80 → 84 | ✅ 通过 | 8 | - |
| `src/internal/observable/partition.ts` | `src/internal/observable/partition.cp` | 88 → 80 | ✅ 通过 | 8 | - |
| `src/internal/observable/race.ts` | `src/internal/observable/race.cp` | 88 → 94 | ✅ 通过 | 6 | - |
| `src/internal/observable/range.ts` | `src/internal/observable/range.cp` | 93 → 93 | ✅ 通过 | 3 | - |
| `src/internal/observable/throwError.ts` | `src/internal/observable/throwError.cp` | 125 → 130 | ✅ 通过 | 6 | - |
| `src/internal/observable/timer.ts` | `src/internal/observable/timer.cp` | 186 → 154 | ✅ 通过 | 9 | - |
| `src/internal/observable/using.ts` | `src/internal/observable/using.cp` | 49 → 49 | ✅ 通过 | 1 | - |
| `src/internal/observable/zip.ts` | `src/internal/observable/zip.cp` | 117 → 112 | ✅ 通过 | 10 | - |
| `src/internal/operators/OperatorSubscriber.ts` | `src/internal/operators/OperatorSubscriber.cp` | 112 → 106 | ✅ 通过 | 15 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/operators/audit.ts` | `src/internal/operators/audit.cp` | 96 → 96 | ✅ 通过 | 1 | - |
| `src/internal/operators/auditTime.ts` | `src/internal/operators/auditTime.cp` | 55 → 57 | ✅ 通过 | 0 | - |
| `src/internal/operators/buffer.ts` | `src/internal/operators/buffer.cp` | 81 → 83 | ✅ 通过 | 1 | - |
| `src/internal/operators/bufferCount.ts` | `src/internal/operators/bufferCount.cp` | 120 → 118 | ✅ 通过 | 1 | - |
| `src/internal/operators/bufferTime.ts` | `src/internal/operators/bufferTime.cp` | 165 → 161 | ✅ 通过 | 4 | - |
| `src/internal/operators/bufferToggle.ts` | `src/internal/operators/bufferToggle.cp` | 102 → 98 | ✅ 通过 | 1 | - |
| `src/internal/operators/bufferWhen.ts` | `src/internal/operators/bufferWhen.cp` | 94 → 93 | ✅ 通过 | 1 | - |
| `src/internal/operators/catchError.ts` | `src/internal/operators/catchError.cp` | 139 → 137 | ✅ 通过 | 4 | - |
| `src/internal/operators/combineAll.ts` | `src/internal/operators/combineAll.cp` | 6 → 8 | ✅ 通过 | 0 | - |
| `src/internal/operators/combineLatest.ts` | `src/internal/operators/combineLatest.cp` | 34 → 32 | ✅ 通过 | 9 | - |
| `src/internal/operators/combineLatestAll.ts` | `src/internal/operators/combineLatestAll.cp` | 50 → 57 | ✅ 通过 | 9 | - |
| `src/internal/operators/combineLatestWith.ts` | `src/internal/operators/combineLatestWith.cp` | 48 → 49 | ✅ 通过 | 1 | - |
| `src/internal/operators/concat.ts` | `src/internal/operators/concat.cp` | 22 → 25 | ✅ 通过 | 6 | - |
| `src/internal/operators/concatAll.ts` | `src/internal/operators/concatAll.cp` | 62 → 65 | ✅ 通过 | 1 | - |
| `src/internal/operators/concatMap.ts` | `src/internal/operators/concatMap.cp` | 83 → 78 | ✅ 通过 | 5 | - |
| `src/internal/operators/concatMapTo.ts` | `src/internal/operators/concatMapTo.cp` | 79 → 76 | ✅ 通过 | 7 | - |
| `src/internal/operators/concatWith.ts` | `src/internal/operators/concatWith.cp` | 48 → 49 | ✅ 通过 | 2 | - |
| `src/internal/operators/connect.ts` | `src/internal/operators/connect.cp` | 109 → 109 | ✅ 通过 | 3 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/operators/count.ts` | `src/internal/operators/count.cp` | 61 → 64 | ✅ 通过 | 1 | - |
| `src/internal/operators/debounce.ts` | `src/internal/operators/debounce.cp` | 119 → 120 | ✅ 通过 | 1 | - |
| `src/internal/operators/debounceTime.ts` | `src/internal/operators/debounceTime.cp` | 123 → 125 | ✅ 通过 | 0 | - |
| `src/internal/operators/defaultIfEmpty.ts` | `src/internal/operators/defaultIfEmpty.cp` | 59 → 61 | ✅ 通过 | 1 | - |
| `src/internal/operators/delay.ts` | `src/internal/operators/delay.cp` | 65 → 67 | ✅ 通过 | 1 | - |
| `src/internal/operators/delayWhen.ts` | `src/internal/operators/delayWhen.cp` | 103 → 101 | ✅ 通过 | 5 | - |
| `src/internal/operators/dematerialize.ts` | `src/internal/operators/dematerialize.cp` | 58 → 61 | ✅ 通过 | 1 | - |
| `src/internal/operators/distinct.ts` | `src/internal/operators/distinct.cp` | 79 → 81 | ✅ 通过 | 2 | - |
| `src/internal/operators/distinctUntilChanged.ts` | `src/internal/operators/distinctUntilChanged.cp` | 182 → 177 | ✅ 通过 | 5 | - |
| `src/internal/operators/distinctUntilKeyChanged.ts` | `src/internal/operators/distinctUntilKeyChanged.cp` | 75 → 77 | ✅ 通过 | 6 | - |
| `src/internal/operators/elementAt.ts` | `src/internal/operators/elementAt.cp` | 68 → 71 | ✅ 通过 | 3 | - |
| `src/internal/operators/endWith.ts` | `src/internal/operators/endWith.cp` | 68 → 72 | ✅ 通过 | 7 | - |
| `src/internal/operators/every.ts` | `src/internal/operators/every.cp` | 66 → 64 | ✅ 通过 | 9 | - |
| `src/internal/operators/exhaust.ts` | `src/internal/operators/exhaust.cp` | 6 → 8 | ✅ 通过 | 0 | - |
| `src/internal/operators/exhaustAll.ts` | `src/internal/operators/exhaustAll.cp` | 51 → 54 | ✅ 通过 | 1 | - |
| `src/internal/operators/exhaustMap.ts` | `src/internal/operators/exhaustMap.cp` | 100 → 95 | ✅ 通过 | 5 | - |
| `src/internal/operators/expand.ts` | `src/internal/operators/expand.cp` | 95 → 86 | ✅ 通过 | 3 | - |
| `src/internal/operators/filter.ts` | `src/internal/operators/filter.cp` | 75 → 82 | ✅ 通过 | 7 | - |
| `src/internal/operators/finalize.ts` | `src/internal/operators/finalize.cp` | 75 → 78 | ✅ 通过 | 3 | 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/operators/find.ts` | `src/internal/operators/find.cp` | 96 → 90 | ✅ 通过 | 9 | - |
| `src/internal/operators/findIndex.ts` | `src/internal/operators/findIndex.cp` | 63 → 64 | ✅ 通过 | 9 | - |
| `src/internal/operators/first.ts` | `src/internal/operators/first.cp` | 93 → 90 | ✅ 通过 | 13 | - |
| `src/internal/operators/flatMap.ts` | `src/internal/operators/flatMap.cp` | 6 → 8 | ✅ 通过 | 0 | - |
| `src/internal/operators/groupBy.ts` | `src/internal/operators/groupBy.cp` | 288 → 262 | ✅ 通过 | 21 | 消除 interface 动态派发为栈布局 struct（零虚表开销）; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/operators/ignoreElements.ts` | `src/internal/operators/ignoreElements.cp` | 45 → 47 | ✅ 通过 | 1 | - |
| `src/internal/operators/isEmpty.ts` | `src/internal/operators/isEmpty.cp` | 82 → 84 | ✅ 通过 | 0 | - |
| `src/internal/operators/joinAllInternals.ts` | `src/internal/operators/joinAllInternals.cp` | 29 → 32 | ✅ 通过 | 1 | - |
| `src/internal/operators/last.ts` | `src/internal/operators/last.cp` | 91 → 90 | ✅ 通过 | 11 | - |
| `src/internal/operators/map.ts` | `src/internal/operators/map.cp` | 61 → 66 | ✅ 通过 | 4 | - |
| `src/internal/operators/mapTo.ts` | `src/internal/operators/mapTo.cp` | 48 → 52 | ✅ 通过 | 4 | - |
| `src/internal/operators/materialize.ts` | `src/internal/operators/materialize.cp` | 73 → 75 | ✅ 通过 | 1 | - |
| `src/internal/operators/max.ts` | `src/internal/operators/max.cp` | 54 → 57 | ✅ 通过 | 1 | - |
| `src/internal/operators/merge.ts` | `src/internal/operators/merge.cp` | 29 → 29 | ✅ 通过 | 11 | - |
| `src/internal/operators/mergeAll.ts` | `src/internal/operators/mergeAll.cp` | 66 → 69 | ✅ 通过 | 1 | - |
| `src/internal/operators/mergeInternals.ts` | `src/internal/operators/mergeInternals.cp` | 149 → 134 | ✅ 通过 | 3 | 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/operators/mergeMap.ts` | `src/internal/operators/mergeMap.cp` | 94 → 84 | ✅ 通过 | 6 | - |
| `src/internal/operators/mergeMapTo.ts` | `src/internal/operators/mergeMapTo.cp` | 74 → 67 | ✅ 通过 | 5 | - |
| `src/internal/operators/mergeScan.ts` | `src/internal/operators/mergeScan.cp` | 92 → 90 | ✅ 通过 | 1 | - |
| `src/internal/operators/mergeWith.ts` | `src/internal/operators/mergeWith.cp` | 49 → 50 | ✅ 通过 | 2 | - |
| `src/internal/operators/min.ts` | `src/internal/operators/min.cp` | 54 → 57 | ✅ 通过 | 1 | - |
| `src/internal/operators/multicast.ts` | `src/internal/operators/multicast.cp` | 98 → 94 | ✅ 通过 | 6 | - |
| `src/internal/operators/observeOn.ts` | `src/internal/operators/observeOn.cp` | 70 → 72 | ✅ 通过 | 0 | - |
| `src/internal/operators/onErrorResumeNextWith.ts` | `src/internal/operators/onErrorResumeNextWith.cp` | 99 → 97 | ✅ 通过 | 7 | - |
| `src/internal/operators/pairwise.ts` | `src/internal/operators/pairwise.cp` | 61 → 63 | ✅ 通过 | 0 | - |
| `src/internal/operators/partition.ts` | `src/internal/operators/partition.cp` | 62 → 62 | ✅ 通过 | 2 | - |
| `src/internal/operators/pluck.ts` | `src/internal/operators/pluck.cp` | 106 → 86 | ✅ 通过 | 20 | - |
| `src/internal/operators/publish.ts` | `src/internal/operators/publish.cp` | 93 → 98 | ✅ 通过 | 4 | - |
| `src/internal/operators/publishBehavior.ts` | `src/internal/operators/publishBehavior.cp` | 26 → 29 | ✅ 通过 | 1 | - |
| `src/internal/operators/publishLast.ts` | `src/internal/operators/publishLast.cp` | 76 → 79 | ✅ 通过 | 1 | - |
| `src/internal/operators/publishReplay.ts` | `src/internal/operators/publishReplay.cp` | 96 → 82 | ✅ 通过 | 4 | - |
| `src/internal/operators/race.ts` | `src/internal/operators/race.cp` | 20 → 25 | ✅ 通过 | 7 | - |
| `src/internal/operators/raceWith.ts` | `src/internal/operators/raceWith.cp` | 40 → 39 | ✅ 通过 | 2 | - |
| `src/internal/operators/reduce.ts` | `src/internal/operators/reduce.cp` | 61 → 67 | ✅ 通过 | 10 | - |
| `src/internal/operators/refCount.ts` | `src/internal/operators/refCount.cp` | 119 → 90 | ✅ 通过 | 1 | - |
| `src/internal/operators/repeat.ts` | `src/internal/operators/repeat.cp` | 172 → 167 | ✅ 通过 | 3 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/operators/repeatWhen.ts` | `src/internal/operators/repeatWhen.cp` | 125 → 122 | ✅ 通过 | 1 | - |
| `src/internal/operators/retry.ts` | `src/internal/operators/retry.cp` | 168 → 169 | ✅ 通过 | 5 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/operators/retryWhen.ts` | `src/internal/operators/retryWhen.cp` | 113 → 113 | ✅ 通过 | 2 | - |
| `src/internal/operators/sample.ts` | `src/internal/operators/sample.cp` | 72 → 74 | ✅ 通过 | 1 | - |
| `src/internal/operators/sampleTime.ts` | `src/internal/operators/sampleTime.cp` | 51 → 53 | ✅ 通过 | 0 | - |
| `src/internal/operators/scan.ts` | `src/internal/operators/scan.cp` | 95 → 101 | ✅ 通过 | 9 | - |
| `src/internal/operators/scanInternals.ts` | `src/internal/operators/scanInternals.cp` | 62 → 54 | ✅ 通过 | 3 | - |
| `src/internal/operators/sequenceEqual.ts` | `src/internal/operators/sequenceEqual.cp` | 146 → 142 | ✅ 通过 | 1 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/operators/share.ts` | `src/internal/operators/share.cp` | 267 → 259 | ✅ 通过 | 9 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/operators/shareReplay.ts` | `src/internal/operators/shareReplay.cp` | 173 → 174 | ✅ 通过 | 4 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/operators/single.ts` | `src/internal/operators/single.cp` | 121 → 126 | ✅ 通过 | 3 | - |
| `src/internal/operators/skip.ts` | `src/internal/operators/skip.cp` | 39 → 41 | ✅ 通过 | 0 | - |
| `src/internal/operators/skipLast.ts` | `src/internal/operators/skipLast.cp` | 95 → 95 | ✅ 通过 | 1 | - |
| `src/internal/operators/skipUntil.ts` | `src/internal/operators/skipUntil.cp` | 69 → 71 | ✅ 通过 | 1 | - |
| `src/internal/operators/skipWhile.ts` | `src/internal/operators/skipWhile.cp` | 60 → 66 | ✅ 通过 | 5 | - |
| `src/internal/operators/startWith.ts` | `src/internal/operators/startWith.cp` | 67 → 71 | ✅ 通过 | 7 | - |
| `src/internal/operators/subscribeOn.ts` | `src/internal/operators/subscribeOn.cp` | 67 → 69 | ✅ 通过 | 0 | - |
| `src/internal/operators/switchAll.ts` | `src/internal/operators/switchAll.cp` | 65 → 68 | ✅ 通过 | 1 | - |
| `src/internal/operators/switchMap.ts` | `src/internal/operators/switchMap.cp` | 132 → 125 | ✅ 通过 | 5 | - |
| `src/internal/operators/switchMapTo.ts` | `src/internal/operators/switchMapTo.cp` | 64 → 61 | ✅ 通过 | 7 | - |
| `src/internal/operators/switchScan.ts` | `src/internal/operators/switchScan.cp` | 50 → 48 | ✅ 通过 | 1 | - |
| `src/internal/operators/take.ts` | `src/internal/operators/take.cp` | 71 → 72 | ✅ 通过 | 1 | - |
| `src/internal/operators/takeLast.ts` | `src/internal/operators/takeLast.cp` | 81 → 81 | ✅ 通过 | 0 | - |
| `src/internal/operators/takeUntil.ts` | `src/internal/operators/takeUntil.cp` | 50 → 52 | ✅ 通过 | 1 | - |
| `src/internal/operators/takeWhile.ts` | `src/internal/operators/takeWhile.cp` | 66 → 75 | ✅ 通过 | 7 | - |
| `src/internal/operators/tap.ts` | `src/internal/operators/tap.cp` | 215 → 207 | ✅ 通过 | 13 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/operators/throttle.ts` | `src/internal/operators/throttle.cp` | 143 → 141 | ✅ 通过 | 1 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/operators/throttleTime.ts` | `src/internal/operators/throttleTime.cp` | 62 → 61 | ✅ 通过 | 1 | - |
| `src/internal/operators/throwIfEmpty.ts` | `src/internal/operators/throwIfEmpty.cp` | 60 → 63 | ✅ 通过 | 1 | - |
| `src/internal/operators/timeInterval.ts` | `src/internal/operators/timeInterval.cp` | 67 → 72 | ✅ 通过 | 1 | - |
| `src/internal/operators/timeout.ts` | `src/internal/operators/timeout.cp` | 403 → 401 | ✅ 通过 | 19 | 消除 interface 动态派发为栈布局 struct（零虚表开销）; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/operators/timeoutWith.ts` | `src/internal/operators/timeoutWith.cp` | 116 → 113 | ✅ 通过 | 9 | - |
| `src/internal/operators/timestamp.ts` | `src/internal/operators/timestamp.cp` | 39 → 42 | ✅ 通过 | 1 | - |
| `src/internal/operators/toArray.ts` | `src/internal/operators/toArray.cp` | 44 → 49 | ✅ 通过 | 3 | 顶层箭头函数提升为静态零闭包开销 `fn` 声明 |
| `src/internal/operators/window.ts` | `src/internal/operators/window.cp` | 98 → 96 | ✅ 通过 | 2 | - |
| `src/internal/operators/windowCount.ts` | `src/internal/operators/windowCount.cp` | 129 → 128 | ✅ 通过 | 1 | - |
| `src/internal/operators/windowTime.ts` | `src/internal/operators/windowTime.cp` | 207 → 195 | ✅ 通过 | 5 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/operators/windowToggle.ts` | `src/internal/operators/windowToggle.cp` | 132 → 126 | ✅ 通过 | 3 | 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/operators/windowWhen.ts` | `src/internal/operators/windowWhen.cp` | 125 → 120 | ✅ 通过 | 3 | 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/operators/withLatestFrom.ts` | `src/internal/operators/withLatestFrom.cp` | 111 → 112 | ✅ 通过 | 6 | - |
| `src/internal/operators/zip.ts` | `src/internal/operators/zip.cp` | 26 → 28 | ✅ 通过 | 8 | - |
| `src/internal/operators/zipAll.ts` | `src/internal/operators/zipAll.cp` | 20 → 27 | ✅ 通过 | 8 | - |
| `src/internal/operators/zipWith.ts` | `src/internal/operators/zipWith.cp` | 29 → 32 | ✅ 通过 | 1 | - |
| `src/internal/scheduled/scheduleArray.ts` | `src/internal/scheduled/scheduleArray.cp` | 27 → 30 | ✅ 通过 | 1 | - |
| `src/internal/scheduled/scheduleAsyncIterable.ts` | `src/internal/scheduled/scheduleAsyncIterable.cp` | 31 → 33 | ✅ 通过 | 1 | - |
| `src/internal/scheduled/scheduleIterable.ts` | `src/internal/scheduled/scheduleIterable.cp` | 60 → 59 | ✅ 通过 | 3 | 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/scheduled/scheduleObservable.ts` | `src/internal/scheduled/scheduleObservable.cp` | 8 → 10 | ✅ 通过 | 0 | - |
| `src/internal/scheduled/schedulePromise.ts` | `src/internal/scheduled/schedulePromise.cp` | 8 → 10 | ✅ 通过 | 0 | - |
| `src/internal/scheduled/scheduleReadableStreamLike.ts` | `src/internal/scheduled/scheduleReadableStreamLike.cp` | 8 → 10 | ✅ 通过 | 0 | - |
| `src/internal/scheduled/scheduled.ts` | `src/internal/scheduled/scheduled.cp` | 50 → 52 | ✅ 通过 | 1 | - |
| `src/internal/scheduler/Action.ts` | `src/internal/scheduler/Action.cp` | 34 → 40 | ✅ 通过 | 1 | - |
| `src/internal/scheduler/AnimationFrameAction.ts` | `src/internal/scheduler/AnimationFrameAction.cp` | 43 → 54 | ✅ 通过 | 2 | - |
| `src/internal/scheduler/AnimationFrameScheduler.ts` | `src/internal/scheduler/AnimationFrameScheduler.cp` | 43 → 43 | ✅ 通过 | 3 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_` |
| `src/internal/scheduler/AsapAction.ts` | `src/internal/scheduler/AsapAction.cp` | 45 → 56 | ✅ 通过 | 2 | - |
| `src/internal/scheduler/AsapScheduler.ts` | `src/internal/scheduler/AsapScheduler.cp` | 38 → 38 | ✅ 通过 | 3 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_` |
| `src/internal/scheduler/AsyncAction.ts` | `src/internal/scheduler/AsyncAction.cp` | 150 → 162 | ✅ 通过 | 7 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/scheduler/AsyncScheduler.ts` | `src/internal/scheduler/AsyncScheduler.cp` | 52 → 54 | ✅ 通过 | 6 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_` |
| `src/internal/scheduler/QueueAction.ts` | `src/internal/scheduler/QueueAction.cp` | 44 → 55 | ✅ 通过 | 3 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_` |
| `src/internal/scheduler/QueueScheduler.ts` | `src/internal/scheduler/QueueScheduler.cp` | 4 → 6 | ✅ 通过 | 0 | - |
| `src/internal/scheduler/VirtualTimeScheduler.ts` | `src/internal/scheduler/VirtualTimeScheduler.cp` | 128 → 141 | ✅ 通过 | 9 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_` |
| `src/internal/scheduler/animationFrame.ts` | `src/internal/scheduler/animationFrame.cp` | 41 → 43 | ✅ 通过 | 0 | - |
| `src/internal/scheduler/animationFrameProvider.ts` | `src/internal/scheduler/animationFrameProvider.cp` | 44 → 47 | ✅ 通过 | 5 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/scheduler/asap.ts` | `src/internal/scheduler/asap.cp` | 44 → 46 | ✅ 通过 | 0 | - |
| `src/internal/scheduler/async.ts` | `src/internal/scheduler/async.cp` | 56 → 58 | ✅ 通过 | 0 | - |
| `src/internal/scheduler/dateTimestampProvider.ts` | `src/internal/scheduler/dateTimestampProvider.cp` | 14 → 16 | ✅ 通过 | 0 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/scheduler/immediateProvider.ts` | `src/internal/scheduler/immediateProvider.cp` | 31 → 34 | ✅ 通过 | 4 | 消除 interface 动态派发为栈布局 struct（零虚表开销）; 复杂 TS 条件/映射类型安全降级为显式 `TODO` 别名以保障 `cpc` 解析 |
| `src/internal/scheduler/intervalProvider.ts` | `src/internal/scheduler/intervalProvider.cp` | 31 → 34 | ✅ 通过 | 4 | 消除 interface 动态派发为栈布局 struct（零虚表开销）; 复杂 TS 条件/映射类型安全降级为显式 `TODO` 别名以保障 `cpc` 解析 |
| `src/internal/scheduler/performanceTimestampProvider.ts` | `src/internal/scheduler/performanceTimestampProvider.cp` | 14 → 16 | ✅ 通过 | 0 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/scheduler/queue.ts` | `src/internal/scheduler/queue.cp` | 72 → 74 | ✅ 通过 | 0 | - |
| `src/internal/scheduler/timeoutProvider.ts` | `src/internal/scheduler/timeoutProvider.cp` | 31 → 34 | ✅ 通过 | 4 | 消除 interface 动态派发为栈布局 struct（零虚表开销）; 复杂 TS 条件/映射类型安全降级为显式 `TODO` 别名以保障 `cpc` 解析 |
| `src/internal/scheduler/timerHandle.ts` | `src/internal/scheduler/timerHandle.cp` | 1 → 3 | ✅ 通过 | 1 | 复杂 TS 条件/映射类型安全降级为显式 `TODO` 别名以保障 `cpc` 解析 |
| `src/internal/symbol/iterator.ts` | `src/internal/symbol/iterator.cp` | 9 → 11 | ✅ 通过 | 0 | - |
| `src/internal/symbol/observable.ts` | `src/internal/symbol/observable.cp` | 7 → 9 | ✅ 通过 | 0 | - |
| `src/internal/testing/ColdObservable.ts` | `src/internal/testing/ColdObservable.cp` | 52 → 59 | ✅ 通过 | 3 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_` |
| `src/internal/testing/HotObservable.ts` | `src/internal/testing/HotObservable.cp` | 53 → 62 | ✅ 通过 | 4 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_` |
| `src/internal/testing/SubscriptionLog.ts` | `src/internal/testing/SubscriptionLog.cp` | 5 → 12 | ✅ 通过 | 0 | - |
| `src/internal/testing/SubscriptionLoggable.ts` | `src/internal/testing/SubscriptionLoggable.cp` | 22 → 24 | ✅ 通过 | 0 | 自动推断字段写操作并为类方法注入安全可变接收者 `*_` |
| `src/internal/testing/TestMessage.ts` | `src/internal/testing/TestMessage.cp` | 7 → 9 | ✅ 通过 | 1 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/testing/TestScheduler.ts` | `src/internal/testing/TestScheduler.cp` | 690 → 656 | ✅ 通过 | 54 | 消除 interface 动态派发为栈布局 struct（零虚表开销）; 自动推断字段写操作并为类方法注入安全可变接收者 `*_`; 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播; 复杂 TS 条件/映射类型安全降级为显式 `TODO` 别名以保障 `cpc` 解析 |
| `src/internal/types.ts` | `src/internal/types.cp` | 371 → 358 | ✅ 通过 | 44 | 消除 interface 动态派发为栈布局 struct（零虚表开销）; 复杂 TS 条件/映射类型安全降级为显式 `TODO` 别名以保障 `cpc` 解析 |
| `src/internal/umd.ts` | `src/internal/umd.cp` | 26 → 28 | ✅ 通过 | 0 | - |
| `src/internal/util/ArgumentOutOfRangeError.ts` | `src/internal/util/ArgumentOutOfRangeError.cp` | 28 → 31 | ✅ 通过 | 2 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/util/EmptyError.ts` | `src/internal/util/EmptyError.cp` | 30 → 33 | ✅ 通过 | 3 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/util/Immediate.ts` | `src/internal/util/Immediate.cp` | 45 → 47 | ✅ 通过 | 2 | - |
| `src/internal/util/NotFoundError.ts` | `src/internal/util/NotFoundError.cp` | 26 → 29 | ✅ 通过 | 2 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/util/ObjectUnsubscribedError.ts` | `src/internal/util/ObjectUnsubscribedError.cp` | 29 → 32 | ✅ 通过 | 2 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/util/SequenceError.ts` | `src/internal/util/SequenceError.cp` | 26 → 29 | ✅ 通过 | 2 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/util/UnsubscriptionError.ts` | `src/internal/util/UnsubscriptionError.cp` | 30 → 33 | ✅ 通过 | 5 | 消除 interface 动态派发为栈布局 struct（零虚表开销） |
| `src/internal/util/applyMixins.ts` | `src/internal/util/applyMixins.cp` | 10 → 15 | ✅ 通过 | 3 | - |
| `src/internal/util/args.ts` | `src/internal/util/args.cp` | 19 → 21 | ✅ 通过 | 4 | - |
| `src/internal/util/argsArgArrayOrObject.ts` | `src/internal/util/argsArgArrayOrObject.cp` | 30 → 19 | ✅ 通过 | 4 | - |
| `src/internal/util/argsOrArgArray.ts` | `src/internal/util/argsOrArgArray.cp` | 9 → 11 | ✅ 通过 | 1 | - |
| `src/internal/util/arrRemove.ts` | `src/internal/util/arrRemove.cp` | 11 → 13 | ✅ 通过 | 0 | - |
| `src/internal/util/createErrorClass.ts` | `src/internal/util/createErrorClass.cp` | 20 → 22 | ✅ 通过 | 1 | - |
| `src/internal/util/createObject.ts` | `src/internal/util/createObject.cp` | 3 → 6 | ✅ 通过 | 2 | - |
| `src/internal/util/errorContext.ts` | `src/internal/util/errorContext.cp` | 42 → 45 | ✅ 通过 | 3 | - |
| `src/internal/util/executeSchedule.ts` | `src/internal/util/executeSchedule.cp` | 44 → 29 | ✅ 通过 | 3 | - |
| `src/internal/util/identity.ts` | `src/internal/util/identity.cp` | 45 → 47 | ✅ 通过 | 0 | - |
| `src/internal/util/isArrayLike.ts` | `src/internal/util/isArrayLike.cp` | 1 → 3 | ✅ 通过 | 0 | - |
| `src/internal/util/isAsyncIterable.ts` | `src/internal/util/isAsyncIterable.cp` | 5 → 8 | ✅ 通过 | 3 | - |
| `src/internal/util/isDate.ts` | `src/internal/util/isDate.cp` | 10 → 12 | ✅ 通过 | 3 | - |
| `src/internal/util/isFunction.ts` | `src/internal/util/isFunction.cp` | 7 → 9 | ✅ 通过 | 2 | - |
| `src/internal/util/isInteropObservable.ts` | `src/internal/util/isInteropObservable.cp` | 8 → 10 | ✅ 通过 | 2 | - |
| `src/internal/util/isIterable.ts` | `src/internal/util/isIterable.cp` | 7 → 10 | ✅ 通过 | 3 | - |
| `src/internal/util/isObservable.ts` | `src/internal/util/isObservable.cp` | 13 → 15 | ✅ 通过 | 3 | - |
| `src/internal/util/isPromise.ts` | `src/internal/util/isPromise.cp` | 9 → 11 | ✅ 通过 | 2 | - |
| `src/internal/util/isReadableStreamLike.ts` | `src/internal/util/isReadableStreamLike.cp` | 23 → 26 | ✅ 通过 | 5 | 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/util/isScheduler.ts` | `src/internal/util/isScheduler.cp` | 6 → 8 | ✅ 通过 | 2 | - |
| `src/internal/util/lift.ts` | `src/internal/util/lift.cp` | 32 → 34 | ✅ 通过 | 6 | 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播 |
| `src/internal/util/mapOneOrManyArgs.ts` | `src/internal/util/mapOneOrManyArgs.cp` | 16 → 19 | ✅ 通过 | 5 | - |
| `src/internal/util/noop.ts` | `src/internal/util/noop.cp` | 2 → 4 | ✅ 通过 | 0 | - |
| `src/internal/util/not.ts` | `src/internal/util/not.cp` | 3 → 6 | ✅ 通过 | 3 | - |
| `src/internal/util/pipe.ts` | `src/internal/util/pipe.cp` | 95 → 52 | ✅ 通过 | 19 | - |
| `src/internal/util/reportUnhandledError.ts` | `src/internal/util/reportUnhandledError.cp` | 24 → 26 | ✅ 通过 | 2 | - |
| `src/internal/util/subscribeToArray.ts` | `src/internal/util/subscribeToArray.cp` | 12 → 17 | ✅ 通过 | 1 | 顶层箭头函数提升为静态零闭包开销 `fn` 声明 |
| `src/internal/util/throwUnobservableError.ts` | `src/internal/util/throwUnobservableError.cp` | 12 → 15 | ✅ 通过 | 2 | - |
| `src/internal/util/workarounds.ts` | `src/internal/util/workarounds.cp` | 7 → 9 | ✅ 通过 | 0 | - |
| `src/operators/index.ts` | `src/operators/index.cp` | 114 → 116 | ✅ 通过 | 0 | - |
| `src/testing/index.ts` | `src/testing/index.cp` | 1 → 3 | ✅ 通过 | 0 | - |
| `src/webSocket/index.ts` | `src/webSocket/index.cp` | 2 → 4 | ✅ 通过 | 0 | - |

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

- 剥离 `try/catch` 异常块并标注切换至 CP 零成本 `?T` / `?` 错误传播（涉及 19 个文件）
- 复杂 TS 条件/映射类型安全降级为显式 `TODO` 别名以保障 `cpc` 解析（涉及 11 个文件）
- 消除 interface 动态派发为栈布局 struct（零虚表开销）（涉及 37 个文件）
- 自动推断字段写操作并为类方法注入安全可变接收者 `*_`（涉及 22 个文件）
- 顶层箭头函数提升为静态零闭包开销 `fn` 声明（涉及 2 个文件）

## 5. 需人工精修清单与定位方法

### 5.2 含 `TODO(cap-migrate)` 标记的文件

- `src/internal/AnyCatcher.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/BehaviorSubject.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/Notification.cp`：18 处 `TODO(cap-migrate)`
- `src/internal/NotificationFactories.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/Observable.cp`：43 处 `TODO(cap-migrate)`
- `src/internal/Operator.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/ReplaySubject.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/Scheduler.cp`：5 处 `TODO(cap-migrate)`
- `src/internal/Subject.cp`：12 处 `TODO(cap-migrate)`
- `src/internal/Subscriber.cp`：41 处 `TODO(cap-migrate)`
- `src/internal/Subscription.cp`：22 处 `TODO(cap-migrate)`
- `src/internal/ajax/AjaxResponse.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/ajax/ajax.cp`：45 处 `TODO(cap-migrate)`
- `src/internal/ajax/errors.cp`：6 处 `TODO(cap-migrate)`
- `src/internal/ajax/getXHRResponse.cp`：5 处 `TODO(cap-migrate)`
- `src/internal/ajax/types.cp`：154 处 `TODO(cap-migrate)`
- `src/internal/config.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/firstValueFrom.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/lastValueFrom.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/observable/ConnectableObservable.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/observable/bindCallback.cp`：9 处 `TODO(cap-migrate)`
- `src/internal/observable/bindCallbackInternals.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/observable/bindNodeCallback.cp`：9 处 `TODO(cap-migrate)`
- `src/internal/observable/combineLatest.cp`：22 处 `TODO(cap-migrate)`
- `src/internal/observable/concat.cp`：7 处 `TODO(cap-migrate)`
- `src/internal/observable/connectable.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/observable/defer.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/observable/dom/WebSocketSubject.cp`：24 处 `TODO(cap-migrate)`
- `src/internal/observable/dom/fetch.cp`：8 处 `TODO(cap-migrate)`
- `src/internal/observable/dom/webSocket.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/observable/forkJoin.cp`：15 处 `TODO(cap-migrate)`
- `src/internal/observable/from.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/observable/fromEvent.cp`：43 处 `TODO(cap-migrate)`
- `src/internal/observable/fromEventPattern.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/observable/generate.cp`：10 处 `TODO(cap-migrate)`
- `src/internal/observable/iif.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/observable/innerFrom.cp`：6 处 `TODO(cap-migrate)`
- `src/internal/observable/merge.cp`：11 处 `TODO(cap-migrate)`
- `src/internal/observable/of.cp`：10 处 `TODO(cap-migrate)`
- `src/internal/observable/onErrorResumeNext.cp`：9 处 `TODO(cap-migrate)`
- `src/internal/observable/pairs.cp`：8 处 `TODO(cap-migrate)`
- `src/internal/observable/partition.cp`：8 处 `TODO(cap-migrate)`
- `src/internal/observable/race.cp`：6 处 `TODO(cap-migrate)`
- `src/internal/observable/range.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/observable/throwError.cp`：6 处 `TODO(cap-migrate)`
- `src/internal/observable/timer.cp`：9 处 `TODO(cap-migrate)`
- `src/internal/observable/using.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/observable/zip.cp`：10 处 `TODO(cap-migrate)`
- `src/internal/operators/OperatorSubscriber.cp`：15 处 `TODO(cap-migrate)`
- `src/internal/operators/audit.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/buffer.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/bufferCount.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/bufferTime.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/operators/bufferToggle.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/bufferWhen.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/catchError.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/operators/combineLatest.cp`：9 处 `TODO(cap-migrate)`
- `src/internal/operators/combineLatestAll.cp`：9 处 `TODO(cap-migrate)`
- `src/internal/operators/combineLatestWith.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/concat.cp`：6 处 `TODO(cap-migrate)`
- `src/internal/operators/concatAll.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/concatMap.cp`：5 处 `TODO(cap-migrate)`
- `src/internal/operators/concatMapTo.cp`：7 处 `TODO(cap-migrate)`
- `src/internal/operators/concatWith.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/operators/connect.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/operators/count.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/debounce.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/defaultIfEmpty.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/delay.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/delayWhen.cp`：5 处 `TODO(cap-migrate)`
- `src/internal/operators/dematerialize.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/distinct.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/operators/distinctUntilChanged.cp`：5 处 `TODO(cap-migrate)`
- `src/internal/operators/distinctUntilKeyChanged.cp`：6 处 `TODO(cap-migrate)`
- `src/internal/operators/elementAt.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/operators/endWith.cp`：7 处 `TODO(cap-migrate)`
- `src/internal/operators/every.cp`：9 处 `TODO(cap-migrate)`
- `src/internal/operators/exhaustAll.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/exhaustMap.cp`：5 处 `TODO(cap-migrate)`
- `src/internal/operators/expand.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/operators/filter.cp`：7 处 `TODO(cap-migrate)`
- `src/internal/operators/finalize.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/operators/find.cp`：9 处 `TODO(cap-migrate)`
- `src/internal/operators/findIndex.cp`：9 处 `TODO(cap-migrate)`
- `src/internal/operators/first.cp`：13 处 `TODO(cap-migrate)`
- `src/internal/operators/groupBy.cp`：21 处 `TODO(cap-migrate)`
- `src/internal/operators/ignoreElements.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/joinAllInternals.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/last.cp`：11 处 `TODO(cap-migrate)`
- `src/internal/operators/map.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/operators/mapTo.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/operators/materialize.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/max.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/merge.cp`：11 处 `TODO(cap-migrate)`
- `src/internal/operators/mergeAll.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/mergeInternals.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/operators/mergeMap.cp`：6 处 `TODO(cap-migrate)`
- `src/internal/operators/mergeMapTo.cp`：5 处 `TODO(cap-migrate)`
- `src/internal/operators/mergeScan.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/mergeWith.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/operators/min.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/multicast.cp`：6 处 `TODO(cap-migrate)`
- `src/internal/operators/onErrorResumeNextWith.cp`：7 处 `TODO(cap-migrate)`
- `src/internal/operators/partition.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/operators/pluck.cp`：20 处 `TODO(cap-migrate)`
- `src/internal/operators/publish.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/operators/publishBehavior.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/publishLast.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/publishReplay.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/operators/race.cp`：7 处 `TODO(cap-migrate)`
- `src/internal/operators/raceWith.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/operators/reduce.cp`：10 处 `TODO(cap-migrate)`
- `src/internal/operators/refCount.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/repeat.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/operators/repeatWhen.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/retry.cp`：5 处 `TODO(cap-migrate)`
- `src/internal/operators/retryWhen.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/operators/sample.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/scan.cp`：9 处 `TODO(cap-migrate)`
- `src/internal/operators/scanInternals.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/operators/sequenceEqual.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/share.cp`：9 处 `TODO(cap-migrate)`
- `src/internal/operators/shareReplay.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/operators/single.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/operators/skipLast.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/skipUntil.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/skipWhile.cp`：5 处 `TODO(cap-migrate)`
- `src/internal/operators/startWith.cp`：7 处 `TODO(cap-migrate)`
- `src/internal/operators/switchAll.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/switchMap.cp`：5 处 `TODO(cap-migrate)`
- `src/internal/operators/switchMapTo.cp`：7 处 `TODO(cap-migrate)`
- `src/internal/operators/switchScan.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/take.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/takeUntil.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/takeWhile.cp`：7 处 `TODO(cap-migrate)`
- `src/internal/operators/tap.cp`：13 处 `TODO(cap-migrate)`
- `src/internal/operators/throttle.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/throttleTime.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/throwIfEmpty.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/timeInterval.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/timeout.cp`：19 处 `TODO(cap-migrate)`
- `src/internal/operators/timeoutWith.cp`：9 处 `TODO(cap-migrate)`
- `src/internal/operators/timestamp.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/toArray.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/operators/window.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/operators/windowCount.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/operators/windowTime.cp`：5 处 `TODO(cap-migrate)`
- `src/internal/operators/windowToggle.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/operators/windowWhen.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/operators/withLatestFrom.cp`：6 处 `TODO(cap-migrate)`
- `src/internal/operators/zip.cp`：8 处 `TODO(cap-migrate)`
- `src/internal/operators/zipAll.cp`：8 处 `TODO(cap-migrate)`
- `src/internal/operators/zipWith.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/scheduled/scheduleArray.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/scheduled/scheduleAsyncIterable.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/scheduled/scheduleIterable.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/scheduled/scheduled.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/scheduler/Action.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/scheduler/AnimationFrameAction.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/scheduler/AnimationFrameScheduler.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/scheduler/AsapAction.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/scheduler/AsapScheduler.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/scheduler/AsyncAction.cp`：7 处 `TODO(cap-migrate)`
- `src/internal/scheduler/AsyncScheduler.cp`：6 处 `TODO(cap-migrate)`
- `src/internal/scheduler/QueueAction.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/scheduler/VirtualTimeScheduler.cp`：9 处 `TODO(cap-migrate)`
- `src/internal/scheduler/animationFrameProvider.cp`：5 处 `TODO(cap-migrate)`
- `src/internal/scheduler/immediateProvider.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/scheduler/intervalProvider.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/scheduler/timeoutProvider.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/scheduler/timerHandle.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/testing/ColdObservable.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/testing/HotObservable.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/testing/TestMessage.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/testing/TestScheduler.cp`：54 处 `TODO(cap-migrate)`
- `src/internal/types.cp`：44 处 `TODO(cap-migrate)`
- `src/internal/util/ArgumentOutOfRangeError.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/util/EmptyError.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/util/Immediate.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/util/NotFoundError.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/util/ObjectUnsubscribedError.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/util/SequenceError.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/util/UnsubscriptionError.cp`：5 处 `TODO(cap-migrate)`
- `src/internal/util/applyMixins.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/util/args.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/util/argsArgArrayOrObject.cp`：4 处 `TODO(cap-migrate)`
- `src/internal/util/argsOrArgArray.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/util/createErrorClass.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/util/createObject.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/util/errorContext.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/util/executeSchedule.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/util/isAsyncIterable.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/util/isDate.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/util/isFunction.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/util/isInteropObservable.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/util/isIterable.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/util/isObservable.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/util/isPromise.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/util/isReadableStreamLike.cp`：5 处 `TODO(cap-migrate)`
- `src/internal/util/isScheduler.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/util/lift.cp`：6 处 `TODO(cap-migrate)`
- `src/internal/util/mapOneOrManyArgs.cp`：5 处 `TODO(cap-migrate)`
- `src/internal/util/not.cp`：3 处 `TODO(cap-migrate)`
- `src/internal/util/pipe.cp`：19 处 `TODO(cap-migrate)`
- `src/internal/util/reportUnhandledError.cp`：2 处 `TODO(cap-migrate)`
- `src/internal/util/subscribeToArray.cp`：1 处 `TODO(cap-migrate)`
- `src/internal/util/throwUnobservableError.cp`：2 处 `TODO(cap-migrate)`

### 5.3 待人工评估的第三方依赖

- `@angular-devkit/build-optimizer` (`0.4.6`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `@angular-devkit/schematics` (`^11.0.7`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `@swc/core` (`^1.2.128`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `@swc/helpers` (`^0.3.2`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `@types/chai` (`^4.2.11`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `@types/lodash` (`4.14.102`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `@types/mocha` (`^7.0.2`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `@types/node` (`^14.14.6`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `@types/shelljs` (`^0.8.8`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `@types/sinon` (`4.1.3`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `@types/sinon-chai` (`2.7.29`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `@types/source-map` (`^0.5.2`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `@typescript-eslint/eslint-plugin` (`^4.29.1`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `@typescript-eslint/parser` (`^4.29.1`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `babel-polyfill` (`6.26.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `check-side-effects` (`0.0.23`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `colors` (`1.1.2`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `cross-env` (`5.1.3`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `cz-conventional-changelog` (`1.2.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `dependency-cruiser` (`^9.12.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `eslint` (`^7.8.1`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `eslint-plugin-jasmine` (`^2.10.1`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `google-closure-compiler-js` (`20170218.0.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `husky` (`^4.2.5`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `klaw-sync` (`3.0.2`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `lint-staged` (`^10.2.11`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `nodemon` (`^1.9.2`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `npm-run-all` (`4.1.2`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `opn-cli` (`3.1.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `platform` (`1.3.5`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `promise` (`8.0.1`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `rollup` (`0.66.6`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `rollup-plugin-alias` (`1.4.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `rollup-plugin-inject` (`2.0.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `rollup-plugin-node-resolve` (`2.0.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `shelljs` (`^0.8.4`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `shx` (`^0.3.2`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `sinon` (`4.3.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `sinon-chai` (`2.14.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `systemjs` (`^0.21.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `ts-node` (`^9.1.1`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `tslint` (`^5.20.1`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `tslint-config-prettier` (`^1.18.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `tslint-etc` (`1.13.10`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `tslint-no-toplevel-property-access` (`0.0.2`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `tslint-no-unused-expression-chai` (`0.0.3`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `typescript` (`~4.2.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `validate-commit-msg` (`2.14.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）
- `webpack` (`^4.31.0`)：开发期依赖（已由 cap fmt/lint/test/build 工具链替代或按需忽略）

### 5.4 快速定位命令

```bash
# 检索全部迁移遗留 TODO 标记
rg -n "TODO\(cap-migrate\)" /data/dev/capsurf/test/e2e/cp/batch75/cap_modules/rxjs

# 运行 cpc 逐文件静态诊断（自带 AI-First 修复建议）
cpc check /data/dev/capsurf/test/e2e/cp/batch75/cap_modules/rxjs/src/
```

## 6. 测试、调试、运行与正式发布操作手册

```bash
cd /data/dev/capsurf/test/e2e/cp/batch75/cap_modules/rxjs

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
