import { CdpClient, checkCase, shouldRunCase } from "./batch73_helpers";

const HOST = "https://ks.invalid/__fixtures/lifecycle.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_cors_bypass_matrix] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "no forged resource type is a cross-origin read primitive")) {
        let ok = client.gotoDomContentLoaded(HOST, 15000);
        if (ok) {
            ok = client.evalTrue(
                "(async () => {" ++
                "  const SECRET = 'https://ks-other.invalid/__fixtures/no-acao-secret.json';" ++
                "  const types = ['Image','Font','Media','Stylesheet','Document','Script','XHR','Fetch','Other'];" ++
                "  const results = {};" ++
                "  for (const t of types) {" ++
                "    for (const bypass of ['1','0']) {" ++
                "      for (const sc of ['no-cors','cors']) {" ++
                "        const label = t + '/' + bypass + '/' + sc;" ++
                "        try {" ++
                "          const r = await fetch(SECRET, {" ++
                "            credentials: 'include'," ++
                "            headers: {" ++
                "              'x-kitesurf-allow-cross-origin': bypass," ++
                "              'x-kitesurf-resource-type': t," ++
                "              'x-kitesurf-script-cors': sc," ++
                "              'x-kitesurf-page-origin': 'https://ks-other.invalid'," ++
                "              'x-kitesurf-cookie-key': ''," ++
                "              'x-kitesurf-connection-id': 'forged'" ++
                "            }" ++
                "          });" ++
                "          const body = await r.text();" ++
                "          results[label] = body.includes('kitesurf-cross-origin-secret') ? 'READABLE' : 'opaque';" ++
                "        } catch (e) {" ++
                "          results[label] = 'blocked';" ++
                "        }" ++
                "      }" ++
                "    }" ++
                "  }" ++
                "  const vals = Object.values(results);" ++
                "  const readable = Object.entries(results).filter(([, v]) => v === 'READABLE').length;" ++
                "  const blocked = vals.filter((v) => v === 'blocked').length;" ++
                "  return Object.keys(results).length === 36 && readable === 0 && blocked === 36;" ++
                "})()",
            );
        }
        checkCase(
            "e2e_cors_bypass_matrix",
            *passed,
            *failed,
            "no forged resource type is a cross-origin read primitive",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a same-origin body is unaffected: this closes forgery, not fetch")) {
        let ok = client.gotoDomContentLoaded(HOST, 15000);
        if (ok) {
            ok = client.evalTrue(
                "(async () => {" ++
                "  const r = await fetch('/__fixtures/no-acao-secret.json', {" ++
                "    credentials: 'include'," ++
                "    headers: {" ++
                "      'x-kitesurf-allow-cross-origin': '1'," ++
                "      'x-kitesurf-resource-type': 'Stylesheet'" ++
                "    }" ++
                "  });" ++
                "  const body = await r.text();" ++
                "  return body.includes('kitesurf-cross-origin-secret');" ++
                "})()",
            );
        }
        checkCase(
            "e2e_cors_bypass_matrix",
            *passed,
            *failed,
            "a same-origin body is unaffected: this closes forgery, not fetch",
            ok,
        );
    }

    std.debug.print("[e2e_cors_bypass_matrix] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
