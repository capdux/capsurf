import {
    CdpClient,
    checkCase,
    shouldRunCase,
    sleepMs,
    pngBlackBbox,
    extractJsonInt,
} from "./batch35_helpers";

const HTML_DOTS: []const u8 =
    "<!doctype html>" ++
    "<meta charset=\"utf-8\">" ++
    "<style>" ++
    "  body { margin: 0; background: #fff }" ++
    "  .dots { height: 3000px; width: 400px;" ++
    "          background: radial-gradient(#000 2px, transparent 2px) 0 0 / 8px 8px }" ++
    "</style>" ++
    "<div class=\"dots\"></div>";

const HTML_VIEWPORT_DOTS: []const u8 =
    "<!doctype html><style>" ++
    "  html, body { margin: 0; height: 100% }" ++
    "  body { background: #fff radial-gradient(#000 2px, transparent 2px) 0 0 / 8px 8px }" ++
    "</style>";

const RENDERER_WASM_LIMIT: i64 = 96 * 1024 * 1024;

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_gradient_tile_count] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a repeating gradient with thousands of tiles still paints")) {
        let ok = false;
        if (client.setViewport(400, 200) && client.setContent(HTML_DOTS)) {
            sleepMs(50);
            if (top_png := client.captureScreenshotPng(alloc)) {
                defer alloc.free(top_png);
                if (dots := pngBlackBbox(alloc, top_png, 0, 200)) {
                    if (dots.w > 390 && dots.h > 190) {
                        const eval_res = client.evaluate("window.scrollTo(0, 2000)") catch "";
                        defer alloc.free(eval_res);
                        sleepMs(50);
                        if (scrolled_png := client.captureScreenshotPng(alloc)) {
                            defer alloc.free(scrolled_png);
                            if (later := pngBlackBbox(alloc, scrolled_png, 0, 200)) {
                                ok = later.h > 190;
                            }
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_gradient_tile_count",
            *passed,
            *failed,
            "a repeating gradient with thousands of tiles still paints",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a dot pattern across the whole viewport paints in bounded memory")) {
        let ok = false;
        if (client.setViewport(1440, 900) && client.setContent(HTML_VIEWPORT_DOTS)) {
            sleepMs(50);
            if (png := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png);
                if (dots := pngBlackBbox(alloc, png, 0, 900)) {
                    if (dots.w > 1430 && dots.h > 890) {
                        const info = client.send("Kitesurf.getRendererInfo", "{}") catch "";
                        defer alloc.free(info);
                        if (frames := extractJsonInt(info, "framesRendered")) {
                            if (wasm_bytes := extractJsonInt(info, "rendererWasmBytes")) {
                                ok = frames >= 1 && wasm_bytes < RENDERER_WASM_LIMIT;
                            }
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_gradient_tile_count",
            *passed,
            *failed,
            "a dot pattern across the whole viewport paints in bounded memory",
            ok,
        );
    }

    std.debug.print("[e2e_gradient_tile_count] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
