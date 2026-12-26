// src/main_lite.cp
// CapSurf Lite: Ultra-Compact Native Headless Browser Entry (`capsurf-lite`)
// Supports full CSIP Multi-Tab Daemon, `fetch` CLI (semantic/json/markdown/html/screenshot/eval),
// and lightweight QuickJS DOM binding with ZERO `src/cdp/*` or `src/js/impl/*` dependencies.

import { OwnedBytes, ManagedVec } from "cap:col";
import { StyleSheet, Cascade, ComputedStyle } from "./css/cascade.cp";
import { LayoutTree } from "./layout/layout.cp";
import { JsRuntime, JS_ToCStringLen2, JS_FreeCString } from "./js/qjs_engine.cp";
import { LiteDomState, mountDomLite } from "./js/dom_binding_lite.cp";
import { PageActor } from "./actor/page_actor.cp";
import { DaemonOptions, runMultiTabDaemon } from "./actor/daemon.cp";
import { DumpFormat, LayoutPolicy, ResourcePolicy, PageCommand, DumpPayload } from "./actor/protocol.cp";
import { fetchHttpSimple } from "./net/http_simple.cp";

@c {
    "sys/resource.h",
    struct LiteRlimit { rlim_cur: u64; rlim_max: u64; }
    fn getrlimit(resource: i32, rlim: *LiteRlimit): i32;
    fn setrlimit(resource: i32, rlim: *const LiteRlimit): i32;
}

let g_lite_cmdline_buf: [4096]u8 = [0; 4096];

enum LiteMode { help, version, daemon, fetch }

struct LiteCliOptions {
    mode: LiteMode = LiteMode.help;
    url: []const u8 = "";
    dump_format: DumpFormat = DumpFormat.none;
    screenshot_path: []const u8 = "";
    eval_expr: []const u8 = "";
    output_file: []const u8 = "";
    socket_path: []const u8 = "";
    max_tabs: u32 = 16;
    tab_mem_mb: u32 = 25;
    tab_timeout_ms: u32 = 30000;
    window_width: u32 = 1280;
    window_height: u32 = 720;
}

fn ensureMinStackLimit(min_bytes: u64) {
    let rl = LiteRlimit{ rlim_cur: 0, rlim_max: 0 };
    if (unsafe { getrlimit(3, &rl) } == 0 && rl.rlim_cur < min_bytes) {
        const target = if (rl.rlim_max > 0 && rl.rlim_max < min_bytes) rl.rlim_max else min_bytes;
        if (target > rl.rlim_cur) { rl.rlim_cur = target; * = unsafe { setrlimit(3, &rl) }; }
    }
}

fn parseLiteDumpFormat(raw: []const u8): DumpFormat {
    if (std.mem.eql(u8, raw, "semantic") || std.mem.eql(u8, raw, "semantic_tree_text")) return DumpFormat.semantic_tree_text;
    if (std.mem.eql(u8, raw, "json") || std.mem.eql(u8, raw, "semantic_tree") || std.mem.eql(u8, raw, "semantic_tree_json")) return DumpFormat.semantic_tree_json;
    if (std.mem.eql(u8, raw, "markdown") || std.mem.eql(u8, raw, "md")) return DumpFormat.markdown;
    if (std.mem.eql(u8, raw, "html")) return DumpFormat.html;
    return DumpFormat.none;
}

fn parseViewportArg(opts: *LiteCliOptions, raw: []const u8) {
    const sep = std.mem.indexOfScalar(u8, raw, 'x') ??
        (std.mem.indexOfScalar(u8, raw, 'X') ?? std.mem.indexOfScalar(u8, raw, ','));
    if (idx := sep) {
        const w = std.fmt.parseInt(u32, raw[0..idx], 10) catch opts.window_width;
        const h = std.fmt.parseInt(u32, raw[idx + 1 ..], 10) catch opts.window_height;
        if (w > 0) opts.window_width = w;
        if (h > 0) opts.window_height = h;
    }
}

