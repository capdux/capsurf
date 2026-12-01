import { CdpClient, checkCase, shouldRunCase } from "./batch56_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_reentrant_new_function_scope] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case_name = "new Function binds its parameters when compiled from a live boa frame";
    if (shouldRunCase(case_filter, case_name)) {
        const set_ok = client.setContent(
            "<script>\n" ++
            "  window.mk = function (params, body) { return new Function(params, body); };\n" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const body = \"return a + '/' + b + '/' + Array.prototype.slice.call(arguments).join(',');\";" ++
            "  const mk = window.mk;" ++
            "  const topLevel = mk('a,b', body)(11, 22);" ++
            "  function outer(q) {" ++
            "    const z = q;" ++
            "    return mk('a,b', body)(11, 22) + '|' + z;" ++
            "  }" ++
            "  const inFunction = outer('Q');" ++
            "  function lvl1(p1) {" ++
            "    return (function lvl2(p2) {" ++
            "      return mk('a,b', body)(11, 22) + '|' + p1 + p2;" ++
            "    })('2');" ++
            "  }" ++
            "  const nested = lvl1('1');" ++
            "  return topLevel === '11/22/11,22'" ++
            "    && inFunction === '11/22/11,22|Q'" ++
            "    && nested === '11/22/11,22|12';" ++
            "})()",
        );
        checkCase("e2e_reentrant_new_function_scope", *passed, *failed, case_name, ok);
    }

    std.debug.print("[e2e_reentrant_new_function_scope] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
