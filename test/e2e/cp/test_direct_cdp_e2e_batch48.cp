// test/e2e/cp/test_direct_cdp_e2e_batch48.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 48 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/CSS/Layout/JS/CDP demo suites:
//   1. html-instanceof-demo (test/e2e/demo/html-instanceof-demo.e2e.test.ts)
//   2. dom-primitives-demo (test/e2e/demo/dom-primitives-demo.e2e.test.ts)
//   3. dom-eval-demo (test/e2e/demo/dom-eval-demo.e2e.test.ts)
//   4. css-inline-style-demo (test/e2e/demo/css-inline-style-demo.e2e.test.ts)
//   5. css-computed-style-demo (test/e2e/demo/css-computed-style-demo.e2e.test.ts)
//   6. style-property-demo (test/e2e/demo/style-property-demo.e2e.test.ts)
//   7. style-media-attr-demo (test/e2e/demo/style-media-attr-demo.e2e.test.ts)
//   8. matchmedia-demo (test/e2e/demo/matchmedia-demo.e2e.test.ts)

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

fn extractJsonInt(json: []const u8, key_prefix: []const u8): i64? {
    const idx_opt = std.mem.indexOf(u8, json, key_prefix);
    let idx: usize = 0;
    if (v := idx_opt) {
        idx = v;
    } else {
        return null;
    }
    let i = idx + key_prefix.len;
    while (i < json.len && (json[i] == ' ' || json[i] == '\t')) : (i += 1) {}
    if (i >= json.len) return null;
    let neg = false;
    if (json[i] == '-') {
        neg = true;
        i += 1;
    }
    if (i >= json.len || json[i] < '0' || json[i] > '9') return null;
    let val: i64 = 0;
    while (i < json.len && json[i] >= '0' && json[i] <= '9') : (i += 1) {
        val = val * 10 + @as(i64, json[i] - '0');
    }
    return if (neg) -val else val;
}

fn queryNodeId(client: *DirectCdpClient, selector: []const u8): i64? {
    const doc_res = client.send("DOM.getDocument", "{\"depth\":0}") catch return null;
    defer client.alloc.free(doc_res);
    const root_opt = extractJsonInt(doc_res, "\"nodeId\":");
    let root_id: i64 = 0;
    if (v := root_opt) {
        root_id = v;
    } else {
        return null;
    }

    let buf: [512]u8 = [0; 512];
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"nodeId\":{d},\"selector\":\"{s}\"}}",
        .{ root_id, selector },
    ) catch return null;
    const q_res = client.send("DOM.querySelector", params) catch return null;
    defer client.alloc.free(q_res);
    const nid_opt = extractJsonInt(q_res, "\"nodeId\":");
    let nid: i64 = 0;
    if (v := nid_opt) {
        nid = v;
    } else {
        return null;
    }
    if (nid <= 0) return null;
    return nid;
}

fn sendNodeCmd(client: *DirectCdpClient, method: []const u8, node_id: i64): ([]u8)? {
    let buf: [128]u8 = [0; 128];
    const params = std.fmt.bufPrint(&buf, "{{\"nodeId\":{d}}}", .{node_id}) catch return null;
    const send_fn = DirectCdpClient.send;
    return send_fn(client, method, params) catch return null;
}

