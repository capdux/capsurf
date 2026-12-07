// test/e2e/cp/test_direct_cdp_e2e_batch71.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 71 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 demo E2E suites:
//   1. img-srcset-reload-complete (test/e2e/demo/img-srcset-reload-complete.e2e.test.ts)
//   2. keyboard-demo (test/e2e/demo/keyboard-demo.e2e.test.ts)
//   3. lifecycle-demo (test/e2e/demo/lifecycle-demo.e2e.test.ts)
//   4. mjs-import-demo (test/e2e/demo/mjs-import-demo.e2e.test.ts)
//   5. modules-demo (test/e2e/demo/modules-demo.e2e.test.ts)
//   6. navigate-style-script-order (test/e2e/demo/navigate-style-script-order.e2e.test.ts)
//   7. network-event-shape-probe (test/e2e/demo/network-event-shape-probe.e2e.test.ts)
//   8. network-extra-headers-demo (test/e2e/demo/network-extra-headers-demo.e2e.test.ts)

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

const MAX_CAPTURED_EVENTS: usize = 256;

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

fn sendCmdOk(client: *DirectCdpClient, method: []const u8, params: []const u8): bool {
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, method, params) catch return false;
    client.alloc.free(res);
    return true;
}

fn collectEvents(
    client: *DirectCdpClient,
    src_evts: *[MAX_CDP_EVENTS]CdpEvent,
    src_cnt: usize,
    evt_methods: *[MAX_CAPTURED_EVENTS][]u8,
    evt_params: *[MAX_CAPTURED_EVENTS][]u8,
    evt_total: *usize,
) {
    let i: usize = 0;
    while (i < src_cnt) : (i += 1) {
        if (evt_total.* < MAX_CAPTURED_EVENTS) {
            evt_methods[evt_total.*] = client.alloc.dupe(u8, src_evts[i].method) catch "";
            evt_params[evt_total.*] = client.alloc.dupe(u8, src_evts[i].params_json) catch "";
            evt_total.* += 1;
        }
    }
}

fn drainScriptEvents(
    client: *DirectCdpClient,
    evt_methods: *[MAX_CAPTURED_EVENTS][]u8,
    evt_params: *[MAX_CAPTURED_EVENTS][]u8,
    evt_total: *usize,
) {
    let script_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    const sc_cnt = client.session.pollScriptEvents(&script_evts);
    collectEvents(client, &script_evts, sc_cnt, evt_methods, evt_params, evt_total);
}

fn freeEvents(
    alloc: std.mem.Allocator,
    evt_methods: *[MAX_CAPTURED_EVENTS][]u8,
    evt_params: *[MAX_CAPTURED_EVENTS][]u8,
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
    evt_methods: *[MAX_CAPTURED_EVENTS][]u8,
    evt_params: *[MAX_CAPTURED_EVENTS][]u8,
    evt_total: *usize,
) {
    freeEvents(alloc, evt_methods, evt_params, evt_total.*);
    let i: usize = 0;
    while (i < evt_total.*) : (i += 1) {
        evt_methods[i] = "";
        evt_params[i] = "";
    }
    evt_total.* = 0;
}

fn pumpTimersAndNav(
    client: *DirectCdpClient,
    sleep_us: u32,
    evt_methods: *[MAX_CAPTURED_EVENTS][]u8,
    evt_params: *[MAX_CAPTURED_EVENTS][]u8,
    evt_total: *usize,
) {
    * = usleep(sleep_us);
    client.session.ctx.drainJobs();
    drainScriptEvents(client, evt_methods, evt_params, evt_total);
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
    collectEvents(client, &nav_evts, nav_evt_cnt, evt_methods, evt_params, evt_total);
    drainScriptEvents(client, evt_methods, evt_params, evt_total);
}

fn pumpSimple(client: *DirectCdpClient, sleep_us: u32) {
    * = usleep(sleep_us);
    client.session.ctx.drainJobs();
    let nav_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let nav_evt_cnt: usize = 0;
    * = performPendingNavigation(client.session, &nav_evts, &nav_evt_cnt);
}

