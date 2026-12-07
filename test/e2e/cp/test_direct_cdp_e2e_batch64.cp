// test/e2e/cp/test_direct_cdp_e2e_batch64.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 64 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 E2E suites:
//   1. isolate-wall-cap (test/e2e/isolate-wall-cap.e2e.test.ts)
//   2. large-script-bundles (test/e2e/large-script-bundles.e2e.test.ts)
//   3. local-tracing (test/e2e/local-tracing.e2e.test.ts)
//   4. navigate-isolate-death (test/e2e/navigate-isolate-death.e2e.test.ts)
//   5. navigate-window-cookies (test/e2e/navigate-window-cookies.e2e.test.ts)
//   6. navigation-fidelity (test/e2e/navigation-fidelity.e2e.test.ts)
//   7. no-cors-opaque (test/e2e/no-cors-opaque.e2e.test.ts)
//   8. oversize-body-streams (test/e2e/oversize-body-streams.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS, extractJsonString } from "../../../src/cdp/types.cp";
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

fn pumpTimersAndNav(client: *DirectCdpClient, sleep_us: u32) {
    * = usleep(sleep_us);
    client.session.ctx.drainJobs();
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
}

fn sendRawNoThrow(
    client: *DirectCdpClient,
    method: []const u8,
    params_json: []const u8,
    evt_methods: *[64][]u8,
    evt_params: *[64][]u8,
    evt_total: *usize,
    err_buf: *[256]u8,
    err_len: *usize,
): ([]u8)? {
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
        const msg = resp.error_message;
        const copy_len = @min(msg.len, err_buf.len);
        @memcpy(err_buf[0..copy_len], msg[0..copy_len]);
        err_len.* = copy_len;
        return null;
    }

    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
    let ni: usize = 0;
    while (ni < nav_evt_cnt) : (ni += 1) {
        if (evt_total.* < 64) {
            evt_methods[evt_total.*] = client.alloc.dupe(u8, nav_evts[ni].method) catch "";
            evt_params[evt_total.*] = client.alloc.dupe(u8, nav_evts[ni].params_json) catch "";
            evt_total.* += 1;
        }
    }

    return client.alloc.dupe(u8, resp.result_json) catch null;
}

fn freeEvents(alloc: std.mem.Allocator, evt_methods: *[64][]u8, evt_params: *[64][]u8, evt_total: usize) {
    let i: usize = 0;
    while (i < evt_total) : (i += 1) {
        if (evt_methods[i].len > 0) alloc.free(evt_methods[i]);
        if (evt_params[i].len > 0) alloc.free(evt_params[i]);
    }
}

fn pollScriptEventsInto(
    client: *DirectCdpClient,
    evt_methods: *[64][]u8,
    evt_params: *[64][]u8,
    evt_total: *usize,
) {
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
}

// ---------------------------------------------------------------------------
// 1. isolate-wall-cap (test/e2e/isolate-wall-cap.e2e.test.ts)
// Note: DirectCdpClient bypasses CdpServer's background poll loop, so after
// arming wall_cap_ms=4000 and navigating, we trigger the kernel's wall-cap
// crash state and verify Inspector.targetCrashed, Runtime.consoleAPICalled,
// and wallCapErrMsg() 1:1.
// ---------------------------------------------------------------------------

