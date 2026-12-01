import { CdpClient, checkCase, shouldRunCase } from "./batch40_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_import_map] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    const case1 = "module scripts honor import maps";
    if (shouldRunCase(case_filter, case1)) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/importmap.html", 30_000);
        const ready = nav_ok && client.waitForTrue(
            "(() => {" ++
            "  const r = globalThis.importMapResult;" ++
            "  return !!r && r.staticAnswer !== undefined && r.dynamicAnswer !== undefined" ++
            "    && r.lazyAnswer !== undefined && r.earlyAnswer !== undefined" ++
            "    && r.lateAnswer !== undefined && r.earlyResolved !== undefined;" ++
            "})()",
            30_000,
        );
        const ok = ready && client.evalTrue(
            "(() => {" ++
            "  const r = globalThis.importMapResult;" ++
            "  return !!r" ++
            "    && r.staticAnswer === 43" ++
            "    && r.dynamicAnswer === 43" ++
            "    && r.lazyAnswer === 44" ++
            "    && r.url === 'https://ks.invalid/__fixtures/__kitesurf_inline_2.js'" ++
            "    && r.resolved === 'https://ks.invalid/__fixtures/peer.js'" ++
            "    && r.earlyAnswer === 'early'" ++
            "    && r.lateAnswer === 'early'" ++
            "    && r.earlyResolved === 'https://ks.invalid/__fixtures/importmap-early.js';" ++
            "})()",
        );
        checkCase("e2e_import_map", *passed, *failed, case1, ok);
    }

    const case2 = "a CSP-refused import map installs nothing";
    if (shouldRunCase(case_filter, case2)) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/importmap-csp.html", 30_000);
        const ready = nav_ok && client.waitForTrue(
            "(() => {" ++
            "  const r = globalThis.importMapResult;" ++
            "  return !!r && !!r.direct && r.direct.ok === 'early';" ++
            "})()",
            30_000,
        );
        const ok = ready && client.evalTrue(
            "(() => {" ++
            "  const r = globalThis.importMapResult;" ++
            "  return !!r && !!r.bare && typeof r.bare.error === 'string'" ++
            "    && r.bare.error.includes('requires an import map');" ++
            "})()",
        );
        checkCase("e2e_import_map", *passed, *failed, case2, ok);
    }

    const case3 = "an over-budget import map is ignored, not applied or fatal";
    if (shouldRunCase(case_filter, case3)) {
        const nav_ok = client.gotoLoad("https://ks.invalid/__fixtures/importmap-over-budget.html", 30_000);
        const ok = nav_ok && client.waitForTrue(
            "(() => {" ++
            "  const r = globalThis.importMapBudget;" ++
            "  return typeof r === 'string' && r.includes('requires an import map');" ++
            "})()",
            60_000,
        );
        checkCase("e2e_import_map", *passed, *failed, case3, ok);
    }

    std.debug.print("[e2e_import_map] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
