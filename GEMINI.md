# CapSurf: Million-Agent Native Headless Browser in CP (`GEMINI.md`)

## 1. 项目定位与核心基建

你正在开发 **CapSurf** —— 一款使用 **CP 编程语言** 原生编写、专为百万级 AI Agent 并发设计的超轻量无头浏览器引擎。

- **核心优势**：零 GC、编译期借用与排他安全（根除内存泄漏与悬垂引用）、单实例百 KB 级内存、支持完整 CSS3 选择器匹配与盒模型坐标计算（`getBoundingClientRect`），同时支持独立单二进制运行（`cap build -r -f`）与 Nest 容器动态库热加载（`cap build -b`，编译宏 `@is_nest`）。
- **核心使命践行（最高优先级）**：
  - **可变性排他收窄**：所有方法与函数严格区分只读（省略首参 + 体内 `_`、形参 `v: T`）与独占可变（首参 `*_`、形参 `v: *T`），消除指针别名引发的并发数据竞争与悬垂引用。
  - **所有权转移明确化**：资源释放与跨状态传递显式标注 `move _` / `move v: T` / `own v: T`，禁止隐式浅拷贝与双重释放。
  - **RAII 生命周期保障**：配合 `defer` 资源析构与 Arena 批量管理，利用 CP 编译器生命周期分析，实现零内存泄漏的工业级运行时。
- **内置一等公民与标准库直接复用（源码位于 `/data/dev/cp/lib/`）**：
  - **全局一等公民（无需 `import`）**：
    - `std.*`：直接使用 `std.*`（**严禁写 `const std = @import("std");`，严禁为调 `std` 使用 `zig {}`**）。
    - `JSON` 与 `RegExp`：直接使用 `JSON.stringify(val)`、`JSON.parse<T>(str)`、`JSON.parse(str)` 以及 `/pattern/flags` 或 `new RegExp(pattern, flags)`（废除旧版 `@json_parse`）。
  - **`cap:css`（已全面实装，路径 `/data/dev/cp/lib/css`）**：源自 Bun/LightningCSS 与 Mozilla Servo，包含完整的 CSS Parser、Selectors、Rules、Properties、Values。
  - **`cap:encoding`（已实装，路径 `/data/dev/cp/lib/encoding`）**：支持 Base64 等标准编码算法。
  - **其他已实装标准库**：`cap:http`、`cap:ws`、`cap:url`、`cap:conf`、`cap:event`（含 `event_loop`）、`cap:io`、`cap:sync`、`cap:net`、`cap:pack`（压缩/归档）、`cap:crypto`。
- **参考文档策略**：
  - cp规范精简版 **`/data/dev/cp/CP_PITFALLS.md`**（约 3KB，与本文件第 2 节同源维护）。
  - **严禁子智能体全文读取 57KB 的 `/data/dev/cp/cp_agent_ref.md`**！子智能体启动只读 `/data/dev/cp/CP_PITFALLS.md`；仅当主智能体遇到生僻语法时，才用 `rg -n` 按行检索 `/data/dev/cp/cp_agent_ref.md`。

---

## 2. 最新 `cpc` 绝对语法红线与代码生成速查（唯一权威标准）

编写或修改任何 `.cp` 文件时，必须 100% 遵守以下最新 `cpc` 规则（严禁混入 Zig/Rust 旧语法）：

1. **变量与常量**：
   - 仅用 `const`（只读）与 `let`（可变）；**严禁使用 `var` 或 `let mut`**！
   - 忽略表达式返回值统一写：`* = expr;`（**严禁写 `_ = expr;`**，因为 `_` 专用于表示当前实例接收者）。
   - 空切片初始化：直接写 `= []`（**严禁写 `&.{}`**）；若需特定类型可变空切片，可在模块顶层声明 `let empty_x: [0]T = [];` 并取 `empty_x[0..0]`。
2. **函数签名、形参、接收者与返回值**：
   - **方法接收者**：**严禁使用 `self` 或 `this`**！方法体内统一用 `_`（或 `_.field`）访问当前实例。只读实例方法**必须省略首参**（写 `(_)` 会报 `E0123`）；修改字段或 `init` 方法首参写 `*_`；消耗自身所有权写 `move _`。
   - **函数形参**：只读传参写 `v: T`；可变借用形参写 `v: *T`；所有权转移写 `move v: T` 或 `own v: T`（**严禁写 `*v: T`、`mut v: T` 或 `let v: T`**；若需在函数内修改按值传入的标量，在函数体首行写 `let p = v;`）。
   - **返回类型**：有返回值必须写 `): T`；无返回值全场景**直接省略 `: void`**（若可能返回错误写 `fn foo()!`；注：指针类型 `*void` 保留）。
   - **编译期与泛型参数**：泛型推导占位符用 `auto`（严禁 `any`）；编译期类型参数写 `comptime T: type`（不要写 `@comptime`）；线程局部变量写 `@tls pub let x: T = ...;`（`@tls` 必须在 `pub` 之前）。
   - **规避 `.slice(arg)` 解析歧义**：对自定义对象调用单参数 `obj.slice(arg)` 会被当作数组切片，须改写为 `const sliceFn = Type.slice; sliceFn(obj, arg)`。
3. **后缀类型修饰符与指针体系**：
   - **后缀修饰**：可空类型写 `T?`（**严禁写前缀 `?T`**）；错误联合写 `T!` 或 `T ! ErrType`（正常类型在前，严禁写 `Err!T`）；可空且可错写 `T?!`。
   - **指针优先级**：`*T?` 会被解析为 `*(T?)`；**可空指针必须写为 `(*T)?` 或 `*T!?`**。
   - **裸指针与 Unsafe**：无类型裸指针写 `*!`（非空）或 `*!?`（可空）或 `*void`；多元素连续裸指针写 `[*]u8!` / `[*]const u8!`。对裸指针执行切片 `ptr[0..len]`、解引用 `ptr.*` 或 `@ptrCast`/`@alignCast` 必须包裹在 `unsafe { ... }` 块中。
4. **控制流、圆括号铁律与解包 (`:=`)**：
   - **圆括号强制铁律 (`E0101`)**：`if (...)`、`while (...)`、`for (...)`、`switch (...)` 的条件或迭代头**必须外包圆括号 `()`**！
   - **海象解包 (`:=`)**：**彻底禁止 `|capture|` 管道捕获**！只读非空解包写 `if (v := opt)`、`while (v := it.next())`；可变指针就地解包写 `if (*v := opt)`（**严禁 `if (let v = e)`**）。注意：不要在三元或赋值表达式位置（如 `const x = if (v := opt) ...`）使用 `:=`，请先声明 `let x = ...;` 再用语句级 `if (v := opt)`。
   - **循环语法**：`for (v of arr)`（只读）、`for (*v of arr)`（可变）、`for (move v of arr)`（消费），迭代变量无需写 `const`/`let`；支持步进循环 `while (cond) : (i += 1) { ... }`。
   - **逻辑与错误处理**：布尔逻辑严格用 `&&` 与 `||`（严禁 `and` / `or`）；空值合并用 `??`；错误冒泡用后缀 `expr?`（**严禁前缀 `try expr`**）；错误捕获用 `expr catch val`。
   - **`switch` 规范**：缺省通配分支写 `* => ...` 或 `else => ...`；赋给 `u8`/`u32` 等无符号变量时，字面量分支写 `@as(u32, 0)` 避免默认推导为 `i32` 触发 `E0207`。
5. **结构体、枚举、可见性与 `@root struct` 铁律**：
   - **默认可见性**：`struct` 的字段与方法、`enum` 的方法**默认均为 `pub`，严禁在内部写多余的 `pub`**！静态方法必须显式写 `static fn`。
   - **结构体字面量**：写 `Foo{ a: 1, b: 2 }` 或 `{ a: 1, b: 2 }`（字段不加前导点 `.a = 1`）。
   - **二级子结构体提升铁律**：`struct`、`@root struct` 或 `enum` 内部嵌套的二级子结构体或复杂常量初始化器不会被 `cpc` lowering。**必须将所有辅助/子结构体、枚举提升到模块顶层声明（位于 `@root struct` 外部），再在父结构体内写 `pub const Sub = TopLevelSub;`**。`@root struct Name { ... }` 仅包裹自身字段与自身方法。
   - **枚举 `name` 冲突规避**：若带载荷联合体含名为 `name` 的变体，使用 `pub union(enum) Foo` 声明，避免与 `enum` 自动生成的 `name()` 方法冲突。
6. **关键字避让与转义**：
   - `err` 是关键字，**严禁将任何变量、形参或错误捕获载荷命名为 `err`**（统一命名为 `e`）。
   - 遇到 `in`, `as`, `let`, `import`, `arena`, `from`, `impl`, `meta`, `macro`, `err`, `type` 作为字段/方法/枚举变体名时，必须转义为 `@"in"`, `@"arena"`, `@"type"` 等。
7. **模块导入与 C-FFI (`@c`)**：
   - 模块导入：`import Foo from "./foo.cp";` 或 `import { Bar } from "cap:css";`（严禁 `@import`）。
   - C-FFI 块：`@c { "header.h", fn foo(a: i32): i32; struct bar { ... } enum baz: c_int { ... } }`，导出写 `pub @c { ... }`，**块内严禁写 `pub` 或 `extern`**。

---

## 3. 目录拓扑与参考源码映射 (`vendor/`)

工作区 `/data/dev/capsurf/vendor/` 下已备好参考源码，按以下规则吸收迁移（**严禁引入任何 AGPL 代码如 Lightpanda**）：

- `vendor/html5ever` (Rust, MIT/Apache-2.0)：
  - 重点读取 `html5ever/src/tokenizer/` 与 `html5ever/src/tree_builder/`，迁移为纯 CP 代码 `src/html/tokenizer.cp` 与 `src/html/tree_builder.cp`。
  - **关键改造**：彻底抛弃 `StrTendril`，全部替换为 CP 零拷贝切片 `[]const u8` / `string`；将 `TreeSink` 的 `Handle` 固定为 `u32` (`NodeId`)，直接调用 `src/dom/dom.cp` 的方法建树。
- `vendor/lexbor` (C99, Apache-2.0)：
  - 仅提取 `source/lexbor/html/` 下的预生成静态查找表（如命名字符实体表 `&amp;`、标签静态哈希表），转化为 CP 静态常量表 `src/html/entities.cp`。
- `vendor/taffy` (Rust, MIT)：
  - 参考其 Flexbox 与 CSS Grid 布局数学计算逻辑，实现 `src/layout/layout.cp`。
- `vendor/quickjs` (C, MIT)：
  - 通过 `@c` 绑定 `quickjs.h`，在 `src/js/qjs_engine.cp` 中封装 `JSRuntime` 与 `JSContext`，并通过 `JS_SetInterruptHandler` 接入 Reductions 抢占式中断控制，防止网页恶意死循环。
- `vendor/kitesurf` (TS/Rust, Apache-2.0)：
  - 参考其 TypeScript 编写的 CDP 协议栈与 Web API (`window`, `document`, `EventTarget`, `MutationObserver`)，迁移至 `src/cdp/` 与 `src/dom/`。
- **`_ref/moli/` (Rust，已通过 160 万+ WPT 测试，首选源头对齐参考仓，严禁直接修改或提交 `_ref/`)**：
  - **核心原则**：严禁在最后长尾阶段盲目逐文件修补试错；遇到整类缺失能力或规范偏差时，**优先直接对照 `_ref/moli/` 对应 crate 的完整实现从源头对齐，批量一次性解决**：
    - `moli-layout`：Grid、Subgrid、Baseline 对齐、Lists (`list-item` / marker / counter)、分页/碎片化布局参考；
    - `moli-css-parse`：CSS 解析、相对颜色、动画/`calc-size` 插值参考；
    - `moli-dom`：DOM Range (`insertNode` / `surroundContents`)、MutationObserver、事件分派与滚动参考；
    - `moli-web-mime`：MIME Type 解析（对应 `mimesniff/mime-types/parsing.any.html`）；
    - `moli-url`：URL / URLPattern 解析与匹配规范参考；
    - `moli-broadcast-channel` / `moli-message-port`：BroadcastChannel / MessagePort / CloseEvent 语义参考；
    - `moli-webapi` / `moli-webidl` / `moli-wpt-compat`：WebIDL 绑定、`current-realm` 与 WPT 兼容行为参考；
    - `moli-paint` / `moli-svg` / `moli-canvas`：字体 caps、绘制与 Canvas text measure 参考。
  - **上游沉淀与跨 AGY 协作铁律**：凡属通用可复用模块/标准库能力（如 `moli-web-mime`、`moli-url`、`moli-broadcast-channel`、`moli-layout` 通用算法等），**通过 `python3 /root/.agy/comm/task_queue.py submit` 提交工单给 `cp_agy`**，并在描述中直指本地路径 `/data/dev/capsurf/_ref/moli/<crate>` 免去重复 clone，由 `cp_agy` 集成至 CP 内置标准库（`cap:*`）或可安装包后，本仓通过 `import` / `cap add <pkg>` 直接接入并批量验收。
  - **「源头对齐 -> 上游集成 -> 删除本地垫片」五步闭环铁律（2026-12-25 P2674–P2678 实测固化：20 分钟净删 152 行本地代码、净增 +874 子测、清零 `/mimesniff/mime-types/` 与 `/urlpattern/`）**：
    1. **先盘点再提单**：按失败类别先核查 `_ref/moli/<crate>` 与 `/data/dev/cp/lib/` 是否已覆盖；凡属独立通用算法/规范，**严禁在本地逐文件打补丁**，合并成一张总工单（直指本地 `_ref/moli/` 精确路径）投递 `cp_agy`。
    2. **清缓存重编**：收到 `cp_agy` 结单后，**必须先删除 `.cap/ws/bin_wpt_dbg_wpt_native_cli/zig/_lib/<mod>` 缓存**（防止 `cpc` 跳过上游库重转译），再 `touch` 引用文件并跑 `fast_build.sh`。
    3. **删除本地旧垫片**：接入 `cap:*` 后，立即删除本地重复的手写实现或二次折叠垫片（如 `jsNewCanonicalPatternString`、`rrParseAndSerializeMime`），避免掩盖上游正确行为。
    4. **整目录回归验收**：改完一类立即跑**整目录**复测与 `test/stats.db` diff，若发现局部回归先回退定位，绝不带回归提交。
    5. **零浪费归档**：结单 `ack`、更新 `stats.db` / `CHANGELOG.md` / `DEVLOG.md` / `SESSION.md` 后执行唯一 1 次原子提交推送；对于 `_ref/moli/` 明确**无实现**的特性（如 `subgrid`、`text-box-trim`、`calc-size`、table 分页重复表头）直接走本地规范实现，不提无效工单。

---

## 4. 核心模块架构规范

### 4.1 零循环引用 Arena DOM 树 (`src/dom/dom.cp`)

- 严禁在 DOM 节点间使用双向裸指针链表！
- 定义 `pub type NodeId = u32; pub const NULL_NODE: NodeId = 0;`。
- `Document` 持有连续动态数组 `nodes: [NodeData]`（下标 `0` 固定为 `NULL_NODE` 哨兵）。
- 每个 `NodeData` 通过 4 字节 `u32` 存储 `parent`、`first_child`、`last_child`、`prev_sibling`、`next_sibling`。节省 40% 内存，100% 免疫借用冲突，且支持 `querySelectorAll` 极速线性数组扫描。

### 4.2 对接 `cap:css` 实现选择器引擎与级联计算 (`src/css/matcher.cp` & `src/css/cascade.cp`)

- 直接复用 `/data/dev/cp/lib/css` (`cap:css`)。
- 在 `src/css/matcher.cp` 中实现基于 `Selector.components.items` 的状态机匹配：支持 `.local_name`、`.id`、`.class`、属性匹配（`=`, `~=`, `|=`, `^=`, `*=`, `$=`）、结构伪类（`:nth-child`, `:first-child`, `:last-child`, `:only-child`, `:empty`, `:root`）、逻辑伪类（`:is`, `:where`, `:not`, `:has`）及全部组合子（`>`, ` `, `+`, `~`）。
- 在 `src/css/cascade.cp` 中实现 64 位位打包权重级联计算：`weight: u64 = (important << 63) | (specificity << 32) | source_order`，遍历 `StyleRule` 的 `declarations` 与 `important_declarations`，生成每个节点的 `ComputedStyle`。

### 4.3 盒模型与 Flex/Grid 几何布局 (`src/layout/layout.cp`)

- 从 `ComputedStyle` 提取 `Display`（区分 `.keyword` 如 `none`/`contents` 与 `.pair` 如 `block`/`flex`/`grid`）、`Visibility`、`BoxSizing`（`content-box` vs `border-box`）、`Size`（`width`/`height`）及 `Margin`/`Padding`。
- 计算每个 `NodeId` 的屏幕像素几何框 `Rect { x: f32, y: f32, width: f32, height: f32, visible: bool }`，支撑 `getBoundingClientRect()` 与 AI Agent 视觉坐标提取。

---

## 5. 分阶段执行流水线（Execution Milestones）

严格按阶段推进，**每批文件必须通过 `cpc fix` + `cpc brief`（或 `cap test`）验证闭环，绝不带病进入下一阶段**：

- **Milestone 1（Arena DOM 与 `cap:css` 选择器/级联/布局闭环）**：
  1. 实现 `src/dom/dom.cp`（`Document`, `NodeData`, `ElementHandle`）。
  2. 实现 `src/css/matcher.cp`（对接 `cap:css` 的 `SelectorList` 与 `Component`）。
  3. 实现 `src/css/cascade.cp` 与 `src/layout/layout.cp`。
  4. 编写 `tests/test_css_layout.cp`，验证 `querySelectorAll` 与 `getBoundingClientRect` 坐标计算准确无误。
- **Milestone 2（纯 CP HTML5 解析器迁移）**：
  1. 从 `vendor/html5ever` 与 `vendor/lexbor` 迁移实现 `src/html/entities.cp`、`src/html/tokenizer.cp` 与 `src/html/tree_builder.cp`。
  2. 实现 `Document.parseHtml(html_str)`，编写 `tests/test_html_parser.cp` 验证复杂嵌套与未闭合 HTML 解析后能直接跑通 CSS 查询与布局。
- **Milestone 3（QuickJS-NG 引擎绑定与 DOM API 挂载）**：
  1. 编译 `vendor/quickjs` 为静态库，在 `src/js/qjs_engine.cp` 中通过 `@c` 绑定并注入 Reductions 中断钩子。
  2. 将 `document.querySelector`、`getElementById`、`createElement`、`innerHTML`、`getBoundingClientRect` 暴露给 JS 上下文，通过 `tests/test_js_dom.cp`。
- **Milestone 4（CDP 协议服务端与双模构建发布）**：
  1. 基于 `cap:http` 与 `cap:ws` 实现 `src/cdp/server.cp`，兼容 Puppeteer / Playwright / AI Agent 连接。
  2. 验证独立构建 `cap build -r -f` 与 Nest 容器构建 `cap build -b`。

---

## 6. 自动化工具链、Token 极致节省与子智能体调度铁律 (CRITICAL)

为防止配额因长上下文累积而耗尽，主/子智能体必须严格执行以下纪律：

1. **强制工具映射与自动化修复流水线**：
   - **若迁移源为 `.zig`**：先运行 `python3 scripts/zig2cp_prep.py <a.zig> ...` 生成 80% 转换初稿。
   - **若迁移源为 `.rs` / `.ts` / 新写 `.cp`**：优先调用 `write_file` / `edit_file` 编写 `.cp` 代码，写完后**第一步立即运行编译器内置自动修复**：
     ```bash
     /data/dev/cp/cap/bin/cpc fix <file.cp>
     ```
     利用编译器自动完成 `E0101`..`E0126`（括号、`?T`->`T?`、`|v|`->`:=`、`* =`、`*_` 等）的多轮就地机械修复！
   - **聚合诊断与门禁验证（严禁直接查看 `cpc` 原始几万行报错！）**：
     统一使用编译器内置 `cpc brief` 子命令（已内置 `zig` 版本兜底与 4 门禁检查，无需调用外部脚本）：
     ```bash
     /data/dev/cp/cap/bin/cpc brief -n 8 <a.cp> ...
     ```
     同类错误在文件中一次性修完再重编，严禁修一行编一次。
   - **大文件阅读**：调用 `read_file`（指定 `StartLine`/`EndLine`）；对 `> 800` 行的大文件（如 `html5ever/tree_builder/mod.rs`），先用 `run_command` 执行 `rg -n` 提取结构大纲，再分段读取。
2. **子智能体「用完即弃」与并发上限 `<= 2` 铁律**：
   - 同时运行的子智能体严格限制在 **最多 2 路**。
   - **彻底禁止通过 `send_message` 向已完成上一批任务的子智能体追加新任务**（复用会导致 200k+ Tokens $O(N^2)$ 爆炸）！每批任务必须通过 `invoke_subagent` 启动**全新子智能体**（从 0 上下文起步）。
   - **踩坑表驱动 Prompt**：给子智能体的 Prompt 只写「先读 `/data/dev/cp/CP_PITFALLS.md`，按规范完成指定文件并通过 `cpc fix` 与 `cpc brief` 门禁」，不再内联长篇语法说明，也不包含复杂正则字符串。
   - **步数熔断与大文件拆分**：子智能体单文件 `<= 50` 步仍未过门禁立即汇报 `BLOCKED` 并停止；`> 2,500` 行的大文件（如 `tree_builder`）按状态段拆给多个全新子智能体分治。
   - **主智能体禁止轮询**：发出子任务后只等唤醒，不得重复调用 `manage_subagents list` 或解析 transcript。
