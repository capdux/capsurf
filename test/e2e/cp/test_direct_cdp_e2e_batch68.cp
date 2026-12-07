// test/e2e/cp/test_direct_cdp_e2e_batch68.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 68 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 E2E suites:
//   1. web-bot-auth (test/e2e/web-bot-auth.e2e.test.ts)
//   2. written-script-order (test/e2e/written-script-order.e2e.test.ts)
//   3. absolute-path-import-demo (test/e2e/demo/absolute-path-import-demo.e2e.test.ts)
//   4. absolute-path-transitive-demo (test/e2e/demo/absolute-path-transitive-demo.e2e.test.ts)
//   5. click-selector-demo (test/e2e/demo/click-selector-demo.e2e.test.ts)
//   6. cookie-passthrough-demo (test/e2e/demo/cookie-passthrough-demo.e2e.test.ts)
//   7. cookies-demo (test/e2e/demo/cookies-demo.e2e.test.ts)
//   8. cross-origin-nav-demo (test/e2e/demo/cross-origin-nav-demo.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS, extractJsonString } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";
import { performPendingNavigation } from "../../../src/cdp/page.cp";
import { InterceptVerdict } from "../../../src/cdp/fetch.cp";
import { setGlobalWbaConfig } from "../../../src/eval/web_bot_auth.cp";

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

fn pumpTimersAndNav(client: *DirectCdpClient, sleep_us: u32) {
    * = usleep(sleep_us);
    client.session.ctx.drainJobs();
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
}

fn collectEvents(
    client: *DirectCdpClient,
    src_evts: *[MAX_CDP_EVENTS]CdpEvent,
    src_cnt: usize,
    evt_methods: *[128][]u8,
    evt_params: *[128][]u8,
    evt_total: *usize,
) {
    let i: usize = 0;
    while (i < src_cnt) : (i += 1) {
        if (evt_total.* < 128) {
            evt_methods[evt_total.*] = client.alloc.dupe(u8, src_evts[i].method) catch "";
            evt_params[evt_total.*] = client.alloc.dupe(u8, src_evts[i].params_json) catch "";
            evt_total.* += 1;
        }
    }
}

fn drainScriptEvents(
    client: *DirectCdpClient,
    evt_methods: *[128][]u8,
    evt_params: *[128][]u8,
    evt_total: *usize,
) {
    let script_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    const sc_cnt = client.session.pollScriptEvents(&script_evts);
    collectEvents(client, &script_evts, sc_cnt, evt_methods, evt_params, evt_total);
}

fn freeEvents(
    alloc: std.mem.Allocator,
    evt_methods: *[128][]u8,
    evt_params: *[128][]u8,
    evt_total: usize,
) {
    let i: usize = 0;
    while (i < evt_total) : (i += 1) {
        if (evt_methods[i].len > 0) alloc.free(evt_methods[i]);
        if (evt_params[i].len > 0) alloc.free(evt_params[i]);
    }
}

fn sendWithEvents(
    client: *DirectCdpClient,
    method: []const u8,
    params_json: []const u8,
    evt_methods: *[128][]u8,
    evt_params: *[128][]u8,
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
    collectEvents(client, &out_evts, evt_cnt, evt_methods, evt_params, evt_total);
    drainScriptEvents(client, evt_methods, evt_params, evt_total);

    if (!resp.isOk()) {
        return error.CdpCommandFailed;
    }

    if (std.mem.eql(u8, resp.result_json, "{\"__capsurf_promise_pending\":true}")) {
        if (slot := client.session.takeLastParkedPromiseSlot()) {
            let polls: usize = 0;
            while (polls < 5000) : (polls += 1) {
                let res_len: usize = 0;
                const st = client.session.tryResolveParkedPromiseSlot(slot, true, client.out_buf, &res_len);
                drainScriptEvents(client, evt_methods, evt_params, evt_total);
                if (st == 0) {
                    * = usleep(1000);
                    continue;
                }
                client.session.freeParkedPromiseSlot(slot);
                let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
                let nav_evt_cnt: usize = 0;
                * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
                collectEvents(client, &nav_evts, nav_evt_cnt, evt_methods, evt_params, evt_total);
                drainScriptEvents(client, evt_methods, evt_params, evt_total);
                if (st == 1) {
                    return client.alloc.dupe(u8, client.out_buf[0..res_len]);
                }
                return error.CdpPromiseRejected;
            }
            client.session.freeParkedPromiseSlot(slot);
            return error.CdpPromiseTimeout;
        }
        return error.CdpPromiseMissingSlot;
    }

    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
    collectEvents(client, &nav_evts, nav_evt_cnt, evt_methods, evt_params, evt_total);
    drainScriptEvents(client, evt_methods, evt_params, evt_total);

    return client.alloc.dupe(u8, resp.result_json);
}

