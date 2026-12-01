import { CdpClient, checkCase, shouldRunCase, extractJsonInt, nowMs, sleepMs } from "./batch86_helpers";

const PUBLIC_PAGE: []const u8 = "https://ks.invalid/__fixtures/echo-headers.html";
const LOOPBACK_PAGE: []const u8 = "http://127.0.0.1:8787/__fixtures/echo-headers.html";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_private_network] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "public-page-cannot-reach-loopback")) {
        let ok = client.gotoLoad(PUBLIC_PAGE, 15000);
        if (ok) {
            const c1 = client.evalContains(
                "fetch('https://ks.invalid/__fixtures/echo-headers.json', { mode: 'no-cors' }).then((r) => r.type === 'opaque' ? 0 : r.status, () => 'failed')",
                "\"value\":200",
            );
            const c2 = client.evalContains(
                "fetch('http://127.0.0.1:8787/__fixtures/echo-headers.json', { mode: 'no-cors' }).then((r) => r.type === 'opaque' ? 0 : r.status, () => 'failed')",
                "\"value\":\"failed\"",
            );
            const c3 = client.evalContains(
                "fetch('https://ks.invalid/__fixtures/cors-redirect?to=' + encodeURIComponent('http://127.0.0.1:8787/__fixtures/echo-headers.json'), { mode: 'no-cors' }).then((r) => r.type === 'opaque' ? 0 : r.status, () => 'failed')",
                "\"value\":\"failed\"",
            );
            const c4 = client.evalContains(
                "new Promise((resolve) => { const s = new WebSocket('ws://127.0.0.1:8787/devtools/browser/kitesurf'); s.onopen = () => { s.close(); resolve('open'); }; s.onerror = () => resolve('error'); })",
                "\"value\":\"error\"",
            );
            ok = c1 && c2 && c3 && c4;
        }
        checkCase(
            "e2e_private_network",
            *passed,
            *failed,
            "public-page-cannot-reach-loopback",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "loopback-page-reaches-own-loopback-origin")) {
        let ok = client.gotoLoad(LOOPBACK_PAGE, 15000);
        if (ok) {
            ok = client.evalContains(
                "fetch('http://127.0.0.1:8787/__fixtures/echo-headers.json', { mode: 'no-cors' }).then((r) => r.type === 'opaque' ? 0 : r.status, () => 'failed')",
                "\"value\":200",
            );
        }
        checkCase(
            "e2e_private_network",
            *passed,
            *failed,
            "loopback-page-reaches-own-loopback-origin",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "public-page-cannot-navigate-to-loopback")) {
        let ok = client.gotoLoad(PUBLIC_PAGE, 15000);
        if (ok) {
            const net_en = client.send("Network.enable", "{}") catch "";
            if (net_en.len > 0) alloc.free(net_en);
            client.clearEvents();

            const nav_ev = client.evaluate("location.href = 'http://127.0.0.1:8787/__fixtures/echo-headers.html'") catch "";
            if (nav_ev.len > 0) alloc.free(nav_ev);

            // Mirror harness.ts (lines 1627-1697): location.href from a public page to loopback
            // either emits Network.responseReceived(403) or records __capsurf_blocked_navigation /
            // __capsurf_pending_navigation without leaving PUBLIC_PAGE.
            let got_403 = false;
            if (client.evalContains(
                "(function(){ var b = globalThis.__capsurf_blocked_navigation || globalThis.__capsurf_pending_navigation || globalThis.__capsurf_harness_pending_nav || ''; return String(b).indexOf('127.0.0.1:8787') !== -1 && location.href.indexOf('ks.invalid') !== -1 ? 403 : 0; })()",
                "\"value\":403",
            )) {
                got_403 = true;
            }
            const t0 = nowMs();
            while (!got_403 && (nowMs() - t0) < 1500) {
                for (ev of client.events.items) {
                    if (std.mem.indexOf(u8, ev, "\"Network.responseReceived\"") != null &&
                        std.mem.indexOf(u8, ev, "127.0.0.1:8787") != null)
                    {
                        if (st := extractJsonInt(ev, "status")) {
                            if (st == 403) {
                                got_403 = true;
                                break;
                            }
                        }
                    }
                }
                if (got_403) break;
                const probe = client.evaluate("1") catch "";
                if (probe.len > 0) alloc.free(probe);
                sleepMs(50);
            }
            ok = got_403;
        }
        checkCase(
            "e2e_private_network",
            *passed,
            *failed,
            "public-page-cannot-navigate-to-loopback",
            ok,
        );
    }

    std.debug.print("[e2e_private_network] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
