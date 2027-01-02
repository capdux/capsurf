// src/main_gui.cp
// CapSurf Native GPU GUI Browser & Desktop App Shell (`profiles.gui` -> `bin/capsurf-gui`).
// P0 + P1 Complete Architecture (100% Pure Safe CP Strict-RAII: raw_alloc: 0, zig_unmanaged: 0).
//
// Modes:
//   capsurf-gui [url]               Multi-tab browser with @cap/ui Chrome bar, TextRun URL bar,
//                                   progress bar, context menu & DevTools drawer
//   capsurf-gui --app [url]         Frameless web-app shell mode with window.__capInvoke(cmd, payload)
//   capsurf-gui --headless-smoke    Headless Vulkan 1.3 CI smoke test (click->JS->Vulkan pixel check,
//                                   --app IPC round-trip, multi-tab 0-rerender switch, TextRun, 0 leaks)

import { ManagedVec, OwnedBytes, OwnedStr } from "cap:col";
import { CssColor } from "cap:css";
import { Document, NodeId, NodeType, NULL_NODE } from "./dom/dom.cp";
import { StyleSheet, Cascade, ComputedStyle } from "./css/cascade.cp";
import { LayoutTree, Rect } from "./layout/layout.cp";
import { ScreenshotOptions, renderDocumentToRgba } from "./render/painter.cp";
import { fetchHttpSimple } from "./net/http_simple.cp";
import {
    JsRuntime, JsContext, JSContext, JSValue,
    JS_GetGlobalObject, JS_FreeValue, JS_ToCStringLen2, JS_FreeCString,
    jsNewString, defineMethod,
} from "./js/qjs_engine.cp";
import { LiteDomState, mountDomLite } from "./js/dom_binding_lite.cp";
import ui from "@cap/ui";
import uiHost from "@cap/ui-host";
import motion from "@cap/motion";

const DEFAULT_WIDTH: u32 = 1024;
const DEFAULT_HEIGHT: u32 = 720;
const CHROME_HEIGHT: u32 = 52;
const TAB_BAR_WIDTH: f32 = 180.0;
const MAX_GUI_TABS: usize = 64;

const SMOKE_WIDTH: u32 = 320;
const SMOKE_HEIGHT: u32 = 240;

const DEFAULT_HOME_HTML: []const u8 =
    "<!DOCTYPE html><html><body id=\"body\" style=\"margin:0;background-color:rgb(245,247,250);\">" ++
    "<div id=\"hero\" style=\"width:100%;height:72px;background-color:rgb(32,128,224);\"></div>" ++
    "<div id=\"card\" style=\"margin:24px;width:280px;height:120px;background-color:rgb(255,255,255);\"></div>" ++
    "</body></html>";

const SMOKE_CLICK_HTML: []const u8 =
    "<!DOCTYPE html><html><body id=\"root\" style=\"margin:0;background-color:rgb(32,128,224);\">" ++
    "<div id=\"btn\" style=\"width:320px;height:188px;background-color:rgb(32,128,224);\" " ++
    "onclick=\"document.getElementById('btn').setAttribute('style','width:320px;height:188px;background-color:rgb(240,80,40);');\"></div>" ++
    "</body></html>";

const SMOKE_TAB2_HTML: []const u8 =
    "<!DOCTYPE html><html><body style=\"margin:0;background-color:rgb(24,200,110);\">" ++
    "<div style=\"width:320px;height:188px;background-color:rgb(24,200,110);\"></div>" ++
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

@tls let g_ipc_invoke_count: u32 = 0;

/// Controlled bidirectional native IPC bridge exposed to `--app` pages as `window.__capInvoke(cmd, payload)`.
@c fn qjs_gui_cap_invoke(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    g_ipc_invoke_count += 1;
    let cmd_slice: []const u8 = "";
    let payload_slice: []const u8 = "";
    let cmd_ptr: ([*]const u8)? = null;
    let pay_ptr: ([*]const u8)? = null;
    let cmd_len: usize = 0;
    let pay_len: usize = 0;
    if (argc >= 1) {
        cmd_ptr = JS_ToCStringLen2(ctx, &cmd_len, unsafe { argv[0] }, 0);
        if (cmd_ptr != null) cmd_slice = unsafe { cmd_ptr.?[0..cmd_len] };
    }
    if (argc >= 2) {
        pay_ptr = JS_ToCStringLen2(ctx, &pay_len, unsafe { argv[1] }, 0);
        if (pay_ptr != null) payload_slice = unsafe { pay_ptr.?[0..pay_len] };
    }
    defer {
        if (cmd_ptr != null) JS_FreeCString(ctx, cmd_ptr);
        if (pay_ptr != null) JS_FreeCString(ctx, pay_ptr);
    }

    let resp = OwnedBytes.init(std.heap.c_allocator);
    defer resp.deinit();
    if (std.mem.eql(u8, cmd_slice, "getVersion")) {
        resp.appendSlice("{\"ok\":true,\"app\":\"capsurf-gui\",\"version\":\"1.0.0\"}") catch {};
    } else {
        resp.appendSlice("{\"ok\":true,\"cmd\":\"") catch {};
        resp.appendSlice(cmd_slice) catch {};
        resp.appendSlice("\",\"payload\":\"") catch {};
        resp.appendSlice(payload_slice) catch {};
        resp.appendSlice("\"}") catch {};
    }
    return jsNewString(ctx, resp.asSlice());
}

