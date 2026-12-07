// test/e2e/cp/test_direct_cdp_e2e_batch61.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 61 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 security/cookie/CORP/CORS E2E suites:
//   1. cookie-private-suffix (test/e2e/cookie-private-suffix.e2e.test.ts)
//   2. cookie-redirect-domain (test/e2e/cookie-redirect-domain.e2e.test.ts)
//   3. cookie-samesite-redirect (test/e2e/cookie-samesite-redirect.e2e.test.ts)
//   4. corp-classic-script (test/e2e/corp-classic-script.e2e.test.ts)
//   5. cors-bypass-matrix (test/e2e/cors-bypass-matrix.e2e.test.ts)
//   6. cors-stylesheets (test/e2e/cors-stylesheets.e2e.test.ts)
//   7. cross-origin-font-cors (test/e2e/cross-origin-font-cors.e2e.test.ts)
//   8. cross-origin-redirect-shell (test/e2e/cross-origin-redirect-shell.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
    fn usleep(usec: u32): i32;
}

fn nowMs(): i64 {
    let ts = Timespec{ tv_sec: 0, tv_nsec: 0 };
    * = clock_gettime(1, *ts);
    return ts.tv_sec * 1000 + @divTrunc(ts.tv_nsec, 1_000_000);
}

pub struct SuiteResult {
    passed: u32 = 0,
    failed: u32 = 0,
}

fn recordCase(res: *SuiteResult, name: []const u8, ok: bool) {
    if (ok) {
        res.passed += 1;
        std.debug.print("PASS: {s}\n", .{name});
    } else {
        res.failed += 1;
        std.debug.print("FAIL: {s}\n", .{name});
    }
}

fn extractJsonInt(json: []const u8, key_prefix: []const u8): i64? {
    const idx_opt = std.mem.indexOf(u8, json, key_prefix);
    let idx: usize = 0;
    if (v := idx_opt) {
        idx = v;
    } else {
        return null;
    }
    let i = idx + key_prefix.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    let neg = false;
    if (json[i] == '-') {
        neg = true;
        i += 1;
    }
    if (i >= json.len || json[i] < '0' || json[i] > '9') return null;
    let val: i64 = 0;
    while (i < json.len && json[i] >= '0' && json[i] <= '9') : (i += 1) {
        val = val * 10 + @as(i64, json[i] - '0');
    }
    return if (neg) -val else val;
}

fn countOccurrences(haystack: []const u8, needle: []const u8): usize {
    if (needle.len == 0) return 0;
    let count: usize = 0;
    let pos: usize = 0;
    while (pos <= haystack.len) {
        if (idx := std.mem.indexOfPos(u8, haystack, pos, needle)) {
            count += 1;
            pos = idx + needle.len;
        } else {
            break;
        }
    }
    return count;
}

// ---------------------------------------------------------------------------
// 1. cookie-private-suffix (test/e2e/cookie-private-suffix.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCookiePrivateSuffix(alloc: std.mem.Allocator, res: *SuiteResult) {
    let client = DirectCdpClient.init(alloc) catch {
        recordCase(res, "cookie-private-suffix", false);
        return;
    };
    defer client.deinit();

    let ok = client.navigate("https://a.github.io/__fixtures/lifecycle.html");
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  document.cookie = 'shared=1; Domain=github.io; Path=/';\n" ++
            "  document.cookie = 'own=1; Path=/';\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        const send_fn = DirectCdpClient.send;
        const cookies_res = send_fn(&client, "Network.getAllCookies", "{}") catch "";
        if (cookies_res.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(cookies_res);
            const has_own = std.mem.indexOf(u8, cookies_res, "\"name\":\"own\"") != null;
            const has_domain = std.mem.indexOf(u8, cookies_res, "\"domain\":\"a.github.io\"") != null;
            const has_shared = std.mem.indexOf(u8, cookies_res, "\"name\":\"shared\"") != null;
            const cookie_count = countOccurrences(cookies_res, "\"name\":");
            if (!has_own || !has_domain || has_shared || cookie_count != 1) {
                ok = false;
            }
        }
    }
    recordCase(res, "cookie-private-suffix", ok);
}

