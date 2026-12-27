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
- **参考文档策略（省 Token 铁律）**：
  - 编码前必读 `/data/dev/cp/cp_agent_ref.md`（语法与 Top 禁手；子智能体优先读精简版 `/data/dev/cp/CP_PITFALLS.md` 约 3KB，遇生僻语法再用 `rg -n` 按行检索 `cp_agent_ref.md`）与 **`/data/dev/cp/cp_agent_lib_ref.md`**（标准库与生态包极简速查），**严禁日常全量读取 370KB 的 `/data/dev/cp/cp_lib_ref.md` 或 1 万行的 `/data/dev/cp/cp_ref.md`**；也可直接运行 `cap brief cap:<mod>` 查 API。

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
- `test/wpt/`：WPT 套件、**持久扩展清单**（如 `wpt-tests.json`、`wpt_tier1_list.txt`，**严禁仅放 `temp/` 防止误删**）与原生运行器 `bin_wpt_dbg/wpt_native_cli/test/wpt/wpt_native_cli`（`test/wpt/.wpt/` 只读；仅用户明确要求时升级上游 commit）。
- `test/stats.db`（SQLite，唯一数据源，`.gitignore` 仅留本地；基线 `suite='wpt'`，扩展目录 `suite='wpt-tier1'`）与 `test/stats.md`（轻量汇总）。
  - **唯一写入流与防错红线**：**严禁手工编辑 `test/stats.md`**，也**严禁误查空库 `test/wpt/stats.db`**；统一通过 `WPT_JSONL_OUT` 落盘后执行 `python3 scripts/stats_db.py import-jsonl <out.jsonl> --phase <N> && python3 scripts/stats_db.py report` 入库刷新。
  - **权威表结构**：`test_files(suite, path, dir, status, subtests_passed, subtests_total, diff_pixels, elapsed_ms, phase, updated_at, note)` 与 `test_subtests(suite, path, name, ...)`（注意：**`path` 不含前导 `/`**）。
- 历史完整版经验归档见 `doc/GEMINI_ARCHIVE.md`（需要查阅早期演进细节时按需 `rg` 检索，无需日常全量加载）。

---

## 6. 自动化工具链与子智能体调度铁律

1. **修复、门禁与 `cap` 工具链常用命令**：
   - 修改 `.cp` 后先跑单文件：`/root/.cap/bin/cpc check <file.cp>` 或 `/data/dev/cp/cap/bin/cpc fix <file.cp>`（`cpc fix` 每次仅接 1 文件，多文件链式 `cpc fix a.cp && cpc fix b.cp`）；
   - 再统一跑 Strict-RAII 门禁（严禁直看 `cpc` 原始几万行报错）：`/root/.cap/bin/cpc brief --strict-raii -n 8 <files...>`；
   - **`cpc brief` 与 `cap run` 串行防锁铁律**：**严禁多进程并发调用 `cpc brief`**（内部共享临时路径会触发 `pointless discard` 等竞态假阴性），必须单命令多文件串行调用；**严禁多路并发跑 `cap run`**（争抢 `.cap/zig-cache` 锁阻塞 3–5 分钟），必须合并为单条串行命令链；批量 `cpc brief` 超过 5 文件或含 `>1,500` 行大文件时前置 `ulimit -s unlimited &&`。
   - **纯 CP 单测 & 上游包验收规范**：`cap test -m <dir> --filter <name>` 必须显式加 `--filter`（直接传文件路径会触发全目录发现）；`cap:test` 匿名回调内避免直接捕获 `allocator`，把测试主体抽为顶层 `fn runXxx()!`；验收 `cp_agy` 新包/修复**必须在 CapSurf 外部工程清 `.cap/run-mod/<target>` 后用 `cap run`（或首测 `cap run -B`）实跑**。
   - **E2E (`bun test`) 专项规范**：`bun test` 断言详情与摘要输出在 **`stderr`**（须同时看 `stderr` 与 `exitCode`）；每次 E2E 回归必指定独立 `REMOTE_DEBUGGING_PORT=<port>` 并清理该端口遗留进程（`harness.ts` 会复用存活的 `19230` 旧进程导致误测旧二进制）。
   - 日常常用命令：`cap test -m --jobs 4`（并行单测，日常定向测试优先）、`cap build -r -f`（ReleaseFast 构建）、`cap slim <bin>`（原子瘦身裁剪）、`cap brief cap:<mod>`（标准库 API 速查）；
   - **省 Token 读写与大文件编辑规范**：`> 800` 行大文件先用 `rg -n` 提取结构大纲再按行分段 `read_file`；单 `.cp` 文件推荐 **≤ 1,500 行**（绝不超过 3,000 行）；修改同一文件多处时**批量合并单次 `edit_file`**（`> 2000` 行文件严禁单回合多次零散编辑）；大文件 `edit_file` 禁止单行通用 `Target`，改函数签名后必 `rg -n "<fn>\(" <file>` 核对全文件调用点。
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

