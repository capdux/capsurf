import { CdpClient, checkCase, shouldRunCase, sleepMs, checkPngRedAtTwoPoints } from "./batch34_helpers";

const HTML_VIEWPORT: []const u8 =
    "<!doctype html>" ++
    "<style>" ++
    "  body { margin: 0; }" ++
    "  div { position: fixed; }" ++
    "</style>" ++
    "<p style=\"margin:0;height:20px\">short document</p>" ++
    "<div id=\"overlay\" style=\"inset:0\"></div>" ++
    "<div id=\"footer\" style=\"left:0;right:0;bottom:0;height:30px\"></div>" ++
    "<div id=\"pct\" style=\"top:50%;left:25%;width:10px;height:10px\"></div>" ++
    "<div id=\"margins\" style=\"top:0;bottom:0;left:0;width:10px;margin:10px 0\"></div>";

const HTML_BODY_FIXED: []const u8 =
    "<!doctype html>" ++
    "<body style=\"position:fixed;inset:0;margin:0;overflow:hidden\">" ++
    "  <div style=\"position:absolute;inset:0;background:rgb(255,0,0)\"></div>" ++
    "</body>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_fixed_position_viewport] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "position:fixed insets resolve against the viewport, not the html box")) {
        let ok = false;
        if (client.setViewport(600, 300) && client.setContent(HTML_VIEWPORT)) {
            const first_ok = client.evalTrue(
                "(() => {" ++
                "  const out = {};" ++
                "  for (const el of document.querySelectorAll('div[id]')) {" ++
                "    const b = el.getBoundingClientRect();" ++
                "    out[el.id] = [b.x, b.y, b.width, b.height].map(Math.round);" ++
                "  }" ++
                "  return JSON.stringify(out) === JSON.stringify({" ++
                "    overlay: [0, 0, 600, 300]," ++
                "    footer: [0, 270, 600, 30]," ++
                "    pct: [150, 150, 10, 10]," ++
                "    margins: [0, 10, 10, 280]," ++
                "  });" ++
                "})()",
            );
            if (first_ok && client.setViewport(400, 500)) {
                ok = client.evalTrue(
                    "(() => {" ++
                    "  const out = {};" ++
                    "  for (const el of document.querySelectorAll('div[id]')) {" ++
                    "    const b = el.getBoundingClientRect();" ++
                    "    out[el.id] = [b.x, b.y, b.width, b.height].map(Math.round);" ++
                    "  }" ++
                    "  return JSON.stringify(out) === JSON.stringify({" ++
                    "    overlay: [0, 0, 400, 500]," ++
                    "    footer: [0, 470, 400, 30]," ++
                    "    pct: [100, 250, 10, 10]," ++
                    "    margins: [0, 10, 10, 480]," ++
                    "  });" ++
                    "})()",
                );
            }
        }
        checkCase(
            "e2e_fixed_position_viewport",
            *passed,
            *failed,
            "position:fixed insets resolve against the viewport, not the html box",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a fixed overflow:hidden body fills the viewport and paints")) {
        let ok = false;
        if (client.setViewport(400, 300) && client.setContent(HTML_BODY_FIXED)) {
            const box_ok = client.evalTrue(
                "(() => {" ++
                "  const b = document.body.getBoundingClientRect();" ++
                "  const arr = [b.width, b.height, document.documentElement.getBoundingClientRect().height];" ++
                "  return JSON.stringify(arr) === JSON.stringify([400, 300, 0]);" ++
                "})()",
            );
            if (box_ok) {
                sleepMs(100);
                if (png := client.captureScreenshotPng(alloc)) {
                    defer alloc.free(png);
                    ok = checkPngRedAtTwoPoints(alloc, png, 200, 150, 399, 299);
                }
            }
        }
        checkCase(
            "e2e_fixed_position_viewport",
            *passed,
            *failed,
            "a fixed overflow:hidden body fills the viewport and paints",
            ok,
        );
    }

    std.debug.print("[e2e_fixed_position_viewport] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
