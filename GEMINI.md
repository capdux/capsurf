# CapSurf: Million-Agent Native Headless Browser in CP (`GEMINI.md`)

## 1. 项目定位与核心基建

你正在开发 **CapSurf** —— 一款使用 **CP 编程语言** 原生编写、专为百万级 AI Agent 并发设计的超轻量无头浏览器引擎。

- **核心优势**：零 GC、编译期借用与排他安全（根除内存泄漏与悬垂引用）、单实例百 KB 级内存、支持完整 CSS3 选择器匹配与盒模型坐标计算（`getBoundingClientRect`），同时支持独立单二进制运行（`cap build -r -f`）与 Nest 容器动态库热加载（`cap build -b`，编译宏 `@is_nest`）。
- **核心使命践行（最高优先级）**：
  - **可变性排他收窄**：所有方法与函数严格区分只读（省略首参 + 体内 `_`、形参 `v: T`）与独占可变（首参 `*_`、形参 `v: *T`），消除指针别名引发的并发数据竞争与悬垂引用。
  - **所有权转移明确化**：资源释放与跨状态传递显式标注 `move _` / `move v: T` / `own v: T`，禁止隐式浅拷贝与双重释放。
  - **RAII 生命周期保障**：配合 Safe CP 原生容器与 Arena 批量管理，利用 CP 编译器生命周期分析实现零内存泄漏。
- **内置一等公民与标准库直接复用（源码位于 `/data/dev/cp/lib/` 与 `/data/dev/cp/packages/`）**：
  - **全局一等公民（无需 `import`）**：`std.*`（严禁 `const std = @import("std");` 或为调 `std` 使用 `zig {}`）、`JSON`（`JSON.stringify` / `JSON.parse<T>`）、`RegExp`（`/pattern/flags` 或 `new RegExp(...)`）。
  - **核心标准库与包**：`cap:css`、`cap:taffy`、`cap:col`（`OwnedBytes` / `OwnedStr` / `ManagedVec<T>` / `ManagedStringMap<V>` / `ManagedAutoMap<K, V>`）、`cap:encoding`、`cap:http`、`cap:ws`、`cap:url`、`cap:conf`、`cap:event`、`cap:io`、`cap:sync`、`cap:net`、`cap:pack`、`cap:crypto`。
- **参考文档策略**：
  - 子智能体启动只读精简版 **`/data/dev/cp/CP_PITFALLS.md`**（约 3KB），**严禁全文读取 57KB 的 `/data/dev/cp/cp_agent_ref.md`**。
  - 仅当主智能体遇到生僻语法时，用 `rg -n` 按行检索 `/data/dev/cp/cp_agent_ref.md`。

---

## 2. 最新 `cpc` 绝对语法红线与代码生成速查（唯一权威标准）

编写或修改任何 `.cp` 文件时，必须 100% 遵守以下最新 `cpc` 规则（严禁混入 Zig/Rust 旧语法）：

1. **变量与常量**：
   - 仅用 `const`（只读）与 `let`（可变）；**严禁使用 `var` 或 `let mut`**。
   - 忽略表达式返回值统一写：`* = expr;`（**严禁写 `_ = expr;`**，`_` 专用于当前实例接收者）。
   - 空切片初始化：直接写 `= []`（严禁 `&.{}`）；特定类型可变空切片在模块顶层声明 `let empty_x: [0]T = [];` 并取 `empty_x[0..0]`。
2. **函数签名、形参、接收者与返回值**：
   - **方法接收者**：**严禁 `self`/`this`**；体内用 `_` / `_.field`。只读实例方法**必须省略首参**（写 `(_)` 报 `E0123`）；可变/`init` 写 `*_`；消费自身写 `move _`。
   - **函数形参**：只读 `v: T`；可变借用 `v: *T`；所有权转移 `move v: T` 或 `own v: T`（严禁 `*v: T`、`mut v: T`、`let v: T`）。
   - **返回类型**：有返回值写 `): T`；无返回值直接省略 `: void`（可错写 `fn foo()!`；指针 `*void` 保留）。
   - **泛型与 TLS**：泛型占位用 `auto`（严禁 `any`）；编译期类型参 `comptime T: type`；TLS 写 `@tls pub let x: T = ...;`（`@tls` 在 `pub` 前）。
   - **规避 `.slice(arg)` 解析歧义**：自定义对象单参 `obj.slice(arg)` 改写为 `const sliceFn = Type.slice; sliceFn(obj, arg)`。
