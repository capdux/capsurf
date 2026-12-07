// test/e2e/cp/test_direct_cdp_e2e_batch58.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 58 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 demo E2E suites:
//   1. print-media-emulation-probe (test/e2e/demo/print-media-emulation-probe.e2e.test.ts)
//   2. puppeteer-eval (test/e2e/demo/puppeteer-eval.e2e.test.ts)
//   3. pushstate-refetch-demo (test/e2e/demo/pushstate-refetch-demo.e2e.test.ts)
//   4. runtime-compile-script-demo (test/e2e/demo/runtime-compile-script-demo.e2e.test.ts)
//   5. screencast-pipeline-order (test/e2e/demo/screencast-pipeline-order.e2e.test.ts)
//   6. screencast-placeholder-demo (test/e2e/demo/screencast-placeholder-demo.e2e.test.ts)
//   7. screencast-viewport-demo (test/e2e/demo/screencast-viewport-demo.e2e.test.ts)
//   8. screencast-wheel-coalescing (test/e2e/demo/screencast-wheel-coalescing.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS, extractJsonString, extractJsonInt, extractJsonFloat } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";
import { performPendingNavigation } from "../../../src/cdp/page.cp";
import { ScreencastHandler } from "../../../src/cdp/screencast.cp";
import { WheelBatch, WheelQueue, canCoalesceWheel } from "../../../src/cdp/wheel_queue.cp";
import { Base64 } from "cap:encoding";
import { decodeBase64Alloc, decodePng } from "./batch58/batch58_helpers.cp";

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

fn appendStr(buf: []u8, pos: *usize, s: []const u8): bool {
    if (pos.* + s.len > buf.len) return false;
    std.mem.copyForwards(u8, buf[pos.* .. pos.* + s.len], s);
    pos.* += s.len;
    return true;
}

fn evalJsonStr(client: *DirectCdpClient, expr: []const u8): ([]u8)? {
    const res = client.eval(expr) catch return null;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return null;
    if (s := extractJsonString(res, "value")) {
        return client.alloc.dupe(u8, s) catch null;
    }
    return null;
}

fn evalJsonInt(client: *DirectCdpClient, expr: []const u8): i64? {
    const res = client.eval(expr) catch return null;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return null;
    return extractJsonInt(res, "value");
}

fn evalJsonFloat(client: *DirectCdpClient, expr: []const u8): f64? {
    const res = client.eval(expr) catch return null;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return null;
    return extractJsonFloat(res, "value");
}

fn pumpTimersAndNav(client: *DirectCdpClient, sleep_us: u32) {
    * = usleep(sleep_us);
    client.session.ctx.drainJobs();
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
}

fn sendWithSession(client: *DirectCdpClient, session_id: []const u8, method: []const u8, params_json: []const u8): ([]u8)! {
    const id = client.next_id;
    client.next_id += 1;

    let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let evt_cnt: usize = 0;

    const req = CdpRequest{
        id: id,
        method: method,
        params_raw: params_json,
        session_id: session_id,
    };
    const resp = CdpDispatcher.dispatch(client.session, req, client.out_buf, &out_evts, &evt_cnt);
    if (!resp.isOk()) {
        return error.CdpCommandFailed;
    }
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
    return client.alloc.dupe(u8, resp.result_json);
}

fn sendWithEvents(
    client: *DirectCdpClient,
    method: []const u8,
    params_json: []const u8,
    evt_methods: *[64][]u8,
    evt_params: *[64][]u8,
    evt_total: *usize,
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

    let i: usize = 0;
    while (i < evt_cnt) : (i += 1) {
        if (evt_total.* < 64) {
            evt_methods[evt_total.*] = client.alloc.dupe(u8, out_evts[i].method) catch "";
            evt_params[evt_total.*] = client.alloc.dupe(u8, out_evts[i].params_json) catch "";
            evt_total.* += 1;
        }
    }

    let script_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    const sc_cnt = client.session.pollScriptEvents(&script_evts);
    let si: usize = 0;
    while (si < sc_cnt) : (si += 1) {
        if (evt_total.* < 64) {
            evt_methods[evt_total.*] = client.alloc.dupe(u8, script_evts[si].method) catch "";
            evt_params[evt_total.*] = client.alloc.dupe(u8, script_evts[si].params_json) catch "";
            evt_total.* += 1;
        }
    }

    if (!resp.isOk()) {
        return error.CdpCommandFailed;
    }
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
    return client.alloc.dupe(u8, resp.result_json);
}

fn freeCollectedEvents(alloc: std.mem.Allocator, evt_methods: *[64][]u8, evt_params: *[64][]u8, evt_total: usize) {
    let i: usize = 0;
    while (i < evt_total) : (i += 1) {
        if (evt_methods[i].len > 0) alloc.free(evt_methods[i]);
        if (evt_params[i].len > 0) alloc.free(evt_params[i]);
    }
}

// ---------------------------------------------------------------------------
// 1. print-media-emulation-probe (test/e2e/demo/print-media-emulation-probe.e2e.test.ts)
// ---------------------------------------------------------------------------

fn parseFloatToken(s: []const u8, idx: *usize): f64? {
    while (idx.* < s.len && (s[idx.*] == ' ' || s[idx.*] == '\t' || s[idx.*] == '\r' || s[idx.*] == '\n')) : (idx.* += 1) {}
    const start = idx.*;
    if (idx.* < s.len && (s[idx.*] == '+' || s[idx.*] == '-')) idx.* += 1;
    let has_digit = false;
    while (idx.* < s.len && ((s[idx.*] >= '0' && s[idx.*] <= '9') || s[idx.*] == '.')) : (idx.* += 1) {
        if (s[idx.*] >= '0' && s[idx.*] <= '9') has_digit = true;
    }
    if (!has_digit) return null;
    return std.fmt.parseFloat(f64, s[start..idx.*]) catch null;
}

fn checkPdfMediaBox(bytes: []const u8): bool {
    const scan_len = @min(bytes.len, 50000);
    const slice = bytes[0..scan_len];
    const mb_pos = std.mem.indexOf(u8, slice, "/MediaBox") ?? return false;
    const br_pos = std.mem.indexOfPos(u8, slice, mb_pos, "[") ?? return false;
    let idx: usize = br_pos + 1;
    const x0 = parseFloatToken(slice, &idx) ?? return false;
    const y0 = parseFloatToken(slice, &idx) ?? return false;
    const x1 = parseFloatToken(slice, &idx) ?? return false;
    const y1 = parseFloatToken(slice, &idx) ?? return false;
    const width = x1 - x0;
    const height = y1 - y0;
    if (width <= 0.0 || height <= 0.0) return false;
    const aspect = width / height;
    const sqrt2: f64 = 1.4142135623730951;
    return @abs(aspect - sqrt2) < 0.01 && width > height;
}

