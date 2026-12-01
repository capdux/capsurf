import { CdpClient, checkCase, nowMs, shouldRunCase, sleepMs } from "./batch73_helpers";

const FIXTURE_CLEAN = "https://ks.invalid/__fixtures/cors-sheet-clean.html";
const FIXTURE_NO_ACAO = "https://ks.invalid/__fixtures/cors-sheet-no-acao.html";
const FIXTURE_NO_ATTR = "https://ks.invalid/__fixtures/cors-sheet-no-attr.html";
const FIXTURE_SAME_ORIGIN = "https://ks.invalid/__fixtures/cors-sheet-same-origin.html";
const FIXTURE_REDIRECT = "https://ks.invalid/__fixtures/cors-sheet-redirect.html";
const FIXTURE_ECHO_ORIGIN = "https://ks.invalid/__fixtures/cors-sheet-echo-origin.html";

const READ_SHEET_SETTLED_EXPR =
    "(() => {" ++
    "  const sheet = document.styleSheets[0];" ++
    "  if (!sheet) return 'no-sheet';" ++
    "  try {" ++
    "    const rules = sheet.cssRules;" ++
    "    if (rules.length === 0) return 'pending';" ++
    "    const selectors = [];" ++
    "    for (let i = 0; i < rules.length; i++) {" ++
    "      const r = rules[i];" ++
    "      if (r && typeof r.selectorText === 'string') selectors.push(r.selectorText);" ++
    "    }" ++
    "    return JSON.stringify({ ok: true, error: '', count: rules.length, selectors, href: String(sheet.href ?? '') });" ++
    "  } catch (e) {" ++
    "    return JSON.stringify({ ok: false, error: String((e && e.name) || e), count: 0, selectors: [], href: String(sheet.href ?? '') });" ++
    "  }" ++
    "})()";

const PROBE_INSERT_RULE_EXPR =
    "(() => {" ++
    "  const sheet = document.styleSheets[0];" ++
    "  if (!sheet) return 'no-sheet';" ++
    "  try {" ++
    "    sheet.insertRule('#x { color: rgb(1, 2, 3); }', 0);" ++
    "    return 'OK';" ++
    "  } catch (e) {" ++
    "    return String((e && e.name) || e);" ++
    "  }" ++
    "})()";

const READ_SHEET_COUNT_ZERO_EXPR =
    "(() => {" ++
    "  const sheet = document.styleSheets[0];" ++
    "  if (!sheet) return false;" ++
    "  try {" ++
    "    return sheet.cssRules.length === 0;" ++
    "  } catch (e) {" ++
    "    return true;" ++
    "  }" ++
    "})()";

fn waitCleanSheet(client: *CdpClient, alloc: std.mem.Allocator): ([]u8)? {
    const deadline = nowMs() + 20000;
    while (true) {
        const res = client.evaluate(READ_SHEET_SETTLED_EXPR) catch return null;
        const settled = std.mem.indexOf(u8, res, "no-sheet") == null &&
            std.mem.indexOf(u8, res, "\"pending\"") == null;
        if (settled || nowMs() > deadline) {
            return res;
        }
        alloc.free(res);
        sleepMs(250);
    }
    return null;
}

fn waitOpaqueSheet(client: *CdpClient): bool {
    const deadline = nowMs() + 20000;
    while (true) {
        if (client.evalContains(PROBE_INSERT_RULE_EXPR, "SecurityError")) {
            return true;
        }
        if (nowMs() > deadline) return false;
        sleepMs(250);
    }
    return false;
}

