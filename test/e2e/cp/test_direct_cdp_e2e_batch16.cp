// test/e2e/cp/test_direct_cdp_e2e_batch16.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 16 (4-thread concurrent, 32MB stack)

import { DirectCdpClient } from "./direct_cdp.cp";
import { CdpRequest, CdpEvent, MAX_CDP_EVENTS } from "../../../src/cdp/types.cp";
import { CdpDispatcher } from "../../../src/cdp/dispatch.cp";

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

fn isUnencodedUriByte(c: u8): bool {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) return true;
    return c == '-' || c == '_' || c == '.' || c == '!' || c == '~' || c == '*' || c == '\'' || c == '(' || c == ')';
}

fn navigateDataHtml(client: *DirectCdpClient, alloc: std.mem.Allocator, html: []const u8): bool {
    const prefix = "data:text/html,";
    const cap = prefix.len + html.len * 3 + 4;
    let buf = alloc.alloc(u8, cap) catch return false;
    defer alloc.free(buf);
    @memcpy(buf[0..prefix.len], prefix);
    let pos: usize = prefix.len;
    const hex = "0123456789ABCDEF";
    let i: usize = 0;
    while (i < html.len) : (i += 1) {
        const c = html[i];
        if (isUnencodedUriByte(c)) {
            buf[pos] = c;
            pos += 1;
        } else {
            buf[pos] = '%';
            buf[pos + 1] = hex[@as(usize, (c >> 4) & 0x0f)];
            buf[pos + 2] = hex[@as(usize, c & 0x0f)];
            pos += 3;
        }
    }
    return client.navigate(buf[0..pos]);
}

fn extractJsonNumber(json: []const u8, key: []const u8): (f64)? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) orelse return null;
    let i = pos + pat.len;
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

fn sendSimple(client: *DirectCdpClient, method: []const u8, params: []const u8): bool {
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, method, params) catch return false;
    client.alloc.free(res);
    return true;
}

fn dispatchAndScanEvents(
    client: *DirectCdpClient,
    method: []const u8,
    params_raw: []const u8,
    saw_console: *bool,
    saw_load: *bool,
    console_before_load: *bool,
): bool {
    let out_evts: [MAX_CDP_EVENTS]CdpEvent = [CdpEvent{}; MAX_CDP_EVENTS];
    let evt_cnt: usize = 0;
    const req = CdpRequest{
        id: client.next_id,
        method: method,
        params_raw: params_raw,
    };
    client.next_id += 1;
    const resp = CdpDispatcher.dispatch(client.session, req, client.out_buf, &out_evts, &evt_cnt);
    if (!resp.isOk()) return false;

    let i: usize = 0;
    while (i < evt_cnt) : (i += 1) {
        if (std.mem.eql(u8, out_evts[i].method, "Runtime.consoleAPICalled")) {
            if (std.mem.indexOf(u8, out_evts[i].params_json, "eval-reopen-marker") != null) {
                saw_console.* = true;
            }
        } else if (std.mem.eql(u8, out_evts[i].method, "Page.loadEventFired")) {
            if (saw_console.* && !saw_load.*) {
                console_before_load.* = true;
            }
            saw_load.* = true;
        }
    }
    return true;
}

fn dispatchMouseOpt(
    client: *DirectCdpClient,
    etype: []const u8,
    x: f64,
    y: f64,
    button: []const u8,
    buttons: i32,
    click_count: i32,
): bool {
    let buf: [256]u8 = undefined;
    let params: []const u8 = "";
    if (button.len > 0 && buttons >= 0 && click_count >= 0) {
        params = std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"x\":{d:.2},\"y\":{d:.2},\"button\":\"{s}\",\"buttons\":{d},\"clickCount\":{d}}}",
            .{ etype, x, y, button, buttons, click_count },
        ) catch return false;
    } else if (button.len > 0 && buttons >= 0) {
        params = std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"x\":{d:.2},\"y\":{d:.2},\"button\":\"{s}\",\"buttons\":{d}}}",
            .{ etype, x, y, button, buttons },
        ) catch return false;
    } else if (button.len > 0 && click_count >= 0) {
        params = std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"x\":{d:.2},\"y\":{d:.2},\"button\":\"{s}\",\"clickCount\":{d}}}",
            .{ etype, x, y, button, click_count },
        ) catch return false;
    } else if (button.len > 0) {
        params = std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"x\":{d:.2},\"y\":{d:.2},\"button\":\"{s}\"}}",
            .{ etype, x, y, button },
        ) catch return false;
    } else {
        params = std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"x\":{d:.2},\"y\":{d:.2}}}",
            .{ etype, x, y },
        ) catch return false;
    }
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, "Input.dispatchMouseEvent", params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn dispatchKey(
    client: *DirectCdpClient,
    etype: []const u8,
    key: []const u8,
    code: []const u8,
    text: []const u8,
): bool {
    let buf: [256]u8 = undefined;
    const params = if (text.len > 0)
        std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"key\":\"{s}\",\"code\":\"{s}\",\"text\":\"{s}\",\"unmodifiedText\":\"{s}\"}}",
            .{ etype, key, code, text, text },
        ) catch return false
    else
        std.fmt.bufPrint(
            &buf,
            "{{\"type\":\"{s}\",\"key\":\"{s}\",\"code\":\"{s}\"}}",
            .{ etype, key, code },
        ) catch return false;
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, "Input.dispatchKeyEvent", params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn evalPoint(client: *DirectCdpClient, expr: []const u8, out_x: *f64, out_y: *f64): bool {
    const res = client.eval(expr) catch return false;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return false;
    const x = extractJsonNumber(res, "x") orelse return false;
    const y = extractJsonNumber(res, "y") orelse return false;
    out_x.* = x;
    out_y.* = y;
    return true;
}

