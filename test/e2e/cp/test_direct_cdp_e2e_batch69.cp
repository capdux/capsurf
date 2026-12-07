// test/e2e/cp/test_direct_cdp_e2e_batch69.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 69 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 demo E2E suites:
//   1. defer-shim-nested-modinit-demo (test/e2e/demo/defer-shim-nested-modinit-demo.e2e.test.ts)
//   2. devtools-elements-live-update-demo (test/e2e/demo/devtools-elements-live-update-demo.e2e.test.ts)
//   3. dom-mutate2-demo (test/e2e/demo/dom-mutate2-demo.e2e.test.ts)
//   4. entity-parse-demo (test/e2e/demo/entity-parse-demo.e2e.test.ts)
//   5. event-listener-fixes-demo (test/e2e/demo/event-listener-fixes-demo.e2e.test.ts)
//   6. external-scripts-demo (test/e2e/demo/external-scripts-demo.e2e.test.ts)
//   7. font-face-demo (test/e2e/demo/font-face-demo.e2e.test.ts)
//   8. forms-file-input-demo (test/e2e/demo/forms-file-input-demo.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS, extractJsonInt } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";
import { drainDomMutationEvents, ByteSlice } from "../../../src/cdp/dom.cp";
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

    let con_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    const con_cnt = client.session.pollConsoleEvents(&con_evts);
    collectEvents(client, &con_evts, con_cnt, evt_methods, evt_params, evt_total);

    if (client.session.dom_document_sent) {
        let dom_msgs = std.ArrayListUnmanaged(ByteSlice).empty;
        defer {
            let mi: usize = 0;
            while (mi < dom_msgs.items.len) : (mi += 1) {
                std.heap.c_allocator.free(dom_msgs.items[mi]);
            }
            dom_msgs.deinit(std.heap.c_allocator);
        }
        drainDomMutationEvents(client.session, &dom_msgs);
        let mi: usize = 0;
        while (mi < dom_msgs.items.len) : (mi += 1) {
            const msg = dom_msgs.items[mi];
            if (evt_total.* < 128) {
                if (m_start := std.mem.indexOf(u8, msg, "\"method\":\"")) {
                    const m_rest = msg[m_start + 10 ..];
                    if (m_end := std.mem.indexOfScalar(u8, m_rest, '"')) {
                        const method_s = m_rest[0..m_end];
                        let params_s: []const u8 = "{}";
                        if (p_start := std.mem.indexOf(u8, msg, "\"params\":")) {
                            if (msg.len > p_start + 9 && msg[msg.len - 1] == '}') {
                                params_s = msg[p_start + 9 .. msg.len - 1];
                            }
                        }
                        evt_methods[evt_total.*] = client.alloc.dupe(u8, method_s) catch "";
                        evt_params[evt_total.*] = client.alloc.dupe(u8, params_s) catch "";
                        evt_total.* += 1;
                    }
                }
            }
        }
    }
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

fn resetEvents(
    alloc: std.mem.Allocator,
    evt_methods: *[128][]u8,
    evt_params: *[128][]u8,
    evt_total: *usize,
) {
    freeEvents(alloc, evt_methods, evt_params, evt_total.*);
    evt_total.* = 0;
}

