import { CdpClient, checkCase, shouldRunCase } from "./batch54_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_perf_resource_timing_buffer] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "resource-timing buffer sizing preserves marks and requires an argument")) {
        const set_ok = client.setContent("<p>timing</p>");
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const setSize = Reflect.get(performance, 'setResourceTimingBufferSize');" ++
            "  if (typeof setSize !== 'function') return false;" ++
            "  performance.mark('before-sizing');" ++
            "  let missingArgument = false;" ++
            "  try {" ++
            "    setSize.call(performance);" ++
            "  } catch (error) {" ++
            "    missingArgument = String(error).includes('TypeError');" ++
            "  }" ++
            "  const res = setSize.call(performance, 10000);" ++
            "  const marks = performance.getEntriesByName('before-sizing', 'mark').length;" ++
            "  return missingArgument === true && res === undefined && marks === 1;" ++
            "})()",
        );
        checkCase(
            "e2e_perf_resource_timing_buffer",
            *passed,
            *failed,
            "resource-timing buffer sizing preserves marks and requires an argument",
            ok,
        );
    }

    std.debug.print("[e2e_perf_resource_timing_buffer] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
