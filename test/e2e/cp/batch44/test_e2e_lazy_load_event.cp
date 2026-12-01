import {
    CdpClient,
    checkCase,
    shouldRunCase,
} from "./batch44_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    const suite = "lazy_load_event";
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

    const c1 = "a loading=lazy image does not delay the load event";
    if (shouldRunCase(case_filter, c1)) {
        let ok = client.gotoLoad("https://ks.invalid/__fixtures/lazy-load-event.html", 30000);
        if (ok) {
            ok = client.evalTrue(
                "document.getElementById('eager').complete === true && document.getElementById('lazy').complete === false",
            );
        }
        if (ok) {
            ok = client.waitForTrue("document.getElementById('lazy').complete === true", 10000);
        }
        checkCase(suite, *passed, *failed, c1, ok);
    }

    const c2 = "the same tarpit WITHOUT loading=lazy still delays load";
    if (shouldRunCase(case_filter, c2)) {
        let ok = client.gotoLoad("https://ks.invalid/__fixtures/eager-slow-load.html", 30000);
        if (ok) {
            ok = client.evalTrue("document.getElementById('slow').complete === true");
        }
        checkCase(suite, *passed, *failed, c2, ok);
    }

    std.debug.print("[{s}] SUMMARY: {d} passed, {d} failed\n", .{ suite, passed, failed });
    return failed == 0;
}