fn runPrintMediaEmulationProbe(client: *DirectCdpClient, res: *SuiteResult) {
    const html =
        "<!doctype html>\n" ++
        "<html><head>\n" ++
        "<style>\n" ++
        "  @page { size: A4 landscape; margin: 1in }\n" ++
        "  body { color: black; font-family: sans-serif; margin: 0; padding: 1em }\n" ++
        "  @media print {\n" ++
        "    body { color: red }\n" ++
        "  }\n" ++
        "</style>\n" ++
        "</head><body>\n" ++
        "<p id=\"t\">Print-media end-to-end probe.</p>\n" ++
        "</body></html>";

    let ok = client.setViewport(800, 600);
    if (ok) {
        const b64 = Base64.encodeAlloc(client.alloc, html) catch "";
        if (b64.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(b64);
            let url_buf: [2048]u8 = [0; 2048];
            const url = std.fmt.bufPrint(&url_buf, "data:text/html;base64,{s}", .{b64}) catch "";
            ok = url.len > 0 && client.navigate(url);
        }
    }

    let color_screen: []u8 = "";
    defer if (color_screen.len > 0) client.alloc.free(color_screen);

    if (ok) {
        if (cs := evalJsonStr(client, "getComputedStyle(document.body).color")) {
            color_screen = cs;
            ok = std.mem.indexOf(u8, color_screen, "0, 0, 0") != null;
        } else {
            ok = false;
        }
    }

    if (ok) {
        const r = client.send("Emulation.setEmulatedMedia", "{\"media\":\"print\"}") catch "";
        if (r.len == 0) {
            ok = false;
        } else {
            client.alloc.free(r);
            if (cp := evalJsonStr(client, "getComputedStyle(document.body).color")) {
                defer client.alloc.free(cp);
                ok = std.mem.indexOf(u8, cp, "255, 0, 0") != null;
            } else {
                ok = false;
            }
        }
    }

    if (ok) {
        const r = client.send("Emulation.setEmulatedMedia", "{\"media\":\"\"}") catch "";
        if (r.len == 0) {
            ok = false;
        } else {
            client.alloc.free(r);
            if (cr := evalJsonStr(client, "getComputedStyle(document.body).color")) {
                defer client.alloc.free(cr);
                ok = std.mem.eql(u8, cr, color_screen);
            } else {
                ok = false;
            }
        }
    }

    if (ok) {
        const pdf = client.send(
            "Page.printToPDF",
            "{\"paperWidth\":8.5,\"paperHeight\":11,\"landscape\":false,\"preferCSSPageSize\":true}",
        ) catch "";
        if (pdf.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(pdf);
            if (pdf_b64 := extractJsonString(pdf, "data")) {
                if (pdf_b64.len > 0) {
                    if (bytes := decodeBase64Alloc(client.alloc, pdf_b64)) {
                        defer client.alloc.free(bytes);
                        ok = checkPdfMediaBox(bytes);
                    } else {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
    }

    recordCase(res, "print-media-emulation-probe", ok);
}

// ---------------------------------------------------------------------------
// 2. puppeteer-eval (test/e2e/demo/puppeteer-eval.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runPuppeteerEval(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><head><title>Example Domain</title></head><body>\n" ++
            "  <h1>Example Domain</h1>\n" ++
            "  <a href=\"#local\">More information</a>\n" ++
            "</body></html>",
        );
    }
    if (ok) ok = client.evalTrue("(1 + 1) === 2");
    if (ok) ok = client.evalTrue("'hello'.toUpperCase() === 'HELLO'");
    if (ok) ok = client.evalTrue("((x, y) => x * y)(6, 7) === 42");
    if (ok) ok = client.evalTrue("(async () => { await Promise.resolve(); return { ok: true }; })().then((r) => r.ok === true)");
    if (ok) ok = client.evalTrue("document.title === 'Example Domain'");
    if (ok) ok = client.evalTrue("/^<h1.*>.*<\\/h1>$/.test(document.querySelector('h1').outerHTML)");
    if (ok) ok = client.evalTrue("document.querySelectorAll('a').length >= 1");

    recordCase(res, "puppeteer-eval", ok);
}

// ---------------------------------------------------------------------------
// 3. pushstate-refetch-demo (test/e2e/demo/pushstate-refetch-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runPushstateRefetchDemo(client: *DirectCdpClient, res: *SuiteResult) {
    // Subcase 1: pushState opt-in refetches path changes
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/echo-headers.html?ks_refetch_on_pushstate=1");
    }

    let title_before: []u8 = "";
    defer if (title_before.len > 0) client.alloc.free(title_before);
    if (ok) {
        if (t := evalJsonStr(client, "document.title")) {
            title_before = t;
        } else {
            ok = false;
        }
    }

    if (ok) {
        const r = client.eval("setTimeout(() => history.pushState({}, '', '/__fixtures/lifecycle.html'), 0)") catch "";
        if (r.len > 0) client.alloc.free(r);

        let landed = false;
        let polls: usize = 0;
        while (polls < 300) : (polls += 1) {
            pumpTimersAndNav(client, 10_000);
            if (u := evalJsonStr(client, "location.href")) {
                const ends = std.mem.endsWith(u8, u, "/__fixtures/lifecycle.html");
                client.alloc.free(u);
                if (ends) {
                    if (t_after := evalJsonStr(client, "document.title")) {
                        const changed = !std.mem.eql(u8, t_after, title_before);
                        client.alloc.free(t_after);
                        if (changed) {
                            landed = true;
                            break;
                        }
                    }
                }
            }
        }
        ok = landed;
    }

    // Subcase 2: no-opt-in keeps document body unchanged
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/echo-headers.html");
    }
    let title_same_before: []u8 = "";
    defer if (title_same_before.len > 0) client.alloc.free(title_same_before);
    if (ok) {
        if (t := evalJsonStr(client, "document.title")) {
            title_same_before = t;
        } else {
            ok = false;
        }
    }
    if (ok) {
        const r = client.eval("history.pushState({}, '', '/__fixtures/lifecycle.html')") catch "";
        if (r.len > 0) client.alloc.free(r);
        pumpTimersAndNav(client, 5_000);
        if (u := evalJsonStr(client, "location.href")) {
            ok = std.mem.endsWith(u8, u, "/__fixtures/lifecycle.html");
            client.alloc.free(u);
        } else {
            ok = false;
        }
        if (ok) {
            if (t_after := evalJsonStr(client, "document.title")) {
                ok = std.mem.eql(u8, t_after, title_same_before);
                client.alloc.free(t_after);
            } else {
                ok = false;
            }
        }
    }

    // Subcase 3: hash-only pushState keeps the document under the refetch opt-in
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/echo-headers.html?ks_refetch_on_pushstate=1");
    }
    if (ok) {
        ok = client.evalTrue("(window.__survivesPush = true) === true");
    }
    if (ok) {
        const r = client.eval("setTimeout(() => history.pushState({}, '', '#newfragment'), 0)") catch "";
        if (r.len > 0) client.alloc.free(r);
        let hash_ok = false;
        let polls: usize = 0;
        while (polls < 200) : (polls += 1) {
            pumpTimersAndNav(client, 10_000);
            if (client.evalTrue("location.hash === '#newfragment'")) {
                hash_ok = true;
                break;
            }
        }
        ok = hash_ok && client.evalTrue("window.__survivesPush === true");
    }

    recordCase(res, "pushstate-refetch-demo", ok);
}

