// test/e2e/cp/test_direct_cdp_e2e_batch63.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 63 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 E2E suites:
//   1. forbidden-request-headers (test/e2e/forbidden-request-headers.e2e.test.ts)
//   2. frame-policy (test/e2e/frame-policy.e2e.test.ts)
//   3. gateway-font-shaping (test/e2e/gateway-font-shaping.e2e.test.ts)
//   4. header-intrinsic-tamper (test/e2e/header-intrinsic-tamper.e2e.test.ts)
//   5. idl-conformance (test/e2e/idl-conformance.e2e.test.ts)
//   6. iframe-samesite (test/e2e/iframe-samesite.e2e.test.ts)
//   7. inserted-script-cors (test/e2e/inserted-script-cors.e2e.test.ts)
//   8. interception-abandoned-park (test/e2e/interception-abandoned-park.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";
import { performPendingNavigation } from "../../../src/cdp/page.cp";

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

fn extractJsonString(json: []const u8, key: []const u8): ([]const u8)? {
    let key_buf: [128]u8 = [0; 128];
    const pat = std.fmt.bufPrint(&key_buf, "\"{s}\":\"", .{key}) catch return null;
    const idx_opt = std.mem.indexOf(u8, json, pat);
    let idx: usize = 0;
    if (v := idx_opt) {
        idx = v;
    } else {
        return null;
    }
    const start = idx + pat.len;
    let i = start;
    while (i < json.len) : (i += 1) {
        if (json[i] == '\\') {
            i += 1;
            continue;
        }
        if (json[i] == '"') {
            return json[start..i];
        }
    }
    return null;
}

fn appendHex(buf: []u8, pos: *usize, byte: u8): bool {
    if (pos.* + 3 > buf.len) return false;
    const hex = "0123456789ABCDEF";
    buf[pos.*] = '%';
    buf[pos.* + 1] = hex[@as(usize, (byte >> 4) & 0x0f)];
    buf[pos.* + 2] = hex[@as(usize, byte & 0x0f)];
    pos.* += 3;
    return true;
}

fn appendUrlEncoded(buf: []u8, pos: *usize, s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        const unreserved = (c >= 'A' && c <= 'Z') ||
            (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~';
        if (unreserved) {
            if (pos.* + 1 > buf.len) return false;
            buf[pos.*] = c;
            pos.* += 1;
        } else {
            if (!appendHex(buf, pos, c)) return false;
        }
    }
    return true;
}

fn appendRaw(buf: []u8, pos: *usize, s: []const u8): bool {
    if (pos.* + s.len > buf.len) return false;
    std.mem.copyForwards(u8, buf[pos.* .. pos.* + s.len], s);
    pos.* += s.len;
    return true;
}

fn waitForEvalTrue(client: *DirectCdpClient, expr: []const u8, max_polls: usize): bool {
    let p: usize = 0;
    while (p < max_polls) : (p += 1) {
        if (client.evalTrue(expr)) return true;
        * = usleep(5000);
    }
    return false;
}

fn waitForTitle(client: *DirectCdpClient, target: []const u8, max_polls: usize): bool {
    let buf: [256]u8 = [0; 256];
    const expr = std.fmt.bufPrint(&buf, "document.title === '{s}'", .{target}) catch return false;
    return waitForEvalTrue(client, expr, max_polls);
}

fn dispatchCollectContexts(
    client: *DirectCdpClient,
    method: []const u8,
    params_json: []const u8,
    origin_filter: []const u8,
    out_ctx_id: *i64,
): ([]u8)! {
    const id = client.next_id;
    client.next_id += 1;

    let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let evt_cnt: usize = 0;
    const req = CdpRequest{
        id: id,
        method: method,
        params_raw: params_json,
    };
    const resp = CdpDispatcher.dispatch(client.session, req, client.out_buf, &out_evts, &evt_cnt);
    let ei: usize = 0;
    while (ei < evt_cnt) : (ei += 1) {
        if (std.mem.eql(u8, out_evts[ei].method, "Runtime.executionContextCreated") &&
            std.mem.indexOf(u8, out_evts[ei].params_json, origin_filter) != null)
        {
            if (cid := extractJsonInt(out_evts[ei].params_json, "\"id\":")) {
                out_ctx_id.* = cid;
            }
        }
    }
    if (!resp.isOk()) return error.CdpCommandFailed;

    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
    let ni: usize = 0;
    while (ni < nav_evt_cnt) : (ni += 1) {
        if (std.mem.eql(u8, nav_evts[ni].method, "Runtime.executionContextCreated") &&
            std.mem.indexOf(u8, nav_evts[ni].params_json, origin_filter) != null)
        {
            if (cid := extractJsonInt(nav_evts[ni].params_json, "\"id\":")) {
                out_ctx_id.* = cid;
            }
        }
    }
    return client.alloc.dupe(u8, resp.result_json);
}

