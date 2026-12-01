import { CdpClient, DecodedPng, checkCase, decodePng, shouldRunCase } from "./batch80_helpers";

fn checkVisibilityPixels(png: DecodedPng): bool {
    let red_hidden: u32 = 0;
    let green_hidden: u32 = 0;
    let blue_visible: u32 = 0;
    let magenta_control: u32 = 0;

    let i: usize = 0;
    while (i + 3 < png.rgba.len) : (i += 4) {
        const r = png.rgba[i];
        const g = png.rgba[i + 1];
        const b = png.rgba[i + 2];
        if (r > 200 && g < 80 && b < 80) red_hidden += 1;
        if (g > 200 && r < 80 && b < 80) green_hidden += 1;
        if (b > 200 && r < 80 && g < 80) blue_visible += 1;
        if (r > 200 && b > 200 && g < 80) magenta_control += 1;
    }

    return red_hidden == 0 &&
        green_hidden == 0 &&
        blue_visible > 20 &&
        magenta_control > 20;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_inline_visibility_hidden] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "hidden inline text, ::after content and span backgrounds do not paint";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = client.setViewport(600, 120);
        if (ok) {
            ok = client.setContent(
                "<style>" ++
                "  body { margin: 10px; font: 40px sans-serif; color: rgb(255, 0, 0); }" ++
                "  .pe::after { content: \"PE\"; visibility: hidden; }" ++
                "</style>" ++
                "<div>" ++
                "  <span id=\"text\" style=\"visibility:hidden\">HH</span>" ++
                "  <span class=\"pe\"></span>" ++
                "  <span style=\"visibility:hidden;background:rgb(0,255,0)\">BG</span>" ++
                "  <span style=\"visibility:hidden\"><b style=\"visibility:visible;color:rgb(0,0,255)\">V</b></span>" ++
                "  <span style=\"color:rgb(255,0,255)\">C</span>" ++
                "</div>",
            );
        }
        if (ok) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    let dec_buf = png;
                    defer dec_buf.deinit(alloc);
                    ok = checkVisibilityPixels(dec_buf);
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const el = document.getElementById('text');" ++
                "  return !!el && el.getBoundingClientRect().width > 40;" ++
                "})()",
            );
        }
        checkCase("e2e_inline_visibility_hidden", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_inline_visibility_hidden] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
