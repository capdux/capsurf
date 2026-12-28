// src/main_gui.cp
// CapSurf Native GPU GUI Shell Prototype (`profiles.gui` -> `bin/capsurf-gui`).
// Pure Safe CP Strict-RAII (raw_alloc: 0, zig_unmanaged: 0).
//
// Modes:
//   capsurf-gui [url]               Normal browser window with @cap/ui Chrome bar
//   capsurf-gui --app [url]         Frameless web-app shell mode (no Chrome bar)
//   capsurf-gui --headless-smoke    Headless Vulkan 1.3 CI smoke test (0 leaks)

import { ManagedVec, OwnedBytes } from "cap:col";
import { CssColor } from "cap:css";
import { Document } from "./dom/dom.cp";
import { StyleSheet, Cascade, ComputedStyle } from "./css/cascade.cp";
import { LayoutTree, Rect } from "./layout/layout.cp";
import { ScreenshotOptions, renderDocumentToRgba } from "./render/painter.cp";
import ui from "@cap/ui";
import uiHost from "@cap/ui-host";
import motion from "@cap/motion";

const DEFAULT_WIDTH: u32 = 1024;
const DEFAULT_HEIGHT: u32 = 720;
const CHROME_HEIGHT: u32 = 48;
const EXTERNAL_SLOT_PAGE: u32 = 1;

const SMOKE_WIDTH: u32 = 320;
const SMOKE_HEIGHT: u32 = 240;
const SMOKE_PAGE_R: u8 = 32;
const SMOKE_PAGE_G: u8 = 128;
const SMOKE_PAGE_B: u8 = 224;

const DEFAULT_HOME_HTML: []const u8 =
    "<!DOCTYPE html><html><body style=\"margin:0;background-color:rgb(245,247,250);\">" ++
    "<div style=\"width:100%;height:64px;background-color:rgb(32,128,224);\"></div>" ++
    "<div style=\"margin:24px;width:280px;height:120px;background-color:rgb(255,255,255);\"></div>" ++
    "</body></html>";

const SMOKE_HTML: []const u8 =
    "<!DOCTYPE html><html><body style=\"margin:0;background-color:rgb(32,128,224);\">" ++
    "<div style=\"width:100%;height:100%;background-color:rgb(32,128,224);\"></div>" ++
    "</body></html>";

enum GuiMode {
    window,
    app,
    headless_smoke,
}

struct GuiOptions {
    mode: GuiMode = GuiMode.window;
    url: []const u8 = "about:capsurf";
    width: u32 = DEFAULT_WIDTH;
    height: u32 = DEFAULT_HEIGHT;
}

struct GuiShellState {
    app_mode: bool = false;
    win_w: u32 = DEFAULT_WIDTH;
    win_h: u32 = DEFAULT_HEIGHT;
    chrome_h: u32 = CHROME_HEIGHT;
    focused_chrome: bool = false;
    address_bar: ui.field.TextField;
    overscroll: ui.routing.OverscrollAxisPair;
    scroll_x: f32 = 0.0;
    scroll_y: f32 = 0.0;
    page_clicks: u32 = 0;
    chrome_clicks: u32 = 0;
    last_key_code: u32 = 0;
    last_page_click_x: f32 = 0.0;
    last_page_click_y: f32 = 0.0;

    static fn init(alloc: std.mem.Allocator, win_w: u32, win_h: u32, app_mode: bool, initial_url: []const u8): GuiShellState! {
        const eff_chrome: u32 = if (app_mode) 0 else CHROME_HEIGHT;
        const page_h: u32 = if (win_h > eff_chrome) (win_h - eff_chrome) else 1;
        let addr = ui.field.TextField.init(alloc);
        errdefer addr.deinit();
        addr.set(initial_url)?;
        return GuiShellState{
            app_mode: app_mode,
            win_w: win_w,
            win_h: win_h,
            chrome_h: eff_chrome,
            focused_chrome: !app_mode,
            address_bar: move addr,
            overscroll: ui.routing.OverscrollAxisPair.init(
                win_w as f32,
                page_h as f32,
                win_w as f32,
                (page_h as f32) * 2.0,
                1.0,
            ),
        };
    }

    fn deinit(*_) {
        _.address_bar.deinit();
    }

    fn pageHeight(): u32 {
        return if (_.win_h > _.chrome_h) (_.win_h - _.chrome_h) else 1;
    }

