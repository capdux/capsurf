// test/e2e/cp/test_direct_cdp_e2e_batch15.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 15 (4-thread concurrent, 32MB stack)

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

fn extractJsonString(json: []const u8, key: []const u8): ([]const u8)? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":\"", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) orelse return null;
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
    const pos = pos_opt orelse return null;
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

fn clickSelector(client: *DirectCdpClient, selector_expr: []const u8): bool {
    const res = client.eval(selector_expr) catch return false;
    defer client.alloc.free(res);
    if (std.mem.indexOf(u8, res, "\"exceptionDetails\"") != null) return false;
    const json_str = extractJsonString(res, "value") orelse return false;
    const x = extractJsonNumber(json_str, "x") orelse return false;
    const y = extractJsonNumber(json_str, "y") orelse return false;
    if (!dispatchMouse(client, "mouseMoved", x, y, "", 0, 0)) return false;
    if (!dispatchMouse(client, "mousePressed", x, y, "left", 1, 1)) return false;
    return dispatchMouse(client, "mouseReleased", x, y, "left", 0, 1);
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

// 1. webkit-box-line-clamp
fn runWebkitBoxLineClamp(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<div></div>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  document.body.innerHTML = `" ++
            "    <div id=plain style=\"display:-webkit-box\">x</div>" ++
            "    <div id=clamped style=\"width:200px;font:16px/20px sans-serif;display:-webkit-box;-webkit-box-orient:vertical;-webkit-line-clamp:2;overflow:hidden\">" ++
            "      one two three four five six seven eight nine ten eleven twelve thirteen fourteen</div>" ++
            "    <div id=unclamped style=\"width:200px;font:16px/20px sans-serif\">" ++
            "      one two three four five six seven eight nine ten eleven twelve thirteen fourteen</div>" ++
            "    <div id=horiz style=\"display:-webkit-box;-webkit-box-orient:horizontal;-webkit-line-clamp:2\">x</div>" ++
            "    <div id=row style=\"display:-webkit-box\"><div style=\"width:50px;height:20px\"></div><div style=\"width:50px;height:20px\"></div></div>" ++
            "    <div id=col style=\"display:-webkit-box;-webkit-box-orient:vertical\"><div style=\"width:50px;height:20px\"></div><div style=\"width:50px;height:20px\"></div></div>`;" ++
            "  const cs = (id) => getComputedStyle(document.getElementById(id));" ++
            "  const h = (id) => document.getElementById(id).getBoundingClientRect().height;" ++
            "  return cs('plain').display === '-webkit-box' &&" ++
            "    cs('clamped').display === 'flow-root' &&" ++
            "    cs('horiz').display === '-webkit-box' &&" ++
            "    cs('clamped').getPropertyValue('-webkit-line-clamp') === '2' &&" ++
            "    h('clamped') <= 45 &&" ++
            "    h('unclamped') >= h('clamped') + 20 &&" ++
            "    h('row') === 20 &&" ++
            "    h('col') === 40;" ++
            "})()",
        );
    }
    recordCase(res, "webkit-box-line-clamp", ok);
}

// 2. white-space-pre-line
fn runWhiteSpacePreLine(client: *DirectCdpClient, res: *SuiteResult) {
    const html =
        "<!doctype html><html><body style=\"margin:20px;font:16px/20px sans-serif\">" ++
        "<a id=\"pill\" style=\"display:inline-flex;align-items:center;justify-content:center;padding:12px 24px;border:1px solid #000;border-radius:9999px\">" ++
        "<span id=\"label\" style=\"white-space:pre-line\"> Start building for free </span></a>" ++
        "</body></html>";

    let ok = navigateDataHtml(client, client.alloc, html);
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const a = document.getElementById('pill').getBoundingClientRect();" ++
            "  const s = document.getElementById('label').getBoundingClientRect();" ++
            "  const pill = Math.round(a.height);" ++
            "  const label = Math.round(s.height);" ++
            "  return label <= 20 && pill <= 48;" ++
            "})()",
        );
    }
    recordCase(res, "white-space-pre-line", ok);
}