// ---------------------------------------------------------------------------
// 4. runtime-compile-script-demo (test/e2e/demo/runtime-compile-script-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runRuntimeCompileScriptDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("about:blank");
    }

    let evt_methods: [64][]u8 = [""; 64];
    let evt_params: [64][]u8 = [""; 64];
    let evt_total: usize = 0;
    defer freeCollectedEvents(client.alloc, &evt_methods, &evt_params, evt_total);

    if (ok) {
        const r = sendWithEvents(client, "Debugger.enable", "{}", &evt_methods, &evt_params, &evt_total) catch "";
        if (r.len == 0) {
            ok = false;
        } else {
            client.alloc.free(r);
        }
    }

    // Non-persistent compile
    if (ok) {
        const r = sendWithEvents(
            client,
            "Runtime.compileScript",
            "{\"expression\":\"1 + 1\",\"sourceURL\":\"validate-only.js\",\"persistScript\":false}",
            &evt_methods,
            &evt_params,
            &evt_total,
        ) catch "";
        if (r.len == 0) {
            ok = false;
        } else {
            ok = std.mem.indexOf(u8, r, "\"scriptId\"") == null &&
                std.mem.indexOf(u8, r, "\"exceptionDetails\"") == null;
            client.alloc.free(r);
        }
    }

    // Syntax error compile
    if (ok) {
        const r = sendWithEvents(
            client,
            "Runtime.compileScript",
            "{\"expression\":\"function (\",\"sourceURL\":\"broken.js\",\"persistScript\":true}",
            &evt_methods,
            &evt_params,
            &evt_total,
        ) catch "";
        if (r.len == 0) {
            ok = false;
        } else {
            ok = std.mem.indexOf(u8, r, "\"scriptId\"") == null &&
                std.mem.indexOf(u8, r, "\"exceptionDetails\"") != null &&
                std.mem.indexOf(u8, r, "\"subtype\":\"error\"") != null;
            client.alloc.free(r);
        }
    }

    // Persisted compile + scriptParsed check
    let answer_id: []u8 = "";
    defer if (answer_id.len > 0) client.alloc.free(answer_id);

    if (ok) {
        const before_cnt = evt_total;
        const r = sendWithEvents(
            client,
            "Runtime.compileScript",
            "{\"expression\":\"globalThis.__compiled_demo_value = 7 * 6; globalThis.__compiled_demo_value;\",\"sourceURL\":\"answer.js\",\"persistScript\":true}",
            &evt_methods,
            &evt_params,
            &evt_total,
        ) catch "";
        if (r.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(r);
            if (sid := extractJsonString(r, "scriptId")) {
                if (std.mem.startsWith(u8, sid, "cs:")) {
                    answer_id = client.alloc.dupe(u8, sid) catch "";
                }
            }
            if (answer_id.len == 0) {
                ok = false;
            } else {
                let found_parsed = false;
                let ei: usize = before_cnt;
                while (ei < evt_total) : (ei += 1) {
                    if (std.mem.eql(u8, evt_methods[ei], "Debugger.scriptParsed")) {
                        const ep = evt_params[ei];
                        const p_sid = extractJsonString(ep, "scriptId") ?? "";
                        const p_url = extractJsonString(ep, "url") ?? "";
                        const p_hash = extractJsonString(ep, "hash") ?? "";
                        const p_ctx = extractJsonInt(ep, "executionContextId") ?? 0;
                        if (std.mem.eql(u8, p_sid, answer_id) &&
                            std.mem.eql(u8, p_url, "answer.js") &&
                            std.mem.indexOf(u8, ep, "\"hasSourceURL\":true") != null &&
                            p_hash.len > 0 &&
                            std.mem.indexOf(u8, ep, "\"isLiveEdit\":false") != null &&
                            p_ctx == 1)
                        {
                            found_parsed = true;
                        }
                    }
                }
                ok = found_parsed;
            }
        }
    }

    // Runtime.runScript
    if (ok) {
        let pbuf: [256]u8 = [0; 256];
        const params = std.fmt.bufPrint(&pbuf, "{{\"scriptId\":\"{s}\",\"returnByValue\":true}}", .{answer_id}) catch "";
        const r = client.send("Runtime.runScript", params) catch "";
        if (r.len == 0) {
            ok = false;
        } else {
            ok = std.mem.indexOf(u8, r, "\"exceptionDetails\"") == null &&
                std.mem.indexOf(u8, r, "\"type\":\"number\"") != null &&
                (extractJsonInt(r, "value") ?? -1) == 42;
            client.alloc.free(r);
        }
    }

    if (ok) {
        ok = (evalJsonInt(client, "globalThis.__compiled_demo_value") ?? -1) == 42;
    }

    // Unknown scriptId
    if (ok) {
        const r = client.send("Runtime.runScript", "{\"scriptId\":\"cs:999999\",\"returnByValue\":true}") catch "";
        if (r.len == 0) {
            ok = false;
        } else {
            ok = std.mem.indexOf(u8, r, "\"exceptionDetails\"") != null;
            client.alloc.free(r);
        }
    }

    // Replay Debugger.enable sees pi.js scriptId
    if (ok) {
        const r_pi = sendWithEvents(
            client,
            "Runtime.compileScript",
            "{\"expression\":\"Math.PI\",\"sourceURL\":\"pi.js\",\"persistScript\":true}",
            &evt_methods,
            &evt_params,
            &evt_total,
        ) catch "";
        if (r_pi.len == 0) {
            ok = false;
        } else {
            const pi_id = client.alloc.dupe(u8, extractJsonString(r_pi, "scriptId") ?? "") catch "";
            client.alloc.free(r_pi);
            defer if (pi_id.len > 0) client.alloc.free(pi_id);
            if (pi_id.len == 0) {
                ok = false;
            } else {
                const replay_start = evt_total;
                const r_en = sendWithEvents(client, "Debugger.enable", "{}", &evt_methods, &evt_params, &evt_total) catch "";
                if (r_en.len > 0) client.alloc.free(r_en);
                let found_pi = false;
                let ri: usize = replay_start;
                while (ri < evt_total) : (ri += 1) {
                    if (std.mem.eql(u8, evt_methods[ri], "Debugger.scriptParsed")) {
                        const p_sid = extractJsonString(evt_params[ri], "scriptId") ?? "";
                        if (std.mem.eql(u8, p_sid, pi_id)) {
                            found_pi = true;
                            break;
                        }
                    }
                }
                ok = found_pi;
            }
        }
    }

    recordCase(res, "runtime-compile-script-demo", ok);
}