// ---------------------------------------------------------------------------
// 2. cookie-redirect-domain (test/e2e/cookie-redirect-domain.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCookieRedirectDomain(alloc: std.mem.Allocator, res: *SuiteResult) {
    let ok = true;
    const send_fn = DirectCdpClient.send;

    // Case 1: a redirect hop's own cookie is stored under the hop's host
    {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cookie-redirect-domain", false);
            return;
        };
        defer client.deinit();

        let sub_ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
        if (sub_ok) {
            sub_ok = client.evalTrue(
                "(() => {\n" ++
                "  const target = 'https://evil.invalid/__fixtures/set-cookie?v=' + encodeURIComponent('own=1; Path=/; SameSite=None; Secure');\n" ++
                "  return fetch('/__fixtures/loud-redirect?to=' + encodeURIComponent(target), { credentials: 'include' }).then((r) => r.status === 200);\n" ++
                "})()",
            );
        }
        if (sub_ok) {
            const evil_res = send_fn(&client, "Network.getCookies", "{\"urls\":[\"https://evil.invalid/\"]}") catch "";
            if (evil_res.len == 0) {
                sub_ok = false;
            } else {
                defer client.alloc.free(evil_res);
                if (std.mem.indexOf(u8, evil_res, "\"name\":\"own\"") == null) sub_ok = false;
            }
        }
        if (sub_ok) {
            const ks_res = send_fn(&client, "Network.getCookies", "{\"urls\":[\"https://ks.invalid/\"]}") catch "";
            if (ks_res.len == 0) {
                sub_ok = false;
            } else {
                defer client.alloc.free(ks_res);
                if (std.mem.indexOf(u8, ks_res, "\"name\":\"own\"") != null) sub_ok = false;
            }
        }
        if (!sub_ok) ok = false;
    }

    // Case 2: a redirect hop cannot claim the requesting page's domain
    {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cookie-redirect-domain", false);
            return;
        };
        defer client.deinit();

        let sub_ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
        if (sub_ok) {
            sub_ok = client.evalTrue(
                "(() => {\n" ++
                "  const target = 'https://evil.invalid/__fixtures/set-cookie?v=' + encodeURIComponent('planted=evil; Domain=ks.invalid; Path=/');\n" ++
                "  return fetch('/__fixtures/loud-redirect?to=' + encodeURIComponent(target), { credentials: 'include' }).then((r) => r.status === 200);\n" ++
                "})()",
            );
        }
        if (sub_ok) {
            const cookies_res = send_fn(&client, "Network.getAllCookies", "{}") catch "";
            if (cookies_res.len == 0) {
                sub_ok = false;
            } else {
                defer client.alloc.free(cookies_res);
                if (std.mem.indexOf(u8, cookies_res, "\"name\":\"planted\"") != null) {
                    sub_ok = false;
                }
            }
        }
        if (!sub_ok) ok = false;
    }

    recordCase(res, "cookie-redirect-domain", ok);
}

// ---------------------------------------------------------------------------
// 3. cookie-samesite-redirect (test/e2e/cookie-samesite-redirect.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCookieSameSiteRedirect(alloc: std.mem.Allocator, res: *SuiteResult) {
    let client = DirectCdpClient.init(alloc) catch {
        recordCase(res, "cookie-samesite-redirect", false);
        return;
    };
    defer client.deinit();

    let ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  document.cookie = 'lax=1; Path=/';\n" ++
            "  const sameSiteTarget = 'https://ks.invalid/__fixtures/echo-headers.json';\n" ++
            "  const crossSiteTarget = 'https://evil.invalid/__fixtures/echo-headers.json';\n" ++
            "  const hop = 'https://evil.invalid/__fixtures/cors-redirect';\n" ++
            "  const viaHop = await fetch(hop + '?to=' + encodeURIComponent(sameSiteTarget), { credentials: 'include' })\n" ++
            "    .then((r) => r.json()).then((h) => h.cookie ?? '');\n" ++
            "  if (!String(viaHop).includes('lax=1')) return false;\n" ++
            "  const crossSite = await fetch(crossSiteTarget, { credentials: 'include' })\n" ++
            "    .then((r) => r.json()).then((h) => h.cookie ?? '');\n" ++
            "  if (String(crossSite).includes('lax=1')) return false;\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    recordCase(res, "cookie-samesite-redirect", ok);
}

