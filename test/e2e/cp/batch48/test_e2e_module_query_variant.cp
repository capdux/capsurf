import { CdpClient, checkCase, encodeBase64, shouldRunCase } from "./batch48_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_module_query_variant] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "module-rejected-by-integrity-pin-does-not-resolve-query-variant")) {
        const html =
            "<!doctype html><title>start</title>" ++
            "  <script type=\"module\" src=\"/__fixtures/inserted-ok.js\" integrity=\"sha384-AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\"></script>" ++
            "  <script type=\"module\">" ++
            "    import \"/__fixtures/inserted-ok.js\";" ++
            "    if (false) import(\"/__fixtures/inserted-ok.js?variant=1\");" ++
            "    document.title = \"imported\";" ++
            "  </script>";
        const html_b64 = encodeBase64(alloc, html) catch {
            checkCase("e2e_module_query_variant", *passed, *failed, "module-rejected-by-integrity-pin-does-not-resolve-query-variant", false);
            return false;
        };
        defer alloc.free(html_b64);

        client.setInterceptHtml("/variant-pin.html", html_b64);
        const fetch_ok = client.enableFetch();
        const nav_ok = fetch_ok && client.gotoLoad("https://ks.invalid/variant-pin.html", 30_000);
        * = client.disableFetch();

        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const ran = Reflect.get(window, '__insertedRan') ?? false;" ++
            "  return ran === false && document.title === 'start';" ++
            "})()",
        );
        checkCase(
            "e2e_module_query_variant",
            *passed,
            *failed,
            "module-rejected-by-integrity-pin-does-not-resolve-query-variant",
            ok,
        );
    }

    std.debug.print("[e2e_module_query_variant] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