// ---------------------------------------------------------------------------
// 1. html-instanceof-demo (test/e2e/demo/html-instanceof-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runHtmlInstanceofDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent("<!doctype html><html><head></head><body></body></html>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const head = document.querySelector('head');\n" ++
            "  const body = document.body;\n" ++
            "  const div = document.createElement('div');\n" ++
            "  const span = document.createElement('span');\n" ++
            "  const img = document.createElement('img');\n" ++
            "  const anchor = document.createElement('a');\n" ++
            "  const form = document.createElement('form');\n" ++
            "  const input = document.createElement('input');\n" ++
            "  const button = document.createElement('button');\n" ++
            "  const styleLoaderRepro = (() => {\n" ++
            "    const memo = {};\n" ++
            "    const getTarget = (selector) => {\n" ++
            "      if (memo[selector] === undefined) {\n" ++
            "        let target = document.querySelector(selector);\n" ++
            "        if (window.HTMLIFrameElement && target instanceof window.HTMLIFrameElement) {\n" ++
            "          try { target = target.contentDocument.head; } catch { target = null; }\n" ++
            "        }\n" ++
            "        memo[selector] = target;\n" ++
            "      }\n" ++
            "      return memo[selector];\n" ++
            "    };\n" ++
            "    const target = getTarget('head');\n" ++
            "    return target !== null && target !== undefined && target.tagName === 'HEAD';\n" ++
            "  })();\n" ++
            "  const selection = document.getSelection();\n" ++
            "  const range = document.createRange();\n" ++
            "  const rangeRect = range && range.getBoundingClientRect();\n" ++
            "  return !(head instanceof window.HTMLIFrameElement) &&\n" ++
            "    !(body instanceof window.HTMLIFrameElement) &&\n" ++
            "    !(div instanceof window.HTMLIFrameElement) &&\n" ++
            "    !(form instanceof window.HTMLAnchorElement) &&\n" ++
            "    !(anchor instanceof window.HTMLFormElement) &&\n" ++
            "    !(input instanceof window.HTMLButtonElement) &&\n" ++
            "    !(button instanceof window.HTMLInputElement) &&\n" ++
            "    (form instanceof window.HTMLFormElement) &&\n" ++
            "    (anchor instanceof window.HTMLAnchorElement) &&\n" ++
            "    (input instanceof window.HTMLInputElement) &&\n" ++
            "    (button instanceof window.HTMLButtonElement) &&\n" ++
            "    (div instanceof window.HTMLDivElement) &&\n" ++
            "    (span instanceof window.HTMLSpanElement) &&\n" ++
            "    (div instanceof window.HTMLElement) &&\n" ++
            "    (div instanceof window.Element) &&\n" ++
            "    (img instanceof window.HTMLImageElement) &&\n" ++
            "    (window.HTMLIFrameElement && window.HTMLIFrameElement.name === 'HTMLIFrameElement') &&\n" ++
            "    (window.HTMLFormElement && window.HTMLFormElement.name === 'HTMLFormElement') &&\n" ++
            "    (window.HTMLAnchorElement && window.HTMLAnchorElement.name === 'HTMLAnchorElement') &&\n" ++
            "    !(div instanceof window.SVGElement) &&\n" ++
            "    (window.SVGElement && window.SVGElement.name === 'SVGElement') &&\n" ++
            "    styleLoaderRepro === true &&\n" ++
            "    document.hasFocus() === true &&\n" ++
            "    document.visibilityState === 'visible' &&\n" ++
            "    document.hidden === false &&\n" ++
            "    document.execCommand('copy') === false &&\n" ++
            "    document.queryCommandSupported('copy') === false &&\n" ++
            "    Boolean(selection && selection.rangeCount === 0) &&\n" ++
            "    Boolean(range && rangeRect && rangeRect.width === 0) &&\n" ++
            "    document.currentScript === null;\n" ++
            "})()",
        );
    }
    recordCase(res, "html-instanceof-demo", ok);
}