// 1. background-reopen-lifecycle
fn runBackgroundReopenLifecycle(client: *DirectCdpClient, res: *SuiteResult) {
    let ok1 = sendSimple(client, "DOM.enable", "{}") && sendSimple(client, "Page.enable", "{}");
    if (ok1) {
        ok1 = navigateDataHtml(client, client.alloc, "<!doctype html><html><body><h1>initial</h1></body></html>");
    }
    if (ok1) {
        let dummy_c = false;
        let saw_load = false;
        let dummy_order = false;
        const expr1 = "{\"expression\":\"setTimeout(() => { document.open(); document.write(\\\"<!doctype html><html><body><h1>reopened</h1></body></html>\\\"); document.close(); }, 0); null\",\"returnByValue\":true}";
        ok1 = dispatchAndScanEvents(client, "Runtime.evaluate", expr1, &dummy_c, &saw_load, &dummy_order);
        if (ok1) {
            let polls: usize = 0;
            while (!saw_load && polls < 400) : (polls += 1) {
                * = usleep(10_000);
                * = dispatchAndScanEvents(client, "Runtime.evaluate", "{\"expression\":\"null\",\"returnByValue\":true}", &dummy_c, &saw_load, &dummy_order);
            }
            ok1 = saw_load && client.evalTrue("document.querySelector('h1') !== null && document.querySelector('h1').textContent === 'reopened'");
        }
    }

    let ok2 = navigateDataHtml(client, client.alloc, "<!doctype html><html><body><h1>initial</h1></body></html>");
    if (ok2) {
        ok2 = sendSimple(client, "Runtime.enable", "{}") && sendSimple(client, "Page.enable", "{}");
    }
    if (ok2) {
        let saw_console = false;
        let saw_load = false;
        let console_before_load = false;
        const expr2 = "{\"expression\":\"document.open(); document.write(\\\"<!doctype html><html><body><h1>reopened</h1></body></html>\\\"); document.close(); console.log(\\\"eval-reopen-marker\\\");\",\"returnByValue\":true}";
        ok2 = dispatchAndScanEvents(client, "Runtime.evaluate", expr2, &saw_console, &saw_load, &console_before_load);
        if (ok2) {
            let polls: usize = 0;
            while ((!saw_console || !saw_load) && polls < 300) : (polls += 1) {
                * = usleep(10_000);
                * = dispatchAndScanEvents(client, "Runtime.evaluate", "{\"expression\":\"null\",\"returnByValue\":true}", &saw_console, &saw_load, &console_before_load);
            }
            ok2 = saw_console && saw_load && console_before_load;
        }
    }

    recordCase(res, "background-reopen-lifecycle", ok1 && ok2);
}

