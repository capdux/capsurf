import { CdpClient, checkCase, shouldRunCase, decodePng } from "./batch54_helpers";

const HTML_PLACEHOLDER: []const u8 =
    "<!doctype html>" ++
    "<meta charset=\"utf-8\">" ++
    "<style>" ++
    "  body { margin: 0; background: #fff }" ++
    "  input { display: block; margin: 0 0 20px; width: 300px; height: 40px; border: 0; padding: 0;" ++
    "          font: 24px sans-serif; color: rgb(0, 0, 200); background: #fff }" ++
    "  .author { --ph: rgb(220, 0, 0) }" ++
    "  .author::placeholder { color: var(--ph) }" ++
    "  .webkit::-webkit-input-placeholder { color: rgb(0, 150, 0) }" ++
    "</style>" ++
    "<input placeholder=\"WWWWWW\">" ++
    "<input class=\"author\" placeholder=\"WWWWWW\">" ++
    "<input value=\"WWWWWW\">" ++
    "<input class=\"webkit\" placeholder=\"WWWWWW\">";

const HTML_RESTYLE: []const u8 =
    "<!doctype html>" ++
    "<meta charset=\"utf-8\">" ++
    "<style>" ++
    "  body { margin: 0; background: #fff }" ++
    "  input { display: block; margin: 0 0 20px; width: 300px; height: 40px; border: 0; padding: 0;" ++
    "          font: 24px sans-serif; background: #fff }" ++
    "  .flagged::placeholder { color: rgb(220, 0, 0) }" ++
    "  [data-g]::placeholder { color: rgb(0, attr(data-g number, 0), 0) }" ++
    "</style>" ++
    "<input id=\"cls\" placeholder=\"WWWWWW\">" ++
    "<input id=\"attr\" data-g=\"80\" placeholder=\"WWWWWW\">" ++
    "<input id=\"sib\" placeholder=\"WWWWWW\">";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_placeholder_pseudo_style] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "placeholder text paints in its ::placeholder colour")) {
        let ok = false;
        if (client.setViewport(400, 240) && client.setContent(HTML_PLACEHOLDER)) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    let p = png;
                    defer p.deinit(alloc);
                    const row0_ua = p.bboxNear(0, 40, 117, 117, 117, 12) != null;
                    const row0_no_blue = p.bboxNear(0, 40, 0, 0, 200, 12) == null;
                    const row1_author = p.bboxNear(60, 100, 220, 0, 0, 12) != null;
                    const row2_value = p.bboxNear(120, 160, 0, 0, 200, 12) != null;
                    const row3_webkit = p.bboxNear(180, 220, 0, 150, 0, 12) != null;
                    ok = row0_ua && row0_no_blue && row1_author && row2_value && row3_webkit;
                }
            }
        }
        checkCase(
            "e2e_placeholder_pseudo_style",
            *passed,
            *failed,
            "placeholder text paints in its ::placeholder colour",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "placeholder colour follows a restyle of its control")) {
        let ok = false;
        if (client.setViewport(400, 180) && client.setContent(HTML_RESTYLE)) {
            if (before_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(before_bytes);
                if (before_png := decodePng(alloc, before_bytes)) {
                    let bp = before_png;
                    defer bp.deinit(alloc);
                    const b0 = bp.bboxNear(0, 40, 117, 117, 117, 12) != null;
                    const b1 = bp.bboxNear(60, 100, 0, 80, 0, 12) != null;
                    if (b0 && b1) {
                        const eval_ok = client.evalTrue(
                            "(() => {" ++
                            "  document.getElementById('cls')?.classList.add('flagged');" ++
                            "  document.getElementById('attr')?.setAttribute('data-g', '200');" ++
                            "  return true;" ++
                            "})()",
                        );
                        if (eval_ok) {
                            if (after_bytes := client.captureScreenshotPng(alloc)) {
                                defer alloc.free(after_bytes);
                                if (after_png := decodePng(alloc, after_bytes)) {
                                    let ap = after_png;
                                    defer ap.deinit(alloc);
                                    const a0_red = ap.bboxNear(0, 40, 220, 0, 0, 12) != null;
                                    const a0_no_ua = ap.bboxNear(0, 40, 117, 117, 117, 12) == null;
                                    const a1_green = ap.bboxNear(60, 100, 0, 200, 0, 12) != null;
                                    const a1_no_old = ap.bboxNear(60, 100, 0, 80, 0, 12) == null;
                                    const a2_ua = ap.bboxNear(120, 160, 117, 117, 117, 12) != null;
                                    ok = a0_red && a0_no_ua && a1_green && a1_no_old && a2_ua;
                                }
                            }
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_placeholder_pseudo_style",
            *passed,
            *failed,
            "placeholder colour follows a restyle of its control",
            ok,
        );
    }

    std.debug.print("[e2e_placeholder_pseudo_style] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