3. **后缀类型修饰符与指针体系**：
   - 可空写 `T?`（严禁 `?T`）；错误联合写 `T!` 或 `T ! ErrType`；可空且可错写 `T?!`。
   - **可空指针必须写 `(*T)?` 或 `*T!?`**（`*T?` 会被解析为 `*(T?)`）。
   - 裸指针写 `*!` / `*!?` / `*void` / `[*]u8!` / `[*]const u8!`；对其切片、解引用或 `@ptrCast`/`@alignCast` 必须包在 `unsafe { ... }` 内。
4. **控制流、圆括号铁律与解包 (`:=`)**：
   - **圆括号强制铁律 (`E0101`)**：`if (...)`、`while (...)`、`for (...)`、`switch (...)` 条件/迭代头必须外包 `()`。
   - **海象解包 (`:=`)**：严禁 `|capture|`；只读写 `if (v := opt)`、`while (v := it.next())`，可变写 `if (*v := opt)`。不在三元/赋值表达式位置使用 `:=`。
   - **循环语法**：`for (v of arr)` / `for (*v of arr)` / `for (move v of arr)`；步进 `while (cond) : (i += 1) { ... }`。
   - **逻辑与错误处理**：布尔用 `&&`/`||`（严禁 `and`/`or`）；空值合并 `??`；错误冒泡后缀 `expr?`（严禁前缀 `try expr`）；捕获 `expr catch val`。
   - **`switch` 规范**：缺省写 `* => ...` 或 `else => ...`；赋给无符号变量时字面量分支显式 `@as(u32, 0)` 防 `E0207`。
5. **结构体、枚举与可见性**：
   - `struct` 字段/方法、`enum` 方法**默认 `pub`，内部严禁写多余 `pub`**；静态方法显式 `static fn`。
   - 结构体字面量写 `Foo{ a: 1, b: 2 }`（不加前导点）。
   - **二级子结构体提升铁律**：`struct` / `@root struct` / `enum` 内部嵌套子结构体须提升至模块顶层，父结构体内写 `pub const Sub = TopLevelSub;`。
   - 若带载荷联合体含名为 `name` 的变体，使用 `pub union(enum) Foo` 避开自动生成的 `name()` 方法。
6. **关键字避让**：`err` 是关键字，严禁作变量/形参/错误捕获名（统一用 `e`）。`in`/`as`/`let`/`import`/`arena`/`from`/`impl`/`meta`/`macro`/`err`/`type` 作字段/变体名时转义为 `@"in"` 等。
7. **模块导入与 C-FFI (`@c`)**：导入用 `import Foo from "./foo.cp";` 或 `import { Bar } from "cap:css";`。C-FFI 用 `@c { ... }` / `pub @c { ... }`，块内严禁写 `pub` 或 `extern`。

---

## 3. Safe CP 零手工内存管理（RAII）铁律（`--strict-raii` / `CPC_STRICT_RAII=1`）

业务代码严禁把 CP 当 Zig 写！所有新增与修改的 `.cp` 源码必须通过 `cpc brief --strict-raii` 硬门禁（`raw_alloc: 0, zig_unmanaged: 0`）：

1. **禁止 `unsafe {}` 外手工分配/释放（`E0230`）**：严禁调用 `Allocator.{alloc,dupe,dupeZ,free,create,destroy,realloc}`。
2. **禁止无析构裸容器（`E0231`）**：严禁使用 `std.ArrayListUnmanaged` / `std.ArrayList` / `std.StringHashMapUnmanaged` / `std.AutoHashMapUnmanaged`。
3. **强制使用 CP 原生 RAII 容器**：
   - `alloc.dupe(u8, s)` + `errdefer free` -> `cap:col` 的 `OwnedStr.fromSlice(alloc, s)` 或 `OwnedBytes`（双重幂等 `~init()` 自动释放）。
   - `std.ArrayListUnmanaged(T)` -> `ManagedVec<T>.init(alloc)` 或 `CpVec<T>`。
   - HashMap -> `ManagedStringMap<V>` / `ManagedAutoMap<K, V>`。
   - 临时请求级缓冲 -> `@arena` 或带 `~init()` / `~errinit()` 的 `struct`。
   - 确需裸内存的底层代码 -> 隔离进 `unsafe { ... }` 并封装为带 `~init()` 的安全 RAII 类型。
