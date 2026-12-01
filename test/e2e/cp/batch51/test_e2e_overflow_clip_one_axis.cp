import {
    CdpClient,
    checkCase,
    shouldRunCase,
    decodePng,
} from "./batch51_helpers";

fn paintBbox(
    client: *CdpClient,
    alloc: std.mem.Allocator,
    overflow: []const u8,
    exp_x: u32,
    exp_y: u32,
    exp_w: u32,
    exp_h: u32,
): bool {
    let html_buf: [512]u8 = undefined;
    const html = std.fmt.bufPrint(
        &html_buf,
        "<!doctype html>\n<meta charset=\"utf-8\">\n<style>\n" ++
        "  body {{ margin: 0; background: #fff }}\n" ++
        "  .clip {{ width: 100px; height: 50px; {s} }}\n" ++
        "  .child {{ width: 300px; height: 150px; background: #e00 }}\n" ++
        "</style>\n<div class=\"clip\"><div class=\"child\"></div></div>",
        .{overflow},
    ) catch return false;

    if (!client.setContent(html)) return false;
    const png_bytes = client.captureScreenshotPng(alloc) orelse return false;
    defer alloc.free(png_bytes);
    const decoded = decodePng(alloc, png_bytes) orelse return false;
    defer decoded.deinit(alloc);
    const box = decoded.bboxRed(0, 200) orelse return false;
    return box.x == exp_x && box.y == exp_y && box.w == exp_w && box.h == exp_h;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_overflow_clip_one_axis] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "overflow: clip on one axis clips that axis only")) {
        const ok = client.setViewport(400, 200) &&
            paintBbox(*client, alloc, "overflow-x: clip", 0, 0, 100, 150) &&
            paintBbox(*client, alloc, "overflow-y: clip", 0, 0, 300, 50) &&
            paintBbox(*client, alloc, "overflow: clip", 0, 0, 100, 50) &&
            paintBbox(*client, alloc, "overflow-x: hidden", 0, 0, 100, 50) &&
            paintBbox(*client, alloc, "", 0, 0, 300, 150);

        checkCase(
            "e2e_overflow_clip_one_axis",
            *passed,
            *failed,
            "overflow: clip on one axis clips that axis only",
            ok,
        );
    }

    std.debug.print("[e2e_overflow_clip_one_axis] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