fn sendWithEvents(
    client: *DirectCdpClient,
    method: []const u8,
    params_json: []const u8,
    evt_methods: *[MAX_CAPTURED_EVENTS][]u8,
    evt_params: *[MAX_CAPTURED_EVENTS][]u8,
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
    evt_methods: *[MAX_CAPTURED_EVENTS][]u8,
    evt_params: *[MAX_CAPTURED_EVENTS][]u8,
    evt_total: *usize,
): bool {
    let buf: [512]u8 = [0; 512];
    const params = std.fmt.bufPrint(&buf, "{{\"url\":\"{s}\"}}", .{url}) catch return false;
    const res = sendWithEvents(client, "Page.navigate", params, evt_methods, evt_params, evt_total) catch return false;
    client.alloc.free(res);
    return true;
}

// ---------------------------------------------------------------------------
// 1. img-srcset-reload-complete (test/e2e/demo/img-srcset-reload-complete.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runImgSrcsetReloadComplete(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/image-heavy.html");
    }
    if (ok) {
        pumpSimple(client, 30_000);
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const img = document.querySelector('img');\n" ++
            "  if (!img) return false;\n" ++
            "  if (!img.complete) {\n" ++
            "    await new Promise((resolve) => {\n" ++
            "      let timer;\n" ++
            "      const done = () => { clearTimeout(timer); resolve(); };\n" ++
            "      timer = setTimeout(done, 10000);\n" ++
            "      img.addEventListener('load', done, { once: true });\n" ++
            "      img.addEventListener('error', done, { once: true });\n" ++
            "    });\n" ++
            "  }\n" ++
            "  const initial = { complete: img.complete, natW: img.naturalWidth, src: img.getAttribute('src') };\n" ++
            "  if (!initial.complete || initial.natW === 0) return false;\n" ++
            "  let loadFired = false;\n" ++
            "  let loadSeen;\n" ++
            "  const loadTask = new Promise((resolve) => { loadSeen = resolve; });\n" ++
            "  img.addEventListener('load', () => { loadFired = true; loadSeen(); }, { once: true });\n" ++
            "  img.setAttribute('srcset', initial.src + ' 1x');\n" ++
            "  img.setAttribute('src', initial.src);\n" ++
            "  await Promise.race([loadTask, new Promise((r) => setTimeout(r, 2000))]);\n" ++
            "  return img.complete === true && img.naturalWidth > 0 && loadFired === true;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/image-heavy.html");
    }
    if (ok) {
        pumpSimple(client, 30_000);
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const cases = { noCandidate: ', ,', unfetchableScheme: 'ftp://example.invalid/x.png 1x' };\n" ++
            "  const out = {};\n" ++
            "  for (const [name, srcset] of Object.entries(cases)) {\n" ++
            "    const img = document.createElement('img');\n" ++
            "    document.body.appendChild(img);\n" ++
            "    const events = [];\n" ++
            "    img.addEventListener('load', () => events.push('load'));\n" ++
            "    img.addEventListener('error', () => events.push('error'));\n" ++
            "    img.setAttribute('srcset', srcset);\n" ++
            "    if (name === 'noCandidate') {\n" ++
            "      await new Promise((resolve) => setTimeout(resolve, 300));\n" ++
            "    } else {\n" ++
            "      await new Promise((resolve) => {\n" ++
            "        let timer;\n" ++
            "        const done = () => { clearTimeout(timer); resolve(); };\n" ++
            "        timer = setTimeout(done, 3000);\n" ++
            "        img.addEventListener('load', done, { once: true });\n" ++
            "        img.addEventListener('error', done, { once: true });\n" ++
            "      });\n" ++
            "      await new Promise((resolve) => setTimeout(resolve, 300));\n" ++
            "    }\n" ++
            "    out[name] = { complete: img.complete, natW: img.naturalWidth, events };\n" ++
            "  }\n" ++
            "  for (const name of ['noCandidate', 'unfetchableScheme']) {\n" ++
            "    const c = out[name];\n" ++
            "    if (c.complete !== true) return false;\n" ++
            "    if (c.events.length !== 1 || c.events[0] !== 'error') return false;\n" ++
            "    if (c.natW !== 0) return false;\n" ++
            "  }\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    recordCase(res, "img-srcset-reload-complete", ok);
}