fn navigateWithEvents(
    client: *DirectCdpClient,
    url: []const u8,
    evt_methods: *[128][]u8,
    evt_params: *[128][]u8,
    evt_total: *usize,
): bool {
    let buf: [2048]u8 = undefined;
    const params = std.fmt.bufPrint(&buf, "{{\"url\":\"{s}\"}}", .{url}) catch return false;
    const res = sendWithEvents(client, "Page.navigate", params, evt_methods, evt_params, evt_total) catch return false;
    client.alloc.free(res);
    return true;
}

fn extractJsonNumber(json: []const u8, key: []const u8): f64? {
    let pat_buf: [64]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    let esc_buf: [64]u8 = undefined;
    const esc_pat = std.fmt.bufPrint(&esc_buf, "\\\"{s}\\\":", .{key}) catch return null;

    let pos_opt = std.mem.indexOf(u8, json, pat);
    let pat_len = pat.len;
    if (pos_opt == null) {
        pos_opt = std.mem.indexOf(u8, json, esc_pat);
        pat_len = esc_pat.len;
    }
    const pos = pos_opt ?? return null;
    let i = pos + pat_len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    const start = i;
    while (i < json.len) : (i += 1) {
        const c = json[i];
        if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E') {
            continue;
        }
        break;
    }
    if (i == start) return null;
    return std.fmt.parseFloat(f64, json[start..i]) catch null;
}