fn pumpTimersAndNav(
    client: *DirectCdpClient,
    sleep_us: u32,
    evt_methods: *[128][]u8,
    evt_params: *[128][]u8,
    evt_total: *usize,
) {
    * = usleep(sleep_us);
    client.session.pumpTimers();
    client.session.ctx.drainJobs();
    drainScriptEvents(client, evt_methods, evt_params, evt_total);
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
    collectEvents(client, &nav_evts, nav_evt_cnt, evt_methods, evt_params, evt_total);
    drainScriptEvents(client, evt_methods, evt_params, evt_total);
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

fn hasEvent(
    evt_methods: *[128][]u8,
    evt_params: *[128][]u8,
    evt_total: usize,
    method: []const u8,
    needle: []const u8,
): bool {
    let i: usize = 0;
    while (i < evt_total) : (i += 1) {
        if (std.mem.eql(u8, evt_methods[i], method)) {
            if (needle.len == 0 || std.mem.indexOf(u8, evt_params[i], needle) != null) {
                return true;
            }
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// 1. defer-shim-nested-modinit-demo (test/e2e/demo/defer-shim-nested-modinit-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runDeferShimNestedModinitDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let evt_methods: [128][]u8 = [""; 128];
    let evt_params: [128][]u8 = [""; 128];
    let evt_total: usize = 0;
    defer freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);

    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/nested-modinit.html");
    }
    if (ok) {
        let settled = false;
        let round: usize = 0;
        while (round < 150) : (round += 1) {
            pumpTimersAndNav(client, 20000, &evt_methods, &evt_params, &evt_total);
            if (client.evalTrue("(() => { const p = window.__probe; return Boolean(p && (p.error != null || (p.postAsync && p.postAsync.subtleDigest))); })()")) {
                settled = true;
                break;
            }
        }
        ok = settled;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const probe = window.__probe;\n" ++
            "  if (!probe || probe.error != null) return false;\n" ++
            "  const keys = ['setTimeout', 'fetch', 'getRandomValues', 'subtleDigest'];\n" ++
            "  for (const k of keys) {\n" ++
            "    if (!String((probe.initSync && probe.initSync[k]) ?? '').startsWith('ok')) return false;\n" ++
            "    if (!String((probe.postSync && probe.postSync[k]) ?? '').startsWith('ok')) return false;\n" ++
            "  }\n" ++
            "  if (!probe.initAsync || probe.initAsync.setTimeout !== 'fired') return false;\n" ++
            "  if (!String(probe.initAsync.fetch ?? '').startsWith('status=')) return false;\n" ++
            "  if (probe.initAsync.subtleDigest !== 'ok(bytes=32)') return false;\n" ++
            "  if (!probe.postAsync || probe.postAsync.setTimeout !== 'fired') return false;\n" ++
            "  if (!String(probe.postAsync.fetch ?? '').startsWith('status=')) return false;\n" ++
            "  if (probe.postAsync.subtleDigest !== 'ok(bytes=32)') return false;\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    recordCase(res, "defer-shim-nested-modinit-demo", ok);
}

// ---------------------------------------------------------------------------
// 2. devtools-elements-live-update-demo (test/e2e/demo/devtools-elements-live-update-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runDevtoolsElementsLiveUpdateDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let evt_methods: [128][]u8 = [""; 128];
    let evt_params: [128][]u8 = [""; 128];
    let evt_total: usize = 0;
    defer freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);

    let ok = client.setViewport(1280, 720);
    if (ok) {
        const r1 = sendWithEvents(client, "Page.enable", "{}", &evt_methods, &evt_params, &evt_total) catch {
            ok = false;
            return;
        };
        client.alloc.free(r1);
        const r2 = sendWithEvents(client, "Runtime.enable", "{}", &evt_methods, &evt_params, &evt_total) catch {
            ok = false;
            return;
        };
        client.alloc.free(r2);
        const r3 = sendWithEvents(client, "DOM.enable", "{}", &evt_methods, &evt_params, &evt_total) catch {
            ok = false;
            return;
        };
        client.alloc.free(r3);
    }
    if (ok) {
        const boot_doc = sendWithEvents(client, "DOM.getDocument", "{}", &evt_methods, &evt_params, &evt_total) catch {
            recordCase(res, "devtools-elements-live-update-demo", false);
            return;
        };
        defer client.alloc.free(boot_doc);
        ok = std.mem.indexOf(u8, boot_doc, "\"nodeType\":9") != null;
    }
    if (ok) {
        ok = navigateWithEvents(client, "http://127.0.0.1:8787/__fixtures/events.html", &evt_methods, &evt_params, &evt_total);
    }
    if (ok) {
        const doc = sendWithEvents(client, "DOM.getDocument", "{}", &evt_methods, &evt_params, &evt_total) catch {
            recordCase(res, "devtools-elements-live-update-demo", false);
            return;
        };
        defer client.alloc.free(doc);
        ok = extractJsonInt(doc, "nodeId") != null;
    }
    if (ok) {
        resetEvents(client.alloc, &evt_methods, &evt_params, &evt_total);
        ok = client.evalTrue(
            "(() => {\n" ++
            "  setTimeout(() => {\n" ++
            "    const s = document.createElement('span');\n" ++
            "    s.id = 'late';\n" ++
            "    s.textContent = 'late-insert';\n" ++
            "    document.body.appendChild(s);\n" ++
            "    document.getElementById('hdr').setAttribute('data-late', '1');\n" ++
            "    console.log('late-tick');\n" ++
            "  }, 100);\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        let timer_ok = false;
        let round: usize = 0;
        while (round < 100) : (round += 1) {
            pumpTimersAndNav(client, 20000, &evt_methods, &evt_params, &evt_total);
            if (hasEvent(&evt_methods, &evt_params, evt_total, "DOM.childNodeInserted", "\"nodeName\":\"SPAN\"") &&
                hasEvent(&evt_methods, &evt_params, evt_total, "DOM.attributeModified", "\"name\":\"data-late\"") &&
                hasEvent(&evt_methods, &evt_params, evt_total, "Runtime.consoleAPICalled", ""))
            {
                timer_ok = true;
                break;
            }
        }
        ok = timer_ok;
    }
    if (ok) {
        resetEvents(client.alloc, &evt_methods, &evt_params, &evt_total);
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const ws = new WebSocket('ws://' + location.host + '/__fixtures/ws-echo');\n" ++
            "  ws.onopen = () => setTimeout(() => ws.send('invite-link-payload'), 300);\n" ++
            "  ws.onmessage = (e) => {\n" ++
            "    const a = document.createElement('a');\n" ++
            "    a.id = 'invite';\n" ++
            "    a.href = 'https://example.com/room/42';\n" ++
            "    a.textContent = String(e.data);\n" ++
            "    document.body.appendChild(a);\n" ++
            "    ws.close();\n" ++
            "  };\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        let ws_ok = false;
        let round: usize = 0;
        while (round < 150) : (round += 1) {
            pumpTimersAndNav(client, 20000, &evt_methods, &evt_params, &evt_total);
            if (hasEvent(&evt_methods, &evt_params, evt_total, "DOM.childNodeInserted", "\"nodeName\":\"A\"")) {
                ws_ok = true;
                break;
            }
        }
        ok = ws_ok;
    }
    if (ok) {
        resetEvents(client.alloc, &evt_methods, &evt_params, &evt_total);
        const eval_res = sendWithEvents(
            client,
            "Runtime.evaluate",
            "{\"expression\":\"document.getElementById(\\\"hdr\\\").setAttribute(\\\"data-sync\\\", \\\"1\\\")\",\"returnByValue\":true}",
            &evt_methods,
            &evt_params,
            &evt_total,
        ) catch {
            ok = false;
            return;
        };
        client.alloc.free(eval_res);
        drainScriptEvents(client, &evt_methods, &evt_params, &evt_total);
        ok = hasEvent(&evt_methods, &evt_params, evt_total, "DOM.attributeModified", "\"name\":\"data-sync\"");
    }
    if (ok) {
        // Part 2: devtools page mode matches author rules after navigate
        const css_en = sendWithEvents(client, "CSS.enable", "{}", &evt_methods, &evt_params, &evt_total) catch {
            ok = false;
            return;
        };
        client.alloc.free(css_en);
        ok = navigateWithEvents(
            client,
            "data:text/html,%3Cstyle%3Ep.x%7Bcolor%3Ared%7D%3C%2Fstyle%3E%3Cp%20class%3Dx%3Ehi%3C%2Fp%3E",
            &evt_methods,
            &evt_params,
            &evt_total,
        );
        if (ok) {
            const doc2 = sendWithEvents(client, "DOM.getDocument", "{}", &evt_methods, &evt_params, &evt_total) catch {
                recordCase(res, "devtools-elements-live-update-demo", false);
                return;
            };
            defer client.alloc.free(doc2);
            if (root_id := extractJsonInt(doc2, "nodeId")) {
                let qbuf: [128]u8 = undefined;
                const qparams = std.fmt.bufPrint(&qbuf, "{{\"nodeId\":{d},\"selector\":\"p.x\"}}", .{root_id}) catch "";
                const qres = sendWithEvents(client, "DOM.querySelector", qparams, &evt_methods, &evt_params, &evt_total) catch {
                    recordCase(res, "devtools-elements-live-update-demo", false);
                    return;
                };
                defer client.alloc.free(qres);
                if (nid := extractJsonInt(qres, "nodeId")) {
                    let mbuf: [128]u8 = undefined;
                    const mparams = std.fmt.bufPrint(&mbuf, "{{\"nodeId\":{d}}}", .{nid}) catch "";
                    const mres = sendWithEvents(client, "CSS.getMatchedStylesForNode", mparams, &evt_methods, &evt_params, &evt_total) catch {
                        recordCase(res, "devtools-elements-live-update-demo", false);
                        return;
                    };
                    defer client.alloc.free(mres);
                    ok = std.mem.indexOf(u8, mres, "\"origin\":\"regular\"") != null &&
                        std.mem.indexOf(u8, mres, "\"text\":\"p.x\"") != null;
                } else {
                    ok = false;
                }
            } else {
                ok = false;
            }
        }
    }
    recordCase(res, "devtools-elements-live-update-demo", ok);
}

// ---------------------------------------------------------------------------
// 3. dom-mutate2-demo (test/e2e/demo/dom-mutate2-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runDomMutate2Demo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/events.html");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const ul = document.createElement('ul');\n" ++
            "  ul.id = 'list-1';\n" ++
            "  document.body.appendChild(ul);\n" ++
            "  for (let i = 0; i < 3; i++) {\n" ++
            "    const li = document.createElement('li');\n" ++
            "    li.textContent = 'item ' + i;\n" ++
            "    ul.appendChild(li);\n" ++
            "  }\n" ++
            "  const test1 = document.querySelector('#list-1').outerHTML;\n" ++
            "  if (!(test1.includes('item 0') && test1.includes('item 2') && test1.includes('id=\"list-1\"'))) return false;\n" ++
            "  const newLi = document.createElement('li');\n" ++
            "  newLi.textContent = 'item -1';\n" ++
            "  newLi.className = 'first';\n" ++
            "  ul.insertBefore(newLi, ul.firstChild);\n" ++
            "  const test2 = ul.outerHTML;\n" ++
            "  if (!(test2.indexOf('item -1') >= 0 && test2.indexOf('item -1') < test2.indexOf('item 0'))) return false;\n" ++
            "  const items = Array.from(ul.children);\n" ++
            "  const target = items.find((el) => el.textContent === 'item 1');\n" ++
            "  if (!target) return false;\n" ++
            "  ul.removeChild(target);\n" ++
            "  const rem3 = Array.from(ul.children).map((c) => c.textContent);\n" ++
            "  if (!(rem3.length === 3 && !rem3.includes('item 1'))) return false;\n" ++
            "  const old = Array.from(ul.children).find((c) => c.textContent === 'item 2');\n" ++
            "  if (!old) return false;\n" ++
            "  const fresh = document.createElement('li');\n" ++
            "  fresh.textContent = 'item 99';\n" ++
            "  fresh.setAttribute('data-replaced', 'yes');\n" ++
            "  ul.replaceChild(fresh, old);\n" ++
            "  const rem4 = Array.from(ul.children).map((c) => c.textContent);\n" ++
            "  if (!(rem4.includes('item 99') && !rem4.includes('item 2') && !!ul.querySelector('[data-replaced=\"yes\"]'))) return false;\n" ++
            "  const first = ul.firstChild;\n" ++
            "  if (!first) return false;\n" ++
            "  const before = ul.children.length;\n" ++
            "  first.remove();\n" ++
            "  return ul.children.length === before - 1;\n" ++
            "})()",
        );
    }
    recordCase(res, "dom-mutate2-demo", ok);
}

