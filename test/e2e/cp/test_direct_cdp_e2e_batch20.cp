// test/e2e/cp/test_direct_cdp_e2e_batch20.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 20 (4-thread concurrent, 32MB stack)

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

fn navigateDataHtmlWithQuery(
    client: *DirectCdpClient,
    alloc: std.mem.Allocator,
    html: []const u8,
    query: []const u8,
): bool {
    const prefix = "data:text/html,";
    const cap = prefix.len + html.len * 3 + query.len + 4;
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
    if (query.len > 0) {
        @memcpy(buf[pos .. pos + query.len], query);
        pos += query.len;
    }
    return client.navigate(buf[0..pos]);
}

fn sendSimple(client: *DirectCdpClient, method: []const u8, params: []const u8): bool {
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, method, params) catch return false;
    client.alloc.free(res);
    return true;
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

fn dispatchMouseMove(client: *DirectCdpClient, x: i32, y: i32): bool {
    let buf: [256]u8 = [0; 256];
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"mouseMoved\",\"x\":{d},\"y\":{d}}}",
        .{ x, y },
    ) catch return false;
    return sendSimple(client, "Input.dispatchMouseEvent", params);
}

fn dispatchMouseWheel(client: *DirectCdpClient, x: i32, y: i32, dx: i32, dy: i32): bool {
    let buf: [256]u8 = [0; 256];
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"mouseWheel\",\"x\":{d},\"y\":{d},\"deltaX\":{d},\"deltaY\":{d}}}",
        .{ x, y, dx, dy },
    ) catch return false;
    return sendSimple(client, "Input.dispatchMouseEvent", params);
}

fn checkEngineUrls(client: *DirectCdpClient, expected_substr: []const u8, forbidden_substr: []const u8): bool {
    const send_fn = DirectCdpClient.send;
    const hist = send_fn(client, "Page.getNavigationHistory", "{}") catch return false;
    defer client.alloc.free(hist);
    if (forbidden_substr.len > 0 && std.mem.indexOf(u8, hist, forbidden_substr) != null) return false;
    if (expected_substr.len > 0 && std.mem.indexOf(u8, hist, expected_substr) == null) return false;

    const targets = send_fn(client, "Target.getTargets", "{}") catch return false;
    defer client.alloc.free(targets);
    if (std.mem.indexOf(u8, targets, "\"type\":\"page\"") == null) return false;
    if (forbidden_substr.len > 0 && std.mem.indexOf(u8, targets, forbidden_substr) != null) return false;
    if (expected_substr.len > 0 && std.mem.indexOf(u8, targets, expected_substr) == null) return false;
    return true;
}

// 1. same-document-origin
fn runSameDocumentOrigin(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = sendSimple(client, "Page.enable", "{}");
    if (ok) {
        ok = navigateDataHtmlWithQuery(
            client,
            client.alloc,
            "<!doctype html><title>origin</title><p>origin</p>",
            "",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const NativeURL = URL;" ++
            "globalThis.URL = class extends NativeURL {" ++
            "  get origin() { return 'https://ks.invalid'; }" ++
            "};" ++
            "try { history.pushState({}, '', 'https://other.invalid/pushed'); } catch {}" ++
            "try { history.replaceState({}, '', 'https://other.invalid/replaced'); } catch {}" ++
            "try { location.hash = '#moved'; } catch {}" ++
            "globalThis.URL = NativeURL;" ++
            "return location.href.endsWith('#moved') && !location.href.includes('other.invalid');" ++
            "})()",
        );
    }
    if (ok) {
        ok = checkEngineUrls(client, "#moved", "other.invalid");
    }

    if (ok) {
        ok = navigateDataHtmlWithQuery(
            client,
            client.alloc,
            "<!doctype html><title>opaque</title><p>opaque</p>",
            "",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const href = location.href;" ++
            "try { history.pushState({}, '', 'data:text/html,elsewhere'); } catch {}" ++
            "history.replaceState({}, '', href + '#back');" ++
            "return location.href === href + '#back' && !location.href.includes('elsewhere');" ++
            "})()",
        );
    }
    if (ok) {
        ok = checkEngineUrls(client, "#back", "elsewhere");
    }
    recordCase(res, "same-document-origin", ok);
}

