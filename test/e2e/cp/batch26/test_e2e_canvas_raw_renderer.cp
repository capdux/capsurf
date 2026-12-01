import {
    CdpClient,
    checkCase,
    shouldRunCase,
    decodePng,
    extractJsonString,
} from "./batch26_helpers";

fn pixelEquals(rgba: []const u8, width: u32, x: u32, y: u32, r: u8, g: u8, b: u8, a: u8): bool {
    const idx = (@as(usize, y) * @as(usize, width) + @as(usize, x)) * 4;
    if (idx + 3 >= rgba.len) return false;
    return rgba[idx] == r && rgba[idx + 1] == g && rgba[idx + 2] == b && rgba[idx + 3] == a;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_canvas_raw_renderer] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "renderer canvas pixels survive full, clipped, and interleaved external records")) {
        let ok = client.setViewport(64, 64);
        if (ok) {
            ok = client.setContent(
                "<!doctype html><style>body{margin:0}canvas{display:block}</style>" ++
                "<canvas width=64 height=64></canvas><script>" ++
                "const ctx = document.querySelector('canvas').getContext('2d');" ++
                "ctx.fillStyle = '#ff0000'; ctx.fillRect(0, 0, 64, 64);" ++
                "ctx.fillStyle = '#0000ff'; ctx.fillRect(32, 0, 32, 64);" ++
                "</script>",
            );
        }

        let full_rgba: ([]u8)? = null;
        defer if (buf := full_rgba) alloc.free(buf);

        if (ok) {
            if (shot := client.captureScreenshotPng(alloc)) {
                defer alloc.free(shot);
                if (full := decodePng(alloc, shot)) {
                    full_rgba = full.rgba;
                    ok = full.width == 64 && full.height == 64 &&
                        pixelEquals(full.rgba, 64, 16, 16, 255, 0, 0, 255) &&
                        pixelEquals(full.rgba, 64, 48, 16, 0, 0, 255, 255);
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        let first_reply: ([]u8)? = null;
        defer if (r := first_reply) alloc.free(r);
        let first_scene: []const u8 = "";
        let first_batch: []const u8 = "";

        if (ok) {
            if (reply := client.send("Kitesurf.recordScene", "{\"inlineResources\":true}") catch null) {
                first_reply = reply;
                const s = extractJsonString(reply, "sceneB64") orelse "";
                const b = extractJsonString(reply, "resourceBatchB64") orelse "";
                if (s.len > 0 && b.len > 0) {
                    first_scene = s;
                    first_batch = b;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        if (ok) {
            if (cshot := client.captureClippedScreenshotPng(alloc, 32, 0, 32, 32)) {
                defer alloc.free(cshot);
                if (clipped := decodePng(alloc, cshot)) {
                    defer alloc.free(clipped.rgba);
                    ok = clipped.width == 32 && clipped.height == 32 &&
                        pixelEquals(clipped.rgba, 32, 16, 16, 0, 0, 255, 255);
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        if (ok) {
            if (reply2 := client.send("Kitesurf.recordScene", "{\"inlineResources\":true}") catch null) {
                defer alloc.free(reply2);
                const s2 = extractJsonString(reply2, "sceneB64") orelse "";
                const b2 = extractJsonString(reply2, "resourceBatchB64") orelse "";
                ok = std.mem.eql(u8, s2, first_scene) && std.mem.eql(u8, b2, first_batch);
            } else {
                ok = false;
            }
        }

        if (ok) {
            if (ashot := client.captureScreenshotPng(alloc)) {
                defer alloc.free(ashot);
                if (after := decodePng(alloc, ashot)) {
                    defer alloc.free(after.rgba);
                    if (prev := full_rgba) {
                        ok = std.mem.eql(u8, after.rgba, prev);
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        checkCase(
            "e2e_canvas_raw_renderer",
            *passed,
            *failed,
            "renderer canvas pixels survive full, clipped, and interleaved external records",
            ok,
        );
    }

    std.debug.print("[e2e_canvas_raw_renderer] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
