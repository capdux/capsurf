import { CdpClient, checkCase, shouldRunCase } from "./batch31_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_eval_across_navigation] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "in-flight-evaluate-rejects-context-destroyed")) {
        let ok = false;
        if (client.setContent("<title>one</title>")) {
            const eval_id = client.sendAsync(
                client.sessionId(),
                "Runtime.evaluate",
                "{\"expression\":\"new Promise(() => {})\",\"returnByValue\":true,\"awaitPromise\":true}",
            ) catch 0;
            if (eval_id > 0) {
                const set_two_ok = client.setContent("<title>two</title>");
                if (set_two_ok) {
                    const eval_res = client.recvById(eval_id, 256) catch "";
                    if (eval_res.len > 0) {
                        defer client.alloc.free(eval_res);
                        ok = std.mem.indexOf(u8, eval_res, "Execution context was destroyed") != null ||
                            std.mem.indexOf(u8, eval_res, "Cannot find context with specified id") != null;
                        if (!ok) {
                            std.debug.print("[e2e_eval_across_navigation] eval_res={s}\n", .{eval_res});
                        }
                    }
                }
            }
        }
        checkCase(
            "e2e_eval_across_navigation",
            *passed,
            *failed,
            "in-flight-evaluate-rejects-context-destroyed",
            ok,
        );
    }

    std.debug.print("[e2e_eval_across_navigation] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