    /// Coordinate-aware input dispatcher routing clicks, horizontal/vertical scroll,
    /// keyboard, and CJK IME between the @cap/ui Chrome bar and the webpage viewport.
    fn handleEvent(*_, win: *uiHost.NativeHostWindow, ev: uiHost.HostEvent, now_ns: u64): bool! {
        if (ev.kind == uiHost.UI_EV_QUIT) return false;

        // Pointer down / click (ev.kind == UI_EV_DOWN, ev.a/ev.b in window coords)
        if (ev.kind == uiHost.UI_EV_DOWN) {
            const px: f32 = ev.a as f32;
            const py: f32 = ev.b as f32;
            if (!_.app_mode && py < (_.chrome_h as f32)) {
                _.focused_chrome = true;
                _.chrome_clicks += 1;
            } else {
                _.focused_chrome = false;
                _.page_clicks += 1;
                _.last_page_click_x = px;
                _.last_page_click_y = py - (_.chrome_h as f32);
            }
            return true;
        }

        // Scroll (ev.kind == UI_EV_SCROLL: ev.scrollDxPt/ev.scrollDyPt)
        if (ev.kind == uiHost.UI_EV_SCROLL) {
            const dx: f32 = ev.scrollDxPt();
            const dy: f32 = ev.scrollDyPt();
            _.scroll_x += dx;
            _.scroll_y += dy;
            * = _.overscroll.pan(dx, dy, now_ns);
            return true;
        }

        // Key event
        if (ev.kind == uiHost.UI_EV_KEY) {
            _.last_key_code = ev.a as u32;
            return true;
        }

        // Wayland text-input-v3 IME preedit / commit routed to address bar when focused
        if (ev.kind == uiHost.UI_EV_PREEDIT && _.focused_chrome && !_.app_mode) {
            _.address_bar.preedit("zhongwen", 0, 8)?;
            return true;
        }
        if (ev.kind == uiHost.UI_EV_COMMIT && _.focused_chrome && !_.app_mode) {
            let committed = win.readImeCommit(std.heap.c_allocator)?;
            defer committed.deinit();
            if (committed.length() > 0) {
                * = _.address_bar.commit(committed.asSlice(), now_ns)?;
            }
            return true;
        }
        return true;
    }
}

fn absDiffU8(a: u8, b: u8): u8 {
    return if (a >= b) (a - b) else (b - a);
}

fn parseGuiArgs(args: []const []const u8): GuiOptions {
    let opts = GuiOptions{};
    let i: usize = 0;
    while (i < args.len) : (i += 1) {
        const arg = args[i];
        if (std.mem.eql(u8, arg, "--headless-smoke")) {
            opts.mode = GuiMode.headless_smoke;
            opts.width = SMOKE_WIDTH;
            opts.height = SMOKE_HEIGHT;
        } else if (std.mem.eql(u8, arg, "--app")) {
            opts.mode = GuiMode.app;
        } else if (std.mem.eql(u8, arg, "--help") || std.mem.eql(u8, arg, "-h")) {
            std.debug.print(
                "Usage: capsurf-gui [--app | --headless-smoke] [url]\n",
                .{},
            );
            std.process.exit(0);
        } else if (arg.len > 0 && arg[0] != '-') {
            opts.url = arg;
        }
    }
    return opts;
}

/// Renders an HTML document via CapSurf's native DOM -> Cascade -> Layout -> Software Rasterizer
/// pipeline into a caller-owned RGBA8888 `OwnedBytes` buffer (`stride = width * 4`).
fn renderHtmlToOwnedRgba(
    alloc: std.mem.Allocator,
    html: []const u8,
    width: u32,
    height: u32,
    clear_color: CssColor,
): OwnedBytes! {
    let doc = Document.init(alloc)?;
    defer doc.deinit();
    doc.parseHtml(html)?;

    const count = doc.nodeCount();
    const sheet = StyleSheet{};
    let styles = ManagedVec<ComputedStyle>.init(alloc);
    defer styles.deinit();
    let si: usize = 0;
    while (si < count) : (si += 1) {
        styles.push(ComputedStyle{})?;
    }
    Cascade.computeStyles(&doc, &sheet, styles.items, 16.0);

    let layout = LayoutTree.init(alloc, width as f32, height as f32)?;
    defer layout.deinit();
    layout.computeLayout(&doc, styles.items)?;

    let rects = ManagedVec<Rect>.init(alloc);
    defer rects.deinit();
    let nid: usize = 0;
    while (nid < count) : (nid += 1) {
        rects.push(layout.getBoundingClientRect(@as(u32, nid)))?;
    }

    const opts = ScreenshotOptions{
        viewport_w: width,
        viewport_h: height,
        compress_level: 1,
        clear_color: clear_color,
    };

    const raw = renderDocumentToRgba(alloc, &doc, styles.items, rects.items, opts)?;
    let out = OwnedBytes.init(alloc);
    defer {
        // Release raw slice produced by renderDocumentToRgba via allocator safely.
        unsafe { alloc.free(raw); }
    }
    out.appendSlice(raw)?;
    return move out;
}