// 2. script-text
fn runScriptText(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script id=\"s\">var a = 1;</script>" ++
        "<script>" ++
        "  var built = document.createElement(\"script\");" ++
        "  built.text = \"window.ranFromText = true;\";" ++
        "  document.head.appendChild(built);" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const s = document.getElementById('s');" ++
            "if (!(s instanceof HTMLScriptElement)) return false;" ++
            "const initial = s.text;" ++
            "s.text = 'var b = 2;';" ++
            "const written = s.textContent;" ++
            "Reflect.set(s, 'text', null);" ++
            "const nulled = s.text;" ++
            "const ran = Reflect.get(window, 'ranFromText') === true;" ++
            "return initial === 'var a = 1;' && written === 'var b = 2;' && nulled === 'null' && ran === true;" ++
            "})()",
        );
    }
    recordCase(res, "script-text", ok);
}

// 3. smoke
fn runSmoke(client: *DirectCdpClient, res: *SuiteResult) {
    const lifecycle_html =
        "<!doctype html><html><head><meta charset=\"utf-8\" />" ++
        "<title>kitesurf lifecycle fixture</title>" ++
        "<script>" ++
        "globalThis.__ks_lifecycle_log = [];" ++
        "globalThis.__ks_lifecycle_push = (label) => globalThis.__ks_lifecycle_log.push({ label, readyState: document.readyState });" ++
        "globalThis.__ks_lifecycle_push('inline-1');" ++
        "document.addEventListener('DOMContentLoaded', () => globalThis.__ks_lifecycle_push('DOMContentLoaded'));" ++
        "document.addEventListener('readystatechange', () => globalThis.__ks_lifecycle_push('readystatechange:' + document.readyState));" ++
        "window.addEventListener('load', () => globalThis.__ks_lifecycle_push('load'));" ++
        "</script>" ++
        "</head><body><h1 id=\"hdr\">lifecycle</h1></body></html>";

    let ok = client.setContent(lifecycle_html);
    if (ok) {
        ok = client.evalTrue("String(document.title).toLowerCase().includes('kitesurf')");
    }
    if (ok) {
        ok = navigateDataHtmlWithQuery(client, client.alloc, lifecycle_html, "");
    }
    if (ok) {
        ok = client.evalTrue("document.title.toLowerCase().includes('kitesurf')");
    }
    recordCase(res, "smoke", ok);
}

// 4. stale-node-matches
fn runStaleNodeMatches(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<div id=\"host\"><a id=\"link\" href=\"/x\">x</a></div>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const link = document.getElementById('link');" ++
            "const host = document.getElementById('host');" ++
            "const before = link.matches('a');" ++
            "host.innerHTML = '<span>replaced</span>';" ++
            "let matchesTag = null;" ++
            "let closest = undefined;" ++
            "let threw = false;" ++
            "try {" ++
            "  matchesTag = link.matches('actions-caches-filter');" ++
            "  closest = link.closest('div');" ++
            "} catch (e) {" ++
            "  threw = true;" ++
            "}" ++
            "let invalidThrew = false;" ++
            "try {" ++
            "  link.matches('');" ++
            "  invalidThrew = false;" ++
            "} catch (e) {" ++
            "  invalidThrew = (e && e.name === 'SyntaxError');" ++
            "}" ++
            "return before === true && !threw && matchesTag === false && closest === null && invalidThrew === true;" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.setContent("<div id=\"host\"><a id=\"link\" href=\"/x\"><b>x</b></a></div>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(async function(){" ++
            "const host = document.getElementById('host');" ++
            "const out = {};" ++
            "const done = new Promise((resolve) => {" ++
            "  new MutationObserver((records, mo) => {" ++
            "    mo.disconnect();" ++
            "    for (const r of records) {" ++
            "      for (const n of r.removedNodes) {" ++
            "        if (n.nodeType !== 1) continue;" ++
            "        try {" ++
            "          out.count = n.querySelectorAll('*').length;" ++
            "          out.selfMatch = n.querySelectorAll('a').length;" ++
            "        } catch (e) {" ++
            "          out.threw = String(e);" ++
            "        }" ++
            "        try {" ++
            "          n.querySelectorAll('');" ++
            "          out.invalidThrew = false;" ++
            "        } catch (e) {" ++
            "          out.invalidThrew = (e && e.name === 'SyntaxError');" ++
            "        }" ++
            "      }" ++
            "    }" ++
            "    resolve();" ++
            "  }).observe(host, { childList: true });" ++
            "});" ++
            "host.innerHTML = '<span>replaced</span>';" ++
            "await done;" ++
            "return out.threw === undefined && typeof out.count === 'number' && out.invalidThrew === true;" ++
            "})()",
        );
    }
    recordCase(res, "stale-node-matches", ok);
}