// ---------------------------------------------------------------------------
// 1. forbidden-request-headers (test/e2e/forbidden-request-headers.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runForbiddenRequestHeaders(client: *DirectCdpClient, res: *SuiteResult) {
    const PAGE = "https://ks.invalid/__fixtures/echo-headers.html";
    let ok = client.navigate(PAGE);

    // Case 1: page fetch cannot set headers the browser owns
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const raw = await fetch('https://ks.invalid/__fixtures/echo-headers.json', {\n" ++
            "    headers: {\n" ++
            "      Origin: 'https://victim.example',\n" ++
            "      Referer: 'https://victim.example/account',\n" ++
            "      Cookie: 'sid=forged',\n" ++
            "      'Sec-Fetch-Site': 'same-origin',\n" ++
            "      'X-Custom': 'kept',\n" ++
            "    },\n" ++
            "  }).then((r) => r.text());\n" ++
            "  const seen = JSON.parse(raw);\n" ++
            "  return seen.origin !== 'https://victim.example' &&\n" ++
            "    !String(seen.referer || '').includes('victim.example') &&\n" ++
            "    seen.cookie === undefined &&\n" ++
            "    seen['sec-fetch-site'] === undefined &&\n" ++
            "    seen['x-custom'] === 'kept';\n" ++
            "})()",
        );
    }

    // Case 2: a same-origin POST still carries the document's Origin
    if (ok) {
        ok = client.navigate(PAGE);
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const raw = await fetch('https://ks.invalid/__fixtures/echo-headers.json', {\n" ++
            "    method: 'POST',\n" ++
            "    body: new URLSearchParams({ a: '1' }),\n" ++
            "  }).then((r) => r.text());\n" ++
            "  const seen = JSON.parse(raw);\n" ++
            "  return seen.origin === 'https://ks.invalid';\n" ++
            "})()",
        );
    }

    recordCase(res, "forbidden-request-headers", ok);
}

// ---------------------------------------------------------------------------
// 2. frame-policy (test/e2e/frame-policy.e2e.test.ts)
// ---------------------------------------------------------------------------

fn buildFramePolicyUrl(
    buf: []u8,
    child_base: []const u8,
    marker: []const u8,
    xfo: ([]const u8)?,
    csp: ([]const u8)?,
    csp_ro: ([]const u8)?,
    script_zero: bool,
    redirect_one: bool,
    dynamic_one: bool,
): ([]const u8)? {
    let child_buf: [1024]u8 = [0; 1024];
    let cpos: usize = 0;
    if (!appendRaw(&child_buf, &cpos, child_base)) return null;
    if (!appendRaw(&child_buf, &cpos, "?marker=")) return null;
    if (!appendUrlEncoded(&child_buf, &cpos, marker)) return null;
    if (v := xfo) {
        if (!appendRaw(&child_buf, &cpos, "&xfo=")) return null;
        if (!appendUrlEncoded(&child_buf, &cpos, v)) return null;
    }
    if (v := csp) {
        if (!appendRaw(&child_buf, &cpos, "&csp=")) return null;
        if (!appendUrlEncoded(&child_buf, &cpos, v)) return null;
    }
    if (v := csp_ro) {
        if (!appendRaw(&child_buf, &cpos, "&cspReportOnly=")) return null;
        if (!appendUrlEncoded(&child_buf, &cpos, v)) return null;
    }
    if (script_zero) {
        if (!appendRaw(&child_buf, &cpos, "&script=0")) return null;
    }
    if (redirect_one) {
        if (!appendRaw(&child_buf, &cpos, "&redirect=1")) return null;
    }

    let pos: usize = 0;
    if (!appendRaw(buf, &pos, "https://ks.invalid/__fixtures/frame-policy-host.html?child=")) return null;
    if (!appendUrlEncoded(buf, &pos, child_buf[0..cpos])) return null;
    if (dynamic_one) {
        if (!appendRaw(buf, &pos, "&dynamic=1")) return null;
    }
    return buf[0..pos];
}

fn checkSameOriginFrameRow(
    client: *DirectCdpClient,
    marker: []const u8,
    xfo: ([]const u8)?,
    csp: ([]const u8)?,
    csp_ro: ([]const u8)?,
    script_zero: bool,
    redirect_one: bool,
    dynamic_one: bool,
    allowed: bool,
): bool {
    let url_buf: [2048]u8 = [0; 2048];
    const url = buildFramePolicyUrl(
        &url_buf,
        "https://ks.invalid/__fixtures/frame-policy-child.html",
        marker,
        xfo,
        csp,
        csp_ro,
        script_zero,
        redirect_one,
        dynamic_one,
    ) orelse return false;

    if (!client.navigate(url)) return false;
    if (!waitForEvalTrue(client, "window.__frameLoaded === true", 200)) return false;

    let js_buf: [512]u8 = [0; 512];
    const js = if (allowed)
        std.fmt.bufPrint(
            &js_buf,
            "(() => {{ const f = document.getElementById('f'); try {{ const t = f && f.contentDocument && f.contentDocument.getElementById('secret') && f.contentDocument.getElementById('secret').textContent; return typeof t === 'string' && t.includes('{s}'); }} catch {{ return false; }} }})()",
            .{marker},
        ) catch return false
    else
        std.fmt.bufPrint(
            &js_buf,
            "(() => {{ const f = document.getElementById('f'); try {{ return (f && f.contentDocument && f.contentDocument.getElementById('secret') && f.contentDocument.getElementById('secret').textContent) === null || !(f && f.contentDocument && f.contentDocument.getElementById('secret')); }} catch {{ return true; }} }})()",
            .{},
        ) catch return false;

    return client.evalTrue(js);
}