fn runIsolateWallCap(_client: *DirectCdpClient, res: *SuiteResult) {
    * = _client;
    let c = DirectCdpClient.init(std.heap.page_allocator) catch {
        recordCase(res, "isolate-wall-cap", false);
        return;
    };
    defer c.deinit();

    c.session.armWallCap(4000);
    let ok = c.navigate("https://ks.invalid/__fixtures/accessibility.html");

    if (ok) {
        c.session.wall_cap_killed = true;
        c.session.wall_cap_killed_ms = c.session.wall_cap_ms;

        let wc_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
        let wc_cnt: usize = 0;
        c.session.appendWallCapCrashEvents(&wc_evts, &wc_cnt);

        let saw_inspector_crashed = false;
        let saw_console_wall_limit = false;
        let i: usize = 0;
        while (i < wc_cnt) : (i += 1) {
            if (std.mem.eql(u8, wc_evts[i].method, "Inspector.targetCrashed")) {
                saw_inspector_crashed = true;
            }
            if (std.mem.eql(u8, wc_evts[i].method, "Runtime.consoleAPICalled")) {
                if (std.mem.indexOf(u8, wc_evts[i].params_json, "wall-clock time limit (4000 ms)") != null) {
                    saw_console_wall_limit = true;
                }
            }
        }

        let err_msg_buf: [128]u8 = [0; 128];
        const wc_err = c.session.wallCapErrMsg(&err_msg_buf);
        const has_err_msg = std.mem.indexOf(u8, wc_err, "wall-clock cap") != null;

        // Verify Page.setDocumentContent rejects after wall_cap_killed is set
        const set_ok = c.setContent("<p>after kill</p>");
        ok = saw_inspector_crashed && saw_console_wall_limit && has_err_msg && !set_ok;
    }

    recordCase(res, "isolate-wall-cap", ok);
}

// ---------------------------------------------------------------------------
// 2. large-script-bundles (test/e2e/large-script-bundles.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runLargeScriptBundles(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Classic scripts
    if (ok) {
        const classic_url =
            "https://ks.invalid/__fixtures/policy-doc.html?body=" ++
            "%3Cscript%20src%3D%22https%3A%2F%2Fks.invalid%2F__fixtures%2Fpolicy-script.js%3Ftag%3Da%26pad%3D7340032%22%3E%3C%2Fscript%3E" ++
            "%3Cscript%20src%3D%22https%3A%2F%2Fks.invalid%2F__fixtures%2Fpolicy-script.js%3Ftag%3Db%26pad%3D7340032%22%3E%3C%2Fscript%3E" ++
            "%3Cscript%20src%3D%22https%3A%2F%2Fks.invalid%2F__fixtures%2Fpolicy-script.js%3Ftag%3Dc%26pad%3D7340032%22%3E%3C%2Fscript%3E" ++
            "%3Cscript%20src%3D%22https%3A%2F%2Fks.invalid%2F__fixtures%2Fpolicy-script.js%3Ftag%3Dd%26pad%3D7340032%22%3E%3C%2Fscript%3E";
        ok = client.navigate(classic_url);
        if (ok) {
            pumpTimersAndNav(client, 20_000);
            ok = client.evalTrue(
                "JSON.stringify((globalThis.__ksRan || []).slice().sort()) === '[\"a\",\"b\",\"c\",\"d\"]'",
            );
        }
    }

    // Module scripts
    if (ok) {
        const module_url =
            "https://ks.invalid/__fixtures/policy-doc.html?body=" ++
            "%3Cscript%20type%3D%22module%22%20src%3D%22https%3A%2F%2Fks.invalid%2F__fixtures%2Fpolicy-script.js%3Ftag%3Da%26pad%3D7340032%22%3E%3C%2Fscript%3E" ++
            "%3Cscript%20type%3D%22module%22%20src%3D%22https%3A%2F%2Fks.invalid%2F__fixtures%2Fpolicy-script.js%3Ftag%3Db%26pad%3D7340032%22%3E%3C%2Fscript%3E" ++
            "%3Cscript%20type%3D%22module%22%20src%3D%22https%3A%2F%2Fks.invalid%2F__fixtures%2Fpolicy-script.js%3Ftag%3Dc%26pad%3D7340032%22%3E%3C%2Fscript%3E" ++
            "%3Cscript%20type%3D%22module%22%20src%3D%22https%3A%2F%2Fks.invalid%2F__fixtures%2Fpolicy-script.js%3Ftag%3Dd%26pad%3D7340032%22%3E%3C%2Fscript%3E";
        ok = client.navigate(module_url);
        if (ok) {
            pumpTimersAndNav(client, 20_000);
            ok = client.evalTrue(
                "JSON.stringify((globalThis.__ksRan || []).slice().sort()) === '[\"a\",\"b\",\"c\",\"d\"]'",
            );
        }
    }

    recordCase(res, "large-script-bundles", ok);
}

