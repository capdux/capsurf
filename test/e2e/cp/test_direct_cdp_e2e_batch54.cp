// test/e2e/cp/test_direct_cdp_e2e_batch54.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 54 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 forms demo suites:
//   1. forms-form-demo (test/e2e/demo/forms-form-demo.e2e.test.ts)
//   2. forms-formdata-demo (test/e2e/demo/forms-formdata-demo.e2e.test.ts)
//   3. forms-input-demo (test/e2e/demo/forms-input-demo.e2e.test.ts)
//   4. forms-radio-demo (test/e2e/demo/forms-radio-demo.e2e.test.ts)
//   5. forms-range-demo (test/e2e/demo/forms-range-demo.e2e.test.ts)
//   6. forms-realworld-demo (test/e2e/demo/forms-realworld-demo.e2e.test.ts)
//   7. forms-select-cdp-demo (test/e2e/demo/forms-select-cdp-demo.e2e.test.ts)
//   8. forms-select-demo (test/e2e/demo/forms-select-demo.e2e.test.ts)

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

fn extractJsonString(json: []const u8, key: []const u8): ([]const u8)? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":\"", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) ?? return null;
    const start = pos + pat.len;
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

fn extractJsonNumber(json: []const u8, key: []const u8): (f64)? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":", .{key}) catch return null;
    let pos_opt = std.mem.indexOf(u8, json, pat);
    let pat_len = pat.len;
    if (pos_opt == null) {
        const esc_pat = std.fmt.bufPrint(&pat_buf, "\\\"{s}\\\":", .{key}) catch return null;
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

fn decodeBase64Png(alloc: std.mem.Allocator, b64: []const u8): ([]u8)? {
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
    const out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.standard.Decoder.decode(out, b64) catch {
        alloc.free(out);
        return null;
    };
    return out;
}

fn captureScreenshotPng(client: *DirectCdpClient, alloc: std.mem.Allocator): ([]u8)? {
    const res = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
    defer client.alloc.free(res);
    const b64 = extractJsonString(res, "data") ?? return null;
    return decodeBase64Png(alloc, b64);
}

fn captureScreenshotPngClipped(client: *DirectCdpClient, alloc: std.mem.Allocator, x: i32, y: i32, w: i32, h: i32): ([]u8)? {
    let buf: [256]u8 = undefined;
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"format\":\"png\",\"clip\":{{\"x\":{d},\"y\":{d},\"width\":{d},\"height\":{d}}}}}",
        .{ x, y, w, h },
    ) catch return null;
    const res = client.send("Page.captureScreenshot", params) catch return null;
    defer client.alloc.free(res);
    const b64 = extractJsonString(res, "data") ?? return null;
    return decodeBase64Png(alloc, b64);
}

fn dispatchMouse(client: *DirectCdpClient, etype: []const u8, x: f64, y: f64, button: []const u8, buttons: i32, click_count: i32): bool {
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

fn mouseMoveSteps(client: *DirectCdpClient, from_x: f64, from_y: f64, to_x: f64, to_y: f64, steps: u32, buttons: i32): bool {
    if (steps <= 1) {
        return dispatchMouse(client, "mouseMoved", to_x, to_y, "", buttons, 0);
    }
    let s: u32 = 1;
    while (s <= steps) : (s += 1) {
        const t = @as(f64, @floatFromInt(s)) / @as(f64, @floatFromInt(steps));
        const cx = from_x + (to_x - from_x) * t;
        const cy = from_y + (to_y - from_y) * t;
        if (!dispatchMouse(client, "mouseMoved", cx, cy, "", buttons, 0)) return false;
    }
    return true;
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

fn dispatchSpecialKey(client: *DirectCdpClient, key: []const u8): bool {
    let buf: [160]u8 = undefined;
    const down_params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"keyDown\",\"key\":\"{s}\"}}",
        .{key},
    ) catch return false;
    const r1 = client.send("Input.dispatchKeyEvent", down_params) catch return false;
    client.alloc.free(r1);

    const up_params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"keyUp\",\"key\":\"{s}\"}}",
        .{key},
    ) catch return false;
    const r2 = client.send("Input.dispatchKeyEvent", up_params) catch return false;
    client.alloc.free(r2);
    return true;
}

fn dispatchCharKey(client: *DirectCdpClient, ch: u8): bool {
    let buf: [160]u8 = undefined;
    let s: [1]u8 = [ch];
    const down_params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"keyDown\",\"key\":\"{s}\",\"text\":\"{s}\"}}",
        .{ s[0..1], s[0..1] },
    ) catch return false;
    const r1 = client.send("Input.dispatchKeyEvent", down_params) catch return false;
    client.alloc.free(r1);

    const up_params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"keyUp\",\"key\":\"{s}\"}}",
        .{s[0..1]},
    ) catch return false;
    const r2 = client.send("Input.dispatchKeyEvent", up_params) catch return false;
    client.alloc.free(r2);
    return true;
}

