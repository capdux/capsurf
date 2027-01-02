// src/main.cp
// CapSurf: Million-Agent Native Headless Browser in CP

import * as BuildProfile from "./build_profile.cp";
import { OwnedBytes, ManagedVec } from "cap:col";
import { Doc, Document, NodeId, NULL_NODE } from "./dom/dom.cp";
import { Matcher } from "./css/matcher.cp";
import { StyleSheet, Cascade, ComputedStyle } from "./css/cascade.cp";
import { LayoutTree, Rect } from "./layout/layout.cp";
import { JsRuntime, JsContext } from "./js/qjs_engine.cp";
import { mountDom } from "./js/dom_binding.cp";
import { CdpServer } from "./cdp/server.cp";
import { HttpLoader } from "./net/http_loader.cp";
import { AccessibilityHandler } from "./cdp/accessibility.cp";
import { WebMcpHandler } from "./cdp/webmcp.cp";
import { CliOptions, CliMode } from "./cli/options.cp";
import { PageActor } from "./actor/page_actor.cp";
import { runDaemon } from "./actor/daemon.cp";
import { DumpFormat, PageCommand, DumpPayload } from "./actor/protocol.cp";
import { renderDocumentToPng, ScreenshotOptions } from "./render/painter.cp";
import { renderPdfWithDocAlloc } from "./render/pdf.cp";
import { setGlobalWbaConfig } from "./eval/web_bot_auth.cp";

@c {
    "sys/resource.h",
    struct rlimit {
        rlim_cur: u64,
        rlim_max: u64,
    }
    fn getrlimit(resource: i32, rlim: *rlimit): i32;
    fn setrlimit(resource: i32, rlim: *const rlimit): i32;
}

fn ensureMinStackLimit(min_bytes: u64) {
    let rl: rlimit = { rlim_cur: 0, rlim_max: 0 };
    if (unsafe { getrlimit(3, &rl) } == 0) { // RLIMIT_STACK = 3 on Linux
        if (rl.rlim_cur < min_bytes) {
            const target = if (rl.rlim_max > 0 && rl.rlim_max < min_bytes) rl.rlim_max else min_bytes;
            if (target > rl.rlim_cur) {
                rl.rlim_cur = target;
                * = unsafe { setrlimit(3, &rl) };
            }
        }
    }
}

fn printUsage() {
    std.debug.print(
        "CapSurf: Million-Agent Native Headless Browser in CP\n\n" ++
        "Usage:\n" ++
        "  capsurf [serve] [options] [url]\n" ++
        "  capsurf fetch [--dump <fmt>] [--screenshot <file>] [--eval <js>] [-o <file>] [--layout] <url>\n\n" ++
        "Options:\n" ++
        "  --dump <fmt>, --dump=<fmt>         Dump format: markdown, md, html, text, semantic,\n" ++
        "                                     semantic_tree_text, json, semantic_tree,\n" ++
        "                                     semantic_tree_json, ax, screenshot,\n" ++
        "                                     screenshot_full, screenshot-full, pdf\n" ++
        "  --screenshot [file]                Capture viewport PNG screenshot (also --screenshot=<file>)\n" ++
        "  --eval <js>                        Evaluate JavaScript expression on the loaded page\n" ++
        "  -o, --output <file>                Write dump/screenshot/eval output to file\n" ++
        "  --layout                           Enable on-demand FrozenLayoutSnapshot geometry\n" ++
        "  --resource                         Fetch optional image/font/media resources\n" ++
        "  --daemon                           Run multi-tab daemon server\n" ++
        "  --socket <path>                    Set daemon Unix socket path\n" ++
        "  --max-tabs <n>                     Set max concurrent daemon tabs (default: 16)\n" ++
        "  --tab-mem-mb <n>                   Set per-tab memory limit in MB (default: 25)\n" ++
        "  --tab-timeout-ms <ms>              Set per-tab timeout in ms (default: 30000)\n" ++
        "  --remote-debugging-port=<port>     Set CDP remote debugging port (default: 9222)\n" ++
        "  --remote-debugging-address=<ip>    Set listen address (default: 127.0.0.1)\n" ++
        "  --window-size=<width>,<height>     Set viewport resolution (default: 1280,720)\n" ++
        "  --user-data-dir=<dir>              Set profile directory path\n" ++
        "  --headless                         Run in headless mode (default: true)\n" ++
        "  --no-sandbox, --disable-gpu        Standard Chromium flags (gracefully accepted)\n" ++
        "  --demo                             Run built-in multi-milestone self-check demo\n" ++
        "  -v, --version                      Print CapSurf engine version\n" ++
        "  -h, --help                         Show this help message\n\n",
        .{},
    );
}