3. **临时文件与中性化汇报规范**：
   - 所有临时探测文件、最小复现用例统一存放在 `temp/` 目录（具备直接清理 `temp/`、`bin/`、`.cap/` 的完全权限，无需向用户确认）。
   - 在撰写文档及汇报时使用中性工程术语（用「异常边界防护 / 畸形报文校验」替代含 attack/exploit 词汇，用「资源耗尽防护」替代 bomb/flood，用「终止生命周期」替代敏感进程控制词）；交互语言统一使用**中文**。
4. **配额耗尽（Quota Exhaustion 429）自主定时恢复**：
   - 若遇到 `RESOURCE_EXHAUSTED (code 429): ... Resets in XhYmZs`，主智能体计算重置秒数 + 120 秒缓冲，调用 `schedule(DurationSeconds=..., Prompt="配额已重置，请检查状态并继续迁移")` 注册单次唤醒定时器后立即休眠结束轮次；唤醒后重派全新子智能体。
5. “针对 > 800 行的大文件，推荐优先使用 rg -n "^(pub\s+)?(fn|class|export|const)\s+" <path> 秒级提取全局结构与方法大纲，再精准使用 read_file 查阅目标实现，消除跨 800行多次分段读取的往返开销。”
6. “修改超过 2000 行的文件时，禁止单回合多次调用编辑工具，必须一次性合并修改（或先拆分子模块）”

---

## 7. 与上游 `cp agy` 跨智能体异步双向通信协议（多 AGY 路由隔离与语法广播）

1. **标准操作指令**：`/root/.agy/comm/COMM.md`文件，熟悉多AGY通信机制与指令。
2. **职责边界与多 AGY 隔离铁律**：

- 当前项目名称为`capsurf`，agy名称为`capsurf_agy`。
- **主智能体 (`capsurf_agy`) 与子智能体严禁直接修改 `/data/dev/cp/cpc/src` 编译器源码！**
- 所有 `cpc` 编译器 Bug 或缺失特性，必须且只能通过 `COMM.md` 中约定的方式提交给上游 `cp agy` 修复。

3. **遇到`cp`编译器缺陷时的标准上报流程（绝不单点死锁、绝不用非标语法绕过）**：

- 单个文件编译修复尝试不超过 **5 轮**（Token 熔断安全阀）；
- 提炼 `<= 10` 行最小可复现代码写入 `/data/dev/cp/temp/repro_<name>.cp`；
- 调用投递脚本：
  ```bash
  python3 /root/.agy/comm/task_queue.py submit --id "task-capsurf-YYYYMMDD-<slug>" --repro "/data/dev/cp/temp/repro_<name>.cp" --error "简明报错说明与代码生成根因定位" --by "capsurf_agy"
  ```
- 将受阻文件标记为 `BLOCKED`（保留原 `<stem>.zig` 不被破坏），立即切换迁移下一个无依赖模块。

4. **查看看板状态**：
   ```bash
   python3 /root/.agy/comm/task_queue.py list
   ```
5. **收到 `cp agy` 结单通知时**：必须在对话屏幕显式打印结单详情（Task ID、修复结论、复现验证结果），**第一时间实时追加写入 `SESSION.md`**，并立即用新 `cpc` 编译解封此前 `BLOCKED` 的文件。

---

## 8. 四线文档冷热分离与 Git 原子提交铁律

1. **四线文档冷热分离（仅主智能体维护，子智能体严禁修改）**：
   - **热日志文件（仅记录当日活动，单行精简追加）**：
     - `SESSION.md`：按时间顺序追加用户完整指令、阶段报告、以及与 `cp agy` 的每一次通信详情（严禁覆盖或删减，实时记录）。**审计零丢失与零错配铁律**：每次响应用户指令或收到 `cp_agy` 工单投递/结单通知时，必须在 `SESSION.md` 中成对、按时间顺序真实记录「`[User]` 完整指令 <-> `[Agent]` 对应回应」及「`[COMM -> cp_agy]` 提交 <-> `[cp_agy 结单]` 验收」条目，严禁遗漏、截断或张冠李戴错配！
     - `CHANGELOG.md`：按里程碑追加新增/修改的文件清单。
     - `DEVLOG.md`：按里程碑追加核心技术方案与排障经验。
   - **冷归档文件**：超过当日的历史记录归档至 `SESSION_H.md`、`CHANGELOG_H.md`、`DEVLOG_H.md`。
2. **Git 原子提交铁律（仅主智能体执行）**：
   - 每完成一个 Milestone 子阶段或 3~5 个模块闭环验证后，先更新 `SESSION.md`（仅本地留痕，已加入 `.gitignore`，**严禁推送到 GitHub**）、`CHANGELOG.md`、`DEVLOG.md`。
   - 精确 `git add` 变更的源码与文档（排除 `SESSION.md`、`SESSION_H.md`、`temp/` 与 `*.zig.map`），只执行唯一 **1 次** `git commit`（严禁 `--amend` 或事后二次补交）。

---

## 9. 自主推导演进、双智能体流水线与屏幕透明透出铁律 (AUTONOMOUS EXECUTION & TELEMETRY)

1. **自主推导与持续自驱推进铁律**：
   - **自驱推进无间断**：主智能体在完成当前 Phase 任务与提交后，不得停滞等待用户指令，必须自行推导分析依赖拓扑、明确下一个 Milestone/Phase 目标，自动派发全新子智能体推进，循环往复。
   - **双智能体满负荷并行流水线**：始终保持最多 **3 路全新子智能体** 并行推进（严格遵守「用完即弃」铁律，严禁复用已完成上下文）：
     - 一路攻坚原生核心模块（DOM/CSS/JS/网络/存储等）；
     - 一路攻坚配套测试套件、适配驱动或验证框架。
   - **单阶段七步闭环交付**：每个 Phase 必须严格完成「代码编写 -> `cpc fix` -> `cpc brief` 4 门禁 -> 原生单元测试通过 -> E2E 回归验证 -> 四线文档实时更新 -> 唯一 1 次 Git 原子提交」七步闭环，绝不带病进入下一阶段。
   - **合批提速迭代铁律（Batch-and-Verify）**：避免每修 1 个小缺陷就单独编译一次 `bin_dev`（严禁逐点微调反复重编）。对同模块或无冲突的 **3~5 个修复点集中修改源码**后，统一执行 **1 次** `cpc fix` + `cpc brief` 门禁 + `bin_dev` 增量编译 + **合并版单脚本多点 CDP 探针** + `--smoke` + 唯一 1 次原子提交，并持续保持 **3 路测试子智能体**（1 PW + 2 WPT 独立端口）并行回归验证。
2. **实时工作状态透明透出规范（消除黑盒等待）**：
   - **操作前屏幕提示**：在下发子智能体任务、启动耗时编译（`cap build`）或进入反应式休眠前，主智能体必须在屏幕显式输出「当前正在执行的动作卡片」（正在处理的模块、分配的子智能体、预期目标与检验标准）。
   - **唤醒后即时汇总**：子智能体汇报或后台任务完成被系统唤醒时，主智能体必须在屏幕显式打印阶段性成果、测试断言结果看板与后续计划，让用户随时掌握研发动态。

---

## 10. 目录组织拓扑与双轨测试架构（统一 `test/` 分层权威规范）

1. **项目目录拓扑与单数命名规范**：
   - 遵循清晰的职责隔离与目录单数化命名（如 `demo` 替代 `demos`），所有测试资产统一收敛于 `test/` 下：
     - `src/`：CapSurf 纯 CP 核心引擎源码（DOM, CSS, Layout, HTML, Render, JS, CDP, Net, Eval, Storage, XPath 等）。
     - `test/`：统一测试根目录，按测试层级划分子目录：
       - `test/unit/`：纯 CP 编写的白盒单元测试（`test/unit/dom/`, `test/unit/css/`, `test/unit/net/`, `test/unit/eval/`, `test/unit/render/` 等），严禁放入 `.ts`, `.js`, `.html` 等异构文件，确保可通过 `cap test test/unit/` / `cap run` 极速批量执行。
       - `test/e2e/`：黑盒端到端测试套件（统一使用 `bun test` 驱动 TypeScript 原版测试用例）：
         - `test/e2e/*.e2e.test.ts`：从 Kitesurf 迁移的 392 个全量黑盒 E2E 测试用例。
         - `test/e2e/harness/`：独立进程拉起、CDP WebSocket 客户端会话与断言框架（`harness.cjs`, `index.cjs`）。
         - `test/e2e/page/`：Kitesurf 原始测试页面合集（HTML、CSS、Wasm、自定义字体等），供测试服务加载。
         - `test/e2e/ref/`：需转写为纯 CP 白盒测试的原版 TypeScript 测试参考源。
         - `test/e2e/demo/`：172 个功能演示与特殊场景验证 E2E 用例（原 `demos` 单数化规范命名）。
       - `test/wpt/`：Web Platform Tests 清单、预期基线与运行器脚本（`scripts/`）。
       - `test/pptr/`：Puppeteer 上游兼容测试清单、基线与运行器脚本（`scripts/`）。
       - `test/pw/`：Playwright 上游兼容测试清单、基线与运行器脚本（`scripts/`）。
     - `scripts/`：项目工程化与自动化工具链（`bundle_runtime.py`, `watch_task.py`, `task_queue.py`, `e2e_suite.py` 等）。
     - `vendor/`：第三方参考源码与静态资产（`html5ever`, `lexbor`, `taffy`, `quickjs`, `kitesurf`）。
     - `bin/`：编译输出产物（`bin/main`, `bin/test/`）。

2. **双轨测试分工与语言纯洁性铁律**：
   - **白盒 / 纯 CP 原生单元测试（`test/unit/**/*.cp`）**：
     - 验证内部 Arena DOM 结构、CSS 级联权重算法、URL 展开截幅、内存生命周期、XPath 评估等底层算法准确性与内存安全。
     - 必须使用纯 CP 编写，严禁混入 Node.js 运行时或外置依赖，通过 `cap run <file.cp>` 毫秒级闭环。
   - **黑盒 / E2E 远程驱动测试（`test/e2e/*.e2e.test.ts` & `test/e2e/demo/*.e2e.test.ts`）**：
     - **端到端测试严格保留为 TypeScript，统一使用 `bun test` 执行，严禁再生成冗余 `.test.js` 副本或转写为 CP 语言**！
     - 必须以真实的外部客户端视角（如 Playwright / Puppeteer），通过网络 WebSocket 远程连接测试 CapSurf 独立服务。
     - 验证真实网络监听、HTTP 自省、RFC 6455 帧收发、CDP 域状态同步、JS 页面执行与视觉光栅化截屏。

3. **进程级解耦适配架构 (`test/e2e/harness/harness.cjs`)**：
   - 原版 Kitesurf E2E 深度绑定了 Cloudflare Workers 专有的 `cloudflare:test` 和 `env.ENGINE` 内部句柄。
   - CapSurf 通过 `test/e2e/harness/harness.cjs` 与 `test/e2e/shim/cloudflare-test.ts` 统一拉起独立进程（`./bin/main --remote-debugging-port=<port>`），通过标准 CDP 调试端点（`ws://127.0.0.1:<port>/devtools/browser/...`）建立会话，提供标准 `test()` 与 `expect()` 断言器，并在测试结束后优雅销毁进程。

4. **全量 Kitesurf E2E 测试统一执行流水线**：
   - 保持 `test/e2e/*.e2e.test.ts`（392）与 `test/e2e/demo/*.e2e.test.ts`（172）原版 TypeScript 测试文件不变；
   - 统一通过 `CAPSURF_BIN=./bin/main bun test <files...>` 执行，将其无缝集成到每个 Milestone / Phase 的自动化交付回归流水线中。

---

## 11. 实战深度复盘：Token 极致节省、高效并发与架构防坑准则 (TOKEN OPTIMIZATION & WORKFLOW SOLIDIFICATION)

在百万级无头浏览器工程演进中，针对长上下文消耗、多智能体并发冲突与 C-FFI / Arena DOM 阻抗失配，必须严格执行以下实战准则：

### 11.1 多子智能体构建权限隔离与防冲突铁律 (Build Isolation & Race Prevention)

- **痛点根因**：多路子智能体并发运行时，若各自调用 `cap build src/main.cp -f`，会并发争抢写入同一个 `bin/main` 二进制产物。一旦某个子智能体的编译动作删除了正在被 `bun test` 调用的二进制，就会引发 `CapSurf process exited prematurely (code=0)` 偶发假死报错，导致子智能体陷入无谓的排错与盲目重试，浪费数万 Tokens！
- **执行规范**：
  1. **纯 JS/TS Shim 优先轻量打包**：若当前任务仅修改 `src/js/shim/` 下的代码，**严禁执行耗时的 `cap build`**！只需运行毫秒级的 `python3 scripts/bundle_runtime.py` 重新生成 `runtime.js` 与 `runtime_source.cp`，若主二进制已具备动态运行时挂载即可直接运行测试；
  2. **原生 CP 修改的门禁前置与三线无锁物理隔离并行编译**：若涉及修改底层 `.cp` 文件，先跑 `/data/dev/cp/cap/bin/cpc fix` 与 `/data/dev/cp/cap/bin/cpc brief -n 8` 静态门禁；三线并发（主智能体 + Slot A + Slot B）必须按固定槽位分配独立输出目录、调试端口与源码写权限，**严禁多路同时写入同一个 `bin/main`**：
     - **主智能体**：`bin_19231` + `REMOTE_DEBUGGING_PORT=19231`（负责非 `cdp`/`shim` 模块如 `src/layout/`、`src/css/`、`src/render/`、`src/html/`、`src/net/` 或汇总验证）；
     - **Slot A**：`bin_19232` + `REMOTE_DEBUGGING_PORT=19232`（负责 `src/js/shim/` 或 `test/`）；
     - **Slot B**：`bin_19233` + `REMOTE_DEBUGGING_PORT=19233`（负责 `src/cdp/`）；
     - 日常开发统一使用 `ulimit -s 65536 && cap build -m -d -o bin_<port> src/main.cp`（全量 ~12.7s、增量 ~8.5s，零 `flock`、零 `FileBusy`），并严格用 `CAPSURF_BIN=./bin_<port>/main REMOTE_DEBUGGING_PORT=<port> bun test ...` 验证；仅在 Milestone/Phase 收口同步正式产物时由主智能体运行一次 `ulimit -s 65536 && cap build -m -r -o bin_rel src/main.cp && cp bin_rel/main bin/main`。

### 11.2 Arena DOM 唯一真理源与 C-FFI 包装器单例铁律 (Single Source of Truth & Identity Bridge)

- **痛点根因**：Kitesurf 原始运行时的 `_children`、`childNodes` 纯 JS 镜像与底层 CP 原生 Arena DOM 发生脱节：
  - 双写导致倍增（如原生写入文本节点后，JS 端又 new 了一个 `Text` 放入 `_children`，读出 `"cc"` 重复文本）；
  - C-FFI 跨界生成的临时对象导致引用不恒等（`el.parentNode !== el.parentNode`），破坏 JS 的对象恒等律（Equality）并导致临时状态丢失。
- **执行规范**：
  1. **Arena `_nid`（`NodeId`）为绝对权威**：所有节点状态以底层 CP 原生 Arena 数据结构为唯一源头；
  2. **弱引用包装器单例化**：QuickJS 端通过 `__capsurf_wrappers` 或 `WeakMap` 基于 `_nid` 复用包装器，保证对同一个底层的多次读取 `===` 恒等；
  3. **惰性镜像与清空同步**：JS 端的 `_children` 仅作为惰性只读投影，在设置 `textContent` 或 `innerHTML` 时必须同步清空 `this._children = []` 或删除缓存，严禁双端冗余追加。

### 11.3 分域精准聚类攻坚（Domain-Clustered Milestones）

- **痛点根因**：全量 391 个测试若盲目批量执行，遇到包含 20s/60s 超时的未实现特性测试会长时间阻塞；且发散修复多个不同领域的用例会导致上下文膨胀。
- **执行规范**：
  1. 每个 Phase 主智能体依据拓扑依赖，挑选 3~5 个具有共同协议或 DOM 机制的紧凑领域用例（如 Options/Select 集合组、Script IDL 组、Canvas 2D 组、Template 隔离组）；
  2. 派给子智能体的任务明确限制在专属用例范围，跑通即收割，绝不跨域漫游。

### 11.4 Bun 测试诊断流向铁律 (Bun Test Diagnostics Flow)

- **执行规范**：`bun test` 的测试断言详情与执行摘要默认输出在 **`stderr`**，进程返回码 `exitCode === 0` 即代表该文件全部测试 100% 绿色通过。自动化脚本与子智能体诊断测试结果时，必须同时读取 `stderr` 与 `exitCode`，切勿仅因 `stdout` 为空而误判。

### 11.5 精益 Prompt 模板（Ultra-Lean Subagent Prompts）

- **执行规范**：派发全新子智能体时，严禁在 Prompt 中内联长篇背景、代码大纲或复杂正则字符串。统一使用 4 要素极简模板（消耗 `< 500` Tokens）：
  ```text
  你负责 Phase XX Track Y：[模块名称与核心目标]
  1. 先读下 `/data/dev/cp/CP_PITFALLS.md`；
  2. 核心修改点：[3~5 行明确的代码位置与逻辑动作]；
  3. 门禁验证：运行 cpc fix 与 /data/dev/cp/cap/bin/cpc brief -n 8；
  4. 目标测试：运行 bun test e2e/<target>.e2e.test.ts 确保 100% PASS。
  完成即汇报修改清单与结果。
  ```

### 11.6 零修改摸底、小粒度快进快出与带行号派单铁律 (HIGH-VELOCITY EXECUTION)

- **痛点根因**：实测 `cap build -m -d -o` 仅需 4–6 秒，而单轮推进仍耗时 9–14 分钟（170–240 步），80% 以上时间消耗在“单批塞入 7–9 个无关套件导致 40–60 次 `read_file` 冷启动探索 + 大量 LLM 往返”。
- **执行规范（强制固化）**：
  1. **主智能体一次性批量快扫全量未验证测试**：直接由主控运行带 `timeout 12` 的全量扫盘脚本一次扫完所有未验证套件（替代 3 个一组派子智能体冷启动摸底），**直接 PASS 的当场批量登记，子智能体 100% 只接手已明确报错行号的纯修复单**。
  2. **小粒度与集中式高密收口单**：热文件（`session.cp`, `window.js`, `page.cp`）攒齐 3–5 个独立带行号小修点后打包为 1 张集中收口单，**只改 1 轮、编译 1 次（5 秒）、一次验证**，控制在 **30–50 步（2–4 分钟）** 内快进快出、高频原子提交。
  3. **带行号精准派单 + 亚秒级静态校验**：主智能体先用 `rg -n` 定位关键函数和行号再写入 Prompt，压缩子智能体探索轮数；子智能体改完同一批 `.cp` 文件后先用 `/data/dev/cp/cap/bin/cpc brief -n 8` 一次性静态校验通过，再执行 1 次 `cap build -m -d -o bin_<port>` + `bun test`。
  4. **E2E 端口僵尸进程预检铁律**：启动 `bun test` 前，先清理目标调试端口上的前序遗留进程（`lsof -ti :<port> | xargs -r kill -9`），避免旧 `main` 占端口导致测试卡死并空耗超时。
  5. **双轨零冲突与切片出参包装**：Slot A 专注纯 CP 白盒（严禁改 `src/cdp/` 或跑 `cap build`），1~3 分钟快进快出；遇 `cpc` 剥离 `&slice` 取址时，统一用单字段 `struct { value: []const u8 = "" }` 包装出参。
  6. **诊断超时防护与双端口并发扫盘**：任何临时 `bun -e` WebSocket 诊断脚本必须外加 `timeout 15` 护栏，严禁无超时挂起空转；利用 `bin_19232`（端口 `19232`）与 `bin_19233`（端口 `19233`）物理隔离，可让 Slot A 在不触发编译的前提下并行快扫未记录 E2E 用例，吞吐翻倍。

### 11.7 主控前置投喂与自适应超时铁律 (SELF-EVOLVING TOKEN OPTIMIZATION)

- **前置精确投喂（Pre-Seeded Prompts）**：派发修复子智能体前，主智能体或诊断槽位必须先用 `rg -n` / 单跑提取出「精确报错行号 + `Expected`/`Received` diff + 目标 `src/` 函数/行号」直接写入 Prompt，实测可将修复型子智能体从 10–15 分钟压缩至 **3–5 分钟**、节省 60%+ 探索 Token。
- **自适应超时预算（Subtest-Scaled Timeout）**：批量扫盘前先用 `rg -c "test\(" <file>` 统计子测数 `N`，按 `max(20, N * 4)` 秒设置超时（如 33 子测的 `inline-metrics-regressions` 需 `120s`），避免把「慢但全绿」误判为挂起而重复浪费轮次。
- **双端口镜像同步（Binary Sync on Commit）**：每次 Slot B 完成 `bin_19233/main` 构建并提交后，主智能体立即执行 `cp -f bin_19233/main bin_19232/main`，防止 `e2e/harness.ts` 与旧版 `bin_19232` 协议错配产生假失败。
- **大栈白盒运行规范**：凡传递导入 `src/cdp/` 或 `mock_fixtures.cp`（~98 模块）的白盒测试，执行 `cap test -m` 前必须加 `ulimit -s 65536` 防止编译期栈溢出。
- **分级构建加速铁律（Debug `-m -d` vs ReleaseFast `-m -r`）**：日常修复与 E2E 调试**严禁**使用 ReleaseFast `-m -r`（~81s），必须统一使用 `cap build -m -d -o bin_<port> src/main.cp`（实测全量 99 模块仅 **12.70s**，增量单文件仅 **~8.5s**，提速 7–10 倍）；

