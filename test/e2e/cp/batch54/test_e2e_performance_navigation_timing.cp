import { CdpClient, checkCase, shouldRunCase } from "./batch54_helpers";

const HTML_NAV: []const u8 =
    "<script>" ++
    "  (function () {" ++
    "    var nav = performance.getEntriesByType('navigation')[0];" ++
    "    globalThis.__navReport = JSON.stringify({" ++
    "      ctor: typeof PerformanceNavigationTiming," ++
    "      isInstance: nav instanceof PerformanceNavigationTiming," ++
    "      entryType: nav && nav.entryType," ++
    "      nameMatches: !!nav && nav.name === location.href," ++
    "      type: nav && nav.type" ++
    "    });" ++
    "  })();" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_performance_navigation_timing] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "the navigation entry is a PerformanceNavigationTiming")) {
        const set_ok = client.setContent(HTML_NAV);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  if (typeof globalThis.__navReport !== 'string') return false;" ++
            "  const r = JSON.parse(globalThis.__navReport);" ++
            "  return r.ctor === 'function'" ++
            "    && r.isInstance === true" ++
            "    && r.entryType === 'navigation'" ++
            "    && r.nameMatches === true" ++
            "    && r.type === 'navigate';" ++
            "})()",
        );
        checkCase(
            "e2e_performance_navigation_timing",
            *passed,
            *failed,
            "the navigation entry is a PerformanceNavigationTiming",
            ok,
        );
    }

    std.debug.print("[e2e_performance_navigation_timing] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
