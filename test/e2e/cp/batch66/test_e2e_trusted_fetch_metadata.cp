import { CdpClient, checkCase, shouldRunCase } from "./batch66_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_trusted_fetch_metadata] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "trusted-metadata-survives-repeated-reads-of-same-retry-init")) {
        const set_ok = client.setContent("<!doctype html><html><body>ok</body></html>");
        const ok = set_ok && client.evalTrue(
            "(async () => {" ++
            "  let trusted = null;" ++
            "  function captureTrustedFetch() {" ++
            "    const f = globalThis.fetch;" ++
            "    if (typeof f === 'function') trusted = f.bind(globalThis);" ++
            "  }" ++
            "  const trustedMeta = new WeakMap();" ++
            "  const trustedMetaGet = WeakMap.prototype.get.bind(trustedMeta);" ++
            "  const trustedMetaSet = WeakMap.prototype.set.bind(trustedMeta);" ++
            "  function takeTrustedRequestMeta(init) {" ++
            "    if ((typeof init !== 'object' || init === null) && typeof init !== 'function') {" ++
            "      return undefined;" ++
            "    }" ++
            "    return trustedMetaGet(init);" ++
            "  }" ++
            "  function trustedFetch(input, init, meta) {" ++
            "    const f = trusted ?? globalThis.fetch;" ++
            "    if (!meta || trusted === null) return f(input, init);" ++
            "    const withMeta = { __proto__: null, ...(init ?? {}) };" ++
            "    trustedMetaSet(withMeta, meta);" ++
            "    return f(input, withMeta);" ++
            "  }" ++
            "  const originalFetch = globalThis.fetch;" ++
            "  const expected = { resourceType: 'Stylesheet', initiator: 'parser' };" ++
            "  const seen = [];" ++
            "  globalThis.fetch = async (_input, init) => {" ++
            "    seen.push(takeTrustedRequestMeta(init));" ++
            "    seen.push(takeTrustedRequestMeta(init));" ++
            "    return new Response(null, { status: 204 });" ++
            "  };" ++
            "  try {" ++
            "    captureTrustedFetch();" ++
            "    await trustedFetch('https://ks.invalid/retry', {}, expected);" ++
            "  } finally {" ++
            "    globalThis.fetch = originalFetch;" ++
            "  }" ++
            "  return seen.length === 2" ++
            "    && seen[0] !== undefined" ++
            "    && seen[1] !== undefined" ++
            "    && seen[0].resourceType === 'Stylesheet'" ++
            "    && seen[0].initiator === 'parser'" ++
            "    && seen[1].resourceType === 'Stylesheet'" ++
            "    && seen[1].initiator === 'parser';" ++
            "})()",
        );
        checkCase(
            "e2e_trusted_fetch_metadata",
            *passed,
            *failed,
            "trusted-metadata-survives-repeated-reads-of-same-retry-init",
            ok,
        );
    }

    std.debug.print("[e2e_trusted_fetch_metadata] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