fn typeText(client: *DirectCdpClient, text: []const u8): bool {
    let i: usize = 0;
    while (i < text.len) : (i += 1) {
        if (!dispatchCharKey(client, text[i])) return false;
    }
    return true;
}

fn pollEvalTrue(client: *DirectCdpClient, expr: []const u8, max_ms: i64): bool {
    const start = nowMs();
    while (nowMs() - start < max_ms) {
        if (client.evalTrue(expr)) return true;
        * = usleep(50_000);
    }
    return false;
}

// ---------------------------------------------------------------------------
// 1. forms-form-demo (test/e2e/demo/forms-form-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const FORMS_FORM_HTML =
    "<!doctype html><html><body>" ++
    "<form id=\"f\" action=\"/x\" method=\"post\" enctype=\"multipart/form-data\">" ++
    "  <label id=\"lab\" for=\"i\">Name</label>" ++
    "  <input id=\"i\" name=\"username\" value=\"alice\">" ++
    "  <input id=\"i2\" name=\"age\" type=\"number\">" ++
    "  <input id=\"i3\" type=\"hidden\" value=\"t\">" ++
    "  <input id=\"i4\" type=\"image\" name=\"pic\">" ++
    "  <textarea id=\"ta\" name=\"bio\">Hi</textarea>" ++
    "  <select id=\"s\" name=\"color\">" ++
    "    <option value=\"r\">Red</option>" ++
    "    <option value=\"g\" selected>Green</option>" ++
    "  </select>" ++
    "  <fieldset id=\"fs\">" ++
    "    <legend>Group</legend>" ++
    "    <input id=\"i5\" name=\"g1\" type=\"checkbox\" checked>" ++
    "  </fieldset>" ++
    "  <button id=\"b1\">Submit</button>" ++
    "  <button id=\"b2\" type=\"button\">Cancel</button>" ++
    "  <button id=\"b3\" type=\"reset\">Reset</button>" ++
    "</form>" ++
    "<label id=\"lab2\"><input id=\"ic\" type=\"text\" value=\"contained\"></label>" ++
    "<input id=\"external\" form=\"f\" name=\"external\">" ++
    "</body></html>";

fn runFormsFormDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(FORMS_FORM_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const el = (id) => document.getElementById(id);\n" ++
            "  const f = el('f');\n" ++
            "  const els = Array.from(f.elements);\n" ++
            "  if (!(els.length >= 11)) return false;\n" ++
            "  if (!els.includes(el('external'))) return false;\n" ++
            "  if (f.length !== f.elements.length - 1) return false;\n" ++
            "  if (f.action !== '/x' && f.action !== 'https://kitesurf.local/x') return false;\n" ++
            "  if (f.method !== 'post') return false;\n" ++
            "  if (f.enctype !== 'multipart/form-data') return false;\n" ++
            "  if (f.namedItem('username') !== el('i')) return false;\n" ++
            "  if (f.namedItem('nope') !== null) return false;\n" ++
            "  if (el('b1').type !== 'submit') return false;\n" ++
            "  if (el('b2').type !== 'button') return false;\n" ++
            "  if (el('b3').type !== 'reset') return false;\n" ++
            "  if (el('b1').form !== f) return false;\n" ++
            "  const labelsForI = el('i').labels;\n" ++
            "  if (!(labelsForI && labelsForI.length === 1)) return false;\n" ++
            "  if (!(labelsForI && labelsForI[0] === el('lab'))) return false;\n" ++
            "  const labelsForIc = el('ic').labels;\n" ++
            "  if (!(labelsForIc && labelsForIc.length === 1 && labelsForIc[0] === el('lab2'))) return false;\n" ++
            "  if (el('i3').labels !== null) return false;\n" ++
            "  if (el('lab').htmlFor !== 'i') return false;\n" ++
            "  if (el('lab').control !== el('i')) return false;\n" ++
            "  if (el('lab2').control !== el('ic')) return false;\n" ++
            "  if (el('external').form !== f) return false;\n" ++
            "  let submitFired = 0;\n" ++
            "  let lastSubmitter = 'MISSING';\n" ++
            "  f.addEventListener('submit', (e) => {\n" ++
            "    submitFired++;\n" ++
            "    lastSubmitter = e.submitter ? e.submitter.id : 'null';\n" ++
            "    e.preventDefault();\n" ++
            "  });\n" ++
            "  f.submit();\n" ++
            "  if (submitFired !== 1) return false;\n" ++
            "  if (lastSubmitter !== 'null') return false;\n" ++
            "  f.requestSubmit(el('b1'));\n" ++
            "  if (submitFired !== 2) return false;\n" ++
            "  if (lastSubmitter !== 'b1') return false;\n" ++
            "  let threw = false;\n" ++
            "  try { f.requestSubmit(el('i')); } catch { threw = true; }\n" ++
            "  if (!threw) return false;\n" ++
            "  el('i').value = 'modified';\n" ++
            "  let resetFired = 0;\n" ++
            "  f.addEventListener('reset', () => { resetFired++; });\n" ++
            "  f.reset();\n" ++
            "  if (resetFired !== 1) return false;\n" ++
            "  if (el('i').value !== 'alice') return false;\n" ++
            "  if (el('fs').type !== 'fieldset') return false;\n" ++
            "  if (!Array.from(el('fs').elements).includes(el('i5'))) return false;\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    recordCase(res, "forms-form-demo", ok);
}

