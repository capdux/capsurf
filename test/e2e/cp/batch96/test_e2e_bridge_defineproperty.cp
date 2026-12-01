import { CdpClient, checkCase, shouldRunCase } from "./batch96_helpers";

const DEFINEPROP_HTML: []const u8 =
    "<input id=\"i\" value=\"real\" />\n" ++
    "<script>\n" ++
    "  globalThis.__ksObj = {};\n" ++
    "  globalThis.__ksReadFromV8 = function (k) { return globalThis.__ksObj[k]; };\n" ++
    "  globalThis.__ksDescFromV8 = function (k) {\n" ++
    "    var d = Object.getOwnPropertyDescriptor(globalThis.__ksObj, k);\n" ++
    "    if (!d) return \"none\";\n" ++
    "    return \"get:\" + typeof d.get + \" value:\" + typeof d.value +\n" ++
    "      \" enum:\" + d.enumerable;\n" ++
    "  };\n" ++
    "  globalThis.__ksKeysFromV8 = function () {\n" ++
    "    return Object.keys(globalThis.__ksObj).join(\",\");\n" ++
    "  };\n" ++
    "  globalThis.__ksHasFromV8 = function (k) { return k in globalThis.__ksObj; };\n" ++
    "  Object.defineProperties(globalThis.__ksObj, {\n" ++
    "    receiver: { value: \"v8-object\", configurable: true },\n" ++
    "    readReceiver: {\n" ++
    "      value: function () { return this.receiver; },\n" ++
    "      configurable: true,\n" ++
    "    },\n" ++
    "  });\n" ++
    "</script>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_bridge_defineproperty] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "Object.defineProperty from boa reaches the real V8 object")) {
        const set_ok = client.setContent(DEFINEPROP_HTML);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const g = globalThis;" ++
            "  const o = g.__ksObj;" ++
            "  if (!o) return false;" ++
            "  const r = {};" ++
            "  Object.defineProperty(o, 'acc', {" ++
            "    enumerable: true," ++
            "    get() { return 'from-getter'; }" ++
            "  });" ++
            "  r.accFromBoa = o.acc;" ++
            "  r.accFromV8 = g.__ksReadFromV8('acc');" ++
            "  r.accDescInV8 = g.__ksDescFromV8('acc');" ++
            "  r.accDescInBoa = (() => {" ++
            "    const d = Object.getOwnPropertyDescriptor(o, 'acc');" ++
            "    return d ? 'get:' + typeof d.get + ' enum:' + d.enumerable : 'none';" ++
            "  })();" ++
            "  r.accIn = 'acc' in o;" ++
            "  r.accHasInV8 = g.__ksHasFromV8('acc');" ++
            "  const boundMethod = o.readReceiver;" ++
            "  r.boundMethodReceiver = boundMethod();" ++
            "  Object.defineProperty(o, 'dat', { enumerable: true, value: 7 });" ++
            "  r.datFromBoa = o.dat;" ++
            "  r.datFromV8 = g.__ksReadFromV8('dat');" ++
            "  let n = 0;" ++
            "  Object.defineProperty(o, 'live', {" ++
            "    enumerable: true," ++
            "    get() { return ++n; }" ++
            "  });" ++
            "  r.liveA = g.__ksReadFromV8('live');" ++
            "  r.liveB = g.__ksReadFromV8('live');" ++
            "  r.keysFromBoa = Object.keys(o).sort().join(',');" ++
            "  r.keysFromV8 = g.__ksKeysFromV8().split(',').sort().join(',');" ++
            "  Object.defineProperty(o, 'tracker', {" ++
            "    configurable: true," ++
            "    enumerable: true," ++
            "    get() { return 'tracked'; }" ++
            "  });" ++
            "  r.trackerBeforeDelete = g.__ksReadFromV8('tracker');" ++
            "  r.trackerDeleteResult = delete o.tracker;" ++
            "  r.trackerAfterDeleteBoa = o.tracker === undefined ? 'gone' : 'still';" ++
            "  r.trackerAfterDeleteV8 = g.__ksDescFromV8('tracker');" ++
            "  r.accDeleteResult = delete o.acc;" ++
            "  r.accAfterDeleteBoa = o.acc === undefined ? 'gone' : 'still:' + o.acc;" ++
            "  const exports_ = {};" ++
            "  g.__ksObj.mod = exports_;" ++
            "  Object.defineProperty(exports_, '__esModule', { value: true });" ++
            "  Object.defineProperty(exports_, 'cloneDeep', {" ++
            "    enumerable: true," ++
            "    get() { return (v) => v; }" ++
            "  });" ++
            "  r.webpackShape = 'esm:' + exports_.__esModule + ' fn:' + typeof exports_.cloneDeep;" ++
            "  r.webpackCall = (0, exports_.cloneDeep)('round-trip');" ++
            "  return r.accFromBoa === 'from-getter'" ++
            "    && r.accFromV8 === 'from-getter'" ++
            "    && r.accDescInV8 === 'get:function value:undefined enum:true'" ++
            "    && r.accDescInBoa === 'get:function enum:true'" ++
            "    && r.accIn === true" ++
            "    && r.accHasInV8 === true" ++
            "    && r.boundMethodReceiver === 'v8-object'" ++
            "    && r.datFromBoa === 7" ++
            "    && r.datFromV8 === 7" ++
            "    && r.keysFromBoa === 'acc,dat,live'" ++
            "    && r.keysFromV8 === 'acc,dat,live'" ++
            "    && r.liveA === 1" ++
            "    && r.liveB === 2" ++
            "    && r.trackerBeforeDelete === 'tracked'" ++
            "    && r.trackerDeleteResult === true" ++
            "    && r.trackerAfterDeleteBoa === 'gone'" ++
            "    && r.trackerAfterDeleteV8 === 'none'" ++
            "    && r.accDeleteResult === false" ++
            "    && r.accAfterDeleteBoa === 'still:from-getter'" ++
            "    && r.webpackShape === 'esm:true fn:function'" ++
            "    && r.webpackCall === 'round-trip';" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_defineproperty",
            *passed,
            *failed,
            "Object.defineProperty from boa reaches the real V8 object",
            ok,
        );
    }

    std.debug.print("[e2e_bridge_defineproperty] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