fn takeFlagVal(args: []const []const u8, idx: *usize, name: []const u8): ([]const u8)? {
    const arg = args[idx.*];
    if (std.mem.eql(u8, arg, name) && idx.* + 1 < args.len) { idx.* += 1; return args[idx.*]; }
    if (arg.len > name.len + 1 && std.mem.startsWith(u8, arg, name) && arg[name.len] == '=') return arg[name.len + 1 ..];
    return null;
}

fn parsePositiveU32(s: []const u8, fallback: u32): u32 {
    if (n := std.fmt.parseInt(u32, s, 10) catch null) { if (n > 0) return n; }
    return fallback;
}

fn parseLiteArgs(args: []const []const u8): LiteCliOptions {
    let opts = LiteCliOptions{};
    let i: usize = 0;
    while (i < args.len) : (i += 1) {
        const arg = args[i];
        if (arg.len == 0) continue;
        if (std.mem.eql(u8, arg, "--help") || std.mem.eql(u8, arg, "-h")) { opts.mode = LiteMode.help; return opts; }
        if (std.mem.eql(u8, arg, "--version") || std.mem.eql(u8, arg, "-v")) { opts.mode = LiteMode.version; return opts; }
        if (std.mem.eql(u8, arg, "--daemon")) { opts.mode = LiteMode.daemon; continue; }
        if (i == 0 && std.mem.eql(u8, arg, "fetch")) { opts.mode = LiteMode.fetch; continue; }
        if (v := takeFlagVal(args, &i, "--socket")) { opts.socket_path = v; continue; }
        if (v := takeFlagVal(args, &i, "--max-tabs")) { opts.max_tabs = parsePositiveU32(v, opts.max_tabs); continue; }
        if (v := takeFlagVal(args, &i, "--tab-mem-mb")) { opts.tab_mem_mb = parsePositiveU32(v, opts.tab_mem_mb); continue; }
        if (v := takeFlagVal(args, &i, "--tab-timeout-ms")) { opts.tab_timeout_ms = parsePositiveU32(v, opts.tab_timeout_ms); continue; }
        if (v := takeFlagVal(args, &i, "--viewport")) { parseViewportArg(&opts, v); continue; }
        if (v := takeFlagVal(args, &i, "--window-size")) { parseViewportArg(&opts, v); continue; }
        if (v := takeFlagVal(args, &i, "--dump")) {
            opts.dump_format = parseLiteDumpFormat(v);
            if (opts.mode == LiteMode.help) opts.mode = LiteMode.fetch;
            continue;
        }
        if (v := takeFlagVal(args, &i, "--screenshot")) {
            opts.screenshot_path = v;
            if (opts.mode == LiteMode.help) opts.mode = LiteMode.fetch;
            continue;
        }
        if (v := takeFlagVal(args, &i, "--eval")) {
            opts.eval_expr = v;
            if (opts.mode == LiteMode.help) opts.mode = LiteMode.fetch;
            continue;
        }
        if (v := takeFlagVal(args, &i, "--output")) { opts.output_file = v; continue; }
        if (v := takeFlagVal(args, &i, "-o")) { opts.output_file = v; continue; }
        if (!std.mem.startsWith(u8, arg, "-")) {
            opts.url = arg;
            if (opts.mode == LiteMode.help) opts.mode = LiteMode.fetch;
        }
    }
    return opts;
}

fn parseLiteOptionsFromProcess(): LiteCliOptions {
    const fd = std.c.open("/proc/self/cmdline", .{});
    if (fd < 0) return LiteCliOptions{};
    defer * = std.c.close(fd);
    const n = std.c.read(fd, &g_lite_cmdline_buf, g_lite_cmdline_buf.len);
    if (n <= 0) return LiteCliOptions{};
    const total: usize = @intCast(n);
    let args: [64][]const u8 = [""; 64];
    let count: usize = 0; let start: usize = 0; let idx: usize = 0; let is_first = true;
    while (idx < total) : (idx += 1) {
        if (g_lite_cmdline_buf[idx] == 0) {
            if (!is_first && idx > start && count < 64) { args[count] = g_lite_cmdline_buf[start..idx]; count += 1; }
            is_first = false; start = idx + 1;
        }
    }
    return parseLiteArgs(args[0..count]);
}