fn readLocalFileAlloc(allocator: std.mem.Allocator, path: []const u8): ([]u8)! {
    if (path.len == 0 || path.len >= 4095) return error.PathTooLong;
    let path_buf: [4096]u8 = [0; 4096];
    std.mem.copyForwards(u8, path_buf[0..path.len], path);
    path_buf[path.len] = 0;
    const path_ptr = unsafe { @as([*:0]const u8, @ptrCast(&path_buf)) };
    const fd = std.c.open(path_ptr, .{});
    if (fd < 0) return error.FileOpenFailed;
    defer * = std.c.close(fd);

    let out = OwnedBytes.init(allocator);
    let chunk: [8192]u8 = [0; 8192];
    while (true) {
        const n = std.c.read(fd, &chunk, chunk.len);
        if (n <= 0) break;
        const un: usize = @intCast(n);
        out.appendSlice(chunk[0..un])?;
        if (out.len > 16 * 1024 * 1024) break;
    }
    return out.toOwnedSlice();
}

fn writeStdoutAll(data: []const u8) {
    let off: usize = 0;
    while (off < data.len) {
        const n = std.c.write(1, data.ptr + off, data.len - off);
        if (n <= 0) break;
        off += @as(usize, @intCast(n));
    }
}

fn writeOutputTarget(output_file: []const u8, data: []const u8, append_nl_for_stdout: bool) {
    if (output_file.len > 0 && output_file.len < 4095) {
        let path_buf: [4096]u8 = [0; 4096];
        std.mem.copyForwards(u8, path_buf[0..output_file.len], output_file);
        path_buf[output_file.len] = 0;
        const path_ptr = unsafe { @as([*:0]const u8, @ptrCast(&path_buf)) };
        const fd = std.c.open(path_ptr, .{ .ACCMODE = .WRONLY, .CREAT = true, .TRUNC = true }, @as(std.c.mode_t, 0o644));
        if (fd < 0) {
            std.debug.print("[CapSurf Output Error] Cannot open {s} for writing\n", .{output_file});
            return;
        }
        defer * = std.c.close(fd);
        let off: usize = 0;
        while (off < data.len) {
            const n = std.c.write(fd, data.ptr + off, data.len - off);
            if (n <= 0) break;
            off += @as(usize, @intCast(n));
        }
        return;
    }
    writeStdoutAll(data);
    if (append_nl_for_stdout && (data.len == 0 || data[data.len - 1] != '\n')) {
        writeStdoutAll("\n");
    }
}

