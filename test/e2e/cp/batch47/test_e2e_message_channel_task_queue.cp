import { CdpClient, checkCase, shouldRunCase } from "./batch47_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_message_channel_task_queue] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a posted message does not wait behind overdue timers")) {
        const set_ok = client.setContent(
            "<p>ports</p><script>" ++
            "  const seen = [];" ++
            "  for (let i = 0; i < 10; i++) setTimeout(() => seen.push('t'), 0);" ++
            "  const c = new MessageChannel();" ++
            "  c.port1.onmessage = () => {" ++
            "    seen.push('m');" ++
            "    void Promise.resolve().then(() => seen.push('micro'));" ++
            "  };" ++
            "  c.port2.postMessage(0);" ++
            "  setTimeout(() => { globalThis.__order = seen.join(''); }, 50);" ++
            "</script>",
        );
        const waited = set_ok && client.waitForFunction("typeof globalThis.__order === 'string'", 10_000);
        const ok = waited && client.evalTrue(
            "(() => {" ++
            "  const order = globalThis.__order;" ++
            "  return typeof order === 'string'" ++
            "    && order.indexOf('m') >= 0" ++
            "    && order.indexOf('m') < order.lastIndexOf('t')" ++
            "    && order.includes('mmicro');" ++
            "})()",
        );
        checkCase(
            "e2e_message_channel_task_queue",
            *passed,
            *failed,
            "a posted message does not wait behind overdue timers",
            ok,
        );
    }

    std.debug.print("[e2e_message_channel_task_queue] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
