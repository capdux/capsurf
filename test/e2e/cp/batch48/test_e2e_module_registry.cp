import { CdpClient, checkCase, shouldRunCase } from "./batch48_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_module_registry] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "module-graph-resolves-through-new-module-registry")) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/module-registry.html", 30_000);
        const done_ok = nav_ok && client.waitForTrue("Boolean(globalThis.registryResult?.done)", 15_000);
        const ok = done_ok && client.evalTrue(
            "(() => {" ++
            "  const r = globalThis.registryResult;" ++
            "  const tla = globalThis.registryTla;" ++
            "  if (!r || !tla) return false;" ++
            "  const ORIGIN = 'https://ks.invalid';" ++
            "  const ALT_ORIGIN = 'https://ks-alt.invalid';" ++
            "  if (r.lib !== `lib:${ALT_ORIGIN}/__fixtures/module-registry-lib.js`) return false;" ++
            "  if (!r.mutableExports || r.mutableExports.incrementedCount !== 1 ||" ++
            "      r.mutableExports.firstInitializedValue !== 'first' ||" ++
            "      r.mutableExports.secondInitializedValue !== 'second') return false;" ++
            "  if (JSON.stringify(r.config) !== JSON.stringify({ greeting: 'hello' })) return false;" ++
            "  if (JSON.stringify(r.dynamicConfig) !== JSON.stringify({ greeting: 'hello' })) return false;" ++
            "  if (r.queryA !== `${ORIGIN}/__fixtures/module-registry-meta.js?v=a`) return false;" ++
            "  if (r.queryB !== `${ORIGIN}/__fixtures/module-registry-meta.js?v=b`) return false;" ++
            "  if (r.metaUrl !== `${ORIGIN}/__fixtures/__kitesurf_inline_0.js`) return false;" ++
            "  if (!r.css || r.css.name !== 'TypeError' || r.css.message !== 'Unsupported import attribute type: \"css\"') return false;" ++
            "  if (!r.bareResolve || r.bareResolve.name !== 'TypeError' || r.bareResolve.message !== 'Bare module specifier requires an import map: react') return false;" ++
            "  if (JSON.stringify(r.fallbackJson) !== JSON.stringify({ loader: 'boa-fallback' })) return false;" ++
            "  if (typeof r.jsonTypedJs !== 'string' || !/module refused for \\S+\\/module-registry-live-reader\\.js.*JSON/s.test(r.jsonTypedJs)) return false;" ++
            "  if (JSON.stringify(r.typedConfig) !== JSON.stringify({ greeting: 'hello' })) return false;" ++
            "  if (typeof r.fallbackMalformed !== 'string' || !/module refused for \\S+\\/module-registry-malformed\\.json.*SyntaxError/s.test(r.fallbackMalformed)) return false;" ++
            "  if (JSON.stringify(r.boaLiveCount) !== JSON.stringify([1, 2, 2])) return false;" ++
            "  if (r.done !== true) return false;" ++
            "  if (tla.greeting !== 'hello' || tla.dclBefore !== false) return false;" ++
            "  return true;" ++
            "})()",
        );
        checkCase(
            "e2e_module_registry",
            *passed,
            *failed,
            "module-graph-resolves-through-new-module-registry",
            ok,
        );
    }

    std.debug.print("[e2e_module_registry] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
