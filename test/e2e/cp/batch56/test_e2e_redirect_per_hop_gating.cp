import { CdpClient, checkCase, nowMs, shouldRunCase, sleepMs } from "./batch56_helpers";

const GATE = "https://ks.invalid/__fixtures/redirect-gate.html";
const HOP = "https://ks.invalid/__fixtures/loud-redirect";
const ECHO = "/__fixtures/echo-headers.html";
const HANDOFF_PAGE = "http://127.0.0.1:8787/__fixtures/redirect-gate.html";

fn waitForUrlAndReady(client: *CdpClient, expected_url: []const u8, timeout_ms: i64): bool {
    const t0 = nowMs();
    let expr_buf: [512]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "window.location.href === '{s}' && (document.readyState === 'interactive' || document.readyState === 'complete') && typeof globalThis.__ks_doc_headers === 'object'",
        .{expected_url},
    ) catch return false;
    while ((nowMs() - t0) < timeout_ms) {
        if (client.evalTrue(expr)) return true;
        sleepMs(25);
    }
    return false;
}

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_redirect_per_hop_gating] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    // 1
    const c1 = "an outbound filter is applied to a redirect hop, not only the entry URL";
    if (shouldRunCase(case_filter, c1)) {
        let ok = client.gotoDomContentLoaded(GATE, 30000);
        if (ok) {
            const fetch_expr =
                "fetch('/__fixtures/loud-redirect?to=' + encodeURIComponent('https://ks-other.invalid/__fixtures/echo-headers.json'))" ++
                ".then(r => r.status).catch(e => 'THREW:' + String(e))";
            ok = client.evalContains(fetch_expr, "\"value\":200");
            if (ok) {
                const filt_res = client.send(
                    "Kitesurf.setOutboundFilters",
                    "{\"rejectRequestPattern\":[\"^https://ks-other\\\\.invalid/\"]}",
                ) catch "";
                if (filt_res.len > 0) alloc.free(filt_res);
                ok = !client.evalContains(fetch_expr, "\"value\":200");
            }
            const clear_res = client.send("Kitesurf.setOutboundFilters", "{\"rejectRequestPattern\":[]}") catch "";
            if (clear_res.len > 0) alloc.free(clear_res);
        }
        checkCase("e2e_redirect_per_hop_gating", *passed, *failed, c1, ok);
    }

    // 2
    const c2 = "a same-origin child frame lands on the post-redirect URL";
    if (shouldRunCase(case_filter, c2)) {
        let ok = client.gotoDomContentLoaded(GATE, 30000);
        if (ok) {
            const tree = client.send("Page.getFrameTree", "{}") catch "";
            defer if (tree.len > 0) alloc.free(tree);
            ok = std.mem.indexOf(u8, tree, "\"url\":\"https://ks.invalid/__fixtures/iframe-child.html\"") != null &&
                std.mem.indexOf(u8, tree, "\"securityOrigin\":\"https://ks.invalid\"") != null;
        }
        checkCase("e2e_redirect_per_hop_gating", *passed, *failed, c2, ok);
    }

    // 3
    const c3 = "Authorization is dropped when a navigate hop changes origin";
    if (shouldRunCase(case_filter, c3)) {
        let ok = client.enableNetwork();
        if (ok) {
            const hdr = client.send("Network.setExtraHTTPHeaders", "{\"headers\":{\"Authorization\":\"Bearer ks-hop-secret\"}}") catch "";
            if (hdr.len > 0) alloc.free(hdr);
            ok = client.gotoDomContentLoaded(
                "https://ks.invalid/__fixtures/loud-redirect?to=https%3A%2F%2Fks-other.invalid%2F__fixtures%2Fecho-headers.html",
                30000,
            );
            if (ok) {
                ok = client.evalTrue("globalThis.__ks_doc_headers && globalThis.__ks_doc_headers.authorization === undefined");
            }
            const clr_hdr = client.send("Network.setExtraHTTPHeaders", "{\"headers\":{}}") catch "";
            if (clr_hdr.len > 0) alloc.free(clr_hdr);
        }
        checkCase("e2e_redirect_per_hop_gating", *passed, *failed, c3, ok);
    }

    // 4
    const c4 = "Authorization survives a same-origin navigate hop";
    if (shouldRunCase(case_filter, c4)) {
        let ok = client.enableNetwork();
        if (ok) {
            const hdr = client.send("Network.setExtraHTTPHeaders", "{\"headers\":{\"Authorization\":\"Bearer ks-hop-secret\"}}") catch "";
            if (hdr.len > 0) alloc.free(hdr);
            ok = client.gotoDomContentLoaded(
                "https://ks.invalid/__fixtures/loud-redirect?to=https%3A%2F%2Fks.invalid%2F__fixtures%2Fecho-headers.html",
                30000,
            );
            if (ok) {
                ok = client.evalTrue("globalThis.__ks_doc_headers && globalThis.__ks_doc_headers.authorization === 'Bearer ks-hop-secret'");
            }
            const clr_hdr = client.send("Network.setExtraHTTPHeaders", "{\"headers\":{}}") catch "";
            if (clr_hdr.len > 0) alloc.free(clr_hdr);
        }
        checkCase("e2e_redirect_per_hop_gating", *passed, *failed, c4, ok);
    }

    // 5
    const c5 = "a client-set Cookie is dropped when a navigate hop changes origin";
    if (shouldRunCase(case_filter, c5)) {
        let ok = client.enableNetwork();
        if (ok) {
            const hdr = client.send("Network.setExtraHTTPHeaders", "{\"headers\":{\"Cookie\":\"sid=ks-hop-secret\"}}") catch "";
            if (hdr.len > 0) alloc.free(hdr);
            ok = client.gotoDomContentLoaded(
                "https://ks.invalid/__fixtures/loud-redirect?to=https%3A%2F%2Fks-other.invalid%2F__fixtures%2Fecho-headers.html",
                30000,
            );
            if (ok) {
                ok = client.evalTrue("globalThis.__ks_doc_headers && globalThis.__ks_doc_headers.cookie === undefined");
            }
            const clr_hdr = client.send("Network.setExtraHTTPHeaders", "{\"headers\":{}}") catch "";
            if (clr_hdr.len > 0) alloc.free(clr_hdr);
        }
        checkCase("e2e_redirect_per_hop_gating", *passed, *failed, c5, ok);
    }

    // 6
    const c6 = "a page-started navigation to another origin drops the caller's credentials";
    if (shouldRunCase(case_filter, c6)) {
        let ok = client.enableNetwork();
        if (ok) {
            const hdr = client.send("Network.setExtraHTTPHeaders", "{\"headers\":{\"Authorization\":\"Bearer ks-hop-secret\",\"Cookie\":\"sid=ks\"}}") catch "";
            if (hdr.len > 0) alloc.free(hdr);
            ok = client.gotoDomContentLoaded("https://ks.invalid/__fixtures/echo-headers.html", 30000);
            if (ok) {
                const nav_res = client.evaluate("location.href = 'https://ks-other.invalid/__fixtures/echo-headers.html?landed=1'") catch "";
                if (nav_res.len > 0) alloc.free(nav_res);
                ok = waitForUrlAndReady(*client, "https://ks-other.invalid/__fixtures/echo-headers.html?landed=1", 30000);
                if (ok) {
                    ok = client.evalTrue(
                        "globalThis.__ks_doc_headers && globalThis.__ks_doc_headers.authorization === undefined && globalThis.__ks_doc_headers.cookie === undefined",
                    );
                }
            }
            const clr_hdr = client.send("Network.setExtraHTTPHeaders", "{\"headers\":{}}") catch "";
            if (clr_hdr.len > 0) alloc.free(clr_hdr);
        }
        checkCase("e2e_redirect_per_hop_gating", *passed, *failed, c6, ok);
    }

    // 7
    const c7 = "a page-started same-origin navigation keeps the caller's credentials";
    if (shouldRunCase(case_filter, c7)) {
        let ok = client.enableNetwork();
        if (ok) {
            const hdr = client.send("Network.setExtraHTTPHeaders", "{\"headers\":{\"Authorization\":\"Bearer ks-hop-secret\",\"Cookie\":\"sid=ks\"}}") catch "";
            if (hdr.len > 0) alloc.free(hdr);
            ok = client.gotoDomContentLoaded("https://ks.invalid/__fixtures/echo-headers.html", 30000);
            if (ok) {
                const nav_res = client.evaluate("location.href = 'https://ks.invalid/__fixtures/echo-headers.html?landed=1'") catch "";
                if (nav_res.len > 0) alloc.free(nav_res);
                ok = waitForUrlAndReady(*client, "https://ks.invalid/__fixtures/echo-headers.html?landed=1", 30000);
                if (ok) {
                    ok = client.evalTrue("globalThis.__ks_doc_headers && globalThis.__ks_doc_headers.authorization === 'Bearer ks-hop-secret'");
                }
            }
            const clr_hdr = client.send("Network.setExtraHTTPHeaders", "{\"headers\":{}}") catch "";
            if (clr_hdr.len > 0) alloc.free(clr_hdr);
        }
        checkCase("e2e_redirect_per_hop_gating", *passed, *failed, c7, ok);
    }

    // 8
    const c8 = "a cross-site navigate hop withholds Strict cookies but keeps Lax";
    if (shouldRunCase(case_filter, c8)) {
        let ok = client.enableNetwork();
        if (ok) {
            const clr = client.send("Network.clearBrowserCookies", "{}") catch "";
            if (clr.len > 0) alloc.free(clr);
            const ck1 = client.send("Network.setCookie", "{\"name\":\"strict\",\"value\":\"1\",\"url\":\"https://ks-other.invalid/\",\"sameSite\":\"Strict\"}") catch "";
            if (ck1.len > 0) alloc.free(ck1);
            const ck2 = client.send("Network.setCookie", "{\"name\":\"lax\",\"value\":\"1\",\"url\":\"https://ks-other.invalid/\",\"sameSite\":\"Lax\"}") catch "";
            if (ck2.len > 0) alloc.free(ck2);
            ok = client.gotoDomContentLoaded(
                "https://ks.invalid/__fixtures/loud-redirect?to=https%3A%2F%2Fks-other.invalid%2F__fixtures%2Fecho-headers.html",
                30000,
            );
            if (ok) {
                ok = client.evalTrue(
                    "(() => { const c = (globalThis.__ks_doc_headers && globalThis.__ks_doc_headers.cookie) || ''; return c.includes('lax=1') && !c.includes('strict=1'); })()",
                );
            }
            const clr2 = client.send("Network.clearBrowserCookies", "{}") catch "";
            if (clr2.len > 0) alloc.free(clr2);
        }
        checkCase("e2e_redirect_per_hop_gating", *passed, *failed, c8, ok);
    }

    // 9
    const c9 = "a same-site navigate hop keeps Strict cookies";
    if (shouldRunCase(case_filter, c9)) {
        let ok = client.enableNetwork();
        if (ok) {
            const clr = client.send("Network.clearBrowserCookies", "{}") catch "";
            if (clr.len > 0) alloc.free(clr);
            const ck = client.send("Network.setCookie", "{\"name\":\"strict\",\"value\":\"1\",\"url\":\"https://ks.invalid/\",\"sameSite\":\"Strict\"}") catch "";
            if (ck.len > 0) alloc.free(ck);
            ok = client.gotoDomContentLoaded(
                "https://ks.invalid/__fixtures/loud-redirect?to=https%3A%2F%2Fks.invalid%2F__fixtures%2Fecho-headers.html",
                30000,
            );
            if (ok) {
                ok = client.evalTrue(
                    "(() => { const c = (globalThis.__ks_doc_headers && globalThis.__ks_doc_headers.cookie) || ''; return c.includes('strict=1'); })()",
                );
            }
            const clr2 = client.send("Network.clearBrowserCookies", "{}") catch "";
            if (clr2.len > 0) alloc.free(clr2);
        }
        checkCase("e2e_redirect_per_hop_gating", *passed, *failed, c9, ok);
    }

    // 10
    const c10 = "a same-origin iframe that redirects off-origin adopts the new origin";
    if (shouldRunCase(case_filter, c10)) {
        let ok = client.gotoDomContentLoaded("https://ks.invalid/__fixtures/redirect-gate-xo.html", 30000);
        if (ok) {
            const tree = client.send("Page.getFrameTree", "{}") catch "";
            defer if (tree.len > 0) alloc.free(tree);
            ok = std.mem.indexOf(u8, tree, "\"url\":\"https://ks-other.invalid/__fixtures/lifecycle.html\"") != null &&
                std.mem.indexOf(u8, tree, "\"securityOrigin\":\"https://ks-other.invalid\"") != null;
        }
        checkCase("e2e_redirect_per_hop_gating", *passed, *failed, c10, ok);
    }

    // 11
    const c11 = "a walked redirect to a CORS denial rejects with TypeError";
    if (shouldRunCase(case_filter, c11)) {
        let ok = client.gotoDomContentLoaded(HANDOFF_PAGE, 30000);
        if (ok) {
            ok = client.evalTrue(
                "fetch('/__fixtures/loud-redirect?to=' + encodeURIComponent('https://ks-other.invalid/__fixtures/no-acao-secret.json?secret=kitesurf-native-handoff-secret'))" ++
                ".then(async r => 'STATUS:' + r.status + ':' + await r.text())" ++
                ".catch(e => 'THREW:' + String(e))" ++
                ".then(out => out === 'THREW:TypeError: Failed to fetch' && !out.includes('kitesurf-native-handoff-secret'))",
            );
        }
        checkCase("e2e_redirect_per_hop_gating", *passed, *failed, c11, ok);
    }

    // 12
    const c12 = "a native-followed malformed Location CORS denial rejects with TypeError";
    if (shouldRunCase(case_filter, c12)) {
        let ok = client.gotoDomContentLoaded(HANDOFF_PAGE, 30000);
        if (ok) {
            ok = client.evalTrue(
                "fetch('/__fixtures/invalid-location-redirect?to=' + encodeURIComponent('https://ks-other.invalid/__fixtures/no-acao-secret.json?secret=kitesurf-native-handoff-secret'))" ++
                ".then(async r => 'STATUS:' + r.status + ':' + await r.text())" ++
                ".catch(e => 'THREW:' + String(e))" ++
                ".then(out => out === 'THREW:TypeError: Failed to fetch' && !out.includes('kitesurf-native-handoff-secret'))",
            );
        }
        checkCase("e2e_redirect_per_hop_gating", *passed, *failed, c12, ok);
    }

    // 13
    const c13 = "a malformed Location with an allowed target still follows natively";
    if (shouldRunCase(case_filter, c13)) {
        let ok = client.gotoDomContentLoaded(HANDOFF_PAGE, 30000);
        if (ok) {
            ok = client.evalTrue(
                "fetch('/__fixtures/invalid-location-redirect?to=' + encodeURIComponent('/__fixtures/echo-headers.json?x='))" ++
                ".then(async r => 'STATUS:' + r.status + ':' + await r.text())" ++
                ".catch(e => 'THREW:' + String(e))" ++
                ".then(out => /^STATUS:200:/.test(out))",
            );
        }
        checkCase("e2e_redirect_per_hop_gating", *passed, *failed, c13, ok);
    }

    // 14
    const c14 = "a depth-2 frame that redirects off-origin still gets a realm";
    if (shouldRunCase(case_filter, c14)) {
        let ok = client.ensureLifecycleEnabled() && client.enableRuntime();
        if (ok) {
            client.clearEvents();
            ok = client.gotoDomContentLoaded("https://ks.invalid/__fixtures/redirect-gate-deep.html", 30000);
            if (ok) {
                const t0 = nowMs();
                let realm_seen = false;
                while ((nowMs() - t0) < 15000) {
                    const probe = client.evaluate("1") catch "";
                    if (probe.len > 0) alloc.free(probe);
                    if (client.hasEventContaining("\"Runtime.executionContextCreated\"", "\"origin\":\"https://ks-other.invalid\"")) {
                        realm_seen = true;
                        break;
                    }
                    sleepMs(25);
                }
                const tree = client.send("Page.getFrameTree", "{}") catch "";
                defer if (tree.len > 0) alloc.free(tree);
                const tree_ok = std.mem.indexOf(u8, tree, "\"securityOrigin\":\"https://ks-other.invalid\"") != null;
                ok = realm_seen && tree_ok;
            }
        }
        checkCase("e2e_redirect_per_hop_gating", *passed, *failed, c14, ok);
    }

    std.debug.print("[e2e_redirect_per_hop_gating] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