// ---------------------------------------------------------------------------
// 2. dom-primitives-demo (test/e2e/demo/dom-primitives-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runDomPrimitivesDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent("<body></body>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  let writeThrew = false;\n" ++
            "  let writeContinued = false;\n" ++
            "  try {\n" ++
            "    document.write('<span data-ksw>w</span>');\n" ++
            "    writeContinued = true;\n" ++
            "  } catch {\n" ++
            "    writeThrew = true;\n" ++
            "    writeContinued = false;\n" ++
            "  }\n" ++
            "  let importNodeType = null;\n" ++
            "  let importChildCount = 0;\n" ++
            "  let appendedHtml = '';\n" ++
            "  try {\n" ++
            "    const template = document.createElement('template');\n" ++
            "    template.innerHTML = \"<div class='imp'><b>hi</b></div>\";\n" ++
            "    const fragment = document.importNode(template.content, true);\n" ++
            "    importNodeType = fragment ? fragment.nodeType : null;\n" ++
            "    importChildCount = fragment ? fragment.childNodes.length : 0;\n" ++
            "    const host = document.createElement('div');\n" ++
            "    host.appendChild(fragment);\n" ++
            "    appendedHtml = host.innerHTML;\n" ++
            "  } catch {}\n" ++
            "  let detailsToggled = false;\n" ++
            "  try {\n" ++
            "    const details = document.createElement('details');\n" ++
            "    const summary = document.createElement('summary');\n" ++
            "    summary.textContent = 'x';\n" ++
            "    details.appendChild(summary);\n" ++
            "    details.appendChild(document.createElement('p'));\n" ++
            "    document.body.appendChild(details);\n" ++
            "    const before = details.open;\n" ++
            "    summary.click();\n" ++
            "    detailsToggled = details.open !== before;\n" ++
            "  } catch {}\n" ++
            "  return writeThrew === false &&\n" ++
            "    Boolean(writeContinued) &&\n" ++
            "    importNodeType === 11 &&\n" ++
            "    importChildCount >= 1 &&\n" ++
            "    appendedHtml.includes('imp') &&\n" ++
            "    Boolean(detailsToggled);\n" ++
            "})()",
        );
    }
    recordCase(res, "dom-primitives-demo", ok);
}

// ---------------------------------------------------------------------------
// 3. dom-eval-demo (test/e2e/demo/dom-eval-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const DOM_EVAL_HTML =
    "<!doctype html><html><head><title>Local Document</title></head><body>\n" ++
    "  <h1>DOM evaluation</h1>\n" ++
    "  <p>The document exposes parsed text for collection and mapping checks.</p>\n" ++
    "  <p>Additional content ensures the body exceeds the expected minimum length.</p>\n" ++
    "  <a href=\"/local-target\">local link</a>\n" ++
    "</body></html>";

fn runDomEvalDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(DOM_EVAL_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const title = document.title;\n" ++
            "  const heading = document.querySelector('h1');\n" ++
            "  let titleWriteResult;\n" ++
            "  try {\n" ++
            "    document.title = 'changed';\n" ++
            "    titleWriteResult = 'returned';\n" ++
            "  } catch (error) {\n" ++
            "    titleWriteResult = String(error);\n" ++
            "  }\n" ++
            "  const rootTagName = document.documentElement.tagName;\n" ++
            "  const headingText = heading && heading.textContent;\n" ++
            "  const headingOuterHTML = heading && heading.outerHTML;\n" ++
            "  const linkCount = document.querySelectorAll('a').length;\n" ++
            "  const paragraphTexts = Array.from(document.querySelectorAll('p')).map((p) => p.textContent.trim().slice(0, 40));\n" ++
            "  const href = document.querySelector('a') && document.querySelector('a').getAttribute('href');\n" ++
            "  const bodyHtmlLong = document.body.innerHTML.length > 100;\n" ++
            "  return typeof title === 'string' && title.length > 0 &&\n" ++
            "    rootTagName === 'HTML' &&\n" ++
            "    typeof headingText === 'string' && headingText.length > 0 &&\n" ++
            "    typeof headingOuterHTML === 'string' && headingOuterHTML.startsWith('<h1') &&\n" ++
            "    linkCount >= 1 &&\n" ++
            "    Array.isArray(paragraphTexts) && paragraphTexts.length > 0 &&\n" ++
            "    typeof href === 'string' && href.length > 0 &&\n" ++
            "    bodyHtmlLong === true &&\n" ++
            "    titleWriteResult === 'returned';\n" ++
            "})()",
        );
    }
    recordCase(res, "dom-eval-demo", ok);
}

// ---------------------------------------------------------------------------
// 4. css-inline-style-demo (test/e2e/demo/css-inline-style-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const CSS_INLINE_STYLE_HTML =
    "<!doctype html>\n" ++
    "<html>\n" ++
    "<body>\n" ++
    "  <div id=\"plain\">no style attr</div>\n" ++
    "  <div id=\"empty\" style=\"\">empty style attr</div>\n" ++
    "  <div id=\"simple\" style=\"color: rgb(0, 128, 0); font-size: 14px; padding: 4px;\">simple</div>\n" ++
    "  <div id=\"shorthand\" style=\"margin: 10px 20px; color: blue !important;\">shorthand</div>\n" ++
    "</body>\n" ++
    "</html>";