4. **`defer` / `errdefer` 边界**：仅用于安全业务逻辑收尾（回滚、统计、状态复位、锁释放），不再用于手工 `free`/`deinit`。
5. **门禁验证**：`/data/dev/cp/cap/bin/cpc brief --strict-raii -n 8 <files...>`（确认 `raw_alloc: 0, zig_unmanaged: 0`）。

---

## 4. 目录拓扑与参考源码映射（含 `_ref/moli/` 五步闭环）

- **`vendor/`**（MIT/Apache-2.0，严禁引入 AGPL 代码）：`html5ever`、`lexbor`、`taffy`、`quickjs`、`wasm-micro-runtime`、`kitesurf`。
- **`_ref/moli/`（Rust，已过 160 万+ WPT，首选源头对齐参考仓，严禁修改或提交 `_ref/`）**：
  - `moli-layout`（Grid/Baseline/Lists/分页）、`moli-css-parse`（CSS/颜色/动画）、`moli-dom`（Range/MutationObserver/事件/滚动）、`moli-web-mime`、`moli-url`、`moli-broadcast-channel` / `moli-message-port`、`moli-webapi` / `moli-webidl` / `moli-wpt-compat`、`moli-paint` / `moli-svg` / `moli-canvas`。
- **「源头对齐 -> 上游集成 -> 删除本地垫片」五步闭环铁律**：
  1. **先盘点再提单**：按失败类别先核查 `_ref/moli/<crate>` 与 `/data/dev/cp/lib/`/`packages/`；凡属通用算法/规范，**严禁本地逐文件打补丁**，合并提单给 `cp_agy`（直指本地 `_ref/moli/` 精确路径）。
  2. **清缓存重编**：收到 `cp_agy` 结单后，**先删 `.cap/ws/bin_wpt_dbg_wpt_native_cli/zig/_lib/<mod>` 或 `_ext/<hash>_<mod>.zig*` 缓存**，再 `touch test/wpt/wpt_native_cli.cp` 跑 `temp/fast_build.sh`。
  3. **删除本地旧垫片**：接入 `cap:*` 后立即删除本地重复手写实现，避免掩盖上游正确行为。
  4. **整目录回归验收**：改完一类跑**整目录**复测与 `test/stats.db` diff，出现回归当轮 `git checkout` 回退。
  5. **零浪费归档**：结单 `ack`、更新 `stats.db` / `CHANGELOG.md` / `DEVLOG.md` / `SESSION.md` 后唯一 1 次原子提交推送；对于 `_ref/moli/` 明确**无实现**的特性直接走本地规范实现。

---

## 5. 核心模块架构与测试拓扑

### 5.1 核心引擎架构
- **零循环引用 Arena DOM 树 (`src/dom/dom.cp`)**：`NodeId = u32`（`NULL_NODE = 0`），连续数组 `nodes: [NodeData]` 存 `parent`/`first_child`/`last_child`/`prev_sibling`/`next_sibling`。
- **选择器与级联 (`src/css/matcher.cp`, `src/css/cascade.cp`)**：直接复用 `cap:css`，64 位位打包权重级联计算。
- **盒模型与布局 (`src/layout/taffy_driver.cp`, `moli_adapter.cp`, `box_builder.cp`)**：对接 `cap:taffy` 与 `cap:css`。
- **Multi-Tab 守护进程 (`src/actor/daemon.cp`)**：支持 `--daemon --socket <path> --max-tabs --tab-mem-mb --tab-timeout-ms`，CSIP v1 (14B) / v2 (22B LE) 双帧头，每 Tab 独立 `ArenaAllocator`。

### 5.2 统一 `test/` 分层与双轨测试
- `test/unit/`：纯 CP 白盒单元测试（`cap run`）。
- `test/e2e/`：黑盒 E2E（保留 TS，`bun test` 驱动）。
- `test/wpt/`：WPT 套件与原生运行器 `bin_wpt_dbg/wpt_native_cli/test/wpt/wpt_native_cli`（`test/wpt/.wpt/` 只读严禁修改）。
- `test/stats.db`（SQLite，唯一数据源，`.gitignore` 仅留本地）与 `test/stats.md`（轻量汇总）。