1. **「先派活、后汇报」**：只要目标未完成（如 `FAIL > 0`）或有未结工单，任何 `git commit && git push` 或阶段汇报的**同一回合内**，必须先派发下一批 2 路全新子智能体（或后台构建/测试任务），再输出汇报文本。
2. **回合结束前强制自检**：只要当前仍有未完成阶段目标或未结跨 AGY 工单，结束回合前确认至少有 **`>= 2` 路活跃子智能体或后台任务**在跑；若全部阶段目标与跨 AGY 工单均已清零，则正常汇报并进入事件待命（严禁为凑数凭空制造无效任务浪费 Token）。
3. **透明透出**：启动子任务/耗时编译前简要说明模块、目标与检验标准；回调唤醒后汇报结果与下一步。
4. **`GEMINI.md` 整洁合并铁律**：推荐 **< 300 行（≤ 30 KB，按实际项目需要可适度放宽）**；每 3 小时总结沉淀经验写入固化时，严禁在文件末尾盲目追加零碎流水账，必须去重合并到对应主题章节，任务放 `TASK.md`、详细设计放 `DESIGN.md`、无需常驻的历史复盘无损归档至 `DEVLOG.md` / `doc/`。

---

## 10. WPT 高效构建与诊断实战速查（去重固化版）

1. **权威构建、线程规则与防竞态护栏（Debug 常驻增量优先）**：
   - **默认 Debug 常驻增量（`cap build -p wpt_dbg`）优先**：根目录 `cap.json` 已配置 `"profiles"."wpt_dbg"`（`entry: "test/wpt/wpt_native_cli.cp"`, `out_bin: "bin_wpt_dbg/wpt_native_cli/test/wpt/wpt_native_cli"`）；`/root/.cap/bin/cap` 默认内置常驻 Zig 0.17 原地增量编译守护进程（`cap __zigd`，`/tmp/cap-zigd-*.sock` + `/dev/shm/cap-zigd-*` 缓存，空闲 30 分钟自动退出），**无需 `-i`**。日常改码直接执行 `cap build -p wpt_dbg`（改源码后二次增量 `< 1s`；强制冷编用 `cap build -p wpt_dbg -f` / `--no-inc` / `CAP_NO_INC=1`；正式 Release 仍用 `cap build -r -f`）。已停用旧绕路脚本 `temp/fast_build.sh`。
   - **最新 CP 线程规则**：多线程入口支持源码装饰器 `@worker(<spec>)`（单数 `@worker`，如 `@worker(0)` / `@worker(4)` / `@worker("1/2")` / `@worker(-1)` / `@worker("max")`）或 CLI `cap build -w <spec>` / `cap run -w <spec>`（优先级：`CP_WORKER_COUNT > -w > @worker(...) > cap.json`）；`wpt_native_cli` 同进程内多线程直连内核并行执行（`runWptFileBatchConcurrent` 使用原生 `spawn.cpu({ stack_size: 64 * 1024 * 1024 }, ...)` + `task.join()`）。
   - **构建四项硬护栏**：
     1. 外层必加 `set -e`（`bash -lc 'set -e; ulimit -s 262144; export RUST_MIN_STACK=268435456; /root/.cap/bin/cap build -p wpt_dbg'`），并核查输出中 `[cpc-modular] transpiled=N` 与修改数一致且无 `error[E0202]`/`CompileFailed`；
     2. 更新了上游 `/data/dev/cp/lib/` / `packages/` 或 `cap_modules/*` 时，先删 `.cap/zig-wpt_dbg/_ext/<hash>_<mod>.zig*` 或 `_lib/<mod>` 再 `cap build -p wpt_dbg`；
     3. **严禁子智能体编辑期间并发或重叠触发 `cap build -p wpt_dbg`**（避免半写入文件或损坏增量状态）；`git checkout` 回滚源码后必须同步重编 `bin_wpt_dbg` 再跑下一轮探针；
     4. **隔离快照双路零竞态**：每次构完立刻 `cp -f bin_wpt_dbg/wpt_native_cli/test/wpt/wpt_native_cli temp/wpt_dbg_pXXXX`，只读诊断路跑快照、修改/构建路独占 `bin_wpt_dbg`（确认无在途只读子智能体引用后再删旧快照）。
