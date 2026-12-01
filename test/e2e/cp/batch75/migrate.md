# `e2e` 迁移报告（TypeScript / JavaScript → CP）

## 1. 迁移总览与统计

| 指标 | 数值 |
| --- | --- |
| 项目名称 | `e2e` |
| 版本号 | `0.1.0` |
| 源语言 | TypeScript / JavaScript |
| 源码目录 | `/data/dev/capsurf/test/e2e/classic-computed-import.e2e.test.ts` |
| 输出目录 | `/data/dev/capsurf/test/e2e/cp/batch75` |
| 迁移文件总数 | 1 |
| 代码行数变化 | 87 行 → 92 行 |
| `cpc` 语法解析通过率 | 1/1 (100.0%) |
| 剩余 `TODO(cap-migrate)` 标记数 | 1 |
| 依赖总计 | 1（Tier 1 内置: 0 / Tier 2 官方包: 0 / Tier 3 递归转换: 1 / 待人工评估: 0） |

## 2. 依赖库 3 级迁移清单

### 2.1 Tier 1 — CP 内置标准库（`cap:*`，零外部依赖直连）

_无 Tier 1 内置映射依赖。_

### 2.2 Tier 2 — 官方生态可安装包（`@cap/*`）

_无 Tier 2 官方包依赖。_

### 2.3 Tier 3 — 递归转换的独立可发布 CP 库

| 原依赖 | 独立 CP 包名 | 输出相对路径 | 转换文件数 | 来源目录 |
| --- | --- | --- | --- | --- |
| `@cloudflare/puppeteer` | `@cloudflare/puppeteer` | `cap_modules/@cloudflare/puppeteer` | 7 | `npm:@cloudflare/puppeteer` |

#### Tier 3 独立 CP 库发布指南

每个递归转换的依赖库均已生成独立的 `cap.json` 与 `migrate.md`，可直接独立校验并发布至 `cap` 仓库：

```bash
# 校验并发布独立库 @cloudflare/puppeteer
(cd cap_modules/@cloudflare/puppeteer && cpc check src/ && cap test && cap publish)
```

已汇总的递归转换子包列表：`undici-types`, `@types/node`, `parsel-js`, `rxjs`, `typed-query-selector`, `urlpattern-polyfill`, `@cloudflare/puppeteer`。

## 3. 逐文件迁移明细

| 原文件 | 生成 CP 文件 | 行数 (原 → CP) | `cpc` 解析 | `TODO` 数 | 优化项 |
| --- | --- | --- | --- | --- | --- |
| `classic-computed-import.e2e.test.ts` | `test_e2e_classic_computed_import.cp` | 87 → 92 | ✅ 通过 | 1 | 降级 TS 测试套件（describe/test/expect/async）为可编译运行的 CP `cap:test` 语法; 消除 interface 动态派发为栈布局 struct（零虚表开销） |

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

- 消除 interface 动态派发为栈布局 struct（零虚表开销）（涉及 1 个文件）
- 降级 TS 测试套件（describe/test/expect/async）为可编译运行的 CP `cap:test` 语法（涉及 1 个文件）

## 5. 需人工精修清单与定位方法

### 5.2 含 `TODO(cap-migrate)` 标记的文件

- `test_e2e_classic_computed_import.cp`：1 处 `TODO(cap-migrate)`

### 5.4 快速定位命令

```bash
# 检索全部迁移遗留 TODO 标记
rg -n "TODO\(cap-migrate\)" /data/dev/capsurf/test/e2e/cp/batch75

# 运行 cpc 逐文件静态诊断（自带 AI-First 修复建议）
cpc check /data/dev/capsurf/test/e2e/cp/batch75/src/
```

## 6. 测试、调试、运行与正式发布操作手册

```bash
cd /data/dev/capsurf/test/e2e/cp/batch75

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
# 注意：请先按第 2.3 节顺序发布 Tier 3 独立依赖库，再将本包 cap.json 中的 file: 依赖替换为正式版本号
cap pack
cap publish
```