fn runFetch(opts: CliOptions)! {
    const allocator = std.heap.page_allocator;
    let actor = PageActor.init(
        allocator,
        @as(f32, @floatFromInt(opts.window_width)),
        @as(f32, @floatFromInt(opts.window_height)),
    )?;
    defer actor.deinit();

    const r_lp = actor.handleCommand(allocator, PageCommand{ set_layout_policy: opts.layout_policy });
    * = r_lp;
    const r_rp = actor.handleCommand(allocator, PageCommand{ set_resource_policy: opts.resource_policy });
    * = r_rp;

    let owned_html: ([]u8)? = null;
    defer {
        if (buf := owned_html) {
            // Frees buffer returned by readLocalFileAlloc (cross-call ownership).
            unsafe { allocator.free(buf); }
        }
    }
    let http_owned = OwnedBytes.init(allocator);

    let html_slice: []const u8 = "";
    if (std.mem.startsWith(u8, opts.url, "data:text/html,")) {
        html_slice = opts.url["data:text/html,".len..];
    } else if (std.mem.startsWith(u8, opts.url, "file://")) {
        const path = opts.url["file://".len..];
        const data = readLocalFileAlloc(allocator, path) catch |e| {
            std.debug.print("[CapSurf Fetch Error] Cannot read file {s}: {any}\n", .{ path, e });
            return;
        };
        owned_html = data;
        html_slice = data;
    } else {
        let server = CdpServer.init(allocator, 0) catch |e| {
            std.debug.print("[CapSurf Fetch Error] Failed initializing session: {any}\n", .{e});
            return;
        };
        defer server.deinit();
        server.session.viewport_width = @as(f32, @floatFromInt(opts.window_width));
        server.session.viewport_height = @as(f32, @floatFromInt(opts.window_height));
        const http_cap: usize = 4 * 1024 * 1024;
        http_owned.reserve(http_cap)?;
        const http_buf = http_owned.buf[0..http_cap];
        const res = HttpLoader.fetchDocument(server.session, opts.url, http_buf, 0) catch |e| {
            std.debug.print("[CapSurf Fetch Error] Failed to fetch URL {s}: {any}\n", .{ opts.url, e });
            return;
        };
        html_slice = res.html;
    }

    const r_load = actor.handleCommand(allocator, PageCommand{ set_content: html_slice });
    switch (r_load) {
        .failure => |err_info| {
            std.debug.print("[CapSurf Fetch Error] {s}\n", .{err_info.message});
            return;
        },
        else => {},
    }

    // Optional --eval execution before --dump (mutations persist on actor.doc)
    if (opts.eval_expr.len > 0) {
        let eval_layout = LayoutTree.init(
            allocator,
            @as(f32, @floatFromInt(opts.window_width)),
            @as(f32, @floatFromInt(opts.window_height)),
        )?;
        defer eval_layout.deinit();

        let rt = JsRuntime.init(32 * 1024 * 1024, 200000)?;
        defer rt.deinit();
        let ctx = rt.createContext()?;
        defer ctx.deinit();
        * = mountDom(&ctx, &actor.doc, &eval_layout)?;

        const eval_val = ctx.eval(opts.eval_expr);
        defer ctx.freeValue(eval_val);
        ctx.drainJobs();

        if (opts.dump_format == DumpFormat.none) {
            const eval_str = ctx.toCString(eval_val);
            // Frees C-allocated string returned by QuickJS ctx.toCString().
            defer unsafe { std.heap.c_allocator.free(eval_str); }
            writeOutputTarget(opts.output_file, eval_str, true);
            return;
        }
        actor.invalidateLayout();
    }

    // Optional --wait-selector check
    if (opts.wait_selector.len > 0) {
        if (Matcher.querySelector(&actor.doc, opts.wait_selector) == NULL_NODE) {
            std.debug.print("[CapSurf Fetch Error] Selector not found: {s}\n", .{opts.wait_selector});
            return;
        }
    }

    const fmt = if (opts.dump_format == DumpFormat.none) DumpFormat.markdown else opts.dump_format;
    if (fmt == DumpFormat.screenshot || fmt == DumpFormat.screenshot_full || fmt == DumpFormat.pdf) {
        let sheet = StyleSheet.parse("", @as(f32, @floatFromInt(opts.window_width)), false);
        const node_count = @max(@as(usize, 1), actor.doc.nodeCount());
        let styles_vec = ManagedVec<ComputedStyle>.init(allocator);
        styles_vec.reserve(node_count)?;
        let si: usize = 0;
        while (si < node_count) : (si += 1) {
            styles_vec.push(ComputedStyle{})?;
        }
        let styles = styles_vec.asMutSlice();
        Cascade.computeStyles(&actor.doc, &sheet, styles[0..actor.doc.nodeCount()], 16.0);

        let layout = LayoutTree.init(
            allocator,
            @as(f32, @floatFromInt(opts.window_width)),
            @as(f32, @floatFromInt(opts.window_height)),
        )?;
        defer layout.deinit();
        layout.computeLayout(&actor.doc, styles[0..actor.doc.nodeCount()])?;

        if (fmt == DumpFormat.pdf) {
            comptime if (BuildProfile.ENABLE_PDF_PRINT) {
                const pdf_bytes = renderPdfWithDocAlloc(allocator, &actor.doc, styles[0..actor.doc.nodeCount()], &layout, 1, 612.0, 792.0)?;
                // Frees slice returned by renderPdfWithDocAlloc().
                defer unsafe { allocator.free(pdf_bytes); }
                writeOutputTarget(opts.output_file, pdf_bytes, false);
                return;
            } else {
                std.debug.print("[CapSurf Fetch Error] PDF export is disabled in lite profile\n", .{});
                return error.PdfDisabledInLiteProfile;
            }
        }

        let rects_vec = ManagedVec<Rect>.init(allocator);
        rects_vec.reserve(node_count)?;
        let ri: usize = 0;
        while (ri < node_count) : (ri += 1) {
            rects_vec.push(layout.getBoundingClientRect(@as(u32, @intCast(ri))))?;
        }
        let rects = rects_vec.asSlice();
        const png_bytes = renderDocumentToPng(
            allocator,
            &actor.doc,
            styles[0..actor.doc.nodeCount()],
            rects[0..actor.doc.nodeCount()],
            ScreenshotOptions{ viewport_w: opts.window_width, viewport_h: opts.window_height },
        )?;
        // Frees slice returned by renderDocumentToPng().
        defer unsafe { allocator.free(png_bytes); }
        writeOutputTarget(opts.output_file, png_bytes, false);
        return;
    }

    const r_dump = actor.handleCommand(allocator, PageCommand{
        dump: DumpPayload{ format: fmt, with_frames: opts.with_frames },
    });
    switch (r_dump) {
        .text => |t| {
            // Frees buffer returned by PageActor.handleCommand().
            defer unsafe { allocator.free(t.content); }
            writeOutputTarget(opts.output_file, t.content, true);
        },
        .failure => |err_info| {
            std.debug.print("[CapSurf Dump Error] {s}\n", .{err_info.message});
        },
        else => {},
    }
}