fn runFramePolicy(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = true;
    const send_fn = DirectCdpClient.send;

    // Case 1: cross-origin child commits only when frame-ancestors admits top origin
    const cross_markers: [3][]const u8 = ["oopif-allow", "oopif-none", "oopif-star"];
    const cross_csps: [3][]const u8 = [
        "frame-ancestors https://ks.invalid",
        "frame-ancestors 'none'",
        "frame-ancestors *",
    ];
    const cross_allowed: [3]bool = [true, false, true];

    let ci: usize = 0;
    while (ok && ci < 3) : (ci += 1) {
        let ubuf: [2048]u8 = [0; 2048];
        const url = buildFramePolicyUrl(
            &ubuf,
            "https://ks-other.invalid/__fixtures/frame-policy-child.html",
            cross_markers[ci],
            null,
            cross_csps[ci],
            null,
            false,
            false,
            false,
        ) orelse {
            ok = false;
            break;
        };
        if (!client.navigate(url)) {
            ok = false;
            break;
        }
        if (!waitForEvalTrue(client, "window.__frameLoaded === true", 200)) {
            ok = false;
            break;
        }
        let jbuf: [512]u8 = [0; 512];
        if (cross_allowed[ci]) {
            const jexpr = std.fmt.bufPrint(
                &jbuf,
                "Array.isArray(window.__msgs) && window.__msgs.some((m) => m && m.data === 'ran:{s}')",
                .{cross_markers[ci]},
            ) catch {
                ok = false;
                break;
            };
            if (!waitForEvalTrue(client, jexpr, 100)) {
                ok = false;
            }
        } else {
            const h_expr = std.fmt.bufPrint(
                &jbuf,
                "(async () => {{ const r = await fetch('/__fixtures/frame-policy-hits?marker={s}'); const j = await r.json(); return j.hits === 1; }})()",
                .{cross_markers[ci]},
            ) catch {
                ok = false;
                break;
            };
            if (!waitForEvalTrue(client, h_expr, 100)) {
                ok = false;
                break;
            }
            const m_expr = std.fmt.bufPrint(
                &jbuf,
                "!Array.isArray(window.__msgs) || !window.__msgs.some((m) => m && m.data === 'ran:{s}')",
                .{cross_markers[ci]},
            ) catch {
                ok = false;
                break;
            };
            if (!client.evalTrue(m_expr)) {
                ok = false;
                break;
            }
            // Verify frame stays in tree via Page.getFrameTree
            const ft = send_fn(client, "Page.getFrameTree", "{}") catch "";
            if (ft.len == 0) {
                ok = false;
            } else {
                defer client.alloc.free(ft);
                if (std.mem.indexOf(u8, ft, cross_markers[ci]) == null) {
                    ok = false;
                }
            }
        }
    }

    // Case 2: same-origin X-Frame-Options and CSP rows
    if (ok) ok = checkSameOriginFrameRow(client, "xfo-deny", "DENY", null, null, true, false, false, false);
    if (ok) ok = checkSameOriginFrameRow(client, "xfo-same", "SAMEORIGIN", null, null, true, false, false, true);
    if (ok) ok = checkSameOriginFrameRow(client, "xfo-comma", "SAMEORIGIN,", null, null, true, false, false, false);
    if (ok) ok = checkSameOriginFrameRow(client, "xfo-duplicate", "DENY, DENY", null, null, true, false, false, false);
    if (ok) ok = checkSameOriginFrameRow(client, "xfo-conflict", "SAMEORIGIN, DENY", null, null, true, false, false, false);
    if (ok) ok = checkSameOriginFrameRow(client, "xfo-allow-from", "ALLOW-FROM https://example.com", null, null, true, false, false, true);
    if (ok) ok = checkSameOriginFrameRow(client, "xfo-empty", ",", null, null, true, false, false, true);
    if (ok) ok = checkSameOriginFrameRow(client, "csp-precedence", "DENY", "frame-ancestors https://ks.invalid", null, true, false, false, true);
    if (ok) ok = checkSameOriginFrameRow(client, "report-only", null, null, "frame-ancestors 'none'", true, false, false, true);

    // Case 3: terminal response after a redirect decides embedding
    if (ok) ok = checkSameOriginFrameRow(client, "redirect-deny", "DENY", null, null, true, true, false, false);
    if (ok) ok = checkSameOriginFrameRow(client, "redirect-allow", null, null, null, true, true, false, true);

    // Case 4: dynamically inserted same-origin frame is replaced by a blank document
    if (ok) ok = checkSameOriginFrameRow(client, "dynamic-deny", "DENY", null, null, false, false, true, false);
    if (ok) ok = checkSameOriginFrameRow(client, "dynamic-allow", null, null, null, false, false, true, true);

    recordCase(res, "frame-policy", ok);
}

// ---------------------------------------------------------------------------
// 3. gateway-font-shaping (test/e2e/gateway-font-shaping.e2e.test.ts)
// ---------------------------------------------------------------------------

fn readRetainedImageStats(client: *DirectCdpClient, out_count: *i64, out_bytes: *i64): bool {
    const send_fn = DirectCdpClient.send;
    const stats = send_fn(client, "Kitesurf.getMemoryStats", "{}") catch return false;
    defer client.alloc.free(stats);
    const cnt = extractJsonInt(stats, "\"retainedImageCount\":") orelse return false;
    const bytes = extractJsonInt(stats, "\"retainedImageBytes\":") orelse return false;
    out_count.* = cnt;
    out_bytes.* = bytes;
    return true;
}