fn printLiteUsage() {
    std.debug.print(
        "capsurf-lite 0.1.0 — Lightweight Native Headless Browser for AI Agents\n\n" ++
        "Usage:\n" ++
        "  capsurf-lite --daemon [--socket <path>] [--max-tabs N] [--tab-mem-mb N] [--tab-timeout-ms N] [--viewport WxH]\n" ++
        "  capsurf-lite fetch <url> [--dump semantic|json|markdown|html] [--screenshot <out.png>] [--eval <js>] [--viewport WxH]\n" ++
        "  capsurf-lite --version | --help\n",
        .{},
    );
}

fn writeBytesToFd(fd: i32, data: []const u8) {
    let off: usize = 0;
    while (off < data.len) {
        const n = std.c.write(fd, data.ptr + off, data.len - off);
        if (n <= 0) break;
        off += @as(usize, @intCast(n));
    }
}

fn writeLiteOutput(path: []const u8, data: []const u8, append_nl: bool) {
    if (path.len > 0 && !std.mem.eql(u8, path, "-") && path.len < 4095) {
        let pbuf: [4096]u8 = [0; 4096];
        @memcpy(pbuf[0..path.len], path); pbuf[path.len] = 0;
        const fd = std.c.open(unsafe { @as([*:0]const u8, @ptrCast(&pbuf)) }, .{ .ACCMODE = .WRONLY, .CREAT = true, .TRUNC = true }, @as(std.c.mode_t, 0o644));
        if (fd < 0) { std.debug.print("[capsurf-lite] Cannot open {s} for writing\n", .{path}); return; }
        defer * = std.c.close(fd);
        writeBytesToFd(fd, data);
        return;
    }
    writeBytesToFd(1, data);
    if (append_nl && (data.len == 0 || data[data.len - 1] != '\n')) writeBytesToFd(1, "\n");
}

fn readLocalHtmlFile(allocator: std.mem.Allocator, path: []const u8): OwnedBytes! {
    if (path.len == 0 || path.len >= 4095) return error.PathTooLong;
    let pbuf: [4096]u8 = [0; 4096];
    @memcpy(pbuf[0..path.len], path); pbuf[path.len] = 0;
    const fd = std.c.open(unsafe { @as([*:0]const u8, @ptrCast(&pbuf)) }, .{});
    if (fd < 0) return error.FileOpenFailed;
    defer * = std.c.close(fd);
    let out = OwnedBytes.init(allocator);
    let chunk: [8192]u8 = [0; 8192];
    while (out.len < 16 * 1024 * 1024) {
        const n = std.c.read(fd, &chunk, chunk.len);
        if (n <= 0) break;
        out.appendSlice(chunk[0..@as(usize, @intCast(n))])?;
    }
    return out;
}