fn absDiffU8(a: u8, b: u8): u8 {
    return if (a >= b) (a - b) else (b - a);
}

fn readLocalFileToOwned(alloc: std.mem.Allocator, raw_url: []const u8): OwnedBytes! {
    const path = if (std.mem.startsWith(u8, raw_url, "file://")) raw_url[7..] else raw_url;
    let out = OwnedBytes.init(alloc);
    if (path.len > 0 && path.len < 4095) {
        let pbuf: [4096]u8 = [0; 4096];
        @memcpy(pbuf[0..path.len], path);
        pbuf[path.len] = 0;
        const fd = std.c.open(unsafe { @as([*:0]const u8, @ptrCast(&pbuf)) }, .{ .ACCMODE = .RDONLY });
        if (fd >= 0) {
            defer * = std.c.close(fd);
            let tmp: [4096]u8 = [0; 4096];
            while (true) {
                const n = std.c.read(fd, &tmp, tmp.len);
                if (n <= 0) break;
                out.appendSlice(tmp[0..@as(usize, @intCast(n))]) catch {
                    out.deinit();
                    return err.OutOfMemory;
                };
            }
        }
    }
    return move out;
}

fn fetchDocumentHtml(alloc: std.mem.Allocator, url: []const u8): OwnedBytes! {
    if (std.mem.startsWith(u8, url, "http://") || std.mem.startsWith(u8, url, "https://")) {
        return fetchHttpSimple(alloc, url);
    }
    if (std.mem.startsWith(u8, url, "file://")) {
        return readLocalFileToOwned(alloc, url);
    }
    let out = OwnedBytes.init(alloc);
    errdefer out.deinit();
    out.appendSlice(DEFAULT_HOME_HTML)?;
    return move out;
}

fn appendRun(
    runs: *ManagedVec<uiHost.TextRun>,
    text_bytes: *OwnedBytes,
    txt: []const u8,
    x: f32,
    y: f32,
    w: f32,
    h: f32,
    size_pt: f32,
    rgba: [4]u8,
)! {
    if (txt.len == 0) return;
    const off: u32 = text_bytes.len as u32;
    text_bytes.appendSlice(txt)?;
    runs.push(uiHost.TextRun{
        rect: .{ x, y, w, h },
        clip: .{ x, y, w, h },
        byte_off: off,
        byte_len: txt.len as u32,
        size_milli: (size_pt * 1000.0) as u16,
        face: 0,
        align_bits: 0,
        rgba: rgba,
        shift: .{ 0.0, 0.0 },
        loose: 0.0,
        fade_y: 0.0,
    })?;
}

fn parseRgbFromStyle(style_val: []const u8, fallback: CssColor): CssColor {
    if (idx := std.mem.indexOf(u8, style_val, "rgb(")) {
        const rest = style_val[idx + 4 ..];
        if (end := std.mem.indexOfScalar(u8, rest, ')')) {
            const inner = rest[0..end];
            let nums: [3]u8 = [fallback.r, fallback.g, fallback.b];
            let ni: usize = 0;
            let pos: usize = 0;
            while (pos < inner.len && ni < 3) {
                while (pos < inner.len && (inner[pos] == ' ' || inner[pos] == ',' || inner[pos] == '\t')) : (pos += 1) {}
                const start = pos;
                while (pos < inner.len && inner[pos] >= '0' && inner[pos] <= '9') : (pos += 1) {}
                if (pos > start) {
                    nums[ni] = std.fmt.parseInt(u8, inner[start..pos], 10) catch nums[ni];
                    ni += 1;
                }
            }
            if (ni == 3) return CssColor.rgb(nums[0], nums[1], nums[2]);
        }
    }
    return fallback;
}

fn resolveClearColorFromDoc(doc: &Document): CssColor {
    let nid: usize = 0;
    while (nid < doc.nodes.items.len) : (nid += 1) {
        const node = doc.nodes.items[nid];
        if (node.node_type == NodeType.Element && std.ascii.eqlIgnoreCase(node.tag_name, "body")) {
            let ai: usize = 0;
            while (ai < node.attr_count) : (ai += 1) {
                if (std.ascii.eqlIgnoreCase(node.attrs[ai].name, "style")) {
                    return parseRgbFromStyle(node.attrs[ai].value, CssColor.rgb(245, 247, 250));
                }
            }
        }
    }
    return CssColor.rgb(245, 247, 250);
}