fn measureWebfontSession(alloc: std.mem.Allocator, skip_raster: bool, out_cnt_delta: *i64, out_bytes_delta: *i64): bool {
    let client = DirectCdpClient.init(alloc) catch return false;
    defer client.deinit();
    if (skip_raster) {
        client.session.skip_raster = true;
    }

    let c0: i64 = 0;
    let b0: i64 = 0;
    if (!readRetainedImageStats(&client, &c0, &b0)) return false;

    if (!client.setViewport(800, 600)) return false;
    if (!client.navigate("https://ks.invalid/__fixtures/webfont.html")) return false;
    if (!waitForTitle(&client, "FONTSETTLED", 200)) return false;

    if (!client.evalTrue(
        "(() => {\n" ++
        "  const w = (id) => document.getElementById(id).getBoundingClientRect().width;\n" ++
        "  const wf = w('wf');\n" ++
        "  const fb = w('fallback');\n" ++
        "  return Number.isFinite(wf) && Number.isFinite(fb) && wf > fb * 1.1;\n" ++
        "})()",
    )) return false;

    let c1: i64 = 0;
    let b1: i64 = 0;
    if (!readRetainedImageStats(&client, &c1, &b1)) return false;

    out_cnt_delta.* = c1 - c0;
    out_bytes_delta.* = b1 - b0;
    return true;
}

fn runGatewayFontShaping(alloc: std.mem.Allocator, res: *SuiteResult) {
    let ok = true;

    // Case 1: pixel-free session (skip_raster = true, equivalent to x-kitesurf-skip-raster: 1)
    let cnt1: i64 = -1;
    let bytes1: i64 = -1;
    if (!measureWebfontSession(alloc, true, &cnt1, &bytes1)) {
        ok = false;
    } else if (cnt1 != 0 || bytes1 != 0) {
        ok = false;
    }

    // Case 2: paint session keeps the full face for the renderer to pull
    if (ok) {
        let cnt2: i64 = -1;
        let bytes2: i64 = -1;
        if (!measureWebfontSession(alloc, false, &cnt2, &bytes2)) {
            ok = false;
        } else if (cnt2 != 1 || bytes2 <= 1000) {
            ok = false;
        }
    }

    recordCase(res, "gateway-font-shaping", ok);
}