// 3. window-global-scope
fn runWindowGlobalScope(client: *DirectCdpClient, res: *SuiteResult) {
    // Case 3.1: assigning an unforgeable window property no-ops instead of throwing
    let ok = navigateDataHtml(
        client,
        client.alloc,
        "<script>" ++
        "  window.__r = {};" ++
        "  try { window.document = 5; __r.sloppy = 'no-op'; }" ++
        "  catch (e) { __r.sloppy = 'throw: ' + e.message; }" ++
        "  try { window.window = 5; __r.sloppyWindow = 'no-op'; }" ++
        "  catch (e) { __r.sloppyWindow = 'throw: ' + e.message; }" ++
        "  __r.documentIntact = !!(window.document && window.document.getElementById);" ++
        "  __r.windowIntact = window.window === window;" ++
        "  (function () {" ++
        "    'use strict';" ++
        "    try { window.document = 5; __r.strict = 'no throw'; }" ++
        "    catch (e) { __r.strict = e.constructor.name; }" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const r = globalThis.__r;" ++
            "  return r && r.sloppy === 'no-op' && r.sloppyWindow === 'no-op' &&" ++
            "    r.documentIntact === true && r.windowIntact === true && r.strict === 'TypeError';" ++
            "})()",
        );
    }

    // Case 3.2: an accessor defined on window is readable as a bare global
    if (ok) {
        ok = navigateDataHtml(
            client,
            client.alloc,
            "<script>" ++
            "  window.__r = {};" ++
            "  var backing = { n: 1 };" ++
            "  Object.defineProperty(window, 'liveHandle', {" ++
            "    configurable: true," ++
            "    get: function () { return backing; }" ++
            "  });" ++
            "  __r.viaWindow = window.liveHandle.n;" ++
            "  try { __r.bare = liveHandle.n; } catch (e) { __r.bare = 'throw: ' + e.message; }" ++
            "  backing = { n: 2 };" ++
            "  try { __r.bareAfterSwap = liveHandle.n; } catch (e) { __r.bareAfterSwap = 'throw: ' + e.message; }" ++
            "  window.liveHandle = { n: 99 };" ++
            "  __r.afterAssign = window.liveHandle.n;" ++
            "  (function () {" ++
            "    'use strict';" ++
            "    try { window.liveHandle = { n: 99 }; __r.strictAssign = 'no throw'; }" ++
            "    catch (e) { __r.strictAssign = e.constructor.name; }" ++
            "  })();" ++
            "</script>" ++
            "<script>" ++
            "  try { window.__r.bareFromNextScript = liveHandle.n; }" ++
            "  catch (e) { window.__r.bareFromNextScript = 'throw: ' + e.message; }" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const r = globalThis.__r;" ++
                "  return r && r.viaWindow === 1 && r.bare === 1 &&" ++
                "    r.bareAfterSwap === 2 && r.afterAssign === 2 &&" ++
                "    r.strictAssign === 'TypeError' && r.bareFromNextScript === 2;" ++
                "})()",
            );
        }
    }

    // Case 3.3: install(window) publishes both accessors and values to bare scope
    if (ok) {
        ok = navigateDataHtml(
            client,
            client.alloc,
            "<script>" ++
            "  var lib = {" ++
            "    document: document," ++
            "    window: window," ++
            "    Path: function Path() {}," ++
            "    settings: { applyMatrix: true }" ++
            "  };" ++
            "  Object.defineProperty(lib, 'view', {" ++
            "    enumerable: true," ++
            "    get: function () { return { pixelRatio: 2 }; }" ++
            "  });" ++
            "  function install(scope) {" ++
            "    ['view'].forEach(function (key) {" ++
            "      Object.defineProperty(scope, key, {" ++
            "        configurable: true," ++
            "        get: function () { return lib[key]; }" ++
            "      });" ++
            "    });" ++
            "    for (var key in lib) if (lib[key]) scope[key] = lib[key];" ++
            "  }" ++
            "  window.__r = {};" ++
            "  try { install(window); __r.install = 'ok'; }" ++
            "  catch (e) { __r.install = 'throw: ' + e.message; }" ++
            "  __r.bareView = typeof view === 'object' && view.pixelRatio;" ++
            "  __r.barePath = typeof Path;" ++
            "  __r.bareSettings = settings.applyMatrix;" ++
            "  __r.documentIntact = !!document.getElementById;" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const r = globalThis.__r;" ++
                "  return r && r.install === 'ok' && r.bareView === 2 &&" ++
                "    r.barePath === 'function' && r.bareSettings === true && r.documentIntact === true;" ++
                "})()",
            );
        }
    }

    // Case 3.4: engine-synthesized events survive a page overwriting window.Event
    if (ok) {
        ok = navigateDataHtml(
            client,
            client.alloc,
            "<script>" ++
            "  window.__r = { fired: [] };" ++
            "  document.addEventListener('DOMContentLoaded', function () { __r.fired.push('DOMContentLoaded'); });" ++
            "  window.addEventListener('load', function () { __r.fired.push('load'); });" ++
            "  function LibEvent(type) { this.type = type; }" ++
            "  window.Event = LibEvent;" ++
            "  __r.globalEventIsLibs = Event === LibEvent;" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const r = globalThis.__r;" ++
                "  return r && r.globalEventIsLibs === true &&" ++
                "    JSON.stringify(r.fired) === JSON.stringify(['DOMContentLoaded', 'load']);" ++
                "})()",
            );
        }
    }

    // Case 3.5: CDP input and history survive a page overwriting the event globals
    if (ok) {
        ok = navigateDataHtml(
            client,
            client.alloc,
            "<input id=\"t\" type=\"text\">" ++
            "<script>" ++
            "  window.__r = { seen: [] };" ++
            "  ['MouseEvent','PointerEvent','WheelEvent','InputEvent','KeyboardEvent','HashChangeEvent','PopStateEvent']" ++
            "    .forEach(function (n) { window[n] = function Hijacked() {}; });" ++
            "  __r.hijacked = typeof MouseEvent === 'function' && MouseEvent.name === 'Hijacked';" ++
            "  ['click','input','popstate','hashchange'].forEach(function (t) {" ++
            "    (t === 'popstate' || t === 'hashchange' ? window : document)" ++
            "      .addEventListener(t, function () { __r.seen.push(t); });" ++
            "  });" ++
            "</script>",
        );
        if (ok) {
            ok = clickSelector(
                client,
                "(() => { const r = document.getElementById('t').getBoundingClientRect(); return JSON.stringify({x: r.left + r.width/2, y: r.top + r.height/2}); })()",
            );
        }
        if (ok) {
            ok = typeText(client, "hi");
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  history.pushState({ a: 1 }, '', location.href + '#one');" ++
                "  history.back();" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) {
            * = usleep(300_000);
            ok = client.evalTrue(
                "(() => {" ++
                "  const out = globalThis.__r;" ++
                "  const value = document.getElementById('t').value;" ++
                "  return out && out.hijacked === true &&" ++
                "    out.seen.includes('click') && out.seen.includes('input') && value === 'hi';" ++
                "})()",
            );
        }
    }

    // Case 3.6: a write to a shim-owned window getter still lands
    if (ok) {
        ok = navigateDataHtml(
            client,
            client.alloc,
            "<script>" ++
            "  window.__r = {};" ++
            "  var real = window.fetch;" ++
            "  var calls = 0;" ++
            "  window.fetch = function (input, init) { calls++; return real(input, init); };" ++
            "  __r.replaced = window.fetch !== real;" ++
            "  __r.bareReplaced = fetch !== real;" ++
            "  fetch('data:text/plain,ok');" ++
            "  __r.calls = calls;" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const r = globalThis.__r;" ++
                "  return r && r.replaced === true && r.bareReplaced === true && r.calls === 1;" ++
                "})()",
            );
        }
    }

    recordCase(res, "window-global-scope", ok);
}