// ---------------------------------------------------------------------------
// 5. screencast-pipeline-order (test/e2e/demo/screencast-pipeline-order.e2e.test.ts)
// ---------------------------------------------------------------------------

fn pumpScreencastStep(client: *DirectCdpClient, ack: bool, now_ms: i64): ([]const u8)? {
    const sess = client.session;
    if (!sess.has_document) return null;
    if (!sess.screencast_handler.canSendFrame()) return null;
    const has_dirty_render = if (dctx := sess.dom_ctx) dctx.layout_dirty else false;
    if (!has_dirty_render && !sess.screencast_handler.isIntervalElapsed(now_ms)) return null;

    let raf_buf: [128]u8 = [0; 128];
    const raf_js = std.fmt.bufPrint(
        &raf_buf,
        "(function(){{if(typeof __capsurf_pump_raf==='function')return __capsurf_pump_raf({d});return 0;}})()",
        .{now_ms},
    ) catch "";
    if (raf_js.len > 0) {
        const rv = sess.ctx.eval(raf_js);
        sess.ctx.freeValue(rv);
    }
    sess.pumpTimers();

    let sx: f32 = 0.0;
    let sy: f32 = 0.0;
    let cw: f32 = 0.0;
    let ch: f32 = 0.0;
    sess.updateLayoutMetrics(&sx, &sy, &cw, &ch);

    const st = sess.screencast_handler.getState();
    const vw: u32 = if (sess.viewport_width > 0.0) @as(u32, @intFromFloat(sess.viewport_width)) else 1280;
    const vh: u32 = if (sess.viewport_height > 0.0) @as(u32, @intFromFloat(sess.viewport_height)) else 720;

    const png_bytes = sess.captureScreencastFrame(st.max_width, st.max_height) catch return null;
    const sx_i: i64 = @as(i64, @intFromFloat(sx));
    const sy_i: i64 = @as(i64, @intFromFloat(sy));
    const frame_hash = ScreencastHandler.computeFrameHash(png_bytes);
    if (sess.screencast_handler.shouldSkipIdleFrame(frame_hash, vw, vh, sx_i, sy_i)) {
        if (sess.frames_rendered > 0) sess.frames_rendered -= 1;
        sess.allocator.free(png_bytes);
        return null;
    }

    const seq = sess.screencast_handler.nextFrameSeq();
    sess.screencast_handler.recordSentFrame(frame_hash, vw, vh, sx_i, sy_i, now_ms);
    if (ack) {
        let ack_buf: [64]u8 = [0; 64];
        const ack_params = std.fmt.bufPrint(&ack_buf, "{{\"sessionId\":{d}}}", .{seq}) catch "";
        if (ack_params.len > 0) {
            const ar = client.send("Page.screencastFrameAck", ack_params) catch "";
            if (ar.len > 0) client.alloc.free(ar);
        }
    }
    return png_bytes;
}

struct RgbSample {
    r: u8,
    g: u8,
    b: u8,
}

fn samplePngRgb(alloc: std.mem.Allocator, png_bytes: []const u8, x: u32, y: u32): RgbSample? {
    if (dec_buf := decodePng(alloc, png_bytes)) {
        defer dec_buf.deinit(alloc);
        if (x >= dec_buf.width || y >= dec_buf.height) return null;
        const idx = (@as(usize, y) * @as(usize, dec_buf.width) + @as(usize, x)) * 4;
        if (idx + 2 >= dec_buf.data.len) return null;
        return RgbSample{ r: dec_buf.data[idx], g: dec_buf.data[idx + 1], b: dec_buf.data[idx + 2] };
    }
    return null;
}