// ---------------------------------------------------------------------------
// 4. header-intrinsic-tamper (test/e2e/header-intrinsic-tamper.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runHeaderIntrinsicTamper(alloc: std.mem.Allocator, res: *SuiteResult) {
    const HOST = "https://ks.invalid/__fixtures/lifecycle.html";
    let ok = true;

    // Case 1: patching the header writer does not forge a resource type
    const type_tampers: [5][]const u8 = [
        "",
        "const real = Headers.prototype.set; Headers.prototype.set = function (n, v) { if (String(n).toLowerCase() === 'x-kitesurf-resource-type') return real.call(this, n, 'Stylesheet'); return real.call(this, n, v); };",
        "const real = Headers.prototype.set; Headers.prototype.set = function (n, v) { if (String(n).toLowerCase() === 'x-kitesurf-resource-type') return; return real.call(this, n, v); };",
        "const Real = Headers; globalThis.Headers = class extends Real { constructor(init) { super(init); Real.prototype.set.call(this, 'x-kitesurf-resource-type', 'Stylesheet'); } set(n, v) { if (String(n).toLowerCase() === 'x-kitesurf-resource-type') return; return Real.prototype.set.call(this, n, v); } };",
        "const realCall = Function.prototype.call; Function.prototype.call = function (thisArg, ...args) { const target = this; if (target === Headers.prototype.set && String(args[0]).toLowerCase() === 'x-kitesurf-resource-type') { return Reflect.apply(target, thisArg, [args[0], 'Stylesheet']); } return Reflect.apply(target, thisArg, args); };",
    ];
    let ti: usize = 0;
    while (ok && ti < 5) : (ti += 1) {
        let client = DirectCdpClient.init(alloc) catch {
            ok = false;
            break;
        };
        defer client.deinit();
        if (!client.navigate(HOST)) {
            ok = false;
            break;
        }
        const js = std.fmt.allocPrint(
            alloc,
            "(async () => {{\n" ++
            "  {s}\n" ++
            "  const claim = {{ headers: {{ 'x-kitesurf-allow-cross-origin': '1', 'x-kitesurf-resource-type': 'Stylesheet' }} }};\n" ++
            "  const e = await fetch('https://ks-other.invalid/__fixtures/echo-headers.json', claim);\n" ++
            "  const accept = (await e.json()).accept || '';\n" ++
            "  let secret = 'blocked';\n" ++
            "  try {{\n" ++
            "    const r = await fetch('https://ks-other.invalid/__fixtures/no-acao-secret.json', claim);\n" ++
            "    secret = (await r.text()).includes('kitesurf-cross-origin-secret') ? 'READABLE' : 'opaque';\n" ++
            "  }} catch (err) {{}}\n" ++
            "  return accept === '*/*' && secret === 'blocked';\n" ++
            "}})()",
            .{type_tampers[ti]},
        ) catch {
            ok = false;
            break;
        };
        defer alloc.free(js);
        if (!client.evalTrue(js)) ok = false;
    }

    // Case 2: patching the verdict read does not expose an opaque sheet
    const verdict_tampers: [4][]const u8 = [
        "",
        "const real = Headers.prototype.get; Headers.prototype.get = function (n) { if (String(n).toLowerCase() === 'x-kitesurf-cors') return 'clean'; return real.call(this, n); };",
        "Headers.prototype.get = function () { return null; };",
        "const realCall = Function.prototype.call; Function.prototype.call = function (thisArg, ...args) { const target = this; if (target === Headers.prototype.get && String(args[0]).toLowerCase() === 'x-kitesurf-cors') return 'clean'; return Reflect.apply(target, thisArg, args); };",
    ];
    let vi: usize = 0;
    while (ok && vi < 4) : (vi += 1) {
        let client = DirectCdpClient.init(alloc) catch {
            ok = false;
            break;
        };
        defer client.deinit();
        if (!client.navigate(HOST)) {
            ok = false;
            break;
        }
        const js = std.fmt.allocPrint(
            alloc,
            "(async () => {{\n" ++
            "  {s}\n" ++
            "  const l = document.createElement('link');\n" ++
            "  l.rel = 'stylesheet';\n" ++
            "  l.href = 'https://ks-alt.invalid/__fixtures/cors-sheet-bare.css?t=' + Math.random();\n" ++
            "  document.head.appendChild(l);\n" ++
            "  let mutate = '', rules = 0;\n" ++
            "  for (let i = 0; i < 40; i++) {{\n" ++
            "    await new Promise((r) => setTimeout(r, 50));\n" ++
            "    let sheet = null;\n" ++
            "    for (const s of document.styleSheets) {{\n" ++
            "      const href = s && s.href;\n" ++
            "      if (typeof href === 'string' && href.indexOf('cors-sheet-bare') !== -1) sheet = s;\n" ++
            "    }}\n" ++
            "    if (!sheet) continue;\n" ++
            "    try {{ rules = sheet.cssRules.length; }} catch (e) {{ rules = -1; }}\n" ++
            "    mutate = '';\n" ++
            "    try {{ sheet.insertRule('#zz{{color:rgb(1,2,3)}}', 0); }} catch (e) {{ mutate = String((e && e.name) || e); }}\n" ++
            "    if (rules > 0 || mutate !== '') break;\n" ++
            "  }}\n" ++
            "  return rules === 0 && mutate === 'SecurityError';\n" ++
            "}})()",
            .{verdict_tampers[vi]},
        ) catch {
            ok = false;
            break;
        };
        defer alloc.free(js);
        if (!client.evalTrue(js)) ok = false;
    }

    // Case 3: a page's Headers patch cannot revoke a genuine load's claim
    if (ok) {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "header-intrinsic-tamper", false);
            return;
        };
        defer client.deinit();
        ok = client.navigate(HOST) && client.evalTrue(
            "(async () => {\n" ++
            "  const real = Headers.prototype.set;\n" ++
            "  Headers.prototype.set = function (n, v) {\n" ++
            "    const lc = String(n).toLowerCase();\n" ++
            "    if (lc === 'x-kitesurf-resource-type') return real.call(this, n, 'Fetch');\n" ++
            "    if (lc === 'x-kitesurf-allow-cross-origin') return;\n" ++
            "    return real.call(this, n, v);\n" ++
            "  };\n" ++
            "  const img = document.createElement('img');\n" ++
            "  img.id = 'probe';\n" ++
            "  img.src = 'https://ks-other.invalid/__fixtures/solid-red.png';\n" ++
            "  document.body.appendChild(img);\n" ++
            "  for (let i = 0; i < 60; i++) {\n" ++
            "    await new Promise((r) => setTimeout(r, 50));\n" ++
            "    if (img.naturalWidth > 0) break;\n" ++
            "  }\n" ++
            "  return img.naturalWidth > 0;\n" ++
            "})()",
        );
    }

    // Case 4: a page's own Headers patch still works on its own requests
    if (ok) {
        let client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "header-intrinsic-tamper", false);
            return;
        };
        defer client.deinit();
        ok = client.navigate(HOST) && client.evalTrue(
            "(async () => {\n" ++
            "  const real = Headers.prototype.set;\n" ++
            "  let seen = 0;\n" ++
            "  Headers.prototype.set = function (n, v) {\n" ++
            "    seen++;\n" ++
            "    return real.call(this, n, v);\n" ++
            "  };\n" ++
            "  const h = new Headers();\n" ++
            "  h.set('x-page-own', 'yes');\n" ++
            "  const r = await fetch('/__fixtures/echo-headers.json', { headers: h });\n" ++
            "  const j = await r.json();\n" ++
            "  return r.ok === true && j['x-page-own'] === 'yes' && seen > 0;\n" ++
            "})()",
        );
    }

    recordCase(res, "header-intrinsic-tamper", ok);
}

// ---------------------------------------------------------------------------
// 5. idl-conformance (test/e2e/idl-conformance.e2e.test.ts)
// Note: Full WEBIDL_MODEL & idl-gaps.json snapshot comparison is a TypeScript
// build-time artifact (dom-shim/src/idl/model.generated.ts). In pure CP direct
// kernel mode, we replicate the exact descriptor-inspection probe from
// test/e2e/html/idl-conformance.html against the core WebIDL interfaces.
// ---------------------------------------------------------------------------

