import {
    CdpClient,
    checkCase,
    shouldRunCase,
    extractJsonF64,
    extractJsonI64,
    sleepMs,
} from "./batch54_helpers";

const FIXTURE: []const u8 = "https://ks.invalid/__fixtures/shaping-metrics.html";
const FIXTURE_CANVAS: []const u8 = "https://ks.invalid/__fixtures/shaping-metrics.html?canvas=1";

struct ShapingMetrics {
    r: f64,
    b: f64,
    i: f64,
    s: f64,
    m: f64,
    l: f64,
    wasm_delta_bytes: i64,
}

fn measureSession(client: *CdpClient, fixture_url: []const u8): (ShapingMetrics)? {
    if (!client.gotoLoad(fixture_url, 60000)) return null;
    const obj_res = client.evaluate(
        "({" ++
        "  wr: document.getElementById('r').getBoundingClientRect().width," ++
        "  wb: document.getElementById('b').getBoundingClientRect().width," ++
        "  wi: document.getElementById('i').getBoundingClientRect().width," ++
        "  ws: document.getElementById('s').getBoundingClientRect().width," ++
        "  wm: document.getElementById('m').getBoundingClientRect().width," ++
        "  wl: document.getElementById('l').getBoundingClientRect().width" ++
        "})",
    ) catch return null;
    defer client.alloc.free(obj_res);

    const wr = extractJsonF64(obj_res, "wr") orelse return null;
    const wb = extractJsonF64(obj_res, "wb") orelse return null;
    const wi = extractJsonF64(obj_res, "wi") orelse return null;
    const ws = extractJsonF64(obj_res, "ws") orelse return null;
    const wm = extractJsonF64(obj_res, "wm") orelse return null;
    const wl = extractJsonF64(obj_res, "wl") orelse return null;

    let params_buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"targetId\":\"{s}\"}}",
        .{client.targetId()},
    ) catch return null;
    const stats_res = client.send("Kitesurf.getMemoryStats", params) catch return null;
    defer client.alloc.free(stats_res);

    const delta = extractJsonI64(stats_res, "wasmDeltaBytes") orelse return null;
    if (delta <= 0) return null;

    return ShapingMetrics{
        r: wr,
        b: wb,
        i: wi,
        s: ws,
        m: wm,
        l: wl,
        wasm_delta_bytes: delta,
    };
}

fn approxEqual(a: f64, b: f64): bool {
    const diff = a - b;
    const abs_d = if (diff < 0.0) -diff else diff;
    return abs_d < 0.0001;
}

fn widthsEqual(a: ShapingMetrics, b: ShapingMetrics): bool {
    return approxEqual(a.r, b.r) &&
        approxEqual(a.b, b.b) &&
        approxEqual(a.i, b.i) &&
        approxEqual(a.s, b.s) &&
        approxEqual(a.m, b.m) &&
        approxEqual(a.l, b.l);
}

fn runFull(alloc: std.mem.Allocator, port: u16, dir: []const u8): (ShapingMetrics)? {
    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_pixel_free_shaping_fonts] full launch error: {any}\n", .{e});
        return null;
    };
    defer client.deinit();
    defer client.close();
    return measureSession(*client, FIXTURE_CANVAS);
}

fn runLazy(alloc: std.mem.Allocator, port: u16, dir: []const u8): (ShapingMetrics)? {
    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_pixel_free_shaping_fonts] lazy launch error: {any}\n", .{e});
        return null;
    };
    defer client.deinit();
    defer client.close();
    return measureSession(*client, FIXTURE);
}

fn runPixelFree(alloc: std.mem.Allocator, port: u16, dir: []const u8): (ShapingMetrics)? {
    let client = CdpClient.launchSkipRaster(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_pixel_free_shaping_fonts] pixelFree launch error: {any}\n", .{e});
        return null;
    };
    defer client.deinit();
    defer client.close();
    return measureSession(*client, FIXTURE);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    if (shouldRunCase(case_filter, "font modes shape identically; Lazy and PixelFree heaps stay small")) {
        let ok = false;
        if (full := runFull(alloc, port, dir)) {
            sleepMs(100);
            if (lazy := runLazy(alloc, port, dir)) {
                sleepMs(100);
                if (pixel_free := runPixelFree(alloc, port, dir)) {
                    const pos_widths = full.r > 0.0 && full.b > 0.0 && full.i > 0.0 &&
                        full.s > 0.0 && full.m > 0.0 && full.l > 0.0;
                    const bold_wider = full.b > full.r;
                    const same_lazy = widthsEqual(lazy, full);
                    const same_pf = widthsEqual(pixel_free, full);
                    const small_lazy = lazy.wasm_delta_bytes < full.wasm_delta_bytes - 2_000_000;
                    const small_pf = pixel_free.wasm_delta_bytes < full.wasm_delta_bytes - 2_000_000;
                    ok = pos_widths && bold_wider && same_lazy && same_pf && small_lazy && small_pf;
                }
            }
        }
        checkCase(
            "e2e_pixel_free_shaping_fonts",
            *passed,
            *failed,
            "font modes shape identically; Lazy and PixelFree heaps stay small",
            ok,
        );
    }

    std.debug.print("[e2e_pixel_free_shaping_fonts] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
