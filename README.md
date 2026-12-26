# CapSurf

**CapSurf** 是一款使用 **CP 编程语言** 原生编写、专为百万级 AI Agent 并发设计的超轻量无头浏览器引擎。

- **零 GC、编译期借用与排他安全**：配合 Safe CP 原生 RAII 容器与 Arena 批量管理。
- **核心引擎能力**：HTML5 解析、连续数组 Arena DOM 树、CSS3 选择器与级联（`cap:css`）、盒模型/Flex/Grid 布局（`cap:taffy`）、QuickJS 运行时、无障碍语义树、2D 光栅化截图/Screencast 以及 CSIP v2 / CDP Multi-Tab 守护进程。

---

## 发布版本与选型（`~/.cap/bin/`）

发布产物默认安装至 `~/.cap/bin/`，运行时共享库（`libcap_stdlib_sqlite3.so`、`libcap_stdlib_z.so`）安装至 `~/.cap/lib/`（通过 `$ORIGIN/../lib` 自动加载）。

| 版本 | 路径 | 体积 | 空闲 RSS | 适用场合 |
|---|---|---:|---:|---|
| **标准版** | `~/.cap/bin/capsurf` | **16.71 MiB**（`17,523,616 B`，`.tdata` 零拷贝瘦身 `-1.48 MiB`） | **5.55 MiB**（`5,688 KB`） | 完整 Web 兼容场景：WPT 全量兼容（`11,696 / 11,801` PASS、`FAIL = 0`）、OTF/GSUB 字体（`skrifa`/`read-fonts`）、富文本编辑器、WebAssembly、旧式 CJK 编码、Canvas 2D、Print/PDF、Live Takeover CSIP v2 |
| **极简守护版** | `~/.cap/bin/capsurf-lite` | **3.39 MiB**（`3,551,888 B`，原生 `--profile=lite` 零补丁，较原 `26.99 MB` **`-86.8%`**，较标准版 **`-81.4%`**） | **2.38 MiB**（`2,436 KB`） | CapFlow / CapDux 高密度常驻守护进程、百万级 AI Agent 并发（Browser Use）、实时人工接管截图流、网页抓取 / 语义树提取 / 表单点击 / 轻量脚本求值 |

### `capsurf-lite` 独立轻入口（`src/main_lite.cp`）与取舍清单

`capsurf-lite` 通过 `cap.json` 的 `profiles.lite.entry = "src/main_lite.cp"` 与 `@build_profile=lite` 原生构建（零脚本补丁），彻底断开 `src/js/impl/*` 与 `src/cdp/*` 依赖链（编译模块数 `971 -> 568`）：

- **保留（Agent 核心路径）**：
  - HTML5 解析（`html5ever`）与 Zero-GC Arena DOM
  - CSS3 选择器与级联（`cap:css`）+ `cap:taffy` 2D 布局
  - 轻量 QuickJS DOM 绑定（`src/js/dom_binding_lite.cp`：`querySelector`/`All`、`getElementById`、`title`/`body`/`documentElement`、`textContent`/`innerHTML`、`getAttribute`/`setAttribute`、`getBoundingClientRect()`、`console.log`）
  - 轻量 HTTP/1.1 + gzip/deflate + `data:` + HTTPS 加载器（`src/net/http_simple.cp`）
  - 无障碍语义树（`PageSnapshot` 4 种格式）与 `PageAct` 交互（`click_xy`/`type_text`/`press_key`/`scroll` 等）
  - `painter` PNG 光栅化截图 / Live Takeover 实时画面流与会话状态导出/恢复
  - CSIP v2 Multi-Tab 守护进程（`--daemon`）与独立 Agent CLI（`fetch --dump/--screenshot/--eval`）
- **舍弃（非 Agent 核心路径）**：
  - `src/js/impl/*` 全量 WebIDL/WPT 扩展绑定（富文本 `editing/*`、`animations/*`、`canvas2d/*`、`css_typed_om`、`cssom_norm/*`、`wtg/*`、Workers/IDB/Fetch 全量 Shim）
  - `src/cdp/*` CDP JSON-RPC 服务与大表格
  - `wasm_rt` + `libiwasm.a`（WebAssembly）、`cjk_tables`（旧式 CJK 编码查表，保留 UTF-8/UTF-16/Latin1）、`skrifa`/`read-fonts` OTF 字体光栅化、`render/pdf.cp`（PDF 导出）

---

## 快速构建

- **WPT 调试构建**：`bash temp/fast_build.sh`
- **标准版发布（ReleaseSmall + strip）**：`/root/.cap/bin/cap build -s -o bin/capsurf-release`（安装至 `~/.cap/bin/capsurf`）。
- **极简版发布（原生 `--profile=lite` 零补丁）**：`/root/.cap/bin/cap build --profile=lite -s -o bin/capsurf-lite-release`（安装至 `~/.cap/bin/capsurf-lite`）。