// ---------------------------------------------------------------------------
// 2. forms-formdata-demo (test/e2e/demo/forms-formdata-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const FORMS_FORMDATA_HTML =
    "<!doctype html><html><body>" ++
    "<form id=\"f\">" ++
    "  <input name=\"user\" value=\"alice\">" ++
    "  <input name=\"age\" value=\"30\">" ++
    "  <input name=\"agree\" type=\"checkbox\" checked>" ++
    "  <input name=\"optout\" type=\"checkbox\">" ++
    "  <input name=\"color\" type=\"radio\" value=\"red\" checked>" ++
    "  <input name=\"color\" type=\"radio\" value=\"blue\">" ++
    "  <input name=\"disabled-field\" value=\"hidden\" disabled>" ++
    "  <textarea name=\"bio\">Hello world</textarea>" ++
    "  <select name=\"size\">" ++
    "    <option value=\"s\">Small</option>" ++
    "    <option value=\"m\" selected>Medium</option>" ++
    "    <option value=\"l\">Large</option>" ++
    "  </select>" ++
    "  <select name=\"tags\" multiple>" ++
    "    <option value=\"a\" selected>A</option>" ++
    "    <option value=\"b\" selected>B</option>" ++
    "    <option value=\"c\">C</option>" ++
    "  </select>" ++
    "  <input name=\"submitter-only\" type=\"submit\" value=\"GO\">" ++
    "  <button id=\"btn\" name=\"action\" value=\"save\">Save</button>" ++
    "</form>" ++
    "</body></html>";

fn runFormsFormdataDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(FORMS_FORMDATA_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const f = document.getElementById('f');\n" ++
            "  const fd = new FormData(f);\n" ++
            "  const entries = [...fd.entries()];\n" ++
            "  if (entries.length !== 8) return false;\n" ++
            "  if (fd.get('user') !== 'alice') return false;\n" ++
            "  if (fd.get('age') !== '30') return false;\n" ++
            "  if (!fd.has('agree')) return false;\n" ++
            "  if (fd.has('optout')) return false;\n" ++
            "  if (fd.get('color') !== 'red') return false;\n" ++
            "  if (fd.has('disabled-field')) return false;\n" ++
            "  if (fd.get('bio') !== 'Hello world') return false;\n" ++
            "  if (fd.get('size') !== 'm') return false;\n" ++
            "  if (fd.getAll('tags').join(',') !== 'a,b') return false;\n" ++
            "  if (fd.has('submitter-only')) return false;\n" ++
            "  if (fd.has('action')) return false;\n" ++
            "  const fdWith = new FormData(f, document.getElementById('btn'));\n" ++
            "  if (!fdWith.has('action')) return false;\n" ++
            "  if (fdWith.get('action') !== 'save') return false;\n" ++
            "  const m = new FormData();\n" ++
            "  m.append('a', '1');\n" ++
            "  m.append('a', '2');\n" ++
            "  m.append('b', '3');\n" ++
            "  if (m.getAll('a').join(',') !== '1,2') return false;\n" ++
            "  m.set('a', 'single');\n" ++
            "  if (m.getAll('a').join(',') !== 'single') return false;\n" ++
            "  m.delete('b');\n" ++
            "  if (m.has('b')) return false;\n" ++
            "  const keys = [...m.keys()];\n" ++
            "  if (!(keys.length === 1 && keys[0] === 'a')) return false;\n" ++
            "  let count = 0;\n" ++
            "  m.append('c', 'x');\n" ++
            "  m.append('c', 'y');\n" ++
            "  m.forEach((_v, _k) => { count++; });\n" ++
            "  if (count !== 3) return false;\n" ++
            "  let receivedSubmitter = 'MISSING';\n" ++
            "  let isSubmitEvent = false;\n" ++
            "  f.addEventListener('submit', (e) => {\n" ++
            "    receivedSubmitter = e.submitter ? e.submitter.id : 'null';\n" ++
            "    isSubmitEvent = e instanceof SubmitEvent;\n" ++
            "    e.preventDefault();\n" ++
            "  }, { once: true });\n" ++
            "  f.requestSubmit(document.getElementById('btn'));\n" ++
            "  return isSubmitEvent && receivedSubmitter === 'btn';\n" ++
            "})()",
        );
    }
    recordCase(res, "forms-formdata-demo", ok);
}

// ---------------------------------------------------------------------------
// 3. forms-input-demo (test/e2e/demo/forms-input-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const FORMS_INPUT_HTML =
    "<!doctype html><html><body>" ++
    "<input id=\"i\" type=\"text\" value=\"hello\" required>" ++
    "<input id=\"c\" type=\"checkbox\" checked>" ++
    "<input id=\"r\" type=\"radio\" value=\"x\">" ++
    "<input id=\"h\" type=\"hidden\" value=\"secret\">" ++
    "<input id=\"weird\" type=\"bogus\" value=\"x\">" ++
    "<textarea id=\"t\">initial text</textarea>" ++
    "<form id=\"f\"><input id=\"ifc\" type=\"text\"></form>" ++
    "</body></html>";