// 2. element-measurement
fn runElementMeasurement(client: *DirectCdpClient, res: *SuiteResult) {
    const measurement_html =
        "<style>" ++
        "  body { margin: 0 }" ++
        "  #box { width: 300px; height: 80px; padding: 10px; border: 5px solid #000 }" ++
        "  #hidden { display: none }" ++
        "  #asym { width: 40px; height: 40px; border-style: solid; border-color: #000;" ++
        "          border-width: 7px 11px 13px 3px }" ++
        "</style>" ++
        "<div id=\"box\">box</div>" ++
        "<div id=\"hidden\">hidden</div>" ++
        "<div id=\"asym\"></div>" ++
        "<script>" ++
        "  globalThis.__ks_ro = [];" ++
        "  const ro = new ResizeObserver((entries) => {" ++
        "    for (const e of entries) {" ++
        "      globalThis.__ks_ro.push([Math.round(e.contentRect.width), Math.round(e.contentRect.height)]);" ++
        "    }" ++
        "  });" ++
        "  ro.observe(document.getElementById(\"box\"));" ++
        "  globalThis.__ks_grow = () => { document.getElementById(\"box\").style.width = \"500px\"; };" ++
        "</script>";

    // Case 1: offsetWidth/Height and ResizeObserver report the real box
    let ok1 = client.setViewport(600, 300) && client.setContent(measurement_html);
    if (ok1) {
        ok1 = client.evalTrue(
            "(() => {" ++
            "  const box = document.getElementById('box');" ++
            "  const hidden = document.getElementById('hidden');" ++
            "  const r = { offset: [box.offsetWidth, box.offsetHeight], client: [box.clientWidth, box.clientHeight], hidden: [hidden.offsetWidth, hidden.offsetHeight] };" ++
            "  return JSON.stringify(r) === '{\"offset\":[330,110],\"client\":[320,100],\"hidden\":[0,0]}';" ++
            "})()",
        );
    }
    if (ok1) {
        ok1 = client.evalTrue(
            "(async () => {" ++
            "  for (let i = 0; i < 100 && ((globalThis.__ks_ro && globalThis.__ks_ro.length) || 0) < 1; i++) {" ++
            "    await new Promise(r => setTimeout(r, 20));" ++
            "  }" ++
            "  await new Promise(r => setTimeout(r, 150));" ++
            "  if (JSON.stringify(globalThis.__ks_ro) !== '[[300,80]]') return false;" ++
            "  globalThis.__ks_grow();" ++
            "  for (let i = 0; i < 100 && ((globalThis.__ks_ro && globalThis.__ks_ro.length) || 0) < 2; i++) {" ++
            "    await new Promise(r => setTimeout(r, 20));" ++
            "  }" ++
            "  await new Promise(r => setTimeout(r, 150));" ++
            "  return JSON.stringify(globalThis.__ks_ro) === '[[300,80],[500,80]]';" ++
            "})()",
        );
    }

    // Case 2: ResizeObserver reports a viewport-driven resize after idle polls
    let ok2 = client.setViewport(600, 300) && client.setContent(
        "<!doctype html><style>body { margin: 0 }</style><div id=\"half\" style=\"width: 50%; height: 10px\"></div><script>" ++
        "  window.__ro = [];" ++
        "  new ResizeObserver((entries) => {" ++
        "    for (const entry of entries) window.__ro.push(Math.round(entry.contentRect.width));" ++
        "  }).observe(document.getElementById(\"half\"));" ++
        "</script>",
    );
    if (ok2) {
        ok2 = client.evalTrue(
            "(async () => {" ++
            "  for (let i = 0; i < 100 && !(Array.isArray(window.__ro) && window.__ro.length >= 1); i++) {" ++
            "    await new Promise(r => setTimeout(r, 20));" ++
            "  }" ++
            "  await new Promise(r => setTimeout(r, 300));" ++
            "  return Array.isArray(window.__ro) && window.__ro.length >= 1;" ++
            "})()",
        );
    }
    if (ok2) {
        ok2 = client.setViewport(800, 300) && client.evalTrue(
            "(async () => {" ++
            "  for (let i = 0; i < 100 && !(Array.isArray(window.__ro) && window.__ro.length >= 2); i++) {" ++
            "    await new Promise(r => setTimeout(r, 20));" ++
            "  }" ++
            "  return JSON.stringify(window.__ro) === '[300,400]';" ++
            "})()",
        );
    }

    // Case 3: ResizeObserver reports the final size after @keyframes animation and transition
    const anim_html =
        "<!doctype html><style>" ++
        "  body { margin: 0 }" ++
        "  @keyframes grow { from { width: 50px } to { width: 200px } }" ++
        "  #box { height: 10px; width: 200px; animation: grow 600ms linear }" ++
        "</style><div id=\"box\"></div><script>" ++
        "  window.__ro = [];" ++
        "  new ResizeObserver((entries) => {" ++
        "    for (const entry of entries) window.__ro.push(Math.round(entry.contentRect.width));" ++
        "  }).observe(document.getElementById(\"box\"));" ++
        "</script>";
    let ok3a = client.setViewport(600, 300) && client.setContent(anim_html);
    if (ok3a) {
        ok3a = client.evalTrue(
            "(async () => {" ++
            "  for (let i = 0; i < 100 && !(Array.isArray(window.__ro) && window.__ro[window.__ro.length - 1] === 200); i++) {" ++
            "    await new Promise(r => setTimeout(r, 20));" ++
            "  }" ++
            "  return Array.isArray(window.__ro) && window.__ro[window.__ro.length - 1] === 200;" ++
            "})()",
        );
    }

    const trans_html =
        "<!doctype html><style>" ++
        "  body { margin: 0 }" ++
        "  #box { height: 10px; width: 50px; transition: width 600ms linear }" ++
        "</style><div id=\"box\"></div><script>" ++
        "  window.__ro = [];" ++
        "  new ResizeObserver((entries) => {" ++
        "    for (const entry of entries) window.__ro.push(Math.round(entry.contentRect.width));" ++
        "  }).observe(document.getElementById(\"box\"));" ++
        "  setTimeout(() => { document.getElementById(\"box\").style.width = \"200px\"; }, 300);" ++
        "</script>";
    let ok3b = client.setViewport(600, 300) && client.setContent(trans_html);
    if (ok3b) {
        ok3b = client.evalTrue(
            "(async () => {" ++
            "  for (let i = 0; i < 120 && !(Array.isArray(window.__ro) && window.__ro[window.__ro.length - 1] === 200); i++) {" ++
            "    await new Promise(r => setTimeout(r, 20));" ++
            "  }" ++
            "  return Array.isArray(window.__ro) && window.__ro[window.__ro.length - 1] === 200;" ++
            "})()",
        );
    }

    // Case 4: clientTop/clientLeft are the top/left border widths
    let ok4 = client.setViewport(600, 300) && client.setContent(measurement_html);
    if (ok4) {
        ok4 = client.evalTrue(
            "(() => {" ++
            "  const byId = (id) => document.getElementById(id);" ++
            "  const de = document.documentElement;" ++
            "  const clients = { box: [byId('box').clientTop, byId('box').clientLeft], asym: [byId('asym').clientTop, byId('asym').clientLeft], hidden: [byId('hidden').clientTop, byId('hidden').clientLeft], de: [de.clientTop, de.clientLeft], body: [document.body.clientTop, document.body.clientLeft] };" ++
            "  const rect = byId('asym').getBoundingClientRect();" ++
            "  const pos = { top: rect.top + window.pageYOffset - de.clientTop, left: rect.left + window.pageXOffset - de.clientLeft };" ++
            "  return JSON.stringify(clients) === '{\"box\":[5,5],\"asym\":[7,3],\"hidden\":[0,0],\"de\":[0,0],\"body\":[0,0]}' && JSON.stringify(pos) === '{\"top\":110,\"left\":0}';" ++
            "})()",
        );
    }

    recordCase(res, "element-measurement", ok1 && ok2 && ok3a && ok3b && ok4);
}