fn runCssInlineStyleDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(CSS_INLINE_STYLE_HTML);
    }
    if (ok) {
        const d_en = client.send("DOM.enable", "{}") catch null;
        if (s := d_en) { client.alloc.free(s); } else { ok = false; }
    }
    if (ok) {
        const c_en = client.send("CSS.enable", "{}") catch null;
        if (s := c_en) { client.alloc.free(s); } else { ok = false; }
    }

    let plain_id: i64 = 0;
    let empty_id: i64 = 0;
    let simple_id: i64 = 0;
    let shorthand_id: i64 = 0;
    if (ok) {
        if (v := queryNodeId(client, "#plain")) { plain_id = v; } else { ok = false; }
        if (v := queryNodeId(client, "#empty")) { empty_id = v; } else { ok = false; }
        if (v := queryNodeId(client, "#simple")) { simple_id = v; } else { ok = false; }
        if (v := queryNodeId(client, "#shorthand")) { shorthand_id = v; } else { ok = false; }
    }

    if (ok) {
        if (r_plain := sendNodeCmd(client, "CSS.getInlineStylesForNode", plain_id)) {
            defer client.alloc.free(r_plain);
            if (std.mem.indexOf(u8, r_plain, "\"inlineStyle\"") != null) ok = false;
        } else { ok = false; }
    }
    if (ok) {
        if (r_empty := sendNodeCmd(client, "CSS.getInlineStylesForNode", empty_id)) {
            defer client.alloc.free(r_empty);
            if (std.mem.indexOf(u8, r_empty, "\"inlineStyle\"") == null) ok = false;
            if (std.mem.indexOf(u8, r_empty, "\"cssProperties\":[]") == null) ok = false;
            if (std.mem.indexOf(u8, r_empty, "\"shorthandEntries\":[]") == null) ok = false;
            if (std.mem.indexOf(u8, r_empty, "\"cssText\":\"\"") == null) ok = false;
        } else { ok = false; }
    }
    if (ok) {
        if (r_simple := sendNodeCmd(client, "CSS.getInlineStylesForNode", simple_id)) {
            defer client.alloc.free(r_simple);
            if (std.mem.indexOf(u8, r_simple, "\"name\":\"color\"") == null) ok = false;
            if (std.mem.indexOf(u8, r_simple, "\"value\":\"rgb(0, 128, 0)\"") == null) ok = false;
            if (std.mem.indexOf(u8, r_simple, "\"name\":\"font-size\"") == null) ok = false;
            if (std.mem.indexOf(u8, r_simple, "\"value\":\"14px\"") == null) ok = false;
            if (std.mem.indexOf(u8, r_simple, "\"name\":\"padding\"") == null) ok = false;
            if (std.mem.indexOf(u8, r_simple, "\"value\":\"4px\"") == null) ok = false;
            if (std.mem.indexOf(u8, r_simple, "\"important\":true") != null) ok = false;
            if (std.mem.indexOf(u8, r_simple, "rgb(0, 128, 0)") == null) ok = false;
            if (std.mem.indexOf(u8, r_simple, "14px") == null) ok = false;
        } else { ok = false; }
    }
    if (ok) {
        if (r_short := sendNodeCmd(client, "CSS.getInlineStylesForNode", shorthand_id)) {
            defer client.alloc.free(r_short);
            if (std.mem.indexOf(u8, r_short, "\"name\":\"margin\"") == null) ok = false;
            if (std.mem.indexOf(u8, r_short, "\"value\":\"10px 20px\"") == null) ok = false;
            if (std.mem.indexOf(u8, r_short, "\"name\":\"color\"") == null) ok = false;
            if (std.mem.indexOf(u8, r_short, "\"value\":\"blue\"") == null) ok = false;
            if (std.mem.indexOf(u8, r_short, "\"important\":true") == null) ok = false;
            if (std.mem.indexOf(u8, r_short, "\"shorthandEntries\":[]") == null) ok = false;
        } else { ok = false; }
    }
    if (ok) {
        if (r_comp := sendNodeCmd(client, "CSS.getComputedStyleForNode", simple_id)) {
            defer client.alloc.free(r_comp);
            if (std.mem.indexOf(u8, r_comp, "\"name\":\"color\",\"value\":\"rgb(0, 128, 0)\"") == null) ok = false;
            if (std.mem.indexOf(u8, r_comp, "\"name\":\"font-size\",\"value\":\"14px\"") == null) ok = false;
        } else { ok = false; }
    }
    recordCase(res, "css-inline-style-demo", ok);
}

