import { CdpClient, checkCase, shouldRunCase, decodePngAndRedBbox, Bbox } from "./batch19_helpers";

fn buildHtml(alloc: std.mem.Allocator, clip_css: []const u8, box_css: []const u8): ([]u8)? {
    let buf: std.ArrayList(u8) = .empty;
    buf.appendSlice(alloc,
        "<!doctype html><meta charset=\"utf-8\"><style>" ++
        "html, body, .clip { margin: 0; height: 100% }" ++
        "body { background: #fff }" ++
        ".clip { "
    ) catch return null;
    buf.appendSlice(alloc, clip_css) catch return null;
    buf.appendSlice(alloc, " } .box { background: #e00; ") catch return null;
    buf.appendSlice(alloc, box_css) catch return null;
    buf.appendSlice(alloc, " }</style><div class=\"clip\"><div class=\"box\"></div></div>") catch return null;
    return buf.toOwnedSlice(alloc) catch null;
}

fn paintBbox(client: *CdpClient, alloc: std.mem.Allocator, clip_css: []const u8, box_css: []const u8): (Bbox)? {
    const html = buildHtml(alloc, clip_css, box_css) orelse return null;
    defer alloc.free(html);
    if (!client.setContent(html)) return null;
    const png = client.captureScreenshotPng(alloc) orelse return null;
    defer alloc.free(png);
    return decodePngAndRedBbox(alloc, png);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_abspos_escapes_overflow_clip] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const abs_css = "position: absolute; left: 0; top: 0; width: 300px; height: 40px";
    const pinned_css = "position: absolute; inset: 0";
    const fixed_css = "position: fixed; left: 0; top: 0; width: 300px; height: 40px";

    if (shouldRunCase(case_filter, "an-abspos-box-escapes-a-static-ancestors-overflow-clip")) {
        let ok = client.setViewport(400, 200);
        if (ok) {
            if (b1 := paintBbox(*client, alloc, "width: 120px; overflow: hidden", abs_css)) {
                ok = ok && (b1.x == 0 && b1.w == 300);
            } else {
                ok = false;
            }
        }
        if (ok) {
            if (b2 := paintBbox(*client, alloc, "width: 120px; overflow: hidden", pinned_css)) {
                ok = ok && (b2.x == 0 && b2.y == 0 && b2.w == 400 && b2.h == 200);
            } else {
                ok = false;
            }
        }
        if (ok) {
            if (b3 := paintBbox(*client, alloc, "width: 120px; overflow: hidden; position: relative", abs_css)) {
                ok = ok && (b3.w == 120);
            } else {
                ok = false;
            }
        }
        if (ok) {
            if (b4 := paintBbox(*client, alloc, "width: 120px; overflow: hidden", "width: 300px; height: 40px")) {
                ok = ok && (b4.w == 120);
            } else {
                ok = false;
            }
        }
        if (ok) {
            if (b5 := paintBbox(*client, alloc, "width: 120px; overflow: hidden", fixed_css)) {
                ok = ok && (b5.w == 300);
            } else {
                ok = false;
            }
        }
        if (ok) {
            if (b6 := paintBbox(*client, alloc, "width: 120px", abs_css)) {
                ok = ok && (b6.w == 300);
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_abspos_escapes_overflow_clip",
            *passed,
            *failed,
            "an-abspos-box-escapes-a-static-ancestors-overflow-clip",
            ok,
        );
    }

    std.debug.print("[e2e_abspos_escapes_overflow_clip] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
