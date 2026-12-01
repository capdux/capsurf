import { CdpClient, checkCase, shouldRunCase, decodePng } from "./batch43_helpers";

fn buildLayerBudgetHtml(alloc: std.mem.Allocator): ([]u8)? {
    let html: std.ArrayList(u8) = .empty;
    errdefer html.deinit(alloc);

    const head =
        "<!doctype html>\n" ++
        "<html>\n" ++
        "<head><meta charset=\"utf-8\" /><title>layer budget</title>\n" ++
        "<style>\n" ++
        "  body { margin: 0; background: #fff }\n" ++
        "  .sr { position: absolute; top: 10px; left: 10px; width: 1px; height: 1px;\n" ++
        "        overflow: hidden; clip: rect(0, 0, 0, 0); clip-path: inset(50%);\n" ++
        "        font: 16px monospace; color: #f0f; white-space: pre }\n" ++
        "</style>\n" ++
        "</head>\n" ++
        "<body>\n";
    html.appendSlice(alloc, head) catch return null;

    let i: u32 = 0;
    while (i < 1400) : (i += 1) {
        let line_buf: [64]u8 = undefined;
        const line = std.fmt.bufPrint(&line_buf, "<span class=\"sr\">HIDDEN LABEL {d}</span>\n", .{i}) catch return null;
        html.appendSlice(alloc, line) catch return null;
    }

    html.appendSlice(alloc, "</body>\n</html>") catch return null;
    return html.toOwnedSlice(alloc) catch null;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_layer_budget] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "clips-still-honoured-past-1024-sibling-clipped-boxes")) {
        let ok = false;
        if (html := buildLayerBudgetHtml(alloc)) {
            defer alloc.free(html);
            if (client.setViewport(600, 300) && client.setContent(html)) {
                const spans = client.evalI64("document.querySelectorAll('.sr').length") orelse 0;
                if (spans > 1024) {
                    if (png := client.captureScreenshotPng(alloc)) {
                        defer alloc.free(png);
                        if (img := decodePng(alloc, png)) {
                            let decoded = img;
                            defer decoded.deinit(alloc);
                            let magenta: u32 = 0;
                            let idx: usize = 0;
                            while (idx + 3 < decoded.data.len) : (idx += 4) {
                                const r = decoded.data[idx];
                                const g = decoded.data[idx + 1];
                                const b = decoded.data[idx + 2];
                                if (r > 150 && g < 80 && b > 150) {
                                    magenta += 1;
                                }
                            }
                            ok = magenta == 0;
                        }
                    }
                }
            }
        }
        checkCase("e2e_layer_budget", *passed, *failed, "clips-still-honoured-past-1024-sibling-clipped-boxes", ok);
    }

    std.debug.print("[e2e_layer_budget] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