// ---------------------------------------------------------------------------
// 5. css-computed-style-demo (test/e2e/demo/css-computed-style-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const CSS_COMPUTED_STYLE_HTML =
    "<!doctype html>\n" ++
    "<html>\n" ++
    "<head>\n" ++
    "  <style>\n" ++
    "    #target {\n" ++
    "      color: rgb(255, 0, 0);\n" ++
    "      font-size: 24px;\n" ++
    "      margin-top: 10px;\n" ++
    "      display: block;\n" ++
    "    }\n" ++
    "    #plain {}\n" ++
    "  </style>\n" ++
    "</head>\n" ++
    "<body>\n" ++
    "  <div id=\"target\">styled</div>\n" ++
    "  <div id=\"plain\">plain</div>\n" ++
    "</body>\n" ++
    "</html>";

fn runCssComputedStyleDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(CSS_COMPUTED_STYLE_HTML);
    }
    if (ok) {
        const d_en = client.send("DOM.enable", "{}") catch null;
        if (s := d_en) { client.alloc.free(s); } else { ok = false; }
    }
    if (ok) {
        const c_en = client.send("CSS.enable", "{}") catch null;
        if (s := c_en) { client.alloc.free(s); } else { ok = false; }
    }

    let target_id: i64 = 0;
    let plain_id: i64 = 0;
    if (ok) {
        if (v := queryNodeId(client, "#target")) { target_id = v; } else { ok = false; }
        if (v := queryNodeId(client, "#plain")) { plain_id = v; } else { ok = false; }
    }

    if (ok) {
        if (r1 := sendNodeCmd(client, "CSS.getComputedStyleForNode", target_id)) {
            defer client.alloc.free(r1);
            if (std.mem.indexOf(u8, r1, "\"name\":\"color\",\"value\":\"rgb(255, 0, 0)\"") == null) ok = false;
            if (std.mem.indexOf(u8, r1, "\"name\":\"font-size\",\"value\":\"24px\"") == null) ok = false;
            if (std.mem.indexOf(u8, r1, "\"name\":\"margin-top\",\"value\":\"10px\"") == null) ok = false;
            if (std.mem.indexOf(u8, r1, "\"name\":\"display\",\"value\":\"block\"") == null) ok = false;
            if (std.mem.indexOf(u8, r1, "\"name\":\"background-color\"") == null) ok = false;
            if (std.mem.indexOf(u8, r1, "\"name\":\"text-align\"") == null) ok = false;
            if (std.mem.indexOf(u8, r1, "\"name\":\"box-sizing\"") == null) ok = false;
            if (std.mem.indexOf(u8, r1, "\"isAppearanceBase\":false") == null) ok = false;
        } else { ok = false; }
    }
    if (ok) {
        if (r2 := sendNodeCmd(client, "CSS.getComputedStyleForNode", plain_id)) {
            defer client.alloc.free(r2);
            if (std.mem.indexOf(u8, r2, "\"name\":\"color\",\"value\":\"") == null) ok = false;
        } else { ok = false; }
    }
    if (ok) {
        if (r_inl := sendNodeCmd(client, "CSS.getInlineStylesForNode", target_id)) {
            defer client.alloc.free(r_inl);
            if (std.mem.indexOf(u8, r_inl, "\"inlineStyle\"") != null) ok = false;
        } else { ok = false; }
    }
    if (ok) {
        if (r_mat := sendNodeCmd(client, "CSS.getMatchedStylesForNode", target_id)) {
            defer client.alloc.free(r_mat);
            if (std.mem.indexOf(u8, r_mat, "\"origin\":\"regular\"") == null) ok = false;
            if (std.mem.indexOf(u8, r_mat, "\"text\":\"#target\"") == null) ok = false;
            if (std.mem.indexOf(u8, r_mat, "\"origin\":\"user-agent\"") == null) ok = false;
        } else { ok = false; }
    }
    if (ok) {
        const r_env = client.send("CSS.getEnvironmentVariables", "{}") catch null;
        if (s := r_env) {
            defer client.alloc.free(s);
            if (std.mem.indexOf(u8, s, "\"environmentVariables\"") == null) ok = false;
        } else { ok = false; }
    }
    if (ok) {
        if (r_fonts := sendNodeCmd(client, "CSS.getPlatformFontsForNode", target_id)) {
            defer client.alloc.free(r_fonts);
            if (std.mem.indexOf(u8, r_fonts, "\"fonts\":[]") == null) ok = false;
        } else { ok = false; }
    }
    recordCase(res, "css-computed-style-demo", ok);
}