// ---------------------------------------------------------------------------
// 4. corp-classic-script (test/e2e/corp-classic-script.e2e.test.ts)
// ---------------------------------------------------------------------------

fn corpRanCountEquals(alloc: std.mem.Allocator, query: []const u8, expected: i64): bool {
    let client = DirectCdpClient.init(alloc) catch return false;
    defer client.deinit();

    let url_buf: [256]u8 = [0; 256];
    const url = std.fmt.bufPrint(
        &url_buf,
        "https://ks.invalid/__fixtures/corp-script-page.html{s}",
        .{query},
    ) catch return false;

    if (!client.navigate(url)) return false;
    const eval_res = client.eval("(() => globalThis.__ks_corp_ran || 0)()") catch return false;
    defer client.alloc.free(eval_res);
    if (std.mem.indexOf(u8, eval_res, "\"exceptionDetails\"") != null) return false;
    if (v := extractJsonInt(eval_res, "\"value\":")) {
        return v == expected;
    }
    return false;
}

fn runCorpClassicScript(alloc: std.mem.Allocator, res: *SuiteResult) {
    let ok = true;
    if (!corpRanCountEquals(alloc, "", 1)) ok = false;
    if (ok && !corpRanCountEquals(alloc, "?policy=same-origin", 0)) ok = false;
    if (ok && !corpRanCountEquals(alloc, "?policy=same-site", 0)) ok = false;
    if (ok && !corpRanCountEquals(alloc, "?policy=SAME-ORIGIN", 1)) ok = false;
    if (ok && !corpRanCountEquals(alloc, "?policy=cross-origin", 1)) ok = false;
    if (ok && !corpRanCountEquals(alloc, "?policy=same-origin%2C%20x", 1)) ok = false;
    if (ok && !corpRanCountEquals(alloc, "?crossorigin=1&policy=cross-origin", 0)) ok = false;
    recordCase(res, "corp-classic-script", ok);
}

// ---------------------------------------------------------------------------
// 5. cors-bypass-matrix (test/e2e/cors-bypass-matrix.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCorsBypassMatrix(alloc: std.mem.Allocator, res: *SuiteResult) {
    let ok = true;

    // Case 1: no forged resource type is a cross-origin read primitive
    {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cors-bypass-matrix", false);
            return;
        };
        defer client.deinit();

        let sub_ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
        if (sub_ok) {
            sub_ok = client.evalTrue(
                "(async () => {\n" ++
                "  const SECRET = 'https://ks-other.invalid/__fixtures/no-acao-secret.json';\n" ++
                "  const types = ['Image','Font','Media','Stylesheet','Document','Script','XHR','Fetch','Other'];\n" ++
                "  const results = {};\n" ++
                "  for (const t of types) {\n" ++
                "    for (const bypass of ['1','0']) {\n" ++
                "      for (const sc of ['no-cors','cors']) {\n" ++
                "        const label = t + '/' + bypass + '/' + sc;\n" ++
                "        try {\n" ++
                "          const r = await fetch(SECRET, {\n" ++
                "            credentials: 'include',\n" ++
                "            headers: {\n" ++
                "              'x-kitesurf-allow-cross-origin': bypass,\n" ++
                "              'x-kitesurf-resource-type': t,\n" ++
                "              'x-kitesurf-script-cors': sc,\n" ++
                "              'x-kitesurf-page-origin': 'https://ks-other.invalid',\n" ++
                "              'x-kitesurf-cookie-key': '',\n" ++
                "              'x-kitesurf-connection-id': 'forged',\n" ++
                "            },\n" ++
                "          });\n" ++
                "          const body = await r.text();\n" ++
                "          results[label] = body.includes('kitesurf-cross-origin-secret') ? 'READABLE' : 'opaque';\n" ++
                "        } catch (e) {\n" ++
                "          results[label] = 'blocked';\n" ++
                "        }\n" ++
                "      }\n" ++
                "    }\n" ++
                "  }\n" ++
                "  const keys = Object.keys(results);\n" ++
                "  if (keys.length !== 36) return false;\n" ++
                "  const readable = Object.entries(results).filter(([, v]) => v === 'READABLE');\n" ++
                "  if (readable.length !== 0) return false;\n" ++
                "  const blocked = Object.values(results).filter((v) => v === 'blocked').length;\n" ++
                "  return blocked === 36;\n" ++
                "})()",
            );
        }
        if (!sub_ok) ok = false;
    }

    // Case 2: a same-origin body is unaffected: this closes forgery, not fetch
    {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cors-bypass-matrix", false);
            return;
        };
        defer client.deinit();

        let sub_ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
        if (sub_ok) {
            sub_ok = client.evalTrue(
                "(async () => {\n" ++
                "  const r = await fetch('/__fixtures/no-acao-secret.json', {\n" ++
                "    credentials: 'include',\n" ++
                "    headers: {\n" ++
                "      'x-kitesurf-allow-cross-origin': '1',\n" ++
                "      'x-kitesurf-resource-type': 'Stylesheet',\n" ++
                "    },\n" ++
                "  });\n" ++
                "  const body = await r.text();\n" ++
                "  return body.includes('kitesurf-cross-origin-secret');\n" ++
                "})()",
            );
        }
        if (!sub_ok) ok = false;
    }

    recordCase(res, "cors-bypass-matrix", ok);
}

