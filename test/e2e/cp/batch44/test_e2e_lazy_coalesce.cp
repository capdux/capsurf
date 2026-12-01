import {
    CdpClient,
    checkCase,
    shouldRunCase,
} from "./batch44_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    const suite = "lazy_coalesce";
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

    const c1 = "an eager img joining an inflight lazy fetch re-arms the load gate";
    if (shouldRunCase(case_filter, c1)) {
        let ok = client.gotoLoad("https://ks.invalid/__fixtures/lazy-coalesce.html", 30000);
        if (ok) {
            ok = client.evalTrue(
                "(() => { const eager = document.getElementById('eager'); return !!(eager && eager.complete); })()",
            );
        }
        checkCase(suite, *passed, *failed, c1, ok);
    }

    std.debug.print("[{s}] SUMMARY: {d} passed, {d} failed\n", .{ suite, passed, failed });
    return failed == 0;
}