// ---------------------------------------------------------------------------
// 2. keyboard-demo (test/e2e/demo/keyboard-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runKeyboardDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/keyboard.html");
    }
    if (ok) {
        ok = sendCmdOk(
            client,
            "Input.dispatchKeyEvent",
            "{\"type\":\"keyDown\",\"key\":\"A\",\"code\":\"KeyA\",\"windowsVirtualKeyCode\":65,\"modifiers\":8}",
        );
    }
    if (ok) {
        ok = sendCmdOk(
            client,
            "Input.dispatchKeyEvent",
            "{\"type\":\"char\",\"key\":\"a\",\"code\":\"KeyA\",\"windowsVirtualKeyCode\":65}",
        );
    }
    if (ok) {
        ok = sendCmdOk(
            client,
            "Input.dispatchKeyEvent",
            "{\"type\":\"keyUp\",\"key\":\"A\",\"code\":\"KeyA\",\"windowsVirtualKeyCode\":65,\"modifiers\":2}",
        );
    }
    if (ok) {
        let ready = false;
        let round: usize = 0;
        while (round < 50) : (round += 1) {
            if (client.evalTrue("(globalThis.__ks_keys || []).length >= 3")) {
                ready = true;
                break;
            }
            pumpSimple(client, 10_000);
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const events = globalThis.__ks_keys;\n" ++
            "  if (!Array.isArray(events) || events.length !== 3) return false;\n" ++
            "  const e0 = events[0];\n" ++
            "  if (e0.type !== 'keydown' || e0.label !== 'doc:keydown' || e0.key !== 'A' || e0.code !== 'KeyA') return false;\n" ++
            "  if (e0.keyCode !== 65 || e0.which !== e0.keyCode || e0.charCode !== 0) return false;\n" ++
            "  if (e0.shift !== true || e0.ctrl !== false || e0.isKeyboardEvent !== true || e0.modShift !== true) return false;\n" ++
            "  const e1 = events[1];\n" ++
            "  if (e1.type !== 'keypress' || e1.charCode !== 97 || e1.isKeyboardEvent !== true) return false;\n" ++
            "  const e2 = events[2];\n" ++
            "  if (e2.type !== 'keyup' || e2.ctrl !== true || e2.shift !== false) return false;\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    recordCase(res, "keyboard-demo", ok);
}

// ---------------------------------------------------------------------------
// 3. lifecycle-demo (test/e2e/demo/lifecycle-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn countLifecycleSentinels(evt_methods: *[MAX_CAPTURED_EVENTS][]u8, evt_params: *[MAX_CAPTURED_EVENTS][]u8, evt_total: usize): usize {
    let cnt: usize = 0;
    let i: usize = 0;
    while (i < evt_total) : (i += 1) {
        if (std.mem.eql(u8, evt_methods[i], "Runtime.consoleAPICalled")) {
            if (std.mem.indexOf(u8, evt_params[i], "[lifecycle] ") != null) {
                cnt += 1;
            }
        }
    }
    return cnt;
}

fn verifyLifecycleSentinelsOrder(evt_methods: *[MAX_CAPTURED_EVENTS][]u8, evt_params: *[MAX_CAPTURED_EVENTS][]u8, evt_total: usize): bool {
    let matched: usize = 0;
    let i: usize = 0;
    while (i < evt_total) : (i += 1) {
        if (!std.mem.eql(u8, evt_methods[i], "Runtime.consoleAPICalled")) continue;
        if (std.mem.indexOf(u8, evt_params[i], "[lifecycle] ") == null) continue;
        if (matched == 0) {
            if (std.mem.indexOf(u8, evt_params[i], "[lifecycle] beforeunload fired") == null) return false;
        } else if (matched == 1) {
            if (std.mem.indexOf(u8, evt_params[i], "[lifecycle] pagehide fired") == null) return false;
        } else if (matched == 2) {
            if (std.mem.indexOf(u8, evt_params[i], "[lifecycle] unload fired") == null) return false;
        } else {
            return false;
        }
        matched += 1;
    }
    return matched == 3;
}