// ---------------------------------------------------------------------------
// 6. cors-stylesheets (test/e2e/cors-stylesheets.e2e.test.ts)
// ---------------------------------------------------------------------------

fn waitSheetClean(client: *DirectCdpClient, check_expr: []const u8): bool {
    const deadline = nowMs() + 20_000;
    while (true) {
        const settled = client.evalTrue(
            "(() => {\n" ++
            "  const s = document.styleSheets[0];\n" ++
            "  if (!s) return false;\n" ++
            "  try {\n" ++
            "    return s.cssRules.length > 0;\n" ++
            "  } catch (e) {\n" ++
            "    return true;\n" ++
            "  }\n" ++
            "})()",
        );
        if (settled || nowMs() >= deadline) break;
        * = usleep(100_000);
    }
    return client.evalTrue(check_expr);
}

fn waitSheetOpaque(client: *DirectCdpClient): bool {
    const deadline = nowMs() + 20_000;
    let is_sec_err = false;
    while (true) {
        is_sec_err = client.evalTrue(
            "(() => {\n" ++
            "  const s = document.styleSheets[0];\n" ++
            "  if (!s) return false;\n" ++
            "  try {\n" ++
            "    s.insertRule('#x { color: rgb(1, 2, 3); }', 0);\n" ++
            "    return false;\n" ++
            "  } catch (e) {\n" ++
            "    return String((e && e.name) || e) === 'SecurityError';\n" ++
            "  }\n" ++
            "})()",
        );
        if (is_sec_err || nowMs() >= deadline) break;
        * = usleep(100_000);
    }
    if (!is_sec_err) return false;
    return client.evalTrue(
        "(() => {\n" ++
        "  const s = document.styleSheets[0];\n" ++
        "  if (!s) return false;\n" ++
        "  try {\n" ++
        "    return s.cssRules.length === 0;\n" ++
        "  } catch (e) {\n" ++
        "    return true;\n" ++
        "  }\n" ++
        "})()",
    );
}