pub fn runDemo() {
    std.debug.print("==================================================================\n", .{});
    std.debug.print(" CapSurf: Million-Agent Native Headless Browser in CP (Self-Check)\n", .{});
    std.debug.print("==================================================================\n", .{});
    std.debug.print("[Milestone 1] Arena DOM (u32) + cap:css Selectors + 64-bit Cascade + Layout\n", .{});
    std.debug.print("[Milestone 2] HTML5 Tokenizer (80 states) + TreeBuilder (AAA, Foster)\n", .{});
    std.debug.print("[Milestone 3] QuickJS-NG Engine Binding + DOM API Mounting + Preemption\n", .{});
    std.debug.print("[Milestone 4] CDP Protocol Server + AXTree Semantics + WebMCP Tool Reflection\n", .{});

    let doc = Document.init(std.heap.page_allocator) catch unreachable;
    defer doc.deinit();

    const sample_html =
        "<!DOCTYPE html>" ++
        "<html><head><title>CapSurf Demo</title></head>" ++
        "<body>" ++
        "  <div id=\"app\" style=\"display: flex; width: 600px; height: 100px; padding: 10px;\">" ++
        "    <button id=\"btn-run\" class=\"btn action\" style=\"width: 120px; height: 40px;\">Launch Agent</button>" ++
        "  </div>" ++
        "</body></html>";

    doc.parseHtml(sample_html) catch unreachable;

    const btn = doc.getElementById("btn-run");
    const q_title = Matcher.querySelector(&doc, "head > title");
    const title_text = doc.getTextContent(doc.getFirstChild(q_title));

    std.debug.print("[Demo Parsed] Page Title: \"{s}\", Target Button NodeId: {}\n", .{ title_text, btn });

    const css_text =
        "* { box-sizing: border-box; margin: 0; padding: 0; }\n" ++
        "#app { display: flex; flex-direction: row; padding: 10px; width: 600px; height: 100px; }\n" ++
        "#btn-run { width: 120px; height: 40px; }\n";

    // StyleSheet is heap-allocated to avoid overflowing the thread stack.
    let sheet_ptr = unsafe { std.heap.page_allocator.create(StyleSheet) } catch unreachable;
    defer {
        sheet_ptr.deinit();
        unsafe { std.heap.page_allocator.destroy(sheet_ptr); }
    }
    sheet_ptr.* = StyleSheet.parse(css_text, 800.0, false);

    const style_count = @max(@as(usize, 1), doc.nodeCount());
    let styles_vec = ManagedVec<ComputedStyle>.init(std.heap.page_allocator);
    styles_vec.reserve(style_count) catch unreachable;
    let si: usize = 0;
    while (si < style_count) : (si += 1) {
        styles_vec.push(ComputedStyle{}) catch unreachable;
    }
    let styles = styles_vec.asMutSlice();
    Cascade.computeStyles(&doc, sheet_ptr, styles[0..doc.nodeCount()], 16.0);

    let layout = LayoutTree.init(std.heap.page_allocator, 800.0, 600.0) catch unreachable;
    defer layout.deinit();
    layout.computeLayout(&doc, styles[0..doc.nodeCount()]) catch unreachable;

    const btn_rect = layout.getBoundingClientRect(btn);
    std.debug.print(
        "[Demo Layout] Button Screen Rect: x={d:.1}, y={d:.1}, w={d:.1}, h={d:.1}, visible={}\n",
        .{ btn_rect.x, btn_rect.y, btn_rect.width, btn_rect.height, btn_rect.visible },
    );

    let rt = JsRuntime.init(32 * 1024 * 1024, 100000) catch unreachable;
    defer rt.deinit();

    let ctx = rt.createContext() catch unreachable;
    defer ctx.deinit();

    * = mountDom(&ctx, &doc, &layout) catch unreachable;

    const js_demo =
        "console.log('[JS Log] Hello from QuickJS inside CapSurf!');\n" ++
        "const btn = document.getElementById('btn-run');\n" ++
        "const r = btn.getBoundingClientRect();\n" ++
        "console.log('[JS Log] Button Rect via JS getBoundingClientRect():', r.width + 'x' + r.height + '@' + r.left + ',' + r.top);\n" ++
        "btn.setAttribute('data-agent-active', 'true');\n" ++
        "console.log('[JS Log] Set data-agent-active =', btn.getAttribute('data-agent-active'));\n";

    const demo_val = ctx.eval(js_demo);
    defer ctx.freeValue(demo_val);

    std.debug.print("Status: Self-Check Complete (100% Native Evaluated).\n", .{});
}

