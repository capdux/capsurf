// test/e2e/cp/test_direct_cdp_e2e_batch55.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 55 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 forms demo suites:
//   1. forms-select-dropdown-demo (test/e2e/demo/forms-select-dropdown-demo.e2e.test.ts)
//   2. forms-selection-demo (test/e2e/demo/forms-selection-demo.e2e.test.ts)
//   3. forms-selection-paint-demo (test/e2e/demo/forms-selection-paint-demo.e2e.test.ts)
//   4. forms-step-numeric-demo (test/e2e/demo/forms-step-numeric-demo.e2e.test.ts)
//   5. forms-textarea-bidi (test/e2e/demo/forms-textarea-bidi.e2e.test.ts)
//   6. forms-textarea-default-paint (test/e2e/demo/forms-textarea-default-paint.e2e.test.ts)
//   7. forms-validation-demo (test/e2e/demo/forms-validation-demo.e2e.test.ts)
//   8. forms-value-repaint-demo (test/e2e/demo/forms-value-repaint-demo.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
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
    let pat_buf: [128]u8 = [0; 128];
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
    let pat_buf: [128]u8 = [0; 128];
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
    let buf: [256]u8 = [0; 256];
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
    let buf: [256]u8 = [0; 256];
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

fn clickAt(client: *DirectCdpClient, x: f64, y: f64): bool {
    if (!dispatchMouse(client, "mouseMoved", x, y, "", 0, 0)) return false;
    if (!dispatchMouse(client, "mousePressed", x, y, "left", 1, 1)) return false;
    return dispatchMouse(client, "mouseReleased", x, y, "left", 0, 1);
}

fn clickSelectorExpr(client: *DirectCdpClient, selector_expr: []const u8): bool {
    const res = client.eval(selector_expr) catch return false;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return false;
    const json_str = extractJsonString(res, "value") ?? return false;
    const x = extractJsonNumber(json_str, "x") ?? return false;
    const y = extractJsonNumber(json_str, "y") ?? return false;
    return clickAt(client, x, y);
}

fn dispatchCharKey(client: *DirectCdpClient, ch: u8): bool {
    let buf: [160]u8 = [0; 160];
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

// ---------------------------------------------------------------------------
// 1. forms-select-dropdown-demo (test/e2e/demo/forms-select-dropdown-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFormsSelectDropdownDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body style=\"margin:0\">" ++
            "  <select id=\"s\" style=\"width:200px;height:24px;display:block;margin:20px\">" ++
            "    <option value=\"a\">Alpha</option>" ++
            "    <option value=\"b\">Beta</option>" ++
            "    <option value=\"c\" disabled>Gamma (disabled)</option>" ++
            "  </select>" ++
            "  <div id=\"spacer\" style=\"height:400px\"></div>" ++
            "  <script>" ++
            "    window.events = [];" ++
            "    const s = document.getElementById('s');" ++
            "    s.addEventListener('input',  () => window.events.push('input:' + s.value));" ++
            "    s.addEventListener('change', () => window.events.push('change:' + s.value));" ++
            "  </script>" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = clickSelectorExpr(
            client,
            "(() => { const r = document.querySelector('#s').getBoundingClientRect(); return JSON.stringify({x: r.left + r.width / 2, y: r.top + r.height / 2}); })()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const overlay = document.querySelector('[data-kitesurf-ua=\"select-dropdown\"]');\n" ++
            "  if (!overlay) return false;\n" ++
            "  if (overlay.children.length !== 3) return false;\n" ++
            "  return (overlay.children[0]?.textContent ?? '') === 'Alpha';\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = clickSelectorExpr(
            client,
            "(() => { const overlay = document.querySelector('[data-kitesurf-ua=\"select-dropdown\"]'); const r = overlay.children[1].getBoundingClientRect(); return JSON.stringify({x: r.left + r.width / 2, y: r.top + r.height / 2}); })()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  return document.getElementById('s').value === 'b' &&\n" ++
            "    JSON.stringify(window.events) === '[\"input:b\",\"change:b\"]' &&\n" ++
            "    !document.querySelector('[data-kitesurf-ua=\"select-dropdown\"]');\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = clickSelectorExpr(
            client,
            "(() => { const r = document.querySelector('#s').getBoundingClientRect(); return JSON.stringify({x: r.left + r.width / 2, y: r.top + r.height / 2}); })()",
        );
    }
    if (ok) {
        ok = client.evalTrue("!!document.querySelector('[data-kitesurf-ua=\"select-dropdown\"]')");
    }
    if (ok) {
        ok = clickAt(client, 300.0, 350.0);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  return !document.querySelector('[data-kitesurf-ua=\"select-dropdown\"]') &&\n" ++
            "    JSON.stringify(window.events) === '[\"input:b\",\"change:b\"]';\n" ++
            "})()",
        );
    }
    recordCase(res, "forms-select-dropdown-demo", ok);
}

