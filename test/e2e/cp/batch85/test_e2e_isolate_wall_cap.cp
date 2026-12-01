import { CdpClient, checkCase, nowMs, pollReadable, shouldRunCase } from "./batch85_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launchWithTimeout(alloc, port, dir, 5000) catch |e| {
        std.debug.print("[e2e_isolate_wall_cap] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "wall-clock-cap-kills-page-isolate")) {
        if (r1 := client.send("Runtime.enable", "{}") catch null) {
            alloc.free(r1);
        }
        if (r2 := client.send("Inspector.enable", "{}") catch null) {
            alloc.free(r2);
        }

        const set_ok = client.setContent(
            "<!doctype html><html><body><h1>wall-cap</h1><script>globalThis.__alive = true;</script></body></html>",
        );

        let saw_crash = false;
        let saw_wall_clock = false;
        const deadline = nowMs() + 4500;
        while (nowMs() < deadline) {
            if (!pollReadable(client.tr.fd, 250)) continue;
            if (frame := client.tr.recvTextFrame()) {
                defer alloc.free(frame);
                if (std.mem.indexOf(u8, frame, "Inspector.targetCrashed") != null) {
                    saw_crash = true;
                }
                if (std.mem.indexOf(u8, frame, "wall-clock time limit (4000 ms)") != null) {
                    saw_wall_clock = true;
                }
                if (saw_crash && saw_wall_clock) break;
            } else {
                break;
            }
        }

        let eval_rejected_wall_cap = false;
        if (eval_res := client.evaluate("1 + 1") catch null) {
            defer alloc.free(eval_res);
            eval_rejected_wall_cap = std.mem.indexOf(u8, eval_res, "wall-clock cap") != null;
        }

        const ok = set_ok && saw_crash && saw_wall_clock && eval_rejected_wall_cap;
        checkCase(
            "e2e_isolate_wall_cap",
            *passed,
            *failed,
            "wall-clock-cap-kills-page-isolate",
            ok,
        );
    }

    std.debug.print("[e2e_isolate_wall_cap] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
