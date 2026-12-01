import { CdpClient, checkCase, shouldRunCase } from "./batch84_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_internals_not_global] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "engine-hooks-are-not-page-globals")) {
        const set_ok = client.setContent(
            "<script>" ++
            "const prefix = /^__(ks|KS|Ks|memprof)/;" ++
            "const key = Symbol.for(\"kitesurf.internals\");" ++
            "const descriptor = Object.getOwnPropertyDescriptor(globalThis, key);" ++
            "document.body.dataset.out = JSON.stringify({" ++
            "  globals: Object.getOwnPropertyNames(globalThis).filter((n) => prefix.test(n)).sort()," ++
            "  windowKeys: Object.keys(window).filter((n) => prefix.test(n))," ++
            "  recordIsObject: typeof globalThis[key] === \"object\"," ++
            "  enumerable: descriptor && descriptor.enumerable," ++
            "  writable: descriptor && descriptor.writable," ++
            "  configurable: descriptor && descriptor.configurable," ++
            "  hookOnRecord: typeof globalThis[key].pumpDueTimers," ++
            "});" ++
            "</script>",
        );
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  const out = JSON.parse(document.body.dataset.out ?? 'null');" ++
            "  if (!out) return false;" ++
            "  const globalsOk = Array.isArray(out.globals)" ++
            "    && out.globals.length === 2" ++
            "    && out.globals[0] === '__ks_import'" ++
            "    && out.globals[1] === '__ks_resolve_import_map';" ++
            "  const windowKeysOk = Array.isArray(out.windowKeys) && out.windowKeys.length === 0;" ++
            "  return globalsOk" ++
            "    && windowKeysOk" ++
            "    && out.recordIsObject === true" ++
            "    && out.enumerable === false" ++
            "    && out.writable === false" ++
            "    && out.configurable === false" ++
            "    && out.hookOnRecord === 'function';" ++
            "})()",
        );
        checkCase(
            "e2e_internals_not_global",
            *passed,
            *failed,
            "engine-hooks-are-not-page-globals",
            ok,
        );
    }

    std.debug.print("[e2e_internals_not_global] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
