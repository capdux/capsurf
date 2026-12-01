import { CdpClient, checkCase, shouldRunCase, nowMs, sleepMs } from "./batch22_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_awaited_eval_no_deadline] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const html = "<!doctype html><html><head><meta charset=\"utf-8\" /></head><body><h1 id=\"hdr\">events</h1></body></html>";

    if (shouldRunCase(case_filter, "an-awaited-promise-past-the-old-10s-cap-settles-normally")) {
        const set_ok = client.setContent(html);
        const started = nowMs();
        const val_ok = set_ok && client.evalContains(
            "new Promise((resolve) => setTimeout(() => resolve('late'), 11000))",
            "\"value\":\"late\"",
        );
        const elapsed = nowMs() - started;
        const ok = val_ok && elapsed > 10500;
        checkCase(
            "e2e_awaited_eval_no_deadline",
            *passed,
            *failed,
            "an-awaited-promise-past-the-old-10s-cap-settles-normally",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-wait-past-the-old-cap-fails-with-the-clients-own-timeout")) {
        const set_ok = client.setContent(html);
        const started = nowMs();
        let settled = false;
        let timed_out = false;
        if (set_ok) {
            while (true) {
                if (client.evalTrue("(() => false)()")) {
                    settled = true;
                    break;
                }
                if (nowMs() - started >= 11000) {
                    timed_out = true;
                    break;
                }
                sleepMs(100);
            }
        }
        const elapsed = nowMs() - started;
        const ok = set_ok && !settled && timed_out && elapsed > 10500;
        checkCase(
            "e2e_awaited_eval_no_deadline",
            *passed,
            *failed,
            "a-wait-past-the-old-cap-fails-with-the-clients-own-timeout",
            ok,
        );
    }

    std.debug.print("[e2e_awaited_eval_no_deadline] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