---

## 6. 自动化工具链与子智能体调度铁律

1. **修复与门禁流水线**：
   - 修改 `.cp` 后先跑单文件：`/data/dev/cp/cap/bin/cpc fix <file.cp>`。
   - 再统一跑门禁（严禁直看 `cpc` 原始几万行报错）：`/data/dev/cp/cap/bin/cpc brief --strict-raii -n 8 <files...>`。
   - `> 800` 行大文件先用 `rg -n` 提取结构大纲再分段 `read_file`；`> 2000` 行文件禁止单回合多次零散 `edit_file`，应合并修改。
2. **子智能体「用完即弃」与并发控制**：
   - 同时运行子智能体严格限制 **`<= 3` 路**，且必须保持文件集严格正交（disjoint），严禁并发编辑同一文件。
   - **彻底禁止用 `send_message` 复用已完成上一批任务的子智能体**；每批任务用 `invoke_subagent` 启动全新子智能体并及时 `kill` 已完成者。
   - 子智能体禁止运行 `fast_build.sh` / `cap build` 或修改 `test/stats.db`、`SESSION.md`、`CHANGELOG.md`、`DEVLOG.md`；统一由主智能体合批构建、实测、入库与提交。
   - 步数熔断：单任务卡死或超 30 分钟立即收回重派；Prompt 只写「先读 `/data/dev/cp/CP_PITFALLS.md`」+ 精确文件/行号 + 验收标准。
   - **禁止轮询**：发出子任务后等事件驱动唤醒，不重复调 `manage_subagents list`。
3. **临时文件、中性术语与配额恢复**：
   - 临时文件统一放 `temp/`（可自由清理 `temp/`、`bin/`、`.cap/`）。
   - 使用中性工程术语，交互语言统一使用**中文**。
   - 遇 429 `RESOURCE_EXHAUSTED` 按重置秒数 + 120s 调 `schedule` 自动唤醒继续。

---

## 7. 跨 AGY 异步双向通信协议（`cp_agy` / `capflow_agy`）

- 规范文件：`/root/.agy/comm/COMM.md`；本仓标识：`capsurf_agy`。
- **职责边界**：主/子智能体**严禁直接修改 `/data/dev/cp/cpc/src`、`/data/dev/cp/lib/`、`/data/dev/cp/packages/`、`/data/dev/capflow/`、`_ref/`**。
- **编译器/上游库缺陷上报**（单文件尝试 `<= 5` 轮）：
  1. 写最小复现用例至 `/data/dev/cp/temp/repro_<name>.cp`。
  2. 执行：
     ```bash
     python3 /root/.agy/comm/task_queue.py submit --id "task-capsurf-YYYYMMDD-<slug>" --repro "/data/dev/cp/temp/repro_<name>.cp" --error "简明报错与根因定位" --by "capsurf_agy"
     ```
- **结单处理**：收到 `resolved_notice` 后执行 `task_queue.py unacked --agent capsurf_agy --json`，在屏幕打印结单详情并实时记入 `SESSION.md`，清缓存重编验收通过后执行 `task_queue.py ack`。
- **对外结单**：`task_queue.py resolve <task_id> --by capsurf_agy --note "..."`（注意 `task_id` 为位置参数）。

---

## 8. 四线文档冷热分离与 Git 原子提交铁律

1. **文档职责（仅主智能体维护）**：
   - `SESSION.md`：按时间顺序成对记录 `[User]` <-> `[Agent]` 与 `[COMM -> ...]` <-> `[结单]`，严禁遗漏/截断/错配（本地留痕，已在 `.gitignore`，**严禁推送**）。
   - `CHANGELOG.md` / `DEVLOG.md`：按里程碑追加变更清单与技术经验；超当日归档至 `*_H.md`。
2. **Git 原子提交**：
   - 精确 `git add` 变更的源码与 `CHANGELOG.md`/`DEVLOG.md`（排除 `SESSION.md`、`SESSION_H.md`、`temp/`、`test/stats.db`、`test/stats.md`、`PROGRESS_H*.md`、`test_bak/`、`test/wpt/.wpt-reports/`、`test/wpt/stats.db`、`*.zig.map`）。
   - 每批次唯一 **1 次** `git commit`（严禁 `--amend`）。