fn runScreencastPipelineOrder(client: *DirectCdpClient, res: *SuiteResult) {
    const ramp_html =
        "<!doctype html>\n" ++
        "<html><head><style>html,body{margin:0;height:100%}</style></head>\n" ++
        "<body><script>\n" ++
        "  window.__step = 0;\n" ++
        "  window.__ramp = function () {\n" ++
        "    window.__timer = setInterval(function () {\n" ++
        "      window.__step += 1;\n" ++
        "      var v = 250 - window.__step * 2;\n" ++
        "      if (v < 40) { clearInterval(window.__timer); return; }\n" ++
        "      document.body.style.background = 'rgb(' + v + ',' + v + ',' + v + ')';\n" ++
        "    }, 16);\n" ++
        "  };\n" ++
        "</script></body></html>";

    const red_html = "<!doctype html><html><body style=\"margin:0;background:#ff0000\"><div style=\"height:100%\"></div></body></html>";
    const black_html = "<!doctype html><html><body style=\"margin:0;background:#000000\"><div style=\"height:100%\"></div></body></html>";
    const blue_html = "<!doctype html><html><body style=\"margin:0;background:#0000ff\"><div style=\"height:100%\"></div></body></html>";

    let ok = client.setViewport(800, 600);

    // 1. unacked credit windows: {}, maxInFlight: 2, maxFramesInFlight: 2
    if (ok) {
        const windows: [3][]const u8 = [
            "{\"format\":\"png\",\"maxWidth\":400,\"maxHeight\":300,\"everyNthFrame\":1,\"minFrameIntervalMs\":16}",
            "{\"format\":\"png\",\"maxWidth\":400,\"maxHeight\":300,\"everyNthFrame\":1,\"minFrameIntervalMs\":16,\"maxInFlight\":2}",
            "{\"format\":\"png\",\"maxWidth\":400,\"maxHeight\":300,\"everyNthFrame\":1,\"minFrameIntervalMs\":16,\"maxFramesInFlight\":2}",
        ];
        const expected: [3]usize = [1, 2, 2];
        let wi: usize = 0;
        while (wi < 3 && ok) : (wi += 1) {
            if (!client.setContent(ramp_html)) {
                ok = false;
                break;
            }
            const r_start = client.send("Page.startScreencast", windows[wi]) catch "";
            if (r_start.len == 0) {
                ok = false;
                break;
            }
            client.alloc.free(r_start);
            const r_ramp = client.eval("window.__ramp()") catch "";
            if (r_ramp.len > 0) client.alloc.free(r_ramp);

            let cnt: usize = 0;
            let ticks: usize = 0;
            while (ticks < 20) : (ticks += 1) {
                * = usleep(20_000);
                client.session.pumpTimers();
                if (png := pumpScreencastStep(client, false, nowMs())) {
                    client.session.allocator.free(png);
                    cnt += 1;
                }
            }
            const r_stop = client.send("Page.stopScreencast", "{}") catch "";
            if (r_stop.len > 0) client.alloc.free(r_stop);
            if (cnt != expected[wi]) ok = false;
        }
    }

    // 2. navigation placeholder waits for screencast credit
    if (ok) {
        ok = client.setContent(red_html);
        if (ok) {
            const r_start = client.send(
                "Page.startScreencast",
                "{\"format\":\"png\",\"maxWidth\":400,\"maxHeight\":300,\"everyNthFrame\":1,\"minFrameIntervalMs\":16,\"maxInFlight\":1}",
            ) catch "";
            if (r_start.len == 0) ok = false else client.alloc.free(r_start);
        }
        if (ok) {
            let got_first = false;
            let ticks: usize = 0;
            while (ticks < 30) : (ticks += 1) {
                if (png := pumpScreencastStep(client, false, nowMs())) {
                    client.session.allocator.free(png);
                    got_first = true;
                    break;
                }
                * = usleep(10_000);
            }
            ok = got_first;
        }
        if (ok) {
            ok = client.navigate("https://ks.invalid/__fixtures/css-block.html");
        }
        if (ok) {
            let extra: usize = 0;
            let ticks: usize = 0;
            while (ticks < 5) : (ticks += 1) {
                * = usleep(20_000);
                if (png := pumpScreencastStep(client, false, nowMs())) {
                    client.session.allocator.free(png);
                    extra += 1;
                }
            }
            ok = extra == 0;
        }
        const r_stop = client.send("Page.stopScreencast", "{}") catch "";
        if (r_stop.len > 0) client.alloc.free(r_stop);
    }

    // 3. pipelined frames arrive in order and never go backwards
    if (ok) {
        ok = client.setContent(ramp_html);
        if (ok) {
            const r_start = client.send(
                "Page.startScreencast",
                "{\"format\":\"png\",\"maxWidth\":400,\"maxHeight\":300,\"everyNthFrame\":1,\"minFrameIntervalMs\":16,\"maxInFlight\":2}",
            ) catch "";
            if (r_start.len == 0) ok = false else client.alloc.free(r_start);
        }
        if (ok) {
            const r_ramp = client.eval("window.__ramp()") catch "";
            if (r_ramp.len > 0) client.alloc.free(r_ramp);
            let shades: [64]u8 = [0; 64];
            let shade_cnt: usize = 0;
            let ticks: usize = 0;
            while (ticks < 35 && shade_cnt < 64) : (ticks += 1) {
                * = usleep(20_000);
                client.session.pumpTimers();
                if (png := pumpScreencastStep(client, true, nowMs())) {
                    if (rgb := samplePngRgb(client.alloc, png, 200, 150)) {
                        shades[shade_cnt] = rgb.r;
                        shade_cnt += 1;
                    }
                    client.session.allocator.free(png);
                }
            }
            const r_stop = client.send("Page.stopScreencast", "{}") catch "";
            if (r_stop.len > 0) client.alloc.free(r_stop);
            if (shade_cnt <= 2) {
                ok = false;
            } else {
                let si: usize = 1;
                while (si < shade_cnt) : (si += 1) {
                    if (shades[si] > shades[si - 1]) {
                        ok = false;
                        break;
                    }
                }
                if (ok && shades[shade_cnt - 1] >= shades[0]) ok = false;
            }
        }
    }

    // 4. finished render ships without waiting for next tick (minFrameIntervalMs = 1000)
    if (ok) {
        ok = client.setContent(black_html);
        if (ok) {
            const r_start = client.send(
                "Page.startScreencast",
                "{\"format\":\"png\",\"maxWidth\":400,\"maxHeight\":300,\"everyNthFrame\":1,\"minFrameIntervalMs\":1000}",
            ) catch "";
            if (r_start.len == 0) ok = false else client.alloc.free(r_start);
        }
        if (ok) {
            if (png := pumpScreencastStep(client, true, nowMs())) {
                client.session.allocator.free(png);
            } else {
                ok = false;
            }
        }
        if (ok) {
            let latencies: [5]i64 = [0; 5];
            let li: usize = 0;
            while (li < 5 && ok) : (li += 1) {
                const shade: u8 = if ((li + 1) % 2 == 1) 255 else 0;
                let js_buf: [128]u8 = [0; 128];
                const js = std.fmt.bufPrint(&js_buf, "document.body.style.background = 'rgb({d},{d},{d})'", .{ shade, shade, shade }) catch "";
                const t_start = nowMs();
                const er = client.eval(js) catch "";
                if (er.len > 0) client.alloc.free(er);
                let hit_ms: i64 = 99999;
                let polls: usize = 0;
                while (polls < 100) : (polls += 1) {
                    if (png := pumpScreencastStep(client, true, nowMs())) {
                        const rgb_opt = samplePngRgb(client.alloc, png, 200, 150);
                        client.session.allocator.free(png);
                        if (rgb := rgb_opt) {
                            if (rgb.r == shade) {
                                hit_ms = nowMs() - t_start;
                                break;
                            }
                        }
                    }
                    * = usleep(10_000);
                }
                if (hit_ms >= 1000) ok = false;
                latencies[li] = hit_ms;
            }
        }
        const r_stop = client.send("Page.stopScreencast", "{}") catch "";
        if (r_stop.len > 0) client.alloc.free(r_stop);
    }

    // 5. buffered frame never emitted after generation retired (red -> blue)
    if (ok) {
        ok = client.setContent(red_html);
        if (ok) {
            const r_start = client.send(
                "Page.startScreencast",
                "{\"format\":\"png\",\"maxWidth\":400,\"maxHeight\":300,\"everyNthFrame\":1,\"minFrameIntervalMs\":16,\"maxInFlight\":2}",
            ) catch "";
            if (r_start.len == 0) ok = false else client.alloc.free(r_start);
        }
        if (ok) {
            if (png := pumpScreencastStep(client, true, nowMs())) {
                client.session.allocator.free(png);
            }
            ok = client.setContent(blue_html);
        }
        if (ok) {
            let saw_blue = false;
            let ticks: usize = 0;
            while (ticks < 10) : (ticks += 1) {
                * = usleep(20_000);
                if (png := pumpScreencastStep(client, true, nowMs())) {
                    const rgb_opt = samplePngRgb(client.alloc, png, 200, 150);
                    client.session.allocator.free(png);
                    if (rgb := rgb_opt) {
                        if (rgb.b > 200 && rgb.r < 80) {
                            saw_blue = true;
                        } else if (saw_blue) {
                            ok = false;
                            break;
                        }
                    }
                }
            }
            if (!saw_blue) ok = false;
        }
        const r_stop = client.send("Page.stopScreencast", "{}") catch "";
        if (r_stop.len > 0) client.alloc.free(r_stop);
    }

    // 6. frames keep flowing after navigating off a mutation-heavy page
    if (ok) {
        const heavy_html =
            "<!doctype html><html><body style=\"background:#fff\"><div id=\"s\"></div><script>\n" ++
            "var n = 0;\n" ++
            "setInterval(function () {\n" ++
            "  for (var i = 0; i < 40; i++) { var d = document.createElement('i'); d.textContent = String(n++); document.getElementById('s').appendChild(d); }\n" ++
            "  document.body.style.background = (n % 2) ? '#e00000' : '#0000e0';\n" ++
            "}, 16);\n" ++
            "</script></body></html>";
        const light_html =
            "<!doctype html><html><body style=\"background:#fff\"><div id=\"s\"></div><script>\n" ++
            "var n = 0;\n" ++
            "setInterval(function () {\n" ++
            "  var d = document.createElement('i'); d.textContent = String(n++); document.getElementById('s').appendChild(d);\n" ++
            "  document.body.style.background = (n % 2) ? '#e00000' : '#0000e0';\n" ++
            "}, 16);\n" ++
            "</script></body></html>";
        ok = client.setContent(heavy_html);
        if (ok) {
            const r_start = client.send(
                "Page.startScreencast",
                "{\"format\":\"png\",\"maxWidth\":400,\"maxHeight\":300,\"everyNthFrame\":1,\"minFrameIntervalMs\":16,\"maxInFlight\":1}",
            ) catch "";
            if (r_start.len == 0) ok = false else client.alloc.free(r_start);
        }
        if (ok) {
            let heavy_frames: usize = 0;
            let ticks: usize = 0;
            while (ticks < 10) : (ticks += 1) {
                * = usleep(20_000);
                client.session.pumpTimers();
                if (png := pumpScreencastStep(client, true, nowMs())) {
                    client.session.allocator.free(png);
                    heavy_frames += 1;
                }
            }
            ok = heavy_frames > 0;
        }
        if (ok) {
            ok = client.setContent(light_html);
            let light_frames: usize = 0;
            let ticks: usize = 0;
            while (ticks < 10) : (ticks += 1) {
                * = usleep(20_000);
                client.session.pumpTimers();
                if (png := pumpScreencastStep(client, true, nowMs())) {
                    client.session.allocator.free(png);
                    light_frames += 1;
                }
            }
            ok = ok && light_frames > 0;
        }
        const r_stop = client.send("Page.stopScreencast", "{}") catch "";
        if (r_stop.len > 0) client.alloc.free(r_stop);
    }

    recordCase(res, "screencast-pipeline-order", ok);
}

