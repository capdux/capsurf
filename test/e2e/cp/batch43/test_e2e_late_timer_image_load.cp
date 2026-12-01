import { CdpClient, checkCase, shouldRunCase } from "./batch43_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_late_timer_image_load] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "settimeout-0-inserted-image-delays-load")) {
        let ok = false;
        if (client.gotoLoad("https://ks.invalid/__fixtures/late-timer-insert.html", 30000)) {
            ok = client.evalTrue(
                "window.__timerRan === true && !!document.getElementById('late') && document.getElementById('late')?.complete === true",
            );
        }
        checkCase("e2e_late_timer_image_load", *passed, *failed, "settimeout-0-inserted-image-delays-load", ok);
    }

    std.debug.print("[e2e_late_timer_image_load] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
