import { CdpClient, checkCase, shouldRunCase, sendRawHttpUpgrade } from "./batch28_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_cdp_upgrade_origin] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "admits-no-origin-engine-origin-and-devtools")) {
        const s1 = sendRawHttpUpgrade(port, "");
        const s2 = sendRawHttpUpgrade(port, "http://engine.test");
        const s3 = sendRawHttpUpgrade(port, "devtools://devtools");
        const ok = s1 == 101 && s2 == 101 && s3 == 101;
        if (!ok) {
            std.debug.print("[e2e_cdp_upgrade_origin] admit statuses: {d}, {d}, {d}\n", .{ s1, s2, s3 });
        }
        checkCase(
            "e2e_cdp_upgrade_origin",
            *passed,
            *failed,
            "admits-no-origin-engine-origin-and-devtools",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "refuses-other-web-origin-or-opaque")) {
        const s1 = sendRawHttpUpgrade(port, "https://page.example");
        const s2 = sendRawHttpUpgrade(port, "null");
        const ok = s1 == 403 && s2 == 403;
        if (!ok) {
            std.debug.print("[e2e_cdp_upgrade_origin] refuse statuses: {d}, {d}\n", .{ s1, s2 });
        }
        checkCase(
            "e2e_cdp_upgrade_origin",
            *passed,
            *failed,
            "refuses-other-web-origin-or-opaque",
            ok,
        );
    }

    std.debug.print("[e2e_cdp_upgrade_origin] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
