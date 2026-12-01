import { CdpClient, checkCase, shouldRunCase } from "./batch72_helpers";

const PAGE: []const u8 = "https://ks.invalid/__fixtures/lifecycle.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_cookie_samesite_redirect] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "samesite-survives-cross-site-redirect-back-to-own-site")) {
        let ok = client.gotoLoad(PAGE, 30_000);
        if (ok) {
            const set_res = client.evaluate("document.cookie = \"lax=1; Path=/\"") catch "";
            if (set_res.len > 0) {
                ok = std.mem.indexOf(u8, set_res, "\"exceptionDetails\"") == null;
                alloc.free(set_res);
            } else {
                ok = false;
            }
        }
        if (ok) {
            const via_res = client.evaluate(
                "fetch(\"https://evil.invalid/__fixtures/cors-redirect?to=\" + encodeURIComponent(\"https://ks.invalid/__fixtures/echo-headers.json\"), { credentials: \"include\" }).then((r) => r.json()).then((h) => h.cookie ?? \"\")",
            ) catch "";
            if (via_res.len > 0) {
                ok = std.mem.indexOf(u8, via_res, "lax=1") != null;
                alloc.free(via_res);
            } else {
                ok = false;
            }
        }
        if (ok) {
            const cross_res = client.evaluate(
                "fetch(\"https://evil.invalid/__fixtures/echo-headers.json\", { credentials: \"include\" }).then((r) => r.json()).then((h) => h.cookie ?? \"\")",
            ) catch "";
            if (cross_res.len > 0) {
                ok = std.mem.indexOf(u8, cross_res, "lax=1") == null;
                alloc.free(cross_res);
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_cookie_samesite_redirect",
            *passed,
            *failed,
            "samesite-survives-cross-site-redirect-back-to-own-site",
            ok,
        );
    }

    std.debug.print("[e2e_cookie_samesite_redirect] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
