import { CdpClient, checkCase, shouldRunCase } from "./batch95_helpers";

const FIXTURE_HTML =
    "<!doctype html>" ++
    "<html>" ++
    "<body>" ++
    "<script>" ++
    "  globalThis.__ksReadFromV8 = function (o) {" ++
    "    return {" ++
    "      fnName: o.fn.name," ++
    "      fnLen: o.fn.length," ++
    "      f32Name: o.f32.constructor && o.f32.constructor.name," ++
    "      u16Name: o.u16.constructor && o.u16.constructor.name," ++
    "      f32BPE: o.f32.BYTES_PER_ELEMENT" ++
    "    };" ++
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
        std.debug.print("[e2e_bridge_fn_name] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "boa function name/length survive the bridge to V8")) {
        const set_ok = client.setContent(FIXTURE_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  function namedFn(_a, _b) {}" ++
            "  const read = Reflect.get(globalThis, '__ksReadFromV8');" ++
            "  if (typeof read !== 'function') return false;" ++
            "  const out = read({ fn: namedFn, f32: new Float32Array(2), u16: new Uint16Array(2) });" ++
            "  return out.fnName === 'namedFn'" ++
            "    && out.fnLen === 2" ++
            "    && out.f32Name === 'Float32Array'" ++
            "    && out.u16Name === 'Uint16Array'" ++
            "    && out.f32BPE === 4;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_fn_name",
            *passed,
            *failed,
            "boa function name/length survive the bridge to V8",
            ok,
        );
    }

    std.debug.print("[e2e_bridge_fn_name] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