// 3. filereader-event-tasks
fn runFileReaderEventTasks(client: *DirectCdpClient, res: *SuiteResult) {
    const markup =
        "<script>" ++
        "  (async () => {" ++
        "    const reader = new FileReader();" ++
        "    const order = [];" ++
        "    const afterProgress = [];" ++
        "    const afterLoad = [];" ++
        "    reader.addEventListener(\"loadstart\", () => order.push(\"loadstart\"));" ++
        "    reader.addEventListener(\"progress\", (e) => {" ++
        "      order.push(\"progress\");" ++
        "      Promise.resolve().then(() => Promise.resolve()).then(() => {" ++
        "        afterProgress.push({ result: reader.result, readyState: reader.readyState, loaded: e.loaded });" ++
        "      });" ++
        "    });" ++
        "    reader.addEventListener(\"load\", () => {" ++
        "      order.push(\"load\");" ++
        "      Promise.resolve().then(() => Promise.resolve()).then(() => {" ++
        "        afterLoad.push({ resultSet: reader.result !== null, readyState: reader.readyState, seenLoadend: order.includes(\"loadend\") });" ++
        "      });" ++
        "    });" ++
        "    reader.addEventListener(\"loadend\", () => order.push(\"loadend\"));" ++
        "    reader.readAsText(new Blob([\"kitesurf\"]));" ++
        "    await new Promise((r) => reader.addEventListener(\"loadend\", r, { once: true }));" ++
        "    await new Promise((r) => setTimeout(r, 10));" ++
        "    window.__out = { order, afterProgress, afterLoad, finalResult: reader.result };" ++
        "  })();" ++
        "</script>";

    let ok1 = client.setContent(markup);
    if (ok1) {
        ok1 = client.evalTrue(
            "(async () => {" ++
            "  for (let i = 0; i < 100 && !window.__out; i++) {" ++
            "    await new Promise(r => setTimeout(r, 20));" ++
            "  }" ++
            "  const r = window.__out || null;" ++
            "  if (!r) return false;" ++
            "  return JSON.stringify(r.order) === '[\"loadstart\",\"progress\",\"load\",\"loadend\"]' &&" ++
            "    JSON.stringify(r.afterProgress) === '[{\"result\":null,\"readyState\":1,\"loaded\":8}]' &&" ++
            "    JSON.stringify(r.afterLoad) === '[{\"resultSet\":true,\"readyState\":2,\"seenLoadend\":false}]' &&" ++
            "    r.finalResult === 'kitesurf';" ++
            "})()",
        );
    }

    let ok2 = client.setContent("<div></div>");
    if (ok2) {
        ok2 = client.evalTrue(
            "(async () => {" ++
            "  const originalDOMException = window.DOMException;" ++
            "  let readOutcome = null;" ++
            "  try {" ++
            "    const domExceptionUnset = Reflect.set(window, 'DOMException', undefined) && window.DOMException === undefined;" ++
            "    const reader = new FileReader();" ++
            "    const events = [];" ++
            "    const loadend = new Promise((resolve) => {" ++
            "      reader.addEventListener('error', () => events.push('error'));" ++
            "      reader.addEventListener('loadend', () => { events.push('loadend'); resolve(); }, { once: true });" ++
            "    });" ++
            "    let synchronousErrorType = null;" ++
            "    try {" ++
            "      Reflect.apply(reader.readAsText, reader, [{}]);" ++
            "    } catch (e) {" ++
            "      synchronousErrorType = e instanceof Error ? e.name : String(e);" ++
            "    }" ++
            "    if (synchronousErrorType === null) await loadend;" ++
            "    readOutcome = {" ++
            "      domExceptionUnset," ++
            "      synchronousErrorType," ++
            "      readyState: reader.readyState," ++
            "      doneState: FileReader.DONE," ++
            "      errorType: reader.error ? reader.error.name : null," ++
            "      events," ++
            "    };" ++
            "  } finally {" ++
            "    Reflect.set(window, 'DOMException', originalDOMException);" ++
            "  }" ++
            "  if (!readOutcome) return false;" ++
            "  return readOutcome.domExceptionUnset === true &&" ++
            "    readOutcome.synchronousErrorType === null &&" ++
            "    readOutcome.readyState === readOutcome.doneState &&" ++
            "    readOutcome.errorType === 'TypeError' &&" ++
            "    JSON.stringify(readOutcome.events) === '[\"error\",\"loadend\"]' &&" ++
            "    window.DOMException === originalDOMException;" ++
            "})()",
        );
    }

    recordCase(res, "filereader-event-tasks", ok1 && ok2);
}