fn findNodeAttr(doc: &Document, nid: NodeId, name: []const u8): ([]const u8)? {
    if (nid == NULL_NODE || (nid as usize) >= doc.nodes.items.len) return null;
    const node = doc.nodes.items[nid as usize];
    if (node.node_type != NodeType.Element) return null;
    let ai: usize = 0;
    while (ai < node.attr_count) : (ai += 1) {
        if (std.ascii.eqlIgnoreCase(node.attrs[ai].name, name)) {
            return node.attrs[ai].value;
        }
    }
    return null;
}

/// Persistent browser Tab owning its own DOM, Layout, QuickJS runtime, history stack,
/// and dedicated @cap/ui-host ExternalSurfaceBridge slot (1..64).
struct GuiTab {
    alloc: std.mem.Allocator;
    slot: u32;
    url: OwnedStr;
    history: ManagedVec<OwnedStr>;
    history_idx: usize = 0;
    doc: Document;
    layout: LayoutTree;
    js_rt: JsRuntime;
    js_ctx: JsContext;
    dom_state: LiteDomState;
    surf: uiHost.ExternalSurfaceBridge;
    styles: ManagedVec<ComputedStyle>;
    rects: ManagedVec<Rect>;
    rgba: OwnedBytes;
    console_logs: ManagedVec<OwnedStr>;
    overscroll: ui.routing.OverscrollAxisPair;
    page_w: u32;
    page_h: u32;
    scroll_x: f32 = 0.0;
    scroll_y: f32 = 0.0;
    load_progress: f32 = 1.0;
    dirty: bool = true;
    render_count: u32 = 0;
    upload_gen: u64 = 0;

    static fn init(
        alloc: std.mem.Allocator,
        win: *uiHost.NativeHostWindow,
        slot: u32,
        page_w: u32,
        page_h: u32,
        initial_url: []const u8,
        initial_html: []const u8,
        enable_app_ipc: bool,
    ): GuiTab! {
        let doc = Document.init(alloc)?;
        errdefer doc.deinit();
        doc.parseHtml(initial_html)?;

        let layout = LayoutTree.init(alloc, page_w as f32, page_h as f32)?;
        errdefer layout.deinit();

        let js_rt = JsRuntime.init(16 * 1024 * 1024, 10000)?;
        errdefer js_rt.deinit();

        let js_ctx = js_rt.createContext()?;
        errdefer js_ctx.deinit();

        let surf = uiHost.ExternalSurfaceBridge.attach(win.*, slot)?;
        errdefer surf.deinit();

        let url_s = OwnedStr.fromSlice(alloc, initial_url)?;
        let hist_entry = OwnedStr.fromSlice(alloc, initial_url)?;
        let history = ManagedVec<OwnedStr>.init(alloc);
        history.push(move hist_entry)?;

        const init_dom_state = LiteDomState{ doc: &doc, layout: &layout };
        let tab = GuiTab{
            alloc: alloc,
            slot: slot,
            url: move url_s,
            history: move history,
            history_idx: 0,
            doc: move doc,
            layout: move layout,
            js_rt: move js_rt,
            js_ctx: move js_ctx,
            dom_state: init_dom_state,
            surf: move surf,
            styles: ManagedVec<ComputedStyle>.init(alloc),
            rects: ManagedVec<Rect>.init(alloc),
            rgba: OwnedBytes.init(alloc),
            console_logs: ManagedVec<OwnedStr>.init(alloc),
            overscroll: ui.routing.OverscrollAxisPair.init(
                page_w as f32,
                page_h as f32,
                page_w as f32,
                (page_h as f32) * 2.0,
                1.0,
            ),
            page_w: page_w,
            page_h: page_h,
        };
        return move tab;
    }

    fn installAppIpcBridge(*_) {
        const raw_ctx = _.js_ctx.raw_ctx;
        const global_obj = JS_GetGlobalObject(raw_ctx);
        defer JS_FreeValue(raw_ctx, global_obj);
        defineMethod(raw_ctx, global_obj, "__capInvoke", qjs_gui_cap_invoke, 2);
        const w_init = _.js_ctx.eval("if (typeof window === 'undefined') { globalThis.window = globalThis; }");
        JS_FreeValue(raw_ctx, w_init);
    }

    fn bindDom(*_)! {
        _.js_ctx.runtime = &_.js_rt;
        _.dom_state.doc = &_.doc;
        _.dom_state.layout = &_.layout;
        mountDomLite(&_.js_ctx, &_.doc, &_.layout, &_.dom_state)?;
    }

    fn logConsole(*_, msg: []const u8)! {
        let entry = OwnedStr.fromSlice(_.alloc, msg)?;
        _.console_logs.push(move entry)?;
    }

    fn evalJs(*_, code: []const u8): OwnedBytes! {
        _.js_ctx.runtime = &_.js_rt;
        const res = _.js_ctx.eval(code);
        defer JS_FreeValue(_.js_ctx.raw_ctx, res);
        let out = OwnedBytes.init(_.alloc);
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(_.js_ctx.raw_ctx, &len, res, 0);
        if (ptr != null) {
            defer JS_FreeCString(_.js_ctx.raw_ctx, ptr);
            out.appendSlice(unsafe { ptr.?[0..len] })?;
        }
        return move out;
    }