// ---------------------------------------------------------------------------
// 4. entity-parse-demo (test/e2e/demo/entity-parse-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runEntityParseDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/entity-parse.html");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const out = {};\n" ++
            "  for (const id of ['test1', 'test2', 'test3', 'test4']) {\n" ++
            "    const el = document.getElementById(id);\n" ++
            "    if (!el) { out[id] = null; continue; }\n" ++
            "    out[id] = { text: el.textContent, childCount: el.childNodes.length, innerHTML: el.innerHTML };\n" ++
            "  }\n" ++
            "  return out.test1 !== null &&\n" ++
            "    out.test1.text === 'before<STORAGE_ACCOUNT_NAME>after' &&\n" ++
            "    out.test1.childCount === 1 &&\n" ++
            "    out.test1.innerHTML === 'before&lt;STORAGE_ACCOUNT_NAME&gt;after' &&\n" ++
            "    out.test2 !== null &&\n" ++
            "    out.test2.text === 'a<foo>b' &&\n" ++
            "    out.test2.childCount === 1 &&\n" ++
            "    out.test3 !== null &&\n" ++
            "    out.test3.text === 'plain' &&\n" ++
            "    out.test3.childCount === 1 &&\n" ++
            "    out.test4 !== null &&\n" ++
            "    out.test4.text === '<X>' &&\n" ++
            "    out.test4.childCount === 1;\n" ++
            "})()",
        );
    }
    recordCase(res, "entity-parse-demo", ok);
}

