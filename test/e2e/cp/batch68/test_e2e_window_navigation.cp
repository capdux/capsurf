import { CdpClient, checkCase, shouldRunCase } from "./batch68_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_window_navigation] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a-Navigation-API-feature-check-finds-no-partial-stub")) {
        const html =
            "<script>" ++
            "  window.__checked = 'skipped';" ++
            "  if ('navigation' in window && window.navigation) {" ++
            "    window.navigation.addEventListener('navigate', function () {});" ++
            "    window.__checked = 'listened';" ++
            "  }" ++
            "</script>";
        const nav_ok = client.gotoDataHtmlDomContentLoaded(html, 15000);
        const ok = nav_ok && client.evalTrue(
            "Reflect.get(globalThis, '__checked') === 'skipped'",
        );
        checkCase(
            "e2e_window_navigation",
            *passed,
            *failed,
            "a-Navigation-API-feature-check-finds-no-partial-stub",
            ok,
        );
    }

    std.debug.print("[e2e_window_navigation] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
