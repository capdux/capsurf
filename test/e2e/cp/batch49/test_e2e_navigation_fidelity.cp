import { CdpClient, checkCase, shouldRunCase, extractJsonString } from "./batch49_helpers";

const BASE: []const u8 = "https://ks.invalid/__fixtures";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_navigation_fidelity] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "redirect chain: per-hop events, final URL and status")) {
        const net_ok = client.sendOk("Network.enable", "{}");
        const nav_ok = net_ok && client.gotoDomContentLoaded("https://ks.invalid/__fixtures/redirect-hop?n=1", 30_000);
        const url_ok = nav_ok && client.evalTrue("location.href === 'https://ks.invalid/__fixtures/lifecycle.html'");

        let hop_count: usize = 0;
        let hop1_ok = false;
        let hop3_ok = false;
        let status_ok = false;

        for (ev of client.events.items) {
            if (std.mem.indexOf(u8, ev, "\"Network.requestWillBeSent\"") != null &&
                std.mem.indexOf(u8, ev, "\"type\":\"Document\"") != null &&
                std.mem.indexOf(u8, ev, "/__fixtures/") != null)
            {
                if (hop_count == 1) {
                    hop1_ok = std.mem.indexOf(u8, ev, "\"redirectResponse\"") != null &&
                        std.mem.indexOf(u8, ev, "\"url\":\"https://ks.invalid/__fixtures/redirect-hop?n=1\"") != null;
                } else if (hop_count == 3) {
                    hop3_ok = std.mem.indexOf(u8, ev, "\"url\":\"https://ks.invalid/__fixtures/lifecycle.html\"") != null;
                }
                hop_count += 1;
            }
            if (std.mem.indexOf(u8, ev, "\"Network.responseReceived\"") != null &&
                std.mem.indexOf(u8, ev, "\"url\":\"https://ks.invalid/__fixtures/lifecycle.html\"") != null &&
                std.mem.indexOf(u8, ev, "\"status\":200") != null)
            {
                status_ok = true;
            }
        }

        const ok = url_ok && status_ok && hop_count == 4 && hop1_ok && hop3_ok;
        checkCase(
            "e2e_navigation_fidelity",
            *passed,
            *failed,
            "redirect chain: per-hop events, final URL and status",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "navigation failures: invalid URL and 204 abort")) {
        const reset_ok = client.resetTarget();
        let invalid_ok = false;
        let abort_ok = false;
        if (reset_ok) {
            if (res1 := client.send("Page.navigate", "{\"url\":\"asdfasdf\"}") catch null) {
                defer alloc.free(res1);
                invalid_ok = std.mem.indexOf(u8, res1, "\"error\"") != null &&
                    std.mem.indexOf(u8, res1, "Cannot navigate to invalid URL") != null;
            }
            if (res2 := client.send("Page.navigate", "{\"url\":\"https://ks.invalid/__fixtures/status-204\"}") catch null) {
                defer alloc.free(res2);
                const err_text = extractJsonString(res2, "errorText") orelse "";
                abort_ok = std.mem.eql(u8, err_text, "net::ERR_ABORTED");
            }
        }
        checkCase(
            "e2e_navigation_fidelity",
            *passed,
            *failed,
            "navigation failures: invalid URL and 204 abort",
            invalid_ok && abort_ok,
        );
    }

    if (shouldRunCase(case_filter, "subresource referer: full URL same-origin, honors goto referer for the doc")) {
        const reset_ok = client.resetTarget();
        const nav_ok = reset_ok && client.gotoLoadWithReferrer(
            "https://ks.invalid/__fixtures/lifecycle.html#secret-fragment",
            "http://google.com/",
            30_000,
        );
        const ok = nav_ok && client.evalTrue(
            "fetch('/__fixtures/echo-headers.json')" ++
            ".then(r => r.json())" ++
            ".then(h => h.referer === 'https://ks.invalid/__fixtures/lifecycle.html')",
        );
        checkCase(
            "e2e_navigation_fidelity",
            *passed,
            *failed,
            "subresource referer: full URL same-origin, honors goto referer for the doc",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "document.referrer: the Referer after a cross-origin redirect hop")) {
        const reset_ok = client.resetTarget();
        const nav_ok = reset_ok && client.gotoDomContentLoadedWithReferrer(
            "https://ks.invalid/__fixtures/cors-redirect?to=https%3A%2F%2Fks-alt.invalid%2F__fixtures%2Flifecycle.html",
            "https://ref.invalid/path?q=1",
            30_000,
        );
        const ok = nav_ok && client.evalTrue(
            "location.href === 'https://ks-alt.invalid/__fixtures/lifecycle.html'" ++
            " && document.referrer === 'https://ref.invalid/'",
        );
        checkCase(
            "e2e_navigation_fidelity",
            *passed,
            *failed,
            "document.referrer: the Referer after a cross-origin redirect hop",
            ok,
        );
    }

    * = BASE;
    std.debug.print("[e2e_navigation_fidelity] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