// ---------------------------------------------------------------------------
// 5. event-listener-fixes-demo (test/e2e/demo/event-listener-fixes-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runEventListenerFixesDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/lifecycle.html");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  let supportsAdd = false;\n" ++
            "  let supportsRemove = false;\n" ++
            "  const addOpts = { get capture() { supportsAdd = true; return false; } };\n" ++
            "  const removeOpts = { get capture() { supportsRemove = true; return false; } };\n" ++
            "  document.addEventListener('test_event', null, addOpts);\n" ++
            "  document.removeEventListener('test_event', null, removeOpts);\n" ++
            "  if (!supportsAdd || !supportsRemove) return false;\n" ++
            "  const target = document.createElement('div');\n" ++
            "  let calls = 0;\n" ++
            "  target.addEventListener('foo', { get handleEvent() { calls++; return function () {}; } });\n" ++
            "  target.dispatchEvent(new Event('foo'));\n" ++
            "  target.dispatchEvent(new Event('foo'));\n" ++
            "  if (calls !== 2) return false;\n" ++
            "  const target2 = document.createElement('div');\n" ++
            "  let fnCalls = 0;\n" ++
            "  let badCalls = 0;\n" ++
            "  const listener = function () { fnCalls++; };\n" ++
            "  listener.handleEvent = function () { badCalls++; };\n" ++
            "  target2.addEventListener('foo', listener);\n" ++
            "  target2.dispatchEvent(new Event('foo'));\n" ++
            "  if (fnCalls !== 1 || badCalls !== 0) return false;\n" ++
            "  const hasOwn = Object.prototype.hasOwnProperty.call(window, 'event');\n" ++
            "  return hasOwn === true && window.event === undefined;\n" ++
            "})()",
        );
    }
    recordCase(res, "event-listener-fixes-demo", ok);
}