// 4. window-navigation
fn runWindowNavigation(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  window.__checked = 'skipped';" ++
        "  if ('navigation' in window && window.navigation) {" ++
        "    window.navigation.addEventListener('navigate', function () {});" ++
        "    window.__checked = 'listened';" ++
        "  }" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue("Reflect.get(globalThis, '__checked') === 'skipped'");
    }
    recordCase(res, "window-navigation", ok);
}

// 5. window-page-functions
fn runWindowPageFunctions(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>t</title><script>" ++
        "  var arrow = () => {}; window.setTimeout = arrow;" ++
        "  var method = ({ m() {} }).m; window.requestAnimationFrame = method;" ++
        "  var bound = function () {}.bind(null); window.addEventListener = bound;" ++
        "  var viaBoa = new Function('a', 'var f = function () {}; a.setInterval = f; return a.setInterval === f;')(window);" ++
        "  document.title = JSON.stringify([window.setTimeout === arrow, window.requestAnimationFrame === method, window.addEventListener === bound, viaBoa]);" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue("document.title === '[true,true,true,true]'");
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><title>t</title><script>" ++
            "  var fresh = function () {}.bind(null); window.pageHook = fresh;" ++
            "  var proxied = new Proxy(() => {}, {}); window.pageProxy = proxied;" ++
            "  document.title = JSON.stringify([window.pageHook === fresh, window.pageProxy === proxied]);" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue("document.title === '[true,true]'");
        }
    }
    recordCase(res, "window-page-functions", ok);
}

// 6. writing-suggestions
fn runWritingSuggestions(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<div id=\"off\" writingsuggestions=\"FaLsE\"><span id=\"inherit\"></span><b id=\"on\" writingsuggestions=\"foo\"></b></div>" ++
        "<i id=\"plain\"></i>" ++
        "<script>" ++
        "  (function () {" ++
        "    var get = function (id) { return document.getElementById(id); };" ++
        "    var plain = get('plain');" ++
        "    var setTo = function (v) { plain.writingSuggestions = v; return plain.getAttribute('writingsuggestions'); };" ++
        "    globalThis.__wsReport = JSON.stringify({" ++
        "      computed: ['off', 'inherit', 'on', 'plain'].map(function (id) { return get(id).writingSuggestions; })," ++
        "      written: [setTo('TrUe'), setTo(false), setTo('')]," ++
        "      afterEmpty: plain.writingSuggestions," ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  if (!globalThis.__wsReport) return false;" ++
            "  const r = JSON.parse(globalThis.__wsReport);" ++
            "  return JSON.stringify(r.computed) === JSON.stringify(['false', 'false', 'true', 'true']) &&" ++
            "    JSON.stringify(r.written) === JSON.stringify(['TrUe', 'false', '']) &&" ++
            "    r.afterEmpty === 'true';" ++
            "})()",
        );
    }
    recordCase(res, "writing-suggestions", ok);
}

