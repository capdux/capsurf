import { CdpClient, checkCase, shouldRunCase } from "./batch84_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_isolate_kill] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "target-close-target-kills-the-retired-isolate-after-session-close")) {
        let ok = client.setContent("<p>anchor</p>");
        if (ok) {
            if (doomed := client.openExtraPage() catch null) {
                ok = client.setContentFor(doomed.targetId(), doomed.sessionId(), "<p>doomed</p>");
                if (ok) {
                    if (before := client.getIsolatesKilled()) {
                        if (client.closeTargetById(doomed.targetId())) {
                            if (after := client.getIsolatesKilled()) {
                                ok = (after == before + 1);
                            } else {
                                ok = false;
                            }
                        } else {
                            ok = false;
                        }
                    } else {
                        ok = false;
                    }
                } else {
                    * = client.closeTargetById(doomed.targetId());
                }
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_isolate_kill",
            *passed,
            *failed,
            "target-close-target-kills-retired-isolate-after-session-close",
            ok,
        );
    }

    std.debug.print("[e2e_isolate_kill] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