// ---------------------------------------------------------------------------
// 6. screencast-placeholder-demo (test/e2e/demo/screencast-placeholder-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runScreencastPlaceholderDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("about:blank");
    }
    if (ok) {
        const t0 = nowMs();
        const r_start = client.send(
            "Page.startScreencast",
            "{\"format\":\"jpeg\",\"quality\":80,\"maxWidth\":800,\"maxHeight\":600}",
        ) catch "";
        if (r_start.len == 0) {
            ok = false;
        } else {
            client.alloc.free(r_start);
            let got_frame = false;
            let dt: i64 = 99999;
            let polls: usize = 0;
            while (polls < 100) : (polls += 1) {
                if (png := pumpScreencastStep(client, true, nowMs())) {
                    dt = nowMs() - t0;
                    got_frame = png.len > 0;
                    client.session.allocator.free(png);
                    break;
                }
                * = usleep(10_000);
            }
            ok = got_frame && dt < 1000;
            const r_stop = client.send("Page.stopScreencast", "{}") catch "";
            if (r_stop.len > 0) client.alloc.free(r_stop);
        }
    }
    recordCase(res, "screencast-placeholder-demo", ok);
}

// ---------------------------------------------------------------------------
// 7. screencast-viewport-demo (test/e2e/demo/screencast-viewport-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

struct BoxRect {
    x: f64 = 0.0,
    y: f64 = 0.0,
    w: f64 = 0.0,
    h: f64 = 0.0,
}

fn getCornerRect(client: *DirectCdpClient): BoxRect? {
    const doc_res = client.send("DOM.getDocument", "{\"depth\":0}") catch return null;
    defer client.alloc.free(doc_res);
    const root_id = extractJsonInt(doc_res, "nodeId") ?? return null;

    let qbuf: [128]u8 = [0; 128];
    const qparams = std.fmt.bufPrint(&qbuf, "{{\"nodeId\":{d},\"selector\":\"#corner\"}}", .{root_id}) catch return null;
    const q_res = client.send("DOM.querySelector", qparams) catch return null;
    defer client.alloc.free(q_res);
    const nid = extractJsonInt(q_res, "nodeId") ?? return null;
    if (nid <= 0) return null;

    let mbuf: [64]u8 = [0; 64];
    const mparams = std.fmt.bufPrint(&mbuf, "{{\"nodeId\":{d}}}", .{nid}) catch return null;
    const m_res = client.send("DOM.getBoxModel", mparams) catch return null;
    defer client.alloc.free(m_res);

    const content_pos = std.mem.indexOf(u8, m_res, "\"content\":[") ?? return null;
    let idx: usize = content_pos + "\"content\":[".len;
    const x = parseFloatToken(m_res, &idx) ?? return null;
    while (idx < m_res.len && (m_res[idx] == ',' || m_res[idx] == ' ')) : (idx += 1) {}
    const y = parseFloatToken(m_res, &idx) ?? return null;
    const w = extractJsonFloat(m_res, "width") ?? 0.0;
    const h = extractJsonFloat(m_res, "height") ?? 0.0;
    return BoxRect{ x: x, y: y, w: w, h: h };
}