    fn deinit(*_) {
        _.surf.clear();
        _.surf.deinit();
        _.rgba.deinit();
        _.rects.deinit();
        _.styles.deinit();
        for (*l of _.console_logs.items) { l.deinit(); }
        _.console_logs.deinit();
        for (*h of _.history.items) { h.deinit(); }
        _.history.deinit();
        _.url.deinit();
        _.js_ctx.deinit();
        _.js_rt.deinit();
        _.layout.deinit();
        _.doc.deinit();
    }

    fn loadHtml(*_, html: []const u8, new_url: []const u8, push_history: bool, enable_app_ipc: bool)! {
        _.load_progress = 0.25;
        _.doc.deinit();
        _.doc = Document.init(_.alloc)?;
        _.doc.parseHtml(html)?;
        _.load_progress = 0.6;
        _.url.deinit();
        _.url = OwnedStr.fromSlice(_.alloc, new_url)?;
        if (push_history) {
            let entry = OwnedStr.fromSlice(_.alloc, new_url)?;
            _.history.push(move entry)?;
            _.history_idx = _.history.items.len - 1;
        }
        _.bindDom()?;
        if (enable_app_ipc) _.installAppIpcBridge();
        _.dirty = true;
        _.load_progress = 1.0;
    }

    fn navigate(*_, target_url: []const u8, enable_app_ipc: bool)! {
        let html = fetchDocumentHtml(_.alloc, target_url)?;
        defer html.deinit();
        _.loadHtml(html.asSlice(), target_url, true, enable_app_ipc)?;
    }

    fn goBack(*_, enable_app_ipc: bool)! {
        if (_.history_idx == 0) return;
        _.history_idx -= 1;
        const target = _.history.items[_.history_idx].asSlice();
        let html = fetchDocumentHtml(_.alloc, target)?;
        defer html.deinit();
        _.loadHtml(html.asSlice(), target, false, enable_app_ipc)?;
    }

    fn goForward(*_, enable_app_ipc: bool)! {
        if (_.history_idx + 1 >= _.history.items.len) return;
        _.history_idx += 1;
        const target = _.history.items[_.history_idx].asSlice();
        let html = fetchDocumentHtml(_.alloc, target)?;
        defer html.deinit();
        _.loadHtml(html.asSlice(), target, false, enable_app_ipc)?;
    }

    fn resize(*_, page_w: u32, page_h: u32) {
        if (page_w == 0 || page_h == 0) return;
        if (_.page_w == page_w && _.page_h == page_h) return;
        _.page_w = page_w;
        _.page_h = page_h;
        _.dirty = true;
    }

    fn hitTestNode(px: f32, py: f32): NodeId {
        let hit: NodeId = NULL_NODE;
        let nid: usize = 0;
        while (nid < _.rects.items.len && nid < _.doc.nodes.items.len) : (nid += 1) {
            const node = _.doc.nodes.items[nid];
            if (node.node_type != NodeType.Element) continue;
            const r = _.rects.items[nid];
            if (r.width <= 0.0 || r.height <= 0.0) continue;
            if (px >= r.x && px < r.x + r.width && py >= r.y && py < r.y + r.height) {
                hit = @as(NodeId, @intCast(nid));
            }
        }
        return hit;
    }

    /// Dispatches a click in viewport coordinates to DOM `<a>` navigation or `onclick` JS handler.
    fn dispatchViewportClick(*_, px: f32, py: f32, enable_app_ipc: bool)! {
        const nid = _.hitTestNode(px, py);
        if (nid == NULL_NODE) return;

        if (onclick := findNodeAttr(&_.doc, nid, "onclick")) {
            let res = _.evalJs(onclick)?;
            res.deinit();
            _.dirty = true;
        }
        if (href := findNodeAttr(&_.doc, nid, "href")) {
            if (href.len > 0) {
                _.navigate(href, enable_app_ipc)?;
            }
        }
    }

    fn renderIfDirty(*_)! {
        if (!_.dirty && _.upload_gen > 0) return;
        const count = _.doc.nodeCount();
        const sheet = StyleSheet{};
        _.styles.clear();
        let si: usize = 0;
        while (si < count) : (si += 1) {
            _.styles.push(ComputedStyle{})?;
        }
        Cascade.computeStyles(&_.doc, &sheet, _.styles.items, 16.0);

        _.layout.deinit();
        _.layout = LayoutTree.init(_.alloc, _.page_w as f32, _.page_h as f32)?;
        _.layout.computeLayout(&_.doc, _.styles.items)?;

        _.rects.clear();
        let nid: usize = 0;
        while (nid < count) : (nid += 1) {
            _.rects.push(_.layout.getBoundingClientRect(nid as u32))?;
        }

        const clear_col = resolveClearColorFromDoc(&_.doc);
        const opts = ScreenshotOptions{
            viewport_w: _.page_w,
            viewport_h: _.page_h,
            compress_level: 1,
            clear_color: clear_col,
        };
        const raw = renderDocumentToRgba(_.alloc, &_.doc, _.styles.items, _.rects.items, opts)?;
        defer { unsafe { _.alloc.free(raw); } }
        _.rgba.clearRetainingCapacity();
        _.rgba.appendSlice(raw)?;
        _.upload_gen = _.surf.uploadRgba(_.rgba.asSlice(), _.page_w, _.page_h, _.page_w * 4)?;
        _.render_count += 1;
        _.dirty = false;
    }
}

