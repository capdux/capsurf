import { CdpClient, checkCase, shouldRunCase } from "./batch14_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_window_constructors] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "constructors-read-through-window-keep-prototype")) {
        const set_ok = client.setContent(
            "<!doctype html><title>t</title><script>" ++
            "  function Base() {}" ++
            "  function Child() {}" ++
            "  Child.prototype = Object.create(Base.prototype);" ++
            "</script><script>" ++
            "  var r = {" ++
            "    fnProto: typeof self.Function.prototype," ++
            "    fnToString: typeof self.Function.prototype.toString," ++
            "    nativeCheck: /native code/.test(self.Function.prototype.toString.call(Object))," ++
            "    child: self.Child === Child && new self.Child() instanceof Base," ++
            "    timer: typeof self.setTimeout(function () {}, 0)" ++
            "  };" ++
            "  document.title = JSON.stringify(r);" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(document.title);" ++
            "  return r.fnProto === 'function'" ++
            "    && r.fnToString === 'function'" ++
            "    && r.nativeCheck === true" ++
            "    && r.child === true" ++
            "    && r.timer === 'number';" ++
            "})()",
        );
        checkCase(
            "e2e_window_constructors",
            *passed,
            *failed,
            "constructors-read-through-window-keep-prototype",
            ok,
        );
    }

    std.debug.print("[e2e_window_constructors] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
