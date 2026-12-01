import { CdpClient, checkCase, decodePng, shouldRunCase } from "./batch41_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inline_opacity] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "inline opacity hides and fades text and span backgrounds";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = client.setViewport(400, 200);
        if (ok) {
            ok = client.setContent(
                "<style>" ++
                "  body { margin: 0; background: #fff; font: 40px/50px sans-serif; color: #e00 }" ++
                "  p { margin: 0; height: 50px }" ++
                "</style>" ++
                "<p><span style=\"opacity: 0\">HIDDEN</span></p>" ++
                "<p><b style=\"opacity: 0\"><i>nested <u>deco</u></i></b></p>" ++
                "<p><span style=\"opacity: 0; background: #e00; padding: 0 10px\">bg</span></p>" ++
                "<p><span style=\"opacity: 0.4\">faint</span></p>",
            );
        }
        if (ok) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    let dec_buf = png;
                    defer dec_buf.deinit(alloc);
                    ok = !dec_buf.hasBbox(0, 150, false) &&
                        !dec_buf.hasBbox(0, 150, true) &&
                        !dec_buf.hasBbox(150, 200, false) &&
                        dec_buf.hasBbox(150, 200, true);
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase("e2e_inline_opacity", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_inline_opacity] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
