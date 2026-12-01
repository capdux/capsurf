import { CdpClient, checkCase, decodePng, shouldRunCase } from "./batch64_helpers";

const PAGE: []const u8 =
    "<!doctype html><html><head><style>" ++
    "  :root { --ink: #101010 }" ++
    "  html.dark { --ink: #f0f0f0 }" ++
    "  body { margin: 0; background: #000; font: 28px sans-serif }" ++
    "  .themed { color: var(--ink) }" ++
    "  .row { display: flex }" ++
    "</style></head><body>" ++
    "  <div class=\"themed row\" id=\"flex\">FLEXTEXT</div>" ++
    "  <svg class=\"themed\" id=\"icon\" width=\"40\" height=\"40\" viewBox=\"0 0 40 40\">" ++
    "    <rect x=\"0\" y=\"0\" width=\"40\" height=\"40\" fill=\"currentColor\" />" ++
    "    <svg x=\"5\" y=\"5\" width=\"30\" height=\"30\" viewBox=\"0 0 30 30\">" ++
    "      <rect x=\"0\" y=\"0\" width=\"30\" height=\"30\" fill=\"currentColor\" />" ++
    "    </svg>" ++
    "  </svg>" ++
    "</body></html>";

const STRUCTURAL_PAGE: []const u8 =
    "<!doctype html><html><body style=\"margin:0;background:#000\">" ++
    "  <svg id=\"icon\" width=\"80\" height=\"40\" viewBox=\"0 0 80 40\">" ++
    "    <rect id=\"shape\" x=\"0\" y=\"0\" width=\"10\" height=\"40\" fill=\"#f0f0f0\" />" ++
    "  </svg>" ++
    "</body></html>";

fn toU32NonNeg(v: i64): u32 {
    if (v <= 0) return 0;
    return @as(u32, @intCast(v));
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_theme_flip_repaint] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a theme flip repaints flex text and inline svg currentColor")) {
        let ok = client.setViewport(320, 120) && client.gotoDataHtml(PAGE, 10000);
        if (ok) {
            const flex_y0 = client.evalInt("Math.floor(document.getElementById('flex').getBoundingClientRect().top)");
            const flex_y1 = client.evalInt("Math.ceil(document.getElementById('flex').getBoundingClientRect().bottom)");
            const icon_y0 = client.evalInt("Math.floor(document.getElementById('icon').getBoundingClientRect().top)");
            const icon_y1 = client.evalInt("Math.ceil(document.getElementById('icon').getBoundingClientRect().bottom)");

            if (flex_y0 != null && flex_y1 != null && icon_y0 != null && icon_y1 != null) {
                const fy0 = toU32NonNeg(flex_y0.?);
                const fy1 = toU32NonNeg(flex_y1.?);
                const iy0 = toU32NonNeg(icon_y0.?);
                const iy1 = toU32NonNeg(icon_y1.?);

                let before_ok = false;
                if (png_bytes := client.captureScreenshotPng(alloc)) {
                    defer alloc.free(png_bytes);
                    if (before := decodePng(alloc, png_bytes)) {
                        defer before.deinit(alloc);
                        before_ok = before.bboxLight(fy0, fy1) == null && before.bboxLight(iy0, iy1) == null;
                    }
                }

                const op_res = client.evaluate("document.getElementById('icon').setAttribute('opacity', '0.99')") catch "";
                if (op_res.len > 0) alloc.free(op_res);
                if (mid_bytes := client.captureScreenshotPng(alloc)) {
                    alloc.free(mid_bytes);
                } else {
                    before_ok = false;
                }

                const computed_ok = client.evalTrue(
                    "(() => {" ++
                    "  document.documentElement.className = 'dark';" ++
                    "  return getComputedStyle(document.getElementById('flex')).color === 'rgb(240, 240, 240)'" ++
                    "    && getComputedStyle(document.getElementById('icon')).color === 'rgb(240, 240, 240)';" ++
                    "})()",
                );

                let after_ok = false;
                if (png_bytes2 := client.captureScreenshotPng(alloc)) {
                    defer alloc.free(png_bytes2);
                    if (after := decodePng(alloc, png_bytes2)) {
                        defer after.deinit(alloc);
                        let flex_ok = false;
                        if (flex_ink := after.bboxLight(fy0, fy1)) {
                            flex_ok = flex_ink.w > 40;
                        }
                        let icon_ok = false;
                        if (icon_ink := after.bboxLight(iy0, iy1)) {
                            icon_ok = icon_ink.w > 30;
                        }
                        after_ok = flex_ok && icon_ok;
                    }
                }

                ok = before_ok && computed_ok && after_ok;
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_theme_flip_repaint",
            *passed,
            *failed,
            "a theme flip repaints flex text and inline svg currentColor",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an SVG mutation after first paint rebuilds its snapshot")) {
        let ok = client.resetTarget() && client.setViewport(120, 80) && client.gotoDataHtml(STRUCTURAL_PAGE, 10000);
        if (ok) {
            const band_y0 = client.evalInt("Math.floor(document.getElementById('icon').getBoundingClientRect().top)");
            const band_y1 = client.evalInt("Math.ceil(document.getElementById('icon').getBoundingClientRect().bottom)");
            if (band_y0 != null && band_y1 != null) {
                const by0 = toU32NonNeg(band_y0.?);
                const by1 = toU32NonNeg(band_y1.?);

                let before_ok = false;
                if (png_bytes := client.captureScreenshotPng(alloc)) {
                    defer alloc.free(png_bytes);
                    if (before := decodePng(alloc, png_bytes)) {
                        defer before.deinit(alloc);
                        if (before_ink := before.bboxLight(by0, by1)) {
                            before_ok = before_ink.w < 20;
                        }
                    }
                }

                const mut_res = client.evaluate("document.getElementById('shape').setAttribute('width', '40')") catch "";
                if (mut_res.len > 0) alloc.free(mut_res);

                let after_ok = false;
                if (png_bytes2 := client.captureScreenshotPng(alloc)) {
                    defer alloc.free(png_bytes2);
                    if (after := decodePng(alloc, png_bytes2)) {
                        defer after.deinit(alloc);
                        if (after_ink := after.bboxLight(by0, by1)) {
                            after_ok = after_ink.w > 30;
                        }
                    }
                }

                ok = before_ok && after_ok;
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_theme_flip_repaint",
            *passed,
            *failed,
            "an SVG mutation after first paint rebuilds its snapshot",
            ok,
        );
    }

    std.debug.print("[e2e_theme_flip_repaint] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