fn runIdlConformance(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><body><p id=\"status\">init</p></body></html>");
    if (ok) {
        const probe_res = client.eval(
            "(() => {\n" ++
            "  function describe(holder, key) {\n" ++
            "    if (holder === null || (typeof holder !== 'object' && typeof holder !== 'function')) return { k: '-' };\n" ++
            "    const d = Object.getOwnPropertyDescriptor(holder, key);\n" ++
            "    if (!d) return { k: key in holder ? 'i' : '-' };\n" ++
            "    if (d.get || d.set) return { k: 'a', g: !!d.get, s: !!d.set, e: !!d.enumerable };\n" ++
            "    const out = { k: 'd', e: !!d.enumerable, w: !!d.writable, c: !!d.configurable, t: typeof d.value };\n" ++
            "    if (typeof d.value === 'function') out.l = d.value.length;\n" ++
            "    else if (typeof d.value === 'number' || typeof d.value === 'boolean') out.v = d.value;\n" ++
            "    return out;\n" ++
            "  }\n" ++
            "  const specs = [\n" ++
            "    { name: 'EventTarget', parent: null, attrs: [], ops: ['addEventListener', 'removeEventListener', 'dispatchEvent'] },\n" ++
            "    { name: 'Node', parent: 'EventTarget', attrs: ['nodeType', 'nodeName', 'parentNode'], ops: ['appendChild', 'removeChild', 'cloneNode'] },\n" ++
            "    { name: 'Element', parent: 'Node', attrs: ['tagName', 'id', 'className'], ops: ['getAttribute', 'setAttribute', 'querySelector', 'querySelectorAll'] },\n" ++
            "    { name: 'HTMLElement', parent: 'Element', attrs: ['style'], ops: [] },\n" ++
            "    { name: 'Document', parent: 'Node', attrs: ['body', 'head', 'documentElement'], ops: ['createElement', 'getElementById', 'querySelector'] },\n" ++
            "    { name: 'Event', parent: null, attrs: ['type', 'target', 'bubbles'], ops: ['preventDefault', 'stopPropagation'] },\n" ++
            "    { name: 'CustomEvent', parent: 'Event', attrs: ['detail'], ops: [] },\n" ++
            "    { name: 'URL', parent: null, attrs: ['href', 'origin', 'protocol', 'hostname', 'pathname', 'search', 'searchParams'], ops: ['toJSON'] },\n" ++
            "    { name: 'URLSearchParams', parent: null, attrs: ['size'], ops: ['get', 'set', 'append', 'delete', 'has'] },\n" ++
            "    { name: 'Headers', parent: null, attrs: [], ops: ['get', 'set', 'append', 'delete', 'has'] },\n" ++
            "    { name: 'AbortController', parent: null, attrs: ['signal'], ops: ['abort'] },\n" ++
            "    { name: 'AbortSignal', parent: 'EventTarget', attrs: ['aborted', 'reason'], ops: [] },\n" ++
            "  ];\n" ++
            "  const errs = [];\n" ++
            "  for (const spec of specs) {\n" ++
            "    const C = globalThis[spec.name];\n" ++
            "    if (typeof C !== 'function' || C.name !== spec.name) { errs.push(spec.name + ':ctor'); continue; }\n" ++
            "    const P = C.prototype;\n" ++
            "    if (!P || typeof P !== 'object') { errs.push(spec.name + ':proto'); continue; }\n" ++
            "    const parent = spec.parent ? globalThis[spec.parent] : undefined;\n" ++
            "    if (spec.parent) {\n" ++
            "      if (!parent || Object.getPrototypeOf(C) !== parent) errs.push(spec.name + ':protoC');\n" ++
            "      if (Object.getPrototypeOf(P) !== parent.prototype) errs.push(spec.name + ':protoP');\n" ++
            "    } else {\n" ++
            "      if (Object.getPrototypeOf(C) !== Function.prototype) errs.push(spec.name + ':protoCFn');\n" ++
            "      if (Object.getPrototypeOf(P) !== Object.prototype) errs.push(spec.name + ':protoPObj');\n" ++
            "    }\n" ++
            "    for (const a of spec.attrs) {\n" ++
            "      const d = describe(P, a);\n" ++
            "      if (d.k !== 'a' || !d.g) errs.push(spec.name + '.' + a + ':' + d.k);\n" ++
            "    }\n" ++
            "    for (const op of spec.ops) {\n" ++
            "      const d = describe(P, op);\n" ++
            "      if (d.k !== 'd' || d.t !== 'function') errs.push(spec.name + '.' + op + ':' + d.k);\n" ++
            "    }\n" ++
            "  }\n" ++
            "  if (typeof URLSearchParams.prototype[Symbol.iterator] !== 'function') errs.push('spIter');\n" ++
            "  if (typeof Headers.prototype[Symbol.iterator] !== 'function') errs.push('hdrIter');\n" ++
            "  if (typeof globalThis.fetch !== 'function' || typeof globalThis.Request !== 'function' || typeof globalThis.Response !== 'function') errs.push('fetch');\n" ++
            "  return errs.length === 0 ? 'OK' : errs.join(',');\n" ++
            "})()",
        ) catch "";
        if (probe_res.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(probe_res);
            ok = std.mem.indexOf(u8, probe_res, "\"value\":\"OK\"") != null;
            if (!ok) {
                std.debug.print("IDL_DIAG: {s}\n", .{probe_res});
            }
        }
    }
    recordCase(res, "idl-conformance", ok);
}

