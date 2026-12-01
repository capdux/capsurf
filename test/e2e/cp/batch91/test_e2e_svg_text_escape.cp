import { CdpClient, checkCase, shouldRunCase, decodePng, pixelEq } from "./batch91_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_svg_text_escape] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "svg-text-with-amp-or-lt-still-paints-the-svg")) {
        const html =
            "<style>body { margin: 0; background: #fff } svg { display: block }</style>\n" ++
            "<svg width=\"200\" height=\"40\"><rect width=\"40\" height=\"40\" fill=\"#f00\"/><text x=\"50\" y=\"25\">AT&amp;T</text></svg>\n" ++
            "<svg width=\"200\" height=\"40\"><rect width=\"40\" height=\"40\" fill=\"#f00\"/><text x=\"50\" y=\"25\">a &lt; b</text></svg>\n" ++
            "<svg width=\"200\" height=\"40\"><rect width=\"40\" height=\"40\" fill=\"#f00\"/><title>x &amp; y</title></svg>\n" ++
            "<svg width=\"200\" height=\"40\"><style>g > rect { fill: #00f }</style><g><rect width=\"40\" height=\"40\" fill=\"#f00\"/></g></svg>";

        let ok = client.setViewport(200, 160) && client.setContent(html);
        if (ok) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    let mut_png = png;
                    defer mut_png.deinit(alloc);
                    const p1 = pixelEq(png, 20, 20, 255, 0, 0);
                    const p2 = pixelEq(png, 20, 60, 255, 0, 0);
                    const p3 = pixelEq(png, 20, 100, 255, 0, 0);
                    const p4 = pixelEq(png, 20, 140, 0, 0, 255);
                    ok = p1 && p2 && p3 && p4;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        checkCase(
            "e2e_svg_text_escape",
            *passed,
            *failed,
            "svg-text-with-amp-or-lt-still-paints-the-svg",
            ok,
        );
    }

    std.debug.print("[e2e_svg_text_escape] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