fn runFormsInputDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(FORMS_INPUT_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const el = (id) => document.getElementById(id);\n" ++
            "  if (el('i').type !== 'text') return false;\n" ++
            "  if (el('c').type !== 'checkbox') return false;\n" ++
            "  if (el('weird').type !== 'text') return false;\n" ++
            "  if (el('i').value !== 'hello') return false;\n" ++
            "  if (el('c').value !== 'on') return false;\n" ++
            "  if (el('r').value !== 'x') return false;\n" ++
            "  if (el('i').defaultValue !== 'hello') return false;\n" ++
            "  el('i').value = 'typed';\n" ++
            "  if (el('i').value !== 'typed') return false;\n" ++
            "  if (el('i').getAttribute('value') !== 'hello') return false;\n" ++
            "  el('i').defaultValue = 'new-default';\n" ++
            "  if (el('i').getAttribute('value') !== 'new-default') return false;\n" ++
            "  if (el('i').value !== 'typed') return false;\n" ++
            "  if (el('c').checked !== true) return false;\n" ++
            "  if (el('c').defaultChecked !== true) return false;\n" ++
            "  el('c').checked = false;\n" ++
            "  if (el('c').checked !== false) return false;\n" ++
            "  if (el('c').defaultChecked !== true) return false;\n" ++
            "  if (el('c').hasAttribute('checked') !== true) return false;\n" ++
            "  if (el('r').checked !== false) return false;\n" ++
            "  el('r').checked = true;\n" ++
            "  if (el('r').checked !== true) return false;\n" ++
            "  if (el('i').required !== true) return false;\n" ++
            "  el('i').required = false;\n" ++
            "  if (el('i').required !== false) return false;\n" ++
            "  if (el('i').hasAttribute('required') !== false) return false;\n" ++
            "  el('i').disabled = true;\n" ++
            "  if (el('i').disabled !== true) return false;\n" ++
            "  if (el('i').hasAttribute('disabled') !== true) return false;\n" ++
            "  if (el('h').value !== 'secret') return false;\n" ++
            "  if (el('t').value !== 'initial text') return false;\n" ++
            "  if (el('t').defaultValue !== 'initial text') return false;\n" ++
            "  el('t').value = 'modified';\n" ++
            "  if (el('t').value !== 'modified') return false;\n" ++
            "  if (el('t').defaultValue !== 'initial text') return false;\n" ++
            "  if (el('ifc').form !== el('f')) return false;\n" ++
            "  if (el('i').form !== null) return false;\n" ++
            "  el('t').value = '12345';\n" ++
            "  if (el('t').textLength !== 5) return false;\n" ++
            "  if (!Number.isNaN(el('i').valueAsNumber)) return false;\n" ++
            "  let textSetterThrew = false;\n" ++
            "  try {\n" ++
            "    el('i').valueAsNumber = 100;\n" ++
            "  } catch (e) {\n" ++
            "    textSetterThrew = true;\n" ++
            "  }\n" ++
            "  return textSetterThrew;\n" ++
            "})()",
        );
    }
    recordCase(res, "forms-input-demo", ok);
}

// ---------------------------------------------------------------------------
// 4. forms-radio-demo (test/e2e/demo/forms-radio-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const FORMS_RADIO_HTML =
    "<!doctype html><html><body>" ++
    "<form id=\"fA\">" ++
    "  <input type=\"radio\" name=\"color\" value=\"red\" id=\"ar\" checked>" ++
    "  <input type=\"radio\" name=\"color\" value=\"green\" id=\"ag\">" ++
    "  <input type=\"radio\" name=\"color\" value=\"blue\" id=\"ab\">" ++
    "  <input type=\"radio\" name=\"size\" value=\"s\" id=\"as\">" ++
    "  <input type=\"radio\" name=\"size\" value=\"m\" id=\"am\" checked>" ++
    "</form>" ++
    "<form id=\"fB\">" ++
    "  <input type=\"radio\" name=\"color\" value=\"red\" id=\"br\">" ++
    "  <input type=\"radio\" name=\"color\" value=\"green\" id=\"bg\" checked>" ++
    "</form>" ++
    "<input type=\"radio\" name=\"theme\" value=\"light\" id=\"ul\" checked>" ++
    "<input type=\"radio\" name=\"theme\" value=\"dark\" id=\"ud\">" ++
    "</body></html>";