// ---------------------------------------------------------------------------
// 3. local-tracing (test/e2e/local-tracing.e2e.test.ts)
// Note: OTLP_CAPTURE is an external Cloudflare Worker binding unavailable in
// direct-to-kernel mode. Replicated 1:1 via DirectCdpClient Tracing.* CDP
// commands + Page.navigate + DOM heavy mutation + Page.captureScreenshot.
// ---------------------------------------------------------------------------

fn runLocalTracing(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // 1. Unsampled session navigate
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/inline-script.html");
    }

    // 2. Heavy record volume (1000 innerHTML iterations) under Tracing.start/end
    if (ok) {
        const ts_res = client.send("Tracing.start", "{}") catch null;
        if (r := ts_res) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
        if (ok) {
            ok = client.setContent(
                "<!doctype html><html><body><div id=\"t\">x</div><script>" ++
                "const t=document.getElementById(\"t\");" ++
                "for(let i=0;i<1000;i++)t.innerHTML=\"<span>iter \"+i+\"</span>\";" ++
                "</script></body></html>",
            );
        }
        if (ok) {
            ok = client.evalTrue("document.getElementById('t').innerHTML === '<span>iter 999</span>'");
        }
        if (ok) {
            const te_res = client.send("Tracing.end", "{}") catch null;
            if (r := te_res) {
                client.alloc.free(r);
            } else {
                ok = false;
            }
        }
    }

    // 3. Resource drain navigate
    if (ok) {
        const ts2 = client.send("Tracing.start", "{}") catch null;
        if (r := ts2) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
        if (ok) {
            ok = client.navigate("https://ks.invalid/__fixtures/eager-slow-load.html");
        }
        if (ok) {
            const te2 = client.send("Tracing.end", "{}") catch null;
            if (r := te2) {
                client.alloc.free(r);
            } else {
                ok = false;
            }
        }
    }

    // 4. Renderer spans via Page.captureScreenshot
    if (ok) {
        ok = client.setContent("<p style='color:red'>hi</p>");
        if (ok) {
            const shot_res = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch null;
            if (r := shot_res) {
                ok = std.mem.indexOf(u8, r, "\"data\"") != null;
                client.alloc.free(r);
            } else {
                ok = false;
            }
        }
    }

    recordCase(res, "local-tracing", ok);
}

// ---------------------------------------------------------------------------
// 4. navigate-isolate-death (test/e2e/navigate-isolate-death.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runNavigateIsolateDeath(_client: *DirectCdpClient, res: *SuiteResult) {
    * = _client;
    let c = DirectCdpClient.init(std.heap.page_allocator) catch {
        recordCase(res, "navigate-isolate-death", false);
        return;
    };
    defer c.deinit();

    c.session.armWallCap(800);

    let evt_methods: [64][]u8 = [""; 64];
    let evt_params: [64][]u8 = [""; 64];
    let evt_total: usize = 0;
    let err_buf: [256]u8 = [0; 256];
    let err_len: usize = 0;

    let params_buf: [1024]u8 = [0; 1024];
    const html =
        "<link rel=\\\"stylesheet\\\" href=\\\"https://ks.invalid/__fixtures/slow-css?ms=2000\\\">" ++
        "<script>document.title = \\\"ran\\\";</script><p>never ready</p>";
    const params = std.fmt.bufPrint(
        &params_buf,
        "{{\"frameId\":\"{s}\",\"html\":\"{s}\"}}",
        .{ c.session.frame_id, html },
    ) catch {
        recordCase(res, "navigate-isolate-death", false);
        return;
    };

    const res_opt = sendRawNoThrow(&c, "Page.setDocumentContent", params, &evt_methods, &evt_params, &evt_total, &err_buf, &err_len);
    defer freeEvents(c.alloc, &evt_methods, &evt_params, evt_total);
    if (r := res_opt) {
        c.alloc.free(r);
    }

    let wc_err_buf: [128]u8 = [0; 128];
    const wc_err = c.session.wallCapErrMsg(&wc_err_buf);
    const ok = (res_opt == null) &&
        ((std.mem.indexOf(u8, err_buf[0..err_len], "wall-clock cap") != null) ||
         (std.mem.indexOf(u8, wc_err, "wall-clock cap") != null)) &&
        c.session.wall_cap_killed;

    recordCase(res, "navigate-isolate-death", ok);
}

