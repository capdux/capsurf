import { CdpClient, DecodedPng, checkCase, decodePng, extractJsonInt, shouldRunCase } from "./batch92_helpers";

const HTML =
    "<!doctype html>\n" ++
    "<meta charset=\"utf-8\">\n" ++
    "<style>\n" ++
    "  body { margin: 0; background: #fff }\n" ++
    "  table { border-collapse: collapse; border: 2px solid #e00;\n" ++
    "          table-layout: fixed; width: 200px }\n" ++
    "  td { border: 2px solid #e00; height: 40px; padding: 0 }\n" ++
    "</style>\n" ++
    "<table><tbody>\n" ++
    "  <tr><td colspan=\"2\" id=\"span2\"></td></tr>\n" ++
    "  <tr><td id=\"a\"></td><td id=\"b\"></td></tr>\n" ++
    "  <tr><td rowspan=\"2\" id=\"tall\"></td><td id=\"b1\"></td></tr>\n" ++
    "  <tr><td id=\"b2\"></td></tr>\n" ++
    "</tbody></table>";

fn isRed(r: u8, g: u8, b: u8): bool {
    return r > 150 && g < 80 && b < 80;
}

fn redAt(png: DecodedPng, x: i64, y: i64): bool {
    if (x < 0 || y < 0) return false;
    const ux: u32 = @as(u32, @intCast(x));
    const uy: u32 = @as(u32, @intCast(y));
    if (ux >= png.width || uy >= png.height) return false;
    const i = (@as(usize, uy) * @as(usize, png.width) + @as(usize, ux)) * 4;
    if (i + 2 >= png.rgba.len) return false;
    return isRed(png.rgba[i], png.rgba[i + 1], png.rgba[i + 2]);
}

fn redRuns(png: DecodedPng, y: i64): u32 {
    let runs: u32 = 0;
    let in_run = false;
    let x: u32 = 0;
    while (x < png.width) : (x += 1) {
        const red = redAt(png, @as(i64, @intCast(x)), y);
        if (red && !in_run) runs += 1;
        in_run = red;
    }
    return runs;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_table_collapsed_border_spans] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "collapsed-borders-skip-the-gridlines-a-colspan-rowspan-cell-covers")) {
        const vp_ok = client.setViewport(300, 300);
        const set_ok = vp_ok && client.setContent(HTML);
        let ok = false;
        if (set_ok) {
            const eval_res = client.evaluate(
                "(() => {" ++
                "  const r = (id) => {" ++
                "    const el = document.getElementById(id);" ++
                "    if (!el) return null;" ++
                "    const b = el.getBoundingClientRect();" ++
                "    return { cx: Math.round(b.x + b.width / 2), cy: Math.round(b.y + b.height / 2), top: Math.round(b.y) };" ++
                "  };" ++
                "  const s2 = r('span2'), a = r('a'), t = r('tall'), b1 = r('b1'), b2 = r('b2');" ++
                "  if (!s2 || !a || !t || !b1 || !b2) return null;" ++
                "  return { span2_cy: s2.cy, a_cy: a.cy, tall_cx: t.cx, b1_cx: b1.cx, b2_top: b2.top };" ++
                "})()",
            ) catch "";
            defer if (eval_res.len > 0) alloc.free(eval_res);

            const span2_cy = extractJsonInt(eval_res, "span2_cy");
            const a_cy = extractJsonInt(eval_res, "a_cy");
            const tall_cx = extractJsonInt(eval_res, "tall_cx");
            const b1_cx = extractJsonInt(eval_res, "b1_cx");
            const b2_top = extractJsonInt(eval_res, "b2_top");

            if (span2_cy != null && a_cy != null && tall_cx != null && b1_cx != null && b2_top != null) {
                if (png_bytes := client.captureScreenshotPng(alloc)) {
                    defer alloc.free(png_bytes);
                    if (png_opt := decodePng(alloc, png_bytes)) {
                        let png = png_opt;
                        defer png.deinit(alloc);
                        const gutter_y = b2_top.? - 1;
                        ok = redRuns(png, span2_cy.?) == 2 &&
                            redRuns(png, a_cy.?) == 3 &&
                            !redAt(png, tall_cx.?, gutter_y) &&
                            redAt(png, b1_cx.?, gutter_y);
                    }
                }
            }
        }
        checkCase(
            "e2e_table_collapsed_border_spans",
            *passed,
            *failed,
            "collapsed-borders-skip-the-gridlines-a-colspan-rowspan-cell-covers",
            ok,
        );
    }

    std.debug.print("[e2e_table_collapsed_border_spans] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