fn runFormsRadioDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(FORMS_RADIO_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const el = (id) => document.getElementById(id);\n" ++
            "  if (!el('ar').checked || el('ag').checked || !el('am').checked) return false;\n" ++
            "  el('ag').checked = true;\n" ++
            "  if (el('ar').checked || !el('ag').checked || el('ab').checked) return false;\n" ++
            "  if (!el('am').checked || !el('bg').checked) return false;\n" ++
            "  el('ab').checked = true;\n" ++
            "  if (el('ag').checked || el('ar').checked || !el('ab').checked) return false;\n" ++
            "  el('ar').checked = true;\n" ++
            "  if (el('ab').checked || !el('ar').checked) return false;\n" ++
            "  el('br').checked = true;\n" ++
            "  if (!el('br').checked || el('bg').checked) return false;\n" ++
            "  if (!(el('ar').checked && !el('ag').checked && !el('ab').checked)) return false;\n" ++
            "  el('ud').checked = true;\n" ++
            "  if (!el('ud').checked || el('ul').checked) return false;\n" ++
            "  el('ud').checked = false;\n" ++
            "  if (el('ud').checked || el('ul').checked) return false;\n" ++
            "  const txt = document.createElement('input');\n" ++
            "  txt.type = 'text';\n" ++
            "  txt.name = 'color';\n" ++
            "  document.body.appendChild(txt);\n" ++
            "  txt.value = 'should-survive';\n" ++
            "  el('ag').checked = true;\n" ++
            "  return txt.value === 'should-survive';\n" ++
            "})()",
        );
    }
    recordCase(res, "forms-radio-demo", ok);
}

// ---------------------------------------------------------------------------
// 5. forms-range-demo (test/e2e/demo/forms-range-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const FORMS_RANGE_MAIN_HTML =
    "<!doctype html><html><body style=\"margin:0\">" ++
    "<input id=\"r\" type=\"range\" min=\"0\" max=\"100\" value=\"0\" " ++
    "       style=\"width:300px;height:20px;display:block;margin:40px\">" ++
    "<div id=\"log\"></div>" ++
    "<script>" ++
    "  window.events = [];" ++
    "  const r = document.getElementById('r');" ++
    "  r.addEventListener('input', () => window.events.push('input:' + r.value));" ++
    "  r.addEventListener('change', () => window.events.push('change:' + r.value));" ++
    "</script>" ++
    "</body></html>";

const FORMS_RANGE_ACCENT_HTML =
    "<!doctype html><body style=\"margin:0\">" ++
    "<input id=\"r1\" type=\"range\" value=\"50\" style=\"width:300px;display:block\">" ++
    "<input id=\"r2\" type=\"range\" value=\"50\" style=\"width:300px;display:block;accent-color:crimson\">" ++
    "</body>";

const FORMS_RANGE_WEBKIT_HTML =
    "<!doctype html><html><head><style>" ++
    ".form-range::-webkit-slider-thumb { width: 1rem; background-color: navy; border: 0; }" ++
    ".form-range::-moz-range-thumb { background-color: navy; }" ++
    "</style></head><body>" ++
    "<input class=\"form-range\" type=\"range\" value=\"50\" style=\"width:300px\">" ++
    "</body></html>";