// ---------------------------------------------------------------------------
// 6. style-property-demo (test/e2e/demo/style-property-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const STYLE_PROPERTY_HTML =
    "<!doctype html>\n" ++
    "<html><body>\n" ++
    "<div id=\"bootstrap\" style=\"color: red; background-color: yellow;\">bootstrap</div>\n" ++
    "<div id=\"target\" style=\"width: 200px; height: 100px; background: lime;\">target</div>\n" ++
    "<div id=\"hide-me\" style=\"width: 50px; height: 50px; background: blue;\">hide-me</div>\n" ++
    "</body></html>";

fn runStylePropertyDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(STYLE_PROPERTY_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const bootEl = document.getElementById('bootstrap');\n" ++
            "  if (bootEl.style.color !== 'red') return false;\n" ++
            "  if (bootEl.style.backgroundColor !== 'yellow') return false;\n" ++
            "  if (bootEl.style['background-color'] !== 'yellow') return false;\n" ++
            "  const target = document.getElementById('target');\n" ++
            "  target.style.color = 'purple';\n" ++
            "  target.style.fontSize = '32px';\n" ++
            "  const wAttr = target.getAttribute('style') || '';\n" ++
            "  if (!/color:\\s*purple/.test(wAttr)) return false;\n" ++
            "  if (!/font-size:\\s*32px/.test(wAttr)) return false;\n" ++
            "  if (target.style.color !== 'purple' || target.style.fontSize !== '32px') return false;\n" ++
            "  const hideEl = document.getElementById('hide-me');\n" ++
            "  const before = hideEl.getBoundingClientRect();\n" ++
            "  hideEl.style.display = 'none';\n" ++
            "  const after = hideEl.getBoundingClientRect();\n" ++
            "  const cx = Math.round((before.left + before.right) / 2);\n" ++
            "  const cy = Math.round((before.top + before.bottom) / 2);\n" ++
            "  const hit = document.elementFromPoint(cx, cy);\n" ++
            "  if (!/display:\\s*none/.test(hideEl.getAttribute('style') || '')) return false;\n" ++
            "  if (!(after.width === 0 && after.height === 0)) return false;\n" ++
            "  if ((hit && hit.id) === 'hide-me') return false;\n" ++
            "  target.style.cssText = 'border: 1px solid red; padding: 4px';\n" ++
            "  const cAttr = target.getAttribute('style') || '';\n" ++
            "  if (/color/.test(cAttr) || !/border/.test(cAttr) || !/padding/.test(cAttr)) return false;\n" ++
            "  if (target.style.color !== '') return false;\n" ++
            "  if (!/border/.test(target.style.cssText || '')) return false;\n" ++
            "  target.style.setProperty('opacity', '0.5');\n" ++
            "  const had = target.style.opacity === '0.5';\n" ++
            "  const removed = target.style.removeProperty('opacity');\n" ++
            "  return had && removed === '0.5' && target.style.opacity === '';\n" ++
            "})()",
        );
    }
    recordCase(res, "style-property-demo", ok);
}

// ---------------------------------------------------------------------------
// 7. style-media-attr-demo (test/e2e/demo/style-media-attr-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