// 5. table-caption-sizing
fn runTableCaptionSizing(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1200, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html>" ++
            "<style>" ++
            "  body { margin: 0; font: 16px/26px Arial, sans-serif }" ++
            "  main { width: 1200px }" ++
            "  figure {" ++
            "    display: table;" ++
            "    float: right;" ++
            "    clear: right;" ++
            "    border-collapse: collapse;" ++
            "    line-height: 0;" ++
            "    margin: .5em 0 1.3em 1.4em;" ++
            "    text-align: center;" ++
            "  }" ++
            "  figure > a { display: block; position: relative }" ++
            "  .image {" ++
            "    width: 250px;" ++
            "    height: 167px;" ++
            "    margin: 3px;" ++
            "    border: 1px solid #c8ccd1;" ++
            "  }" ++
            "  figcaption {" ++
            "    display: table-caption;" ++
            "    caption-side: bottom;" ++
            "    box-sizing: border-box;" ++
            "    padding: 0 6px 6px;" ++
            "    border: 1px solid #c8ccd1;" ++
            "    border-top: 0;" ++
            "    font-size: 88.4%;" ++
            "    line-height: 1.4em;" ++
            "    text-align: start;" ++
            "    word-break: break-word;" ++
            "  }" ++
            "  table.check { border-collapse: collapse; margin-top: 10px }" ++
            "  table.check caption, table.check td { padding: 0; border: 0 }" ++
            "  table.check td { height: 20px }" ++
            "  #multi { clear: both }" ++
            "  #multi .one { width: 100px }" ++
            "  #multi .two { width: 150px }" ++
            "  #capmin td, #capmin-after td { width: 40px }" ++
            "  #capmin caption span, #capmin-after caption span { display: block; width: 180px; height: 1px }" ++
            "  #separate { border-collapse: separate; border-spacing: 10px 0 }" ++
            "  #separate .one { width: 100px }" ++
            "  #separate .two { width: 150px }" ++
            "  #separate-margins { border-collapse: separate; border-spacing: 10px 0 }" ++
            "  #separate-margins .one { width: 100px }" ++
            "  #separate-margins .two { width: 150px }" ++
            "  #separate-margins caption { margin-inline: 17px 13px }" ++
            "  #fixed-caption-first { table-layout: fixed; width: 250px }" ++
            "  #fixed-caption-first .one { width: 100px }" ++
            "  #fixed-caption-first .two { width: 150px }" ++
            "</style>" ++
            "<main>" ++
            "  <figure>" ++
            "    <a><div class=\"image\"></div></a>" ++
            "    <figcaption>King Afonso Henriques reconquered the city from the Almoravid Empire at the 1147 siege of Lisbon.</figcaption>" ++
            "  </figure>" ++
            "  <p>On 6 August 711, Lisbon was taken by the Muslim forces of the Umayyad Caliphate. These conquerors built many mosques and houses.</p>" ++
            "</main>" ++
            "<table class=\"check\" id=\"multi\">" ++
            "  <tr><td class=\"one\" rowspan=\"2\"></td></tr>" ++
            "  <tr><td class=\"two\"></td></tr>" ++
            "  <caption>caption</caption>" ++
            "</table>" ++
            "<table class=\"check\" id=\"capmin\">" ++
            "  <caption><span></span></caption>" ++
            "  <tr><td></td></tr>" ++
            "</table>" ++
            "<table class=\"check\" id=\"capmin-after\">" ++
            "  <tr><td></td></tr>" ++
            "  <caption><span></span></caption>" ++
            "</table>" ++
            "<table class=\"check\" id=\"separate\">" ++
            "  <tr><td class=\"one\"></td><td class=\"two\"></td></tr>" ++
            "  <caption>caption</caption>" ++
            "</table>" ++
            "<table class=\"check\" id=\"separate-margins\">" ++
            "  <caption>caption</caption>" ++
            "  <tr><td class=\"one\"></td><td class=\"two\"></td></tr>" ++
            "</table>" ++
            "<table class=\"check\" id=\"fixed-caption-first\">" ++
            "  <caption>caption</caption>" ++
            "  <tr><td class=\"one\"></td><td class=\"two\"></td></tr>" ++
            "</table>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const rect = (selector) => {" ++
            "  const element = document.querySelector(selector);" ++
            "  if (!element) throw new Error('missing: ' + selector);" ++
            "  const r = element.getBoundingClientRect();" ++
            "  return { x: Math.round(r.x), width: Math.round(r.width), height: Math.round(r.height) };" ++
            "};" ++
            "const inlineRect = (selector) => {" ++
            "  const r = rect(selector);" ++
            "  return { x: r.x, width: r.width };" ++
            "};" ++
            "const geometry = {" ++
            "  figure: rect('figure')," ++
            "  image: rect('.image')," ++
            "  caption: rect('figcaption')," ++
            "  multiColumn: {" ++
            "    table: rect('#multi').width," ++
            "    caption: rect('#multi caption').width," ++
            "    cells: [rect('#multi .one').width, rect('#multi .two').width]" ++
            "  }," ++
            "  captionMinimum: {" ++
            "    table: rect('#capmin').width," ++
            "    caption: rect('#capmin caption').width," ++
            "    cell: rect('#capmin td').width" ++
            "  }," ++
            "  captionMinimumAfterRow: {" ++
            "    table: rect('#capmin-after').width," ++
            "    caption: rect('#capmin-after caption').width," ++
            "    cell: rect('#capmin-after td').width" ++
            "  }," ++
            "  separateBorders: {" ++
            "    table: rect('#separate').width," ++
            "    caption: rect('#separate caption').width," ++
            "    cells: [rect('#separate .one').width, rect('#separate .two').width]" ++
            "  }," ++
            "  separateBordersWithMargins: {" ++
            "    table: inlineRect('#separate-margins')," ++
            "    caption: inlineRect('#separate-margins caption')," ++
            "    cells: [inlineRect('#separate-margins .one'), inlineRect('#separate-margins .two')]" ++
            "  }," ++
            "  fixedCaptionFirst: {" ++
            "    table: rect('#fixed-caption-first').width," ++
            "    caption: rect('#fixed-caption-first caption').width," ++
            "    cells: [rect('#fixed-caption-first .one').width, rect('#fixed-caption-first .two').width]" ++
            "  }" ++
            "};" ++
            "const expected = {" ++
            "  figure: { x: 942, width: 258, height: 241 }," ++
            "  image: { x: 945, width: 252, height: 169 }," ++
            "  caption: { x: 942, width: 258, height: 66 }," ++
            "  multiColumn: { table: 250, caption: 250, cells: [100, 150] }," ++
            "  captionMinimum: { table: 180, caption: 180, cell: 180 }," ++
            "  captionMinimumAfterRow: { table: 180, caption: 180, cell: 180 }," ++
            "  separateBorders: { table: 280, caption: 280, cells: [100, 150] }," ++
            "  separateBordersWithMargins: {" ++
            "    table: { x: 0, width: 280 }," ++
            "    caption: { x: 17, width: 250 }," ++
            "    cells: [{ x: 10, width: 100 }, { x: 120, width: 150 }]" ++
            "  }," ++
            "  fixedCaptionFirst: { table: 250, caption: 250, cells: [100, 150] }" ++
            "};" ++
            "return JSON.stringify(geometry) === JSON.stringify(expected);" ++
            "})()",
        );
    }
    recordCase(res, "table-caption-sizing", ok);
}