fn runLifecycleDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let evt_methods: [MAX_CAPTURED_EVENTS][]u8 = [""; MAX_CAPTURED_EVENTS];
    let evt_params: [MAX_CAPTURED_EVENTS][]u8 = [""; MAX_CAPTURED_EVENTS];
    let evt_total: usize = 0;
    defer freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);

    let ok = client.setViewport(1280, 720);
    if (ok) {
        const r = sendWithEvents(client, "Runtime.enable", "{}", &evt_methods, &evt_params, &evt_total) catch {
            recordCase(res, "lifecycle-demo", false);
            return;
        };
        client.alloc.free(r);
    }
    if (ok) {
        ok = navigateWithEvents(client, "http://127.0.0.1:8787/__fixtures/lifecycle.html", &evt_methods, &evt_params, &evt_total);
    }
    if (ok) {
        let ready = false;
        let round: usize = 0;
        while (round < 100) : (round += 1) {
            pumpTimersAndNav(client, 15_000, &evt_methods, &evt_params, &evt_total);
            if (client.evalTrue("document.readyState === 'complete' && Array.isArray(globalThis.__ks_lifecycle_log) && globalThis.__ks_lifecycle_log.length >= 9")) {
                ready = true;
                break;
            }
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  if (document.readyState !== 'complete') return false;\n" ++
            "  const log1 = globalThis.__ks_lifecycle_log;\n" ++
            "  const expected = [\n" ++
            "    { label: 'inline-1', readyState: 'loading' },\n" ++
            "    { label: 'inline-2', readyState: 'loading' },\n" ++
            "    { label: 'defer-script', readyState: 'loading' },\n" ++
            "    { label: 'readystatechange:interactive' },\n" ++
            "    { label: 'DOMContentLoaded' },\n" ++
            "    { label: 'async-script', readyState: 'interactive' },\n" ++
            "    { label: 'readystatechange:complete' },\n" ++
            "    { label: 'load' },\n" ++
            "    { label: 'pageshow' }\n" ++
            "  ];\n" ++
            "  if (!Array.isArray(log1) || log1.length !== expected.length) return false;\n" ++
            "  for (let i = 0; i < expected.length; i++) {\n" ++
            "    const actual = log1[i];\n" ++
            "    if (!actual || actual.label !== expected[i].label) return false;\n" ++
            "    if (expected[i].readyState !== undefined && actual.readyState !== expected[i].readyState) return false;\n" ++
            "  }\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        resetEvents(client.alloc, &evt_methods, &evt_params, &evt_total);
        ok = navigateWithEvents(client, "http://127.0.0.1:8787/__fixtures/inline-script.html", &evt_methods, &evt_params, &evt_total);
    }
    if (ok) {
        let round: usize = 0;
        while (round < 50) : (round += 1) {
            if (countLifecycleSentinels(&evt_methods, &evt_params, evt_total) >= 3) break;
            pumpTimersAndNav(client, 10_000, &evt_methods, &evt_params, &evt_total);
        }
        ok = client.evalTrue("typeof globalThis.__ks_lifecycle_log === 'undefined' && typeof globalThis.__ks_marker === 'number'");
        ok = ok && verifyLifecycleSentinelsOrder(&evt_methods, &evt_params, evt_total);
    }
    recordCase(res, "lifecycle-demo", ok);
}

