import { CdpClient, checkCase, shouldRunCase } from "./batch60_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_scrollable_overflow_origin] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const c1 = "start-side overflow does not widen the scrollable area";
    if (shouldRunCase(case_filter, c1)) {
        const vp_ok = client.setViewport(1000, 700);
        const set_ok = vp_ok && client.setContent(
            "<style>" ++
            "  body { margin: 0; }" ++
            "  #col { width: 400px; margin: 0 auto; }" ++
            "  #bleed { width: 1000px; margin-left: -300px; height: 40px; background: #cde; }" ++
            "  #tall { height: 1400px; }" ++
            "</style>" ++
            "<div id=\"col\"><div id=\"bleed\"></div><div id=\"tall\"></div></div>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  window.scrollTo(99999, 0);" ++
            "  const col = document.getElementById('col');" ++
            "  const bleed = document.getElementById('bleed').getBoundingClientRect();" ++
            "  return Math.round(bleed.x) === 0" ++
            "    && Math.round(bleed.right) === 1000" ++
            "    && col.scrollWidth === 700" ++
            "    && col.clientWidth === 400" ++
            "    && document.body.scrollWidth === 1000" ++
            "    && document.documentElement.scrollWidth === 1000" ++
            "    && window.scrollX === 0;" ++
            "})()",
        );
        checkCase("e2e_scrollable_overflow_origin", *passed, *failed, c1, ok);
    }

    std.debug.print("[e2e_scrollable_overflow_origin] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
