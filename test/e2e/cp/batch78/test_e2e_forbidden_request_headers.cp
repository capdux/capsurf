import { CdpClient, checkCase, shouldRunCase } from "./batch78_helpers";

const PAGE: []const u8 = "https://ks.invalid/__fixtures/echo-headers.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_forbidden_request_headers] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "page fetch cannot set headers the browser owns")) {
        const ok = client.gotoDomContentLoaded(PAGE, 15000) &&
            client.evalTrue(
                "(() => fetch('https://ks.invalid/__fixtures/echo-headers.json', {" ++
                "  headers: {" ++
                "    Origin: 'https://victim.example'," ++
                "    Referer: 'https://victim.example/account'," ++
                "    Cookie: 'sid=forged'," ++
                "    'Sec-Fetch-Site': 'same-origin'," ++
                "    'X-Custom': 'kept'," ++
                "  }," ++
                "}).then((r) => r.text()).then((raw) => {" ++
                "  const seen = JSON.parse(raw);" ++
                "  return seen.origin !== 'https://victim.example'" ++
                "    && !(seen.referer || '').includes('victim.example')" ++
                "    && seen.cookie === undefined" ++
                "    && seen['sec-fetch-site'] === undefined" ++
                "    && seen['x-custom'] === 'kept';" ++
                "}))()",
            );
        checkCase(
            "e2e_forbidden_request_headers",
            *passed,
            *failed,
            "page fetch cannot set headers the browser owns",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a same-origin POST still carries the document's Origin")) {
        const ok = client.gotoDomContentLoaded(PAGE, 15000) &&
            client.evalTrue(
                "(() => fetch('https://ks.invalid/__fixtures/echo-headers.json', {" ++
                "  method: 'POST'," ++
                "  body: new URLSearchParams({ a: '1' })," ++
                "}).then((r) => r.text()).then((raw) => {" ++
                "  const seen = JSON.parse(raw);" ++
                "  return seen.origin === 'https://ks.invalid';" ++
                "}))()",
            );
        checkCase(
            "e2e_forbidden_request_headers",
            *passed,
            *failed,
            "a same-origin POST still carries the document's Origin",
            ok,
        );
    }

    std.debug.print("[e2e_forbidden_request_headers] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
