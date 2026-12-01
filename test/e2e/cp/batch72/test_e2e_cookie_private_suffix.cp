import { CdpClient, checkCase, shouldRunCase, hasCookie, countCookies } from "./batch72_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_cookie_private_suffix] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "tenant-shared-hosting-suffix-cannot-set-sibling-cookie")) {
        let ok = client.gotoLoad("https://a.github.io/__fixtures/lifecycle.html", 30_000);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  document.cookie = 'shared=1; Domain=github.io; Path=/';" ++
                "  document.cookie = 'own=1; Path=/';" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) {
            const cookies_res = client.send("Network.getAllCookies", "{}") catch "";
            defer if (cookies_res.len > 0) alloc.free(cookies_res);
            ok = cookies_res.len > 0 &&
                hasCookie(cookies_res, "own", "a.github.io") &&
                countCookies(cookies_res) == 1;
        }
        checkCase(
            "e2e_cookie_private_suffix",
            *passed,
            *failed,
            "tenant-shared-hosting-suffix-cannot-set-sibling-cookie",
            ok,
        );
    }

    std.debug.print("[e2e_cookie_private_suffix] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