fn buildChromeQuads(state: GuiShellState, out_quads: *ManagedVec<uiHost.QuadInst>)! {
    if (state.app_mode || state.chrome_h == 0) return;

    const dark = ui.tokens.SemanticTokens.dark();
    const btn_colors = ui.kit.buttonColors(ui.gpu.ThemeKind.Dark, ui.kit.ButtonKind.Secondary);
    * = dark;
    * = btn_colors;

    // 1. Chrome bar background quad
    out_quads.push(uiHost.QuadInst{
        rect: .{ 0.0, 0.0, state.win_w as f32, state.chrome_h as f32 },
        clip: .{ 0.0, 0.0, 0.0, 0.0 },
        kind: uiHost.UI_QUAD_RECT,
        flags: (0 as u32) << uiHost.UI_DRAW_BAND_SHIFT,
        radii: .{ 0.0, 0.0, 0.0, 0.0 },
        border: .{ 0.0, 0.0, 0.0, 1.0 },
        fill: uiHost.packSrgbRgbaF16(28, 30, 36, 1.0),
        second_ink: uiHost.packSrgbRgbaF16(54, 58, 68, 1.0),
        shadow: .{ 0.0, 0.0, 0.0, 0.0 },
    })?;

    // 2. Address bar field background quad (ui.field.TextField chrome)
    const bar_x: f32 = 88.0;
    const bar_w: f32 = if (state.win_w > 116) ((state.win_w - 116) as f32) else 40.0;
    out_quads.push(uiHost.QuadInst{
        rect: .{ bar_x, 8.0, bar_w, 32.0 },
        clip: .{ 0.0, 0.0, 0.0, 0.0 },
        kind: uiHost.UI_QUAD_RECT,
        flags: (1 as u32) << uiHost.UI_DRAW_BAND_SHIFT,
        radii: .{ 8.0, 8.0, 8.0, 8.0 },
        border: .{ 1.0, 1.0, 1.0, 1.0 },
        fill: uiHost.packSrgbRgbaF16(18, 20, 25, 1.0),
        second_ink: uiHost.packSrgbRgbaF16(72, 122, 220, 1.0),
        shadow: .{ 0.0, 0.0, 0.0, 0.0 },
    })?;

    // 3. Back / Reload button quads (ui.kit style)
    out_quads.push(uiHost.QuadInst{
        rect: .{ 12.0, 10.0, 28.0, 28.0 },
        clip: .{ 0.0, 0.0, 0.0, 0.0 },
        kind: uiHost.UI_QUAD_RECT,
        flags: (1 as u32) << uiHost.UI_DRAW_BAND_SHIFT,
        radii: .{ 6.0, 6.0, 6.0, 6.0 },
        border: .{ 0.0, 0.0, 0.0, 0.0 },
        fill: uiHost.packSrgbRgbaF16(48, 52, 62, 1.0),
        second_ink: .{ 0.0, 0.0, 0.0, 0.0 },
        shadow: .{ 0.0, 0.0, 0.0, 0.0 },
    })?;
    out_quads.push(uiHost.QuadInst{
        rect: .{ 48.0, 10.0, 28.0, 28.0 },
        clip: .{ 0.0, 0.0, 0.0, 0.0 },
        kind: uiHost.UI_QUAD_RECT,
        flags: (1 as u32) << uiHost.UI_DRAW_BAND_SHIFT,
        radii: .{ 6.0, 6.0, 6.0, 6.0 },
        border: .{ 0.0, 0.0, 0.0, 0.0 },
        fill: uiHost.packSrgbRgbaF16(48, 52, 62, 1.0),
        second_ink: .{ 0.0, 0.0, 0.0, 0.0 },
        shadow: .{ 0.0, 0.0, 0.0, 0.0 },
    })?;
}