// ---------------------------------------------------------------------------
// 6. external-scripts-demo (test/e2e/demo/external-scripts-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn countExternalScriptLogs(evt_methods: *[128][]u8, evt_params: *[128][]u8, evt_total: usize): usize {
    let cnt: usize = 0;
    let i: usize = 0;
    while (i < evt_total) : (i += 1) {
        if (std.mem.eql(u8, evt_methods[i], "Runtime.consoleAPICalled")) {
            if (std.mem.indexOf(u8, evt_params[i], "[regular.js]") != null ||
                std.mem.indexOf(u8, evt_params[i], "[defer.js]") != null ||
                std.mem.indexOf(u8, evt_params[i], "[async.js]") != null)
            {
                cnt += 1;
            }
        }
    }
    return cnt;
}

fn runExternalScriptsDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let evt_methods: [128][]u8 = [""; 128];
    let evt_params: [128][]u8 = [""; 128];
    let evt_total: usize = 0;
    defer freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);

    let ok = client.setViewport(1280, 720);
    if (ok) {
        const r = sendWithEvents(client, "Runtime.enable", "{}", &evt_methods, &evt_params, &evt_total) catch {
            ok = false;
            return;
        };
        client.alloc.free(r);
    }
    if (ok) {
        ok = navigateWithEvents(client, "http://127.0.0.1:8787/__fixtures/external-scripts.html", &evt_methods, &evt_params, &evt_total);
    }
    if (ok) {
        let ready = false;
        let round: usize = 0;
        while (round < 150) : (round += 1) {
            pumpTimersAndNav(client, 20000, &evt_methods, &evt_params, &evt_total);
            if (client.evalTrue("Boolean(globalThis.__ks_order && globalThis.__ks_order.length === 5)") &&
                countExternalScriptLogs(&evt_methods, &evt_params, evt_total) >= 3)
            {
                ready = true;
                break;
            }
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "JSON.stringify(globalThis.__ks_order) === JSON.stringify(['inline-1', 'regular', 'inline-2', 'defer', 'async'])",
        ) && countExternalScriptLogs(&evt_methods, &evt_params, evt_total) == 3;
    }
    recordCase(res, "external-scripts-demo", ok);
}