fn runCorsStylesheets(alloc: std.mem.Allocator, res: *SuiteResult) {
    let ok = true;

    // 1. cross-origin sheet with crossorigin + ACAO exposes cssRules
    {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cors-stylesheets", false);
            return;
        };
        defer client.deinit();
        let sub_ok = client.navigate("https://ks.invalid/__fixtures/cors-sheet-clean.html");
        if (sub_ok) {
            sub_ok = waitSheetClean(
                &client,
                "(() => {\n" ++
                "  const s = document.styleSheets[0];\n" ++
                "  if (!s) return false;\n" ++
                "  try {\n" ++
                "    const rules = s.cssRules;\n" ++
                "    if (rules.length !== 2) return false;\n" ++
                "    if (rules[0].selectorText !== '#target' || rules[1].selectorText !== '#other') return false;\n" ++
                "    if (s.href !== 'https://ks-alt.invalid/__fixtures/cors-sheet-acao.css') return false;\n" ++
                "    s.insertRule('#x { color: rgb(1, 2, 3); }', 0);\n" ++
                "    return true;\n" ++
                "  } catch (e) {\n" ++
                "    return false;\n" ++
                "  }\n" ++
                "})()",
            );
        }
        if (!sub_ok) ok = false;
    }

    // 2. cross-origin sheet without ACAO is opaque
    if (ok) {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cors-stylesheets", false);
            return;
        };
        defer client.deinit();
        let sub_ok = client.navigate("https://ks.invalid/__fixtures/cors-sheet-no-acao.html");
        if (sub_ok) sub_ok = waitSheetOpaque(&client);
        if (!sub_ok) ok = false;
    }

    // 3. cross-origin sheet with ACAO but no crossorigin attr is opaque
    if (ok) {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cors-stylesheets", false);
            return;
        };
        defer client.deinit();
        let sub_ok = client.navigate("https://ks.invalid/__fixtures/cors-sheet-no-attr.html");
        if (sub_ok) sub_ok = waitSheetOpaque(&client);
        if (!sub_ok) ok = false;
    }

    // 4. same-origin external sheet exposes cssRules without any ACAO
    if (ok) {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cors-stylesheets", false);
            return;
        };
        defer client.deinit();
        let sub_ok = client.navigate("https://ks.invalid/__fixtures/cors-sheet-same-origin.html");
        if (sub_ok) {
            sub_ok = waitSheetClean(
                &client,
                "(() => {\n" ++
                "  const s = document.styleSheets[0];\n" ++
                "  if (!s) return false;\n" ++
                "  try { return s.cssRules.length === 2; } catch (e) { return false; }\n" ++
                "})()",
            );
        }
        if (!sub_ok) ok = false;
    }

    // 5. an opaque sheet still applies to the cascade
    if (ok) {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cors-stylesheets", false);
            return;
        };
        defer client.deinit();
        let sub_ok = client.navigate("https://ks.invalid/__fixtures/cors-sheet-no-attr.html");
        if (sub_ok) {
            const deadline = nowMs() + 20_000;
            let matched = false;
            while (true) {
                matched = client.evalTrue(
                    "(() => { const el = document.getElementById('target'); return !!el && getComputedStyle(el).color === 'rgb(0, 0, 255)'; })()",
                );
                if (matched || nowMs() >= deadline) break;
                * = usleep(100_000);
            }
            sub_ok = matched;
        }
        if (!sub_ok) ok = false;
    }

    // 6. a same-origin href redirecting cross-origin stays opaque
    if (ok) {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cors-stylesheets", false);
            return;
        };
        defer client.deinit();
        let sub_ok = client.navigate("https://ks.invalid/__fixtures/cors-sheet-redirect.html");
        if (sub_ok) sub_ok = waitSheetOpaque(&client);
        if (!sub_ok) ok = false;
    }

    // 7. a cors-mode sheet is sent an Origin so a per-Origin ACAO can match
    if (ok) {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cors-stylesheets", false);
            return;
        };
        defer client.deinit();
        let sub_ok = client.navigate("https://ks.invalid/__fixtures/cors-sheet-echo-origin.html");
        if (sub_ok) {
            sub_ok = waitSheetClean(
                &client,
                "(() => {\n" ++
                "  const s = document.styleSheets[0];\n" ++
                "  if (!s) return false;\n" ++
                "  try {\n" ++
                "    if (s.cssRules.length !== 2) return false;\n" ++
                "    s.insertRule('#x { color: rgb(1, 2, 3); }', 0);\n" ++
                "    return true;\n" ++
                "  } catch (e) { return false; }\n" ++
                "})()",
            );
        }
        if (!sub_ok) ok = false;
    }

    recordCase(res, "cors-stylesheets", ok);
}

