# CapSurf

**CapSurf** 是一款使用 **CP 编程语言** 原生编写、专为百万级 AI Agent 并发设计的超轻量无头浏览器引擎。

- **零 GC、编译期借用与排他安全**：配合 Safe CP 原生 RAII 容器与 Arena 批量管理。
- **核心引擎能力**：HTML5 解析、连续数组 Arena DOM 树、CSS3 选择器与级联（`cap:css`）、盒模型/Flex/Grid 布局（`cap:taffy`）、QuickJS 运行时、无障碍语义树、2D 光栅化截图/Screencast 以及 CSIP v2 / CDP Multi-Tab 守护进程。

---

## 发布版本与选型（`~/.cap/bin/`）

发布产物默认安装至 `~/.cap/bin/`，运行时共享库（`libcap_stdlib_sqlite3.so`、`libcap_stdlib_z.so`）安装至 `~/.cap/lib/`（通过 `$ORIGIN/../lib` 自动加载）。

| 版本 | 路径 | 体积 | 适用场合 |
|---|---|---:|---|
| **标准版** | `~/.cap/bin/capsurf` | **17.28 MB** | 完整 Web 兼容场景：WPT 测试、富文本编辑器、WebAssembly、旧式日韩繁体编码站点、Canvas 图表、PDF 导出 |
| **极简守护版** | `~/.cap/bin/capsurf-lite` | **11.99 MB**（`temp/build_capsurf_lite.sh`，较原 `26.99 MB` **`-55.6%`**，较标准版 **`-5.28 MB / -30.6%`**） | CapFlow / CapDux 高密度常驻守护进程、百万级 AI Agent 并发（Browser Use）、网页抓取 / 语义树提取 / 表单点击 / 普通网页截图预览 |

### `capsurf-lite` 取舍清单

- **保留（Agent 核心路径）**：
  - HTML5 解析
  - Zero-GC Arena DOM
  - CSS3 选择器与级联（`cap:css`）
  - `cap:taffy` 2D 布局
  - 基础 QuickJS
  - 无障碍语义树（`PageSnapshot` 4 种格式）
  - `painter.cp` 光栅化截图 / Screencast（供 CapDux 远程查看）
  - HTTP / CSIP v2 / CDP Multi-Tab 守护进程
- **舍弃（非 Agent 核心路径）**：
  - `editing_modelcontext_impl`（富文本 `execCommand` 编辑）
  - `wasm_rt` + `libiwasm.a` + WASM JS 胶水（WebAssembly）
  - `cjk_tables`（GB18030 / Shift_JIS / Big5 / EUC-KR 旧编码查表；保留 UTF-8 / UTF-16 / Latin1）
  - `animations_css_impl`（CSS / WAAPI 动画插值）
  - `canvas2d_impl`（Canvas 2D 绘图 API）
  - `css_typed_om_impl`（CSS Typed OM）
  - `render/pdf.cp`（PDF 导出）

---

## 快速构建

- **WPT 调试构建**：`bash temp/fast_build.sh`
- **标准版发布（ReleaseSmall + strip）**：通过 `cap build -s` 转译至 `.cap/ws/bin_daemon_small_capsurf_daemon/zig/` 后以 `zig build-exe -OReleaseSmall -fno-unwind-tables --no-eh-frame-hdr -ffunction-sections -fdata-sections --gc-sections -fstrip` 链接（含 `-lqjs -liwasm`）。
- **极简版构建**：`bash temp/build_capsurf_lite.sh`（输出 `/dev/shm/capsurf_lite`，不修改标准版工作目录）。