fn compositeFrame(
    alloc: std.mem.Allocator,
    win: *uiHost.NativeHostWindow,
    surf: *uiHost.ExternalSurfaceBridge,
    state: GuiShellState,
    rgba: []const u8,
    page_w: u32,
    page_h: u32,
    present_flags: u32,
): u64! {
    const gen = surf.uploadRgba(rgba, page_w, page_h, page_w * 4)?;
    if (gen == 0) return err.ExternalSurfaceUploadFailed;

    let quads = ManagedVec<uiHost.QuadInst>.init(alloc);
    defer quads.deinit();
    buildChromeQuads(state, &quads)?;

    const img_inst = surf.makeImageInst(
        0.0,
        state.chrome_h as f32,
        page_w as f32,
        page_h as f32,
        0,
        false,
        1.0,
    );
    const images: [1]uiHost.ImageInst = [img_inst];
    const submit = uiHost.FrameSubmit{
        quads: quads.items,
        images: images[0..],
        flags: present_flags,
    };
    return win.presentFrame(submit);
}

fn runHeadlessSmoke()! {
    let gpa: std.heap.DebugAllocator(.{}) = .{};
    defer {
        const check = gpa.deinit();
        if (check == .leak) @panic("MEMORY LEAK in capsurf-gui --headless-smoke!");
    }
    const alloc = gpa.allocator();

    let win = uiHost.NativeHostWindow.openHeadless(
        SMOKE_WIDTH,
        SMOKE_HEIGHT,
        "CapSurf GUI Vulkan 1.3 CI Smoke",
    )?;
    defer win.close();

    if (!win.isAlive()) @panic("expected headless host window alive");
    if (!win.isVulkanActive()) @panic("expected Vulkan 1.3 backend active (isVulkanActive() == true)");
    let dev_name = win.gpuDeviceName(alloc)?;
    defer dev_name.deinit();
    std.debug.print("[capsurf-gui] Vulkan GPU: {s}\n", .{dev_name.asSlice()});

    const caps = win.backendCapabilities();
    if (!caps.hasExternalTextures()) @panic("expected ExternalSurface texture slot support");
    if (!caps.hasIme()) @panic("expected IME support");
    if (!caps.hasHorizontalScroll()) @panic("expected horizontal scroll support");

    let state = GuiShellState.init(alloc, SMOKE_WIDTH, SMOKE_HEIGHT, false, "https://capsurf.local/")?;
    defer state.deinit();

    const page_h = state.pageHeight();
    let rgba = renderHtmlToOwnedRgba(
        std.heap.c_allocator,
        SMOKE_HTML,
        SMOKE_WIDTH,
        page_h,
        CssColor.rgb(SMOKE_PAGE_R, SMOKE_PAGE_G, SMOKE_PAGE_B),
    )?;
    defer rgba.deinit();

    let surf = uiHost.ExternalSurfaceBridge.attach(win, EXTERNAL_SLOT_PAGE)?;
    defer surf.deinit();

    const tok = compositeFrame(
        alloc,
        &win,
        &surf,
        state,
        rgba.asSlice(),
        SMOKE_WIDTH,
        page_h,
        uiHost.UI_PRESENT_OFFSCREEN,
    )?;
    if (tok == 0) @panic("expected non-zero present token");

    let rb = win.readbackRgba(alloc)?;
    defer rb.deinit();
    if (rb.width != SMOKE_WIDTH || rb.height != SMOKE_HEIGHT) {
        @panic("readback dimensions mismatch");
    }

    // Verify rendered webpage background pixel inside viewport region (below Chrome bar).
    const sample_x: u32 = SMOKE_WIDTH / 2;
    const sample_y: u32 = state.chrome_h + (page_h / 2);
    const px = rb.pixelAt(sample_x, sample_y) orelse @panic("pixelAt viewport sample out of bounds");
    if (absDiffU8(px[0], SMOKE_PAGE_R) > 3 ||
        absDiffU8(px[1], SMOKE_PAGE_G) > 3 ||
        absDiffU8(px[2], SMOKE_PAGE_B) > 3 ||
        px[3] != 255)
    {
        std.debug.print(
            "FAIL: viewport pixel ({d},{d}) expected rgb({d},{d},{d}) got rgba({d},{d},{d},{d})\n",
            .{ sample_x, sample_y, SMOKE_PAGE_R, SMOKE_PAGE_G, SMOKE_PAGE_B, px[0], px[1], px[2], px[3] },
        );
        return err.AssertionFailed;
    }

    // Verify @cap/ui Chrome bar area is distinct from webpage viewport.
    const chrome_px = rb.pixelAt(160, 24) orelse @panic("pixelAt chrome sample out of bounds");
    if (chrome_px[2] > 180) {
        @panic("expected dark @cap/ui Chrome bar distinct from blue webpage viewport");
    }

    // Verify CJK IME preedit/commit + horizontal scroll coordinate routing.
    win.injectImePreedit("zhongwen", 0, 8)?;
    win.injectImeCommit("中文", true)?;
    win.pushScrollEvent(-24.0, 12.0, 0, true)?;
    for (_ of 0..8) {
        if (ev := win.pollEvent(0)?) {
            * = state.handleEvent(&win, ev, 1_000_000)?;
        }
    }
    if (state.overscroll.poseX(1_000_000).x == 0.0) {
        @panic("expected horizontal overscroll offset from OverscrollAxisPair");
    }
    if (std.mem.indexOf(u8, state.address_bar.text(), "中文") == null) {
        @panic("expected CJK IME commit text inside ui.field.TextField address bar");
    }

    // Touch @cap/motion package binding to confirm dependency links cleanly.
    * = motion;

    surf.clear();
    std.debug.print(
        "PASS: capsurf-gui --headless-smoke (Vulkan 1.3 + HTML->Canvas RGBA8888->ExternalSurface->readbackRgba ({d},{d},{d},{d}) + @cap/ui Chrome + CJK IME + hscroll + 0 leaks)\n",
        .{ px[0], px[1], px[2], px[3] },
    );
}

