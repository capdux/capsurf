import {
    CdpClient,
    checkCase,
    shouldRunCase,
    decodePng,
    findBBox,
    isGreen120,
    isBlue120,
    isRed120,
} from "./batch90_helpers";

const HTML: []const u8 =
    "<style>body { margin: 0; background: #fff }</style>\n" ++
    "<div style=\"width:400px\"><svg id=\"css-sized\" viewBox=\"0 0 100 50\" style=\"width:400px\"><rect width=\"100\" height=\"50\" fill=\"#00aa00\"/></svg></div>\n" ++
    "<div style=\"width:400px\"><svg id=\"ratio-only\" viewBox=\"0 0 100 50\"><rect width=\"100\" height=\"50\" fill=\"#0000cc\"/></svg></div>\n" ++
    "<div style=\"width:400px\"><svg id=\"with-text\" viewBox=\"0 0 200 40\" style=\"width:400px\"><text x=\"0\" y=\"30\" font-size=\"30\" fill=\"#cc0000\">TEXT</text></svg></div>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_svg_paint_fidelity] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "inline SVG fills its box and paints text";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = client.setViewport(420, 500) &&
            client.gotoDataHtmlDomContentLoaded(HTML, 15000);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const boxes = ['css-sized', 'ratio-only', 'with-text'].map((id) => {" ++
                "    const r = document.getElementById(id).getBoundingClientRect();" ++
                "    return [id, Math.round(r.y), Math.round(r.width), Math.round(r.height)];" ++
                "  });" ++
                "  return JSON.stringify(boxes) === JSON.stringify([" ++
                "    ['css-sized', 0, 400, 200]," ++
                "    ['ratio-only', 205, 400, 200]," ++
                "    ['with-text', 410, 400, 80]," ++
                "  ]);" ++
                "})()",
            );
        }
        if (ok) {
            if (shot := client.captureScreenshotPng(alloc)) {
                defer alloc.free(shot);
                if (png := decodePng(alloc, shot)) {
                    defer png.deinit(alloc);
                    let green_ok = false;
                    if (g := findBBox(png, 0, 200, isGreen120, 0, png.width)) {
                        green_ok = g.x == 0 && g.y == 0 && g.w == 400 && g.h == 200;
                    }
                    let blue_ok = false;
                    if (b := findBBox(png, 205, 405, isBlue120, 0, png.width)) {
                        blue_ok = b.x == 0 && b.y == 0 && b.w == 400 && b.h == 200;
                    }
                    let red_ok = false;
                    if (r := findBBox(png, 410, 490, isRed120, 0, png.width)) {
                        red_ok = r.w > 60 && r.h > 20 && r.h < 80;
                    }
                    ok = green_ok && blue_ok && red_ok;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase("e2e_svg_paint_fidelity", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_svg_paint_fidelity] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