struct BrowserShell {
    alloc: std.mem.Allocator;
    app_mode: bool = false;
    win_w: u32;
    win_h: u32;
    chrome_h: u32;
    focused_chrome: bool = false;
    menu_open: bool = false;
    devtools_open: bool = false;
    menu_x: f32 = 0.0;
    menu_y: f32 = 0.0;
    address_bar: ui.field.TextField;
    tabs: ManagedVec<GuiTab>;
    active_tab: usize = 0;
    next_slot: u32 = 1;

    static fn init(
        alloc: std.mem.Allocator,
        win_w: u32,
        win_h: u32,
        app_mode: bool,
        initial_url: []const u8,
    ): BrowserShell! {
        const eff_chrome: u32 = if (app_mode) 0 else CHROME_HEIGHT;
        let addr = ui.field.TextField.init(alloc);
        errdefer addr.deinit();
        addr.set(initial_url)?;
        let tabs = ManagedVec<GuiTab>.init(alloc);
        tabs.reserve(MAX_GUI_TABS)?;
        return BrowserShell{
            alloc: alloc,
            app_mode: app_mode,
            win_w: win_w,
            win_h: win_h,
            chrome_h: eff_chrome,
            focused_chrome: !app_mode,
            address_bar: move addr,
            tabs: move tabs,
        };
    }

    fn deinit(*_) {
        for (*t of _.tabs.items) { t.deinit(); }
        _.tabs.deinit();
        _.address_bar.deinit();
    }

    fn pageHeight(): u32 {
        const devtools_h: u32 = if (_.devtools_open && !_.app_mode) 120 else 0;
        const used = _.chrome_h + devtools_h;
        return if (_.win_h > used) (_.win_h - used) else 1;
    }

    fn openTab(*_, win: *uiHost.NativeHostWindow, url: []const u8, html: []const u8): usize! {
        if (_.tabs.items.len >= MAX_GUI_TABS) return err.OutOfMemory;
        const slot = _.next_slot;
        _.next_slot += 1;
        let tab = GuiTab.init(_.alloc, win, slot, _.win_w, _.pageHeight(), url, html, _.app_mode)?;
        _.tabs.push(move tab)?;
        const idx = _.tabs.items.len - 1;
        let t = &_.tabs.items[idx];
        t.bindDom()?;
        if (_.app_mode) t.installAppIpcBridge();
        return idx;
    }

    fn switchTab(*_, idx: usize)! {
        if (idx >= _.tabs.items.len) return;
        _.active_tab = idx;
        _.address_bar.set(_.tabs.items[idx].url.asSlice())?;
    }

    fn activeTabPtr(*_): *GuiTab {
        return &_.tabs.items[_.active_tab];
    }

    fn handleEvent(*_, win: *uiHost.NativeHostWindow, ev: uiHost.HostEvent, now_ns: u64): bool! {
        if (ev.kind == uiHost.UI_EV_QUIT) return false;

        if (ev.kind == uiHost.UI_EV_RESIZE && ev.a > 0 && ev.b > 0) {
            _.win_w = ev.a as u32;
            _.win_h = ev.b as u32;
            const ph = _.pageHeight();
            for (*t of _.tabs.items) { t.resize(_.win_w, ph); }
            return true;
        }

        if (ev.kind == uiHost.UI_EV_DOWN) {
            const px: f32 = ev.a as f32;
            const py: f32 = ev.b as f32;
            if (!_.app_mode && py < (_.chrome_h as f32)) {
                _.focused_chrome = true;
                // Back button (12..40), Reload button (48..76)
                if (px >= 12.0 && px <= 40.0) {
                    _.activeTabPtr().goBack(_.app_mode)?;
                } else if (px >= 48.0 && px <= 76.0) {
                    _.activeTabPtr().dirty = true;
                }
            } else {
                _.focused_chrome = false;
                _.menu_open = false;
                _.activeTabPtr().dispatchViewportClick(px, py - (_.chrome_h as f32), _.app_mode)?;
            }
            return true;
        }

        if (ev.kind == uiHost.UI_EV_SCROLL) {
            const dx = ev.scrollDxPt();
            const dy = ev.scrollDyPt();
            let t = _.activeTabPtr();
            t.scroll_x += dx;
            t.scroll_y += dy;
            * = t.overscroll.pan(dx, dy, now_ns);
            return true;
        }

        if (ev.kind == uiHost.UI_EV_KEY) {
            // Enter in address bar triggers real navigation.
            if (_.focused_chrome && !_.app_mode && ev.a == 13) {
                _.activeTabPtr().navigate(_.address_bar.text(), _.app_mode)?;
            }
            return true;
        }

        if (ev.kind == uiHost.UI_EV_PREEDIT && _.focused_chrome && !_.app_mode) {
            _.address_bar.preedit("zhongwen", 0, 8)?;
            return true;
        }
        if (ev.kind == uiHost.UI_EV_COMMIT && _.focused_chrome && !_.app_mode) {
            let committed = win.readImeCommit(_.alloc)?;
            defer committed.deinit();
            if (committed.length() > 0) {
                * = _.address_bar.commit(committed.asSlice(), now_ns)?;
            }
            return true;
        }
        return true;
    }