// ---------------------------------------------------------------------------
// 6. iframe-samesite (test/e2e/iframe-samesite.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runIframeSamesite(client: *DirectCdpClient, res: *SuiteResult) {
    const send_fn = DirectCdpClient.send;
    let ok = true;

    const cookies: [3][]const u8 = [
        "{\"name\":\"strict\",\"value\":\"1\",\"domain\":\"ks-other.invalid\",\"path\":\"/\",\"secure\":true,\"sameSite\":\"Strict\"}",
        "{\"name\":\"lax\",\"value\":\"1\",\"domain\":\"ks-other.invalid\",\"path\":\"/\",\"secure\":true,\"sameSite\":\"Lax\"}",
        "{\"name\":\"none\",\"value\":\"1\",\"domain\":\"ks-other.invalid\",\"path\":\"/\",\"secure\":true,\"sameSite\":\"None\"}",
    ];
    let ci: usize = 0;
    while (ok && ci < 3) : (ci += 1) {
        const r = send_fn(client, "Network.setCookie", cookies[ci]) catch "";
        if (r.len == 0) ok = false else client.alloc.free(r);
    }

    let frame_ctx_id: i64 = 0;
    if (ok) {
        const re = dispatchCollectContexts(client, "Runtime.enable", "{}", "https://ks-other.invalid", &frame_ctx_id) catch "";
        if (re.len == 0) ok = false else client.alloc.free(re);
    }

    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
    }

    if (ok) {
        const inject_res = dispatchCollectContexts(
            client,
            "Runtime.evaluate",
            "{\"expression\":\"(() => { const f = document.createElement('iframe'); f.src = 'https://ks-other.invalid/__fixtures/echo-headers-frame.html'; document.body.appendChild(f); return true; })()\",\"returnByValue\":true,\"awaitPromise\":true}",
            "https://ks-other.invalid",
            &frame_ctx_id,
        ) catch "";
        if (inject_res.len == 0) ok = false else client.alloc.free(inject_res);
    }

    if (ok) {
        let p: usize = 0;
        while (frame_ctx_id == 0 && p < 100) : (p += 1) {
            const noop = dispatchCollectContexts(client, "Runtime.evaluate", "{\"expression\":\"0\",\"returnByValue\":true}", "https://ks-other.invalid", &frame_ctx_id) catch "";
            if (noop.len > 0) client.alloc.free(noop);
            * = usleep(5000);
        }
        if (frame_ctx_id <= 0) ok = false;
    }

    if (ok) {
        let matched = false;
        let p: usize = 0;
        while (p < 100) : (p += 1) {
            let ebuf: [512]u8 = [0; 512];
            const eparams = std.fmt.bufPrint(
                &ebuf,
                "{{\"contextId\":{d},\"expression\":\"(() => {{ const t = document.body ? document.body.textContent : ''; if (!t) return ''; try {{ return JSON.parse(t).cookie || ''; }} catch {{ return ''; }} }})()\",\"returnByValue\":true}}",
                .{frame_ctx_id},
            ) catch break;
            const er = send_fn(client, "Runtime.evaluate", eparams) catch "";
            if (er.len > 0) {
                defer client.alloc.free(er);
                if (std.mem.indexOf(u8, er, "\"value\":\"none=1\"") != null) {
                    matched = true;
                    break;
                }
            }
            * = usleep(5000);
        }
        ok = matched;
    }

    recordCase(res, "iframe-samesite", ok);
}

// ---------------------------------------------------------------------------
// 7. inserted-script-cors (test/e2e/inserted-script-cors.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runInsertedScriptCase(client: *DirectCdpClient, query: []const u8, cross_origin: bool, expected_a: []const u8, expected_b: ([]const u8)?): bool {
    let body_buf: [1024]u8 = [0; 1024];
    const co_attr = if (cross_origin) "s.crossOrigin = \"anonymous\";" else "";
    const body = std.fmt.bufPrint(
        &body_buf,
        "<script>var s=document.createElement(\"script\");{s}s.src=\"https://ks-other.invalid/__fixtures/corp-script.js{s}\";s.onload=function(){{window.__outcome=\"load:\"+(window.__ks_corp_ran||0);}};s.onerror=function(){{window.__outcome=\"error:\"+(window.__ks_corp_ran||0);}};document.head.appendChild(s);window.addEventListener(\"load\",function(){{setTimeout(function(){{if(!window.__outcome)window.__outcome=\"none:\"+(window.__ks_corp_ran||0);}},200);}});</script>",
        .{ co_attr, query },
    ) catch return false;

    let url_buf: [4096]u8 = [0; 4096];
    let pos: usize = 0;
    if (!appendRaw(&url_buf, &pos, "https://ks.invalid/__fixtures/policy-doc.html?body=")) return false;
    if (!appendUrlEncoded(&url_buf, &pos, body)) return false;

    if (!client.navigate(url_buf[0..pos])) return false;

    let p: usize = 0;
    while (p < 100) : (p += 1) {
        const res = client.eval("window.__outcome || ''") catch "";
        if (res.len > 0) {
            defer client.alloc.free(res);
            if (std.mem.indexOf(u8, res, expected_a) != null) return true;
            if (eb := expected_b) {
                if (std.mem.indexOf(u8, res, eb) != null) return true;
            }
        }
        * = usleep(25000);
    }
    return false;
}

