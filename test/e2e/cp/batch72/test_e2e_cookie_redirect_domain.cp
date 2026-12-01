import { CdpClient, checkCase, shouldRunCase, hasCookie, hasCookieName } from "./batch72_helpers";

const PAGE: []const u8 = "https://ks.invalid/__fixtures/lifecycle.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_cookie_redirect_domain] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "redirect-hop-own-cookie-stored-under-hop-host")) {
        let ok = client.gotoLoad(PAGE, 30_000);
        if (ok) {
            ok = client.evalContains(
                "(() => {" ++
                "  const target = 'https://evil.invalid/__fixtures/set-cookie?v=' + encodeURIComponent('own=1; Path=/; SameSite=None; Secure');" ++
                "  return fetch('/__fixtures/loud-redirect?to=' + encodeURIComponent(target), { credentials: 'include' }).then((r) => r.status);" ++
                "})()",
                "\"value\":200",
            );
        }
        if (ok) {
            const cookies_res = client.send("Network.getAllCookies", "{}") catch "";
            defer if (cookies_res.len > 0) alloc.free(cookies_res);
            ok = cookies_res.len > 0 &&
                hasCookie(cookies_res, "own", "evil.invalid") &&
                !hasCookie(cookies_res, "own", "ks.invalid");
        }
        checkCase(
            "e2e_cookie_redirect_domain",
            *passed,
            *failed,
            "redirect-hop-own-cookie-stored-under-hop-host",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "redirect-hop-cannot-claim-requesting-page-domain")) {
        let ok = client.clearCookies() && client.resetTarget() && client.gotoLoad(PAGE, 30_000);
        if (ok) {
            ok = client.evalContains(
                "(() => {" ++
                "  const target = 'https://evil.invalid/__fixtures/set-cookie?v=' + encodeURIComponent('planted=evil; Domain=ks.invalid; Path=/');" ++
                "  return fetch('/__fixtures/loud-redirect?to=' + encodeURIComponent(target), { credentials: 'include' }).then((r) => r.status);" ++
                "})()",
                "\"value\":200",
            );
        }
        if (ok) {
            const cookies_res = client.send("Network.getAllCookies", "{}") catch "";
            defer if (cookies_res.len > 0) alloc.free(cookies_res);
            ok = cookies_res.len > 0 &&
                !hasCookie(cookies_res, "planted", "ks.invalid") &&
                !hasCookieName(cookies_res, "planted");
        }
        checkCase(
            "e2e_cookie_redirect_domain",
            *passed,
            *failed,
            "redirect-hop-cannot-claim-requesting-page-domain",
            ok,
        );
    }

    std.debug.print("[e2e_cookie_redirect_domain] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