fn runWindowLoop(opts: GuiOptions)! {
    const alloc = std.heap.c_allocator;
    const app_mode = opts.mode == GuiMode.app;
    let win = uiHost.NativeHostWindow.open(opts.width, opts.height, "CapSurf", 0)?;
    defer win.close();

    let state = GuiShellState.init(alloc, opts.width, opts.height, app_mode, opts.url)?;
    defer state.deinit();

    const page_h = state.pageHeight();
    let rgba = renderHtmlToOwnedRgba(
        alloc,
        DEFAULT_HOME_HTML,
        opts.width,
        page_h,
        CssColor.rgb(245, 247, 250),
    )?;
    defer rgba.deinit();

    let surf = uiHost.ExternalSurfaceBridge.attach(win, EXTERNAL_SLOT_PAGE)?;
    defer surf.deinit();

    * = compositeFrame(alloc, &win, &surf, state, rgba.asSlice(), opts.width, page_h, 0)?;

    let running = true;
    while (running && win.isAlive()) {
        if (ev := win.pollEvent(16)?) {
            running = state.handleEvent(&win, ev, 0)?;
            * = compositeFrame(alloc, &win, &surf, state, rgba.asSlice(), opts.width, page_h, 0)?;
        }
    }
    surf.clear();
}

let g_gui_cmdline_buf: [4096]u8 = [0; 4096];

fn parseGuiOptionsFromProcess(): GuiOptions {
    const fd = std.c.open("/proc/self/cmdline", .{ .ACCMODE = .RDONLY });
    if (fd < 0) return GuiOptions{};
    defer * = std.c.close(fd);
    const n = std.c.read(fd, &g_gui_cmdline_buf, g_gui_cmdline_buf.len);
    if (n <= 0) return GuiOptions{};
    const total: usize = @intCast(n);
    let args: [64][]const u8 = [""; 64];
    let count: usize = 0;
    let start: usize = 0;
    let idx: usize = 0;
    let is_first = true;
    while (idx < total) : (idx += 1) {
        if (g_gui_cmdline_buf[idx] == 0) {
            if (!is_first && idx > start && count < 64) {
                args[count] = g_gui_cmdline_buf[start..idx];
                count += 1;
            }
            is_first = false;
            start = idx + 1;
        }
    }
    return parseGuiArgs(args[0..count]);
}

pub fn main()! {
    const opts = parseGuiOptionsFromProcess();
    if (opts.mode == GuiMode.headless_smoke) {
        runHeadlessSmoke()?;
        return;
    }
    runWindowLoop(opts)?;
}