// ---------------------------------------------------------------------------
// 4. mjs-import-demo (test/e2e/demo/mjs-import-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runMjsImportDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/mjs-import/index.html");
    }
    if (ok) {
        let ready = false;
        let round: usize = 0;
        while (round < 100) : (round += 1) {
            pumpSimple(client, 15_000);
            if (client.evalTrue(
                "(() => {\n" ++
                "  const el = document.getElementById('out');\n" ++
                "  return el !== null && el.textContent === 'loaded:mjs-import-ok' && globalThis.__mjsImportChildRan === true;\n" ++
                "})()",
            )) {
                ready = true;
                break;
            }
        }
        ok = ready;
    }
    recordCase(res, "mjs-import-demo", ok);
}

// ---------------------------------------------------------------------------
// 5. modules-demo (test/e2e/demo/modules-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runModulesDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/modules.html");
    }
    if (ok) {
        let ready = false;
        let round: usize = 0;
        while (round < 100) : (round += 1) {
            pumpSimple(client, 15_000);
            if (client.evalTrue("Array.isArray(globalThis.__ks_module_log) && globalThis.__ks_module_log.length >= 5")) {
                ready = true;
                break;
            }
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const log = globalThis.__ks_module_log;\n" ++
            "  const expected = ['classic-inline', 'module-inline-1', 'module-inline-1-after-await', 'module-external', 'module-inline-2'];\n" ++
            "  if (!Array.isArray(log) || log.length !== expected.length) return false;\n" ++
            "  for (let i = 0; i < expected.length; i++) {\n" ++
            "    if (log[i] !== expected[i]) return false;\n" ++
            "  }\n" ++
            "  return globalThis.__ks_module_FOO === 42 && globalThis.__ks_module_BAR_seen === 7;\n" ++
            "})()",
        );
    }
    recordCase(res, "modules-demo", ok);
}

// ---------------------------------------------------------------------------
// 6. navigate-style-script-order (test/e2e/demo/navigate-style-script-order.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runNavigateStyleScriptOrder(client: *DirectCdpClient, res: *SuiteResult) {
    // Subtest 1: css-blocks-scripts
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/css-block.html");
    }
    if (ok) {
        pumpSimple(client, 50_000);
        ok = client.evalTrue("window.measuredAtScriptTime === 111");
    }

    // Subtest 2: viewport-seeded-before-scripts
    if (ok) {
        ok = client.setViewport(1777, 900);
    }
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/css-block.html");
    }
    if (ok) {
        pumpSimple(client, 50_000);
        ok = client.evalTrue("window.innerWidthAtScriptTime === 1777");
    }

    // Subtest 3: nested-inline-pseudo-elements
    if (ok) {
        ok = client.setViewport(800, 600);
    }
    if (ok) {
        const url_with_content = "data:text/html,%3C!doctype%20html%3E%3Chtml%3E%3Chead%3E%3Cstyle%3E.icon%3Abefore%20%7B%20content%3A%20%22XY%22%3B%20font-size%3A%2040px%3B%20color%3A%20red%3B%20%7D%3C%2Fstyle%3E%3C%2Fhead%3E%3Cbody%3E%3Cdiv%3E%3Cspan%3E%3Ci%20class%3D%22icon%22%3E%3C%2Fi%3E%3C%2Fspan%3Etail%3C%2Fdiv%3E%3C%2Fbody%3E%3C%2Fhtml%3E";
        const url_blank = "data:text/html,%3C!doctype%20html%3E%3Chtml%3E%3Chead%3E%3Cstyle%3E.icon%3Abefore%20%7B%20content%3A%20%22%22%3B%20font-size%3A%2040px%3B%20color%3A%20red%3B%20%7D%3C%2Fstyle%3E%3C%2Fhead%3E%3Cbody%3E%3Cdiv%3E%3Cspan%3E%3Ci%20class%3D%22icon%22%3E%3C%2Fi%3E%3C%2Fspan%3Etail%3C%2Fdiv%3E%3C%2Fbody%3E%3C%2Fhtml%3E";

        ok = client.navigate(url_with_content);
        if (ok) {
            const send_fn = DirectCdpClient.send;
            const shot1 = send_fn(client, "Page.captureScreenshot", "{\"format\":\"png\"}") catch "";
            defer if (shot1.len > 0) client.alloc.free(shot1);
            if (shot1.len == 0 || std.mem.indexOf(u8, shot1, "\"data\":\"") == null) {
                ok = false;
            } else {
                ok = client.navigate(url_blank);
                if (ok) {
                    const shot2 = send_fn(client, "Page.captureScreenshot", "{\"format\":\"png\"}") catch "";
                    defer if (shot2.len > 0) client.alloc.free(shot2);
                    if (shot2.len == 0 || std.mem.indexOf(u8, shot2, "\"data\":\"") == null) {
                        ok = false;
                    } else {
                        ok = !std.mem.eql(u8, shot1, shot2);
                    }
                }
            }
        }
    }

    recordCase(res, "navigate-style-script-order", ok);
}