// ---------------------------------------------------------------------------
// 2. forms-selection-demo (test/e2e/demo/forms-selection-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFormsSelectionDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body>" ++
            "  <input id=\"t\" type=\"text\" value=\"hello world\">" ++
            "  <input id=\"p\" type=\"password\" value=\"secret\">" ++
            "  <input id=\"cb\" type=\"checkbox\">" ++
            "  <textarea id=\"ta\">multi line text here</textarea>" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const checks = [];\n" ++
            "  const add = (l, ok) => checks.push({ l, ok });\n" ++
            "  const el = (id) => document.getElementById(id);\n" ++
            "  const flush = () => new Promise((r) => setTimeout(r, 0));\n" ++
            "\n" ++
            "  const t = el('t');\n" ++
            "  add('initial start = 0', t.selectionStart === 0);\n" ++
            "  add('initial end = 0', t.selectionEnd === 0);\n" ++
            "  add('initial direction none', t.selectionDirection === 'none');\n" ++
            "\n" ++
            "  t.setSelectionRange(0, 5);\n" ++
            "  add('setSelectionRange start', t.selectionStart === 0);\n" ++
            "  add('setSelectionRange end', t.selectionEnd === 5);\n" ++
            "  add('selected slice = hello', t.value.slice(t.selectionStart, t.selectionEnd) === 'hello');\n" ++
            "\n" ++
            "  t.setSelectionRange(0, 5, 'backward');\n" ++
            "  add('direction backward', t.selectionDirection === 'backward');\n" ++
            "\n" ++
            "  t.setSelectionRange(-5, 1000);\n" ++
            "  add('wrap+clamp start = len', t.selectionStart === t.value.length);\n" ++
            "  add('wrap+clamp end = len', t.selectionEnd === t.value.length);\n" ++
            "\n" ++
            "  t.value = 'rebuilt';\n" ++
            "  add('value setter collapses to end', t.selectionStart === 7 && t.selectionEnd === 7);\n" ++
            "  t.select();\n" ++
            "  add('select() start = 0', t.selectionStart === 0);\n" ++
            "  add('select() end = len', t.selectionEnd === 7);\n" ++
            "\n" ++
            "  let selectFired = 0;\n" ++
            "  t.addEventListener('select', () => selectFired++);\n" ++
            "  t.setSelectionRange(0, 3);\n" ++
            "  await flush();\n" ++
            "  add('select event fires', selectFired === 1);\n" ++
            "  t.setSelectionRange(0, 3);\n" ++
            "  await flush();\n" ++
            "  add('select dedupes on same range', selectFired === 1);\n" ++
            "  t.select();\n" ++
            "  await flush();\n" ++
            "  add('select() fires too', selectFired === 2);\n" ++
            "\n" ++
            "  t.value = 'Hello World';\n" ++
            "  t.setSelectionRange(6, 11);\n" ++
            "  t.setRangeText('Earth');\n" ++
            "  add('setRangeText replaces selection', t.value === 'Hello Earth');\n" ++
            "\n" ++
            "  t.value = 'abcdef';\n" ++
            "  t.setRangeText('XX', 2, 4);\n" ++
            "  add('setRangeText with explicit range', t.value === 'abXXef');\n" ++
            "\n" ++
            "  t.value = 'abcdef';\n" ++
            "  t.setRangeText('XX', 0, 2, 'select');\n" ++
            "  add('setRangeText select mode', t.value === 'XXcdef' && t.selectionStart === 0 && t.selectionEnd === 2);\n" ++
            "\n" ++
            "  t.value = 'abcdef';\n" ++
            "  t.setRangeText('XXX', 0, 2, 'end');\n" ++
            "  add('setRangeText end mode positions cursor after', t.selectionStart === 3 && t.selectionEnd === 3);\n" ++
            "\n" ++
            "  const ta = el('ta');\n" ++
            "  ta.setSelectionRange(0, 5);\n" ++
            "  add('textarea selection start', ta.selectionStart === 0);\n" ++
            "  add('textarea selection end', ta.selectionEnd === 5);\n" ++
            "  add('textarea selected slice', ta.value.slice(0, 5) === 'multi');\n" ++
            "\n" ++
            "  el('p').setSelectionRange(0, 3);\n" ++
            "  add('password supports selection', el('p').selectionEnd === 3);\n" ++
            "\n" ++
            "  let threw = false;\n" ++
            "  try { el('cb').setSelectionRange(0, 1); } catch { threw = true; }\n" ++
            "  add('checkbox setSelectionRange throws', threw);\n" ++
            "  add('checkbox selectionStart returns null', el('cb').selectionStart === null);\n" ++
            "\n" ++
            "  return checks.length > 0 && checks.every(c => c.ok === true);\n" ++
            "})()",
        );
    }
    recordCase(res, "forms-selection-demo", ok);
}