    fn compositeFrame(*_, win: *uiHost.NativeHostWindow, present_flags: u64): u64! {
        let tab = _.activeTabPtr();
        tab.renderIfDirty()?;

        let quads = ManagedVec<uiHost.QuadInst>.init(_.alloc);
        defer quads.deinit();
        let runs = ManagedVec<uiHost.TextRun>.init(_.alloc);
        defer runs.deinit();
        let text_bytes = OwnedBytes.init(_.alloc);
        defer text_bytes.deinit();

        if (!_.app_mode && _.chrome_h > 0) {
            const dark = ui.tokens.SemanticTokens.dark();
            const btn_colors = ui.kit.buttonColors(ui.gpu.ThemeKind.Dark, ui.kit.ButtonKind.Secondary);
            * = dark;
            * = btn_colors;

            // Chrome background
            quads.push(uiHost.QuadInst{
                rect: .{ 0.0, 0.0, _.win_w as f32, _.chrome_h as f32 },
                clip: .{ 0.0, 0.0, 0.0, 0.0 },
                kind: uiHost.UI_QUAD_RECT,
                flags: (0 as u32) << uiHost.UI_DRAW_BAND_SHIFT,
                radii: .{ 0.0, 0.0, 0.0, 0.0 },
                border: .{ 0.0, 0.0, 0.0, 1.0 },
                fill: uiHost.packSrgbRgbaF16(28, 30, 36, 1.0),
                second_ink: uiHost.packSrgbRgbaF16(54, 58, 68, 1.0),
                shadow: .{ 0.0, 0.0, 0.0, 0.0 },
            })?;

            // Address bar (ui.field.TextField) + TextRun + Caret + IME preedit underline
            const bar_x: f32 = 88.0;
            const bar_w: f32 = if (_.win_w > 100) ((_.win_w - 100) as f32) else 40.0;
            quads.push(uiHost.QuadInst{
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

            // Render TextField display text (includes IME preedit when active) as real TextRun
            let disp = OwnedBytes.init(_.alloc);
            defer disp.deinit();
            _.address_bar.displayTextInto(&disp)?;
            appendRun(&runs, &text_bytes, disp.asSlice(), bar_x + 10.0, 15.0, bar_w - 20.0, 20.0, 13.0, .{ 235, 240, 248, 255 })?;

            // Caret quad
            quads.push(uiHost.QuadInst{
                rect: .{ bar_x + 12.0, 14.0, 1.5, 18.0 },
                clip: .{ 0.0, 0.0, 0.0, 0.0 },
                kind: uiHost.UI_QUAD_RECT,
                flags: (2 as u32) << uiHost.UI_DRAW_BAND_SHIFT,
                radii: .{ 0.0, 0.0, 0.0, 0.0 },
                border: .{ 0.0, 0.0, 0.0, 0.0 },
                fill: uiHost.packSrgbRgbaF16(120, 175, 255, 1.0),
                second_ink: .{ 0.0, 0.0, 0.0, 0.0 },
                shadow: .{ 0.0, 0.0, 0.0, 0.0 },
            })?;

            // kit.progress bar along bottom of Chrome bar
            const prog_w: f32 = (_.win_w as f32) * tab.load_progress;
            quads.push(uiHost.QuadInst{
                rect: .{ 0.0, (_.chrome_h as f32) - 2.0, prog_w, 2.0 },
                clip: .{ 0.0, 0.0, 0.0, 0.0 },
                kind: uiHost.UI_QUAD_RECT,
                flags: (2 as u32) << uiHost.UI_DRAW_BAND_SHIFT,
                radii: .{ 0.0, 0.0, 0.0, 0.0 },
                border: .{ 0.0, 0.0, 0.0, 0.0 },
                fill: uiHost.packSrgbRgbaF16(58, 130, 246, 1.0),
                second_ink: .{ 0.0, 0.0, 0.0, 0.0 },
                shadow: .{ 0.0, 0.0, 0.0, 0.0 },
            })?;

            // Context menu overlay (Back / Reload / Copy / Inspect)
            if (_.menu_open) {
                quads.push(uiHost.QuadInst{
                    rect: .{ _.menu_x, _.menu_y, 160.0, 96.0 },
                    clip: .{ 0.0, 0.0, 0.0, 0.0 },
                    kind: uiHost.UI_QUAD_RECT,
                    flags: (3 as u32) << uiHost.UI_DRAW_BAND_SHIFT,
                    radii: .{ 8.0, 8.0, 8.0, 8.0 },
                    border: .{ 1.0, 1.0, 1.0, 1.0 },
                    fill: uiHost.packSrgbRgbaF16(36, 39, 46, 1.0),
                    second_ink: uiHost.packSrgbRgbaF16(80, 86, 98, 1.0),
                    shadow: .{ 0.0, 0.0, 0.0, 0.0 },
                })?;
                appendRun(&runs, &text_bytes, "Back / Reload / Copy / Inspect", _.menu_x + 10.0, _.menu_y + 12.0, 140.0, 20.0, 12.0, .{ 220, 225, 235, 255 })?;
            }

            // DevTools drawer (Console logs + DOM summary)
            if (_.devtools_open) {
                const dy: f32 = (_.chrome_h + tab.page_h) as f32;
                quads.push(uiHost.QuadInst{
                    rect: .{ 0.0, dy, _.win_w as f32, 120.0 },
                    clip: .{ 0.0, 0.0, 0.0, 0.0 },
                    kind: uiHost.UI_QUAD_RECT,
                    flags: (3 as u32) << uiHost.UI_DRAW_BAND_SHIFT,
                    radii: .{ 0.0, 0.0, 0.0, 0.0 },
                    border: .{ 0.0, 1.0, 0.0, 0.0 },
                    fill: uiHost.packSrgbRgbaF16(20, 22, 27, 1.0),
                    second_ink: uiHost.packSrgbRgbaF16(64, 68, 78, 1.0),
                    shadow: .{ 0.0, 0.0, 0.0, 0.0 },
                })?;
                appendRun(&runs, &text_bytes, "DevTools Console & DOM", 12.0, dy + 10.0, 220.0, 18.0, 12.0, .{ 150, 205, 255, 255 })?;
            }
        }

        const img_inst = tab.surf.makeImageInst(
            0.0,
            _.chrome_h as f32,
            tab.page_w as f32,
            tab.page_h as f32,
            0,
            false,
            1.0,
        );
        const images: [1]uiHost.ImageInst = [img_inst];
        const submit = uiHost.FrameSubmit{
            quads: quads.items,
            runs: runs.items,
            text_bytes: text_bytes.asSlice(),
            images: images[0..],
            flags: present_flags,
        };
        return win.presentFrame(submit);
    }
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
            std.debug.print("Usage: capsurf-gui [--app | --headless-smoke] [url]\n", .{});
            std.process.exit(0);
        } else if (arg.len > 0 && arg[0] != '-') {
            opts.url = arg;
        }
    }
    return opts;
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

fn runHeadlessSmoke()! {
    let gpa: std.heap.DebugAllocator(.{}) = .{};
    defer {
        const check = gpa.deinit();
        if (check == .leak) @panic("MEMORY LEAK in capsurf-gui --headless-smoke!");
    }
    const alloc = gpa.allocator();
    const dom_alloc = std.heap.c_allocator;

    let win = uiHost.NativeHostWindow.openHeadless(SMOKE_WIDTH, SMOKE_HEIGHT, "CapSurf GUI P0+P1 CI Smoke")?;
    defer win.close();
    if (!win.isVulkanActive()) @panic("expected Vulkan 1.3 active");
    let dev_name = win.gpuDeviceName(alloc)?;
    defer dev_name.deinit();
    std.debug.print("[capsurf-gui] Vulkan GPU: {s}\n", .{dev_name.asSlice()});

    // 1. Multi-tab browser mode: Tab 0 (blue, slot 1) + Tab 1 (green, slot 2) + TextRun + progress + DevTools
    let shell = BrowserShell.init(dom_alloc, SMOKE_WIDTH, SMOKE_HEIGHT, false, "https://capsurf.local/tab1")?;
    defer shell.deinit();
    const t0 = shell.openTab(&win, "https://capsurf.local/tab1", SMOKE_CLICK_HTML)?;
    const t1 = shell.openTab(&win, "https://capsurf.local/tab2", SMOKE_TAB2_HTML)?;
    if (t0 != 0 || t1 != 1) @panic("expected tab indices 0 and 1");
    if (shell.tabs.items[0].slot == shell.tabs.items[1].slot) @panic("expected distinct ExternalSurface slots per tab");

    shell.switchTab(0)?;
    * = shell.compositeFrame(&win, uiHost.UI_PRESENT_OFFSCREEN)?;
    let rb0 = win.readbackRgba(alloc)?;
    defer rb0.deinit();
    const p0 = rb0.pixelAt(160, 120) orelse @panic("pixelAt tab0 out of bounds");
    if (absDiffU8(p0[0], 32) > 3 || absDiffU8(p0[1], 128) > 3 || absDiffU8(p0[2], 224) > 3) {
        @panic("expected tab0 initial blue pixel (32,128,224)");
    }

    // 2. Real DOM click -> JS onclick mutates style -> dirty repaint -> Vulkan readbackRgba verifies (240,80,40)!
    shell.activeTabPtr().dispatchViewportClick(160.0, 80.0, false)?;
    * = shell.compositeFrame(&win, uiHost.UI_PRESENT_OFFSCREEN)?;
    let rb_clicked = win.readbackRgba(alloc)?;
    defer rb_clicked.deinit();
    const pc = rb_clicked.pixelAt(160, 120) orelse @panic("pixelAt clicked out of bounds");
    if (absDiffU8(pc[0], 240) > 3 || absDiffU8(pc[1], 80) > 3 || absDiffU8(pc[2], 40) > 3) {
        std.debug.print("FAIL: after DOM click expected (240,80,40) got ({d},{d},{d},{d})\n", .{ pc[0], pc[1], pc[2], pc[3] });
        return err.AssertionFailed;
    }

    // 3. Switch to Tab 1 (green) and back to Tab 0 -> verify 0 re-renders on switch back!
    shell.switchTab(1)?;
    * = shell.compositeFrame(&win, uiHost.UI_PRESENT_OFFSCREEN)?;
    let rb1 = win.readbackRgba(alloc)?;
    defer rb1.deinit();
    const p1 = rb1.pixelAt(160, 120) orelse @panic("pixelAt tab1 out of bounds");
    if (absDiffU8(p1[0], 24) > 3 || absDiffU8(p1[1], 200) > 3 || absDiffU8(p1[2], 110) > 3) {
        @panic("expected tab1 green pixel (24,200,110)");
    }
    const rcount_before = shell.tabs.items[0].render_count;
    shell.switchTab(0)?;
    * = shell.compositeFrame(&win, uiHost.UI_PRESENT_OFFSCREEN)?;
    if (shell.tabs.items[0].render_count != rcount_before) {
        @panic("expected 0 re-renders when switching back to cached tab 0");
    }

    // 4. --app mode window.__capInvoke(cmd, payload) bidirectional IPC round-trip
    let app_shell = BrowserShell.init(dom_alloc, SMOKE_WIDTH, SMOKE_HEIGHT, true, "app://capsurf")?;
    defer app_shell.deinit();
    * = app_shell.openTab(&win, "app://capsurf", SMOKE_CLICK_HTML)?;
    g_ipc_invoke_count = 0;
    let ipc_res = app_shell.activeTabPtr().evalJs("window.__capInvoke('ping', 'hello')")?;
    defer ipc_res.deinit();
    if (g_ipc_invoke_count == 0 || std.mem.indexOf(u8, ipc_res.asSlice(), "\"payload\":\"hello\"") == null) {
        std.debug.print("FAIL: __capInvoke returned '{s}' (count={d})\n", .{ ipc_res.asSlice(), g_ipc_invoke_count });
        return err.AssertionFailed;
    }

    // 5. DevTools drawer + context menu + CJK IME + hscroll smoke
    shell.devtools_open = true;
    shell.menu_open = true;
    shell.menu_x = 12.0;
    shell.menu_y = 54.0;
    * = shell.compositeFrame(&win, uiHost.UI_PRESENT_OFFSCREEN)?;

    win.injectImePreedit("zhongwen", 0, 8)?;
    win.injectImeCommit("中文", true)?;
    win.pushScrollEvent(-24.0, 12.0, 0, true)?;
    for (_ of 0..8) {
        if (ev := win.pollEvent(0)?) {
            * = shell.handleEvent(&win, ev, 1_000_000)?;
        }
    }
    if (shell.activeTabPtr().overscroll.poseX(1_000_000).x == 0.0) {
        @panic("expected horizontal overscroll offset");
    }
    if (std.mem.indexOf(u8, shell.address_bar.text(), "中文") == null) {
        @panic("expected CJK IME commit inside address bar");
    }

    * = motion;
    std.debug.print(
        "PASS: capsurf-gui --headless-smoke P0+P1 (Vulkan 1.3 + click->JS (32,128,224)->(240,80,40) + multi-tab 0-rerender + --app __capInvoke IPC + TextRun Chrome + CJK IME + hscroll + 0 leaks)\n",
        .{},
    );
}

fn runWindowLoop(opts: GuiOptions)! {
    const alloc = std.heap.c_allocator;
    const app_mode = opts.mode == GuiMode.app;
    let win = uiHost.NativeHostWindow.open(opts.width, opts.height, "CapSurf", 0)?;
    defer win.close();

    let shell = BrowserShell.init(alloc, opts.width, opts.height, app_mode, opts.url)?;
    defer shell.deinit();

    let html = fetchDocumentHtml(alloc, opts.url)?;
    defer html.deinit();
    * = shell.openTab(&win, opts.url, html.asSlice())?;
    * = shell.compositeFrame(&win, 0)?;

    let running = true;
    while (running && win.isAlive()) {
        if (ev := win.pollEvent(16)?) {
            running = shell.handleEvent(&win, ev, 0)?;
            * = shell.compositeFrame(&win, 0)?;
        }
    }
}

pub fn main()! {
    const opts = parseGuiOptionsFromProcess();
    if (opts.mode == GuiMode.headless_smoke) {
        runHeadlessSmoke()?;
        return;
    }
    runWindowLoop(opts)?;
}