// 7. xhtml-doctype-parser-routing
fn runXhtmlDoctypeParserRouting(client: *DirectCdpClient, res: *SuiteResult) {
    // Case 7.1: DOCTYPE-first XHTML keeps the XML parser and its CDATA stylesheet
    const xhtml =
        "<!DOCTYPE html PUBLIC \"-//W3C//DTD XHTML 1.0 Strict//EN\" \"http://www.w3.org/TR/xhtml1/DTD/xhtml1-strict.dtd\">\n" ++
        "<html xmlns=\"http://www.w3.org/1999/xhtml\">\n" ++
        " <head>\n" ++
        "  <title>CSS Reftest Reference</title>\n" ++
        "  <style type=\"text/css\"><![CDATA[\n" ++
        "  div\n" ++
        "  {\n" ++
        "  background-color: green;\n" ++
        "  height: 100px;\n" ++
        "  width: 100px;\n" ++
        "  }\n" ++
        "  ]]></style>\n" ++
        " </head>\n" ++
        " <body>\n" ++
        "  <p>Test passes if there is a filled green square and <strong>no red</strong>.</p>\n" ++
        "  <div></div>\n" ++
        " </body>\n" ++
        "</html>";

    let ok = client.setContent(xhtml);
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const div = document.querySelector('div');" ++
            "  const rect = div.getBoundingClientRect();" ++
            "  const cs = getComputedStyle(div);" ++
            "  const styleText = document.querySelector('style').textContent ?? '';" ++
            "  const childTypes = [...document.childNodes].map((n) => n.nodeType);" ++
            "  return rect.width === 100 && rect.height === 100 &&" ++
            "    cs.backgroundColor === 'rgb(0, 128, 0)' &&" ++
            "    !styleText.includes('CDATA') &&" ++
            "    document.firstChild === document.doctype &&" ++
            "    JSON.stringify(childTypes) === '[10,1]';" ++
            "})()",
        );
    }

    // Case 7.2: an HTML doctype stays HTML when its line mentions xhtml later on
    if (ok) {
        const minified_html =
            "<!DOCTYPE html><html><head><link rel=\"preconnect\" href=\"https://a.example/\">" ++
            "<link rel=\"preconnect\" href=\"https://b.example/\"><title>Maps-like</title>" ++
            "<script>window.__isXml = document.contentType === 'application/xhtml+xml';</script>" ++
            "</head><body><p>body text</p></body></html>";
        ok = client.setContent(minified_html);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const head = [...document.head.children].map((e) => e.nodeName);" ++
                "  return document.querySelector('title').parentNode.nodeName === 'HEAD' &&" ++
                "    JSON.stringify(head) === JSON.stringify(['LINK', 'LINK', 'TITLE', 'SCRIPT']) &&" ++
                "    document.querySelector('link').childNodes.length === 0 &&" ++
                "    window.__isXml === false &&" ++
                "    document.body.innerText.trim() === 'body text';" ++
                "})()",
            );
        }
    }

    // Case 7.3: a tag inside a prolog comment does not end the XHTML sniff
    if (ok) {
        const commented_xhtml =
            "<!DOCTYPE html><!-- <svg> --><html xmlns=\"http://www.w3.org/1999/xhtml\"><head><title>t</title>" ++
            "<style><![CDATA[ div { width: 100px; height: 10px; } ]]></style></head><body><div></div></body></html>";
        ok = client.setContent(commented_xhtml);
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const styleText = document.querySelector('style')?.textContent ?? '';" ++
                "  const width = document.querySelector('div')?.getBoundingClientRect().width;" ++
                "  return !styleText.includes('CDATA') && width === 100;" ++
                "})()",
            );
        }
    }

    // Case 7.4: XHTML sniff ignores comments and tag-name prefixes
    if (ok) {
        const self_closed_script_head =
            "<head><script type=\"application/json\" id=\"first\" />" ++
            "<script type=\"application/json\" id=\"second\">{\"ok\":true}</script></head><body></body>";
        const m1 = "<!DOCTYPE html><!-- XHTML --><html>" ++ self_closed_script_head ++ "</html>";
        const m2 = "<!DOCTYPE html><htmlish xmlns=\"http://www.w3.org/1999/xhtml\">" ++ self_closed_script_head ++ "</htmlish>";
        const m3 = "<htmlish xmlns=\"http://www.w3.org/1999/xhtml\">" ++ self_closed_script_head ++ "</htmlish>";
        const markers: [3][]const u8 = [m1, m2, m3];
        for (html_str of markers) {
            if (!client.setContent(html_str)) {
                ok = false;
                break;
            }
            if (!client.evalTrue("document.documentElement.localName === 'html' && document.querySelectorAll('script').length === 1")) {
                ok = false;
                break;
            }
        }
    }

    // Case 7.5: getOuterHTML restores a source doctype that follows comments
    if (ok) {
        ok = client.setContent("<!-- a -->\n<!----><!doctype html><p>x</p>");
        if (ok) {
            const resp = client.send("DOM.getOuterHTML", "{\"nodeId\":0,\"includeDoctype\":true}") catch null;
            if (r := resp) {
                defer client.alloc.free(r);
                const outer = extractJsonString(r, "outerHTML") orelse "";
                const has_prefix = std.mem.startsWith(u8, outer, "<!-- a -->\\n<!----><!DOCTYPE html><html>") ||
                    std.mem.startsWith(u8, outer, "<!-- a --><!----><!DOCTYPE html><html>");
                ok = has_prefix && client.evalTrue("document.compatMode === 'CSS1Compat'");
            } else {
                ok = false;
            }
        }
    }

    recordCase(res, "xhtml-doctype-parser-routing", ok);
}