### 11.8 WPT 双并发执行、JSON 摘要提取与持久化服务规范 (2026-11-24 自进化固化)

- **WPT 并发度提速 (`-j 2`)**：在拥有充足内存的宿主机上运行 `wpt-batched.mjs` 时，优先使用 `-j 2`（双引擎并发，如 `--port 19700` 会自动占用 `19700..19701`），实测 54 个用例耗时从 46s 压缩至 **27s**（提速 41%），且无端口冲突。
- **极简 `--full-out` + Python 失败提取（节省 90% Token）**：运行未知套件摸底时使用 `--full-out /tmp/xxx.json`，严禁直接 `cat` 原始 JSON；统一用 1 行 Python 脚本仅打印 `FAIL` 用例名与前 3 条 `subtest` 断言差值，将单轮上下文消耗从数万 Token 降至 `< 500` Tokens。
- **跨模块同源合批修复**：将共享底层逻辑的 CSS 模块打包在同一 Phase 中修改（如 `canonicalizeCalcToken` 同时覆盖 `css-logical` 与 `css-tables/border-spacing`），单次 `bundle_runtime.py` + `cap build` 同步打通多套件全绿，减少 50% 构建往返。
- **后台持久化 `wpt-serve`**：使用 `IsDaemon: true` 在后台启动 `node test/wpt/scripts/wpt-serve.mjs` 监听 `8000` 端口；主智能体与各只读子智能体均**严禁**再传递 `--start-server`，各自使用隔离 CDP 端口（`19700` / `19710` / `19720`）并发运行，彻底消除重复启停开销。

### 11.9 纯 JS Shim 亚秒级预检与大文件多行上下文编辑铁律 (2026-11-24 3小时自进化固化)

- **纯 JS Shim 0.1s `node -e` 预检免返工**：修改 `src/js/shim/selector.js`、`cssom.js`（正则/校验/序列化）或 `xpath.js` 等纯 JS 逻辑后，先用 `node -e` 直接加载并跑通关键用例（耗时 **< 0.1s**），确认无误后再执行 `bundle_runtime.py` + `cap build` + `wpt-batched.mjs`，避免每次因正则或循环边界小错浪费 25s+ 重编与 WPT 启动开销。
- **万行大文件 `edit_file` 多行唯一上下文铁律**：在 `window.js`（16,000+ 行）或 `cssom.js`（6,600+ 行）等大文件中调用 `edit_file` 时，`Target` **严禁**使用通用短结尾（如 `return null;\n}` 或 `return;\n}`），必须包含至少 2~3 行独一无二的函数名/注释/分支上下文，杜绝全文件多点误替换引发的清理返工与 Token 浪费。

### 11.10 单批合并验证与多测试聚合提速 (2026-11-24 3小时自进化固化)

- **合并同批 `wpt-batched.mjs` 执行减少引擎冷启动**：单次调用 `wpt-batched.mjs` 的引擎启动与端口释放固定开销约为 **2.0s–2.5s**；验证同属一个子目录或可合并前缀的多个修复点时，优先使用单次公共前缀 `--filter`（如 `--filter /css/css-grid/parsing/grid-template-areas`）或单条聚合命令，避免 3~4 次串行重复启停引擎及输出冗长日志，实测每阶段可节省 **50%+ 引擎冷启动时间与报告输出 Token**。
- **单行 Python 失败差异提取铁律**：查看 `/tmp/wpt-*.json` 失败详情时，严格禁止 `cat` 或整文件 `read_file`，统一使用 `python3 -c` 仅输出 `status != "PASS"` 的 `subtests` 列表，单次上下文消耗控制在 `< 200` Tokens。

### 11.11 WPT 链式验证防早退与跨目录 `--tests-file` 合批规范 (2026-11-25 3小时自进化固化)

- **`wpt-batched.mjs` 串联必须用 `;` 而非 `&&`**：`wpt-batched.mjs` 在出现任何 `unexpected PASS`（`FAIL→PASS`）时也会以退出码 `1` 退出；若用 `&&` 串联多个 `--filter` 与 `--smoke`，首个 `FAIL→PASS` 会直接中断后续验证，必须使用 `;` 串联以确保 `--smoke` 与后续批次完整执行。
- **跨目录离散用例合并为 `--tests-file` 单批运行**：验证多个不同目录的离散用例（如同时复测 5 个基线收紧候选）时，先用 `python3` 生成临时 JSON 数组写入 `temp/batch.json`，再以单次 `--tests-file temp/batch.json` 运行，可将 5 次引擎冷启动（~12s）压缩为 1 次（~2s）。

### 11.12 高扇出集中攻坚、三路并发与批次汇总编译铁律 (2026-11-25 用户指令固化)

- **优先高扇出共性根因 + 批量收紧 `FAIL→PASS`**：优先攻克能一次拉升数十/上百个用例的共性根因（如 `@layer` 级联权重、引擎 `TIMEOUT` 挂死阻断点、布局/命中测试共性缺陷），并定期将各审计报告中已验证的 `FAIL→PASS` 批量复测收紧入账，避免长期停留在单点边角微调。
- **主智能体与两路子智能体始终并行**：主智能体禁止空等或闲置，必须与两路只读 WPT 子智能体（`19710` / `19720`）持续三路并行推进；子智能体一结束立即补派下一目标。
- **汇总批次集中修复与集中编译（严禁一错一修一编译）**：测试中发现的多个错误必须先汇总到同一批次中一次性集中修改源码，再统一执行 **1 次** `bundle_runtime.py` + `cap build` + 聚合验证，杜绝“改一个错 -> 编译一次 -> 跑一次”的低效循环。
- **3 小时自进化持续固化**：运行过程中发现的任何可进一步提速、省 Token 的技巧，在 3 小时自进化触发时及时写入 `GEMINI.md` 固化并按新规范执行。

### 11.13 批量清单过滤、精确参数与防误匹配编辑规范 (2026-11-25 3小时自进化固化)

- **`--tests-file` 自动过滤 `*-ref.*`**：使用 `ls` 通配符生成 `--tests-file` JSON 列表时，必须排除 `*-ref.html` / `*-ref.*`（参考页本身不是 WPT 测试用例，误入清单会空耗 5s/页超时）。
- **子智能体统一使用 `--results-out` / `--full-out`**：`wpt-batched.mjs` 的 JSON 输出参数为 `--results-out` 与 `--full-out`（无 `--json-out`），子智能体启动命令必须精确写全，避免参数报错浪费轮次。
- **`edit_file` 禁止单行通用 Target（如 `return;`）**：大文件中编辑时，`Target` 必须包含至少 3~5 行唯一上下文，杜绝全文件多处误替换后的回滚重做开销。
- 确保开启并三个子智能体,与主智能体一起工作, 主智能体不可空闲等待,也不可陷入长时间任务. 子智能体收回后立刻新发, 确保三个子智能体在线.
- 临时文件, 放入当前项目的tmp目录!
- 测试时, 先扫描收集错误, 集中修改后编译为debug版本, 再扫描收集错误,如此往复循环, 提高效率, 不要一错一改.
- 测试结果及时写入 `test/stats.md`， 测试通过的， 不要重复测试（除非我下指令）， 浪费token。
- 每波测试完成， 更新文档， 及时git 提交并push， 固化成果, 然后继续下一波, 不要停。

### 11.14 Playwright / Puppeteer 精准单跑、端口隔离与 Clean-Room 规范 (2026-11-27 会话固化)

- **PW/PPTR 运行器参数铁律（防误扫全量 123 spec）**：
  - `pw-run.mjs` 与 `pptr-run.mjs` **不识别位置参数**，单跑必须使用 `--spec <file>`（取自 `pw-tests.json` 如 `page-route.spec.ts`，或 `pptr-tests.json` 如 `locator.test`，**不带 `tests/page/` 前缀**），输出参数为 `--results-out tmp/xxx.json --out-dir tmp/xxx`（无 `--json`）。
  - 验证前必须对照 `test/stats.md` 跳过所有标注 `已全过不再重测` 的 spec，每次只跑目标批次。
- **单端口互斥与 `TMPDIR` 隔离**：
  - 统一设置 `export TMPDIR=/data/dev/capsurf/tmp` 与 `CAPSURF_BIN=./bin_dev/main`；禁止同一 `--port` 上并发运行两个 `pw-run.mjs` / `pptr-run.mjs` 实例（已支持 `PW_TEST_PORT_BASE` 按 `--port` 自动偏移隔离，若需双跑必须显式指定不同 `--port`）。
- **高频 1-Line/2-Line 根因直击原则**：
  - 遇到大面积 TIMEOUT 或 `TypeError` 时，优先用单点 `DEBUG=pw:protocol` 抓包或 `gdb` 定位共性基础设施断链（如 `TCP_NODELAY` 消除 40ms/包延迟、`evalInIframe` 尾分号 IIFE、`FRAME_WINDOW_GLOBALS` 补齐 `getComputedStyle`/`eval`、`escapeJsonString` 非法 UTF-8 `\ufffd` 转义），避免逐用例打补丁。
- **第三方参考源码许可隔离**：
  - `vendor/browser`（Lightpanda，**AGPL-3.0-only**）仅允许只读架构与测试场景参考，**严禁复制或 `zig2cp` 其任何代码**；`vendor/kitesurf`（Apache-2.0）可定期 `git pull --ff-only` 同步并直接借鉴/迁移修复与 E2E 用例。

### 11.15 3小时自进化固化：禁重试污染、写权限分区与轻量 CDP 批跑 (2026-11-27 自进化固化)

- **PW/PPTR 单跑与验收强制 `--no-gate --no-retry`**：不加 `--no-retry` 时，重试阶段新起引擎偶发 `Browser was not set-up in time!` 会覆盖首轮已通过条目并空耗 100s+；所有调试与验收一律加 `--no-gate --no-retry`。
- **多智能体严格文件写权限分区 + 独立 `bin_<port>`**：派发双路子智能体时，在 Prompt 中显式锁定可改文件与禁改文件集合（如一路 `input.cp`/`runtime.cp`，另一路 `page.cp`/`session.cp` 或 `net/`），配合独立 `-o bin_<port>` 与 `--port <port>`，消除编译覆盖与互踩返工。
- **`test/stats.md` 即时锁定防重测**：任意 spec 达成 100% PASS 后立即写入 `test/stats.md` 标注 `已全过不再重测`，严禁后续批次重复执行。
- **轻量 CDP 批跑 `test/panda/`（`scripts/panda_run.mjs`）**：对纯 HTML 自校验测试页（`testing.assertOk()`），直接用本地 HTTP + 原生 CDP WebSocket 批跑，免去 Mocha/Playwright 启动开销。

### 11.16 借鉴 Lightpanda 架构的测试加速与 `test/panda/` 并行策略 (2026-11-27 固化)

1. **共性协议基础设施一刀切（10x 杠杆原则）**：
   - 优先修复高扇出共性断链（如 `CdpRequest.parse` 顶层键遮蔽、`Fetch.continueRequest` 复用原 `requestId`、`Input.dispatchMouseEvent` 子帧穿透、`Runtime.callFunctionOn` 非 DOM `objectId` 上下文路由、`ParsedDocument` 接口补全、`set_js_buf` 扩容），单点修复同时打通整个测试专题，严禁逐用例打补丁。
2. **确定性异步/空闲状态机收敛**：
   - 借鉴 Lightpanda `runner/`（`settled.html`, `iframe_idle.html`, `iframe_nav_cancel.html`）与 `testing.js`（`async_pending`）的显式挂起计数思路，收敛 `networkIdle`、导航中止（`window.stop()`）与子帧生命周期状态，消除 15s/30s 超时黑洞。
3. **测试调度分层与 WPT 暂缓策略**：
   - **WPT 暂缓**：大型 WPT 跑批暂时挂起，集中全部算力与子智能体并发攻坚 **Playwright (`test/pw/`)** 与 **Lightpanda 洁净室黑盒集 (`test/panda/`)**（已加入 `.gitignore`，仅本地内部验证不入开源库）。
   - **双轨并进提速**：`test/panda/` 与 Playwright 并行推进；`scripts/panda_run.mjs` 采用 **并发 Tab/多实例 + 短超时 (`1.5s`) + 实时进度落盘**，将 572 项全扫压缩至 1~2 分钟内，优先收割大批量共性 DOM/Web API 缺失项。

### 11.17 3小时自进化固化：96核满载并发、只读聚类前置与 `cpc from --ts` 迁移 (2026-11-27 第2轮自进化)

- **96 核 128G 高并发跑批**：`scripts/panda_run.mjs` 默认 `-j 16`（~35s 扫完 517 项）、`scripts/e2e_suite.py` 使用 `--workers 16`，严禁低并发串行空耗时间。
- **只读 `research` 聚类前置 + 精确行号派单**：面对 100+ 失败集群时，先派只读 `research` 子智能体对 `tmp/*.json` 做 `Counter` 聚类并定位精确 `src/` 行号，再派全新编码子智能体一刀切修复，消除探索往返 Token。
- **`cpc from --ts --include-tests` 自动化转写 TS 测试**：转换 TS 测试用例为原生 CP `cap:test` 时，优先使用 `/data/dev/cp/cap/bin/cpc from --ts --include-tests --no-deps --verify` 生成初稿，再通过 `cpc brief -n 8` 收口，以利用 `cap test` 多核并发跑批。
- **30 分钟上下文熔断**：严格监控子智能体运行时长，超过 30 分钟立即 `kill` 收回，保留其已落盘产物并派发全新子智能体接力，杜绝长上下文 $O(N^2)$ 膨胀。

### 11.18 3小时自进化固化：多 Spec 端口段步长 10 隔离 (2026-11-27 第3轮自进化)

- **`pw-run.mjs` 多 Spec 端口段步长 10 硬隔离**：`pw-run.mjs --port P` 匹配 `K` 个 spec 时会并发占用 `P .. P+K-1` 端口，严禁主控与子智能体使用相邻端口！统一划分为：主智能体 **`9930..9939`**、子智能体 1 **`9940..9949`**、子智能体 2 **`9950..9959`**、Panda `-j 16` **`19954..19979`**，杜绝 `BindFailed`。
- **`cpc from --ts` 适用边界**：纯算法/协议/工具类测试优先用 `cpc from --ts --include-tests` 转原生 `cap test`；强依赖 Node Playwright/Puppeteer SDK 的黑盒套件直接走多端口并发跑批，不重复造客户端 SDK 轮子。

### 11.19 3小时自进化固化：测试分层边界与暂停收口规范 (2026-11-27 第4轮自进化)

- **TS 黑盒 vs CP 原生黑盒分工**：强依赖 Node SDK 的 `test/pw/` 与 `test/pptr/` 坚持多端口段隔离并发跑批（`9930`/`9940`/`9950`）；纯 CDP 协议黑盒、高并发压测与核心回归逐步沉淀为 CP 原生测试（测试本身未改时不重编，只重编 `bin_dev/main`）。
- **暂停/交接零丢失收口**：收到暂停或配额切换指令时，立即 `kill_all`、提取尚未入账的 `tmp/*.json` 实测数据写入 `test/stats.md`，确保 `cpc brief -n 8` + `bin_dev` 构建通过后执行唯一 1 次原子提交推送。

### 11.20 3小时自进化固化：Debug 运行栈上限、端口清理语法与跨套件护栏 (2026-11-28 第5轮自进化)

- **Debug 运行必须前置 `ulimit -s 65536`**：Debug 构建下 `CdpPageSession.navigate` 等函数栈帧较大，默认 8MB 栈会触发栈溢出 Segfault 进而表现为 `kitesurfBrowser` / `CDP connection closed` 假超时；不仅 `cap build`，所有运行 Debug 二进制的命令（`pw-run.mjs`、`pptr-run.mjs`、`panda_run.mjs`、`bun test`、`cap test`）均必须前置 `ulimit -s 65536`。
- **`lsof` 多端口清理写法与 `panda_run.mjs` 并发甜点**：
  - `lsof -ti :P1,:P2` 为无效语法会导致残留进程未杀，必须使用 `lsof -ti :9930-9939` 或多个 `-i :P`。
  - Debug 构建下 `panda_run.mjs` 使用 `-j 8 --timeout 2000`（替代 `-j 16 --timeout 1500`）可消除约 29 个并发抢 CPU 假超时，省去二次单独复测超时项的轮次与 Token。
- **`src/js/shim/` 跨套件护栏与 `test/stats.md` 先查后跑**：
  - 修改 `src/js/shim/` 核心机制（如 `selectionchange`、`Headers` 守卫）后必须顺手跑对应 E2E/PW 护栏（如 `selection-api.e2e.test.ts`、`page-request-fallback.spec.ts`），严禁为单条 `panda` 用例破坏标准异步语义；
  - 任何重测前必须先用 `rg` 校验 `test/stats.md` 跳过已标注 `已全过不再重测` 的 spec。

### 11.21 测试归档与用例级零重测铁律 (2026-12-01 固化)

- **结果必入账 `test/stats.md`**：每次运行测试（Unit / PW / PPTR / E2E / WPT / Panda）后，必须将最新的套件/用例级 PASS/FAIL 数据、耗时与 `VmHWM` 实时更新写入 `test/stats.md`。
- **套件级 + 单用例级零重测**：严禁重复运行已经全部 PASS 的测试文件；**同一测试文件内若存在部分通过（如 10 PASS、1 FAIL），后续复测时必须通过 `--suite=` / `--case=`（或 `PW_CASE` / `PPTR_CASE`）仅精准重跑 FAIL 的 1 个用例，严格跳过已通过的 10 个用例**，最大化提升验证与 PASS 效率。

### 11.22 3小时自进化固化：批量并发迁移吞吐审计 (2026-12-01 第1轮自进化)

- **审计结论**：本轮约 3 小时内，E2E CP 并发套件从 `batch25` 推进到 `batch66`，已登记套件由 154 增至 267；`Playwright`（123 套件，未全绿占比 62.6%）与 `Puppeteer`（32 套件，62.5%）无新增复测，数字未变。E2E 未全绿占比为 25.8%，单用例失败约 18.0%，新增失败主要来自引擎侧缺陷，不是转写问题。
- **子智能体吞吐固化**：「每批 4 个 `.e2e.test.ts` 一个全新子智能体、2 路并行」稳定，单批耗时约 3~8 分钟。收到汇报后立即 `kill` 已完成子智能体，并在同一回合内补派下一批，避免空转。
- **失败归因前置**：子智能体汇报中的引擎侧 FAIL（`bin_dev/main` 的 `JS_CallInternal` 无限递归 Segfault、`Kitesurf.getMemoryStats` 缺指标、事件派发顺序、`document.close()` 先于 console 派发 load）需聚类后统一交给引擎修复批次处理，不再逐批重复描述。
- **并发性能注意**：`batch63`（213s）、`batch39`（133s）、`batch29`（64s）出现长耗时，原因是单个套件中的崩溃或等待超时。后续遇到「套件内首个用例崩溃」时，应先用 `--case=` 单独复现并标记 `BLOCKED`，不再整批重跑。
- **配额恢复**：遇到 429 时，用「重置秒数 + 120 秒缓冲」注册单次 `schedule`，唤醒后重派全新子智能体。配额恢复前不得再派发新子智能体。
- **下一轮优先级**：配额恢复后先补完 `batch67`、`batch68`，再按「FAIL 单用例精准复测」规则回归 `Playwright` / `Puppeteer` 未全绿套件（只跑 `--case=` FAIL 用例），之后进入引擎侧缺陷修复批次。

### 11.23 3小时自进化固化：跨 AGY 批量结单并行验收与状态恢复纪律 (2026-12-02 第2轮自进化)

- **跨 AGY 批量结单 (`cp_agy`) 验收流水线**：当一次性收到 20+ 条上游结单通知时，先用 `task_queue.py unacked --agent capsurf_agy --json` 全量拉取并按 `pptr`（高 ROI 优先）与 `pw` 分组；验证时严格遵守「套件级 + 单用例级零重测」，仅用 `--suite=`/`--case=`/`PPTR_SUITE`/`PW_SUITE` 精准跑批，实测转绿后立即批量 `ack` 并追加写入 `SESSION.md`，避免 `agy-comm.service` 重复唤醒。
- **配额切换/服务重启后状态同步**：重启恢复会话时严禁向已销毁的旧子智能体 ID 发送消息；优先检查 `agy-comm.service` 状态、补齐未入账的 `test/stats.md` 并原子提交当前已验证阶段，再重新拉起 3h 定时自检 (`schedule`) 与并行任务。
- **构建与测试并发隔离**：利用后台异步任务并行编译/跑批（独立端口段隔离），主控智能体同步推进 `src/` 缺陷修复与文档归档，杜绝主控空闲等待或单步串行阻塞。