// ---------------------------------------------------------------------------
// 7. font-face-demo (test/e2e/demo/font-face-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFontFaceDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let evt_methods: [128][]u8 = [""; 128];
    let evt_params: [128][]u8 = [""; 128];
    let evt_total: usize = 0;
    defer freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);

    let ok = client.setViewport(1280, 720);
    if (ok) {
        const r1 = sendWithEvents(client, "Network.enable", "{}", &evt_methods, &evt_params, &evt_total) catch {
            ok = false;
            return;
        };
        client.alloc.free(r1);
        const r2 = sendWithEvents(client, "Page.enable", "{}", &evt_methods, &evt_params, &evt_total) catch {
            ok = false;
            return;
        };
        client.alloc.free(r2);
    }
    if (ok) {
        ok = navigateWithEvents(client, "http://127.0.0.1:8787/__fixtures/font-face.html", &evt_methods, &evt_params, &evt_total);
    }
    if (ok) {
        let got_font = false;
        let round: usize = 0;
        while (round < 150) : (round += 1) {
            pumpTimersAndNav(client, 20000, &evt_methods, &evt_params, &evt_total);
            if (hasEvent(&evt_methods, &evt_params, evt_total, "Network.responseReceived", "bungee.woff2")) {
                got_font = true;
                break;
            }
        }
        ok = got_font;
    }
    if (ok) {
        ok = client.evalTrue("(async () => { await document.fonts.ready; return true; })()");
    }
    if (ok) {
        const has_will_send = hasEvent(&evt_methods, &evt_params, evt_total, "Network.requestWillBeSent", "bungee.woff2") &&
            hasEvent(&evt_methods, &evt_params, evt_total, "Network.requestWillBeSent", "\"type\":\"Font\"");
        const has_resp = hasEvent(&evt_methods, &evt_params, evt_total, "Network.responseReceived", "bungee.woff2") &&
            hasEvent(&evt_methods, &evt_params, evt_total, "Network.responseReceived", "\"status\":200");
        const metrics_ok = client.evalTrue(
            "(() => {\n" ++
            "  const t = document.getElementById('target');\n" ++
            "  const c = document.getElementById('control');\n" ++
            "  const tr = t.getBoundingClientRect();\n" ++
            "  const cr = c.getBoundingClientRect();\n" ++
            "  return tr.width > 0 && cr.width > 0 && Math.abs(tr.width - cr.width) >= 30;\n" ++
            "})()",
        );
        ok = has_will_send && has_resp && metrics_ok;
    }
    recordCase(res, "font-face-demo", ok);
}

