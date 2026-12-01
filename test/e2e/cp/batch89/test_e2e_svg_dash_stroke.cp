import { CdpClient, DecodedPng, checkCase, shouldRunCase, decodePng } from "./batch89_helpers";

struct InkResult {
    runs: u32,
    ink: u32,
}

fn inkRuns(png: DecodedPng, y: u32): InkResult {
    if (y >= png.height) return InkResult{ runs: 0, ink: 0 };
    let runs: u32 = 0;
    let ink: u32 = 0;
    let in_run = false;
    let x: u32 = 0;
    while (x < png.width) : (x += 1) {
        const i = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
        const r: u8 = if (i < png.rgba.len) png.rgba[i] else 255;
        const g: u8 = if (i + 1 < png.rgba.len) png.rgba[i + 1] else 255;
        const b: u8 = if (i + 2 < png.rgba.len) png.rgba[i + 2] else 255;
        const dark = r < 100 && g < 100 && b < 100;
        if (dark) {
            ink += 1;
            if (!in_run) runs += 1;
            in_run = true;
        } else {
            in_run = false;
        }
    }
    return InkResult{ runs: runs, ink: ink };
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_svg_dash_stroke] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "SVG-stroke-dasharray-survives-the-scene-wire")) {
        const html =
            "<style>body { margin: 0; background: #fff }</style>\n" ++
            "<svg id=\"s\" viewBox=\"0 0 400 60\" style=\"width:400px\">\n" ++
            "  <line x1=\"0\" y1=\"15\" x2=\"400\" y2=\"15\" stroke=\"#000000\" stroke-width=\"6\" stroke-dasharray=\"20 20\"/>\n" ++
            "  <line x1=\"0\" y1=\"45\" x2=\"400\" y2=\"45\" stroke=\"#000000\" stroke-width=\"6\"/>\n" ++
            "</svg>";

        let ok = client.setViewport(400, 100) && client.gotoDataHtmlDomContentLoaded(html, 15000);
        if (ok) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    let mut_png = png;
                    defer mut_png.deinit(alloc);
                    const dashed = inkRuns(png, 15);
                    const solid = inkRuns(png, 45);
                    ok = dashed.runs == 10 &&
                        dashed.ink > 150 &&
                        dashed.ink < 250 &&
                        solid.runs == 1 &&
                        solid.ink > 390;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        checkCase(
            "e2e_svg_dash_stroke",
            *passed,
            *failed,
            "SVG-stroke-dasharray-survives-the-scene-wire",
            ok,
        );
    }

    std.debug.print("[e2e_svg_dash_stroke] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