fn runFormsRangeDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Sub-test 1: forms-range-demo
    if (ok) {
        ok = client.setContent(FORMS_RANGE_MAIN_HTML);
    }
    if (ok) {
        let shot0_opt = captureScreenshotPng(client, client.alloc);
        if (shot0 := shot0_opt) {
            defer client.alloc.free(shot0);
            if (!client.evalTrue("document.getElementById('r').value = '100'; true")) {
                ok = false;
            } else {
                let shot1_opt = captureScreenshotPng(client, client.alloc);
                if (shot1 := shot1_opt) {
                    defer client.alloc.free(shot1);
                    if (std.mem.eql(u8, shot0, shot1)) ok = false;
                } else {
                    ok = false;
                }
            }
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  document.getElementById('r').value = '0';\n" ++
            "  window.events.length = 0;\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        const y_mid: f64 = 50.0;
        if (!dispatchMouse(client, "mouseMoved", 115.0, y_mid, "", 0, 0)) ok = false;
        if (ok && !dispatchMouse(client, "mousePressed", 115.0, y_mid, "left", 1, 1)) ok = false;
        if (ok && !mouseMoveSteps(client, 115.0, y_mid, 190.0, y_mid, 3, 1)) ok = false;
        if (ok && !mouseMoveSteps(client, 190.0, y_mid, 265.0, y_mid, 3, 1)) ok = false;
        if (ok && !dispatchMouse(client, "mouseReleased", 265.0, y_mid, "left", 0, 1)) ok = false;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r = document.getElementById('r');\n" ++
            "  const v = r.valueAsNumber;\n" ++
            "  const ev = window.events;\n" ++
            "  const inputs = ev.filter((e) => e.startsWith('input:'));\n" ++
            "  const changes = ev.filter((e) => e.startsWith('change:'));\n" ++
            "  return v > 60 && v < 90 &&\n" ++
            "    inputs.length > 0 &&\n" ++
            "    changes.length === 1 &&\n" ++
            "    /^change:/.test(ev[ev.length - 1]);\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r = document.getElementById('r');\n" ++
            "  r.value = '0';\n" ++
            "  window.events.length = 0;\n" ++
            "  r.addEventListener('mousedown', (e) => e.preventDefault(), { once: true });\n" ++
            "  return r.value === '0';\n" ++
            "})()",
        );
    }
    if (ok) {
        const y_mid: f64 = 50.0;
        if (!dispatchMouse(client, "mouseMoved", 115.0, y_mid, "", 0, 0)) ok = false;
        if (ok && !dispatchMouse(client, "mousePressed", 115.0, y_mid, "left", 1, 1)) ok = false;
        if (ok && !mouseMoveSteps(client, 115.0, y_mid, 265.0, y_mid, 2, 1)) ok = false;
        if (ok && !dispatchMouse(client, "mouseReleased", 265.0, y_mid, "left", 0, 1)) ok = false;
    }
    if (ok) {
        ok = client.evalTrue("document.getElementById('r').value === '0'");
    }

    // Sub-test 2: forms-range-accent-color
    if (ok) {
        ok = client.setContent(FORMS_RANGE_ACCENT_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const c1 = getComputedStyle(document.getElementById('r1')).getPropertyValue('accent-color');\n" ++
            "  const c2 = getComputedStyle(document.getElementById('r2')).getPropertyValue('accent-color');\n" ++
            "  return c1 === 'auto' && c2.indexOf('220') !== -1;\n" ++
            "})()",
        );
    }
    if (ok) {
        let s1_opt = captureScreenshotPngClipped(client, client.alloc, 0, 0, 320, 20);
        let s2_opt = captureScreenshotPngClipped(client, client.alloc, 0, 20, 320, 20);
        if (s1 := s1_opt) {
            defer client.alloc.free(s1);
            if (s2 := s2_opt) {
                defer client.alloc.free(s2);
                if (std.mem.eql(u8, s1, s2)) ok = false;
            } else {
                ok = false;
            }
        } else {
            if (s2 := s2_opt) client.alloc.free(s2);
            ok = false;
        }
    }

    // Sub-test 3: forms-range-webkit-thumb-compat
    if (ok) {
        ok = client.setContent(FORMS_RANGE_WEBKIT_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "getComputedStyle(document.querySelector('input')).getPropertyValue('accent-color') === 'rgb(0, 0, 128)'",
        );
    }

    recordCase(res, "forms-range-demo", ok);
}

// ---------------------------------------------------------------------------
// 6. forms-realworld-demo (test/e2e/demo/forms-realworld-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const FORMS_REALWORLD_HTML =
    "<!doctype html><html><body>" ++
    "<form id=\"form\">" ++
    "  <label>Name <input name=\"name\" required minlength=\"2\"></label>" ++
    "  <label>Email <input name=\"email\" type=\"email\" required></label>" ++
    "  <label>Color" ++
    "    <select name=\"color\" required>" ++
    "      <option value=\"\">Choose</option>" ++
    "      <option value=\"red\">Red</option>" ++
    "      <option value=\"green\">Green</option>" ++
    "      <option value=\"blue\">Blue</option>" ++
    "    </select>" ++
    "  </label>" ++
    "  <fieldset>" ++
    "    <legend>Newsletter</legend>" ++
    "    <label><input name=\"newsletter\" type=\"checkbox\" value=\"weekly\"> Weekly</label>" ++
    "    <label><input name=\"newsletter\" type=\"checkbox\" value=\"monthly\" checked> Monthly</label>" ++
    "  </fieldset>" ++
    "  <label>Plan" ++
    "    <input type=\"radio\" name=\"plan\" value=\"free\" checked> Free" ++
    "    <input type=\"radio\" name=\"plan\" value=\"pro\"> Pro" ++
    "  </label>" ++
    "  <textarea name=\"bio\" maxlength=\"200\"></textarea>" ++
    "  <button id=\"submit-btn\">Submit</button>" ++
    "</form>" ++
    "<output id=\"result\"></output>" ++
    "<script>" ++
    "  window.__submissions = [];" ++
    "  const form = document.getElementById('form');" ++
    "  form.addEventListener('submit', (e) => {" ++
    "    e.preventDefault();" ++
    "    if (!form.checkValidity()) {" ++
    "      window.__submissions.push({ validationFailed: true });" ++
    "      return;" ++
    "    }" ++
    "    const data = new FormData(form, e.submitter);" ++
    "    const obj = {};" ++
    "    for (const [k, v] of data.entries()) {" ++
    "      if (k in obj) {" ++
    "        if (!Array.isArray(obj[k])) obj[k] = [obj[k]];" ++
    "        obj[k].push(v);" ++
    "      } else {" ++
    "        obj[k] = v;" ++
    "      }" ++
    "    }" ++
    "    window.__submissions.push(obj);" ++
    "  });" ++
    "</script>" ++
    "</body></html>";