fn dispatchMouse(
    client: *DirectCdpClient,
    etype: []const u8,
    x: f64,
    y: f64,
    button: []const u8,
    buttons: i32,
    click_count: i32,
): bool {
    let buf: [256]u8 = undefined;
    const params = if (button.len > 0)
        std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"x\":{d:.2},\"y\":{d:.2},\"button\":\"{s}\",\"buttons\":{d},\"clickCount\":{d}}}",
            .{ etype, x, y, button, buttons, click_count },
        ) catch return false
    else
        std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"x\":{d:.2},\"y\":{d:.2}}}",
            .{ etype, x, y },
        ) catch return false;
    const res = client.send("Input.dispatchMouseEvent", params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn clickSelector(client: *DirectCdpClient, selector_expr: []const u8): bool {
    const res = client.eval(selector_expr) catch return false;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return false;
    const json_str = extractJsonString(res, "value") ?? return false;
    const x = extractJsonNumber(json_str, "x") ?? return false;
    const y = extractJsonNumber(json_str, "y") ?? return false;
    if (!dispatchMouse(client, "mouseMoved", x, y, "", 0, 0)) return false;
    if (!dispatchMouse(client, "mousePressed", x, y, "left", 1, 1)) return false;
    return dispatchMouse(client, "mouseReleased", x, y, "left", 0, 1);
}

// ---------------------------------------------------------------------------
// 1. web-bot-auth (test/e2e/web-bot-auth.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runWebBotAuth(client: *DirectCdpClient, res: *SuiteResult) {
    setGlobalWbaConfig(
        "{\"kty\":\"OKP\",\"crv\":\"Ed25519\",\"x\":\"7pzqD9n5DowPqQg1YpyAUxtlBeilLiLt3HqAIrdcl3c\",\"d\":\"IJvUpx56CeH9lJfzqbwqROWL9mu-i-TlEB3-_in1GjI\"}",
        "https://wba-test.kitesurf.invalid/.well-known/http-message-signatures-directory",
    );
    defer setGlobalWbaConfig("", "");

    let ok = client.setViewport(800, 600);

    // Case 1 & 2: document + subresource fetch signed & share per-authority signature, page cannot forge
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/echo-headers.html");
    }
    if (ok) {
        pumpTimersAndNav(client, 5000);
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const checkSig = (h) => {\n" ++
            "    if (!h) return false;\n" ++
            "    const agent = h['signature-agent'];\n" ++
            "    const input = h['signature-input'];\n" ++
            "    const sig = h['signature'];\n" ++
            "    if (!agent || !agent.includes('http-message-signatures-directory')) return false;\n" ++
            "    if (!/^sig1=:[A-Za-z0-9+/=]+:$/.test(sig || '')) return false;\n" ++
            "    if (!input || !input.includes('(\"@authority\" \"signature-agent\")')) return false;\n" ++
            "    if (!input.includes(';tag=\"web-bot-auth\"')) return false;\n" ++
            "    if (!input.includes(';alg=\"ed25519\"')) return false;\n" ++
            "    if (!input.includes('keyid=\"')) return false;\n" ++
            "    return true;\n" ++
            "  };\n" ++
            "  const docHeaders = globalThis.__ks_doc_headers;\n" ++
            "  if (!checkSig(docHeaders)) return false;\n" ++
            "  await globalThis.__ks_fetch_ready;\n" ++
            "  const fetchHeaders = globalThis.__ks_fetch_headers;\n" ++
            "  if (!fetchHeaders || fetchHeaders.error !== undefined) return false;\n" ++
            "  if (!checkSig(fetchHeaders)) return false;\n" ++
            "  if (fetchHeaders['signature'] !== docHeaders['signature']) return false;\n" ++
            "  const forged = await fetch('/__fixtures/echo-headers.json', {\n" ++
            "    headers: {\n" ++
            "      'signature': 'sig1=:Zm9yZ2Vk:',\n" ++
            "      'signature-input': 'sig1=(\"@authority\");tag=\"web-bot-auth\"',\n" ++
            "      'signature-agent': '\"https://attacker.invalid\"'\n" ++
            "    }\n" ++
            "  }).then((r) => r.json());\n" ++
            "  if (forged['signature'] === 'sig1=:Zm9yZ2Vk:') return false;\n" ++
            "  if (!checkSig(forged)) return false;\n" ++
            "  return true;\n" ++
            "})()",
        );
    }

    // Case 3: Fetch.continueRequest with custom headers cannot strip signature
    if (ok) {
        if (fe := client.send("Fetch.enable", "{}") catch null) {
            client.alloc.free(fe);
        } else {
            ok = false;
        }
        if (ok) {
            if (p1 := client.session.fetch_state.parkRequest("req-wba-1", "http://127.0.0.1:8787/__fixtures/echo-headers.json", "GET")) {
                const cont1 =
                    "{\"requestId\":\"req-wba-1\",\"headers\":[{\"name\":\"x-client\",\"value\":\"1\"}]}";
                if (cr := client.send("Fetch.continueRequest", cont1) catch null) {
                    client.alloc.free(cr);
                    if (p1.verdict != InterceptVerdict.Continue) ok = false;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        if (ok) {
            if (p2 := client.session.fetch_state.parkRequest("req-wba-2", "https://ks.invalid/reroute-me.json", "GET")) {
                const cont2 =
                    "{\"requestId\":\"req-wba-2\",\"url\":\"https://ks-other.invalid/__fixtures/echo-headers.json\"}";
                if (cr := client.send("Fetch.continueRequest", cont2) catch null) {
                    client.alloc.free(cr);
                    if (p2.verdict != InterceptVerdict.Continue ||
                        !std.mem.eql(u8, p2.url(), "https://ks-other.invalid/__fixtures/echo-headers.json"))
                    {
                        ok = false;
                    }
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
        if (fd := client.send("Fetch.disable", "{}") catch null) {
            client.alloc.free(fd);
        }
    }

    // Case 4: cross-host authority gets its own distinct signature
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const orig = globalThis.__ks_doc_headers['signature'];\n" ++
            "  const other = await fetch('https://ks-other.invalid/__fixtures/echo-headers.json').then((r) => r.json());\n" ++
            "  if (!other || !other['signature'] || !other['signature-input']) return false;\n" ++
            "  if (!other['signature-input'].includes('(\"@authority\" \"signature-agent\")')) return false;\n" ++
            "  if (other['signature'] === orig) return false;\n" ++
            "  return true;\n" ++
            "})()",
        );
    }

    recordCase(res, "web-bot-auth", ok);
}

// ---------------------------------------------------------------------------
// 2. written-script-order (test/e2e/written-script-order.e2e.test.ts)
// ---------------------------------------------------------------------------

fn checkWrittenOrder(client: *DirectCdpClient, encoded_body: []const u8, expected: []const u8): bool {
    let url_buf: [2048]u8 = undefined;
    const url = std.fmt.bufPrint(
        &url_buf,
        "http://127.0.0.1:8787/__fixtures/policy-doc.html?body={s}",
        .{encoded_body},
    ) catch return false;
    if (!client.navigate(url)) return false;

    let polls: usize = 0;
    while (polls < 100) : (polls += 1) {
        pumpTimersAndNav(client, 5000);
        if (client.evalTrue("typeof globalThis.__atDcl === 'string' && globalThis.__atDcl.length > 0")) {
            break;
        }
    }

    let expr_buf: [512]u8 = undefined;
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "globalThis.__atDcl === '{s}' && Array.isArray(globalThis.__written) && globalThis.__written.join(',') === '{s}'",
        .{ expected, expected },
    ) catch return false;
    return client.evalTrue(expr);
}

fn runWrittenScriptOrder(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // 1. slow written script runs before the one written after it
    if (ok) {
        ok = checkWrittenOrder(
            client,
            "%3Cscript%3EglobalThis.__written%3D%5B%5D%3Bdocument.addEventListener(%22DOMContentLoaded%22%2Cfunction()%7BglobalThis.__atDcl%3DglobalThis.__written.join(%22%2C%22)%3B%7D)%3Bdocument.write('%3Cscript%20src%3D%22%2F__fixtures%2Fwritten-script.js%3Ftag%3Da%26ms%3D800%22%3E%3C%5C%2Fscript%3E%3Cscript%20src%3D%22%2F__fixtures%2Fwritten-script.js%3Ftag%3Db%22%3E%3C%5C%2Fscript%3E')%3B%3C%2Fscript%3E",
            "a,b",
        );
    }
    // 2. inline written script waits for external one written before it
    if (ok) {
        ok = checkWrittenOrder(
            client,
            "%3Cscript%3EglobalThis.__written%3D%5B%5D%3Bdocument.addEventListener(%22DOMContentLoaded%22%2Cfunction()%7BglobalThis.__atDcl%3DglobalThis.__written.join(%22%2C%22)%3B%7D)%3Bdocument.write('%3Cscript%20src%3D%22%2F__fixtures%2Fwritten-script.js%3Ftag%3Da%26ms%3D500%22%3E%3C%5C%2Fscript%3E%3Cscript%3EglobalThis.__written.push(%22inline%22)%3C%5C%2Fscript%3E')%3B%3C%2Fscript%3E",
            "a,inline",
        );
    }
    // 3. inline script that a written script writes runs inside its document.write
    if (ok) {
        ok = checkWrittenOrder(
            client,
            "%3Cscript%3EglobalThis.__written%3D%5B%5D%3Bdocument.addEventListener(%22DOMContentLoaded%22%2Cfunction()%7BglobalThis.__atDcl%3DglobalThis.__written.join(%22%2C%22)%3B%7D)%3Bdocument.write('%3Cscript%20src%3D%22%2F__fixtures%2Fwritten-script.js%3Ftag%3Da%26inline%3Di%22%3E%3C%5C%2Fscript%3E')%3B%3C%2Fscript%3E",
            "a,i,a-after",
        );
    }
    // 4. inline script waits for external script its writer wrote first
    if (ok) {
        ok = checkWrittenOrder(
            client,
            "%3Cscript%3EglobalThis.__written%3D%5B%5D%3Bdocument.addEventListener(%22DOMContentLoaded%22%2Cfunction()%7BglobalThis.__atDcl%3DglobalThis.__written.join(%22%2C%22)%3B%7D)%3Bdocument.write('%3Cscript%20src%3D%22%2F__fixtures%2Fwritten-script.js%3Ftag%3Da%26next%3Db%26inline%3Di%22%3E%3C%5C%2Fscript%3E')%3B%3C%2Fscript%3E",
            "a,a-after,b,i",
        );
    }
    // 5. script a written script writes runs before writer's later siblings
    if (ok) {
        ok = checkWrittenOrder(
            client,
            "%3Cscript%3EglobalThis.__written%3D%5B%5D%3Bdocument.addEventListener(%22DOMContentLoaded%22%2Cfunction()%7BglobalThis.__atDcl%3DglobalThis.__written.join(%22%2C%22)%3B%7D)%3Bdocument.write('%3Cscript%20src%3D%22%2F__fixtures%2Fwritten-script.js%3Ftag%3Da%26next%3Db%22%3E%3C%5C%2Fscript%3E%3Cscript%20src%3D%22%2F__fixtures%2Fwritten-script.js%3Ftag%3Dc%22%3E%3C%5C%2Fscript%3E')%3B%3C%2Fscript%3E",
            "a,b,c",
        );
    }
    // 6. inline script a written script writes does not wait for its siblings
    if (ok) {
        ok = checkWrittenOrder(
            client,
            "%3Cscript%3EglobalThis.__written%3D%5B%5D%3Bdocument.addEventListener(%22DOMContentLoaded%22%2Cfunction()%7BglobalThis.__atDcl%3DglobalThis.__written.join(%22%2C%22)%3B%7D)%3Bdocument.write('%3Cscript%20src%3D%22%2F__fixtures%2Fwritten-script.js%3Ftag%3Da%26inline%3Di%22%3E%3C%5C%2Fscript%3E%3Cscript%20src%3D%22%2F__fixtures%2Fwritten-script.js%3Ftag%3Dc%22%3E%3C%5C%2Fscript%3E')%3B%3C%2Fscript%3E",
            "a,i,a-after,c",
        );
    }
    // 7. scripts a written script writes run before DOMContentLoaded
    if (ok) {
        ok = checkWrittenOrder(
            client,
            "%3Cscript%3EglobalThis.__written%3D%5B%5D%3Bdocument.addEventListener(%22DOMContentLoaded%22%2Cfunction()%7BglobalThis.__atDcl%3DglobalThis.__written.join(%22%2C%22)%3B%7D)%3Bdocument.write('%3Cscript%20src%3D%22%2F__fixtures%2Fwritten-script.js%3Ftag%3Da%26next%3Db%22%3E%3C%5C%2Fscript%3E')%3B%3C%2Fscript%3E",
            "a,b",
        );
    }

    recordCase(res, "written-script-order", ok);
}

// ---------------------------------------------------------------------------
// 3. absolute-path-import-demo (test/e2e/demo/absolute-path-import-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runAbsolutePathImportDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/absolute-path-import.html");
    }
    if (ok) {
        let polls: usize = 0;
        while (polls < 100) : (polls += 1) {
            pumpTimersAndNav(client, 5000);
            if (client.evalTrue("window.__abspath && window.__abspath.value === 'absolute-path-target loaded'")) {
                break;
            }
        }
        ok = client.evalTrue("window.__abspath && window.__abspath.value === 'absolute-path-target loaded'");
    }
    recordCase(res, "absolute-path-import-demo", ok);
}