// ---------------------------------------------------------------------------
// 3. forms-selection-paint-demo (test/e2e/demo/forms-selection-paint-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFormsSelectionPaintDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body style=\"margin:0\">" ++
            "  <input id=\"i\" type=\"text\" value=\"select this text\"" ++
            "         style=\"font-size:28px;width:400px;display:block;margin:30px\">" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = clickSelectorExpr(
            client,
            "(() => { const r = document.querySelector('#i').getBoundingClientRect(); return JSON.stringify({x: r.left + r.width / 2, y: r.top + r.height / 2}); })()",
        );
    }
    if (ok) {
        const focused_opt = captureScreenshotPng(client, client.alloc);
        if (focused := focused_opt) {
            defer client.alloc.free(focused);
            if (client.evalTrue("(() => { document.getElementById('i').select(); return true; })()")) {
                const selected_opt = captureScreenshotPng(client, client.alloc);
                if (selected := selected_opt) {
                    defer client.alloc.free(selected);
                    if (std.mem.eql(u8, focused, selected)) {
                        ok = false;
                    } else if (client.evalTrue("(() => { document.getElementById('i').setSelectionRange(3, 3); return true; })()")) {
                        const collapsed_opt = captureScreenshotPng(client, client.alloc);
                        if (collapsed := collapsed_opt) {
                            defer client.alloc.free(collapsed);
                            if (std.mem.eql(u8, selected, collapsed)) {
                                ok = false;
                            } else {
                                ok = client.evalTrue(
                                    "(() => { const el = document.getElementById('i'); return el.selectionStart === 3 && el.selectionEnd === 3; })()",
                                );
                            }
                        } else {
                            ok = false;
                        }
                    } else {
                        ok = false;
                    }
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
    recordCase(res, "forms-selection-paint-demo", ok);
}

// ---------------------------------------------------------------------------
// 4. forms-step-numeric-demo (test/e2e/demo/forms-step-numeric-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFormsStepNumericDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body>" ++
            "  <input id=\"num\" type=\"number\" value=\"5\" min=\"0\" max=\"100\" step=\"2\">" ++
            "  <input id=\"rng\" type=\"range\" value=\"50\" min=\"0\" max=\"100\" step=\"10\">" ++
            "  <input id=\"dat\" type=\"date\" value=\"2024-06-15\" min=\"2024-01-01\" max=\"2024-12-31\">" ++
            "  <input id=\"tim\" type=\"time\" value=\"10:30\" min=\"00:00\" max=\"23:59\" step=\"60\">" ++
            "  <input id=\"mon\" type=\"month\" value=\"2024-06\">" ++
            "  <input id=\"wk\"  type=\"week\"  value=\"2024-W25\">" ++
            "  <input id=\"dtl\" type=\"datetime-local\" value=\"2024-06-15T10:30\">" ++
            "  <input id=\"txt\" type=\"text\" value=\"hello\">" ++
            "  <input id=\"anystep\" type=\"number\" value=\"1\" step=\"any\">" ++
            "  <select id=\"sel\"><option>a</option><option>b</option></select>" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const checks = [];\n" ++
            "  const add = (label, ok) => checks.push({ label, ok });\n" ++
            "  const el = (id) => document.getElementById(id);\n" ++
            "\n" ++
            "  add('number.valueAsNumber', el('num').valueAsNumber === 5);\n" ++
            "  add('range.valueAsNumber', el('rng').valueAsNumber === 50);\n" ++
            "  add('date.valueAsNumber ms UTC', el('dat').valueAsNumber === Date.UTC(2024, 5, 15));\n" ++
            "  add('time.valueAsNumber ms since midnight', el('tim').valueAsNumber === 10 * 3600000 + 30 * 60000);\n" ++
            "  add('month.valueAsNumber months since 1970-01', el('mon').valueAsNumber === (2024 - 1970) * 12 + 5);\n" ++
            "  add('datetime-local.valueAsNumber', el('dtl').valueAsNumber === Date.UTC(2024, 5, 15, 10, 30));\n" ++
            "  add('text.valueAsNumber NaN', Number.isNaN(el('txt').valueAsNumber));\n" ++
            "\n" ++
            "  const dDate = el('dat').valueAsDate;\n" ++
            "  add('date.valueAsDate ctor name', dDate?.constructor?.name === 'Date');\n" ++
            "  add('date.valueAsDate value', dDate?.getTime() === Date.UTC(2024, 5, 15));\n" ++
            "  const monDate = el('mon').valueAsDate;\n" ++
            "  add('month.valueAsDate ctor name', monDate?.constructor?.name === 'Date');\n" ++
            "  add('dtl.valueAsDate is null', el('dtl').valueAsDate === null);\n" ++
            "  add('number.valueAsDate is null', el('num').valueAsDate === null);\n" ++
            "\n" ++
            "  el('dat').valueAsDate = new Date(Date.UTC(2025, 0, 1));\n" ++
            "  add('date.valueAsDate setter', el('dat').value === '2025-01-01');\n" ++
            "  el('dat').valueAsDate = null;\n" ++
            "  add('date.valueAsDate = null clears', el('dat').value === '');\n" ++
            "  let threw = false;\n" ++
            "  try { el('num').valueAsDate = new Date(); } catch { threw = true; }\n" ++
            "  add('valueAsDate on number throws', threw);\n" ++
            "\n" ++
            "  el('num').value = '10';\n" ++
            "  el('num').stepUp();\n" ++
            "  add('num.stepUp default n=1', el('num').value === '12');\n" ++
            "  el('num').stepUp(3);\n" ++
            "  add('num.stepUp(3)', el('num').value === '18');\n" ++
            "  el('num').stepDown(5);\n" ++
            "  add('num.stepDown(5)', el('num').value === '8');\n" ++
            "\n" ++
            "  el('rng').value = '50';\n" ++
            "  el('rng').stepUp();\n" ++
            "  add('rng.stepUp step=10', el('rng').value === '60');\n" ++
            "\n" ++
            "  el('dat').value = '2024-06-15';\n" ++
            "  el('dat').stepUp();\n" ++
            "  add('date.stepUp default 1 day', el('dat').value === '2024-06-16');\n" ++
            "  el('dat').stepDown(30);\n" ++
            "  add('date.stepDown 30', el('dat').value === '2024-05-17');\n" ++
            "\n" ++
            "  el('tim').value = '10:30';\n" ++
            "  el('tim').stepUp();\n" ++
            "  add('time.stepUp default 60s', el('tim').value === '10:31');\n" ++
            "\n" ++
            "  el('mon').value = '2024-06';\n" ++
            "  el('mon').stepUp();\n" ++
            "  add('month.stepUp', el('mon').value === '2024-07');\n" ++
            "\n" ++
            "  el('wk').value = '2024-W25';\n" ++
            "  el('wk').stepUp();\n" ++
            "  add('week.stepUp', el('wk').value === '2024-W26');\n" ++
            "\n" ++
            "  el('num').value = '99';\n" ++
            "  el('num').stepUp(10);\n" ++
            "  const clamped = el('num').valueAsNumber;\n" ++
            "  add('num clamped near max', clamped <= 100);\n" ++
            "\n" ++
            "  let anyThrew = false;\n" ++
            "  try { el('anystep').stepUp(); } catch (e) { anyThrew = e && e.name === 'InvalidStateError'; }\n" ++
            "  add('step=any throws InvalidStateError', anyThrew);\n" ++
            "\n" ++
            "  let txtThrew = false;\n" ++
            "  try { el('txt').stepUp(); } catch (e) { txtThrew = e && e.name === 'InvalidStateError'; }\n" ++
            "  add('text.stepUp throws', txtThrew);\n" ++
            "\n" ++
            "  const sel = el('sel');\n" ++
            "  add('sel starts at length 2', sel.length === 2);\n" ++
            "  sel.length = 5;\n" ++
            "  add('sel grew to 5', sel.length === 5);\n" ++
            "  add('appended are <option>', sel.options[4].tagName === 'OPTION');\n" ++
            "  sel.length = 1;\n" ++
            "  add('sel shrunk to 1', sel.length === 1);\n" ++
            "  sel.length = 0;\n" ++
            "  add('sel empty', sel.length === 0);\n" ++
            "\n" ++
            "  return checks.length > 20 && checks.every(c => c.ok === true);\n" ++
            "})()",
        );
    }
    recordCase(res, "forms-step-numeric-demo", ok);
}