// ---------------------------------------------------------------------------
// 7. network-event-shape-probe (test/e2e/demo/network-event-shape-probe.e2e.test.ts)
// ---------------------------------------------------------------------------

fn firstEventIndex(evt_methods: *[MAX_CAPTURED_EVENTS][]u8, evt_total: usize, name: []const u8): isize {
    let i: usize = 0;
    while (i < evt_total) : (i += 1) {
        if (std.mem.eql(u8, evt_methods[i], name)) return @as(isize, @intCast(i));
    }
    return -1;
}

fn lastEventIndex(evt_methods: *[MAX_CAPTURED_EVENTS][]u8, evt_total: usize, name: []const u8): isize {
    let idx: isize = -1;
    let i: usize = 0;
    while (i < evt_total) : (i += 1) {
        if (std.mem.eql(u8, evt_methods[i], name)) idx = @as(isize, @intCast(i));
    }
    return idx;
}

fn runNetworkEventShapeProbe(client: *DirectCdpClient, res: *SuiteResult) {
    let evt_methods: [MAX_CAPTURED_EVENTS][]u8 = [""; MAX_CAPTURED_EVENTS];
    let evt_params: [MAX_CAPTURED_EVENTS][]u8 = [""; MAX_CAPTURED_EVENTS];
    let evt_total: usize = 0;
    defer freeEvents(client.alloc, &evt_methods, &evt_params, evt_total);

    let ok = client.setViewport(1280, 720);
    if (ok) {
        const r1 = sendWithEvents(client, "Network.enable", "{}", &evt_methods, &evt_params, &evt_total) catch {
            recordCase(res, "network-event-shape-probe", false);
            return;
        };
        client.alloc.free(r1);
        const r2 = sendWithEvents(client, "Page.enable", "{}", &evt_methods, &evt_params, &evt_total) catch {
            recordCase(res, "network-event-shape-probe", false);
            return;
        };
        client.alloc.free(r2);
    }
    if (ok) {
        ok = navigateWithEvents(client, "http://127.0.0.1:8787/__fixtures/lifecycle.html", &evt_methods, &evt_params, &evt_total);
    }
    if (ok) {
        let round: usize = 0;
        while (round < 100) : (round += 1) {
            if (lastEventIndex(&evt_methods, evt_total, "Page.frameStoppedLoading") >= 0) break;
            pumpTimersAndNav(client, 15_000, &evt_methods, &evt_params, &evt_total);
        }

        let resp_cnt: usize = 0;
        let doc_resp_cnt: usize = 0;
        let sub_resp_cnt: usize = 0;
        let sub_ok_cnt: usize = 0;
        let doc_fields_ok = true;

        let i: usize = 0;
        while (i < evt_total) : (i += 1) {
            if (std.mem.eql(u8, evt_methods[i], "Network.responseReceived")) {
                resp_cnt += 1;
                const p = evt_params[i];
                const is_doc = std.mem.indexOf(u8, p, "\"type\":\"Document\"") != null;
                if (is_doc) {
                    doc_resp_cnt += 1;
                    if (std.mem.indexOf(u8, p, "\"requestId\":\"") == null ||
                        std.mem.indexOf(u8, p, "\"frameId\":\"") == null ||
                        std.mem.indexOf(u8, p, "\"loaderId\":\"") == null)
                    {
                        doc_fields_ok = false;
                    }
                } else {
                    sub_resp_cnt += 1;
                    if (std.mem.indexOf(u8, p, "\"requestId\":\"") != null) {
                        sub_ok_cnt += 1;
                    }
                }
            }
        }

        const started_loading = firstEventIndex(&evt_methods, evt_total, "Page.frameStartedLoading");
        const first_req_will_be_sent = firstEventIndex(&evt_methods, evt_total, "Network.requestWillBeSent");
        const first_frame_navigated = firstEventIndex(&evt_methods, evt_total, "Page.frameNavigated");
        const first_response_received = firstEventIndex(&evt_methods, evt_total, "Network.responseReceived");
        const last_load_event = lastEventIndex(&evt_methods, evt_total, "Page.loadEventFired");
        const last_frame_stopped = lastEventIndex(&evt_methods, evt_total, "Page.frameStoppedLoading");

        ok = resp_cnt > 0 &&
            doc_resp_cnt > 0 &&
            doc_fields_ok &&
            sub_ok_cnt == sub_resp_cnt &&
            started_loading >= 0 && first_req_will_be_sent >= 0 && started_loading < first_req_will_be_sent &&
            first_response_received >= 0 && first_frame_navigated >= 0 && first_response_received < first_frame_navigated &&
            first_frame_navigated >= 0 && last_load_event >= 0 && first_frame_navigated < last_load_event &&
            last_load_event >= 0 && last_frame_stopped >= 0 && last_load_event <= last_frame_stopped;
    }
    recordCase(res, "network-event-shape-probe", ok);
}

