import { CdpClient, checkCase, shouldRunCase } from "./batch24_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_boa_call_receiver] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "boa-call-site-receiver-reaches-unbound-v8-function")) {
        const set_ok = client.setContent(
            "<!doctype html><script>" ++
            "window.handProbe = function (cb) {" ++
            "  return cb(function () {" ++
            "    'use strict';" ++
            "    if (this === undefined || this === null) return String(this);" ++
            "    if (this === window) return 'window';" ++
            "    return typeof this + ':' + (typeof this === 'object' ? JSON.stringify(this) : String(this));" ++
            "  });" ++
            "};" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const hand = Reflect.get(window, 'handProbe');" ++
            "  if (typeof hand !== 'function') return false;" ++
            "  const got = hand((f) => [" ++
            "    Reflect.apply(f, 'abc', [])," ++
            "    [0].map(f, 5)[0]," ++
            "    Reflect.apply(f, true, [])," ++
            "    Reflect.apply(f, null, [])," ++
            "    Reflect.apply(f, globalThis, [])," ++
            "    Reflect.apply(f, { k: 1 }, [])," ++
            "    f()," ++
            "    f.call('abc')" ++
            "  ]);" ++
            "  const exp = ['string:abc','number:5','boolean:true','null','window','object:{\"k\":1}','undefined','string:abc'];" ++
            "  return Array.isArray(got) && got.length === exp.length && exp.every((v, i) => got[i] === v);" ++
            "})()",
        );
        checkCase(
            "e2e_boa_call_receiver",
            *passed,
            *failed,
            "boa-call-site-receiver-reaches-unbound-v8-function",
            ok,
        );
    }

    std.debug.print("[e2e_boa_call_receiver] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