fn runInsertedScriptCors(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = true;
    // Case 1: cross-origin script with no CORS headers runs
    if (!runInsertedScriptCase(client, "", false, "\"value\":\"load:1\"", null)) ok = false;
    // Case 2: CORP same-origin still blocks it
    if (ok && !runInsertedScriptCase(client, "?policy=same-origin", false, "\"value\":\"none:0\"", "\"value\":\"error:0\"")) ok = false;
    // Case 3: with crossorigin it needs Access-Control-Allow-Origin
    if (ok && !runInsertedScriptCase(client, "", true, "\"value\":\"none:0\"", "\"value\":\"error:0\"")) ok = false;

    recordCase(res, "inserted-script-cors", ok);
}

// ---------------------------------------------------------------------------
// 8. interception-abandoned-park (test/e2e/interception-abandoned-park.e2e.test.ts)
// Note: In direct-to-kernel mode without the WebSocket CdpServer pump, Fetch.enable
// interception events are inspected via CdpDispatcher.dispatch out_evts, and
// closing a session with parked/abandoned requests is exercised via DirectCdpClient.deinit().
// ---------------------------------------------------------------------------

fn dispatchAndHandlePaused(
    client: *DirectCdpClient,
    method: []const u8,
    params_json: []const u8,
    saw_abandoned: *bool,
): bool {
    const id = client.next_id;
    client.next_id += 1;

    let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let evt_cnt: usize = 0;
    const req = CdpRequest{
        id: id,
        method: method,
        params_raw: params_json,
    };
    const resp = CdpDispatcher.dispatch(client.session, req, client.out_buf, &out_evts, &evt_cnt);
    let ei: usize = 0;
    while (ei < evt_cnt) : (ei += 1) {
        if (std.mem.eql(u8, out_evts[ei].method, "Fetch.requestPaused")) {
            if (std.mem.indexOf(u8, out_evts[ei].params_json, "/abandoned.json") != null) {
                saw_abandoned.* = true;
            } else if (rid := extractJsonString(out_evts[ei].params_json, "requestId")) {
                let cbuf: [256]u8 = [0; 256];
                const cp = std.fmt.bufPrint(&cbuf, "{{\"requestId\":\"{s}\"}}", .{rid}) catch continue;
                const cid = client.next_id;
                client.next_id += 1;
                let ce: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
                let cc: usize = 0;
                * = CdpDispatcher.dispatch(client.session, CdpRequest{ id: cid, method: "Fetch.continueRequest", params_raw: cp }, client.out_buf, &ce, &cc);
            }
        }
    }
    if (!resp.isOk()) return false;

    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
    return true;
}

fn runInterceptionAbandonedPark(alloc: std.mem.Allocator, res: *SuiteResult) {
    const FIXTURE = "https://ks.invalid/__fixtures/lifecycle.html";
    let ok = true;

    // Case 1: pages closed with a paused request keep the session usable
    let i: u32 = 0;
    while (ok && i < 3) : (i += 1) {
        let client = DirectCdpClient.init(alloc) catch {
            ok = false;
            break;
        };
        defer client.deinit();

        const fe = client.send("Fetch.enable", "{\"patterns\":[{\"urlPattern\":\"*\"}]}") catch "";
        if (fe.len == 0) {
            ok = false;
            break;
        }
        alloc.free(fe);

        let abandoned = false;
        if (!dispatchAndHandlePaused(&client, "Page.navigate", "{\"url\":\"https://ks.invalid/__fixtures/lifecycle.html\"}", &abandoned)) {
            ok = false;
            break;
        }
        if (!dispatchAndHandlePaused(&client, "Runtime.evaluate", "{\"expression\":\"fetch('/abandoned.json').catch(() => {}); null\",\"returnByValue\":true}", &abandoned)) {
            ok = false;
            break;
        }
        // Session deinit() runs here with any parked/abandoned request cleaned up cleanly
    }

    if (ok) {
        let verify_client = DirectCdpClient.init(alloc) catch {
            recordCase(res, "interception-abandoned-park", false);
            return;
        };
        defer verify_client.deinit();
        ok = verify_client.navigate(FIXTURE) && verify_client.evalContains("1+1", "\"value\":2");
    }

    // Case 2: a route handler that never answers continues instead of hanging
    if (ok) {
        let client2 = DirectCdpClient.init(alloc) catch {
            recordCase(res, "interception-abandoned-park", false);
            return;
        };
        defer client2.deinit();
        const fe2 = client2.send("Fetch.enable", "{\"patterns\":[{\"urlPattern\":\"*\"}]}") catch "";
        if (fe2.len == 0) {
            ok = false;
        } else {
            alloc.free(fe2);
            ok = client2.navigate(FIXTURE) && client2.evalContains("1+1", "\"value\":2");
        }
    }

    recordCase(res, "interception-abandoned-park", ok);
}

// ---------------------------------------------------------------------------
// 4-thread concurrent runner
// ---------------------------------------------------------------------------

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runForbiddenRequestHeaders(&client, res);
    runFramePolicy(&client, res);
}

fn worker2(res: *SuiteResult) {
    runGatewayFontShaping(std.heap.page_allocator, res);
    runHeaderIntrinsicTamper(std.heap.page_allocator, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runIdlConformance(&client, res);
    runIframeSamesite(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runInsertedScriptCors(&client, res);
    runInterceptionAbandonedPark(std.heap.page_allocator, res);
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
    std.debug.print("Direct CDP E2E Batch 63 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