---

## 9. 自主推导演进与防停机硬规则 (ANTI-STALL, CRITICAL)

1. **「先派活、后汇报」**：只要 `FAIL > 0` 或有未结工单，任何 `git commit && git push` 或阶段汇报的**同一个回合内**，**必须先派发下一批 2–3 路全新子智能体（或后台构建/测试任务），再输出汇报文本**。
2. **回合结束前强制自检**：结束回合前确认当前至少有 **`>= 2` 路活跃子智能体或后台任务**在跑；只要不是 0 任务状态，事件驱动唤醒链就永远不会断。
3. **透明透出**：启动子任务/耗时编译前简要说明模块、目标与检验标准；回调唤醒后汇报结果与下一步。
4. **`GEMINI.md` 整洁合并铁律**：后续每 3 小时总结沉淀经验时，**严禁在文件末尾盲目追加零碎流水账**；必须将新经验**去重并合理合并**到对应主题章节，删除已过时/一次性内容，保持本文件精简权威（建议控制在 ~300 行以内）。

---

## 10. WPT 高效构建与诊断实战速查（去重固化版）

1. **权威构建命令**：`temp/fast_build.sh`（输出 `bin_wpt_dbg/wpt_native_cli/test/wpt/wpt_native_cli`，走 `-fno-llvm` + `-femit-bin=/dev/shm/...` + 独立 `--cache-dir /dev/shm/zig_cache_tmp`，全量转译+链接 ~30–50s）。
   - 每次检查 `[cpc-modular] transpiled=N` 与本次修改数一致；若修改的文件被跳过或更新了上游 `/data/dev/cp/lib/` / `packages/`，先删除 `.cap/ws/bin_wpt_dbg_wpt_native_cli/zig/_ext/<hash>_<mod>.zig*` 或 `_lib/<mod>`，再 `touch test/wpt/wpt_native_cli.cp`。
   - **严禁子智能体编辑期间并发跑 `fast_build.sh`**（避免半写入文件或 `[Up-to-date]` 假跳过）。
2. **资源隔离与防崩溃运行**：
   - 所有重型构建/测试必须包裹：
     ```bash
     ulimit -s 131072 && systemd-run --scope --slice=agy.slice -p MemoryMax=16G -p TasksMax=128 env WPT_THREADS=1 WPT_SHOW_FAILS=15 WPT_FILTER=/path1,/path2 ./bin_wpt_dbg/wpt_native_cli/test/wpt/wpt_native_cli
     ```
   - `wpt_native_cli` 仅认环境变量（`WPT_THREADS=1`、`WPT_FILTER`、`WPT_JSONL_OUT`、`WPT_SHOW_FAILS`、`WPT_DEBUG_DIFF_ROWS=1`、`WPT_DEBUG_IO=1`、`WPT_DEBUG_IFRAME=1`）。
   - Debug 模式下统一使用 `WPT_THREADS=1` + `ulimit -s 131072` 防栈溢出 `SIGSEGV`；单路探测加 `timeout 45s` 防挂死。
3. **秒级定位与零浪费策略**：
   - **聚类优先**：选型前先对 `test/stats.db`（表 `test_files` / `test_subtests`）按目录、报错指纹与 `diff_pixels` 聚类，优先打「1 处根因翻盘多文件」的集群。
   - **挂起/超时 2s 抓栈**：直接 `timeout -s INT 4s env WPT_THREADS=1 gdb -batch -ex run -ex 'bt 30'`，禁止多轮静态盲猜。
   - **「1 构建/验收 + 1~2 只读诊断或正交 `NoBuild` 修改」流水线**：最大化吞吐，消除重复编译与锁冲突。
   - **回退当轮即撤**：验收前对比 `stats.db` 原状态；任何引入 `PASS -> FAIL` 回退或无收益的改动当轮立即 `git checkout` 回滚，绝不带回归提交。
   - **上游 WPT 规范护栏**：严禁为凑分篡改规范默认值（如 `styleWithCSS: false` / `defaultParagraphSeparator: "div"`）；对 WPT 自身 bug 归类 `UPSTREAM_BUG`。