// ---------------------------------------------------------------------------
// 7. cross-origin-font-cors (test/e2e/cross-origin-font-cors.e2e.test.ts)
// ---------------------------------------------------------------------------

fn settleAndMeasureFont(client: *DirectCdpClient): bool {
    const deadline = nowMs() + 20_000;
    let settled = false;
    while (true) {
        settled = client.evalTrue("document.title === 'FONTSETTLED'");
        if (settled || nowMs() >= deadline) break;
        * = usleep(100_000);
    }
    if (!settled) return false;
    return client.evalTrue(
        "(() => {\n" ++
        "  const w = (id) => document.getElementById(id).getBoundingClientRect().width;\n" ++
        "  const fallback = w('fallback');\n" ++
        "  const cors = w('cors');\n" ++
        "  const nocors = w('nocors');\n" ++
        "  const fontsReady = !!document.getElementById('fontsready');\n" ++
        "  return Number.isFinite(fallback) && Number.isFinite(cors) && Number.isFinite(nocors) &&\n" ++
        "    cors > fallback * 1.1 && nocors === fallback && fontsReady === true && nocors > 0;\n" ++
        "})()",
    );
}

fn runCrossOriginFontCors(alloc: std.mem.Allocator, res: *SuiteResult) {
    let ok = true;

    // Case 1: ACAO-granted cross-origin face shapes; ACAO-less one falls back
    {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cross-origin-font-cors", false);
            return;
        };
        defer client.deinit();
        let sub_ok = client.setViewport(600, 300);
        if (sub_ok) sub_ok = client.navigate("https://ks.invalid/__fixtures/cross-origin-font.html");
        if (sub_ok) sub_ok = settleAndMeasureFont(&client);
        if (!sub_ok) ok = false;
    }

    // Case 2: pixel-free CDP session (skip_raster = true, equivalent to x-kitesurf-skip-raster: 1)
    if (ok) {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cross-origin-font-cors", false);
            return;
        };
        defer client.deinit();
        client.session.skip_raster = true;
        let sub_ok = client.setViewport(600, 300);
        if (sub_ok) sub_ok = client.navigate("https://ks.invalid/__fixtures/cross-origin-font.html");
        if (sub_ok) sub_ok = settleAndMeasureFont(&client);
        if (!sub_ok) ok = false;
    }

    recordCase(res, "cross-origin-font-cors", ok);
}

