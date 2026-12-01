import { CdpClient, checkCase, decodePng, shouldRunCase } from "./batch56_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_rehomed_fixed_paint_parent] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const c1 = "a fixed box inside a scrolled fixed box stays put";
    if (shouldRunCase(case_filter, c1)) {
        let ok = client.setViewport(300, 300) && client.setContent(
            "<!doctype html>\n" ++
            "<div id=\"outer\" style=\"position: fixed; width: 100px; height: 100px; overflow: auto; background: #e00\">\n" ++
            "  <div id=\"inner\" style=\"position: fixed; width: 200px; height: 100px; background: rgb(0, 128, 0)\"></div>\n" ++
            "  <div style=\"height: 500px\"></div>\n" ++
            "</div>\n" ++
            "<div style=\"height: 5000px\"></div>\n" ++
            "<script>outer.scrollTop = 200;</script>",
        );
        if (ok) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    let p = png;
                    defer p.deinit(alloc);
                    let green_ok = false;
                    if (g := p.bboxGreen(0, 300)) {
                        green_ok = (g.x == 8 && g.y == 8 && g.w == 200 && g.h == 100);
                    }
                    const no_red = (p.bboxRed(0, 300) == null);
                    const hit_ok = client.evalTrue(
                        "document.elementFromPoint(50, 50)?.id === 'inner' && document.elementFromPoint(150, 100)?.id === 'inner'",
                    );
                    ok = green_ok && no_red && hit_ok;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase("e2e_rehomed_fixed_paint_parent", *passed, *failed, c1, ok);
    }

    const c2 = "a fixed box follows the fixed ancestor it is statically placed in";
    if (shouldRunCase(case_filter, c2)) {
        let ok = client.resetTarget() && client.setViewport(300, 300) && client.setContent(
            "<!doctype html>\n" ++
            "<style>\n" ++
            "  .ancestor, .child { position: fixed; width: 100px; height: 100px; background: rgb(0, 128, 0) }\n" ++
            "  .ancestor { left: 0; top: 0; background: #e00 }\n" ++
            "</style>\n" ++
            "<div class=\"ancestor\"><div class=\"child\" id=\"child\"></div></div>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const ancestor = document.querySelector('.ancestor');" ++
                "  if (!ancestor) return false;" ++
                "  ancestor.getBoundingClientRect();" ++
                "  ancestor.style.left = '100px';" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    let p = png;
                    defer p.deinit(alloc);
                    let green_ok = false;
                    if (g := p.bboxGreen(0, 300)) {
                        green_ok = (g.x == 100 && g.y == 0 && g.w == 100 && g.h == 100);
                    }
                    const no_red = (p.bboxRed(0, 300) == null);
                    const hit_ok = client.evalTrue("document.elementFromPoint(150, 50)?.id === 'child'");
                    ok = green_ok && no_red && hit_ok;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase("e2e_rehomed_fixed_paint_parent", *passed, *failed, c2, ok);
    }

    std.debug.print("[e2e_rehomed_fixed_paint_parent] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