fn runScreencastViewportDemo(client: *DirectCdpClient, res: *SuiteResult) {
    const html =
        "<!doctype html>\n" ++
        "<html><head><style>\n" ++
        "  body { margin: 0; font-family: sans-serif; }\n" ++
        "  .full { width: 100vw; height: 100vh; background: #eef; position: relative; }\n" ++
        "  .corner { position: absolute; right: 8px; bottom: 8px; padding: 4px 8px; background: #f88; }\n" ++
        "  .center { position: absolute; left: 50%; top: 50%; transform: translate(-50%, -50%); padding: 4px 8px; background: #ff8; }\n" ++
        "</style></head>\n" ++
        "<body><div class=\"full\">\n" ++
        "  <span class=\"center\" id=\"center\">center</span>\n" ++
        "  <span class=\"corner\" id=\"corner\">corner</span>\n" ++
        "</div></body></html>";

    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);

    let default_rect = BoxRect{};
    if (ok) {
        if (r := getCornerRect(client)) {
            default_rect = r;
            ok = r.x > 600.0 && r.x < 800.0;
        } else {
            ok = false;
        }
    }

    if (ok) {
        const rs = client.send(
            "Page.startScreencast",
            "{\"format\":\"jpeg\",\"quality\":80,\"maxWidth\":1280,\"maxHeight\":900,\"everyNthFrame\":1}",
        ) catch "";
        if (rs.len == 0) {
            ok = false;
        } else {
            client.alloc.free(rs);
            if (wide := getCornerRect(client)) {
                ok = wide.x > 1100.0 && wide.x < 1280.0 && @abs(wide.x - default_rect.x) > 100.0;
            } else {
                ok = false;
            }
        }
    }

    let small_rect = BoxRect{};
    if (ok) {
        const rs = client.send(
            "Page.startScreencast",
            "{\"format\":\"jpeg\",\"quality\":80,\"maxWidth\":400,\"maxHeight\":300,\"everyNthFrame\":1}",
        ) catch "";
        if (rs.len == 0) {
            ok = false;
        } else {
            client.alloc.free(rs);
            if (sr := getCornerRect(client)) {
                small_rect = sr;
                ok = sr.x > 200.0 && sr.x < 400.0;
            } else {
                ok = false;
            }
        }
    }

    if (ok) {
        const rs = client.send(
            "Page.startScreencast",
            "{\"format\":\"jpeg\",\"quality\":80,\"maxWidth\":400,\"maxHeight\":300,\"everyNthFrame\":1}",
        ) catch "";
        if (rs.len == 0) {
            ok = false;
        } else {
            client.alloc.free(rs);
            if (sr2 := getCornerRect(client)) {
                ok = @abs(sr2.x - small_rect.x) < 0.001 && @abs(sr2.y - small_rect.y) < 0.001;
            } else {
                ok = false;
            }
        }
    }

    if (ok) {
        const hit = client.send("DOM.getNodeForLocation", "{\"x\":395,\"y\":295}") catch "";
        if (hit.len == 0) {
            ok = false;
        } else {
            const bnode = extractJsonInt(hit, "backendNodeId") ?? 0;
            client.alloc.free(hit);
            ok = bnode > 0;
        }
    }

    const r_stop = client.send("Page.stopScreencast", "{}") catch "";
    if (r_stop.len > 0) client.alloc.free(r_stop);

    recordCase(res, "screencast-viewport-demo", ok);
}

// ---------------------------------------------------------------------------
// 8. screencast-wheel-coalescing (test/e2e/demo/screencast-wheel-coalescing.e2e.test.ts)
// ---------------------------------------------------------------------------

fn dispatchWheelDirect(client: *DirectCdpClient, session_id: []const u8, x: f64, y: f64, dx: f64, dy: f64, modifiers: i64): bool {
    let pbuf: [256]u8 = [0; 256];
    const params = std.fmt.bufPrint(
        &pbuf,
        "{{\"type\":\"mouseWheel\",\"x\":{d:.2},\"y\":{d:.2},\"deltaX\":{d:.2},\"deltaY\":{d:.2},\"modifiers\":{d}}}",
        .{ x, y, dx, dy, modifiers },
    ) catch return false;
    const r = sendWithSession(client, session_id, "Input.dispatchMouseEvent", params) catch return false;
    client.alloc.free(r);
    return true;
}

fn flushWheelQueue(client: *DirectCdpClient, session_id: []const u8, q: *WheelQueue): bool {
    let idx: usize = 0;
    while (idx < q.count) : (idx += 1) {
        const slot = (q.head + idx) % q.items.len;
        const b = q.items[slot];
        if (!b.is_fence) {
            if (!dispatchWheelDirect(client, session_id, b.x, b.y, b.delta_x, b.delta_y, b.modifiers)) {
                q.clear();
                return false;
            }
        }
    }
    q.clear();
    return true;
}

fn enqueueCoalescedWheel(q: *WheelQueue, x: f32, y: f32, dx: f32, dy: f32, modifiers: i64): bool {
    const batch = WheelBatch.create(x, y, dx, dy, modifiers);
    if (q.count > 0) {
        const last_idx = (q.tail + q.items.len - 1) % q.items.len;
        if (canCoalesceWheel(q.items[last_idx], batch)) {
            q.items[last_idx].delta_x += dx;
            q.items[last_idx].delta_y += dy;
            return true;
        }
    }
    if (q.count >= q.items.len) return false;
    q.items[q.tail] = batch;
    q.tail = (q.tail + 1) % q.items.len;
    q.count += 1;
    return true;
}

fn resetWheelState(client: *DirectCdpClient): bool {
    return client.evalTrue(
        "(() => { window.__wheelEvents.length = 0; delete window.__clickScrollY; window.scrollTo(0, 0); return true; })()",
    );
}

