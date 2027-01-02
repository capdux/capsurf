# CapSurf

**CapSurf** 是一款使用 **CP 编程语言** 原生编写、专为百万级 AI Agent 并发设计的超轻量无头浏览器引擎。

- **零 GC、编译期借用与排他安全**：配合 Safe CP 原生 RAII 容器与 Arena 批量管理，消除内存泄漏与悬垂引用。
- **核心引擎能力**：HTML5 解析、连续数组 Arena DOM 树、CSS3 选择器与级联（`cap:css` + `SelectorMap` 分桶索引）、盒模型 / Flex / Grid 布局（`cap:taffy`）、QuickJS-NG 运行时、现代 Chrome 136 兼容信号（`User-Agent`、`navigator.userAgentData`、`Sec-CH-UA*`、`Sec-Fetch-*`、`zstd`、高频 `Intl` 子集、`MediaSource.isTypeSupported`、轻量 WebGL1/2 探测）、无障碍语义树、2D 光栅化截图/Screencast 以及 CSIP v2 / CDP Multi-Tab 守护进程。

---

## WPT 兼容性成绩

| 套件 | 文件通过率 | 子测试通过率 |
| --- | ---: | ---: |
| **`wpt` 基线** | **`11,697 / 11,801 (99.12%)`** | **`1,687,446 / 1,688,737 (99.92%)`** |
| **`wpt-tier1` 扩展集** | **`1,921 / 1,939 (99.07%)`** | **`9,191 / 9,200 (99.90%)`** |

---

## 发布版本与选型

| 版本 | 产物路径 | `ReleaseSmall` 体积 | 适用场合 |
| --- | --- | ---: | --- |
| **标准版** | `bin/capsurf` | **18 MiB** | 完整 Web 兼容场景：WPT 全量兼容、OTF/GSUB 字体（`skrifa`/`read-fonts`）、富文本编辑器、WebAssembly、Canvas 2D、Print/PDF、Playwright / CDP 兼容服务、Live Takeover CSIP v2 |
| **极简守护版** | `bin/capsurf-lite` | **3.5 MiB** | 高密度常驻守护进程与百万级 AI Agent 并发：HTML5 + CSS3 + `cap:taffy` 布局 + 轻量 QuickJS DOM + HTTP/1.1 + 无障碍语义树 + PNG 截图与 CSIP v2 Multi-Tab |
| **原生 GPU 桌面壳** | `bin/capsurf-gui` | **3.4 MiB** | 基于 `@cap/ui` + `@cap/ui-host`（Vulkan 1.3，无 ICD 自动回退 `llvmpipe`）的多标签桌面浏览器与 `--app` 应用壳 |

---

## 快速构建

依赖 CP 工具链（`cpc_cp >= 1.0.0-selfhost`）与 Zig `0.17`：

```bash
# 标准版 ReleaseSmall 构建（推荐对外默认发布）
cap build -r -s
cap slim bin/capsurf

# 极简守护版构建
cap build --profile=lite -r -s
cap slim bin/capsurf-lite

# 原生 GPU 桌面壳构建
cap build --profile=gui -r -s
cap slim bin/capsurf-gui

# 性能压测可选 ReleaseFast（-f 为 --fast）
cap build -r -f

# WPT 调试增量构建
cap build -p wpt_dbg
```

---

## 快速上手

### 1. CLI 抓取 / 截图 / 脚本求值

```bash
./bin/capsurf fetch https://example.com --dump markdown
./bin/capsurf fetch https://example.com --dump screenshot -o out.png
./bin/capsurf fetch https://example.com --eval "document.title"
```

### 2. Multi-Tab 常驻守护进程

```bash
./bin/capsurf-lite --daemon --socket /tmp/capsurf.sock \
  --max-tabs 64 --tab-mem-mb 64 --tab-timeout-ms 30000
```

### 3. CDP / Playwright 扩展命令

- **`CapSurf.setDeviceProfile` / `Kitesurf.setDeviceProfile`**：按预设（`macos-m3` / `macos-m4` / `windows-intel` / `windows-nvidia` / `linux-desktop`）或自定义字段同步 `User-Agent`、`Sec-CH-UA-*`、`navigator`、`screen`、`locale`/`timezone` 到 Window、Worker 与 HTTP 请求头；支持可选安全与隐私开关（默认均关闭）：
  - `blockLoopbackProbes: true`：阻止远端页面探测 `127.0.0.1` / `localhost` / `[::1]` 本地端口
  - `canvasNoise: true` / `audioNoise: true` / `noiseSeed`: 确定性 Canvas 2D / AudioContext 隐私微扰
- **`CapSurf.setStorageState` / `Kitesurf.setStorageState`**：直接原子导入 Playwright `storageState`（cookies 与 origins `localStorage`）。
- **`Input.dispatchMouseEvent`**：支持可选 `"smooth": true` 与 `"steps"` 参数（默认 `false`），按三次 Bézier + Minimum-Jerk 生成平滑移动与分步滚轮轨迹。

---

## 已知边界

- **HTTP 协议栈**：主路径支持 HTTP/1.1 + `gzip`/`deflate`/`br`/`zstd`；HTTP/2（ALPN `h2`）正在分阶段接入中。
- **WebGL / WebGPU**：当前提供轻量 `WebGLRenderingContext` / `WebGL2RenderingContext` 上下文探测与常用参数查询（含 `WEBGL_debug_renderer_info` 联动 `DeviceProfile`），不包含完整 3D 光栅渲染管线。
- **国际化（`Intl`）**：内置面向常见现代前端的高频实用子集（`DateTimeFormat`、`NumberFormat`、`RelativeTimeFormat`、`PluralRules`、`ListFormat`、`Segmenter`、`Locale`、`DisplayNames`、`Collator`），不含 10–30 MB 全量 CLDR 数据。
- **媒体解码**：支持 `MediaSource.isTypeSupported` 与 `<audio>`/`<video>` 状态及事件生命周期，不含真实硬件音视频帧解码器。

---

## 许可证与安全

- 本项目遵循 [Apache License 2.0](LICENSE)。
- 第三方组件声明见 [NOTICE](NOTICE)。
- 安全报告与生产部署加固建议见 [SECURITY.md](SECURITY.md)。