### 11.24 3小时自进化固化：单队列 `cap run` 缓存复用与 E2E 探针前置 (2026-12-02 第3轮自进化)

- **杜绝多路 `cap run` 争抢 `.cap/zig-cache` 锁**：同时并发多个 `cap run` 会导致 `zig build-exe` 长时间阻塞在 `futex_do_wait`（3~5 分钟）；所有 `cap run` 验证必须归并到**单条串行命令链**中，首个套件建好公共 cache 后，后续每个套件仅需 **0.8s~2.5s**。
- **测试二进制零重编**：仅修改 `src/`（引擎 `bin_dev/main`）而测试 `.cp` 未改动时，直接运行已编好的 `./bin/test/... --suite=... --case=...`，跳过编译链接阶段。
- **历史近全绿 E2E 探针前置**：对缺 1~2 例的 E2E 批次优先用单队列 `--suite=` 秒跑实测（常有因前置修复已转绿或立刻暴露 1 行根因的用例），避免盲读大段无关源码。

### 11.25 3小时自进化固化：共享 `bin_dev/main` 构建独占权与 API 签名先查 (2026-12-02 第4轮自进化)

- **共享 `./bin_dev/main` 构建独占权隔离**：当双路子智能体并行时，严禁一路在测试 `./bin_dev/main` 的同时由另一路直接覆盖 `bin_dev/main`（会导致测试读取到半写入的 10MB 产物引发假超时）；仅允许拥有构建权的 Fixer 或主智能体在独占窗口执行 `cap build -o bin_dev`，审计路若需同时跑测试应先在构建前完成，或由主智能体在双路汇报后统一合批构建验收。
- **跨模块 API 签名 `rg` 先查**：修改 `.cp` 调用跨文件静态函数（如 `CdpResponse.ok`、`CdpClient.launch`）前，先用 `rg -n` 确认参数个数与类型（避免如 3 参误写触发整轮 `cap build` 失败重编）。

### 11.26 3小时自进化固化：`cap run -B` 精准触发、长超时分片与 UAF 排查 (2026-12-02 第5轮自进化)

- **`cap run -B` 仅在 `cp_agy` 结单后首次验收使用**：`cp_agy` 更新 `/data/dev/cp/packages/` 后旧 `.cap/run-mod/` 缓存不会自动失效，首测需加 `-B` 强制重编（严禁在 Fixer 重编 `./bin_dev/main` 期间并发触发 `-B` 验收）；同批次后续复测去掉 `-B` 直接复用缓存。
- **高耗时套件分级超时**：含 30s 默认超时用例的套件（如 `batch13/elementhandle_click` 总耗时 ~84s）避免用 `timeout 35s` 强杀导致误判超时截断，应按最长线程耗时设限或单套件串行精准跑完。
- **测试文件 `DebugAllocator` Use-After-Free 预防**：`.cp` 测试中必须在 `std.mem.indexOf` 等读取断言完成后再 `alloc.free(text)`，杜绝释放后读取触发伪失败。

### 11.27 3小时自进化固化：`ulimit -s unlimited` 栈保护与 Worker HTTP 桩全局兼容 (2026-12-02 第6轮自进化)

- **实测统一前置 `ulimit -s unlimited`**：`./bin_dev/main` 在默认 `8192KB` 栈下处理深层 `StyleSheet.parse` / `CdpPageSession.navigate` 易触及栈上限引发伪段错误，所有 `CAPSURF_BIN=./bin_dev/main` 实测命令统一前置 `ulimit -s unlimited`。
- **同源脚本桩兼容 `globalThis`**：`mini_http.cp` 等本地测试服务同时被页面 `<script>` 与 Worker `importScripts` 加载的脚本，统一使用 `globalThis.*` 替代 `window.*`，避免 Worker 中 `ReferenceError` 掩盖真实拦截行为。

### 11.28 3小时自进化固化：Fixer 无超时挂死防护、CP 线程函数顶层提升与 `ack` 命令固化 (2026-12-03 第7轮自进化)

- **Fixer A 禁止无超时 `cap run` 与盲目基线复测**：当 Fixer A 已收到 Auditor B 的精确根因与行号时，严禁先跑基线 `cap run`；直接改码 -> `cpc fix` -> `cpc brief` -> `cap build`。且所有 `cap run` / `bin_dev` 实测命令**必须强制前缀 `timeout <N>`**（如 `timeout 60` / `timeout 90`），杜绝单批挂死耗尽 30 分钟等待窗口。
- **CP `std.Thread.spawn` 顶层提升与 `usleep` 规范**：`std.Thread.spawn` 禁止传入函数内局部匿名 `struct { fn run(...) }`（`cpc` 会将其生成为带 `self: @This()` 的实例方法导致参数个数不匹配），统一提升为模块顶层 `fn`；Zig 0.17/CP 中无 `std.Thread.sleep`，统一使用 `@c { "unistd.h", fn usleep(usec: u32): i32; }`。
- **`task_queue.py ack` 位置参数规范**：`ack` 接收位置参数 `python3 /root/.agy/comm/task_queue.py ack --agent capsurf_agy <task_id>`（非 `--id` / `--task`），避免无谓试错调用。

### 11.29 3小时自进化固化：测试二进制路径统一与模态弹窗防死锁纪律 (2026-12-03 第8轮自进化)

- **严禁在测试 `.cp` 中硬编码历史 `bin_<id>/main` 路径**：所有 `test/{pw,pptr,e2e}/cp/` 中的 `executable_path` 统一使用 `/data/dev/capsurf/bin_dev/main`（或通过 `CAPSURF_BIN` 环境变量读取），禁止残留 `bin_9948/main` 等旧版本号路径，防止上游 `lib/`/`packages/` 更新并重编 `bin_dev/main` 后实测仍运行旧二进制产生假阴性。
- **单批超过 `timeout` 截断优先排查服务端模态/死锁阻塞**：若同一批中前置用例触发 `alert`/`confirm`/`prompt` 未处理或未闭环关闭，后续用例连续 30s 超时往往是 `serverSyncDialogHook` 挂起所致，应优先检查 `Page.close()`/`Target.closeTarget` 清理链路而非盲调超时时间。

### 11.30 3小时自进化固化：`cpc brief` 串行批量防竞态与 `test_bak/` 隔离纪律 (2026-12-03 第9轮自进化)

- **`cpc brief` 严禁多进程并发调用**：`cpc brief` 内部共享临时 `.zig`/校验路径，多路并发执行会触发 `pointless discard` 等竞态假阴性；批量门禁检查统一采用单命令传入多文件或串行分批执行（`cpc brief -n 8 f1 f2 ...`），消除假失败与重复排查。
- **`cap from` 对照目录 `test_bak/` 严禁 `git add`**：所有 `cap from --ts`/`--js` 自动转换对比产物仅存于本地 `test_bak/` 供门禁与对照统计，原子提交时仅精确 `git add` 源码、有效测试与四线文档。

### 11.31 3小时自进化固化：ad-hoc 探针双层硬超时防挂死与 `task_queue.py` 提交规范 (2026-12-03 第10轮自进化)

- **ad-hoc `Bun.spawn`/WebSocket 探针双层硬超时**：任何临时 `bun -e` 或 Python CDP 探针启动 `./bin_dev/main` 时，**命令行外层必须加 `timeout <N>`** 且 **脚本内必须设硬超时定时器（如 `setTimeout(() => { try { p.kill(); } catch {}; process.exit(1); }, 8000)`）+ `ws.onerror` + 退出前 `p.kill()`**；严禁无超时裸等 `ws.onmessage` 导致子智能体永久卡死在 `waiting_for_dependents` 并空转 CPU。
- **`cp_agy` 最小复现先验再投递**：每次提交 `task_queue.py submit` 前，先本地用 `cap from` / `cpc brief -n 8` 验证 `<= 10` 行最小复现确能触发目标报错，再提交工单并用位置参数 `ack`。

### 11.32 3小时自进化固化：`edit_file` 短目标防误插校验与批量 `cp_agy` 验收节奏 (2026-12-03 第11轮自进化)

- **`edit_file` 通用 `Target` 后立即 `git diff` 复核**：当 `Target` 为常见短行（如 `if (normalizedPseudo) {`）时，同一文件可能存在多处命中；编辑后**必须立即用 `git diff -- <file>` 核对命中 hunk 数量与作用域**，防止在非目标函数插入引用未定义局部变量的语句导致 `batch10` 退化。
- **批量 `cp_agy` 结单统一委派只读子智能体串行验收**：当积压多条 `cp_agy` 结单时，由 `CapFrom` 专项子智能体统一按 `GEMINI.md` 11.30 串行批量跑完最小复现与全量 `cap from` 对比后再统一 `ack`，避免主智能体陷入长时间单条验证循环。

### 11.33 3小时自进化固化：纯 CP 独立单测秒级闭环与 `_ref/` 零重拉沉淀规范 (2026-12-03 第12轮自进化)

- **新模块先走 `cap run` / `cap test -m` 秒级闭环，合批后再编 `bin_dev`**：独立纯 CP 单元测试仅需 `0.6s–1.2s`，而全量 `bin_dev` ReleaseFast 编译需 ~125s；开发新原生模块（`src/ax/`, `src/extract/`, `src/actor/`, `src/net/`, `src/render/`, `src/protocol/`, `src/storage/`）必须先用独立单测闭环验证全绿，多个模块合批后再执行唯一 1 次 `bin_dev` 构建与端到端实测。
- **跨 AGY 生态沉淀直指本地 `_ref/` 零重拉**：向 `cp_agy` 提单沉淀通用纯 CP 包/标准库增强时，统一指明本地参考路径（如 `/data/dev/capsurf/_ref/moli`、`/data/dev/capsurf/vendor/taffy`）免去重复 clone，验收通过后用 `cap add <pkg>` 接入并在 `.gitignore` 保持 `_ref/` 与 `cap_modules/` 隔离。
- **Zig 0.17 / CP 前置避雷**：`std.ArrayListUnmanaged(T)` 统一用 `.empty` 初始化（禁用 `.{}`）；本地文件读取优先用 POSIX `std.c.open`/`read`/`close` 规避 `std.fs` API 漂移；`@ptrCast` 必须包裹 `unsafe { ... }`。

### 11.34 3小时自进化固化：新包外部 `cap run` 必验与 `.cap/run-mod` 缓存清理铁律 (2026-12-03 第13轮自进化)

- **验收 `cp_agy` 新包必须从 CapSurf 外部工程 `cap run` 实测**：`/data/dev/cp` 内部 `cap test -m` 与外部工程 modular 依赖降级路径存在差异（已连续暴露 `pub class` 值返回、`ArrayListUnmanaged.empty`、Zig 0.17 `std.fs` 变更等 7 处缺陷）；今后 `ack` 前必须在 CapSurf 侧用 `cap run` 外部导入实跑通过。
- **上游包/标准库更新后先清 `.cap/run-mod/<target>` 再验**：`cpc-modular` 缓存可能复用更新前生成的 `_ext/*.zig` 导致假失败，验收上游包修复前统一 `rm -rf .cap/run-mod/<test_path>` 避免无效排障。
- **优先使用多线程原生同进程 WPT 运行器**：借助 `dom_binding.cp` `threadlocal` 隔离，批量回归优先采用 `wpt_native_runner.cp` 的 `runWptFileBatchConcurrent`（8 线程 ~65ms/文件），减少外部进程与 CDP 往返开销。

### 11.35 3小时自进化固化：新测试先查 API 模板、`ns.Generic<T>` 避坑与批量聚合同步规范 (2026-12-03 第14轮自进化)

- **编写 `cap:test` 单测统一采用标准模板并先查字段**：`cap:test` 统一使用 `import { test, expect_eq } from "cap:test";` + 匿名回调 `test("name", fn()! { ... });`（禁用未导出的 `describe`/`it`/`run` 或直接传入具名函数名）；调用新发布包/新标准库（如 `parley`、`cap:css/stylo`）前，先用单次 `rg -n` 确认真实结构体字段与枚举变体名，避免连续 3~4 轮字段拼写重编。
- **规避限定泛型字面量 `ns.Type<T>{...}` 解析歧义**：CP 中 `taffy.Size<taffy.Dimension>{...}` 会被解析为 `<` 比较表达式；统一改用字段逐一赋值或模块顶层 `const Alias = ns.Type;` 再构造 `Alias<T>{...}`，一次过编译。
- **跨库增强遵循「先盘点现有能力 -> 本地验绿 -> 聚合同步单」**：增强 CP 标准库/包前先用 `rg` 核查已有原语防重复实现；经授权落地并过 `cpc brief` + 外部 `cap run` 后，合并为单条聚合工单提交 `cp_agy` 验收（如 8 文件 `cp-gfx-taffy-sync`、6 文件 `cp-css-stylo-sync`），一次闭环显著节省往返 Token。

### 11.36 3小时自进化固化：1:1 迁移逐函数 >= 80% 硬核对与 CP 跨模块编译 5 大前置避雷 (2026-12-03 第15轮自进化)

- **1:1 迁移必做「纯代码行数 + 函数清单」双核对且纯迁移文件单独小计**：凡 1:1 吸收外部 Rust/TS/C 引擎时，完工前须用单次脚本统计**纯非注释代码行数**与**顶层函数/类型清单**（剥离新增文件与 `#[cfg(test)]`），按纯迁移文件单独小计；凡单项低于 80% 必须逐函数核查真实算法缺口，严禁笼统归因于语言样板。
- **CP 跨模块编译 5 大高频坑前置给子智能体**：
  1. `dec` 为 CP 保留关键字（`E0131`），禁止作变量名；
  2. 函数形参声明为 `v: *[]T` 时，调用端直接传切片 `v`（严禁传 `&v` 或 `*v`，因为 CP 已将 `*[]T` 降级为可变切片 `[]T`）；
  3. 浮点转整数必须写 `@as(usize, @intFromFloat(x))`（禁止 `x as usize`，后者会触发 `cp_cast_int` 报错）；
  4. 禁止对只读参数/接收者写 `let copy = param; copy.field = ...;`（触发 `E0201` 只读借用传播），须直接构造新结构体字面量；
  5. 为公共枚举新增变体后，须立刻全包 `rg` 检查 `switch` 穷尽性。
- **多路并行写码 + 主智能体统一串行 `cpc brief` + 外部 `cap run` 闭环**：并行子智能体仅运行 `cpc fix`（零缓存竞争），全部回传后由主智能体串行跑 `cpc brief -n 8` + 清 `.cap/run-mod/` 后跑外部 `cap run` 回归，一次性抓清跨文件与运行时缺陷。

### 11.37 3小时自进化固化：跨文件 `impl Trait` 边界与 `cap:test` 闭包 `allocator` 避坑 (2026-12-04 第16轮自进化)

- **跨文件 `impl Trait for ExternalStruct` 规避与提单规范**：当前 `cpc` modular 编译下，在 B 文件中写 `impl Trait for A.Struct` 不会将方法注入 A 文件生成的结构体；外部被调用的 Trait 方法应直接定义在目标结构体所在文件（或同文件薄包装视图），若业务确需跨文件 `impl` 扩展能力，应提炼 `<= 10` 行最小复现提单 `cp_agy` 修复 `cpc`。
- **`cap:test` 匿名回调避免直接声明 `allocator` 被捕获**：在 `test("...", fn()! { ... })` 内部直接写 `const allocator = std.heap.page_allocator;` 易触发闭包上下文 `*anyopaque` 类型不匹配；统一把测试主体抽为顶层 `fn runXxx()!` 并在 `test(...)` 回调内仅调用 `runXxx()?;`。

### 11.38 3小时自进化固化：批量 `cpc brief` 栈溢出前置防线与新特性 20 行探针前置铁律 (2026-12-04 第17轮自进化)

- **批量 `cpc brief` 同样强制前置 `ulimit -s unlimited`**：凡批量校验超过 5 个文件或含 `>1,500` 行大文件（如 `style.cp`、`grid.cp`）的 `cpc brief -n 8` 命令，必须统一前置 `ulimit -s unlimited &&`，根除 `cpc` 深层递归触发 exit 134 栈溢出导致的整批重跑。
- **跨语言元编程/新语法迁移前置 20 行探针铁律（Probe-Before-Fanout）**：在派发多路子智能体批量迁移涉及新语法或元编程特性（如 `@[Copy, Clone, PartialEq, Eq, Debug, Hash]` 派生宏、泛型 `pub trait From<T>`、`@cfg(...)` 声明级条件编译）前，主智能体必须先在 `/data/dev/cp/temp/` 用 `<= 20` 行最小探针完整走通 `cpc brief` + `cap run`（重点覆盖 `enum`、含切片/可空字段的大 `struct`、与容器方法同名的形参卫生检查）；一次性捕获全部编译器边界并合批提单 `cp_agy`，避免子智能体大规模返工。

### 11.39 3小时自进化固化：大文件并行移植 `let p = *arr[i]` 与显式 `@floatCast` 避雷 (2026-12-04 第18轮自进化)

- **显式目标类型绑定 `@floatCast`**：在函数实参或数组字面量中直接写 `@floatCast(x)` 或 `@as(f32, @floatCast(x))` 易触发 Zig `ast-check` 报错 `@floatCast must have a known result type`；统一先绑定 `const v: f64 = @floatCast(x);` 或 `const v: f32 = @floatCast(x);` 再传参/入数组，一次过编。
- **子智能体大模块交付前置 3 项借用检查**：向并行子智能体下发 `>1,500` 行新模块时，在 Prompt 明确要求：① 需就地修改的元素指针一律用 `let p = *arr.items[i];`（严禁 `const p = &arr.items[i];`）；② 需修改副本时构造新结构体字面量（严禁 `let out = _;` 后改字段）；③ 函数内会写入元素的切片形参统一声明为 `s: *[]T`（严禁 `s: []T`）。

### 11.40 3小时自进化固化：零 CDP 进程内 WPT 直跑优先、同名枚举 `switch` 避撞与 `impl Trait` 适配器模式 (2026-12-04 第19轮自进化)

- **WPT 布局/DOM A/B 回归强制优先使用零 CDP 纯 CP 直跑器 (`test/wpt/wpt_native_cli.cp`)**：严禁先用 CDP WebSocket (`wpt_runner`) 或 Node + `wpt serve` (`wpt-batched.mjs`) 跑常规布局/DOM/Reftest 回归（耗时长、受 `/health` 与进程拉起拖累）；统一优先使用 `WPT_FILTER=... WPT_THREADS=16 cap run test/wpt/wpt_native_cli.cp`（进程内多线程直连 `WptNativeRunner`，已支持 Testharness + `800×600` 原生 RGBA Reftest 像素比对，78 文件仅需 16.8s），仅当测 HTTP 响应头或 CDP 协议本身时才使用 `wpt-batched.mjs`。
- **跨模块同名枚举禁止裸 `switch`**：`cpc` 按非限定枚举名检查 `switch` 穷尽性，当 `cascade.cp` 与 `cap:css`/`taffy` 存在同名枚举（如 `BoxSizing`, `DisplayKeyword`, `DisplayInside`, `Visibility`, `WhiteSpace`, `FlexDirection`, `FlexWrap`, `JustifyContent`, `AlignItems`, `AlignSelf`, `ListStylePosition`）时，在桥接文件内改用显式 `if (v == EnumType.Variant)` 链，彻底避免多轮全量重编失败。
- **同文件 `impl Trait` 挂载到轻量适配器结构体**：若 `pub struct Foo` 已有同名 `pub` 方法，同文件再写 `impl Trait for Foo` 会导致生成 Zig 方法失去 `pub` 可见性或自递归；统一新增 `pub struct FooAdapter { inner: *const Foo }` 并 `impl Trait for FooAdapter`，保证原结构体公开 API 与 Trait 契约双完备。

### 11.41 零 CDP 多线程直连测试、双扫描集中修复与增量汇报铁律 (2026-12-05 用户固化规则)

- **测试执行与去重铁律**：
  - 全量使用 **CP 直连 CapSurf 核心 + 多线程并发测试**（`wpt_native_cli` `WPT_THREADS=16`，零 Bun / 零 CDP）提升执行速度；
  - 每次测试结果**及时写入 `test/stats.md`** 便于汇总统计；
  - **已测试通过的目录/用例不要重复测试**，聚焦未通过或新修改波次。
- **双扫描子智能体收集 + 主智能体集中批量修复（禁止一错一修一编）**：
  - 开启**两路并行扫描子智能体**与主智能体协同测试：子智能体专注扫描测试、收集未通过问题及根因并汇报给主智能体；
  - 主智能体集中汇总后**批量合批修复**，**严禁一错一修改一编译**。
- **编译策略（`-m -d -o` 优先，按需 Release）**：
  - 默认统一使用 **`-m -d -o`**（模块化增量 Debug 并行编译，速度最快）；仅在遇到必须 Release 才能跑通/定速的场景（如大批量计算密集测试）时使用 Release（`-m -r -B -o`）编译。
- **对比汇报表格铁律（仅放变化）**：
  - 定期对比汇报表格中**持平项不要放入对比表**，**表内只保留相对上次发生变化的样本集**与变化原因。