// 4. form-data-blob-entries
fn runFormDataBlobEntries(client: *DirectCdpClient, res: *SuiteResult) {
    const html =
        "<script>" ++
        "  (function () {" ++
        "    var blob = new Blob([\"abc\"], { type: \"text/plain\" });" ++
        "    var file = new File([\"x\"], \"orig.txt\", { type: \"text/x\", lastModified: 5 });" ++
        "    var fd = new FormData();" ++
        "    fd.append(\"blob\", blob);" ++
        "    fd.append(\"named\", blob, \"b.txt\");" ++
        "    fd.append(\"file\", file);" ++
        "    fd.append(\"renamed\", file, \"renamed.txt\");" ++
        "    fd.set(\"set\", blob, \"s.txt\");" ++
        "    fd.append(\"text\", \"plain\");" ++
        "    function describe(v) {" ++
        "      return v instanceof File ? [v.name, v.type, v.size, v.lastModified === 5] : v;" ++
        "    }" ++
        "    var out = {};" ++
        "    fd.forEach(function (v, k) { out[k] = describe(v); });" ++
        "    out.sameFile = fd.get(\"file\") === file;" ++
        "    globalThis.__fdReport = JSON.stringify(out);" ++
        "  })();" ++
        "</script>";

    let ok = client.setContent(html);
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  if (!globalThis.__fdReport) return false;" ++
            "  const r = JSON.parse(globalThis.__fdReport);" ++
            "  return JSON.stringify(r.blob) === '[\"blob\",\"text/plain\",3,false]' &&" ++
            "    JSON.stringify(r.named) === '[\"b.txt\",\"text/plain\",3,false]' &&" ++
            "    JSON.stringify(r.file) === '[\"orig.txt\",\"text/x\",1,true]' &&" ++
            "    JSON.stringify(r.renamed) === '[\"renamed.txt\",\"text/x\",1,true]' &&" ++
            "    JSON.stringify(r.set) === '[\"s.txt\",\"text/plain\",3,false]' &&" ++
            "    r.text === 'plain' &&" ++
            "    r.sameFile === true;" ++
            "})()",
        );
    }
    recordCase(res, "form-data-blob-entries", ok);
}

// 5. iframe-location-invalid-assignment
fn runIframeLocationInvalidAssignment(client: *DirectCdpClient, res: *SuiteResult) {
    let ok1 = client.setContent("<iframe id=frame></iframe>");
    if (ok1) {
        ok1 = client.evalTrue(
            "(() => {" ++
            "  const contentWindow = document.querySelector('#frame').contentWindow;" ++
            "  const previousLocation = contentWindow.location;" ++
            "  const FrameDOMException = contentWindow.DOMException;" ++
            "  try {" ++
            "    contentWindow.location = 'http://example.com:80:';" ++
            "    return false;" ++
            "  } catch (error) {" ++
            "    return error.name === 'SyntaxError' &&" ++
            "      error.code === 12 &&" ++
            "      (error instanceof FrameDOMException) &&" ++
            "      error.constructor === FrameDOMException &&" ++
            "      contentWindow.location === previousLocation;" ++
            "  }" ++
            "})()",
        );
    }

    let ok2 = client.setContent("<iframe id=frame></iframe>");
    if (ok2) {
        ok2 = client.evalTrue(
            "(() => {" ++
            "  const location = document.querySelector('#frame').contentWindow.location;" ++
            "  try {" ++
            "    Reflect.set(location, 'href', Symbol());" ++
            "    return false;" ++
            "  } catch (error) {" ++
            "    return error.name === 'TypeError';" ++
            "  }" ++
            "})()",
        );
    }

    recordCase(res, "iframe-location-invalid-assignment", ok1 && ok2);
}

// 6. iframe-location-relative
fn runIframeLocationRelative(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate("https://ks.invalid/__fixtures/iframe-many.html?k=0&seed=1");
    if (ok) {
        ok = client.evalTrue(
            "new Promise((resolve, reject) => {" ++
            "  const frame = document.createElement('iframe');" ++
            "  document.body.appendChild(frame);" ++
            "  const frameWindow = frame.contentWindow;" ++
            "  if (!frameWindow) { reject(new Error('about:blank iframe has no window')); return; }" ++
            "  frame.onload = () => {" ++
            "    const el = frame.contentDocument && frame.contentDocument.getElementById('s');" ++
            "    resolve(el !== null && el.textContent === '7');" ++
            "  };" ++
            "  frameWindow.location.replace('/__fixtures/iframe-churn-child.html?seed=7');" ++
            "})",
        );
    }
    recordCase(res, "iframe-location-relative", ok);
}