// ---------------------------------------------------------------------------
// 5. forms-textarea-bidi (test/e2e/demo/forms-textarea-bidi.e2e.test.ts)
// ---------------------------------------------------------------------------

fn captureElementShot(client: *DirectCdpClient, id: []const u8): ([]u8)? {
    let expr_buf: [256]u8 = [0; 256];
    const expr = std.fmt.bufPrint(
        &expr_buf,
        "(() => {{ const r = document.getElementById('{s}').getBoundingClientRect(); return JSON.stringify({{x: r.x, y: r.y, width: r.width, height: r.height}}); }})()",
        .{id},
    ) catch return null;
    const eval_res = client.eval(expr) catch return null;
    defer client.alloc.free(eval_res);
    if (std.mem.indexOf(u8, eval_res, "\"exceptionDetails\"") != null) return null;
    const json_str = extractJsonString(eval_res, "value") ?? return null;
    const xf = extractJsonNumber(json_str, "x") ?? return null;
    const yf = extractJsonNumber(json_str, "y") ?? return null;
    const wf = extractJsonNumber(json_str, "width") ?? return null;
    const hf = extractJsonNumber(json_str, "height") ?? return null;
    const x = @as(i32, @intFromFloat(@round(xf)));
    const y = @as(i32, @intFromFloat(@round(yf)));
    const w = @as(i32, @intFromFloat(@round(wf)));
    const h = @as(i32, @intFromFloat(@round(hf)));
    if (w <= 0 || h <= 0) return null;
    return captureScreenshotPngClipped(client, client.alloc, x, y, w, h);
}