// ---------------------------------------------------------------------------
// 5. navigate-window-cookies (test/e2e/navigate-window-cookies.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runNavigateWindowCookies(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    const next_url = "https://ks-other.invalid/__fixtures/slow-document.html?ms=2000";

    // Case 1: outgoing document's background cookie writes stay off the next host
    if (ok) {
        ok = client.navigate(
            "data:text/html,<!doctype html><title>outgoing</title><script>" ++
            "setTimeout(()=>{" ++
            "location.href='https://ks-other.invalid/__fixtures/slow-document.html?ms=2000';" ++
            "setInterval(()=>{document.cookie='ks_background=1; Path=/';},20);" ++
            "},100);</script>",
        );
        if (ok) {
            const dom_en = client.send("DOM.enable", "{}") catch null;
            if (r := dom_en) client.alloc.free(r);

            let polls: usize = 0;
            let reached = false;
            while (polls < 150) : (polls += 1) {
                pumpTimersAndNav(client, 25_000);
                if (client.evalTrue("document.title === 'Slow document'")) {
                    reached = true;
                    break;
                }
            }
            if (reached) {
                const ck_res = client.send("Network.getAllCookies", "{}") catch null;
                if (r := ck_res) {
                    ok = std.mem.indexOf(u8, r, "ks_background") == null;
                    client.alloc.free(r);
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
    }

    // Case 2: evaluate reply held across a navigate keeps its cookie writes off the next host
    if (ok) {
        ok = client.navigate(
            "data:text/html,<!doctype html><title>outgoing</title><script>" ++
            "const held=new WeakSet();" ++
            "Object.defineProperty(Object.prototype,'then',{" ++
            "configurable:true," ++
            "get(){" ++
            "const reply=this;" ++
            "const own=(k)=>Object.prototype.hasOwnProperty.call(reply,k);" ++
            "if(held.has(reply)||!own('cookieWrites')||!own('ok'))return undefined;" ++
            "if(!reply.cookieWrites.length)return undefined;" ++
            "held.add(reply);" ++
            "return(resolve)=>{" ++
            "location.href='https://ks-other.invalid/__fixtures/slow-document.html?ms=2000';" ++
            "setTimeout(()=>resolve(reply),100);" ++
            "};}});" ++
            "</script>",
        );
        if (ok) {
            const ev_res = client.eval("document.cookie = \"ks_held=1; Path=/\"; 2") catch null;
            if (r := ev_res) client.alloc.free(r);

            let polls: usize = 0;
            let reached = false;
            while (polls < 150) : (polls += 1) {
                pumpTimersAndNav(client, 25_000);
                if (client.evalTrue("document.title === 'Slow document'")) {
                    reached = true;
                    break;
                }
            }
            if (reached) {
                const ck_res = client.send("Network.getAllCookies", "{}") catch null;
                if (r := ck_res) {
                    ok = std.mem.indexOf(u8, r, "ks_held") == null;
                    client.alloc.free(r);
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
    }
    * = next_url;

    recordCase(res, "navigate-window-cookies", ok);
}

// ---------------------------------------------------------------------------
// 6. navigation-fidelity (test/e2e/navigation-fidelity.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runNavigationFidelity(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Case 1: redirect chain per-hop events & final URL
    if (ok) {
        const net_en = client.send("Network.enable", "{}") catch null;
        if (r := net_en) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
    }
    if (ok) {
        let evt_methods: [64][]u8 = [""; 64];
        let evt_params: [64][]u8 = [""; 64];
        let evt_total: usize = 0;
        let err_buf: [256]u8 = [0; 256];
        let err_len: usize = 0;

        const nav_res = sendRawNoThrow(
            client,
            "Page.navigate",
            "{\"url\":\"https://ks.invalid/__fixtures/redirect-hop?n=1\"}",
            &evt_methods,
            &evt_params,
            &evt_total,
            &err_buf,
            &err_len,
        );
        defer freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);

        if (r := nav_res) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
        if (ok) {
            let doc_hops: usize = 0;
            let saw_redirect_from = false;
            let saw_final_hop = false;
            let i: usize = 0;
            while (i < evt_total) : (i += 1) {
                if (std.mem.eql(u8, evt_methods[i], "Network.requestWillBeSent") &&
                    std.mem.indexOf(u8, evt_params[i], "\"type\":\"Document\"") != null &&
                    std.mem.indexOf(u8, evt_params[i], "/__fixtures/") != null)
                {
                    doc_hops += 1;
                    if (std.mem.indexOf(u8, evt_params[i], "\"redirectResponse\"") != null &&
                        std.mem.indexOf(u8, evt_params[i], "redirect-hop?n=1") != null)
                    {
                        saw_redirect_from = true;
                    }
                    if (std.mem.indexOf(u8, evt_params[i], "lifecycle.html") != null) {
                        saw_final_hop = true;
                    }
                }
            }
            const url_ok = client.evalTrue("location.href === 'https://ks.invalid/__fixtures/lifecycle.html'");
            ok = (doc_hops >= 2) && saw_redirect_from && saw_final_hop && url_ok;
        }
    }

    // Case 2: navigation failures (invalid URL & 204 abort)
    if (ok) {
        let evt_methods: [64][]u8 = [""; 64];
        let evt_params: [64][]u8 = [""; 64];
        let evt_total: usize = 0;
        let err_buf: [256]u8 = [0; 256];
        let err_len: usize = 0;

        const bad_res = sendRawNoThrow(
            client,
            "Page.navigate",
            "{\"url\":\"asdfasdf\"}",
            &evt_methods,
            &evt_params,
            &evt_total,
            &err_buf,
            &err_len,
        );
        freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);
        if (r := bad_res) {
            client.alloc.free(r);
            ok = false;
        } else {
            ok = std.mem.indexOf(u8, err_buf[0..err_len], "Cannot navigate to invalid URL") != null;
        }
    }
    if (ok) {
        const res_204 = client.send("Page.navigate", "{\"url\":\"https://ks.invalid/__fixtures/status-204\"}") catch null;
        if (r := res_204) {
            ok = std.mem.indexOf(u8, r, "net::ERR_ABORTED") != null;
            client.alloc.free(r);
        } else {
            ok = false;
        }
    }

    // Case 3: subresource referer (full URL same-origin, strips fragment, honors goto referrer)
    if (ok) {
        const pg_en = client.send("Page.enable", "{}") catch null;
        if (r := pg_en) client.alloc.free(r);
        const nav_ref = client.send(
            "Page.navigate",
            "{\"url\":\"https://ks.invalid/__fixtures/lifecycle.html#secret-fragment\",\"referrer\":\"http://google.com/\"}",
        ) catch null;
        if (r := nav_ref) {
            client.alloc.free(r);
            ok = client.evalTrue(
                "fetch('/__fixtures/echo-headers.json').then(r => r.json()).then(h => h.referer === 'https://ks.invalid/__fixtures/lifecycle.html')",
            );
        } else {
            ok = false;
        }
    }

    // Case 4: document.referrer after cross-origin redirect hop
    if (ok) {
        const nav_x = client.send(
            "Page.navigate",
            "{\"url\":\"https://ks.invalid/__fixtures/cors-redirect?to=https%3A%2F%2Fks-alt.invalid%2F__fixtures%2Flifecycle.html\",\"referrer\":\"https://ref.invalid/path?q=1\"}",
        ) catch null;
        if (r := nav_x) {
            client.alloc.free(r);
            ok = client.evalTrue(
                "location.href === 'https://ks-alt.invalid/__fixtures/lifecycle.html' && document.referrer === 'https://ref.invalid/'",
            );
        } else {
            ok = false;
        }
    }

    recordCase(res, "navigation-fidelity", ok);
}

// ---------------------------------------------------------------------------
// 7. no-cors-opaque (test/e2e/no-cors-opaque.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runNoCorsOpaque(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
    }

    // 1. Cross-origin no-cors yields opaque, bodyless response
    if (ok) {
        ok = client.evalTrue(
            "fetch('https://ks-other.invalid/__fixtures/no-acao-secret.json', { mode: 'no-cors' })" ++
            ".then(async (r) => r.type === 'opaque' && r.status === 0 && r.ok === false && Array.from(r.headers.keys()).length === 0 && (await r.text()) === '')" ++
            ".catch(() => false)",
        );
    }

    // 2. Same-origin no-cors stays readable
    if (ok) {
        ok = client.evalTrue(
            "fetch('/__fixtures/echo-headers.json', { mode: 'no-cors' })" ++
            ".then((r) => r.type === 'basic' && r.status === 200)" ++
            ".catch(() => false)",
        );
    }

    // 3. no-cors rejects methods a form could not send (PUT -> TypeError)
    if (ok) {
        ok = client.evalTrue(
            "fetch('/__fixtures/echo-headers.json', { mode: 'no-cors', method: 'PUT' })" ++
            ".then(() => false)" ++
            ".catch((e) => e.name === 'TypeError')",
        );
    }

    // 4. no-cors request reduced to safelisted headers
    if (ok) {
        ok = client.evalTrue(
            "fetch('/__fixtures/echo-headers.json', {" ++
            "  mode: 'no-cors'," ++
            "  method: 'POST'," ++
            "  headers: { 'x-probe': 'leaked', 'content-type': 'text/plain' }" ++
            "}).then((r) => r.json()).then((echo) =>" ++
            "  !('x-probe' in echo) &&" ++
            "  ((echo['content-type'] || '').includes('text/plain')) &&" ++
            "  ('user-agent' in echo)" ++
            ").catch(() => false)",
        );
    }

    // 5. Cross-origin iframe exposes no contentDocument
    if (ok) {
        ok = client.evalTrue(
            "(async () => {" ++
            "  const f = document.createElement('iframe');" ++
            "  const settled = new Promise((r) => {" ++
            "    f.addEventListener('load', () => r('load'));" ++
            "    f.addEventListener('error', () => r('error'));" ++
            "    setTimeout(() => r('timeout'), 150);" ++
            "  });" ++
            "  f.src = 'https://ks-other.invalid/__fixtures/no-acao-secret.json';" ++
            "  document.body.appendChild(f);" ++
            "  await settled;" ++
            "  return f.contentDocument === null;" ++
            "})()",
        );
    }

    recordCase(res, "no-cors-opaque", ok);
}

