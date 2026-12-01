import { CdpClient, checkCase, shouldRunCase } from "./batch78_helpers";

const ABSOLUTE_FLOAT_HTML: []const u8 =
    "<!doctype html>" ++
    "<style>" ++
    "  html, body { margin: 0 }" ++
    "  #host { position: relative; width: 800px; height: 50px }" ++
    "  #menu {" ++
    "    position: absolute;" ++
    "    top: 50px;" ++
    "    left: 0;" ++
    "    width: 800px;" ++
    "    height: auto;" ++
    "    min-height: 0;" ++
    "    box-sizing: border-box;" ++
    "    padding: 40px 100px;" ++
    "    margin: 0;" ++
    "    list-style: none;" ++
    "  }" ++
    "  #menu > li { float: left; width: 25%; min-height: 220px }" ++
    "  #menu > li.tall { min-height: 280px }" ++
    "</style>" ++
    "<div id=\"host\"><ul id=\"menu\"><li>One</li><li class=\"tall\">Two</li><li>Three</li><li>Four</li></ul></div>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_float_layout_regressions] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "contains floated children in an auto-height absolute box")) {
        const ok = client.setViewport(800, 600) &&
            client.gotoDataHtmlDomContentLoaded(ABSOLUTE_FLOAT_HTML, 15000) &&
            client.evalTrue("Math.round(document.querySelector('#menu').getBoundingClientRect().height) === 360");
        checkCase(
            "e2e_float_layout_regressions",
            *passed,
            *failed,
            "contains floated children in an auto-height absolute box",
            ok,
        );
    }

    std.debug.print("[e2e_float_layout_regressions] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