fn runLiteFetch(opts: LiteCliOptions)! {
    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    let fetched = OwnedBytes.init(alloc);
    let html_slice: []const u8 = "";
    if (std.mem.startsWith(u8, opts.url, "data:text/html,")) {
        html_slice = opts.url["data:text/html,".len..];
    } else if (std.mem.startsWith(u8, opts.url, "file://")) {
        fetched = readLocalHtmlFile(alloc, opts.url["file://".len..])?;
        html_slice = fetched.asSlice();
    } else {
        fetched = fetchHttpSimple(alloc, opts.url)?;
        html_slice = fetched.asSlice();
    }

    const vw = @as(f32, @floatFromInt(opts.window_width));
    const vh = @as(f32, @floatFromInt(opts.window_height));
    let actor = PageActor.init(alloc, vw, vh)?;
    defer actor.deinit();
    * = actor.handleCommand(alloc, PageCommand{ set_layout_policy: LayoutPolicy.on_demand });
    * = actor.handleCommand(alloc, PageCommand{ set_resource_policy: ResourcePolicy.structureOnly() });
    const r_load = actor.handleCommand(alloc, PageCommand{ set_content: html_slice });
    switch (r_load) {
        .failure => |e| { std.debug.print("[capsurf-lite] Parse error: {s}\n", .{e.message}); return; },
        else => {},
    }

    if (opts.eval_expr.len > 0) {
        let sheet = StyleSheet.parse("", vw, false);
        const ncount = @max(@as(usize, 1), actor.doc.nodeCount());
        let styles = ManagedVec<ComputedStyle>.init(alloc);
        styles.reserve(ncount)?;
        let si: usize = 0;
        while (si < ncount) : (si += 1) { styles.push(ComputedStyle{})?; }
        Cascade.computeStyles(&actor.doc, &sheet, styles.items[0..actor.doc.nodeCount()], 16.0);

        let layout = LayoutTree.init(alloc, vw, vh)?;
        defer layout.deinit();
        layout.computeLayout(&actor.doc, styles.items[0..actor.doc.nodeCount()])?;

        let rt = JsRuntime.init(32 * 1024 * 1024, 200000)?;
        defer rt.deinit();
        let ctx = rt.createContext()?;
        defer ctx.deinit();
        let dom_state = LiteDomState{ doc: &actor.doc, layout: &layout, elem_class_id: 0 };
        mountDomLite(&ctx, &actor.doc, &layout, &dom_state)?;

        const eval_val = ctx.eval(opts.eval_expr);
        defer ctx.freeValue(eval_val);
        ctx.drainJobs();

        if (opts.dump_format == DumpFormat.none && opts.screenshot_path.len == 0) {
            let slen: usize = 0;
            const sptr = JS_ToCStringLen2(ctx.raw_ctx, &slen, eval_val, 0);
            if (sptr != null) { defer JS_FreeCString(ctx.raw_ctx, sptr); writeLiteOutput(opts.output_file, unsafe { sptr.?[0..slen] }, true); }
            return;
        }
        actor.invalidateLayout();
    }

    if (opts.screenshot_path.len > 0) {
        const png_bytes = actor.renderPng(alloc, opts.window_width, opts.window_height)?;
        writeLiteOutput(opts.screenshot_path, png_bytes, false);
        if (opts.dump_format == DumpFormat.none) return;
    }

    const fmt = if (opts.dump_format == DumpFormat.none) DumpFormat.markdown else opts.dump_format;
    const r_dump = actor.handleCommand(alloc, PageCommand{ dump: DumpPayload{ format: fmt, with_frames: false } });
    switch (r_dump) {
        .text => |t| writeLiteOutput(opts.output_file, t.content, true),
        .failure => |e| std.debug.print("[capsurf-lite] Dump error: {s}\n", .{e.message}),
        else => {},
    }
}

pub fn main()! {
    ensureMinStackLimit(64 * 1024 * 1024);
    const opts = parseLiteOptionsFromProcess();
    if (opts.mode == LiteMode.version) { writeLiteOutput("", "capsurf-lite 0.1.0", true); return; }
    if (opts.mode == LiteMode.help) { printLiteUsage(); return; }
    if (opts.mode == LiteMode.daemon) {
        const d_opts = DaemonOptions{
            socket_path: opts.socket_path, max_tabs: opts.max_tabs,
            tab_mem_mb: opts.tab_mem_mb, tab_timeout_ms: opts.tab_timeout_ms,
            window_width: opts.window_width, window_height: opts.window_height,
        };
        runMultiTabDaemon(std.heap.page_allocator, d_opts)?;
        return;
    }
    if (opts.url.len == 0) { printLiteUsage(); return; }
    runLiteFetch(opts)?;
}