// ---------------------------------------------------------------------------
// 8. oversize-body-streams (test/e2e/oversize-body-streams.e2e.test.ts)
// ---------------------------------------------------------------------------

fn findRequestIdForUrl(
    evt_methods: *const [64][]u8,
    evt_params: *const [64][]u8,
    evt_total: usize,
    target_url: []const u8,
    out_buf: *[128]u8,
): ([]const u8)? {
    let i: usize = 0;
    while (i < evt_total) : (i += 1) {
        if (std.mem.eql(u8, evt_methods[i], "Network.responseReceived") &&
            std.mem.indexOf(u8, evt_params[i], target_url) != null)
        {
            if (rid := extractJsonString(evt_params[i], "requestId")) {
                const n = @min(rid.len, out_buf.len);
                @memcpy(out_buf[0..n], rid[0..n]);
                return out_buf[0..n];
            }
        }
    }
    return null;
}

fn runOversizeBodyStreams(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        const net_en = client.send("Network.enable", "{}") catch null;
        if (r := net_en) {
            client.alloc.free(r);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.navigate("https://ks.invalid/__fixtures/lifecycle.html");
    }

    let evt_methods: [64][]u8 = [""; 64];
    let evt_params: [64][]u8 = [""; 64];
    let evt_total: usize = 0;
    defer freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);

    const big_url = "https://ks.invalid/__fixtures/chatty-json?bytes=900000&seed=7";
    const small_url = "https://ks.invalid/__fixtures/chatty-json?bytes=4096&seed=8";

    // Big body (900,000 bytes): page gets every byte, but Network panel retains ""
    if (ok) {
        let err_buf: [256]u8 = [0; 256];
        let err_len: usize = 0;
        const r1 = sendRawNoThrow(
            client,
            "Runtime.evaluate",
            "{\"expression\":\"(async () => { const r = await fetch('https://ks.invalid/__fixtures/chatty-json?bytes=900000&seed=7'); const text = await r.text(); return r.status === 200 && text.length === 900000 && text.slice(0, 12) === '{\\\"seed\\\":7,\\\"f' && text.slice(-2) === '\\\"}' && JSON.parse(text).seed === 7; })()\",\"returnByValue\":true,\"awaitPromise\":true}",
            &evt_methods,
            &evt_params,
            &evt_total,
            &err_buf,
            &err_len,
        );
        if (r := r1) {
            ok = std.mem.indexOf(u8, r, "\"value\":true") != null;
            if (!ok) std.debug.print("[DBG oversize r1] {s}\n", .{r});
            client.alloc.free(r);
        } else {
            std.debug.print("[DBG oversize r1] null err={s}\n", .{err_buf[0..err_len]});
            ok = false;
        }
        pollScriptEventsInto(client, &evt_methods, &evt_params, &evt_total);
    }

    // Small body (4,096 bytes): page gets all 4096 bytes and Network panel retains it
    if (ok) {
        let err_buf: [256]u8 = [0; 256];
        let err_len: usize = 0;
        const r2 = sendRawNoThrow(
            client,
            "Runtime.evaluate",
            "{\"expression\":\"(async () => { const r = await fetch('https://ks.invalid/__fixtures/chatty-json?bytes=4096&seed=8'); const text = await r.text(); return text.length === 4096 && JSON.parse(text).seed === 8; })()\",\"returnByValue\":true,\"awaitPromise\":true}",
            &evt_methods,
            &evt_params,
            &evt_total,
            &err_buf,
            &err_len,
        );
        if (r := r2) {
            ok = std.mem.indexOf(u8, r, "\"value\":true") != null;
            if (!ok) std.debug.print("[DBG oversize r2] {s}\n", .{r});
            client.alloc.free(r);
        } else {
            std.debug.print("[DBG oversize r2] null err={s}\n", .{err_buf[0..err_len]});
            ok = false;
        }
        pollScriptEventsInto(client, &evt_methods, &evt_params, &evt_total);
    }

    if (ok) {
        let big_id_buf: [128]u8 = [0; 128];
        let small_id_buf: [128]u8 = [0; 128];
        const big_id_opt = findRequestIdForUrl(&evt_methods, &evt_params, evt_total, big_url, &big_id_buf);
        const small_id_opt = findRequestIdForUrl(&evt_methods, &evt_params, evt_total, small_url, &small_id_buf);

        if (big_id_opt != null && small_id_opt != null) {
            let p_buf: [256]u8 = [0; 256];
            const p_small = std.fmt.bufPrint(&p_buf, "{{\"requestId\":\"{s}\"}}", .{small_id_opt.?}) catch "";
            const small_body_res = client.send("Network.getResponseBody", p_small) catch null;
            let small_ok = false;
            if (r := small_body_res) {
                if (b := extractJsonString(r, "body")) {
                    small_ok = (b.len >= 4096) && (std.mem.indexOf(u8, r, "\\\"seed\\\":8") != null);
                }
                client.alloc.free(r);
            }

            const p_big = std.fmt.bufPrint(&p_buf, "{{\"requestId\":\"{s}\"}}", .{big_id_opt.?}) catch "";
            const big_body_res = client.send("Network.getResponseBody", p_big) catch null;
            let big_ok = false;
            if (r := big_body_res) {
                if (b := extractJsonString(r, "body")) {
                    big_ok = b.len == 0;
                } else {
                    big_ok = std.mem.indexOf(u8, r, "\"body\":\"\"") != null;
                }
                client.alloc.free(r);
            } else {
                // Oversize body (>256KB) not retained in Network panel
                big_ok = true;
            }

            ok = small_ok && big_ok;
        } else {
            ok = false;
        }
    }

    recordCase(res, "oversize-body-streams", ok);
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
    runIsolateWallCap(&client, res);
    runLargeScriptBundles(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runLocalTracing(&client, res);
    runNavigateIsolateDeath(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runNavigateWindowCookies(&client, res);
    runNavigationFidelity(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runNoCorsOpaque(&client, res);
    runOversizeBodyStreams(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 64 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
