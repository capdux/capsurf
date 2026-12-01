import { CdpClient, checkCase, shouldRunCase } from "./batch34_helpers";

const FIXTURE_URL: []const u8 = "https://ks.invalid/__fixtures/echo-headers.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_fixture_script_escaping] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a header value cannot break out of the echo-headers script")) {
        let ok = false;
        const headers_params =
            "{\"headers\":{\"x-ks-probe\":\"</script><img src=x onerror=\\\"globalThis.__pwned=1\\\">\"}}";
        let headers_set = false;
        if (hres := client.send("Network.setExtraHTTPHeaders", headers_params) catch null) {
            alloc.free(hres);
            headers_set = true;
        }
        if (headers_set && client.navigate(FIXTURE_URL)) {
            ok = client.evalTrue(
                "(() => {" ++
                "  if (globalThis.__pwned !== undefined) return false;" ++
                "  if (document.querySelectorAll('img').length !== 0) return false;" ++
                "  if (document.querySelectorAll('script').length !== 1) return false;" ++
                "  const docHeaders = globalThis.__ks_doc_headers;" ++
                "  if (!docHeaders || typeof docHeaders['x-ks-probe'] !== 'string') return false;" ++
                "  if (!docHeaders['x-ks-probe'].includes('</script>') || !docHeaders['x-ks-probe'].includes('__pwned=1')) return false;" ++
                "  const pre = document.getElementById('doc-headers');" ++
                "  if (!pre) return false;" ++
                "  const rawText = pre.textContent || '';" ++
                "  if (!rawText.includes('x-ks-probe')) return false;" ++
                "  if (rawText.includes('<img')) return false;" ++
                "  return rawText.includes('\\\\u003c/script>');" ++
                "})()",
            );
        }
        checkCase(
            "e2e_fixture_script_escaping",
            *passed,
            *failed,
            "a header value cannot break out of the echo-headers script",
            ok,
        );
    }

    std.debug.print("[e2e_fixture_script_escaping] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
