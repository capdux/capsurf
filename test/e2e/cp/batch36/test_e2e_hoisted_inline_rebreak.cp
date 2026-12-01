import {
    CdpClient,
    checkCase,
    shouldRunCase,
    decodePng,
    bboxColorInRange,
    Bbox,
} from "./batch36_helpers";

const HTML: []const u8 =
    "<!doctype html>" ++
    "<meta charset=\"utf-8\">" ++
    "<style>" ++
    "  body { margin: 0; background: #fff; font: 20px/1.4 monospace }" ++
    "  #far { height: 40px; color: #888 }" ++
    "  #host { position: relative; width: 400px }" ++
    "  #para { margin: 0; color: #e00 }" ++
    "  #para::before { content: '*'; position: absolute; top: 0; left: 0; color: #00e }" ++
    "</style>" ++
    "<div id=\"far\">far</div>" ++
    "<div id=\"host\"><p id=\"para\">red red red red red</p></div>" ++
    "<script>" ++
    "  window.repaintFar = function () {" ++
    "    document.getElementById('far').style.color = '#777';" ++
    "  };" ++
    "</script>";

fn inkNow(client: *CdpClient, alloc: std.mem.Allocator): (Bbox)? {
    const shot = client.captureScreenshotPng(alloc) orelse return null;
    defer alloc.free(shot);
    const png = decodePng(alloc, shot) orelse return null;
    defer alloc.free(png.rgba);
    return bboxColorInRange(png, 0, 200, 0);
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_hoisted_inline_rebreak] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "a paragraph that hoists an abspos child keeps its glyphs across a repaint";
    if (shouldRunCase(case_filter, case_name)) {
        let ok = false;
        if (client.setViewport(500, 200) && client.setContent(HTML)) {
            if (before := inkNow(*client, alloc)) {
                const eval_res = client.evaluate("window.repaintFar()") catch "";
                if (eval_res.len > 0) alloc.free(eval_res);
                if (after := inkNow(*client, alloc)) {
                    ok = after.eql(before);
                }
            }
        }
        checkCase("e2e_hoisted_inline_rebreak", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_hoisted_inline_rebreak] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