// 6. tty-todomvc-controls
fn runTtyTodomvcControls(client: *DirectCdpClient, res: *SuiteResult) {
    const html =
        "<!doctype html><style>" ++
        "  .todoapp { position: relative }" ++
        "  .new-todo { box-sizing: border-box; padding: 16px 16px 16px 60px; width: 100% }" ++
        "  .main { position: relative }" ++
        "  .toggle-all { bottom: 100%; position: absolute; right: 100%; width: 1px }" ++
        "  .toggle-all + label { font-size: 0 }" ++
        "  .toggle-all + label::before { content: \"❯\"; font-size: 22px }" ++
        "</style><section class=\"todoapp\">" ++
        "  <header><input class=\"new-todo\" value=\"bread\"></header>" ++
        "  <main class=\"main\">" ++
        "    <input id=\"toggle-all\" class=\"toggle-all\" type=\"checkbox\">" ++
        "    <label for=\"toggle-all\">Toggle All Input</label>" ++
        "  </main>" ++
        "</section>";

    let ok = navigateDataHtmlWithQuery(client, client.alloc, html, "?ks_tty_css=1&ks_tty_cell=8x17");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const input = document.querySelector('.new-todo');" ++
            "const label = document.querySelector('label');" ++
            "const paddingLeft = Number.parseFloat(getComputedStyle(input).paddingLeft);" ++
            "const labelFontSize = getComputedStyle(label).fontSize;" ++
            "const labelIcon = getComputedStyle(label, '::before').content;" ++
            "return Math.abs(paddingLeft - 24) < 0.05 && labelFontSize === '0px' && labelIcon === 'none';" ++
            "})()",
        );
    }
    recordCase(res, "tty-todomvc-controls", ok);
}

