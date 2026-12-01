import { CdpClient, checkCase, shouldRunCase } from "./batch85_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_native_function_shape] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "engine-functions-stringify-as-native-code")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title><script>" ++
            "  var F = Function.prototype.toString;" ++
            "  function pageFn(a) { return a + 1; }" ++
            "  var d = Object.getOwnPropertyDescriptor(Node.prototype, \"firstChild\");" ++
            "  document.title = JSON.stringify({" ++
            "    timeout: F.call(setTimeout)," ++
            "    timeoutName: setTimeout.name," ++
            "    rafViaWindow: F.call(window.requestAnimationFrame)," ++
            "    createElement: F.call(document.createElement)," ++
            "    getter: F.call(d.get)," ++
            "    fn: [Function.name, F.call(Function)]," ++
            "    toStringItself: F.call(F)," ++
            "    page: F.call(pageFn)," ++
            "    pageArrow: String(() => 1)," ++
            "  });" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(document.title || 'null');" ++
            "  if (!r) return false;" ++
            "  return r.timeout === 'function setTimeout() { [native code] }'" ++
            "    && r.timeoutName === 'setTimeout'" ++
            "    && r.rafViaWindow === 'function requestAnimationFrame() { [native code] }'" ++
            "    && r.createElement === 'function createElement() { [native code] }'" ++
            "    && r.getter === 'function get firstChild() { [native code] }'" ++
            "    && JSON.stringify(r.fn) === JSON.stringify(['Function', 'function Function() { [native code] }'])" ++
            "    && r.toStringItself === 'function toString() { [native code] }'" ++
            "    && r.page === 'function pageFn(a) { return a + 1; }'" ++
            "    && r.pageArrow === '() => 1';" ++
            "})()",
        );
        checkCase(
            "e2e_native_function_shape",
            *passed,
            *failed,
            "engine-functions-stringify-as-native-code",
            ok,
        );
    }

    std.debug.print("[e2e_native_function_shape] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