fn runFormsRealworldDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(FORMS_REALWORLD_HTML);
    }
    if (ok) {
        ok = clickSelector(
            client,
            "(() => { const r = document.querySelector('#submit-btn').getBoundingClientRect(); return JSON.stringify({x: r.left + r.width/2, y: r.top + r.height/2}); })()",
        );
    }
    if (ok) {
        ok = client.evalTrue("Boolean(window.__submissions[0] && window.__submissions[0].validationFailed)");
    }
    if (ok) {
        ok = client.evalTrue("window.__submissions = []; true");
    }
    if (ok) {
        ok = clickSelector(
            client,
            "(() => { const r = document.querySelector('input[name=\"name\"]').getBoundingClientRect(); return JSON.stringify({x: r.left + r.width/2, y: r.top + r.height/2}); })()",
        );
    }
    if (ok) {
        ok = typeText(client, "Alice");
    }
    if (ok) {
        ok = clickSelector(
            client,
            "(() => { const r = document.querySelector('input[name=\"email\"]').getBoundingClientRect(); return JSON.stringify({x: r.left + r.width/2, y: r.top + r.height/2}); })()",
        );
    }
    if (ok) {
        ok = typeText(client, "alice@example.com");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  document.querySelector('select[name=\"color\"]').value = 'green';\n" ++
            "  document.querySelector('textarea[name=\"bio\"]').value = 'Hello from kitesurf!';\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = clickSelector(
            client,
            "(() => { const r = document.querySelector('#submit-btn').getBoundingClientRect(); return JSON.stringify({x: r.left + r.width/2, y: r.top + r.height/2}); })()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const s = window.__submissions[0];\n" ++
            "  return s && s.name === 'Alice' && s.email === 'alice@example.com' && s.color === 'green' && s.plan === 'free' && s.newsletter === 'monthly';\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  window.__submissions = [];\n" ++
            "  document.querySelector('input[name=\"plan\"][value=\"pro\"]').checked = true;\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = clickSelector(
            client,
            "(() => { const r = document.querySelector('#submit-btn').getBoundingClientRect(); return JSON.stringify({x: r.left + r.width/2, y: r.top + r.height/2}); })()",
        );
    }
    if (ok) {
        ok = client.evalTrue("Boolean(window.__submissions[0] && window.__submissions[0].plan === 'pro')");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  window.__submissions = [];\n" ++
            "  document.querySelector('input[name=\"name\"]').focus();\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = dispatchSpecialKey(client, "Enter");
    }
    if (ok) {
        ok = pollEvalTrue(
            client,
            "(window.__submissions || []).length >= 1 && window.__submissions[0].name === 'Alice'",
            3000,
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  document.getElementById('form').reset();\n" ++
            "  const nameVal = document.querySelector('input[name=\"name\"]').value;\n" ++
            "  const emailVal = document.querySelector('input[name=\"email\"]').value;\n" ++
            "  const planChecked = document.querySelector('input[name=\"plan\"]:checked');\n" ++
            "  const planVal = planChecked ? planChecked.value : 'none';\n" ++
            "  return nameVal === '' && emailVal === '' && planVal === 'free';\n" ++
            "})()",
        );
    }
    recordCase(res, "forms-realworld-demo", ok);
}

// ---------------------------------------------------------------------------
// 7. forms-select-cdp-demo (test/e2e/demo/forms-select-cdp-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const FORMS_SELECT_CDP_HTML =
    "<!doctype html><html><body>" ++
    "<select id=\"a\"><option value=\"a\">Apple</option><option value=\"b\" selected>Banana</option><option value=\"c\">Cherry</option></select>" ++
    "<select id=\"b\"><option>OnlyOne</option></select>" ++
    "</body></html>";

fn runFormsSelectCdpDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(FORMS_SELECT_CDP_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const readLabel = (id) => {\n" ++
            "    const sel = document.getElementById(id);\n" ++
            "    const last = sel.childNodes[sel.childNodes.length - 1];\n" ++
            "    return last && last.nodeType === 3 ? last.nodeValue : null;\n" ++
            "  };\n" ++
            "  if (readLabel('a') !== 'Banana') return false;\n" ++
            "  if (readLabel('b') !== 'OnlyOne') return false;\n" ++
            "  const a = document.getElementById('a');\n" ++
            "  a.value = 'c';\n" ++
            "  a.dispatchEvent(new Event('input', { bubbles: true }));\n" ++
            "  a.dispatchEvent(new Event('change', { bubbles: true }));\n" ++
            "  if (readLabel('a') !== 'Cherry') return false;\n" ++
            "  a.value = 'a';\n" ++
            "  if (readLabel('a') !== 'Apple') return false;\n" ++
            "  a.selectedIndex = 1;\n" ++
            "  if (readLabel('a') !== 'Banana') return false;\n" ++
            "  a.options[2].selected = true;\n" ++
            "  if (readLabel('a') !== 'Cherry') return false;\n" ++
            "  a.options[2].selected = false;\n" ++
            "  if (readLabel('a') !== 'Apple') return false;\n" ++
            "  a.value = 'no-such-value';\n" ++
            "  if (readLabel('a') !== 'Apple') return false;\n" ++
            "  const opt = document.createElement('option');\n" ++
            "  opt.value = 'd';\n" ++
            "  opt.textContent = 'Date';\n" ++
            "  a.add(opt);\n" ++
            "  a.value = 'd';\n" ++
            "  if (readLabel('a') !== 'Date') return false;\n" ++
            "  const idx = a.selectedIndex;\n" ++
            "  a.remove(idx);\n" ++
            "  const after = readLabel('a');\n" ++
            "  return after === 'Apple' || after === 'Banana' || after === 'Cherry';\n" ++
            "})()",
        );
    }
    recordCase(res, "forms-select-cdp-demo", ok);
}

