import {
    CdpClient,
    checkCase,
    shouldRunCase,
} from "./batch44_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    const suite = "legacy_charset_sheet";
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let client = CdpClient.launch(alloc, port, dir) catch {
        std.debug.print("[{s}] FAIL: launch\n", .{suite});
        return false;
    };
    defer client.deinit();
    defer client.close();

    let passed: u32 = 0;
    let failed: u32 = 0;

    const c1 = "an iso-8859-15 stylesheet still applies";
    if (shouldRunCase(case_filter, c1)) {
        let ok = client.gotoDomContentLoaded("https://ks.invalid/__fixtures/latin1-sheet.html", 120000);
        if (ok) {
            ok = client.evalTrue(
                "getComputedStyle(document.getElementById('legacy')).backgroundColor === 'rgb(9, 87, 65)'",
            );
        }
        checkCase(suite, *passed, *failed, c1, ok);
    }

    std.debug.print("[{s}] SUMMARY: {d} passed, {d} failed\n", .{ suite, passed, failed });
    return failed == 0;
}