pub fn main()! {
    ensureMinStackLimit(64 * 1024 * 1024);
    const opts = CliOptions.parseFromProcess();
    if (opts.wba_jwk.len > 0 || opts.wba_signature_agent.len > 0) {
        setGlobalWbaConfig(opts.wba_jwk, opts.wba_signature_agent);
    }

    if (opts.show_help) {
        printUsage();
        return;
    }

    if (opts.show_version) {
        std.debug.print("CapSurf 1.0.0 (Native CP, Million-Agent Headless Engine)\n", .{});
        return;
    }

    if (opts.is_demo || opts.mode == CliMode.demo) {
        runDemo();
        return;
    }

    if (opts.mode == CliMode.fetch) {
        runFetch(opts)?;
        return;
    }

    if (opts.mode == CliMode.daemon) {
        runDaemon(opts)?;
        return;
    }

    // Start CapSurf Native CDP Headless Browser Server
    let server = CdpServer.init(std.heap.page_allocator, opts.port) catch |e| {
        std.debug.print("[CapSurf Error] Failed to initialize CDP server on port {d}: {any}\n", .{ opts.port, e });
        return;
    };
    defer server.deinit();

    // Configure viewport if customized
    server.session.viewport_width = @as(f32, @floatFromInt(opts.window_width));
    server.session.viewport_height = @as(f32, @floatFromInt(opts.window_height));

    server.start() catch |e| {
        std.debug.print("[CapSurf Error] Failed to bind/start server on port {d}: {any}\n", .{ opts.port, e });
        return;
    };

    // Standard Chromium DevTools discovery string required by Playwright / Puppeteer
    std.debug.print("DevTools listening on ws://{s}:{d}/devtools/browser/capsurf-browser-001\n", .{ opts.address, opts.port });

    // Run Accept Loop until stopped
    * = server.runAcceptLoop() catch {};
}
