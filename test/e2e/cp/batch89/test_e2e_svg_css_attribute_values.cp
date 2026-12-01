import {
    CdpClient,
    checkCase,
    shouldRunCase,
    decodePng,
    findBBox,
    isRedPixel,
    isBlackPixel,
    isBluePixel,
} from "./batch89_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_svg_css_attribute_values] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "CSS-values-in-SVG-presentation-attributes-resolve")) {
        const html =
            "<!doctype html>\n" ++
            "<html>\n" ++
            "<head><meta charset=\"utf-8\" /><title>svg css attrs</title>\n" ++
            "<style>\n" ++
            "  body { margin: 0; background: #fff }\n" ++
            "  #host { --ink: rgb(200, 0, 0); --nofill: none; --paint: url(#grad); width: 400px }\n" ++
            "</style>\n" ++
            "</head>\n" ++
            "<body>\n" ++
            "  <div id=\"host\">\n" ++
            "    <svg id=\"s\" viewBox=\"0 0 200 100\" style=\"width:400px\">\n" ++
            "      <defs><linearGradient id=\"grad\"><stop offset=\"0\" stop-color=\"#0000ff\"/><stop offset=\"1\" stop-color=\"#0000ff\"/></linearGradient></defs>\n" ++
            "      <text id=\"t-var\" x=\"4\" y=\"20\" font-size=\"16\" fill=\"var(--ink)\">var-fill</text>\n" ++
            "      <text id=\"t-arial\" x=\"4\" y=\"44\" font-size=\"16\" fill=\"#000000\" font-family=\"Arial\">arial</text>\n" ++
            "      <text id=\"t-rem\" x=\"4\" y=\"68\" font-size=\"0.5rem\" fill=\"#000000\">rem</text>\n" ++
            "      <line x1=\"120\" y1=\"14\" x2=\"196\" y2=\"14\" stroke=\"var(--ink)\" stroke-width=\"4\"/>\n" ++
            "      <rect id=\"r-none\" x=\"120\" y=\"30\" width=\"30\" height=\"20\" fill=\"var(--nofill)\" stroke=\"#000000\"/>\n" ++
            "      <rect id=\"r-grad\" x=\"160\" y=\"30\" width=\"30\" height=\"20\" fill=\"var(--paint)\"/>\n" ++
            "    </svg>\n" ++
            "  </div>\n" ++
            "</body>\n" ++
            "</html>";

        let ok = client.setViewport(420, 240) && client.gotoDataHtmlDomContentLoaded(html, 15000);
        if (ok) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    let mut_png = png;
                    defer mut_png.deinit(alloc);

                    let checks_ok = true;
                    if (vf := findBBox(png, 8, 44, isRedPixel, 0, png.width)) {
                        if (!(vf.w > 40)) checks_ok = false;
                    } else {
                        checks_ok = false;
                    }

                    if (vs := findBBox(png, 20, 36, isRedPixel, 0, png.width)) {
                        if (!(vs.w > 100)) checks_ok = false;
                    } else {
                        checks_ok = false;
                    }

                    if (ar := findBBox(png, 56, 96, isBlackPixel, 0, png.width)) {
                        if (!(ar.w > 20)) checks_ok = false;
                    } else {
                        checks_ok = false;
                    }

                    if (rm := findBBox(png, 112, 150, isBlackPixel, 0, png.width)) {
                        if (!(rm.h > 6 && rm.h < 18)) checks_ok = false;
                    } else {
                        checks_ok = false;
                    }

                    if (findBBox(png, 60, 100, isBlackPixel, 0, png.width) == null) {
                        checks_ok = false;
                    }

                    if (gr := findBBox(png, 60, 100, isBluePixel, 0, png.width)) {
                        if (!(gr.w > 40)) checks_ok = false;
                    } else {
                        checks_ok = false;
                    }

                    ok = checks_ok;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }

        checkCase(
            "e2e_svg_css_attribute_values",
            *passed,
            *failed,
            "CSS-values-in-SVG-presentation-attributes-resolve",
            ok,
        );
    }

    std.debug.print("[e2e_svg_css_attribute_values] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
