import { CdpClient, checkCase, shouldRunCase } from "./batch95_helpers";

const FIXTURE_HTML =
    "<!doctype html>" ++
    "<html>" ++
    "<head><meta charset=\"utf-8\" /><title>kitesurf bridge construct fixture</title></head>" ++
    "<body>" ++
    "<script>" ++
    "  globalThis.__ksNewFromV8 = function (Ctor, arg) {" ++
    "    try {" ++
    "      var inst = new Ctor(arg);" ++
    "      return {" ++
    "        sawProtoMethod: inst.sawProtoMethod," ++
    "        methodCallable: typeof inst.m === 'function'," ++
    "        methodResult: typeof inst.m === 'function' ? inst.m() : null," ++
    "        ctorArg: inst.arg" ++
    "      };" ++
    "    } catch (e) {" ++
    "      return { threw: String(e && e.message || e) };" ++
    "    }" ++
    "  };" ++
    "</script>" ++
    "</body>" ++
    "</html>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_bridge_construct] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "V8 new on a boa constructor runs boa [[Construct]]")) {
        const set_ok = client.setContent(FIXTURE_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  function Widget(arg) {" ++
            "    this.sawProtoMethod = typeof this.m === 'function';" ++
            "    this.arg = arg;" ++
            "  }" ++
            "  Widget.prototype.m = function () { return 'from-proto'; };" ++
            "  const out = globalThis.__ksNewFromV8(Widget, 'seed');" ++
            "  return out.threw === undefined" ++
            "    && out.sawProtoMethod === true" ++
            "    && out.methodCallable === true" ++
            "    && out.methodResult === 'from-proto'" ++
            "    && out.ctorArg === 'seed';" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_construct",
            *passed,
            *failed,
            "V8 new on a boa constructor runs boa [[Construct]]",
            ok,
        );
    }

    std.debug.print("[e2e_bridge_construct] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
