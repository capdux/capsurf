import { CdpClient, checkCase, shouldRunCase } from "./batch16_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_no_set_immediate] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "set-immediate-and-clear-immediate-absent")) {
        const set_ok = client.setContent(
            "<script>globalThis.__seen = [typeof setImmediate, typeof clearImmediate, 'setImmediate' in globalThis].join();</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  return globalThis.__seen === 'undefined,undefined,false'" ++
            "    && [typeof setImmediate, typeof clearImmediate].join() === 'undefined,undefined';" ++
            "})()",
        );
        checkCase(
            "e2e_no_set_immediate",
            *passed,
            *failed,
            "set-immediate-and-clear-immediate-absent",
            ok,
        );
    }

    std.debug.print("[e2e_no_set_immediate] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
