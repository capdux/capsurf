import { CdpClient, checkCase, shouldRunCase, extractJsonI64 } from "./batch96_helpers";

struct FnLivenessBridgeStats {
    v8_pins: i64,
    weak_boa: i64,
}

fn forceCollect(client: *CdpClient): bool {
    const res = client.sendWithTarget("Kitesurf.boaForceCollect") catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn getBridgeStats(client: *CdpClient): FnLivenessBridgeStats? {
    const res = client.sendWithTarget("Kitesurf.getMemoryStats") catch return null;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"error\"") != null) return null;
    if (std.mem.indexOf(u8, res, "\"bridge\"") == null) return null;
    const v8_pins = extractJsonI64(res, "v8Pins") orelse return null;
    const weak_boa = extractJsonI64(res, "weakBoa") orelse return null;
    return FnLivenessBridgeStats{ v8_pins: v8_pins, weak_boa: weak_boa };
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_bridge_fn_liveness] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a held V8 closure stays callable while sibling proxies are collected")) {
        let ok = client.setContent("<script>window.mk = (i) => () => i;</script>");
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const mk = Reflect.get(globalThis, 'mk');" ++
                "  if (typeof mk !== 'function') return false;" ++
                "  Reflect.set(globalThis, 'held', mk(42));" ++
                "  for (let i = 0; i < 2000; i++) mk(i)();" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) {
            ok = forceCollect(*client);
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const held = Reflect.get(globalThis, 'held');" ++
                "  return typeof held === 'function' && held() === 42;" ++
                "})()",
            );
        }
        checkCase(
            "e2e_bridge_fn_liveness",
            *passed,
            *failed,
            "a held V8 closure stays callable while sibling proxies are collected",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "V8 functions and method receivers handed to boa release their pins")) {
        let ok = client.setContent(
            "<script>\n" ++
            "  window.mk = (i) => () => i;\n" ++
            "  window.mkObj = (mark) => ({ mark, getMark() { return this.mark; } });\n" ++
            "</script>",
        );
        if (ok) ok = forceCollect(*client);
        const before_opt = if (ok) getBridgeStats(*client) else null;
        if (before_opt == null) ok = false;
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const mk = Reflect.get(globalThis, 'mk');" ++
                "  const mkObj = Reflect.get(globalThis, 'mkObj');" ++
                "  if (typeof mk !== 'function' || typeof mkObj !== 'function') return false;" ++
                "  for (let i = 0; i < 2000; i++) {" ++
                "    mk(i)();" ++
                "    mkObj(i).getMark();" ++
                "  }" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) ok = forceCollect(*client);
        if (ok) ok = client.evalContains("0", "\"value\":0");
        if (ok) ok = forceCollect(*client);
        const after_opt = if (ok) getBridgeStats(*client) else null;
        if (b := before_opt) {
            if (a := after_opt) {
                ok = ok && ((a.v8_pins - b.v8_pins) < 200) && ((a.weak_boa - b.weak_boa) < 200);
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_bridge_fn_liveness",
            *passed,
            *failed,
            "V8 functions and method receivers handed to boa release their pins",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a held method keeps its receiver after the receiver's proxy is collected")) {
        let ok = client.setContent(
            "<script>\n" ++
            "  window.mkObj = (mark) => ({ mark, getMark() { return this.mark; } });\n" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const mkObj = Reflect.get(globalThis, 'mkObj');" ++
                "  if (typeof mkObj !== 'function') return false;" ++
                "  Reflect.set(globalThis, 'holder', { m: mkObj(7).getMark });" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) ok = forceCollect(*client);
        if (ok) ok = client.evalContains("0", "\"value\":0");
        if (ok) ok = forceCollect(*client);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const mkObj = Reflect.get(globalThis, 'mkObj');" ++
                "  if (typeof mkObj !== 'function') return false;" ++
                "  for (let i = 100; i < 2100; i++) mkObj(i).mark;" ++
                "  const holder = Reflect.get(globalThis, 'holder');" ++
                "  const m = typeof holder === 'object' && holder !== null ? Reflect.get(holder, 'm') : undefined;" ++
                "  if (typeof m !== 'function') return false;" ++
                "  return Reflect.apply(m, undefined, []) === 7;" ++
                "})()",
            );
        }
        checkCase(
            "e2e_bridge_fn_liveness",
            *passed,
            *failed,
            "a held method keeps its receiver after the receiver's proxy is collected",
            ok,
        );
    }

    std.debug.print("[e2e_bridge_fn_liveness] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
