import { CdpClient, checkCase, shouldRunCase } from "./batch32_helpers";

const PAGE: []const u8 = "https://ks.invalid/__fixtures/policy-doc.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_fetch_cache_mode_cors] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a cross-origin fetch with a cache mode is not preflighted")) {
        const nav_ok = client.navigate(PAGE);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const url = 'https://ks-other.invalid/__fixtures/policy-script.js?tag=cache';" ++
            "  const attempt = async (init) => {" ++
            "    try {" ++
            "      const res = await fetch(url, init);" ++
            "      return 'ok:' + res.status;" ++
            "    } catch (e) {" ++
            "      return 'failed:' + e.name;" ++
            "    }" ++
            "  };" ++
            "  const outcome = {" ++
            "    noStore: await attempt({ cache: 'no-store' })," ++
            "    noCache: await attempt({ cache: 'no-cache' })," ++
            "    pageHeader: await attempt({ headers: { 'Cache-Control': 'no-cache' } })," ++
            "    both: await attempt({ cache: 'no-store', headers: { 'Cache-Control': 'no-cache' } })," ++
            "  };" ++
            "  return JSON.stringify(outcome) === JSON.stringify({" ++
            "    noStore: 'ok:200'," ++
            "    noCache: 'ok:200'," ++
            "    pageHeader: 'failed:TypeError'," ++
            "    both: 'failed:TypeError'," ++
            "  });" ++
            "})()",
        );

        checkCase(
            "e2e_fetch_cache_mode_cors",
            *passed,
            *failed,
            "a cross-origin fetch with a cache mode is not preflighted",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a cache mode's own header does not join a page header's preflight")) {
        const nav_ok = client.navigate(PAGE);
        const ok = nav_ok && client.evalTrue(
            "(async () => {" ++
            "  const base = 'https://ks-other.invalid/__fixtures/allow-headers';" ++
            "  const attempt = async (allow) => {" ++
            "    try {" ++
            "      const res = await fetch(base + '?allow=' + allow, {" ++
            "        cache: 'no-store'," ++
            "        headers: { 'Cache-Control': 'no-cache' }," ++
            "      });" ++
            "      return 'ok:' + res.status;" ++
            "    } catch (e) {" ++
            "      return 'failed:' + e.name;" ++
            "    }" ++
            "  };" ++
            "  const outcome = { allowed: await attempt('cache-control'), refused: await attempt('') };" ++
            "  return JSON.stringify(outcome) === JSON.stringify({ allowed: 'ok:200', refused: 'failed:TypeError' });" ++
            "})()",
        );

        checkCase(
            "e2e_fetch_cache_mode_cors",
            *passed,
            *failed,
            "a cache mode's own header does not join a page header's preflight",
            ok,
        );
    }

    std.debug.print(
        "[e2e_fetch_cache_mode_cors] Summary: passed={d}, failed={d}\n",
        .{ passed, failed },
    );
    return failed == 0;
}