// ---------------------------------------------------------------------------
// 4. absolute-path-transitive-demo (test/e2e/demo/absolute-path-transitive-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runAbsolutePathTransitiveDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let evt_methods: [128][]u8 = [""; 128];
    let evt_params: [128][]u8 = [""; 128];
    let evt_total: usize = 0;
    defer freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);

    let ok = client.setViewport(800, 600);
    if (ok) {
        if (ne := sendWithEvents(client, "Network.enable", "{}", &evt_methods, &evt_params, &evt_total) catch null) {
            client.alloc.free(ne);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = navigateWithEvents(
            client,
            "http://127.0.0.1:8787/__fixtures/absolute-path-transitive.html",
            &evt_methods,
            &evt_params,
            &evt_total,
        );
    }
    if (ok) {
        let polls: usize = 0;
        while (polls < 100) : (polls += 1) {
            pumpTimersAndNav(client, 5000);
            drainScriptEvents(client, &evt_methods, &evt_params, &evt_total);
            if (client.evalTrue(
                "window.__abschain && window.__abschain.root === 'root+dep loaded' && window.__abschain.entry === 'entry+dep loaded'",
            )) {
                break;
            }
        }
        const vals_ok = client.evalTrue(
            "window.__abschain && window.__abschain.root === 'root+dep loaded' && window.__abschain.entry === 'entry+dep loaded'",
        );
        let dep_count: usize = 0;
        let ei: usize = 0;
        while (ei < evt_total) : (ei += 1) {
            if (std.mem.eql(u8, evt_methods[ei], "Network.requestWillBeSent")) {
                if (u := extractJsonString(evt_params[ei], "url")) {
                    if (std.mem.endsWith(u8, u, "/__fixtures/abs-chain-dep.js")) {
                        dep_count += 1;
                    }
                }
            }
        }
        ok = vals_ok && (dep_count == 1);
    }
    recordCase(res, "absolute-path-transitive-demo", ok);
}

