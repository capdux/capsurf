import {
    CdpClient,
    Bbox,
    checkCase,
    shouldRunCase,
    sleepMs,
    extractJsonString,
    decodePngBboxInRange,
} from "./batch21_helpers";

const FIXTURE_URL = "https://ks.invalid/__fixtures/webfont.html";

struct RectY {
    top: i32,
    bottom: i32,
}

fn rectOf(client: *CdpClient, id: []const u8): (RectY)? {
    let expr_buf: [256]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "(() => {{ const el = document.getElementById('{s}'); if (!el) return 'missing'; const r = el.getBoundingClientRect(); if (typeof r.top !== 'number' || typeof r.bottom !== 'number') return 'bad'; return Math.floor(r.top) + '|' + Math.ceil(r.bottom); }})()",
        .{id},
    ) catch return null;
    const res = client.evaluate(expr) catch return null;
    defer client.alloc.free(res);

    const val = extractJsonString(res, "value") orelse return null;
    let it = std.mem.splitScalar(u8, val, '|');
    const s1 = it.next() orelse return null;
    const s2 = it.next() orelse return null;
    return RectY{
        top: std.fmt.parseInt(i32, s1, 10) catch return null,
        bottom: std.fmt.parseInt(i32, s2, 10) catch return null,
    };
}

fn redInkIn(alloc: std.mem.Allocator, client: *CdpClient, y0: i32, y1: i32): (Bbox)? {
    sleepMs(400);
    const png = client.captureScreenshotPng(alloc) orelse return null;
    defer alloc.free(png);
    return decodePngBboxInRange(alloc, png, y0, y1, 0);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_author_webfont_custody] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "author-font custody survives ack, relaunch and late canvas")) {
        let ok = false;
        if (client.setViewport(600, 400) && client.navigate(FIXTURE_URL)) {
            if (client.waitForTitle("FONTSETTLED", 20000)) {
                if (wf := rectOf(*client, "wf")) {
                    if (first := redInkIn(alloc, *client, wf.top, wf.bottom)) {
                        if (first.w > 80) {
                            if (second := redInkIn(alloc, *client, wf.top, wf.bottom)) {
                                if (second.w == first.w && second.h == first.h) {
                                    let disposed = false;
                                    if (dres := client.send("Kitesurf.disposeRenderer", "{}") catch null) {
                                        alloc.free(dres);
                                        disposed = true;
                                    }
                                    if (disposed) {
                                        if (third := redInkIn(alloc, *client, wf.top, wf.bottom)) {
                                            if (third.w == first.w && third.h == first.h) {
                                                if (eres := client.evaluate("window.__drawBrandCanvas()") catch null) {
                                                    alloc.free(eres);
                                                    if (client.waitForTitle("BRANDDRAWN", 20000)) {
                                                        if (brand := rectOf(*client, "brand")) {
                                                            if (canvas_ink := redInkIn(alloc, *client, brand.top, brand.bottom)) {
                                                                ok = canvas_ink.w > 80;
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_author_webfont_custody",
            *passed,
            *failed,
            "author-font custody survives ack, relaunch and late canvas",
            ok,
        );
    }

    std.debug.print("[e2e_author_webfont_custody] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