// 7. mousedown-focus-default-action
fn runMousedownFocusDefaultAction(client: *DirectCdpClient, res: *SuiteResult) {
    // Case 1: mousedown focus runs post-dispatch and honours preventDefault
    let ok1 = client.setContent(
        "<!doctype html><body>" ++
        "<input id=\"i\" value=\"typed\">" ++
        "<div id=\"plain\" style=\"width:200px;height:60px\">plain</div>" ++
        "<div id=\"prevented\" style=\"width:200px;height:60px\">prevented</div>" ++
        "<button id=\"btn\" style=\"width:200px;height:40px\">button</button>" ++
        "<script>" ++
        "  globalThis.__ks_log = [];" ++
        "  const rec = (label) => globalThis.__ks_log.push(label + ':' + ((document.activeElement && document.activeElement.id) || 'body'));" ++
        "  for (const id of ['plain', 'prevented', 'btn']) {" ++
        "    const el = document.getElementById(id);" ++
        "    el.addEventListener('mousedown', (e) => { rec('mousedown@' + id); if (id === 'prevented') e.preventDefault(); });" ++
        "    el.addEventListener('mouseup', () => rec('mouseup@' + id));" ++
        "  }" ++
        "</script></body>",
    );
    if (ok1) {
        let px: f64 = 0.0;
        let py: f64 = 0.0;
        ok1 = evalPoint(client, "(() => { globalThis.__ks_log = []; document.querySelector('#i').focus(); const r = document.querySelector('#plain').getBoundingClientRect(); return { x: Math.round(r.x + r.width / 2), y: Math.round(r.y + r.height / 2) }; })()", &px, &py) &&
            dispatchMouseOpt(client, "mousePressed", px, py, "left", -1, 1) &&
            dispatchMouseOpt(client, "mouseReleased", px, py, "left", -1, 1) &&
            client.evalTrue("JSON.stringify(globalThis.__ks_log) === '[\"mousedown@plain:i\",\"mouseup@plain:body\"]' && ((document.activeElement && document.activeElement.id) || 'body') === 'body'");
    }
    if (ok1) {
        let px: f64 = 0.0;
        let py: f64 = 0.0;
        ok1 = evalPoint(client, "(() => { globalThis.__ks_log = []; document.querySelector('#i').focus(); const r = document.querySelector('#prevented').getBoundingClientRect(); return { x: Math.round(r.x + r.width / 2), y: Math.round(r.y + r.height / 2) }; })()", &px, &py) &&
            dispatchMouseOpt(client, "mousePressed", px, py, "left", -1, 1) &&
            dispatchMouseOpt(client, "mouseReleased", px, py, "left", -1, 1) &&
            client.evalTrue("JSON.stringify(globalThis.__ks_log) === '[\"mousedown@prevented:i\",\"mouseup@prevented:i\"]' && ((document.activeElement && document.activeElement.id) || 'body') === 'i'");
    }
    if (ok1) {
        let px: f64 = 0.0;
        let py: f64 = 0.0;
        ok1 = evalPoint(client, "(() => { globalThis.__ks_log = []; document.querySelector('#i').focus(); const r = document.querySelector('#btn').getBoundingClientRect(); return { x: Math.round(r.x + r.width / 2), y: Math.round(r.y + r.height / 2) }; })()", &px, &py) &&
            dispatchMouseOpt(client, "mousePressed", px, py, "left", -1, 1) &&
            dispatchMouseOpt(client, "mouseReleased", px, py, "left", -1, 1) &&
            client.evalTrue("JSON.stringify(globalThis.__ks_log) === '[\"mousedown@btn:i\",\"mouseup@btn:btn\"]' && ((document.activeElement && document.activeElement.id) || 'body') === 'btn'");
    }

    // Case 2: mouseup form submissions follow the mouseup navigation (GET submit & POST requestSubmit)
    let ok2a = client.setContent(
        "<form id=\"f\" method=\"get\" action=\"https://ks.invalid/__fixtures/form-echo\">" ++
        "  <input name=\"user\" value=\"rui\">" ++
        "  <button id=\"submit\" type=\"submit\">submit</button>" ++
        "</form>",
    );
    if (ok2a) {
        let px: f64 = 0.0;
        let py: f64 = 0.0;
        ok2a = evalPoint(
            client,
            "(() => { const f = document.getElementById('f'); const b = document.getElementById('submit'); b.addEventListener('mouseup', () => f.submit()); const r = b.getBoundingClientRect(); return { x: r.left + r.width / 2, y: r.top + r.height / 2 }; })()",
            &px,
            &py,
        ) && dispatchMouseOpt(client, "mousePressed", px, py, "left", -1, 1) &&
            dispatchMouseOpt(client, "mouseReleased", px, py, "left", -1, 1);
        if (ok2a) {
            let found = false;
            let polls: usize = 0;
            while (!found && polls < 200) : (polls += 1) {
                if (client.evalTrue("document.getElementById('method') !== null && location.href.startsWith('https://ks.invalid/__fixtures/form-echo')")) {
                    found = true;
                    break;
                }
                * = usleep(10_000);
            }
            ok2a = found && client.evalTrue(
                "document.getElementById('method').textContent === 'GET' && " ++
                "document.getElementById('body').textContent === '' && " ++
                "document.getElementById('query').textContent === '?user=rui'",
            );
        }
    }

    let ok2b = client.setContent(
        "<form id=\"f\" method=\"post\" action=\"https://ks.invalid/__fixtures/form-echo\">" ++
        "  <input name=\"user\" value=\"rui\">" ++
        "  <button id=\"submit\" type=\"submit\">submit</button>" ++
        "</form>",
    );
    if (ok2b) {
        let px: f64 = 0.0;
        let py: f64 = 0.0;
        ok2b = evalPoint(
            client,
            "(() => { const f = document.getElementById('f'); const b = document.getElementById('submit'); b.addEventListener('mouseup', () => f.requestSubmit()); const r = b.getBoundingClientRect(); return { x: r.left + r.width / 2, y: r.top + r.height / 2 }; })()",
            &px,
            &py,
        ) && dispatchMouseOpt(client, "mousePressed", px, py, "left", -1, 1) &&
            dispatchMouseOpt(client, "mouseReleased", px, py, "left", -1, 1);
        if (ok2b) {
            let found = false;
            let polls: usize = 0;
            while (!found && polls < 200) : (polls += 1) {
                if (client.evalTrue("document.getElementById('method') !== null && location.href.startsWith('https://ks.invalid/__fixtures/form-echo')")) {
                    found = true;
                    break;
                }
                * = usleep(10_000);
            }
            ok2b = found && client.evalTrue(
                "document.getElementById('method').textContent === 'POST' && " ++
                "document.getElementById('body').textContent === 'user=rui' && " ++
                "document.getElementById('query').textContent === ''",
            );
        }
    }

    // Case 3: mouse input dispatches the pointer stream used by select widgets
    let ok3 = client.setContent("<button id=\"trigger\">Open</button>");
    if (ok3) {
        let px: f64 = 0.0;
        let py: f64 = 0.0;
        ok3 = evalPoint(
            client,
            "(() => {" ++
            "  const trigger = document.querySelector('#trigger');" ++
            "  globalThis.__ks_pointerLog = [];" ++
            "  trigger.addEventListener('pointerdown', (event) => {" ++
            "    const current = event.currentTarget;" ++
            "    current.hasPointerCapture(event.pointerId);" ++
            "    current.setPointerCapture(event.pointerId);" ++
            "    current.releasePointerCapture(event.pointerId);" ++
            "    globalThis.__ks_pointerDetails = { pointerId: event.pointerId, pointerType: event.pointerType, isPrimary: event.isPrimary, isTrusted: event.isTrusted };" ++
            "    globalThis.__ks_pointerLog.push('pointerdown');" ++
            "    event.preventDefault();" ++
            "  });" ++
            "  trigger.addEventListener('pointerup', () => globalThis.__ks_pointerLog.push('pointerup'));" ++
            "  trigger.addEventListener('pointermove', () => globalThis.__ks_pointerLog.push('pointermove'));" ++
            "  trigger.addEventListener('mousedown', () => globalThis.__ks_pointerLog.push('mousedown'));" ++
            "  trigger.addEventListener('mousemove', () => globalThis.__ks_pointerLog.push('mousemove'));" ++
            "  trigger.addEventListener('mouseup', () => globalThis.__ks_pointerLog.push('mouseup'));" ++
            "  trigger.addEventListener('click', () => globalThis.__ks_pointerLog.push('click'));" ++
            "  const r = trigger.getBoundingClientRect();" ++
            "  return { x: Math.round(r.x + r.width / 2), y: Math.round(r.y + r.height / 2) };" ++
            "})()",
            &px,
            &py,
        ) &&
            dispatchMouseOpt(client, "mousePressed", px, py, "left", -1, 1) &&
            dispatchMouseOpt(client, "mouseMoved", px + 1.0, py, "left", 1, -1) &&
            dispatchMouseOpt(client, "mouseReleased", px + 1.0, py, "left", -1, 1) &&
            client.evalTrue(
                "JSON.stringify(globalThis.__ks_pointerLog) === '[\"pointerdown\",\"pointermove\",\"pointerup\",\"click\"]' && " ++
                "JSON.stringify(globalThis.__ks_pointerDetails) === '{\"pointerId\":1,\"pointerType\":\"mouse\",\"isPrimary\":true,\"isTrusted\":true}'",
            );
    }

    // Case 4: mouse caret placement drives subsequent text edits
    let ok4 = client.setContent("<textarea id=\"editor\" style=\"width:400px;height:40px\"></textarea>");
    if (ok4) {
        let px: f64 = 0.0;
        let py: f64 = 0.0;
        ok4 = evalPoint(
            client,
            "(async () => {" ++
            "  const editor = document.querySelector('#editor');" ++
            "  editor.value = '0123456789abcdef';" ++
            "  editor.setSelectionRange(editor.value.length, editor.value.length);" ++
            "  await new Promise(r => setTimeout(r, 0));" ++
            "  globalThis.__ks_selectCount = 0;" ++
            "  editor.addEventListener('select', () => { globalThis.__ks_selectCount++; });" ++
            "  const r = editor.getBoundingClientRect();" ++
            "  return { x: Math.round(r.x + 1), y: Math.round(r.y + r.height / 2) };" ++
            "})()",
            &px,
            &py,
        ) &&
            dispatchMouseOpt(client, "mousePressed", px, py, "left", -1, 1) &&
            dispatchMouseOpt(client, "mouseReleased", px, py, "left", -1, 1) &&
            client.evalTrue("(() => { const e = document.querySelector('#editor'); return e.selectionStart === 0 && e.selectionEnd === 0; })()") &&
            dispatchKey(client, "keyDown", "X", "KeyX", "X") &&
            dispatchKey(client, "keyUp", "X", "KeyX", "") &&
            client.evalTrue("(async () => { await new Promise(r => setTimeout(r, 0)); const e = document.querySelector('#editor'); return e.value === 'X0123456789abcdef' && e.selectionStart === 1 && e.selectionEnd === 1 && globalThis.__ks_selectCount === 0; })()") &&
            client.evalTrue("(() => { const e = document.querySelector('#editor'); e.value = 'A' + String.fromCodePoint(0x1f600) + 'B'; e.setSelectionRange(3, 3); return true; })()") &&
            dispatchKey(client, "keyDown", "Backspace", "Backspace", "") &&
            dispatchKey(client, "keyUp", "Backspace", "Backspace", "") &&
            client.evalTrue("(() => { const e = document.querySelector('#editor'); return e.value === 'AB' && e.selectionStart === 1 && e.selectionEnd === 1; })()") &&
            client.evalTrue("(() => { const e = document.querySelector('#editor'); e.value = 'A' + String.fromCodePoint(0x1f600) + 'B'; e.setSelectionRange(1, 1); return true; })()") &&
            dispatchKey(client, "keyDown", "Delete", "Delete", "") &&
            dispatchKey(client, "keyUp", "Delete", "Delete", "") &&
            client.evalTrue("(() => { const e = document.querySelector('#editor'); return e.value === 'AB' && e.selectionStart === 1 && e.selectionEnd === 1; })()");
    }

    recordCase(res, "mousedown-focus-default-action", ok1 && ok2a && ok2b && ok3 && ok4);
}

