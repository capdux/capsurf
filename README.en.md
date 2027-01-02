# CapSurf

**CapSurf** is an ultra-lightweight native headless browser engine written in the **CP programming language**, engineered for million-agent concurrency.

- **Zero GC with compile-time borrow & exclusivity safety**: Powered by Safe CP RAII containers and arena-backed memory management to eliminate leaks and dangling references.
- **Core engine capabilities**: HTML5 parsing, contiguous arena DOM tree, CSS3 selectors & cascade (`cap:css` + `SelectorMap` bucketed indexing), Box / Flex / Grid layout (`cap:taffy`), QuickJS-NG runtime, modern Chrome 136 compatibility signals (`User-Agent`, `navigator.userAgentData`, `Sec-CH-UA*`, `Sec-Fetch-*`, `zstd`, high-frequency `Intl` subset, `MediaSource.isTypeSupported`, lightweight WebGL1/2 probing), accessibility semantic tree, 2D raster screenshots / screencast, and a CSIP v2 / CDP multi-tab daemon.

---

## WPT Compatibility

| Suite | File Pass Rate | Subtest Pass Rate |
| --- | ---: | ---: |
| **`wpt` baseline** | **`11,697 / 11,801 (99.12%)`** | **`1,687,446 / 1,688,737 (99.92%)`** |
| **`wpt-tier1` extended** | **`1,921 / 1,939 (99.07%)`** | **`9,191 / 9,200 (99.90%)`** |

---

## Release Editions

| Edition | Binary Path | `ReleaseSmall` Size | Best For |
| --- | --- | ---: | --- |
| **Standard** | `bin/capsurf` | **18 MiB** | Full Web compatibility: WPT coverage, OTF/GSUB fonts (`skrifa`/`read-fonts`), rich text editing, WebAssembly, Canvas 2D, Print/PDF, Playwright / CDP server, Live Takeover CSIP v2 |
| **Lite Daemon** | `bin/capsurf-lite` | **3.5 MiB** | High-density daemons & million-agent fleets: HTML5 + CSS3 + `cap:taffy` layout + lightweight QuickJS DOM + HTTP/1.1 + accessibility semantic tree + PNG screenshots & CSIP v2 multi-tab |
| **Native GPU Shell** | `bin/capsurf-gui` | **3.4 MiB** | Multi-tab desktop browser & `--app` shell built on `@cap/ui` + `@cap/ui-host` (Vulkan 1.3 with automatic `llvmpipe` fallback when no ICD is present) |

---

## Quick Build

Requires the CP toolchain (`cpc_cp >= 1.0.0-selfhost`) and Zig `0.17`:

```bash
# Standard ReleaseSmall build (recommended default release)
cap build -r -s
cap slim bin/capsurf

# Lite daemon build
cap build --profile=lite -r -s
cap slim bin/capsurf-lite

# Native GPU desktop shell build
cap build --profile=gui -r -s
cap slim bin/capsurf-gui

# Optional ReleaseFast build for benchmarking (-f = --fast)
cap build -r -f

# Incremental WPT debug build
cap build -p wpt_dbg
```

---

## Quick Start

### 1. CLI Fetch, Screenshot & Eval

```bash
./bin/capsurf fetch https://example.com --dump markdown
./bin/capsurf fetch https://example.com --dump screenshot -o out.png
./bin/capsurf fetch https://example.com --eval "document.title"
```

See [examples/cli_quickstart.sh](examples/cli_quickstart.sh) for a runnable walkthrough.

### 2. Multi-Tab Daemon

```bash
./bin/capsurf-lite --daemon --socket /tmp/capsurf.sock \
  --max-tabs 64 --tab-mem-mb 64 --tab-timeout-ms 30000
```

### 3. CDP / Playwright Extension Commands

See [examples/playwright_connect.mjs](examples/playwright_connect.mjs) for an end-to-end Playwright `connectOverCDP` example.

- **`CapSurf.setDeviceProfile` / `Kitesurf.setDeviceProfile`**: Synchronizes `User-Agent`, `Sec-CH-UA-*`, `navigator`, `screen`, and `locale`/`timezone` across Window, Worker, and HTTP headers from a preset (`macos-m3` / `macos-m4` / `windows-intel` / `windows-nvidia` / `linux-desktop`) or explicit overrides. Optional privacy/security flags (all default to `false`):
  - `blockLoopbackProbes: true`: Blocks remote pages from probing `127.0.0.1`, `localhost`, or `[::1]` local ports.
  - `canvasNoise: true` / `audioNoise: true` / `noiseSeed`: Deterministic Canvas 2D / AudioContext privacy perturbation.
- **`CapSurf.setStorageState` / `Kitesurf.setStorageState`**: Atomically imports Playwright `storageState` (cookies and per-origin `localStorage`).
- **`Input.dispatchMouseEvent`**: Supports optional `"smooth": true` and `"steps"` parameters (default `false`) to generate cubic Bézier + Minimum-Jerk mouse moves and stepped wheel trajectories.

---

## Known Boundaries

- **HTTP stack**: Primary path supports HTTP/1.1 with `gzip`/`deflate`/`br`/`zstd`; HTTP/2 (ALPN `h2`) is being phased in.
- **WebGL / WebGPU**: Provides lightweight `WebGLRenderingContext` / `WebGL2RenderingContext` probing and common parameter queries (including `WEBGL_debug_renderer_info` aligned with `DeviceProfile`), without a full 3D rasterization pipeline.
- **Internationalization (`Intl`)**: Ships a practical high-frequency subset (`DateTimeFormat`, `NumberFormat`, `RelativeTimeFormat`, `PluralRules`, `ListFormat`, `Segmenter`, `Locale`, `DisplayNames`, `Collator`) without bundling 10–30 MB of full CLDR data.
- **Media decoding**: Supports `MediaSource.isTypeSupported` and `<audio>`/`<video>` state/event lifecycles, without hardware audio/video frame decoders.

---

## License & Security

- Licensed under the [Apache License 2.0](LICENSE).
- Third-party notices are listed in [NOTICE](NOTICE).
- Security reporting and production hardening guidance are available in [SECURITY.md](SECURITY.md).