fn pollComputedColor(client: *CdpClient): bool {
    const deadline = nowMs() + 20000;
    while (true) {
        if (client.evalContains(
            "(() => { const el = document.getElementById('target'); return el ? getComputedStyle(el).color : ''; })()",
            "rgb(0, 0, 255)",
        )) {
            return true;
        }
        if (nowMs() > deadline) return false;
        sleepMs(250);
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
        std.debug.print("[e2e_cors_stylesheets] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "cross-origin sheet with crossorigin + ACAO exposes cssRules")) {
        let ok = client.gotoDomContentLoaded(FIXTURE_CLEAN, 30000);
        if (ok) {
            if (res := waitCleanSheet(*client, alloc)) {
                defer alloc.free(res);
                ok = std.mem.indexOf(u8, res, "\\\"ok\\\":true") != null &&
                    std.mem.indexOf(u8, res, "\\\"error\\\":\\\"\\\"") != null &&
                    std.mem.indexOf(u8, res, "\\\"count\\\":2") != null &&
                    std.mem.indexOf(u8, res, "[\\\"#target\\\",\\\"#other\\\"]") != null &&
                    std.mem.indexOf(u8, res, "https://ks-alt.invalid/__fixtures/cors-sheet-acao.css") != null &&
                    client.evalContains(PROBE_INSERT_RULE_EXPR, "\"value\":\"OK\"");
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_cors_stylesheets",
            *passed,
            *failed,
            "cross-origin sheet with crossorigin + ACAO exposes cssRules",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "cross-origin sheet without ACAO is opaque")) {
        const ok = client.gotoDomContentLoaded(FIXTURE_NO_ACAO, 30000) &&
            waitOpaqueSheet(*client) &&
            client.evalTrue(READ_SHEET_COUNT_ZERO_EXPR);
        checkCase(
            "e2e_cors_stylesheets",
            *passed,
            *failed,
            "cross-origin sheet without ACAO is opaque",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "cross-origin sheet with ACAO but no crossorigin attr is opaque")) {
        const ok = client.gotoDomContentLoaded(FIXTURE_NO_ATTR, 30000) &&
            waitOpaqueSheet(*client) &&
            client.evalTrue(READ_SHEET_COUNT_ZERO_EXPR);
        checkCase(
            "e2e_cors_stylesheets",
            *passed,
            *failed,
            "cross-origin sheet with ACAO but no crossorigin attr is opaque",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "same-origin external sheet exposes cssRules without any ACAO")) {
        let ok = client.gotoDomContentLoaded(FIXTURE_SAME_ORIGIN, 30000);
        if (ok) {
            if (res := waitCleanSheet(*client, alloc)) {
                defer alloc.free(res);
                ok = std.mem.indexOf(u8, res, "\\\"ok\\\":true") != null &&
                    std.mem.indexOf(u8, res, "\\\"error\\\":\\\"\\\"") != null &&
                    std.mem.indexOf(u8, res, "\\\"count\\\":2") != null;
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_cors_stylesheets",
            *passed,
            *failed,
            "same-origin external sheet exposes cssRules without any ACAO",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an opaque sheet still applies to the cascade")) {
        const ok = client.gotoDomContentLoaded(FIXTURE_NO_ATTR, 30000) &&
            pollComputedColor(*client);
        checkCase(
            "e2e_cors_stylesheets",
            *passed,
            *failed,
            "an opaque sheet still applies to the cascade",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a same-origin href redirecting cross-origin stays opaque")) {
        const ok = client.gotoDomContentLoaded(FIXTURE_REDIRECT, 30000) &&
            waitOpaqueSheet(*client) &&
            client.evalTrue(READ_SHEET_COUNT_ZERO_EXPR);
        checkCase(
            "e2e_cors_stylesheets",
            *passed,
            *failed,
            "a same-origin href redirecting cross-origin stays opaque",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a cors-mode sheet is sent an Origin so a per-Origin ACAO can match")) {
        let ok = client.gotoDomContentLoaded(FIXTURE_ECHO_ORIGIN, 30000);
        if (ok) {
            if (res := waitCleanSheet(*client, alloc)) {
                defer alloc.free(res);
                ok = std.mem.indexOf(u8, res, "\\\"ok\\\":true") != null &&
                    std.mem.indexOf(u8, res, "\\\"error\\\":\\\"\\\"") != null &&
                    std.mem.indexOf(u8, res, "\\\"count\\\":2") != null &&
                    client.evalContains(PROBE_INSERT_RULE_EXPR, "\"value\":\"OK\"");
            } else {
                ok = false;
            }
        }
        checkCase(
            "e2e_cors_stylesheets",
            *passed,
            *failed,
            "a cors-mode sheet is sent an Origin so a per-Origin ACAO can match",
            ok,
        );
    }

    std.debug.print("[e2e_cors_stylesheets] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