// 8. mouse-input-fields
fn runMouseInputFields(client: *DirectCdpClient, res: *SuiteResult) {
    const page_html =
        "<!doctype html><body style=\"margin:0;height:500px\">" ++
        "<script>" ++
        "window.events = [];" ++
        "for (const type of [\"mousedown\", \"mouseup\", \"mousemove\"]) {" ++
        "  document.addEventListener(type, event => window.events.push({" ++
        "    type: event.type, x: event.clientX, y: event.clientY," ++
        "    buttons: event.buttons, movement: [event.movementX, event.movementY]" ++
        "  }));" ++
        "}" ++
        "</script>";

    // Case 1: CDP mouse payloads preserve named buttons and explicit bitmaps
    let ok1 = client.setContent(page_html) &&
        dispatchMouseOpt(client, "mousePressed", 20.0, 15.0, "left", -1, -1) &&
        dispatchMouseOpt(client, "mouseMoved", 40.0, 20.0, "left", -1, -1) &&
        dispatchMouseOpt(client, "mouseReleased", 40.0, 20.0, "left", -1, -1) &&
        dispatchMouseOpt(client, "mousePressed", 40.0, 20.0, "right", 1, -1) &&
        dispatchMouseOpt(client, "mouseReleased", 40.0, 20.0, "right", 3, -1);
    if (ok1) {
        ok1 = client.evalTrue(
            "JSON.stringify(window.events.map(e => [e.type, e.buttons])) === " ++
            "'[[\"mousedown\",1],[\"mousemove\",1],[\"mouseup\",0],[\"mousedown\",3],[\"mouseup\",1]]'",
        );
    }

    // Case 2: named-button drag moves coalesce and flush the latest position before release
    let ok2 = client.setContent(page_html) &&
        dispatchMouseOpt(client, "mousePressed", 20.0, 15.0, "left", -1, -1);
    if (ok2) {
        let i: i32 = 1;
        while (i <= 48) : (i += 1) {
            if (!dispatchMouseOpt(client, "mouseMoved", @as(f64, 20 + i), 15.0, "left", -1, -1)) {
                ok2 = false;
                break;
            }
        }
        if (ok2) {
            ok2 = dispatchMouseOpt(client, "mouseReleased", 68.0, 15.0, "left", -1, -1);
        }
        if (ok2) {
            ok2 = client.evalTrue(
                "(() => {" ++
                "  const events = window.events.map(({ type, x, y, buttons }) => ({ type, x, y, buttons }));" ++
                "  const moves = events.filter(({ type }) => type === 'mousemove');" ++
                "  return moves.length < 48 &&" ++
                "    JSON.stringify(moves[moves.length - 1]) === '{\"type\":\"mousemove\",\"x\":68,\"y\":15,\"buttons\":1}' &&" ++
                "    JSON.stringify(events[events.length - 1]) === '{\"type\":\"mouseup\",\"x\":68,\"y\":15,\"buttons\":0}';" ++
                "})()",
            );
        }
    }

    // Case 3: explicit held-button bitmaps keep every drag move
    let ok3 = client.setContent(page_html) &&
        dispatchMouseOpt(client, "mousePressed", 20.0, 15.0, "left", 1, -1);
    if (ok3) {
        let i: i32 = 1;
        while (i <= 8) : (i += 1) {
            if (!dispatchMouseOpt(client, "mouseMoved", @as(f64, 20 + i), 15.0, "left", 1, -1)) {
                ok3 = false;
                break;
            }
        }
        if (ok3) {
            ok3 = dispatchMouseOpt(client, "mouseReleased", 28.0, 15.0, "left", 1, -1);
        }
        if (ok3) {
            ok3 = client.evalTrue("window.events.filter(({ type }) => type === 'mousemove').length === 8");
        }
    }

    // Case 4: mouse movement is relative to the last delivered position
    let ok4 = client.setContent(page_html);
    if (ok4) {
        ok4 = client.evalTrue(
            "(() => {" ++
            "  const empty = new MouseEvent('mousemove');" ++
            "  const initialized = new MouseEvent('mousemove', { movementX: 7, movementY: -3 });" ++
            "  return JSON.stringify([[empty.movementX, empty.movementY], [initialized.movementX, initialized.movementY]]) === '[[0,0],[7,-3]]';" ++
            "})()",
        ) &&
            dispatchMouseOpt(client, "mouseMoved", 10.0, 10.0, "", -1, -1) &&
            dispatchMouseOpt(client, "mousePressed", 20.0, 15.0, "left", -1, -1) &&
            dispatchMouseOpt(client, "mouseMoved", 40.0, 20.0, "left", -1, -1) &&
            dispatchMouseOpt(client, "mouseReleased", 50.0, 30.0, "left", -1, -1) &&
            dispatchMouseOpt(client, "mouseMoved", 60.0, 35.0, "", -1, -1) &&
            client.evalTrue(
                "(async () => {" ++
                "  for (let i = 0; i < 100 && !(window.events.length > 0 && window.events[window.events.length - 1].x === 60); i++) {" ++
                "    await new Promise(r => setTimeout(r, 10));" ++
                "  }" ++
                "  return JSON.stringify(window.events.map(e => e.movement)) === '[[0,0],[0,0],[20,5],[0,0],[10,5]]';" ++
                "})()",
            );
    }

    recordCase(res, "mouse-input-fields", ok1 && ok2 && ok3 && ok4);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBackgroundReopenLifecycle(&client, res);
    runElementMeasurement(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFileReaderEventTasks(&client, res);
    runFormDataBlobEntries(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runIframeLocationInvalidAssignment(&client, res);
    runIframeLocationRelative(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runMousedownFocusDefaultAction(&client, res);
    runMouseInputFields(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 16 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
