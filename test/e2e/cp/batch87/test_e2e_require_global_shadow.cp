import { CdpClient, checkCase, shouldRunCase } from "./batch87_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_require_global_shadow] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a page-defined global require survives the bundle shadow")) {
        const set_ok = client.setContent(
            "<script>var require = { baseUrl: \"/js\" };</script>" ++
            "<script>globalThis.__requireConfig = JSON.stringify({ baseUrl: require.baseUrl });</script>" ++
            "<script>window.require = function (id) { return \"loaded:\" + id; };</script>" ++
            "<script>globalThis.__requireReport = JSON.stringify({ type: typeof require, value: require(\"x\") });</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const cfg = JSON.parse(globalThis.__requireConfig);" ++
            "  const rep = JSON.parse(globalThis.__requireReport);" ++
            "  return cfg && cfg.baseUrl === '/js' && rep && rep.type === 'function' && rep.value === 'loaded:x';" ++
            "})()",
        );
        checkCase(
            "e2e_require_global_shadow",
            *passed,
            *failed,
            "a page-defined global require survives the bundle shadow",
            ok,
        );
    }

    std.debug.print("[e2e_require_global_shadow] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
