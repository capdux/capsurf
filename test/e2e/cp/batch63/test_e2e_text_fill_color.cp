import { CdpClient, DecodedPng, decodePng, checkCase, shouldRunCase } from "./batch63_helpers";

const TEXT_FILL_COLOR_HTML: []const u8 =
    "<style>\n" ++
    "  html, body { margin: 0; padding: 0; background: #ffffff; }\n" ++
    "  div { font: 40px/50px monospace; letter-spacing: 0; }\n" ++
    "  #plain { color: #ff0000; }\n" ++
    "  #filled { color: #ff0000; -webkit-text-fill-color: #00ff00; }\n" ++
    "  #hidden { color: #ff0000; -webkit-text-fill-color: transparent; }\n" ++
    "  #decorated {\n" ++
    "    color: #0000ff;\n" ++
    "    -webkit-text-fill-color: transparent;\n" ++
    "    text-decoration: underline;\n" ++
    "  }\n" ++
    "  #gradient {\n" ++
    "    color: #f6821f;\n" ++
    "    -webkit-text-fill-color: transparent;\n" ++
    "    background: linear-gradient(to right, #ff6633, #f6821f, #fcb42f);\n" ++
    "    background-clip: text;\n" ++
    "    -webkit-background-clip: text;\n" ++
    "  }\n" ++
    "  #multilayer {\n" ++
    "    color: #ff0000;\n" ++
    "    -webkit-text-fill-color: transparent;\n" ++
    "    background-image: none, linear-gradient(#0000ff, #0000ff);\n" ++
    "    background-clip: text, border-box;\n" ++
    "    -webkit-background-clip: text, border-box;\n" ++
    "  }\n" ++
    "</style>\n" ++
    "<div id=\"plain\">MMMM</div>\n" ++
    "<div id=\"filled\">MMMM</div>\n" ++
    "<div id=\"hidden\">MMMM</div>\n" ++
    "<div id=\"decorated\">MMMM</div>\n" ++
    "<div id=\"gradient\">MMMM</div>\n" ++
    "<div id=\"multilayer\">MMMM</div>";

struct BandResult {
    r: u8,
    g: u8,
    b: u8,
    ink: i32,
}

fn scanBand(png: DecodedPng, y0: u32, y1: u32): BandResult {
    let best_r: u8 = 255;
    let best_g: u8 = 255;
    let best_b: u8 = 255;
    let best_score: i32 = -1;

    const y_end = @min(y1, png.height);
    const x_end = if (png.width > 2) @min(png.width - 2, @as(u32, 220)) else 0;
    let y: u32 = y0;
    while (y < y_end) : (y += 1) {
        let x: u32 = 2;
        while (x < x_end) : (x += 1) {
            const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            const r = png.data[idx];
            const g = png.data[idx + 1];
            const b = png.data[idx + 2];
            const score: i32 = 765 - (@as(i32, r) + @as(i32, g) + @as(i32, b));
            if (score > best_score) {
                best_score = score;
                best_r = r;
                best_g = g;
                best_b = b;
            }
        }
    }
    return BandResult{
        r: best_r,
        g: best_g,
        b: best_b,
        ink: best_score,
    };
}

fn countRed(png: DecodedPng, y0: u32, y1: u32): u32 {
    let reddish: u32 = 0;
    const y_end = @min(y1, png.height);
    const x_end = if (png.width > 2) @min(png.width - 2, @as(u32, 220)) else 0;
    let y: u32 = y0;
    while (y < y_end) : (y += 1) {
        let x: u32 = 2;
        while (x < x_end) : (x += 1) {
            const idx = (@as(usize, y) * @as(usize, png.width) + @as(usize, x)) * 4;
            const r = png.data[idx];
            const b = png.data[idx + 2];
            if (r > 150 && b < 110) {
                reddish += 1;
            }
        }
    }
    return reddish;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_text_fill_color] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "-webkit-text-fill-color paints the glyph fill")) {
        let ok = false;
        if (client.setViewport(300, 320) && client.setContent(TEXT_FILL_COLOR_HTML)) {
            if (png_bytes := client.captureScreenshotPng(alloc)) {
                defer alloc.free(png_bytes);
                if (png := decodePng(alloc, png_bytes)) {
                    let p = png;
                    defer p.deinit(alloc);

                    const plain = scanBand(p, 0, 50);
                    const filled = scanBand(p, 50, 100);
                    const hidden = scanBand(p, 100, 150);
                    const decorated = scanBand(p, 150, 200);
                    const gradient = scanBand(p, 200, 250);
                    const multilayer = scanBand(p, 250, 300);

                    const red_multi = countRed(p, 250, 300);
                    const red_plain = countRed(p, 0, 50);

                    ok = plain.r > 150 && plain.g < 110 &&
                        filled.g > 150 && filled.r < 110 &&
                        hidden.ink < 60 &&
                        decorated.ink > 60 && decorated.b > 120 &&
                        gradient.ink > 60 &&
                        multilayer.b > 150 &&
                        red_multi == 0 &&
                        red_plain > 0;
                }
            }
        }
        checkCase(
            "e2e_text_fill_color",
            *passed,
            *failed,
            "-webkit-text-fill-color paints the glyph fill",
            ok,
        );
    }

    std.debug.print("[e2e_text_fill_color] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