// 7. tty-wheel-grid
fn runTtyWheelGrid(client: *DirectCdpClient, res: *SuiteResult) {
    const html =
        "<!doctype html><html><body style=\"margin:0;width:2000px;height:3000px\">" ++
        "  <div id=\"scroller\" style=\"width:200px;height:200px;overflow:scroll\">" ++
        "    <div style=\"width:600px;height:600px\"></div>" ++
        "  </div>" ++
        "</body></html>";

    let ok = navigateDataHtmlWithQuery(client, client.alloc, html, "?ks_tty_css=1&ks_tty_cell=8x17");
    let left: i32 = 0;
    let top: i32 = 0;
    if (ok) {
        const rect_res = client.eval(
            "(function(){ const v = document.getElementById('scroller').getBoundingClientRect(); return { left: Math.round(v.left), top: Math.round(v.top) }; })()",
        ) catch "";
        if (rect_res.len > 0) {
            defer client.alloc.free(rect_res);
            if (lv := extractJsonNumber(rect_res, "left")) {
                left = @as(i32, @intFromFloat(lv));
            } else {
                ok = false;
            }
            if (tv := extractJsonNumber(rect_res, "top")) {
                top = @as(i32, @intFromFloat(tv));
            } else {
                ok = false;
            }
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){ const s = document.getElementById('scroller'); s.scrollLeft = 3; s.scrollTop = 5; return true; })()",
        );
    }
    if (ok) {
        ok = dispatchMouseMove(client, left + 50, top + 50);
    }
    if (ok) {
        ok = dispatchMouseWheel(client, left + 50, top + 50, 16, 34);
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){ const s = document.getElementById('scroller'); return (s.scrollLeft - 3) === 16 && (s.scrollTop - 5) === 34; })()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const s = document.getElementById('scroller');" ++
            "s.scrollTop = s.scrollHeight;" ++
            "s.scrollTop -= 10;" ++
            "window.scrollTo(0, 0);" ++
            "globalThis.__nearEnd = s.scrollTop;" ++
            "return true;" ++
            "})()",
        );
    }
    if (ok) {
        ok = dispatchMouseWheel(client, left + 50, top + 50, 0, 17);
    }
    if (ok) {
        ok = client.evalTrue(
            "document.getElementById('scroller').scrollTop === globalThis.__nearEnd && window.scrollY === 17",
        );
    }
    if (ok) {
        ok = dispatchMouseMove(client, left + 500, top + 500);
    }
    if (ok) {
        ok = dispatchMouseWheel(client, left + 500, top + 500, 16, 0);
    }
    if (ok) {
        ok = client.evalTrue("window.scrollX === 16");
    }
    recordCase(res, "tty-wheel-grid", ok);
}