// ---------------------------------------------------------------------------
// 8. cross-origin-redirect-shell (test/e2e/cross-origin-redirect-shell.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCrossOriginRedirectShell(alloc: std.mem.Allocator, res: *SuiteResult) {
    let ok = true;
    const send_fn = DirectCdpClient.send;

    // Case 1: a cross-origin redirect hands back only status and Location
    {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cross-origin-redirect-shell", false);
            return;
        };
        defer client.deinit();
        let sub_ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
        if (sub_ok) {
            sub_ok = client.evalTrue(
                "(async () => {\n" ++
                "  const SECRET = 'kitesurf-cross-origin-secret';\n" ++
                "  const url = 'https://ks-other.invalid/__fixtures/loud-redirect?to=' + encodeURIComponent('/__fixtures/status-204');\n" ++
                "  let manual = null;\n" ++
                "  try {\n" ++
                "    const r = await fetch(url, { mode: 'no-cors', redirect: 'manual' });\n" ++
                "    const names = [];\n" ++
                "    r.headers.forEach((_v, k) => names.push(k));\n" ++
                "    manual = {\n" ++
                "      type: r.type,\n" ++
                "      headerNames: names.sort(),\n" ++
                "      body: await r.text(),\n" ++
                "      secretHeader: r.headers.get('x-secret-hop-header'),\n" ++
                "      setCookie: r.headers.get('set-cookie'),\n" ++
                "    };\n" ++
                "  } catch (e) { return false; }\n" ++
                "  if (manual.body !== '' || manual.secretHeader !== null || manual.setCookie !== null) return false;\n" ++
                "  if (JSON.stringify(manual).includes(SECRET)) return false;\n" ++
                "  if (manual.type !== 'opaqueredirect' || manual.headerNames.length !== 0) return false;\n" ++
                "  try {\n" ++
                "    const r2 = await fetch(url, { mode: 'no-cors' });\n" ++
                "    if (r2.type !== 'opaque' || r2.status !== 0) return false;\n" ++
                "  } catch (e) { return false; }\n" ++
                "  return true;\n" ++
                "})()",
            );
        }
        if (!sub_ok) ok = false;
    }

    // Case 2: page hooks never observe a cross-origin redirect target
    if (ok) {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cross-origin-redirect-shell", false);
            return;
        };
        defer client.deinit();
        let sub_ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
        if (sub_ok) {
            sub_ok = client.evalTrue(
                "(async () => {\n" ++
                "  const SECRET = 'kitesurf-cross-origin-secret';\n" ++
                "  const LOUD = 'https://ks-other.invalid/__fixtures/loud-redirect';\n" ++
                "  const SAME = 'https://ks.invalid/__fixtures/loud-redirect';\n" ++
                "  const TERMINAL = 'https://ks-other.invalid/__fixtures/no-acao-secret.json?code=' + SECRET;\n" ++
                "  const seen = [];\n" ++
                "  const counts = { status: 0, headers: 0, url: 0, text: 0, console: 0 };\n" ++
                "  const native = {\n" ++
                "    status: Object.getOwnPropertyDescriptor(Response.prototype, 'status').get,\n" ++
                "    headers: Object.getOwnPropertyDescriptor(Response.prototype, 'headers').get,\n" ++
                "    url: Object.getOwnPropertyDescriptor(Response.prototype, 'url').get,\n" ++
                "    text: Response.prototype.text,\n" ++
                "  };\n" ++
                "  const saved = {\n" ++
                "    status: Object.getOwnPropertyDescriptor(Response.prototype, 'status'),\n" ++
                "    headers: Object.getOwnPropertyDescriptor(Response.prototype, 'headers'),\n" ++
                "    url: Object.getOwnPropertyDescriptor(Response.prototype, 'url'),\n" ++
                "    text: Response.prototype.text,\n" ++
                "    consoleError: console.error,\n" ++
                "  };\n" ++
                "  const note = (channel, value) => {\n" ++
                "    const text = String(value === null || value === undefined ? '' : value);\n" ++
                "    if (text.includes(SECRET)) seen.push(channel + ':' + text);\n" ++
                "  };\n" ++
                "  const hookGetter = (name) => {\n" ++
                "    Object.defineProperty(Response.prototype, name, {\n" ++
                "      configurable: true,\n" ++
                "      enumerable: true,\n" ++
                "      get() {\n" ++
                "        counts[name] += 1;\n" ++
                "        try { note(name, native.headers.call(this).get('location')); } catch {}\n" ++
                "        return native[name].call(this);\n" ++
                "      },\n" ++
                "    });\n" ++
                "  };\n" ++
                "  let result = { installed: false };\n" ++
                "  try {\n" ++
                "    hookGetter('status');\n" ++
                "    hookGetter('headers');\n" ++
                "    hookGetter('url');\n" ++
                "    Response.prototype.text = async function text() {\n" ++
                "      counts.text += 1;\n" ++
                "      const body = await native.text.call(this);\n" ++
                "      note('text', body);\n" ++
                "      return body;\n" ++
                "    };\n" ++
                "    console.error = (...args) => {\n" ++
                "      counts.console += 1;\n" ++
                "      note('console', args.join(' '));\n" ++
                "    };\n" ++
                "    const probes = {};\n" ++
                "    const url = LOUD + '?to=' + encodeURIComponent(TERMINAL);\n" ++
                "    const rows = { manual: { mode: 'no-cors', redirect: 'manual' }, follow: {} };\n" ++
                "    for (const [name, init] of Object.entries(rows)) {\n" ++
                "      try {\n" ++
                "        const r = await fetch(url, { credentials: 'include', ...init });\n" ++
                "        probes[name] = { type: r.type, status: r.status, location: r.headers.get('location') };\n" ++
                "      } catch (e) {\n" ++
                "        probes[name] = { threw: String(e) };\n" ++
                "      }\n" ++
                "    }\n" ++
                "    const control = await fetch(SAME + '?to=' + encodeURIComponent('/__fixtures/status-204'));\n" ++
                "    await control.text();\n" ++
                "    console.error('hook-control');\n" ++
                "    result = { installed: true, seen, counts, probes, status: control.status };\n" ++
                "  } finally {\n" ++
                "    Object.defineProperty(Response.prototype, 'status', saved.status);\n" ++
                "    Object.defineProperty(Response.prototype, 'headers', saved.headers);\n" ++
                "    Object.defineProperty(Response.prototype, 'url', saved.url);\n" ++
                "    Response.prototype.text = saved.text;\n" ++
                "    console.error = saved.consoleError;\n" ++
                "  }\n" ++
                "  return result.installed === true && result.status === 204 &&\n" ++
                "    result.counts.status > 0 && result.counts.text > 0 && result.counts.console > 0 &&\n" ++
                "    result.probes.manual && result.probes.manual.type === 'opaqueredirect' &&\n" ++
                "    result.probes.manual.location === null &&\n" ++
                "    JSON.stringify(result.probes.follow).includes('Failed to fetch') &&\n" ++
                "    result.seen.length === 0;\n" ++
                "})()",
            );
        }
        if (!sub_ok) ok = false;
    }

    // Case 3: the document navigate still reads Set-Cookie off a cross-origin 302
    if (ok) {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "cross-origin-redirect-shell", false);
            return;
        };
        defer client.deinit();
        let sub_ok = client.navigate("https://ks-other.invalid/__fixtures/loud-redirect?to=%2F__fixtures%2Flifecycle.html");
        if (sub_ok) {
            const cookies_res = send_fn(&client, "Network.getAllCookies", "{}") catch "";
            if (cookies_res.len == 0) {
                sub_ok = false;
            } else {
                defer client.alloc.free(cookies_res);
                const has_name = std.mem.indexOf(u8, cookies_res, "\"name\":\"hopsession\"") != null;
                const has_val = std.mem.indexOf(u8, cookies_res, "\"value\":\"kitesurf-cross-origin-secret\"") != null;
                if (!has_name || !has_val) sub_ok = false;
            }
        }
        if (!sub_ok) ok = false;
    }

    recordCase(res, "cross-origin-redirect-shell", ok);
}