// ---------------------------------------------------------------------------
// 5. click-selector-demo (test/e2e/demo/click-selector-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runClickSelectorDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/events.html");
    }
    if (ok) {
        ok = clickSelector(
            client,
            "(() => { const el = document.querySelector('#btn'); if (!el) return null; const r = el.getBoundingClientRect(); return JSON.stringify({x: r.left + r.width / 2, y: r.top + r.height / 2}); })()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const log = globalThis.__ks_path ?? [];\n" ++
            "  return Array.isArray(log) && log.length > 0 &&\n" ++
            "    log.includes('btn:target') &&\n" ++
            "    log.some((s) => s.startsWith('target=btn'));\n" ++
            "})()",
        );
    }
    recordCase(res, "click-selector-demo", ok);
}

// ---------------------------------------------------------------------------
// 6. cookie-passthrough-demo (test/e2e/demo/cookie-passthrough-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCookiePassthroughDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        const set_params =
            "{\"cookies\":[" ++
            "{\"name\":\"ks_demo_session\",\"value\":\"abc123\",\"url\":\"http://127.0.0.1:8787/\",\"path\":\"/\"}," ++
            "{\"name\":\"ks_demo_lax\",\"value\":\"lax_value\",\"url\":\"http://127.0.0.1:8787/\",\"path\":\"/\",\"sameSite\":\"Lax\"}" ++
            "]}";
        if (sr := client.send("Network.setCookies", set_params) catch null) {
            client.alloc.free(sr);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/echo-headers.html");
    }
    if (ok) {
        pumpTimersAndNav(client, 5000);
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  await globalThis.__ks_fetch_ready;\n" ++
            "  const doc = globalThis.__ks_doc_headers || null;\n" ++
            "  const f = globalThis.__ks_fetch_headers || null;\n" ++
            "  return Boolean(doc && doc.cookie) &&\n" ++
            "    doc.cookie.includes('ks_demo_session=abc123') &&\n" ++
            "    doc.cookie.includes('ks_demo_lax=lax_value') &&\n" ++
            "    Boolean(f && f.cookie) &&\n" ++
            "    f.cookie.includes('ks_demo_session=abc123') &&\n" ++
            "    f.cookie.includes('ks_demo_lax=lax_value');\n" ++
            "})()",
        );
    }
    recordCase(res, "cookie-passthrough-demo", ok);
}