// 8. typed-input-value-tracker
fn runTypedInputValueTracker(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><html><head><title>keyboard</title></head>" ++
        "<body><h1>keyboard</h1><input id=\"i\" type=\"text\" /></body></html>",
    );
    const install_spy_js =
        "(function(){" ++
        "const node = document.querySelector('#i');" ++
        "const w = globalThis;" ++
        "w.__ks_spy = { setterCalls: 0, inputEvents: 0 };" ++
        "Object.defineProperty(node, 'value', {" ++
        "  configurable: true," ++
        "  get() { return '(spied)'; }," ++
        "  set() { w.__ks_spy.setterCalls++; }" ++
        "});" ++
        "if (!w.__ks_spyBound) {" ++
        "  w.__ks_spyBound = true;" ++
        "  node.addEventListener('input', () => { w.__ks_spy.inputEvents++; });" ++
        "}" ++
        "node.focus();" ++
        "return true;" ++
        "})()";

    if (ok) {
        ok = client.evalTrue(install_spy_js);
    }
    if (ok) {
        ok = sendSimple(client, "Input.dispatchKeyEvent", "{\"type\":\"keyDown\",\"key\":\"a\",\"text\":\"a\"}") &&
            sendSimple(client, "Input.dispatchKeyEvent", "{\"type\":\"keyUp\",\"key\":\"a\"}");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const node = document.querySelector('#i');" ++
            "const spy = { ...globalThis.__ks_spy };" ++
            "delete node.value;" ++
            "return node.value === 'a' && spy.setterCalls === 0 && spy.inputEvents === 1;" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.evalTrue(install_spy_js);
    }
    if (ok) {
        ok = sendSimple(client, "Input.insertText", "{\"text\":\"bc\"}");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const node = document.querySelector('#i');" ++
            "const spy = { ...globalThis.__ks_spy };" ++
            "delete node.value;" ++
            "return node.value === 'abc' && spy.setterCalls === 0 && spy.inputEvents === 1;" ++
            "})()",
        );
    }

    if (ok) {
        ok = client.evalTrue(install_spy_js);
    }
    if (ok) {
        ok = sendSimple(client, "Input.dispatchKeyEvent", "{\"type\":\"keyDown\",\"key\":\"Backspace\"}");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const node = document.querySelector('#i');" ++
            "const spy = { ...globalThis.__ks_spy };" ++
            "delete node.value;" ++
            "return node.value === 'ab' && spy.setterCalls === 0 && spy.inputEvents === 1;" ++
            "})()",
        );
    }
    recordCase(res, "typed-input-value-tracker", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSameDocumentOrigin(&client, res);
    runScriptText(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSmoke(&client, res);
    runStaleNodeMatches(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runTableCaptionSizing(&client, res);
    runTtyTodomvcControls(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runTtyWheelGrid(&client, res);
    runTypedInputValueTracker(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 20 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