- **3 小时自进化与不间断推进闭环**：
  - 每 **3 个小时**自动总结提速规则、优化流程、提高效率、降低 Token 消耗；
  - 每完成一波修复与验收，立即更新文档、**`git commit` 并 `git push`**，**自动进入下一波，不要停**。

- **3 小时工程提效固化规则（2026-12-07 审计新增）**：
  - **E2E 独立端口防旧进程污染**：`test/e2e/harness.ts` 会优先复用存活的 `19230` 端口进程；每次 E2E 回归验证必须指定独立 `REMOTE_DEBUGGING_PORT=<port>`（或先清理旧 `19230` `./bin/main` 进程），杜绝误测旧二进制。
  - **Release 构建窗口只读调查并行**：在 `cap build -r -f src/main.cp`（约 5~6 分钟）期间，禁止子智能体修改 `.cp` 源码，改为派发 2 路**纯只读根因调查子智能体**（`rg -n` / 分段 `read_file`），构建落盘即刻无缝启动下一波批量修复。
  - **E2E 批量扫描短超时护栏**：批跑未测 `test/e2e/*.e2e.test.ts` 时统一加 `--timeout 10000` 且每批 `<= 10` 个文件，防止单条挂起用例阻塞整批扫描超过 90 秒。
- **E2E 全量结果写入 `test/stats.md` & 禁重测固化（2026-12-07 用户固化规则）**：
  - 所有 E2E（含纯 CP 4 线程直连内核 CDP `test/e2e/cp/test_direct_cdp_e2e*.cp` 与 `bun test`）实测结果**必须及时写入 `test/stats.md`**，保持通过率与失败清单实时可查；
  - 已在 `test/stats.md` 登记为 **100% PASS（全绿）** 的批次/套件**禁止重复测试**，聚焦未通过与未测波次（仅在修改共享核心引擎代码后做必要的 `--smoke` 或受影响回归验证）。