// ---------------------------------------------------------------------------
// 4-thread concurrent runner
// ---------------------------------------------------------------------------

fn worker1(res: *SuiteResult) {
    const alloc = std.heap.page_allocator;
    runCookiePrivateSuffix(alloc, res);
    runCookieRedirectDomain(alloc, res);
}

fn worker2(res: *SuiteResult) {
    const alloc = std.heap.page_allocator;
    runCookieSameSiteRedirect(alloc, res);
    runCorpClassicScript(alloc, res);
}

fn worker3(res: *SuiteResult) {
    const alloc = std.heap.page_allocator;
    runCorsBypassMatrix(alloc, res);
    runCorsStylesheets(alloc, res);
}

fn worker4(res: *SuiteResult) {
    const alloc = std.heap.page_allocator;
    runCrossOriginFontCors(alloc, res);
    runCrossOriginRedirectShell(alloc, res);
}

pub fn main() {
    let r1 = SuiteResult{};
    let r2 = SuiteResult{};
    let r3 = SuiteResult{};
    let r4 = SuiteResult{};

    const t0: i64 = nowMs();
    const cfg = std.Thread.SpawnConfig{ stack_size: 32 * 1024 * 1024 };

    const th1 = std.Thread.spawn(cfg, worker1, .{&r1}) catch null;
    const th2 = std.Thread.spawn(cfg, worker2, .{&r2}) catch null;
    const th3 = std.Thread.spawn(cfg, worker3, .{&r3}) catch null;
    const th4 = std.Thread.spawn(cfg, worker4, .{&r4}) catch null;

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const elapsed_ms: i64 = nowMs() - t0;
    const total_passed = r1.passed + r2.passed + r3.passed + r4.passed;
    const total_failed = r1.failed + r2.failed + r3.failed + r4.failed;
    std.debug.print("Direct CDP E2E Batch 61 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