2. **资源隔离、禁重测与批量扫描验收流程（先全量扫描入库 -> 按根因分类 -> 批量修复 -> 批量复测）**：
   - **严禁「改 1 个问题 -> 编 1 次 -> 测 1 次」**！新目录/新批次必须先批量扫描，能过的先过掉，失败全部登记 `test/stats.db`，按根因/报错指纹聚类（不一定按目录）统一批量修复后一次编译复测。
   - **已全绿禁重测 + 历史失败先“零重编复测收割”**：`test/stats.db` 已登记 `PASS` 的目录/用例**禁止重复全跑**（除非改了共享核心做冒烟/兄弟回归）；排查历史 `FAIL` 目录前，**第一步先用当前最新二进制零重编复测一次**，白捡前序升级带来的免费转绿。
   - **前置 10s 极速冒烟 + 同组兄弟回归**：增量编译后先从 `stats.db` 抽 20–50 个 `elapsed_ms > 0 AND elapsed_ms < 250`（剔除 `http-cache`/`iframe`/`wasm`/`crash`）的 `PASS` 样本，用 `WPT_THREADS=1` 跑 10–15s 冒烟；改 `border-collapse` / `grid-self-baseline` / `abspos-in-inline` 等高耦合逻辑时同批连跑同组已 `PASS` 兄弟用例；抓到回归秒级单文件 `git checkout`，绝不浪费 3 分钟跑全目录。
   - **逐文件批跑防挂死 & 防假 PASS**：
     - **严禁裸跑多文件 `WPT_FILES_LIST` 验收**（单条挂死会拖死整批 30+ 分钟），必须套**逐文件 `timeout 12~30` 循环**；
     - 循环复用 `WPT_JSONL_OUT` 临时文件前**必须先 `rm -f <out.jsonl>` 并检查退出码**，否则崩溃/失败用例会复用上一条成功输出制造**假 PASS**；
     - `WPT_SHOW_FAILS` 会截断输出，看全量失败子测试必切 **`WPT_JSONL_OUT=/dev/stderr`**；Python 解析 JSONL 统一 `open(..., encoding="utf-8", errors="replace")` 防孤立 UTF-16 代理对崩溃。
   - **并发进程上限与 `ReleaseFast` 双轨**：
     - 所有重型构建/测试必须包裹：
       ```bash
       ulimit -s 131072 && systemd-run --scope --slice=agy.slice -p MemoryMax=16G -p TasksMax=128 env WPT_THREADS=1 WPT_SHOW_FAILS=15 WPT_FILTER=/path1,/path2 ./bin_wpt_dbg/wpt_native_cli/test/wpt/wpt_native_cli
       ```
     - 单 `systemd-run` scope（`TasksMax=128`）内并发 `WPT_THREADS=1` 进程上限 **`<= 4~5` 路**（超 8 路易静默 `NO_OUT`）；重型分片（如 `editing/run/*.html?*-*`）按 `chunks[i % 5]` 轮询打散，单路加 `timeout 120~150`。
     - 超大 JS 套件（`multitest.html`、`Range-mutations-dataChange`）留待独立 `bin_wpt_rel`（`ReleaseFast`）批跑；定期对历史 `TIMEOUT` 用例放宽 `timeout 180+` 单跑回收真实 `PASS`。
   - `wpt_native_cli` 仅认环境变量（`WPT_THREADS`、`WPT_FILTER`、`WPT_FILES_LIST`、`WPT_JSONL_OUT`、`WPT_SHOW_FAILS`、`WPT_DEBUG_DIFF=1`、`WPT_DEBUG_DIFF_ROWS=1`、`WPT_DEBUG_IO=1`、`WPT_DEBUG_IFRAME=1`）；Debug 模式下若遇栈溢出 `SIGSEGV` 或并发数据竞争，切回 `WPT_THREADS=1` + `ulimit -s 131072` 定位，单路探测加 `timeout 30~45s` 防挂死。