const STYLE_MEDIA_ATTR_HTML =
    "<style media=\"(max-width:767px)\">#t{background-color:rgb(255,0,0);transform:translate3d(-100%,0,0)}</style>\n" ++
    "<style media=\"(min-width:768px)\">#t{color:rgb(0,128,0)}</style>\n" ++
    "<style media=\"all\">#t{font-weight:700}</style>\n" ++
    "<style>#t{letter-spacing:2px}</style>\n" ++
    "<div id=\"t\">probe</div>";

fn runStyleMediaAttrDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(STYLE_MEDIA_ATTR_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const cs = getComputedStyle(document.getElementById('t'));\n" ++
            "  return window.innerWidth > 767 &&\n" ++
            "    cs.backgroundColor !== 'rgb(255, 0, 0)' &&\n" ++
            "    cs.transform === 'none' &&\n" ++
            "    cs.color === 'rgb(0, 128, 0)' &&\n" ++
            "    cs.fontWeight === '700' &&\n" ++
            "    cs.letterSpacing === '2px';\n" ++
            "})()",
        );
    }
    recordCase(res, "style-media-attr-demo", ok);
}

// ---------------------------------------------------------------------------
// 8. matchmedia-demo (test/e2e/demo/matchmedia-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runMatchmediaDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.navigate("data:text/html,<!doctype html><html><body>x</body></html>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const w = window.innerWidth;\n" ++
            "  const h = window.innerHeight;\n" ++
            "  const m = (q) => window.matchMedia(q).matches;\n" ++
            "  const expectedLandscape = w >= h;\n" ++
            "  return m(`(min-width: ${w - 100}px)`) &&\n" ++
            "    m(`(min-width: ${w}px)`) &&\n" ++
            "    !m(`(min-width: ${w + 100}px)`) &&\n" ++
            "    !m(`(max-width: ${w - 100}px)`) &&\n" ++
            "    m(`(max-width: ${w + 100}px)`) &&\n" ++
            "    m('(min-height: 1px)') &&\n" ++
            "    m('(orientation: landscape)') === expectedLandscape &&\n" ++
            "    m('(orientation: portrait)') === !expectedLandscape &&\n" ++
            "    m('(prefers-color-scheme: light)') && !m('(prefers-color-scheme: dark)') &&\n" ++
            "    m('(prefers-reduced-motion: no-preference)') && !m('(prefers-reduced-motion: reduce)') &&\n" ++
            "    m('(hover: hover)') && !m('(hover: none)') &&\n" ++
            "    m('(pointer: fine)') && !m('(pointer: coarse)') &&\n" ++
            "    m('(min-resolution: 1dppx)') &&\n" ++
            "    !m('(min-resolution: 2dppx)') &&\n" ++
            "    m('screen') &&\n" ++
            "    !m('print') &&\n" ++
            "    !m('not screen') &&\n" ++
            "    m('screen and (min-width: 1px)') &&\n" ++
            "    !m(`screen and (min-width: ${w + 100}px)`) &&\n" ++
            "    m(`(min-width: ${w + 100}px), (min-width: 1px)`) &&\n" ++
            "    !m(`(min-width: ${w + 100}px), (min-width: ${w + 200}px)`) &&\n" ++
            "    m(`not (min-width: ${w + 100}px)`) &&\n" ++
            "    !m('(this-feature-does-not-exist: 42)') &&\n" ++
            "    m('') &&\n" ++
            "    typeof window.matchMedia('screen').matches === 'boolean' &&\n" ++
            "    window.matchMedia('(min-width: 100px)').media === '(min-width: 100px)' &&\n" ++
            "    typeof window.matchMedia('screen').addEventListener === 'function';\n" ++
            "})()",
        );
    }
    recordCase(res, "matchmedia-demo", ok);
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
    runHtmlInstanceofDemo(&client, res);
    runDomPrimitivesDemo(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDomEvalDemo(&client, res);
    runCssInlineStyleDemo(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCssComputedStyleDemo(&client, res);
    runStylePropertyDemo(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runStyleMediaAttrDemo(&client, res);
    runMatchmediaDemo(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 48 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