// ---------------------------------------------------------------------------
// 8. network-extra-headers-demo (test/e2e/demo/network-extra-headers-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runNetworkExtraHeadersDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = sendCmdOk(
            client,
            "Network.setExtraHTTPHeaders",
            "{\"headers\":{\"x-test-flavour\":\"salty\",\"X-Custom-Auth\":\"Bearer demo-token\",\"x-kitesurf-resource-type\":\"Hostile\",\"x-kitesurf-test\":\"should-not-arrive\"}}",
        );
    }
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/echo-headers.html");
    }
    if (ok) {
        pumpSimple(client, 20_000);
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const h = globalThis.__ks_doc_headers;\n" ++
            "  if (!h) return false;\n" ++
            "  return h['x-test-flavour'] === 'salty' &&\n" ++
            "    h['x-custom-auth'] === 'Bearer demo-token' &&\n" ++
            "    h['x-kitesurf-resource-type'] !== 'Hostile' &&\n" ++
            "    h['x-kitesurf-test'] === undefined;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  await globalThis.__ks_fetch_ready;\n" ++
            "  const h = globalThis.__ks_fetch_headers;\n" ++
            "  if (!h) return false;\n" ++
            "  return h['x-test-flavour'] === 'salty' &&\n" ++
            "    h['x-custom-auth'] === 'Bearer demo-token' &&\n" ++
            "    h['x-kitesurf-resource-type'] !== 'Hostile' &&\n" ++
            "    h['x-kitesurf-test'] === undefined;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = sendCmdOk(client, "Network.setExtraHTTPHeaders", "{\"headers\":{}}");
    }
    if (ok) {
        ok = client.navigate("http://127.0.0.1:8787/__fixtures/echo-headers.html");
    }
    if (ok) {
        pumpSimple(client, 20_000);
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const h = globalThis.__ks_doc_headers;\n" ++
            "  if (!h) return false;\n" ++
            "  return h['x-test-flavour'] === undefined && h['x-custom-auth'] === undefined;\n" ++
            "})()",
        );
    }
    recordCase(res, "network-extra-headers-demo", ok);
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
    runImgSrcsetReloadComplete(&client, res);
    runKeyboardDemo(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runLifecycleDemo(&client, res);
    runMjsImportDemo(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runModulesDemo(&client, res);
    runNavigateStyleScriptOrder(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runNetworkEventShapeProbe(&client, res);
    runNetworkExtraHeadersDemo(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 71 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