3. **秒级定位、零浪费策略与 CapSurf 高危禁区**：
   - **聚类优先 & 对比表只放变化**：选型前先对 `test/stats.db`（`test_files` / `test_subtests`）按报错指纹、`diff_pixels` 或 `(subtests_total - subtests_passed) <= 2` 聚类，优先打「1 处根因翻盘多文件」集群；阶段对比汇报表格**只放相对上次发生变化的项**（持平项不入表）。
   - **零重编 Reftest 定位 + `-ref.html` 反向证伪**：优先用 `WPT_DEBUG_DIFF=1`（输出 `DIFF_BBOX`）与 `WPT_DEBUG_DIFF_ROWS=1`（RGBA + ASCII 差异）定位；当 test 端数学验证无误但仍有小像素差时，**第一时间检查 `-ref.html` 自身渲染/合成路径**。
   - **挂起/超时 2s 抓栈**：直接 `timeout -s INT 4s env WPT_THREADS=1 gdb -batch -ex run -ex 'bt 30'`，禁止多轮静态盲猜。
   - **「1 构建/验收 + 3 路正交子智能体满编并行」五项加速铁律**：
     1. **批跑默认 `WPT_THREADS=16`**（相比 `WPT_THREADS=4` 提速 3–4×：`service-workers/` 193 例 ~90s → ~22s，`resource-timing/` ~34s → ~10s）；
     2. **严格合批编译**（严禁改 1 个小点编 1 次）：攒齐 2–3 个正交模块的修复后，统一跑 1 次 `cap build -p wpt_dbg` 同时拿 15–30+ PASS；
     3. **先 1s 定向探针、后全目录扫盘**：编译后先只跑目标失败用例（`WPT_FILES_LIST` 1–3 文件，`< 1s`），确认翻盘后再跑 `72/72` 冒烟 + 整目录回归，杜绝无效全扫；
     4. **满编 3 路严格正交子智能体**（规则上限 `<= 3`）：同时派 3 路文件集互不重叠的簇（如 `navigation-api/` + `trusted-types/` + `custom-elements/` 或 `resource-timing/` + `focus/` + `custom-elements/`），主智能体专注合批门禁、`cap build -p wpt_dbg`、入库与提交；
     5. **常驻增量 `cap build -p wpt_dbg`**：依赖 `cap __zigd` 原地增量链接 + 13M release `cpc`（`cpc check` 1.5 万行 `0.14s`，无改码 `touch` 重编 `0.41s`，单文件改动 `1.06–1.62s`，3–6 文件合批 `6.59–11.61s`），彻底停用旧 `temp/fast_build.sh`。
   - **回退当轮即撤**：验收前对比 `stats.db` 原状态；任何引入 `PASS -> FAIL` 回退或无收益的改动当轮立即 `git checkout` 回滚（若为单文件罪魁，仅单文件回滚保其余收益），绝不带回归提交。
   - **上游 WPT 规范护栏**：严禁为凑分篡改规范默认值（如 `styleWithCSS: false` / `defaultParagraphSeparator: "div"`）；直接读原文实锤的 WPT 自身 bug / `subsetTest` 跨分片缺陷归类 `UPSTREAM_BUG`。
   - **CapSurf 专项高危禁区**：
     - **`WPT_FILES_LIST` 与 `stats_db.py` 规范**：`WPT_FILTER` 对部分 `wpt-tier1` 路径不匹配，统一用**无前导 `/` 的 `WPT_FILES_LIST=<file>`**（严禁在 `xargs bash -c` 内用 `<(echo)` 导致 fd 消失假超时）；`WPT_THREADS=16` 批量扫盘**仅导入核验 `PASS` 行**（少量用例对并发敏感），入库前必 `.lstrip("/")` 防脏目录行。
     - **`ttDispatchViolation` 禁改异步**：将 `trusted_types_impl.cp` `ttDispatchViolation` 改为 `queueMicrotask` 或 `setTimeout(0)` 会立刻回归 **23 条 `trusted-types-reporting*.html`**（同步断言违规计数）。
     - **QuickJS C-API 所有权转移禁双重释放**：如 `navMakeResultPair(ctx, realm_g, c, f)` 已接管 `c`/`f`（`JS_SetPropertyStr` 不 dup），调用方再调 `JS_FreeValue` 会直接 `SIGSEGV at 0x8`。
     - **`taffy_driver.cp` 双轨写回**：严禁直接调 `ctx.taffy_tree.setStyle`（触发 `cloneStyleTracks` UAF）；修改非轨道样式用 `td_setStylePreservingTracks`，更新 `grid_template_columns/rows` 用 `td_setStyleWithNewTracks`。
     - **严禁在 `editing/` 热路径调 `getComputedStyleProp`**（每次触发 8.2MB 全量 layout 重算致超时/OOM）；只读内联 `style.display` 或 `getRawComputedMapReadonly`。
     - **`cssom_norm_impl.cp` 禁改避坑**：L2030 存在基线 `E0200`，颜色/序列化小补丁优先放 `window_css_gcs_impl.cp` / `window_css_rules_impl.cp` / `cssom_props_impl.cp`。
     - **WAMR 双引擎边界**：静态 `build-capsurf/libiwasm.a`（`FAST_INTERP+SIMD`）与动态 `dlopen` `build-capsurf-classic/libiwasm.so`（`CLASSIC_INTERP+MULTI_MEMORY+MEMORY64+EXCE_HANDLING+GC`）严格 `use_classic` 指针隔离，严禁混调或覆盖 `build-capsurf/`。