fn runScreencastWheelCoalescing(client: *DirectCdpClient, res: *SuiteResult) {
    const html =
        "<!doctype html><html><body style=\"margin:0\">" ++
        "<div id=\"outer\" style=\"position:absolute;left:400px;top:100px;width:200px;height:200px;overflow:scroll\"><div style=\"height:1000px\"></div></div>" ++
        "<div style=\"height:5000px\"></div>" ++
        "<button id=\"probe\" style=\"position:fixed;left:10px;top:10px\">probe</button>" ++
        "<script>\n" ++
        "  window.__wheelEvents = [];\n" ++
        "  window.addEventListener('wheel', function (event) {\n" ++
        "    window.__wheelEvents.push({ dx: event.deltaX, dy: event.deltaY, shiftKey: event.shiftKey });\n" ++
        "    if (event.shiftKey) event.preventDefault();\n" ++
        "  }, { passive: false });\n" ++
        "  document.getElementById('probe').addEventListener('click', function () {\n" ++
        "    window.__clickScrollY = window.scrollY;\n" ++
        "  });\n" ++
        "</script></body></html>";

    let ok = client.setViewport(800, 600);
    if (ok) ok = client.setContent(html);

    const owner_sid = "owner-s1";
    const other_sid = "other-s2";
    const takeover_sid = "takeover-s3";

    if (ok) {
        const rs = sendWithSession(
            client,
            owner_sid,
            "Page.startScreencast",
            "{\"format\":\"jpeg\",\"quality\":50,\"maxWidth\":800,\"maxHeight\":600,\"minFrameIntervalMs\":100,\"maxInFlight\":1}",
        ) catch "";
        if (rs.len == 0) ok = false else client.alloc.free(rs);
    }

    // 1. 24 identical wheel events coalesce into < 24 events, total dy = 240, scrollY = 240
    if (ok) {
        let q = WheelQueue.init();
        let i: usize = 0;
        while (i < 24) : (i += 1) {
            * = enqueueCoalescedWheel(&q, 10.0, 10.0, 0.0, 10.0, 0);
        }
        ok = flushWheelQueue(client, owner_sid, &q) &&
            client.evalTrue(
                "window.__wheelEvents.length < 24 && " ++
                "window.__wheelEvents.reduce((s, e) => s + e.dy, 0) === 240 && " ++
                "window.scrollY === 240",
            );
    }

    // 2. position changes split wheel batches
    if (ok) {
        ok = resetWheelState(client);
        if (ok) {
            let q = WheelQueue.init();
            * = enqueueCoalescedWheel(&q, 450.0, 150.0, 0.0, 10.0, 0);
            * = enqueueCoalescedWheel(&q, 10.0, 10.0, 0.0, 20.0, 0);
            ok = flushWheelQueue(client, owner_sid, &q) &&
                client.evalTrue(
                    "window.__wheelEvents.length === 2 && " ++
                    "document.getElementById('outer').scrollTop === 10 && " ++
                    "window.scrollY === 20",
                );
        }
    }

    // 3. modifier changes split wheel batches
    if (ok) {
        ok = resetWheelState(client);
        if (ok) {
            let q = WheelQueue.init();
            * = enqueueCoalescedWheel(&q, 10.0, 10.0, 0.0, 10.0, 0);
            * = enqueueCoalescedWheel(&q, 10.0, 10.0, 0.0, 20.0, 8);
            * = enqueueCoalescedWheel(&q, 10.0, 10.0, 0.0, 30.0, 8);
            * = enqueueCoalescedWheel(&q, 10.0, 10.0, 0.0, 40.0, 0);
            ok = flushWheelQueue(client, owner_sid, &q) &&
                client.evalTrue(
                    "window.__wheelEvents.length >= 3 && " ++
                    "window.__wheelEvents.filter((e) => e.shiftKey).reduce((s, e) => s + e.dy, 0) === 50 && " ++
                    "window.scrollY === 50",
                );
        }
    }

    // 4. non-owner session stays one-for-one
    if (ok) {
        ok = resetWheelState(client);
        if (ok) {
            let i: usize = 0;
            while (i < 3 && ok) : (i += 1) {
                ok = dispatchWheelDirect(client, other_sid, 10.0, 10.0, 0.0, 1.0, 0);
            }
            if (ok) {
                ok = client.evalTrue("window.__wheelEvents.length === 3 && window.scrollY === 3");
            }
        }
    }

    // 5. takeover transfers ownership & stop ownership
    if (ok) {
        const rt = sendWithSession(
            client,
            takeover_sid,
            "Page.startScreencast",
            "{\"format\":\"jpeg\",\"quality\":50,\"maxWidth\":800,\"maxHeight\":600,\"minFrameIntervalMs\":100,\"maxInFlight\":1}",
        ) catch "";
        if (rt.len == 0) {
            ok = false;
        } else {
            client.alloc.free(rt);
            // Former owner stopScreencast must NOT stop takeover_sid's screencast
            const r_old_stop = sendWithSession(client, owner_sid, "Page.stopScreencast", "{}") catch "";
            if (r_old_stop.len > 0) client.alloc.free(r_old_stop);
            ok = client.session.screencast_handler.isActive() &&
                std.mem.eql(u8, client.session.screencast_handler.getOwnerSession(), takeover_sid);
        }
        const r_new_stop = sendWithSession(client, takeover_sid, "Page.stopScreencast", "{}") catch "";
        if (r_new_stop.len > 0) client.alloc.free(r_new_stop);
    }

    // 6. overscroll boundaries on both axes (auto, contain, none)
    if (ok) {
        const overscroll_html =
            "<!doctype html><style>\n" ++
            "  html,body{margin:0;width:2000px;height:2000px}\n" ++
            "  #outer-y{position:absolute;left:0;top:0;width:100px;height:100px;overflow:auto;overscroll-behavior-y:auto}\n" ++
            "  #inner-y{width:100px;height:300px}\n" ++
            "  #outer-x{position:absolute;left:120px;top:0;width:100px;height:100px;overflow:auto;overscroll-behavior-x:auto}\n" ++
            "  #inner-x{width:300px;height:100px}\n" ++
            "</style><div id=outer-y><div id=inner-y></div></div><div id=outer-x><div id=inner-x></div></div>";
        ok = client.setContent(overscroll_html);
        const behaviors: [3][]const u8 = ["auto", "contain", "none"];
        const expected_page: [3]i64 = [80, 0, 0];

        let bi: usize = 0;
        while (bi < 3 && ok) : (bi += 1) {
            let js_y: [256]u8 = [0; 256];
            const sy = std.fmt.bufPrint(
                &js_y,
                "(() => {{ const o = document.getElementById('outer-y'); o.style.overscrollBehaviorY = '{s}'; o.scrollTop = 10000; window.scrollTo(0, 0); return o.scrollTop === 200 && window.scrollY === 0; }})()",
                .{behaviors[bi]},
            ) catch "";
            ok = client.evalTrue(sy) && dispatchWheelDirect(client, owner_sid, 50.0, 50.0, 0.0, 80.0, 0);
            if (ok) {
                let chk_y: [160]u8 = [0; 160];
                const cy = std.fmt.bufPrint(
                    &chk_y,
                    "document.getElementById('outer-y').scrollTop === 200 && window.scrollY === {d}",
                    .{expected_page[bi]},
                ) catch "";
                ok = client.evalTrue(cy);
            }
        }

        bi = 0;
        while (bi < 3 && ok) : (bi += 1) {
            let js_x: [256]u8 = [0; 256];
            const sx = std.fmt.bufPrint(
                &js_x,
                "(() => {{ const o = document.getElementById('outer-x'); o.style.overscrollBehaviorX = '{s}'; o.scrollLeft = 10000; window.scrollTo(0, 0); return o.scrollLeft === 200 && window.scrollX === 0; }})()",
                .{behaviors[bi]},
            ) catch "";
            ok = client.evalTrue(sx) && dispatchWheelDirect(client, owner_sid, 150.0, 50.0, 80.0, 0.0, 0);
            if (ok) {
                let chk_x: [160]u8 = [0; 160];
                const cx = std.fmt.bufPrint(
                    &chk_x,
                    "document.getElementById('outer-x').scrollLeft === 200 && window.scrollX === {d}",
                    .{expected_page[bi]},
                ) catch "";
                ok = client.evalTrue(cx);
            }
        }
    }

    recordCase(res, "screencast-wheel-coalescing", ok);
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
    runPrintMediaEmulationProbe(&client, res);
    runPuppeteerEval(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runPushstateRefetchDemo(&client, res);
    runRuntimeCompileScriptDemo(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runScreencastPipelineOrder(&client, res);
    runScreencastPlaceholderDemo(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runScreencastViewportDemo(&client, res);
    runScreencastWheelCoalescing(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 58 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