// 8. xpath
fn runXpath(client: *DirectCdpClient, res: *SuiteResult) {
    // Case 8.1: document.evaluate answers as Chrome does, during parse and after
    const page_html =
        "<!doctype html><html><head><title>XPath</title>" ++
        "<link rel=\"stylesheet\" href=\"/a.css\"><link as=\"fetch\" rel=\"preload\" href=\"/maps/preview?pb=1\">" ++
        "<script>" ++
        "  window.__init = document.evaluate(\"//link[@as='fetch' and @rel='preload']\", document.head, null," ++
        "    XPathResult.FIRST_ORDERED_NODE_TYPE, null).singleNodeValue.getAttribute('href');" ++
        "  try { document.evaluate('//li', document, null, XPathResult.NUMBER_TYPE, null).singleNodeValue; window.__native = 'no error'; }" ++
        "  catch (e) { window.__native = e.name; }" ++
        "</script></head>" ++
        "<body><h1 id=\"top\">Title  here </h1>" ++
        "<nav><a href=\"/one\" id=\"b\">One</a> <a HREF=\"/two\" id=\"c\">Two</a></nav>" ++
        "<ul id=\"list\"><li>1</li><li>2</li><li>3</li><li>4</li></ul>" ++
        "<p>alpha<!-- note -->beta</p>" ++
        "<svg><circle r=\"1\"></circle></svg>" ++
        "</body></html>";

    let ok = client.setContent(page_html);
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const X = XPathResult;" ++
            "  const ev = (e, t = 0, ctx = document) => document.evaluate(e, ctx, null, t, null);" ++
            "  const snap = (e, ctx) => { const r = ev(e, X.ORDERED_NODE_SNAPSHOT_TYPE, ctx); return Array.from({ length: r.snapshotLength }, (_, i) => r.snapshotItem(i)); };" ++
            "  const text = (nodes) => nodes.map((n) => n.nodeType === 2 ? n.value : n.textContent);" ++
            "  const err = (f) => { try { f(); return 'no error'; } catch (e) { return e.name; } };" ++
            "  const it = ev('//li', X.ORDERED_NODE_ITERATOR_TYPE);" ++
            "  const first = it.iterateNext().textContent;" ++
            "  const second = it.iterateNext().textContent;" ++
            "  document.getElementById('list').appendChild(document.createElement('li'));" ++
            "  const invalid = it.invalidIteratorState;" ++
            "  const afterMutation = err(() => it.iterateNext());" ++
            "  document.getElementById('list').lastChild.remove();" ++
            "  const actual = {" ++
            "    init: window.__init," ++
            "    nativeWrongAccessor: window.__native," ++
            "    globals: [typeof XPathResult, X.FIRST_ORDERED_NODE_TYPE, typeof XPathEvaluator, typeof XPathExpression]," ++
            "    anyType: ev('//li').resultType," ++
            "    upperCase: snap('//LI').length," ++
            "    svgUnprefixed: snap('//svg').length," ++
            "    svgByLocalName: snap(\"//*[local-name()='svg']\").length," ++
            "    positions: text(snap('//li[position() > 2]'))," ++
            "    lastItem: text(snap('//li[last()]'))," ++
            "    reverseAxis: text(snap('//li[3]/preceding-sibling::li[1]'))," ++
            "    ancestor: snap('//a[1]/ancestor::*[1]')[0].localName," ++
            "    union: snap('//p | //h1').map((n) => n.localName)," ++
            "    attrs: text(snap('//a/@href'))," ++
            "    attrCaseInsensitive: text(snap(\"//a[@HREF='/two']\"))," ++
            "    textNodes: text(snap('//p/text()'))," ++
            "    relative: text(snap('li[2]', document.getElementById('list')))," ++
            "    parent: snap('..', document.getElementById('list'))[0].localName," ++
            "    ids: text(snap(\"id('c b')\"))," ++
            "    count: ev('count(//li)', X.NUMBER_TYPE).numberValue," ++
            "    string: ev('string(//h1)', X.STRING_TYPE).stringValue," ++
            "    normalized: ev('normalize-space(//h1)', X.STRING_TYPE).stringValue," ++
            "    boolean: ev('boolean(//nav) and not(//table)', X.BOOLEAN_TYPE).booleanValue," ++
            "    substring: ev(\"substring('12345', 1.5, 2.6)\", X.STRING_TYPE).stringValue," ++
            "    translate: ev(\"translate('bar', 'abc', 'ABC')\", X.STRING_TYPE).stringValue," ++
            "    sum: ev('sum(//li)', X.NUMBER_TYPE).numberValue," ++
            "    arithmetic: ev('7 mod 3 + 2 * 3 div 4 - -1', X.NUMBER_TYPE).numberValue," ++
            "    infinity: ev('string(1 div 0)', X.STRING_TYPE).stringValue," ++
            "    bigNumber: ev('string(1000000 * 1000000 * 1000000000)', X.STRING_TYPE).stringValue," ++
            "    compareSets: ev('//li = 3', X.BOOLEAN_TYPE).booleanValue," ++
            "    expression: document.createExpression('//a').evaluate(document, X.ORDERED_NODE_SNAPSHOT_TYPE).snapshotLength," ++
            "    evaluator: new XPathEvaluator().evaluate('name(//nav/*[2])', document, null, X.STRING_TYPE, null).stringValue," ++
            "    iterator: [first, second, invalid, afterMutation]," ++
            "    syntaxError: err(() => ev('//['))," ++
            "    namespaceError: err(() => ev('//x:y'))," ++
            "    typeError: err(() => ev('count(//li)', X.ORDERED_NODE_SNAPSHOT_TYPE))," ++
            "    illegalConstructor: err(() => new XPathResult())" ++
            "  };" ++
            "  const expected = {" ++
            "    init: '/maps/preview?pb=1'," ++
            "    nativeWrongAccessor: 'TypeError'," ++
            "    globals: ['function', 9, 'function', 'function']," ++
            "    anyType: 4," ++
            "    upperCase: 4," ++
            "    svgUnprefixed: 0," ++
            "    svgByLocalName: 1," ++
            "    positions: ['3', '4']," ++
            "    lastItem: ['4']," ++
            "    reverseAxis: ['2']," ++
            "    ancestor: 'nav'," ++
            "    union: ['h1', 'p']," ++
            "    attrs: ['/one', '/two']," ++
            "    attrCaseInsensitive: ['Two']," ++
            "    textNodes: ['alpha', 'beta']," ++
            "    relative: ['2']," ++
            "    parent: 'body'," ++
            "    ids: ['One', 'Two']," ++
            "    count: 4," ++
            "    string: 'Title  here '," ++
            "    normalized: 'Title here'," ++
            "    boolean: true," ++
            "    substring: '234'," ++
            "    translate: 'BAr'," ++
            "    sum: 10," ++
            "    arithmetic: 3.5," ++
            "    infinity: 'Infinity'," ++
            "    bigNumber: '1000000000000000000000'," ++
            "    compareSets: true," ++
            "    expression: 2," ++
            "    evaluator: 'a'," ++
            "    iterator: ['1', '2', true, 'InvalidStateError']," ++
            "    syntaxError: 'SyntaxError'," ++
            "    namespaceError: 'NamespaceError'," ++
            "    typeError: 'TypeError'," ++
            "    illegalConstructor: 'TypeError'" ++
            "  };" ++
            "  return JSON.stringify(actual) === JSON.stringify(expected);" ++
            "})()",
        );
    }

    // Case 8.2: document.evaluate reuses a supplied XPathResult
    if (ok) {
        ok = client.setContent(
            "<p id=\"first\">first</p><p id=\"second\">second</p>" ++
            "<script>" ++
            "  window.__bigintXPathType = () => {" ++
            "    try {" ++
            "      document.evaluate('count(//p)', document, null, BigInt(1), null);" ++
            "      return '';" ++
            "    } catch (error) {" ++
            "      return error.name;" ++
            "    }" ++
            "  };" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const result = document.evaluate('//p', document, null, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null);" ++
                "  const reused = document.evaluate(\"//p[@id='second']\", document, null, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, result);" ++
                "  let invalidResult = '';" ++
                "  try { document.evaluate('//p', document, null, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, {}); } catch (error) { invalidResult = error.name; }" ++
                "  const coercedTypes = [" ++
                "    document.evaluate('count(//p)', document, null, 1.9, null).resultType," ++
                "    document.evaluate('count(//p)', document, null, 65536, null).resultType" ++
                "  ];" ++
                "  const actual = {" ++
                "    sameObject: reused === result," ++
                "    snapshotLength: result.snapshotLength," ++
                "    secondId: result.snapshotItem(0)?.id ?? null," ++
                "    invalidResult," ++
                "    coercedTypes," ++
                "    bigintType: window.__bigintXPathType()" ++
                "  };" ++
                "  return actual.sameObject === true && actual.snapshotLength === 1 &&" ++
                "    actual.secondId === 'second' && actual.invalidResult === 'TypeError' &&" ++
                "    actual.bigintType === 'TypeError' && JSON.stringify(actual.coercedTypes) === '[1,1]';" ++
                "})()",
            );
        }
    }

    // Case 8.3: XPathResult constants are read-only on the interface and its prototype
    if (ok) {
        ok = client.setContent("<ul><li>1</li></ul>");
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const r = document.evaluate('//li', document, null, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null);" ++
                "  XPathResult.ANY_TYPE = 42;" ++
                "  r.NUMBER_TYPE = 42;" ++
                "  return JSON.stringify([r.ORDERED_NODE_SNAPSHOT_TYPE, XPathResult.prototype.FIRST_ORDERED_NODE_TYPE, XPathResult.ANY_TYPE, r.NUMBER_TYPE]) === '[7,9,0,1]';" ++
                "})()",
            );
        }
    }

    // Case 8.4: XPathNSResolver preserves callback semantics and converts return values
    if (ok) {
        ok = client.setContent("<root></root>");
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  let gets = 0;" ++
                "  let calls = 0;" ++
                "  let correctThis = true;" ++
                "  let resolvedPrefix = '';" ++
                "  const lookup = function (prefix) {" ++
                "    calls++;" ++
                "    correctThis = correctThis && this === resolver;" ++
                "    resolvedPrefix = prefix;" ++
                "    return '';" ++
                "  };" ++
                "  const resolver = { get lookupNamespaceURI() { gets++; return lookup; } };" ++
                "  const evaluate = (nsr) => document.evaluate('/foo:bar', document.documentElement, nsr, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null);" ++
                "  const emptyNamespace = evaluate(resolver).snapshotLength;" ++
                "  evaluate(resolver);" ++
                "  const primitiveReturns = [0, false].map((value) => evaluate(() => value).resultType);" ++
                "  const nullishErrors = [null, undefined].map((value) => {" ++
                "    try { evaluate(() => value); return 'no error'; } catch (error) { return error.name; }" ++
                "  });" ++
                "  let symbolError = '';" ++
                "  try { evaluate(() => Symbol('namespace')); } catch (error) { symbolError = error.name; }" ++
                "  return gets === 2 && calls === 2 && correctThis === true && resolvedPrefix === 'foo' &&" ++
                "    emptyNamespace === 0 && JSON.stringify(primitiveReturns) === '[7,7]' &&" ++
                "    JSON.stringify(nullishErrors) === '[\"NamespaceError\",\"NamespaceError\"]' &&" ++
                "    symbolError === 'NamespaceError';" ++
                "})()",
            );
        }
    }

    // Case 8.5: XPath id() searches the parsed XML document tree
    if (ok) {
        ok = client.setContent("<div></div>");
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const xml = new DOMParser().parseFromString('<root><item id=\"first\"></item><item id=\"second\"></item></root>', 'text/xml');" ++
                "  const selectIds = (expr) => {" ++
                "    const r = xml.evaluate(expr, xml.documentElement, null, XPathResult.ORDERED_NODE_SNAPSHOT_TYPE, null);" ++
                "    return Array.from({ length: r.snapshotLength }, (_, i) => r.snapshotItem(i)?.getAttribute('id'));" ++
                "  };" ++
                "  return xml.contentType === 'text/xml' &&" ++
                "    JSON.stringify(selectIds('//item')) === '[\"first\",\"second\"]' &&" ++
                "    JSON.stringify(selectIds('id(\"first second\")')) === '[\"first\",\"second\"]';" ++
                "})()",
            );
        }
    }

    // Case 8.6: DOMParser XPath resolvers resolve parsed namespace declarations
    if (ok) {
        ok = client.setContent("<div></div>");
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const xml = new DOMParser().parseFromString('<html xmlns:p=\"urn:example\"><body><item></item></body></html>', 'text/xml');" ++
                "  const root = xml.documentElement;" ++
                "  const item = xml.querySelector('item');" ++
                "  if (!root || !item) return false;" ++
                "  const ns = [" ++
                "    xml.createNSResolver(xml).lookupNamespaceURI('p')," ++
                "    xml.createNSResolver(root).lookupNamespaceURI('p')," ++
                "    xml.createNSResolver(item).lookupNamespaceURI('p')," ++
                "    xml.createNSResolver(item).lookupNamespaceURI('missing')" ++
                "  ];" ++
                "  return JSON.stringify(ns) === '[\"urn:example\",\"urn:example\",\"urn:example\",null]';" ++
                "})()",
            );
        }
    }

    // Case 8.7: HTML-parsed SVG attributes retain their namespace in XPath
    if (ok) {
        ok = client.setContent(
            "<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\"><path id=\"target\" xlink:href=\"#source\"></path></svg>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const path = document.querySelector('path');" ++
                "  const attr = path.getAttributeNode('xlink:href');" ++
                "  const selected = document.evaluate('//svg:path[@xlink:href]', document," ++
                "    (prefix) => prefix === 'xlink' ? 'http://www.w3.org/1999/xlink' : prefix === 'svg' ? 'http://www.w3.org/2000/svg' : null," ++
                "    XPathResult.FIRST_ORDERED_NODE_TYPE, null).singleNodeValue;" ++
                "  return attr &&" ++
                "    JSON.stringify([attr.name, attr.prefix, attr.localName, attr.namespaceURI, attr.value]) === JSON.stringify(['xlink:href', 'xlink', 'href', 'http://www.w3.org/1999/xlink', '#source']) &&" ++
                "    path.getAttributeNS('http://www.w3.org/1999/xlink', 'href') === '#source' &&" ++
                "    selected === path;" ++
                "})()",
            );
        }
    }

    // Case 8.8: an Object.prototype member name is not an XPath function
    if (ok) {
        ok = client.setContent("<ul><li>1</li></ul>");
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const r = ['constructor()', 'toString()', \"hasOwnProperty('x')\", '__proto__()'].map((e) => {" ++
                "    try { document.evaluate(e, document, null, 0, null); return 'no error'; }" ++
                "    catch (e2) { return e2 instanceof DOMException ? e2.name : 'not a DOMException: ' + e2; }" ++
                "  });" ++
                "  return JSON.stringify(r) === '[\"SyntaxError\",\"SyntaxError\",\"SyntaxError\",\"SyntaxError\"]';" ++
                "})()",
            );
        }
    }

    // Case 8.9: an XPath iterator survives paint-only changes and dies on a tree change
    if (ok) {
        ok = client.setContent("<div style=\"height:3000px\"><ul><li>1</li><li>2</li></ul><canvas></canvas><p id=\"p\">text</p></div>");
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  window.__it = document.evaluate('//li', document, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE, null);" ++
                "  document.querySelector('canvas').getContext('2d').fillRect(0, 0, 10, 10);" ++
                "  window.scrollTo(0, 200);" ++
                "  getSelection().selectAllChildren(document.getElementById('p'));" ++
                "  return true;" ++
                "})()",
            );
        }
        if (ok) {
            ok = client.setViewport(700, 500);
        }
        if (ok) {
            ok = client.evalTrue(
                "(() => {" ++
                "  const invalid = __it.invalidIteratorState;" ++
                "  let paintRes = null;" ++
                "  try { paintRes = [invalid, __it.iterateNext().textContent]; } catch (e) { paintRes = [invalid, e.name]; }" ++
                "  const p = document.getElementById('p');" ++
                "  window.__attr = document.evaluate('//li', document, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE, null);" ++
                "  p.setAttribute('data-x', '1');" ++
                "  window.__data = document.evaluate('//li', document, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE, null);" ++
                "  p.firstChild.data = 'changed';" ++
                "  window.__child = document.evaluate('//li', document, null, XPathResult.ORDERED_NODE_ITERATOR_TYPE, null);" ++
                "  p.append('more');" ++
                "  const treeChanges = [__attr.invalidIteratorState, __data.invalidIteratorState, __child.invalidIteratorState];" ++
                "  return JSON.stringify(paintRes) === '[false,\"1\"]' && JSON.stringify(treeChanges) === '[true,true,true]';" ++
                "})()",
            );
        }
    }

    recordCase(res, "xpath", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runWebkitBoxLineClamp(&client, res);
    runWhiteSpacePreLine(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runWindowGlobalScope(&client, res);
    runWindowNavigation(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runWindowPageFunctions(&client, res);
    runWritingSuggestions(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runXhtmlDoctypeParserRouting(&client, res);
    runXpath(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 15 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