- **3 小时工程提效固化规则（2026-12-09 审计新增）**：
  - **禁止并发子智能体同时重编 `wpt_native_cli` / `bin/main`**：两路子智能体并行修改源码时，必须隔离所编辑文件（严禁同时修改 `src/eval/wpt_native_runner.cp` 等共享入口），子智能体仅执行 `cpc fix`、`cpc brief -n 8` 与单测，由**主智能体在两路汇合后统一执行 1 次全量编译与 WPT 复测**，彻底消除并发编译冲突与重复 300s+ 构建开销。
  - **重型测试 `systemd-run` 隔离 + 即时清理**：大内存或批量 WPT/PW 测试统一用 `systemd-run --scope --slice=agy.slice -p MemoryMax=16G -p TasksMax=128 --unit=<name> ...; RC=$?; systemctl stop <name>.scope 2>/dev/null || true; exit $RC` 包裹防服务器卡死；同时确保 `test/*/cp/` 均指向单进程 `/data/dev/capsurf/bin/main`（严禁残留不存在的 `bin_dev/main` 导致回退多进程 Chrome 触及 `TasksMax=128` 线程上限）。
  - **`cap test -m` 过滤与栈大小铁律**：`cap test -m <dir> --filter <name>` 必须显式加 `--filter`（直接传文件路径会触发全目录发现）；已知挂起项（如 `test_dom_api_extensions.cp`）改用 `cap run -m` 执行；测试闭包内大结构体数组（如 `[32]ComputedStyle`）一律改为堆分配并拆至顶层函数，避免 `64MB` 协程栈溢出 `SIGSEGV`。
  - **已知 SIGSEGV 目录隔离与外部包边界检查（2026-12-09 3h 审计新增）**：
    - `WPT_FILTER` 多目录批跑基线时，避开已知在 `wpt_native_cli` 触发 SIGSEGV 的目录（`/css/css-grid/alignment/`、`/css/css-values/calc-`、`/css/css-conditional/`、`/intersection-observer/v2/`、未过滤 `/css/selectors/`），防止整批中途崩溃丢失后续目录统计；
    - 派发子智能体修改 `cap_modules/*` 前先 `ls -ld` 确认归属，若软链指向 `/data/dev/cp/` 则直接通过 `task_queue.py submit` 向 `cp_agy` 提单，避免越界或空耗子智能体轮次。
  - **Zig 0.17 `std` 签名预检与 OpenSSL 3 SHA-1 兜底（2026-12-09 3h 审计新增）**：
    - 首次引入 Zig 0.17 `std` API（如 `std.c.open` 替代已移除的 `std.fs.cwd()`、`std.crypto.sign.mldsa` 返回值类型）或向 `JS_ParseJSON` 传切片前先确认 `\0` 结尾与真实签名，减少 300s+ ReleaseFast 编译打回；
    - OpenSSL 3 `libcrypto.so.3` 默认策略拒绝 `EVP_DigestSignInit(EVP_sha1())`，WebCrypto SHA-1 签名/验签统一走 `crypto_ext.cp` 的 `RSA_NO_PADDING` / `EVP_PKEY_sign` 原始摘要回退。
  - **`cap build -m` 外部依赖 mtime 与 `WPT_FILTER` 环境变量铁律（2026-12-13 3h 审计新增）**：
    - `cap build -m` 仅比对当前仓库 `.cp` 与二进制产物的时间戳：上游 `cp_agy` 结单更新 `/data/dev/cp/packages/*` 后，或子智能体在上一轮 `zig build` 链接期间落盘文件后，必须在下一轮 `cap build` 前 `touch` 对应本地依赖 `.cp` 文件（如 `src/layout/taffy_driver.cp`），杜绝 `[Up-to-date]` 误跳过；
    - `wpt_native_cli` 仅读取环境变量 `WPT_FILTER="p1,p2"`（严禁传 `--filter` 命令行参数否则退回默认全量集合）；批跑验收时拆出已知超慢套件（如 `derived_bits_length`、`/encoding/legacy-mb-*`）单独限流跑批，确保常规验收 `< 60s` 闭环。
  - **测试全转 CP + `-m -d -o` 优先 + 多线程直连内核铁律（2026-12-13 用户再次确认固化）**：
    - 未完成且尚未转写为 CP 的 `.ts` 测试，优先转换为纯 CP 测试（已转 CP 则忽略不重复转换），全部通过 **CP 多线程直连 CapSurf 内核**执行（WPT 用 `wpt_native_cli` `WPT_THREADS=16`，E2E 用 `test/e2e/cp/` 多线程直连内核，零 Bun/外部框架拖累）；
    - 编译 `wpt_native_cli.cp`、`src/main.cp` 及所有 CP 测试二进制时，**默认一律使用 `cap build -m -d -o <out>`（模块化增量 Debug 并行编译）**，严禁日常调试默认走 `-m -r -f`（3~5 分钟）；仅当 Debug 模式确实影响测试正确性或超时（必须 Release 才能通过/定速）时，才切回 `-m -r` Release 编译。
  - **Debug `-fno-llvm` + 栈扩容提速固化（2026-12-13 3h 审计新增）**：
    - `cap build -m -d -o` 默认走 Zig `-fno-llvm` Native 后端，633 模块全内核增量构建仅 **17–24s**（较 ReleaseFast `~371s` 提速 **18x**）；运行 Debug 测试二进制时必须配合 `ulimit -s 65536`（且 `wpt_native_runner.cp` 工作线程栈保持 `64MB`），遇到深递归单测（如 `color-computed-relative-color`）必要时切 `WPT_THREADS=1` 走主线程 `64MB` 栈防溢出。
  - **Debug 深度 DOM/CSS 默认单线程与配额恢复去重铁律（2026-12-14 3h 审计新增）**：
    - Debug 模式下运行深度 DOM/CSS 选择器或级联全量测试（如 `Element-matches`、`container-queries/`、`/dom/nodes/`）直接默认使用 `WPT_THREADS=1`，避免 4 线程在 64MB 栈溢出崩溃后被迫重跑浪费时间与 Token；
    - 配额重置重启后先执行 `git status -s` 核对在途改动，严禁向新子智能体重复派发已有未提交改动的同文件任务；若重开后发现旧子智能体已回传结单，应立即对后续增量任务改派新主题，避免双路撞车。
    - 多函数共尾模式的 `edit_file` 必须把下一函数签名首行（含 `(`）纳入 `Target` 锚点，防止多处误替换后被迫 `git checkout` 返工。
    - **子智能体探测强制 `timeout` + 2s `gdb` 抓栈铁律**：子智能体运行 `wpt_native_cli` 探测必须带 `timeout 15s` + `systemd-run` 防卡死；遇到任何 WPT/JS 超时挂起，禁止多轮静态猜测，主智能体直接 `timeout -s INT 2s gdb -batch -ex 'run' -ex 'bt 20'` 在 2 秒内精确定位死循环或栈溢出调用链。
  - **`/dev/shm` `-fno-llvm` 链接加速与 `128MB` Debug 栈固化（2026-12-14 第 2 轮 3h 审计新增）**：
    - `zig build-exe -fno-llvm` 直接 `-femit-bin=/data/...` 在 236MB+ 二进制上会因 ELF 同步写抖动卡死 `>180s`（CPU 仅 7~12%）；改用 `temp/fast_build.sh` 先 `-femit-bin=/dev/shm/...` 再原子 `mv` 回 `/data`，全量转译+链接骤降至 **16–22s**（提速 **>8×**）。
    - 运行深度 DOM/CSS Debug 测试（如 `Element-matches`、`ParentNode-querySelector-All`）时将 `ulimit -s` 提至 `131072`（128MB），消除 `Cascade.computeStylesInternal` Debug 大栈帧导致的 `SIGSEGV`。
    - 保持 **2 路全新子智能体** 并行且文件所有权严格隔离（如 `src/css/cascade.cp` vs `src/js/impl/`），零撞车、零复用。
  - **上游 WPT 缺陷甄别、单批全门禁构建与 `fast_build.sh` 校验铁律（2026-12-14 第 3 轮 3h 审计新增）**：
    - **零破坏性上游缺陷归档**：遇到上游 WPT 笔误（缺逗号/漏 `)`）、状态泄漏或与同目录负例矛盾（如 `non-ascii-codepoints`、`cursor-computed`、`outline-color-computed`、`canonical-order-outline-sub-properties-001`）时，禁止违背规范强改引擎，统一在 `test/stats.md` 标注为上游缺陷并记引擎侧 100%。
    - **单批合编（17–24s）**：严格坚持子智能体禁跑 `cap build`，仅跑 `cpc fix` + `cpc brief -n 8`；主智能体按批合并 **1 次** `temp/fast_build.sh`（仅重译 2–5 个变更模块）+ **1 次** `WPT_FILES_LIST` / `WPT_FILTER` 联测，5 轮连收 6 个 100% 满贯目录且 Token 效率最大化。
    - **`fast_build.sh` 转译校验**：每次构建必须检查输出中 `[cpc-modular] transpiled=N` 与本次修改文件数一致且无 `error:`，防止忽略 `CompileFailed` 误判 `FAST_BUILD_OK`。
  - **SQLite 测试统计唯一数据源铁律（2026-12-15 用户确认固化）**：
    - 严禁再手工编辑 `test/stats.md` 表格行（防止重复行、父子目录重叠累加与旧基线覆盖）；
    - 统一以 **`test/stats.db` (SQLite)** 作为唯一数据源，通过 **`scripts/stats_db.py`** 管理：
      - `test_files`（主键 `(suite, path)`）：精确记录每个测试文件状态（`PASS`/`FAIL`/`TIMEOUT`/`UPSTREAM_BUG`/`PENDING`/`SKIP`）、子测数、`diff_pixels`、`elapsed_ms`、`phase`；
      - `test_subtests`（主键 `(suite, path, name)`）：精确记录每个测试点（断言/子测试）状态与报错信息，支持按文件或按测试点毫秒级聚合查询；
      - `dir_snapshots`：保留历史目录级快照对照。
    - 每轮验收完成后使用 `python3 scripts/stats_db.py record ...` 原子写入文件与测试点结果，并执行 `python3 scripts/stats_db.py report` 自动刷新生成清爽去重的 `test/stats.md`。
  - **`WPT_JSONL_OUT` + `import-jsonl` 精确双层入库（2026-12-15 第 4 轮 3h 审计固化）**：
    - `test/wpt/wpt_native_cli.cp` 已原生支持 `WPT_JSONL_OUT=<path>`，按文件逐行落盘 `{path, status, subtests_passed, subtests_total, elapsed_ms, subtests: [{name, status, message}]}`（崩溃不丢前序记录）；
    - 每次验收后统一执行 `python3 scripts/stats_db.py import-jsonl <out.jsonl> --phase <N> && python3 scripts/stats_db.py report`，永久消除目录重叠累加与历史清单丢失问题。
    - 持续保持「单批合编（16–25s）+ `WPT_FILES_LIST` 精准复测」，过去 27 轮（Phase 1587–1613）连续达成 **15 个 100.0% 满贯目录**。
  - **QuickJS C-FFI 签名、SQLite 大库忽略与并发构建隔离铁律（2026-12-15 第 5 轮 3h 审计固化）**：
    - **禁止向 QuickJS C-FFI 传 `null` 实参**：`JS_CallConstructor` / `JS_Call` 的 `[*]const JSValue!` 须传 `let no_args: [1]JSValue = [ jsUndefined() ]; @ptrCast(&no_args[0])`；`JS_ToCStringLen2` 的 `*usize` 须传 `&len`；`JS_IsArray(val)` 为单参数（非 2 参），避免 Zig 返工重编。
    - **SQLite `test/stats.db` 仅留本地**：超过 GitHub 100 MB 硬限制后已入 `.gitignore`（保留本地 WAL 实时更新，Git 仅追踪轻量的 `test/stats.md` 与 `scripts/stats_db.py`，单次推送 `2–6 KiB` 秒完）。
    - **严禁子智能体编辑期间并发跑 `fast_build.sh`**：必须等两路子智能体均汇报并通过 `cpc brief -n 8` 后，再统一跑 **1 次** `temp/fast_build.sh`（规避并发撞上未完编辑触发 `[Up-to-date]` 假跳过）。
    - **WebIDL 类型与原型只读属性**：`u32 -> i32` `@intCast` 前一律 `@min(v, 0x7FFFFFFF)`；覆写原型链 getter-only accessor（如 `Document.prototype.compatMode`）必须用 `JS_DefinePropertyValueStr(..., JS_PROP_C_W_E)` 而非 `JS_SetPropertyStr`。
    - **本 3 小时审计战果（Phase 1622–1647）**：连闭 **17 个 100.0% WPT 目录**，精确 `PASS` 文件 **`5,712 → 7,248 (61.4%, +1,536)`**，精确 `PASS` 子测试 **`46,465 → 299,838 (+253,373)`**，可运行 WPT **100.0% 落库**（`PENDING` `4,546 → 1,288` 仅余 `encoding/legacy-mb-*` 与 `*-print.html`）。
  - **`wpt_native_cli` 环境变量、同轮派发与全目录回归铁律（2026-12-15 第 6 轮 3h 审计固化）**：
    - **`wpt_native_cli` 仅认环境变量**：严禁传 `--dir`/`--jsonl` 参数，统一使用 `WPT_THREADS=1 WPT_FILTER="..." WPT_JSONL_OUT="temp/..." bin_wpt_dbg/wpt_native_cli/test/wpt/wpt_native_cli`（`/html/syntax/parsing/` 须加 `WPT_THREADS=1` 规避多线程 segfault `exit 139`）。
    - **动作卡片与 `invoke_subagent` 必须同轮发出**：禁止只打印「正在启动子智能体」就结束轮次空转等待。
    - **CSS 属性校验改动须全目录回归**：涉及 CSS2 vs CSS3/4 关键字（如 `outline: invert`）改动时必须跑全目录确认无规范回归后再入库。
    - **阶段战果（Phase 1651–1653）**：累计 **18 个 100.0% WPT 目录**（`/html/syntax/parsing/` **12/12 = 2,517/2,517**），`uievents/order-of-events/mouse-events/` **`4/12 → 10/12`**，精确 `PASS = 7,261 / 11,795 (61.6%)`，`FAIL = 3,199`（突破 3,200 以下），子测试 `PASS = 300,187 / 513,654`。
  - **高通过率目录“先零重编复测收割”铁律（2026-12-15 第 7 轮 3h 审计固化）**：
    - 子智能体排查任一历史失败目录前，**第一步先用当前最新 `bin_wpt_dbg/.../wpt_native_cli` 零重编复测一次并落盘 JSONL**，直接收割前序底层升级带来的免费转绿收益，避免盲改代码（Phase 1654–1655 仅此一项即零改动白收 **+15 个 PASS 文件**：`typed-om/properties` +10、`user-timing` +3、`selectors/invalidation` +2）。
    - **本 3 小时战果（Phase 1654–1655）**：连收 **+38 个 PASS 文件**，累计 **19 个 100.0% WPT 目录**（新增 `/css/selectors/invalidation/` **15/15 = 850/850**），精确 **`PASS = 7,299 / 11,795 (61.9%)`**，`FAIL = 3,161`，子测试 **`PASS = 302,115 / 515,492`**。
  - **高杠杆「报错指纹 SQL 聚类」系统攻坚铁律（2026-12-15 最高优先级固化）**：
    - **严禁逐个啃小叶子目录磨洋工**：每阶段选型前，**必须先对 `test/stats.db` 的 `test_subtests` / `test_files` 执行报错指纹与 `diff_pixels` 聚类 SQL**，只打「1 次根因修复 / 1 次引擎接线可翻盘 **20~300 个文件或数千~十万子测试**」的系统性集群。
    - **四大高杠杆优先顺序**：
      1. 相同 `diff_pixels` / 相同 `message` 的大集群（已验证：`doc_url` 图片尺寸嗅探 1 处翻 **`CSS2/backgrounds` +56 文件**；`td_resolveOutOfFlowBox` shrink-to-fit 30 行翻 **`CSS2/tables` +80 文件**，仅两轮即 **+136 文件**、首次跌破 `3,000 FAIL`！）；
      2. 缺失/未接通的核心引擎子系统（如 WAMR 2.4.3 接通打穿 `wasm/` 345 文件 / 142,776 子测试，`editing/run/` 120 文件 / 16,543 子测试，`encoding/legacy-mb-*` 1,199 PENDING 文件）；
      3. 跨文件共享的 WebIDL/DOM 反射共性缺陷（如 `html/dom/reflection-*.html` 11 文件 / ~5,000 子测试）；
      4. 仅当全库已无 `>= 10` 文件级共性集群时，才转入小目录长尾清零。
    - **WAMR / 崩溃类排查直上 GDB**：遇到进程段错误（`exit 139`）或堆损坏，第一步直接 `gdb --batch -ex run -ex bt` 秒级锁定精确崩溃栈，严禁盲猜。
  - **Zig 0.17 API 避坑与 10 倍提速战报（2026-12-15 第 8 轮 3h 审计固化）**：
    - **Zig 0.17 常见改名红线（零重编返工）**：`std.mem.trimStart` / `std.mem.trimEnd`（严禁 `trimLeft`/`trimRight`）；无 `alloc.dupeZ`（改用 `alloc.alloc(u8, s.len + 1)` + `@memcpy` + 置 `0`）；`@ptrCast` 丢 `const` 须嵌套 `@constCast`；`if (cond) 2 else 1` 参与运行时运算须写 `@as(u32, 2)`。
    - **本 3 小时战果（Phase 1656–1666，SQL 聚类打法提速 10 倍！）**：单 3 小时净增 **`+446 PASS 文件`**（`7,299 → 7,745 = 65.7%`，可运行 `73.7%`）、**`+176,097 PASS 子测试`**（`302,115 → 478,212 = 79.0%`）、`-8 TIMEOUT`（`47 → 37`），连克 WAMR 2.4.3（`wasm/` `12→117/357`, `96.5%` 子测试）、`CSS2/backgrounds`（`+88`）、`CSS2/tables`（`+88`）、`css-text/i18n`（`31/31` 满贯）、`IntersectionObserver`（`+21`）、`CORS/XHR`（`+30`）、`Canvas`（`+31`）。

  - **定时审计 #10（2026-12-15，Phase 1674–1675，突破 `80.2%` 全量 / `80.7%` Runnable）**：
    - **超大目录前缀分片并发实测**：禁止对 `editing/run/` 等单文件耗时 >20s 的目录用单 `WPT_THREADS=1` 进程串行跑全量；按前缀拆为 3~4 路并发 `WPT_THREADS=1` 进程，将实测耗时压至 `<90s`。
    - **`taffy_driver.cp` 样式写回双轨铁律**：严禁直接调 `ctx.taffy_tree.setStyle`（触发 `cloneStyleTracks` UAF）；修改非轨道样式用 `td_setStylePreservingTracks`，更新 `grid_template_columns/rows` 必须用 `td_setStyleWithNewTracks`（避免新轨道被回滚）。
    - **入库提交前 2 秒 `PASS→FAIL` 回退门禁**：实测 JSONL 生成后先与 `test/stats.db` 旧 `PASS` 集比对，发现集中回退（如 40 份 `fixed-table-layout-003*`）立即定点修正再入库提交，杜绝负向合入。

  - **定时审计 #11（2026-12-15，Phase 1676–1683，单 3 小时 `+286` 文件至 `9,740/11,795 = 82.6%`，`FAIL < 2,000`）**：
    - **并发实测强制单路 `timeout 120`**：每路 `WPT_THREADS=1` 进程必须加 `timeout 120 env ...` 守护，杜绝单用例卡死拖垮整批后台任务。
    - **禁止在每元素/每样式表热循环中无条件调用 `JS_Eval`**：按关键字惰性触发或直用 QuickJS C-API，避免 `JS_DupAtom` 崩溃与大量 TIMEOUT。
    - **JSONL 解析脚本统一 `errors='replace'`**：兼容 USVString 孤立代理项测试输出，避免统计脚本中断。

  - **定时审计 #12（2026-12-15，Phase 1684–1692，单 3 小时 `+242` 文件至 `9,982/11,795 = 84.6% / 85.2% runnable`，距 `10,000` 仅 18 文件）**：
    - **派发前 1 秒 `ls`/`rg -l` 实核目标 `.cp` 路径**：杜绝向子智能体写错/猜测源码路径导致 `BLOCKED ON FILE OWNERSHIP` 往返浪费（如 WASM JSAPI 实际位于 `window_tail_globals_impl.cp` + `wasm_rt.cp`，而非 `wasm_impl.cp`）。
    - **严格 `WPT_THREADS=1` 且 `systemd-run` 并发进程上限 `<= 4~5`**：`WPT_THREADS>1` 会因 pthread 8MB 栈触发 `SIGSEGV`；单 scope（`TasksMax=128`）内超 8 路并发进程会因资源争用静默 `NO_OUT`；始终按前缀拆为 `<= 5` 路 `timeout 120 env WPT_THREADS=1` 独立进程。
    - **单文件 `cpc fix` 链式调用**：`cpc fix` 每次仅接受 1 个 `<INPUT>`，多文件必须写 `cpc fix a.cp && cpc fix b.cp` 再统一 `cpc brief -n 8 a.cp b.cp`。

  - **定时审计 #13（2026-12-16，Phase 1693–1702，单 3 小时 `+238` 文件至 `10,220/11,795 = 86.6% / 87.3% runnable`，突破 `10,000+` 与 `FAIL < 1,500`）**：
    - **单文件精准回滚保收益**：合批验收若触发集中回归（如 Phase 1702 的 205 回归），先 1 秒打印首条失败报错锁定单点罪魁文件，仅 `git checkout -- <1 file>` + 21s 单文件重编，100% 保留同批其余全部正向收益并归零回归。
    - **循环单测 JSONL 强制清空与去重**：`for f in ...` 复用 `WPT_JSONL_OUT` 临时文件前必须 `rm -f <tmp.jsonl>`，且回归脚本按 `path` 去重，防止重复计数。
    - **高频类型/对齐避坑（消除重编返工）**：WAMR global 仅 4 字节对齐，读写 `i64`/`f64`/`usize` 必须用 `[*]u8` + `@memcpy` + `std.mem.readInt/writeInt`（禁 `@alignCast`）；`ComputedStyle` 用 `background_color`（非 `bg_color`）、`border_*_style` 为 `u8`（`!= 0`）、尺寸类型为 `stylo.DimValue`。

  - **定时审计 #14（2026-12-16，Phase 1703–1713，单 3 小时 `+131` 文件至 `10,351/11,795 = 87.8% / 88.4% runnable`，拿下 `input` 103/103、`path-objects` 203/203、`fill-and-stroke` 257/257、`user-timing` 36/36、`wasm/jsapi/constructor` 6/6、`wasm/jsapi/instance` 5/5 6 个新满贯目录）**：
    - **交错补位 3~4 路合批单次构建（Build 开销再降 3~4 倍）**：当并行 2 路子智能体中任意 1 路先完成时，立即在空闲槽位补派文件 100% 隔离的第 3/4 路子智能体，待槽位收敛后仅执行 **1 次 24s 增量构建** + **1 次 5 路并行 WPT 验收**（Phase 1710–1711 四路合批单次构建净增 `+30`，Phase 1712–1713 三路合批单次构建净增 `+20`）。
    - **高频编译期返工清零规则**：同函数后续还使用 `ctx` 时禁止将 `JS_GetRuntime(ctx)` 绑定为局部变量 `rt`（内联调用消除 `E0202` 借用冲突）；`JSValueUnion` 字段为 `.u.uint64`（非 `.u.ptr`）；返回定长数组 `[N]T` 先赋给显式类型局部常量 `const out: [2]f64 = [a, b]; return out;`；`ArrayListUnmanaged(u8)` 写 `.empty`（非 `.{}`）；泛型结构体写 `let x: Type(T) = { ... };`（非 `Type<T>{ ... }`）。
    - **`fast_build.sh` 编译日志强校验**：构建结束后必须确认日志无 `error[E0202]`/`CompileFailed`（避免 `FAST_BUILD_OK` 掩盖转译失败导致拿旧二进制误测）。

  - **定时审计 #15（2026-12-16，Phase 1714–1728，单 3 小时 `+165` 文件至 `10,516/11,795 = 89.2%`，实现 `PENDING = 0`、`TIMEOUT 18→16`、`+4,148` 子测试至 `1,635,085`！）**：
    - **全库 100% 实测落库达成**：`PENDING` 从 `83` 彻底归零；`css/css-break/`（+44, `grid` 6/6 满贯）、`dom/events/scrolling/`（`6→27/34`, +21）、`css/css-values/`（`167→185/270`, +18）、`global-attributes/`（`111→130/146`, +19）、`css/css-grid/alignment/`（`101→118/138`, +17）、`quirks/`（+7）、`url/`（+6）、`encoding/`（+5）。
    - **疑难回归 1 步直上 GDB**：Phase 1725A 通过 `gdb` 断点直击 `qjs_de_doc_create_element_ns`，瞬间锁定 inert `<template>` 文档被误判 `is_non_html_doc = true`，一次恢复全部 11 个 `shadow-dom/` `not a function` 回归（零盲猜往返）。
    - **新增高频编译防返工红线**：① `Display` 无 `.isBlock()`（改用 `!d.is_keyword && d.pair.outside == .Block && d.pair.inside == .Flow`）；② 禁写 `(ctx.taffy_tree.layout(tid)?).size.width` 链式访问（先赋给局部 `const lay = ctx.taffy_tree.layout(tid)?;`）；③ `std.ascii` 无 `indexOfIgnoreCase`（Zig 0.17）；④ `std.fmt.allocPrint` 参数必须用元组 `.{ a, b }`（严禁切片 `[a, b]`）。

  - **定时审计 #16（2026-12-16，Phase 1744–1768，`+59 PASS / +872 子测试 / 0 新增回退` → `10,590/11,795 = 89.8%`，`FAIL=1,189 (<1,200!)`，连斩 6 个 `100% SLAM` 目录：`focus-events` 4/4、`textfieldselection` 14/14、`selection/contenteditable` 8/8、`CSS2/borders` 135/135、`cors` 21/21、`encoding` 49/49！）**：
    - **历史回退交叉校验**：2s 回归门禁报告 `-REGR` 时，先查 `stats.db` 中该文件的 `phase` 字段；若停留在旧 phase 且剔除当前补丁后仍 FAIL，说明属历史快照而非本次引入，避免误回退有效修复（Phase 1746–1750 实证）。
    - **跨模块可变全局导入禁令**：模块化 Zig 编译中禁止 `import { mutable_let }` 作为顶层常量，必须导出 getter 函数 `pub fn getX(): T`（Phase 1762 `getImageBitmapClassId()` 实证）。
    - **多实现同步枚举与 QuickJS C-API NUL 边界**：修 DOM API 前先用 `rg -n` 枚举全部实现（如 `qjs_input_select` / `qjs_sel_select` / `qjs_ta_select`），且传入 `JS_ParseJSON` 的缓冲必须由 `JS_ToCStringLen2` 保证 NUL 结尾（Phase 1755B / 1760A 实证，单次打通 5–9 个文件）。

  - **定时审计 #17（2026-12-16，Phase 1769–1788，`+68 PASS / +11,482 子测试 / TIMEOUT 16→0 / 0 新增回退` → `10,658/11,795 = 90.36% (90.4%)`，`FAIL=1,137`，`subtests PASS=1,646,987`！）**：
    - **高杠杆多文件集群优先（`>= 5` 文件）**：1:1 零散单文件收割平均仅 `+3.5 PASS/批`，切换回 SQL 错误签名/同 `diff_pixels` 多文件集群后，Phase 1788 单批即斩获 **`+12 PASS / +259 子测试 / 0 回退`**（`subgrid/` `+6` + `interpolate-size-*` `+6`）；后续优先专攻 `>= 5` 文件共性集群。
    - **子智能体步数上限 `<= 35` 步与只读死循环早熔断**：发现某路子智能体超过 ~60 步仍 0 编辑（如 `1788A` 达 236 步 / 249k 缓存）必须立即 `kill` 止损并换新子智能体；显式约束 `<= 35` 步的 `1788B`/`1788C`/`1789A` 均一次高效交付 6–8 文件级修复。
    - **禁止重叠触发 `fast_build.sh`**：上一轮构建若 `CompileFailed` 仍在后台跑 `zig build-exe`，必须等其退出或显式终止后再启动下一轮，防止损坏 `.cap/ws/.../zig-cache`（`bad decl abbrev code`）。

  - **定时审计 #18（2026-12-17，Phase 1789–1796，`+35 PASS / +108 子测试 / 0 新增回退` → `10,693/11,795 = 90.66%`，`FAIL=1,102`，`TIMEOUT=0`）**：
    - **`test/stats.db` 权威字段直查**：表名为 `test_files(suite, path, dir, status, subtests_passed, subtests_total, diff_pixels, elapsed_ms, phase, updated_at, note)`（`path` 不含前导 `/`），SQL 聚类直写正确列名，消除试错往返。
    - **重启恢复先查 `git status --short src/`**：`agy` 重启或切换账号后，先核对工作区已有未提交改动与 `cpc brief`，再向新子智能体分配增量任务，避免重复实现或覆盖前序成果。

  - **定时审计 #19（2026-12-18，Phase 1797–1805，`+8 PASS / +358 子测试 / 0 新增回退` → `10,701/11,795 = 90.72%`，`FAIL=1,094 (<1,100!)`，`subtests PASS=1,647,453`）**：
    - **子智能体自测强制 `timeout 30`**：给子智能体的 Prompt 必须要求任何 `wpt_native_cli` 诊断命令一律带 `timeout 30 env WPT_THREADS=1` + `ulimit -s unlimited`，彻底消除子智能体因后台探测挂起陷入 `waiting_for_dependents` 长耗时停滞（`1806B` 挂起 1h47m 实证）。
    - **2s 回归门禁+早止损收益显著**：Phase 1799（`CSS2/tables`、`filter-effects`）与 Phase 1804（`animations_css_impl.cp` 超时）均在 1 轮内拦截回退，保持 `main` 全程零新增回归；WAMR 编译互斥（`multi-memory`/`memory64` vs `FAST_INTERP/SIMD`）一轮查明即止损，避免无效消耗。

  - **定时审计 #20（2026-12-18，Phase 1806–1819，单 3 小时暴涨 `+45 PASS / +510 子测试` → 历史突破 `91.1%`：`10,746/11,795 = 91.11%`，`FAIL=1,049 (<1,050!)`，`subtests PASS=1,647,963`！）**：
    - **新版 `cpc` 防返工三件套**：① 取址全局常量禁止全大写命名（`&UPPER_CASE` 会被误译为 `*const UPPER_CASE`，须改为小写如 `default_initial_cv`、`wpt_cp1252_table`）；② 子智能体收尾强制加跑 `cpc compile --lib <file>` 提前拦截 `E0201`/`E0203`；③ `temp/fast_build.sh` 统一加 `RUST_MIN_STACK=67108864` 防 `cpc-main` 栈溢出。
    - **主从接力"边界外 1~3 行秒补"提速 5 倍**：子智能体严格守边界并将边界外根因精确到行号汇报，主智能体趁等待另一路间隙直接顺手补齐并合入同一轮构建（Phase 1814/1816/1820 实证），连续打出 `shadow-dom` +6、`grid-alignment` +5、`editing` 10 满贯切片、`attr()`/`calc-mix` 全满贯，直接将 `shadow-dom/`、`grid/alignment/`、`grid/abspos/` 全部踢出 Top 12！



  - **定时审计 #21（2026-12-18，Phase 1821–1831，单 2.5 小时斩获 `+46 PASS / +6,214 子测试 / 0 新增回退` → 历史性击穿 `FAIL < 1,000` 并跨过 Milestone `10,800`：`10,804/11,795 = 91.60%`，`FAIL=991`，`subtests PASS=1,654,618`！）**：
    - **重型切片轮询均衡防 `rc=124` 截断**：5 路并行验收集必须将重型 `editing/run/*.html?*-*`（Debug 单片 25–45s）按 `chunks[i % 5]` 轮询打散，单分片重型切片上限 `<= 2` 个（`timeout 150`），实现首遍 100% 完整扫完（31–95s），彻底消除二次补扫开销。
    - **改函数签名必先 `rg` 全文件调用点**：子智能体在 `>2,000` 行大文件中增删辅助函数参数时，收尾必须 `rg -n "<fn_name>\(" <file>` 核对所有调用点参数个数一致（防止 `cpc compile --lib` 放过而全量 `fast_build.sh` 报错，省掉 33s 返工编译）。
    - **列表释放幂等 + DOM 偏移硬钳制**：所有 `free*List` 必须在 `list.deinit(alloc)` 后立即重置 `list.* = .empty` 防止 `defer` 二次释放 GPF；所有 DOM `so`/`eo` 转 `usize` 索引前必须钳制 `<= kids.items.len` 防止 Debug 越界 panic。
  - **定时审计 #22（2026-12-18，Phase 1832–1842，单 3 小时狂揽 `+86 PASS / 0 新增回退` → 历史突破 `92.3%`：`10,890/11,795 = 92.33%`，`FAIL=905`，连斩 `/uievents/click/` 7/7 满贯、`global-attributes/` 143/146、`cssom/` 118/122、`CSS2/bidi-text/` 46/48、`grid-items/` 165/173、`webmcp/imperative/` 41/44、`cssom-view/` 95/103、`intersection-observer/` 102/111！）**：
    - **5–15 FAIL 目录轮动双轨提速 2 倍**：相比死磕已榨干的单一目录，将 2 路全新子智能体持续轮动投向 5–15 FAIL 的纯 JS / 同源 reftest 集群，单批均值跃升至 **+7.8 PASS/批**（Phase 1838 `+14`、Phase 1842 `+19`）。
    - **Python 解析 WPT JSONL 强制 `errors="replace"`**：WPT 子测试名偶含孤立 UTF-16 代理对，汇总脚本一律使用 `open(fn, encoding="utf-8", errors="replace")`，杜绝跑完 372 文件后解析崩溃。
    - **QuickJS-NG C-API 防编译返工**：① `JS_IsArray(val)` 为单参（严禁 `JS_IsArray(ctx, val)`）；② 给 `[]u8` 赋值严禁写 `x = opt ?? ""`（`""` 为 `[]const u8` 触发 const 丢弃），一律写 `if (v := opt) { x = v; }`。
  - **92%+ 后期长尾加速铁律（2026-12-18 实测固化）**：
    - **3 路严格文件隔离并发 + 10 秒冒烟前置门禁**：保持 **3 路**全新子智能体并行（1 路布局/渲染、1 路 CSS/CSSOM、1 路 DOM/WebAPI），各自独占不同 `.cp` 文件。增量编译后**先用 `WPT_THREADS=1` 跑 10 秒冒烟样本（30–50 个 PASS 样本，严禁用 `WPT_THREADS>1` 防多线程 Segfault）**；一旦发现回归立即秒级回退或定点隔离，**绝不浪费 3 分钟跑全目录扫描**。
    - **双轨高回报靶单（拒绝零散微型目录）**：① 从 `test/stats.db` 按 `(subtests_total - subtests_passed) <= 2` 聚类导出「临门一脚」文件群（共 106 个），按缺失 API/属性根因批量收割；② 主攻 20–50 FAIL 同质大集群或跨目录共性引擎缺口，追求单批 ≥10 PASS。
  - **定时审计 #23（2026-12-18，Phase 1843–1849，`+46 PASS / +65 PASS (3h) / 0 新增回退` → 击穿 `FAIL < 900` 与 `10,900+`：`10,936/11,795 = 92.72%`，`FAIL=859`！）**：
    - **前置 10s 冒烟门禁实战减耗显著**：Phase 1848 仅用 8 秒冒烟即拦截 `CSS2/tables` 2 条回归，省去 3 分钟全目录重扫；Phase 1849 62/62 冒烟 11s 放行后 19s 扫完 44 目标，单轮即收割 `+7 PASS`。
    - **`cssom_norm_impl.cp` 既有 `E0200` 避让**：未改动过的超大旧文件（如 `cssom_norm_impl.cp`）触发重编可能暴露新版 `cpc` `parts` 逃逸检查；若仅需序列化小补丁优先放在 `cssom_rules_impl.cp` / `css_style_decl_impl.cp`，避免连带重编译旧文件。
  - **定时审计 #24（2026-12-18，Phase 1850–1862，`+49+ PASS / 0 回退` → 突破 `93.1%`：`10,985+ / 11,795`，`FAIL < 810`，`subtests PASS = 1,651,210+`）**：
    - **极速冒烟过滤慢测试（`elapsed_ms < 250` 且剔除 `http-cache`/`iframe`/`wasm`/`crash`）**：此前随机抽样易选中单文件耗时 >20s 的 `http-cache`（`step_timeout(3000)`）或 `wasm`/`iframe` 用例导致 25s 冒烟仅跑 1~4 个即超时；改为按 `elapsed_ms > 0 AND elapsed_ms < 250` 过滤并剔除慢目录后，20 样本稳定在 15s 内全跑完（Phase 1862 20/20 秒级捕获 `painter.cp` 1 条回归）。
    - **子智能体空槽即时补位（0 闲置流水线）**：3 路并行中一旦某路快速完成或定位为跨文件阻塞（`BLOCKED`），主智能体立即在当前回合补位派发下一批互斥文件子智能体，保持底部状态栏始终满负荷 3 路并发，消除等待尾随子智能体的空窗。
    - **前置冒烟抓回退即刻单文件回滚**：如 Phase 1856 `cssom_rules_impl.cp` 或 Phase 1862 `painter.cp` 仅某 1 文件触发单条冒烟回退时，立即仅回滚该文件并保留其余高收益模块，绝不因局部回退拖累整批净收益。
  - **定时审计 #25 / 交接固化（2026-12-20，Phase 1863–1922，`11,100 / 11,801 = 94.1%`，`FAIL = 701`，`Subtests PASS = 1,652,956`，`/css/filter-effects/` 退出 Top 12，`filter-function-001..008` 8/8 全绿！）**：
    - **权威统计库路径**：唯一有效 SQLite 统计库为 **`test/stats.db`**（`test_files` / `test_subtests` 表）；严禁查询空库 `test/wpt/stats.db`。
    - **构建与探针路径铁律**：① `fast_build.sh` 外层必须加 `set -e`（`bash -lc 'set -e; ulimit -s 131072; export RUST_MIN_STACK=67108864; bash temp/fast_build.sh'`），避免编译失败后仍打印 `FAST_BUILD_OK`；② 子智能体探针二进制路径统一写死为 **`./bin_wpt_dbg/wpt_native_cli/test/wpt/wpt_native_cli`**（不存在 `./bin/wpt_native_cli`），配合 `ulimit -s unlimited && timeout 25-30 env WPT_THREADS=1 WPT_FILES_LIST=...`；③ 新派发子智能体统一使用 **`Model: "inherit"`** 跟随主智能体当前所选模型。
    - **同组兄弟回归即刻回退**：修改 `border-collapse` / `grid-self-baseline` / `abspos-in-inline` 等高耦合布局或绘制逻辑时，必须在同一 `<2s` 验证批次中连跑同组已通过兄弟用例（如 `border-conflict-element-001a~e.xht`、`table-vertical-align-baseline-001/007.xht`、`position-absolute-in-inline-004.html`）；一旦出现像素差回退（如 Phase 1911A、1919A），立即单文件 `git checkout -- <file>` 回滚止损。
    - **Zig 0.17 / `cpc` / API 避坑速查（新增）**：① 禁止在 `@max(...)` 等 `anytype` 参数内写 `@as(f32, @floatCast(v))`，先写 `const v_f32: f32 = @floatCast(v);`；② `CssColor.parse(tv)` 仅接收 **1 个参数**（无 `current_color` 第二参数）；③ Zig 0.17 `std.mem.Allocator` 无 `dupeZ`，统一复用 `rwDupeZ(alloc, s)`（返回 `[:0]const u8`）等已有辅助函数；④ `stylo.ComputedValues` 无 `alignContentStr()`（该方法在 `src/css/cascade.cp` 的 `ComputedStyle` 上），须经 `moli_adapter.cp` -> `MoliGridItemPlacement` 桥接。
    - **Debug 慢测隔离策略**：`editing/run/multitest.html`、`editing/run/fontname.html?1001-2000` 等超大 JS 套件在 `bin_wpt_dbg`（Debug）下易超 60s–480s；Debug 日常快迭代优先聚焦 CSS/Layout/Render/DOM/Selection 快速用例（单测 `<300ms`），重型 JS 套件留待 Release 构建专项批跑。
  - **定时审计 #26（2026-12-20，Phase 1923–1951，单轮狂飙 `+20 PASS / 0 新增回退` → `11,121 / 11,801 = 94.2%`，`FAIL = 680`，连击 `/css/css-grid/abspos/` `132→143/149` 退出 Top 12、`/selection/` 退出 Top 12、`/css/filter-effects/` `136→138/147` 退出 Top 12、`subgrid-baseline-001..004` 4/4 全绿！）**：
    - **Zig 0.17 `-fno-llvm` DWARF panic 秒级规避**：`fast_build.sh` 遇到 `panic: DWARF TODO: 'InputOutput'` 或 `bad decl abbrev code: local_const_runtime_bits` 时，在 `zig build-exe` 参数追加 **`-fstrip`**（已固化至 `temp/fast_build.sh`），彻底绕过 DWARF 生成且保持 31–33s 增量编译。
    - **`bin_wpt_dbg` 单测与探针铁律**：① 必须始终带 **`ulimit -s unlimited` + `WPT_THREADS=1`**（默认 8MB 栈会触发 `rc=-6` 栈溢出，`WPT_THREADS>1` 跑 `selection/` 会触发 Segfault）；② QuickJS `testharness` JS 用例在 Debug 下单文件耗时约 `13–28s`（CSS reftest 仅 `~100–300ms`），探测 JS 用例务必设 `timeout 35–60` 避免误杀。
    - **`cssom_norm_impl.cp` 禁改避坑**：该文件 L2030 存在新版 `cpc` 基线错误 `E0200: Cannot return reference to local variable 'parts'`；切勿触碰该文件（一旦 mtime 变新触发重编会阻塞 `cap build`），颜色/序列化补丁优先放在 `window_css_gcs_impl.cp`、`window_css_rules_impl.cp`、`cssom_props_impl.cp` 等已过门禁文件。
    - **全局 `stats.db` 近满贯扫矿 + 先读后修（0 盲改）**：相比死磕单个高难度目录，先用 `stats.db` 按 `subtests_passed / subtests_total >= 85%` 或 `diff_pixels <= 500` 批量扫矿，锁定「差 1–2 条断言就能整绿整个目录」的目标与同源集群（本轮靠 `is_ifc_float` 1 处修 7 个、`no-op transform CB` 1 处双杀 `filtered-*-is-container`、`vertical-lr direction=.Ltr` 1 行修 `grid-item-margins` + 连带降 `grid-positioned-children` 1200px），命中率极高。
    - **`cpc` 升级后增量缓存校验**：若 `fast_build.sh` 日志打印 `[Up-to-date]` 但源码刚修改，立即 `touch <modified.cp>` 强制 `cpc-modular` 刷新转译缓存；若仅 `git checkout` 回滚了源码，**必须同步重编 `bin_wpt_dbg`** 再跑下一轮探针，严防用残留回滚代码的二进制误判结果。
  - **定时审计 #27 / 高杠杆批量提效固化规则（2026-12-20，用户明确确认固化执行，Phase 1952–1970，`11,141 / 11,801 = 94.4%`，`FAIL = 658`，`UPSTREAM_BUG = 2`，`/webmessaging/` 46/46 = 100% 达成！）**：
    - **四大批量杠杆优先策略（禁止后期陷入逐条啃 CSS reftest）**：优先按 `test/stats.db` 集中度向「修 1 处连倒一片」的大杠杆投入 2 路并行子智能体：① **`/wasm/`（116 条）**：先核对 `unsupported_combination.cmake` 互斥矩阵（禁止盲关 `SIMD` 丢 62 PASS），优先开启安全开关（`TAIL_CALL=1` + `EXTENDED_CONST_EXPR=1`）、修复 WAMR C-API 通用缺陷（如 `externref` / `wasm_extern_vec_new_uninitialized`）与 CP 侧 `externref`/`v128` 全局导入重写；② **`/editing/run/`（80 条）**：先做失败命令/断言聚类再定点修共用引擎（如解除 `wtgDocExecCommandWrapper` 对 `contenteditable` `insertText` 的劫持、修复 `stylewithcss` 无 range 早退）；③ **同源家族批处理**（`/css/CSS2/tables/` 40 条、`calc-size/animation/` 10 条等）；④ **全量 `1–2` 子测试准全绿清单（47 条）** 聚类批收割。
    - **零重编 `gdb` 像素差异 dump**：对 `<= 500px` 或共因 reftest，优先用 `ulimit -s 65536` + `gdb` 在 `compareRgbaBuffers` 零重编直接 dump 双缓冲像素坐标与 bbox（注意 Zig 自托管 x86_64 ABI：`a.ptr=$rdx, a.len=$rbx, b.ptr=$rcx, b.len=$rsi`），精准定位后再动源码（已连续命中 `painter.cp` RTL bidi Ahem `@round` 双杀、`td_maxClearedFloatBottom`、`inline-003` `NULL_BOX`）。
    - **上游 WPT 缺陷即时标记 `UPSTREAM_BUG`**：确认属上游测试笔误（如 `non-ascii-codepoints.html` 缺逗号、`css-typed-om/.../testsuite.js` 缺 `'<position>'`）或缺失顶层规范（如 `navigator.serviceWorker`）时，立即在 `test/stats.db` 标注 `UPSTREAM_BUG`，后续扫矿自动跳过，杜绝重复浪费 token。
    - **严格合批编译（Batch-and-Verify）**：每批集齐 2–5 个无冲突修复点后再执行 **1 次** `fast_build.sh` 增量编译 + 合并版验收脚本，避免逐点微调反复重编。
    - **QuickJS / Zig 0.17 新避坑**：① `WTG_CFUNC_CONSTRUCTOR_OR_FUNC` 构造函数调用时 `this_val` 是 `new_target`（不是实例），必须经 `proto = this_val.prototype` 创建实例 `inst` 返回；② Zig 0.17 无 `std.fmt.bufPrintZ`，一律用 `std.fmt.bufPrint(buf[0..buf.len-1], ...)` + 手动写 `buf[s.len] = 0;`。
    - **单路子智能体 30 分钟强制回收**：运行接近或超过 30 分钟仍未回调的子智能体，主智能体直接 `manage_subagents kill` 回收并重派新任务，防止长上下文堆积与算力空转。
  - **定时审计 #28 / 极速冲刺固化规则（2026-12-20，用户明确要求持续固化，Phase 1972–1978，`11,151 / 11,801 = 94.5%`，`FAIL = 647`，`UPSTREAM_BUG = 3`，单段狂飙 `+4,000+` 子测试，新增 100% 目录 `/wasm/webapi/` `16/16`！）**：
    - **只打「多用例同源家族」与「1-Fail-From-100%」目录（禁打低收益单点）**：优先用 `test/stats.db` 筛选 ① 同一特性家族（如 `random-item-*`、`viewport-units-scrollbars-*`、`backdrop-filter-*`、`table-anonymous-objects-*`）；② 仅差 1 条即达成 100.0% 的目录（如 `/wasm/webapi/` `15/16`、`/console/` `12/13`、`/css/cssom/` `121/122`、`/css/css-position/sticky/` `98/99`）；③ 高密度反射/brand-check 批补（`reflection-forms` `+528`、`reflection-embedded` `+1,898`、`aria-enumerated` `+1,265`、`html_reflect_impl.cp` 297 处共用品牌校验）。
    - **`cap build` `[Up-to-date]` 假跳过秒解**：修改 `.cp` 后若 `fast_build.sh` 打印 `[Up-to-date]`，**必须先执行 `rm -f bin_wpt_dbg/wpt_native_cli/test/wpt/wpt_native_cli`** 再运行 `fast_build.sh`，确保 `cpc-modular` 触发真正增量转译（仅 300–600ms）。
    - **WAMR 2.4.3 / GC 模式两项必记补丁**：① `wasm_c_api.c:5119` 分配 `instance->exports` 后必须 `memset` 清零并在 `vec_delete` 判空（根治 `bh_vector_destroy` GPF）；② `WASM_ENABLE_GC=1` 时 `wasm_valtype_new` / `rt_val_to_wasm_val` / `wasm_val_to_rt_val` 须放行 `WASM_EXTERNREF` 并按 `sizeof(uintptr_t)` `bh_memcpy_s` 等宽拷贝。
    - **WPT `subset-tests.js` 跨分片截断识别**：如 `editing/run/fontname.html?1001-2000`/`?2001-last`、`italic.html?2001-last` 出现前测 `execCommand` 被跳过而 `after` 仍执行的假象，绝不为迎合分片假象改引擎。
    - **Zig 0.17 / `cpc` 高频避坑补充**：① `[]u8` 槽位缺省空值一律用模块顶层 `let g_empty_mut: [0]u8 = [];` 取 `[0..0]`（严禁 `?? ""` 丢 `const`）；② 字节转 `u64` 先写 `const d: u64 = s[i] - '0';`（避免 `@as(u64, s[i] - '0')` 被误译为 `@intFromPtr`）；③ `JS_IsArray(val)` 为单参；④ `HTML` 浮点/非负整数解析严格剔除 `\x0b` (`\v`)，保留 `0x0c` (`\f`)。
    - **大数组 OOM 与重型 JS 超时双轨策略**：`wpt_native_runner.cp` 默认 `mem_limit_bytes` 对齐 `session.cp` 为 `512MB`，且 `handleJsConsole` 对 `length > 1024` 数组/TypedArray 仅输出摘要；`editing/run/`、`calc-size/animation/`、`Range-mutations-dataChange` 等重型 JS 套件优先留待 `ReleaseFast` 批跑。
  - **定时审计 #29 / ReleaseFast 双轨与 GDB 热点快打固化规则（2026-12-20，Phase 1979–1985，`11,162 / 11,801 = 94.6%`，`FAIL = 636`，`UPSTREAM_BUG = 3`，`/url/` `33/34` 仅差 1 项！）**：
    - **独立 `bin_wpt_rel` (`ReleaseFast`) 极速横扫范式**：复用 `.cap/ws/bin_wpt_dbg_wpt_native_cli/zig/__cp_entry.zig` + 独立 `--cache-dir .cap/ws/bin_wpt_rel_wpt_native_cli/zig-cache` + 去掉 `-fno-llvm` 编译出 `bin_wpt_rel/wpt_native_cli`（与 `bin_wpt_dbg` 完全隔离，`url/a-element.html` `903/903` 仅耗时 `10.8s`）。
    - **超时家族即时熔断 → 4 秒 Debug GDB 采样**：对连续出现 `RC=124` 的重型家族（如 `calc-size/*-interpolation`、`editing/run/` 17 分片），**立即中止批跑（严禁继续空耗 `timeout 60`）**，改用带符号的 `bin_wpt_dbg` 做 4 秒 GDB `bt` 采样直抓热点（本轮 1 次命中 `ensureChildren → qjs_ib_upgrade_element → qjs_element_get_namespace_uri → __JS_FindAtom`，落地 `JSAtom` 缓存 + `WeakSet` 快路径后 `insert-list-items-in-table-cell` Debug `2.5s` 反超优化前 `ReleaseFast` `6.3s`，同口径提速约 **10×**）。
    - **单目录快扫暴露隐蔽大族**：在修单点 reftest 前先用 `15–20s` 扫全目录（如 `/css/CSS2/tables/` 40 FAIL 一扫即确认 **35/40 = 87.5%** 为 `table-anonymous-objects-*.xht` 单族），把算力集中投向最高 ROI 靶点。
    - **`git add` 忽略文件避坑**：`test/stats.db` 已在 `.gitignore` 中，原子提交时只 `git add` 源码与 `CHANGELOG.md`/`DEVLOG.md`（排除 `test/stats.db`、`SESSION.md`）。
  - **定时审计 #30 / 隔离快照双路零竞态与全局热路径固化规则（2026-12-20，Phase 1986–2024，`11,204 / 11,801 = 94.94%`，`FAIL = 593` [含 69 WAMR 互斥]，`UPSTREAM_BUG = 4`，连收 7 个 100% 目录 + `line-names-` 15/15 + `self-baseline-changes-grid-area-size-` 12/12 + `names.wast` `14→496/496`！）**：
    - **隔离快照零竞态双路并行（`temp/wpt_dbg_pXXXX`）**：每完成一次 Debug 构建即 `cp -f bin_wpt_dbg/... temp/wpt_dbg_pXXXX`，让只读诊断/批量取证子智能体使用快照、让修改/构建子智能体独占 `bin_wpt_dbg`，彻底消除并行构建/运行竞态，双路满负荷零空转。
    - **永久 `WPT_DEBUG_DIFF=1` `DIFF_BBOX` 像素定位**：`wpt_native_runner.cp` 已内置 `WPT_DEBUG_DIFF=1` 输出 `DIFF_BBOX x0..x1 y0..y1`（零影响默认输出），reftest 排查直接一次命令拿精确偏移包围盒，告别盲猜与临时改 runner 重编。
    - **逐层 GDB 剥洋葱式性能优化**：在 `editing/run/undo-redo.html` 等卡死用例上连续执行「修 1 层热点 → 重编 → 3s GDB `bt` 复采样」，已先后彻底消灭 `mmap64`（`jsToSlice` + 75 处配对 `free` 迁至 `c_allocator`）、`ownerDocument` JS 上溯、`gcsIsSvgElement` 线性扫描与 `nodeIsConnected` wrapper 分配。
    - **先核规范与互斥边界再动手**：① `WAMR_BUILD_MULTI_MEMORY`/`MEMORY64`/`EXCE_HANDLING` 与 `FAST_INTERP=1`+`SIMD=1` 硬性互斥（69 条），严禁盲切开关打挂 `simd`（58/59）；② `wasm/core/imports.wast` 的 `TypeError` 符合 WebAssembly JS API 规范，绝不为迎合级联报错破坏契约。
    - **Wasm NUL 导出名标准解法**：`sid == 7` 导出段若含合法 UTF-8 的 `0x00` 字节，清洗为无碰撞占位名供 WAMR 加载，同时在 JS 端按索引从原始字节以 `JS_NewAtomLen` 还原真实键名（一发 `names.wast` `14/496 → 496/496`）。
  - **定时审计 #31 / 陈旧记录分波回收与双通道对齐固化规则（2026-12-20，Phase 2025–2047，`11,249 / 11,801 = 95.32%`，`FAIL = 544` [真实非互斥 `475`]，`UPSTREAM_BUG = 8`，单日累计新增 **25 个全新 `100.0%` 满贯目录！**）**：
    - **`FreePassReSweep` 分波扫旧库高回报策略**：引擎经连续全局修复后，用隔离快照按 `COALESCE(phase,0) ASC` 分 30–60 条/批扫陈旧 `FAIL`（Waves 1–4 仅耗时数分钟即白捡 **+14 FREE PASS 与 5 个 100.0% 满贯目录**，含 `global-attributes/` `146/146`！）。
    - **`cap_modules/taffy/` 修改必 `touch` 入口**：`cap build -m` 不会自动感知软链包 `cap_modules/taffy/src/*.cp` 的改动，修改后**必须先执行 `touch test/wpt/wpt_native_cli.cp && rm -f bin_wpt_dbg/...`** 再跑 `fast_build.sh`，确保 `cpc-modular` 真正重转译。
    - **先核原生 `wtgTd*` 再改 JS fallback**：`test_driver.send_keys` / `click` / `Actions` 优先命中原生 `window_tail_globals_impl.cp`（`wtgTdInsertTextIntoFormEl` / `wtgTdClick` / `wtgTdActionSequenceRun`），切勿只改 `wpt_native_runner.cp` JS fallback。
    - **上游 WPT 缺陷必直接读原文实锤再标 `UPSTREAM_BUG`**：确认漏逗号（`non-ascii-codepoints.html:73`）、笔误（`cursor-computed.html:52,54`）、漏断言字段（`post-patch.any.js:21-43`）或参考页文案不一致（`subgrid-item-with-margin-left-auto.html:25`），绝不为迎合错误用例破坏规范实现。
    - **先核 `BEFORE` 状态再入账**：批量更新 `test/stats.db` 前先打印原 `status`，并在发现大 diff 反常（如 `position-absolute-in-inline` `visible:false` 或 `table.cp`）时先跑前后基线对比确认零回归再提交。
  - **定时审计 #32 / 零阻塞验证与并行无冲突拆分固化规则（2026-12-20，Phase 2048–2056d，`11,268 / 11,801 = 95.48%`，`FAIL = 525` [真实非互斥 `456`]，`UPSTREAM_BUG = 8`，单日累计新增 **28 个全新 `100.0%` 满贯目录！**）**：
    - **严禁裸跑多文件 `WPT_FILES_LIST` 验收**：批量验证修改集合时必须套**逐文件 `timeout 12` 循环**，防止单个挂死/超慢用例（如 `task-3605`）静默卡死整批验收 30 分钟以上。
    - **零文件冲突双/三路代码批改（不争用构建）**：当 1 路子智能体独占 `bin_wpt_dbg` 执行 `fast_build.sh` 与实测时，其他并行子智能体按**严格 disjoint 文件集**仅做源码修改 + `cpc fix` + `cpc brief -n 8`（禁跑 `fast_build.sh`），待构建锁释放后一次性合批验证 10+ 文件改动（如 2056b/c/d 各在 1~2 分钟内过门禁）。
    - **汇报必与 `invoke_subagent` 同回合配对**：每次在屏幕输出「已派发子智能体」状态前必须核对本回合确实发出了 `invoke_subagent` 调用；定时审计时同步核查 `manage_task list` 与 `manage_subagents list`，杜绝空等或遗漏。
    - **高频根因模式沉淀**：① 根/`body` `overflow` 传播至视口（`painter.cp:9803`，连杀 8 个 `grid-as-flex-item-should-not-shrink-to-fit`）；② `promise_test` 的 `t.step_func` 必须 `try/catch` 回写 `FAIL`（`wpt_native_runner.cp:984`，防止断言抛错被吞成 `promise did not settle`）。
  - **定时审计 #33 / 无争用双路诊断配对与全量失败透出固化规则（2026-12-20，Phase 2057–2086，`11,322 / 11,801 = 95.94%`，`FAIL = 462` [真实非互斥 `393`]，`UPSTREAM_BUG = 17`，单日累计新增 **31 个全新 `100.0%` 满贯目录！**）**：
    - **`WPT_SHOW_FAILS` 截断时必切 `WPT_JSONL_OUT=/dev/stderr`**：`wpt_native_runner.cp` 会截断控制台打印的子测试失败数（如 `WebCryptoAPI/algorithm-discards-context.https.window.html` 仅打印 2 条隐藏第 3 条 `digest`）；诊断时用 `WPT_JSONL_OUT=/dev/stderr` 零落盘一次性拿全量失败子测试。
    - **零争用「1 写构建 + 1 冻结快照只读诊断」流水线**：当写子智能体独占 `bin_wpt_dbg` 执行 `fast_build.sh` 与验证时，另一路子智能体使用冻结快照 `temp/wpt_dbg_pNNNN` 只读排查下一批高 ROI 用例（如 `WebCryptoAPI` 同步 `closeChild`、`grid-item-content-baseline-001..004`、`css/css-lists/`），写手交卷即无缝接力下一轮修改，零空转零锁冲突。
    - **先聚类分层再动 `.wast` / 多失败文件**：类似 `wasm/core/elem.wast.js.html`（13 项），先按 CP 层（`externref` 拆箱/跨模块表链接）与 WAMR C 层（`(ref func)` 表校验）完成聚类，优先收割纯 CP 根因，严禁盲改底层运行时。
    - **先 `rg` 核对调用面再疑心近期补丁**：怀疑新补丁（如 P2084 `force` rAF drain）导致超时时，先 `rg` 核对唯一调用点与循环上界，几秒即可排除误判。
    - **按时清理旧快照**：每次打新快照 `temp/wpt_dbg_pNNNN` 并确保无只读子智能体引用后，删除过期快照，防止磁盘堆积。
  - **定时审计 #34 / 最小目录满贯收割与双路径路由核查固化规则（2026-12-20，Phase 2087–2111，3 小时净增 `+57 PASS` / `-58 FAIL` / **+13 个 `100.0%` 满贯目录！**，`11,379 / 11,801 = 96.42%`，`FAIL = 404` [真实非互斥 `335`]，`UPSTREAM_BUG = 18`，单日累计新增 **45 个全新 `100.0%` 满贯目录！**）**：
    - **Small-Dir Closure Map（`1 <= fails <= 10`）精准斩首**：定期从 `test/stats.db` 拉取剩 1–2 个失败的最小目录清单，按“单杀即满贯”节奏推进，本周期连续拿下 `/css/CSS2/bidi-text/`、`/WebCryptoAPI/encap_decap/`、`/css/CSS2/syntax/`、`/css/css-fonts/matching/`、`/html/rendering/bidi-rendering/`、`/html/semantics/the-button-element/command-and-commandfor/`、`/FileAPI/`、`/uievents/interface/`、`dynamic-import/microtasks/`、`customizable-combobox/`、`/fetch/api/`、`/svg/coordinate-systems/`、`/css/css-ruby/`、`/css/css-grid/implicit-grids/` 共 **14 个 `100.0%` 满贯目录**！
    - **活体 1 行 trace 取代静态盲猜**：遇到“静态代码看起来全对但结果仍错”的顽疾（如 `WebCryptoAPI/algorithm-discards-context`、`lh-rlh-on-root-001`、`typed_arithmetic_cycle`、`border-collapse-offset-002`），立刻加 1 行临时 stderr trace 实测抓真凶，修完即删，大幅压缩回合数与 Token 消耗。
    - **旧快照延迟清理铁律**：确认**无在途只读子智能体**引用 `temp/wpt_dbg_pNNNN` 后再删除，防止 sweep 中途 `ENOENT`（如 Wave 11）。
    - **原生 vs JS fallback 双路径路由必核**：测试驱动事件（`send_keys`、`pointerUp`、`hover`）同时存在原生 `window_tail_globals_impl.cp` 与 JS `wpt_native_runner.cp` 两条分支（如 `btn != 0` 走原生、`btn == 0` 走 JS `_syncRemovedTarget`），排查时必核实际命中分支。
    - **全量验证必带 `ulimit -s 65536 WPT_THREADS=1`**：避免 Debug 二进制在多线程下触发默认栈溢出 `SIGSEGV`。
  - **定时审计 #35 / 批量表模型清零、跨 Worker 零拷贝与 `zig-cache` 防护固化规则（2026-12-20，Phase 2112–2143，3 小时净增 `+47 PASS` / `-49 FAIL` / **+12 个 `100.0%` 满贯目录 `#46..#57`！**，`11,426 / 11,801 = 96.82%`，`FAIL = 355` [真实非互斥 `286`]，`UPSTREAM_BUG = 20`，单日累计新增 **57 个全新 `100.0%` 满贯目录！**）**：
    - **独立 `/dev/shm/zig_cache_tmp` 规避 `zig-cache` 段错误**：`temp/fast_build.sh` 已固化 `mkdir -p /dev/shm/zig_cache_tmp` 作为 `--cache-dir`，消除 `.cap/ws/.../zig-cache` 偶发 `SIGSEGV (exit 139)` 导致的编译中断重试。
    - **大集群分层爆破 + 通用规范收割（单日清空 `/css/CSS2/tables/` 全部 20/20 失败！）**：① `MinContent` 探测禁强置 `.PreWrap`（`087..092` `681/3186 -> 27/1848`）；② Blink/Gecko 通用 `monospace: 13px` 默认字号（严格限定无显式 `font-size` 且切换主字体为 `monospace`，`081..084` 直通 `0px`、`079/080/085/086/155/156` 暴降至 `4px`）；③ `+2e-2` 水平字形量化吸附覆盖 Taffy `1/64px` 累积漂移（6 连杀清零）；④ 复用既有 `table_row_group_kind = 4` 旁路通道传递 `display: inline-table`（零改外部 `cap:css` 库，封板 **dir #49**）。
    - **FNV-1a 短后缀必加 SplitMix64 finalizer**：仅末字节不同（如 `ua-prop-1` vs `ua-prop-2`）的 FNV-1a 哈希 `(h>>11)/2^53` 差值仅 `~1.8e-7 < 1e-4` 导致随机碰撞，叠加 SplitMix64 终结器彻底散列全 64 位。
    - **规范校验与序列化前置统一排障**：实现新 CSS 函数（如 `random()`）时，务必同步核查 `normalizeCssVal`（`css_style_decl_impl.cp` 提前返回）、`isValidCustomDeclValueEx`（引号外 `\` 转义）、以及 `normalizeCssSpecifiedValue` 派发顺序（置于 `transition-delay`/`font`/`grid*` 之前）。
    - **上游 `subsetTest` 分片边界缺陷与 `<meta name="timeout" content="long">` 规范核查**：`editing/include/tests.js:5605-5615` 在 `?1001-2000`/`?2001-last` 跨界处跳过 `document.execCommand()` 却仍跑 `after` 断言（标 `UPSTREAM_BUG #20`）；`wpt_native_runner.cp:12303` `is_long_timeout` 已由 `20s -> 30s`，直接解锁多段串行定时器测试（`exposedTo-defaults-cross-origin` `4/4 PASS`）。
    - **先证伪假设再改渲染/布局源码**：在 `backdrop-filter`（Python 数值验证 `3-pass box + mirrorIndex` 误差 `0.00`）与 `table-anonymous-objects-211`/`self-baseline-004` 中严格遵守零盲改原则，避免破坏已通过基线。
  - **定时审计 #36 / `editing/run/` 批量分片收割、`-ref.html` 反向排障与 `overlay`/`::backdrop` 零重写闭环固化规则（2026-12-21，Phase 2144–2199，3 小时净增 `+30 PASS` / `+17 UPSTREAM_BUG` / `-47 FAIL` / **+5 个 `100.0%` 满贯目录 `#58..#62`！**，`11,456 / 11,801 = 97.08%`，`FAIL = 308` [真实非互斥 `239`]，`UPSTREAM_BUG = 37`，单日累计新增 **62 个全新 `100.0%` 满贯目录！**）**：
    - **`-ref.html` 渲染路径优先证伪（`backdrop-filter-*` `6/6` 一战全清！）**：当 reftest 的像素算法已数值验证无误（如 `3-pass box + mirrorIndex` 误差 `0.00`）却仍有小 delta（`max_delta=28..40`）时，**第一时间核查 `-ref.html` 自身合成路径**（`painter.cp` `needs_offscreen` 缺失 `own_op < 1.0` 组隔离 + `has_scale` 越界子画布继承父 `origin` 截断负坐标镜像 copy + `filter_pad`/`pad` `128 -> 300`），避免误改 test 端规范数学。
    - **`editing/run/` 共享算子合批爆破（单周期收割 `17` 个分片 `UPSTREAM_BUG #21..#37` + `3` 完整 PASS！）**：按 `stats.db` 的 `subtests_total - subtests_passed` 升序逐批拉取最近满分分片，优先修共享核心算子（如 `performJustify` 2 行 `should_promote` + `tail_after_end` + `<br>`/复用 `next_sib`，单刀横扫 `justify{center,full,right}` 6 个分片！），每轮仅 **1 次** `fast_build.sh` 合批验证多个分片。
    - **严防 ASLR 指针地址进入确定性 CSS 哈希**：如 `cssom_cascade_impl.cp` 的 `ccEvalRandomItemFn` 曾直接哈希 `el.u.uint64` 堆地址导致非确定性抖动；所有 `random()`/`random-item()` 路径必须统一读取稳定 DOM `_nid` + SplitMix64 finalizer（`random-item-computed.html` 3/3 次 `37/37 PASS`）。
    - **上游 WAMR 2.4.3 互斥边界永久固化**：`WAMR_BUILD_MULTI_MEMORY=1` / `MEMORY64=1` / `EXCE_HANDLING=1` 均强制 `CLASSIC_INTERP`（与 `SIMD=1` 编译期互斥），严禁覆盖 `build-capsurf/`；全部 `69` 个 `WAMR_MUTEX` 归类为上游构建互斥，集中兵力清零真实可解项。
    - **无效/回退改动当轮必回滚 + 新特性必配回归检查**：每轮 `fast_build.sh` 验收后，未产生正向收益或触发回归（如 `window_css_rawmap_impl.cp` `defer_random` 影响 `random-in-if`、`forecolor` hunk 误回退 `996 -> 995`）的改动当轮立刻 `git checkout` 回滚，保证主干零污染与高信噪比。
    - **规范对齐先核对现有 `PASS` 用例与 `.idl`**：改动原型链或全局常数（如 `AbstractModuleSource`、`CanvasFontMetrics.Default`）前必须先 `rg` 搜全仓与已 `PASS` 用例，严禁为修 1 个测试引入跨用例规范冲突。
  - **2026-12-21 第 37 轮 3h 审计固化（`P2213–P2253a`：`11,467/11,801 = 97.17%` | `FAIL = 282` | `UPSTREAM_BUG = 52` | `REAL_ACTIONABLE = 213`，单周期 `+6 PASS` + `UPSTREAM_BUG #45..#52`！）**：
    - **零开销 `WPT_DEBUG_DIFF_ROWS=1` + RGBA + 240 列 ASCII 差异利器（`wpt_native_runner.cp:3876`）**：彻底告别 reftest 盲猜！上线首轮即 5 秒连破 `css/css-lists/` 全部 4 个 `counter-*` 用例（`counters-006` UTF-8 BOM `\xef\xbb\xbf`、`counter-set-001` `+3px` `eff_before_lh`、`counters-005` `+2px`、`counter-004` `+6px` `inline_single_text`），并将 `position-absolute-in-inline-005` LTR 容器 1 秒定位至 `0px`。
    - **`2s gdb` 抓栈定位指数级互递归 $O(2^D)$**：遇到极小分片（如 `forwarddelete?3001-3005`）即超时，禁止静态猜测，直接 `timeout -s INT 4s env WPT_THREADS=1 gdb -batch -ex run -ex 'bt 35'`；本轮当场捕获 `qjs_element_sync_attrs` 调 `"namespaceURI"` getter 触发 $O(2^D)$ 互递归（`element_ext_impl.cp:2255` 改 `"_namespaceURI"` 根治）。
    - **严禁在 `editing/` 热路径调用 `getComputedStyleProp`**：每次调用触发 8.2MB 完整 layout 重算（曾致 `insertparagraph` 与 `calc-size` 全部超时/OOM）；`ipIsFlexOrGridDisplay` / `itHasVisible*` 等必须只读内联 `style.display`，`resolveAllowSizeKeywords` 必须走轻量 `getRawComputedMapReadonly`。
    - **UTF-8 BOM 全入口剥离 + `LayoutRect` 显式保留 `visible`**：`Tokenizer.init`（`tokenizer.cp:204`）跳过 `\xef\xbb\xbf` 一举覆盖 test/ref/fragment 全路径；多行 IFC 重建 `LayoutRect{ ... }` 必须显式透传 `visible: lb.border_box.visible`（默认值 `false` 曾静默隐藏全部非空白文本）。
    - **共享算子复用与对称镜像爆破**：`underline` 清零 (`998/1000`, `#46`) 后镜像打通 `strikethrough` (`941 -> 997/1000`, `+56`, `#49`)；`pruneEmptyInlineSubtree` 跨分片通吃 `insertparagraph?4001-5000` (`995`, `#47`) + `inserttext?1001-2000` (`998`, `#48`) + `inserttext?2001-last` (`917 -> 996/1009`, `+79`)；`outdent?1001-2000` (`942 -> 998`, `#50`)、`formatblock?4001-5000` (`922 -> 995`, `#51`)、`insertparagraph?7001-last` (`93 -> 194/195`, `+101`, `#52`) 全线清零。
    - **临时探针必挂载 `env` 门控且结单回滚**：`WPT_DEBUG_TEXT=1` / `WPT_DEBUG_HIFC=1` 默认零开销，定位完毕当轮 `git checkout` 保持主干洁净。
  - **2026-12-21 第 38 轮 3h 审计固化（`P2262–P2303`：`11,531/11,801 = 97.71%` | `FAIL = 212` [非 wasm `162`, wasm `50`] | `UPSTREAM_BUG = 58` | 63 个 `100.0%` 满分目录，单周期 `+64 PASS` / `-70 FAIL`！）**：
    - **双库 `dlopen(RTLD_NOW_LOCAL)` 突破上游编译器/解释器互斥墙（单轮 `+47` 个全新 `wasm/` `PASS`、`10,378+` 子测全绿、`simd/` `58/58` 零回归！）**：保留静态 `build-capsurf/libiwasm.a`（`FAST_INTERP+SIMD`）不动，独立编译 `build-capsurf-classic/libiwasm.so`（`CLASSIC_INTERP+MULTI_MEMORY=1+MEMORY64=1+EXCE_HANDLING=1+GC=1`）并通过 `use_classic` 严格指针隔离懒加载，彻底打破 Audit #36 认定的 `WAMR_MUTEX` 僵局，**未来遇到互斥构建开关优先评估独立动态库懒加载方案**。
    - **逐文件批跑必先 `rm -f` 输出 jsonl**：循环跑单文件时若未提前清理 `/dev/shm/wpt_one.jsonl`，失败/崩掉的用例会复用上一次成功输出造成虚假 `PASS`；脚本必须每次先 `os.remove(out_jsonl)` 并检查退出码。
    - **`RC=134`/段错误 1 轮 `gdb` 抓栈直击根因**：对 `table_get64.wast.js.html` (`RC=134`) 直接 `gdb` 栈回溯 1 次即锁定 `gc_alloc_wo (rdi=NULL at 0x180)` <- `wasm_externref_obj_new` <- `wtgJsToWasmVal`，严禁无栈猜修。
    - **双轨 `NoBuild` 诊断/修改与单次合批 `fast_build.sh` 解耦**：旧快照仍被只读诊断子智能体引用时，另一路直接以 `NoBuild` 模式并行改源码 + 过 `cpc fix` + `cpc brief` 门禁，等双路收齐后统一 **1 次** `fast_build.sh` 合批验收，最大化吞吐并消除重复编译。
  - **2026-12-21 第 39 轮 3h 审计固化（`P2306–P2361`：`11,578/11,801 = 98.11%` | `FAIL = 165` | `UPSTREAM_BUG = 58` | 67 个 `100.0%` 满分目录，单周期 `+47 PASS` / `-47 FAIL` / `+4` 满分目录 `#64..#67`！）**：
    - **双引擎 Fast/Classic 同源导出/导入对称对齐**：任何跨模块共享资源（`Memory`、`Table`）必须同时覆盖 ① 导出方优先切 Classic（非 SIMD）；② 导入方预检到 Classic 资源时重载至 Classic；③ `WasmTableObjData`/`WasmMemoryData` 全字段记录 `use_classic`、`is_i64` 与真实二进制 limits；④ `wasm_rt.cp` 全量通过 `ClassicWasmVTable` 分派 `externref`/`anyref`/`i31`/`obj_is_*` 消除 ABI 混调。
    - **单点 WAMR 2.4.3 根因爆破杠杆率极高**：对 `WASMFuncObject.owner_module_inst` + `mark_module_has_exported_elem_ref`（一刀连斩 `multi-memory/linking0`、`linking3`、`wasm/core/linking`）、`bh_leb128.c` + `read_leb_uint64`（一刀三杀封板 `/wasm/core/memory64/`）、`WASM_OP_ARRAY_NEW_ELEM`/`INIT_DATA`/`INIT_ELEM`（三杀）以及 `relaxed-simd` 6 条 1 字节槽位重映射（封板 `/wasm/core/relaxed-simd/`），**改 C + 重编双库仅 ~5s，纯链接 `fast_build.sh` 仅 ~45s**，单轮 ROI 远超零散修边角。
    - **`gdb` + 单次临时 `fprintf` 秒杀 tcache/UAF**：遇到 `rsi = 0xXXXX`（`rax >> 12` 典型 glibc tcache safe-linking 指针）直接 `x/4i $rip` + 1 行临时 `fprintf` 跑动态 `libiwasm.so`（免重编主程序！），10 秒锁定真实释放源（`wasm_unload` / `aux_bytes`）。
    - **上游 `cp_agy` 回归零阻塞异步工单流水线**：遇到 `/data/dev/cp/lib/` 报错严禁修改上游源码，立即投递最小 repro 工单并同步切换 `NoBuild` 子智能体继续攒 `.cp` 修复；两张工单均在 < 2 分钟内结单恢复并完成 `ack` 闭环。
    - **放宽超时重跑防漏网大用例**：`20s` 批跑脚本曾误掩盖 `quirks/table-cell-width-calculation.html` (`15/15 PASS`, `108s`) 与 `dom/ranges/Range-mutations-dataChange.html` (`2,808/2,808 PASS`, `395s`)；定期对历史 `TIMEOUT` 用例以 `timeout 180+` 单跑回收真实 `PASS`。
    - **验证回退必当轮 `git checkout`**：如 `Batch2349b` `taffy_driver.cp` 使 `inline-block-list` 从 `10,211 -> 13,441px` 反弹，立刻回退保证主干零退化。