// ---------------------------------------------------------------------------
// 8. forms-select-demo (test/e2e/demo/forms-select-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const FORMS_SELECT_HTML =
    "<!doctype html><html><body>" ++
    "<select id=\"s\">" ++
    "  <option value=\"a\">Apple</option>" ++
    "  <option value=\"b\" selected>Banana</option>" ++
    "  <option value=\"c\">Cherry</option>" ++
    "</select>" ++
    "<select id=\"m\" multiple>" ++
    "  <option value=\"x\" selected>X</option>" ++
    "  <option value=\"y\" selected>Y</option>" ++
    "  <option value=\"z\">Z</option>" ++
    "</select>" ++
    "<select id=\"g\">" ++
    "  <optgroup label=\"Fruits\">" ++
    "    <option value=\"apple\">Apple</option>" ++
    "    <option value=\"banana\">Banana</option>" ++
    "  </optgroup>" ++
    "  <optgroup label=\"Veg\" disabled>" ++
    "    <option value=\"carrot\">Carrot</option>" ++
    "  </optgroup>" ++
    "</select>" ++
    "</body></html>";

fn runFormsSelectDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(FORMS_SELECT_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const el = (id) => document.getElementById(id);\n" ++
            "  const s = el('s');\n" ++
            "  if (s.type !== 'select-one') return false;\n" ++
            "  if (el('m').type !== 'select-multiple') return false;\n" ++
            "  if (s.options.length !== 3) return false;\n" ++
            "  if (!(s.options[0] instanceof HTMLOptionElement)) return false;\n" ++
            "  if (s.length !== 3) return false;\n" ++
            "  if (s.selectedIndex !== 1) return false;\n" ++
            "  if (s.value !== 'b') return false;\n" ++
            "  s.value = 'c';\n" ++
            "  if (s.value !== 'c') return false;\n" ++
            "  if (s.selectedIndex !== 2) return false;\n" ++
            "  if (s.options[1].selected !== false) return false;\n" ++
            "  s.selectedIndex = 0;\n" ++
            "  if (s.selectedIndex !== 0) return false;\n" ++
            "  if (s.value !== 'a') return false;\n" ++
            "  const newOpt = document.createElement('option');\n" ++
            "  newOpt.text = '  Plum  ';\n" ++
            "  if (newOpt.text !== 'Plum') return false;\n" ++
            "  if (newOpt.value !== 'Plum') return false;\n" ++
            "  newOpt.text = 'Grape';\n" ++
            "  if (newOpt.textContent !== 'Grape') return false;\n" ++
            "  if (s.options[1].defaultSelected !== true) return false;\n" ++
            "  s.options[1].selected = false;\n" ++
            "  if (s.options[1].selected !== false) return false;\n" ++
            "  if (s.options[1].hasAttribute('selected') !== true) return false;\n" ++
            "  const m = el('m');\n" ++
            "  if (m.selectedOptions.length !== 2) return false;\n" ++
            "  m.options[2].selected = true;\n" ++
            "  if (m.selectedOptions.length !== 3) return false;\n" ++
            "  s.options[2].selected = true;\n" ++
            "  if (s.selectedOptions.length !== 1) return false;\n" ++
            "  const g = el('g');\n" ++
            "  if (g.options.length !== 3) return false;\n" ++
            "  if (g.options[2].disabled !== true) return false;\n" ++
            "  if (g.options[0].disabled !== false) return false;\n" ++
            "  if (g.options[0].index !== 0) return false;\n" ++
            "  if (g.options[2].index !== 2) return false;\n" ++
            "  s.options[0].id = 'first-opt';\n" ++
            "  if (s.namedItem('first-opt') !== s.options[0]) return false;\n" ++
            "  const newer = document.createElement('option');\n" ++
            "  newer.value = 'z';\n" ++
            "  newer.text = 'Zucchini';\n" ++
            "  s.add(newer);\n" ++
            "  if (s.options[s.options.length - 1] !== newer) return false;\n" ++
            "  s.remove(s.options.length - 1);\n" ++
            "  return s.options[s.options.length - 1] !== newer;\n" ++
            "})()",
        );
    }
    recordCase(res, "forms-select-demo", ok);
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
    runFormsFormDemo(&client, res);
    runFormsFormdataDemo(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFormsInputDemo(&client, res);
    runFormsRadioDemo(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFormsRangeDemo(&client, res);
    runFormsRealworldDemo(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFormsSelectCdpDemo(&client, res);
    runFormsSelectDemo(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 54 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