fn runFormsTextareaBidi(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body>" ++
            "  <textarea id=\"ltr\" dir=\"ltr\" style=\"font-size:32px;width:300px;height:80px;text-align:left\"></textarea>" ++
            "  <textarea id=\"rtl\" dir=\"rtl\" style=\"font-size:32px;width:300px;height:80px;text-align:left\"></textarea>" ++
            "  <textarea id=\"auto\" dir=\"auto\" style=\"font-size:32px;width:300px;height:80px;text-align:left\"></textarea>" ++
            "  <textarea id=\"ctl\" dir=\"ltr\" style=\"font-size:32px;width:300px;height:80px;text-align:left\"></textarea>" ++
            "  <script>" ++
            "    const oneLine = '!123@';" ++
            "    const twoLines = '!123@\\n\\u200F!123@';" ++
            "    document.getElementById('ltr').value = oneLine;" ++
            "    document.getElementById('rtl').value = oneLine;" ++
            "    document.getElementById('auto').value = twoLines;" ++
            "    document.getElementById('ctl').value = twoLines;" ++
            "  </script>" ++
            "</body></html>",
        );
    }
    if (ok) {
        const ltr_opt = captureElementShot(client, "ltr");
        if (ltr := ltr_opt) {
            defer client.alloc.free(ltr);
            const rtl_opt = captureElementShot(client, "rtl");
            if (rtl := rtl_opt) {
                defer client.alloc.free(rtl);
                if (std.mem.eql(u8, ltr, rtl)) {
                    ok = false;
                }
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    if (ok) {
        const auto_opt = captureElementShot(client, "auto");
        if (auto_shot := auto_opt) {
            defer client.alloc.free(auto_shot);
            const ctl_opt = captureElementShot(client, "ctl");
            if (ctl := ctl_opt) {
                defer client.alloc.free(ctl);
                if (std.mem.eql(u8, auto_shot, ctl)) {
                    ok = false;
                }
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    recordCase(res, "forms-textarea-bidi", ok);
}

// ---------------------------------------------------------------------------
// 6. forms-textarea-default-paint (test/e2e/demo/forms-textarea-default-paint.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFormsTextareaDefaultPaint(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body>" ++
            "  <textarea id=\"s\" style=\"font-size:32px;width:400px;height:100px\">static seed</textarea>" ++
            "  <textarea id=\"p\" style=\"font-size:32px;width:400px;height:100px\"></textarea>" ++
            "  <script>document.getElementById('p').value = 'parse-time value';</script>" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const s = document.getElementById('s');\n" ++
            "  const p = document.getElementById('p');\n" ++
            "  return s.value === 'static seed' &&\n" ++
            "    s.defaultValue === 'static seed' &&\n" ++
            "    p.value === 'parse-time value' &&\n" ++
            "    p.getAttribute('value') === null;\n" ++
            "})()",
        );
    }
    if (ok) {
        const shot0_opt = captureScreenshotPng(client, client.alloc);
        if (shot0 := shot0_opt) {
            defer client.alloc.free(shot0);
            if (client.evalTrue("(() => { document.getElementById('s').value = ''; return true; })()")) {
                const shot1_opt = captureScreenshotPng(client, client.alloc);
                if (shot1 := shot1_opt) {
                    defer client.alloc.free(shot1);
                    if (std.mem.eql(u8, shot0, shot1)) {
                        ok = false;
                    } else if (client.evalTrue("(() => { document.getElementById('p').value = ''; return true; })()")) {
                        const shot2_opt = captureScreenshotPng(client, client.alloc);
                        if (shot2 := shot2_opt) {
                            defer client.alloc.free(shot2);
                            if (std.mem.eql(u8, shot1, shot2)) {
                                ok = false;
                            }
                        } else {
                            ok = false;
                        }
                    } else {
                        ok = false;
                    }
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
    recordCase(res, "forms-textarea-default-paint", ok);
}

// ---------------------------------------------------------------------------
// 7. forms-validation-demo (test/e2e/demo/forms-validation-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFormsValidationDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    // Test 1: validates control constraints and form validity
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body>" ++
            "  <form id=\"f\">" ++
            "    <input id=\"r\" name=\"r\" required>" ++
            "    <input id=\"e\" type=\"email\" name=\"e\">" ++
            "    <input id=\"u\" type=\"url\" name=\"u\">" ++
            "    <input id=\"p\" pattern=\"[A-Z]+\" name=\"p\">" ++
            "    <input id=\"ml\" maxlength=\"3\" name=\"ml\">" ++
            "    <input id=\"mn\" minlength=\"3\" name=\"mn\">" ++
            "    <input id=\"num\" type=\"number\" min=\"0\" max=\"10\" step=\"2\" name=\"num\">" ++
            "    <input id=\"cb\" type=\"checkbox\" required name=\"cb\">" ++
            "    <textarea id=\"ta\" required name=\"ta\"></textarea>" ++
            "    <select id=\"sel\" required name=\"sel\">" ++
            "      <option value=\"\">--</option>" ++
            "      <option value=\"a\">A</option>" ++
            "    </select>" ++
            "    <input id=\"disabled\" required name=\"dz\" disabled>" ++
            "    <input id=\"hidden\" required name=\"hz\" type=\"hidden\">" ++
            "    <input id=\"custom\" name=\"cust\">" ++
            "  </form>" ++
            "  <fieldset id=\"fs\" disabled>" ++
            "    <input id=\"in-fs\" required name=\"in-fs\">" ++
            "  </fieldset>" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const checks = [];\n" ++
            "  const el = (id) => document.getElementById(id);\n" ++
            "  const form = document.getElementById('f');\n" ++
            "\n" ++
            "  checks.push(el('r').validity.valueMissing === true);\n" ++
            "  checks.push(el('r').validity.valid === false);\n" ++
            "  el('r').value = 'x';\n" ++
            "  checks.push(el('r').validity.valueMissing === false);\n" ++
            "  checks.push(el('r').validity.valid === true);\n" ++
            "\n" ++
            "  el('e').value = 'not-an-email';\n" ++
            "  checks.push(el('e').validity.typeMismatch === true);\n" ++
            "  el('e').value = 'a@b.com';\n" ++
            "  checks.push(el('e').validity.typeMismatch === false);\n" ++
            "\n" ++
            "  el('u').value = 'not-a-url';\n" ++
            "  checks.push(el('u').validity.typeMismatch === true);\n" ++
            "  el('u').value = 'https://ks.invalid';\n" ++
            "  checks.push(el('u').validity.typeMismatch === false);\n" ++
            "\n" ++
            "  el('p').value = 'abc';\n" ++
            "  checks.push(el('p').validity.patternMismatch === true);\n" ++
            "  el('p').value = 'ABC';\n" ++
            "  checks.push(el('p').validity.patternMismatch === false);\n" ++
            "\n" ++
            "  el('ml').value = 'ab';\n" ++
            "  checks.push(el('ml').validity.tooLong === false);\n" ++
            "\n" ++
            "  el('mn').value = 'abc';\n" ++
            "  checks.push(el('mn').validity.tooShort === false);\n" ++
            "\n" ++
            "  el('num').value = '-1';\n" ++
            "  checks.push(el('num').validity.rangeUnderflow === true);\n" ++
            "  el('num').value = '11';\n" ++
            "  checks.push(el('num').validity.rangeOverflow === true);\n" ++
            "  el('num').value = '3';\n" ++
            "  checks.push(el('num').validity.stepMismatch === true);\n" ++
            "  el('num').value = '4';\n" ++
            "  checks.push(el('num').validity.stepMismatch === false);\n" ++
            "\n" ++
            "  checks.push(el('cb').validity.valueMissing === true);\n" ++
            "  el('cb').checked = true;\n" ++
            "  checks.push(el('cb').validity.valueMissing === false);\n" ++
            "\n" ++
            "  checks.push(el('ta').validity.valueMissing === true);\n" ++
            "  el('ta').value = 'x';\n" ++
            "  checks.push(el('ta').validity.valueMissing === false);\n" ++
            "\n" ++
            "  checks.push(el('sel').validity.valueMissing === true);\n" ++
            "  el('sel').value = 'a';\n" ++
            "  checks.push(el('sel').validity.valueMissing === false);\n" ++
            "\n" ++
            "  checks.push(el('disabled').willValidate === false);\n" ++
            "  checks.push(el('hidden').willValidate === false);\n" ++
            "  checks.push(el('r').willValidate === true);\n" ++
            "  checks.push(el('in-fs').willValidate === false);\n" ++
            "\n" ++
            "  el('custom').setCustomValidity('oh no');\n" ++
            "  checks.push(el('custom').validationMessage === 'oh no');\n" ++
            "  checks.push(el('custom').validity.customError === true);\n" ++
            "  checks.push(el('custom').validity.valid === false);\n" ++
            "  el('custom').setCustomValidity('');\n" ++
            "  checks.push(el('custom').validity.customError === false);\n" ++
            "\n" ++
            "  el('r').value = '';\n" ++
            "  let invalidCount = 0;\n" ++
            "  el('r').addEventListener('invalid', () => { invalidCount++; });\n" ++
            "  const valid = el('r').checkValidity();\n" ++
            "  checks.push(valid === false);\n" ++
            "  checks.push(invalidCount === 1);\n" ++
            "\n" ++
            "  el('r').value = 'x';\n" ++
            "  el('e').value = 'a@b.com';\n" ++
            "  el('u').value = 'https://ks.invalid';\n" ++
            "  el('p').value = 'ABC';\n" ++
            "  el('ml').value = 'ab';\n" ++
            "  el('mn').value = 'abc';\n" ++
            "  el('num').value = '4';\n" ++
            "  checks.push(form.checkValidity() === true);\n" ++
            "\n" ++
            "  el('e').value = 'bad';\n" ++
            "  checks.push(form.checkValidity() === false);\n" ++
            "\n" ++
            "  checks.push(Object.prototype.toString.call(el('r').validity) === '[object ValidityState]');\n" ++
            "  return checks.every(Boolean);\n" ++
            "})()",
        );
    }

    // Test 2: a user-typed non-number in type=number is sanitized to an empty value
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body><input id=\"num\" type=\"number\" min=\"0\" max=\"10\" step=\"2\"></body></html>",
        );
    }
    if (ok) {
        ok = clickSelectorExpr(
            client,
            "(() => { const r = document.querySelector('#num').getBoundingClientRect(); return JSON.stringify({x: r.left + r.width / 2, y: r.top + r.height / 2}); })()",
        );
    }
    if (ok) {
        ok = typeText(client, "e");
    }
    if (ok) {
        ok = client.evalTrue("document.getElementById('num').value === ''");
    }

    // Note: 4 test.fails cases in TS (maxlength typing cap, tooLong after drop, tooShort, badInput)
    // are known upstream gaps and are not asserted as hard passes.
    recordCase(res, "forms-validation-demo", ok);
}

// ---------------------------------------------------------------------------
// 8. forms-value-repaint-demo (test/e2e/demo/forms-value-repaint-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFormsValueRepaintDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body>" ++
            "  <input id=\"i\" type=\"text\" value=\"aa\" style=\"font-size:32px;width:400px\">" ++
            "  <textarea id=\"t\" style=\"font-size:32px;width:400px;height:100px\">bb</textarea>" ++
            "</body></html>",
        );
    }
    if (ok) {
        const before_opt = captureScreenshotPng(client, client.alloc);
        if (before := before_opt) {
            defer client.alloc.free(before);
            if (client.evalTrue(
                "(() => {\n" ++
                "  const i = document.getElementById('i');\n" ++
                "  const t = document.getElementById('t');\n" ++
                "  i.value = 'WWWWWWWWWW';\n" ++
                "  t.value = 'MMMMMMMMMM';\n" ++
                "  return i.value === 'WWWWWWWWWW' &&\n" ++
                "    i.getAttribute('value') === 'aa' &&\n" ++
                "    t.value === 'MMMMMMMMMM' &&\n" ++
                "    t.getAttribute('value') === null;\n" ++
                "})()",
            )) {
                const after_opt = captureScreenshotPng(client, client.alloc);
                if (after := after_opt) {
                    defer client.alloc.free(after);
                    if (std.mem.eql(u8, before, after)) {
                        ok = false;
                    }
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
    recordCase(res, "forms-value-repaint-demo", ok);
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
    runFormsSelectDropdownDemo(&client, res);
    runFormsSelectionDemo(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFormsSelectionPaintDemo(&client, res);
    runFormsStepNumericDemo(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFormsTextareaBidi(&client, res);
    runFormsTextareaDefaultPaint(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFormsValidationDemo(&client, res);
    runFormsValueRepaintDemo(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 55 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