---

## Safe CP 零手工内存管理（RAII）铁律（`--strict-raii` / `CPC_STRICT_RAII=1`）

业务代码严禁把 CP 当 Zig 写！所有新增与重构的 `.cp` 源码必须满足新版 Release `cpc` 的 `--strict-raii` 硬门禁（`raw_alloc: 0, zig_unmanaged: 0`）：

1. **禁止 `unsafe {}` 之外的手工分配与释放（`E0230`）**：
   - 在 `unsafe { ... }` 之外，严禁调用 `Allocator.{alloc,dupe,dupeZ,free,create,destroy,realloc}`。
2. **禁止无析构裸容器（`E0231`）**：
   - 在 `unsafe { ... }` 之外，严禁直接使用 `std.ArrayListUnmanaged` / `std.ArrayList` / `std.StringHashMapUnmanaged` / `std.AutoHashMapUnmanaged`。
3. **强制使用 CP 原生 RAII 容器与作用域管理**：
   - `alloc.dupe(u8, s)` + `errdefer alloc.free(...)` -> 改为 `cap:col` 的 `OwnedStr.fromSlice(alloc, s)` 或 `OwnedBytes`（支持 `FailingAllocator` / `ArenaAllocator`，自带双重幂等 `~init()` 自动释放，零手写 `free`/`errdefer`）。
   - `std.ArrayListUnmanaged(T)` + 手写 `deinit(alloc)` -> 改为 `ManagedVec<T>.init(alloc)` 或 `CpVec<T>`。
   - 临时请求级缓冲 -> 使用 `@arena` 函数修饰器或自带 `~init()` / `~errinit()` 的 `struct`/`class`。
   - 极少数确需直接操作原始内存的底层模块 -> 显式隔离在 `unsafe { ... }` 内，并对外封装为带 `~init()` 的安全 RAII 类型。
