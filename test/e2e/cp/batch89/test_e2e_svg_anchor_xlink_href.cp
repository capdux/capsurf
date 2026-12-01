import { CdpClient, checkCase, shouldRunCase } from "./batch89_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_svg_anchor_xlink_href] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "clicking-an-SVG-anchor-with-only-xlink-href-follows-the-link")) {
        const set_ok = client.gotoDataHtmlDomContentLoaded(
            "<svg xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"300\" height=\"200\">" ++
            "<a xlink:href=\"#target\"><rect width=\"300\" height=\"200\" fill=\"red\"></rect></a>" ++
            "</svg><p id=\"target\">target</p>",
            15000,
        );
        const clicked = set_ok && client.mouseClick(100, 100);
        const ready = clicked && client.waitForEvalTrue("location.hash === '#target'", 5000);
        const ok = ready && client.evalTrue("location.hash === '#target'");

        checkCase(
            "e2e_svg_anchor_xlink_href",
            *passed,
            *failed,
            "clicking-an-SVG-anchor-with-only-xlink-href-follows-the-link",
            ok,
        );
    }

    std.debug.print("[e2e_svg_anchor_xlink_href] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