// ---------------------------------------------------------------------------
// 8. forms-file-input-demo (test/e2e/demo/forms-file-input-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFormsFileInputDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let evt_methods: [128][]u8 = [""; 128];
    let evt_params: [128][]u8 = [""; 128];
    let evt_total: usize = 0;
    defer freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);

    let ok = client.setViewport(1280, 720);
    // Part 1: forms-file-input-idl
    if (ok) {
        ok = client.navigate(
            "data:text/html,%3C!doctype%20html%3E%3Cbody%3E%3Cinput%20id%3D%22f%22%20type%3D%22file%22%3E%3Cinput%20id%3D%22t%22%20type%3D%22text%22%3E%3C%2Fbody%3E",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const f = document.getElementById('f');\n" ++
            "  const t = document.getElementById('t');\n" ++
            "  if (!f.files || typeof f.files.item !== 'function') return false;\n" ++
            "  if (f.files.length !== 0) return false;\n" ++
            "  if (f.files !== f.files) return false;\n" ++
            "  if (t.files !== null) return false;\n" ++
            "  if (f.value !== '') return false;\n" ++
            "  const dt = new window.DataTransfer();\n" ++
            "  dt.items.add(new File(['hello world'], 'a.txt', { type: 'text/plain' }));\n" ++
            "  dt.items.add(new File(['binary'], 'b.bin'));\n" ++
            "  if (dt.files.length !== 2) return false;\n" ++
            "  if (!dt.types.includes('Files')) return false;\n" ++
            "  f.files = dt.files;\n" ++
            "  if (f.files.length !== 2) return false;\n" ++
            "  if (f.files[0].name !== 'a.txt') return false;\n" ++
            "  if (f.files.item(1).name !== 'b.bin') return false;\n" ++
            "  if ([...f.files].length !== 2) return false;\n" ++
            "  if (f.value !== 'C:\\\\fakepath\\\\a.txt') return false;\n" ++
            "  if (!(f.files[0] instanceof File)) return false;\n" ++
            "  const form = document.createElement('form');\n" ++
            "  form.appendChild(f);\n" ++
            "  f.setAttribute('name', 'upload');\n" ++
            "  const fd = new FormData(form);\n" ++
            "  const got = fd.getAll('upload');\n" ++
            "  if (got.length !== 2 || got[0].name !== 'a.txt') return false;\n" ++
            "  f.value = '';\n" ++
            "  if (f.files.length !== 0) return false;\n" ++
            "  dt.setData('text/plain', 'clip');\n" ++
            "  return dt.getData('text') === 'clip';\n" ++
            "})()",
        );
    }

    // Part 2: forms-file-input-multipart-post
    if (ok) {
        ok = client.navigate(
            "http://127.0.0.1:8787/__fixtures/policy-doc.html?body=" ++
            "%3Cform%20id%3D%22fm%22%20method%3D%22post%22%20enctype%3D%22multipart%2Fform-data%22%20action%3D%22http%3A%2F%2F127.0.0.1%3A8787%2F__fixtures%2Fform-echo%22%3E" ++
            "%3Cinput%20type%3D%22file%22%20name%3D%22doc%22%3E" ++
            "%3Cinput%20type%3D%22text%22%20name%3D%22note%22%20value%3D%22hi%22%3E" ++
            "%3Cinput%20id%3D%22s%22%20type%3D%22submit%22%3E" ++
            "%3C%2Fform%3E",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const dt = new DataTransfer();\n" ++
            "  dt.items.add(new File(['file-content-123'], 'report.txt', { type: 'text/plain' }));\n" ++
            "  document.querySelector('input[type=file]').files = dt.files;\n" ++
            "  document.getElementById('s').click();\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        let nav_done = false;
        let round: usize = 0;
        while (round < 100) : (round += 1) {
            pumpTimersAndNav(client, 20000, &evt_methods, &evt_params, &evt_total);
            if (client.evalTrue("Boolean(document.getElementById('method') && document.getElementById('body'))")) {
                nav_done = true;
                break;
            }
        }
        ok = nav_done;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const m = document.getElementById('method')?.textContent;\n" ++
            "  const c = document.getElementById('ctype')?.textContent || '';\n" ++
            "  const b = document.getElementById('body')?.textContent || '';\n" ++
            "  return m === 'POST' &&\n" ++
            "    c.includes('multipart/form-data; boundary=') &&\n" ++
            "    b.includes('name=\"doc\"; filename=\"report.txt\"') &&\n" ++
            "    b.includes('Content-Type: text/plain') &&\n" ++
            "    b.includes('file-content-123') &&\n" ++
            "    b.includes('name=\"note\"') &&\n" ++
            "    b.includes('hi');\n" ++
            "})()",
        );
    }
    recordCase(res, "forms-file-input-demo", ok);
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
    runDeferShimNestedModinitDemo(&client, res);
    runDevtoolsElementsLiveUpdateDemo(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDomMutate2Demo(&client, res);
    runEntityParseDemo(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runEventListenerFixesDemo(&client, res);
    runExternalScriptsDemo(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFontFaceDemo(&client, res);
    runFormsFileInputDemo(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 69 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