// ---------------------------------------------------------------------------
// 7. cookies-demo (test/e2e/demo/cookies-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCookiesDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    const url = "http://127.0.0.1:8787/__fixtures/cookies.html";
    if (ok) {
        ok = client.navigate(url);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const c1 = globalThis.__ks_initial_cookie || '';\n" ++
            "  const c2 = globalThis.__ks_after_set_cookie || '';\n" ++
            "  return c1.includes('server_cookie=hello') &&\n" ++
            "    c1.includes('session_only=keep') &&\n" ++
            "    c2.includes('page_set=v1');\n" ++
            "})()",
        );
    }
    if (ok) {
        const get_params = "{\"urls\":[\"http://127.0.0.1:8787/__fixtures/cookies.html\"]}";
        if (gc := client.send("Network.getCookies", get_params) catch null) {
            defer client.alloc.free(gc);
            if (std.mem.indexOf(u8, gc, "server_cookie") == null ||
                std.mem.indexOf(u8, gc, "session_only") == null ||
                std.mem.indexOf(u8, gc, "page_set") == null ||
                std.mem.indexOf(u8, gc, "another") == null)
            {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.navigate(url);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const c = globalThis.__ks_initial_cookie || '';\n" ++
            "  return c.includes('server_cookie=hello') &&\n" ++
            "    c.includes('session_only=keep') &&\n" ++
            "    c.includes('page_set=v1');\n" ++
            "})()",
        );
    }
    if (ok) {
        const del_params = "{\"name\":\"page_set\",\"url\":\"http://127.0.0.1:8787/__fixtures/cookies.html\"}";
        if (dc := client.send("Network.deleteCookies", del_params) catch null) {
            client.alloc.free(dc);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const get_params = "{\"urls\":[\"http://127.0.0.1:8787/__fixtures/cookies.html\"]}";
        if (gc2 := client.send("Network.getCookies", get_params) catch null) {
            defer client.alloc.free(gc2);
            if (std.mem.indexOf(u8, gc2, "\"page_set\"") != null) {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "cookies-demo", ok);
}

// ---------------------------------------------------------------------------
// 8. cross-origin-nav-demo (test/e2e/demo/cross-origin-nav-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCrossOriginNavDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("https://example.com/__fixtures/inline-script.html");
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const st = await fetch('https://example.com/__fixtures/inline-script.html')\n" ++
            "    .then((r) => r.status)\n" ++
            "    .catch((e) => String(e));\n" ++
            "  return st === 200;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/inline-script.html");
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const href = location.href;\n" ++
            "  if (!href.startsWith('http://127.0.0.1:') || !href.includes('/__fixtures/')) return false;\n" ++
            "  const sameHost = await fetch('/__fixtures/inline-script.html')\n" ++
            "    .then((r) => r.status)\n" ++
            "    .catch((e) => String(e));\n" ++
            "  if (sameHost !== 200) return false;\n" ++
            "  const blocked = await fetch('https://example.com/__fixtures/inline-script.html')\n" ++
            "    .then((r) => 'got status ' + r.status)\n" ++
            "    .catch((e) => 'blocked: ' + (e && e.message ? e.message : String(e)));\n" ++
            "  return typeof blocked === 'string' && blocked.startsWith('blocked: ');\n" ++
            "})()",
        );
    }
    recordCase(res, "cross-origin-nav-demo", ok);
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
    runWebBotAuth(&client, res);
    runWrittenScriptOrder(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runAbsolutePathImportDemo(&client, res);
    runAbsolutePathTransitiveDemo(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runClickSelectorDemo(&client, res);
    runCookiePassthroughDemo(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCookiesDemo(&client, res);
    runCrossOriginNavDemo(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 68 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
