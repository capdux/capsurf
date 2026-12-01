import {
    CdpClient,
    checkCase,
    shouldRunCase,
    sleepMs,
    decodePng,
    findBBox,
    isRed150,
} from "./batch90_helpers";

const SVG_DYNAMIC_TEXT_HTML: []const u8 =
    "<style>body { margin: 0; background: #fff }</style>\n" ++
    "<script>\n" ++
    "  setTimeout(function () {\n" ++
    "    var NS = \"http://www.w3.org/2000/svg\";\n" ++
    "    var svg = document.createElementNS(NS, \"svg\");\n" ++
    "    svg.setAttribute(\"width\", \"400\");\n" ++
    "    svg.setAttribute(\"height\", \"100\");\n" ++
    "    var t = document.createElementNS(NS, \"text\");\n" ++
    "    t.setAttribute(\"x\", \"10\");\n" ++
    "    t.setAttribute(\"y\", \"60\");\n" ++
    "    t.setAttribute(\"font-size\", \"40\");\n" ++
    "    t.setAttribute(\"fill\", \"#f00\");\n" ++
    "    t.textContent = \"Svg Text\";\n" ++
    "    svg.appendChild(t);\n" ++
    "    document.body.appendChild(svg);\n" ++
    "    setTimeout(function () { document.title = \"INJECTED\"; }, 200);\n" ++
    "  }, 50);\n" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_svg_dynamic_text_upgrade] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "dynamically injected svg text paints with ink";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = client.setViewport(600, 300) &&
            client.gotoDataHtmlDomContentLoaded(SVG_DYNAMIC_TEXT_HTML, 30000);
        if (ok) {
            ok = client.waitForEvalTrue("document.title === 'INJECTED'", 20000);
        }
        if (ok) {
            sleepMs(500);
            if (shot := client.captureScreenshotPng(alloc)) {
                defer alloc.free(shot);
                if (png := decodePng(alloc, shot)) {
                    defer png.deinit(alloc);
                    if (red := findBBox(png, 0, 100, isRed150, 0, png.width)) {
                        ok = red.w > 60 && red.w < 300 && red.h > 15 && red.h < 70;
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        checkCase("e2e_svg_dynamic_text_upgrade", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_svg_dynamic_text_upgrade] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