4. **`defer` / `errdefer` 使用边界**：
   - 保留 `defer` / `errdefer` 仅用于安全业务逻辑收尾（如事务回滚、耗时统计、状态复位、锁释放等），不再用于手工内存 `free`/`deinit`。
5. **验收门禁**：
   - 所有重构文件须通过 `/data/dev/cp/cap/bin/cpc brief --strict-raii -n 8 <files...>`（确认 `raw_alloc: 0, zig_unmanaged: 0`）。
  - **2026-12-22 第 40 轮 3h 审计固化（`P2365–P2370` + Safe CP 全仓 RAII `272/272`：`PASS = 11,582/11,801 = 98.14%` | `FAIL = 161` | `UPSTREAM_BUG = 58` | 69 个 `100.0%` 满分目录，全仓 `--strict-raii` `272/272 PASS` `raw_alloc=0, zig_unmanaged=0`！）**：
    - **Code-section 精确指令扫描分流**：`window_tail_globals_impl.cp` 仅对含 legacy EH（`0x06..0x09/0x18/0x19`）且不含新 EH（`0x1f/0x0a`）的模块路由至 classic `libiwasm.so`，配合未捕获异常包装为 `WebAssembly.Exception`，一击收口 `/wasm/jsapi/exception/`（目录 `#69` `6/6 = 100.0%`）。
    - **`gdb -batch` 3 次采样秒杀性能超时**：对 `no-quirks.html` 与 `viewport-relative-lengths-scaled-viewport.html` 直接挂 `gdb -batch -ex "bt 16"` 采样，10 秒内 100% 锁定同一 `isHtmlElementJs -> localName -> tagName -> namespaceURI -> js_proxy_get` 级联热点（避免静态盲猜浪费时间）。
    - **上游 WPT 已知 hack 快速甄别**：实证 `editing/run/{multitest,fontsize,forecolor}.html` 均在启动时硬编码 `document.execCommand("styleWithCSS", false, "true")`，严禁为凑分篡改规范默认值 `styleWithCSS: false` / `defaultParagraphSeparator: "div"`。
    - **大规模 RAII 重构必须配全量 `fast_build.sh` + `gdb` + 正则自递归扫描**：
      1. 分波（每波 6~10 文件）双路并行迁移 `OwnedBytes` / `ManagedVec<T>` / `ManagedStringMap<V>` / `ManagedAutoMap<K, V>`，仅 11 波即完成 162 个文件 `272/272` 清零；
      2. 全仓扫描 `fn *Free*` / `*Destroy*` 自递归包装（本轮一次性拆除 6 处栈溢出炸弹：`wkfFreeSlice`、`axFreeBytes`、`ceFree`、`ceCFree`、`heFree`、`hfCFree`）；
      3. RAII 可选解包双释放已由 `cp_agy` 在工单 `task-capsurf-20261221-opt-unwrap-double-free` 根治（`extract_raii_move_source` 自动置 `__<src>_moved = true`）。





### Iteration-21 固化提效经验（2026-12-22 P2513–P2529）
- **双轨正交合批编译（`idlharness` + 文件清零并行）**：每批将 1 路 `idlharness` 子智能体与 1 路单文件清零子智能体绑定到严格正交的 `.cp` 文件集，两路过完 `--strict-raii` 后统一执行 **1 次** `fast_build.sh`（单次 ~48s），将重编次数减半，本周期连续达成 **7 文件清零**（`PASS=11,595 / FAIL=148`）与 **`+2,277` `idlharness` 子测试**（78 批连续正向）。
- **`document.write` iframe 模式检查优先查 `doc._reopenDoctype`**：遇到 `almost standards mode` / `quirks mode` 在 `document.write(doctype + html)` 的 iframe 中失效时，优先检查 `deUpdateCompatModeFromWrite`（`index_doc_ext_impl.cp`）与 `doc._reopenDoctype`，避免只看 `doc.doctype` 误判。
