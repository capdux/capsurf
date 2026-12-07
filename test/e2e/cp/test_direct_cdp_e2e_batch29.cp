// test/e2e/cp/test_direct_cdp_e2e_batch29.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 29 (4-thread concurrent, 32MB stack)
// Suites (8):
//   1. svg-anchor-xlink-href
//   2. svg-animated-string
//   3. svg-attribute-case
//   4. svg-geometry-length
//   5. svg-shape-client-rect
//   6. invalid-selector-throws
//   7. pseudo-computed-style
//   8. inner-text-getter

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

fn dispatchMouseClick(client: *DirectCdpClient, x: i32, y: i32): bool {
    const send_fn = DirectCdpClient.send;
    let buf: [256]u8 = [0; 256];
    const down_params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"mousePressed\",\"x\":{d},\"y\":{d},\"button\":\"left\",\"clickCount\":1}}",
        .{ x, y },
    ) catch return false;
    const r1 = send_fn(client, "Input.dispatchMouseEvent", down_params) catch return false;
    client.alloc.free(r1);

    const up_params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"mouseReleased\",\"x\":{d},\"y\":{d},\"button\":\"left\",\"clickCount\":1}}",
        .{ x, y },
    ) catch return false;
    const r2 = send_fn(client, "Input.dispatchMouseEvent", up_params) catch return false;
    client.alloc.free(r2);
    return true;
}

// 1. svg-anchor-xlink-href (test/e2e/svg-anchor-xlink-href.e2e.test.ts)
fn runSvgAnchorXlinkHref(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<svg xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"300\" height=\"200\">" ++
        "<a xlink:href=\"#target\"><rect width=\"300\" height=\"200\" fill=\"red\"></rect></a>" ++
        "</svg><p id=\"target\">target</p>",
    );
    if (ok) {
        ok = dispatchMouseClick(client, 100, 100);
    }
    if (ok) {
        let matched = false;
        let i: u32 = 0;
        while (i < 100) : (i += 1) {
            if (client.evalTrue("location.hash === '#target'")) {
                matched = true;
                break;
            }
            * = usleep(20_000);
        }
        ok = matched;
    }
    recordCase(res, "svg-anchor-xlink-href", ok);
}

// 2. svg-animated-string (test/e2e/svg-animated-string.e2e.test.ts)
fn runSvgAnimatedString(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  (function () {" ++
        "    var out = { type: typeof SVGAnimatedString, ctor: null, base: null, anim: null };" ++
        "    try {" ++
        "      new SVGAnimatedString();" ++
        "      out.ctor = \"ok\";" ++
        "    } catch (e) {" ++
        "      out.ctor = e.name;" ++
        "    }" ++
        "    var base = Object.getOwnPropertyDescriptor(SVGAnimatedString.prototype, \"baseVal\");" ++
        "    var anim = Object.getOwnPropertyDescriptor(SVGAnimatedString.prototype, \"animVal\");" ++
        "    out.base = base && typeof base.get === \"function\"" ++
        "      ? (typeof base.set === \"function\" ? \"get/set\" : \"get\")" ++
        "      : \"none\";" ++
        "    out.anim = anim && typeof anim.get === \"function\"" ++
        "      ? (typeof anim.set === \"function\" ? \"get/set\" : \"get\")" ++
        "      : \"none\";" ++
        "    globalThis.__svgStringReport = JSON.stringify(out);" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!globalThis.__svgStringReport) return false;" ++
            "const r = JSON.parse(globalThis.__svgStringReport);" ++
            "return r.type === 'function' && r.ctor === 'TypeError' && r.base === 'get/set' && r.anim === 'get';" ++
            "})()",
        );
    }
    recordCase(res, "svg-animated-string", ok);
}

// 3. svg-attribute-case (test/e2e/svg-attribute-case.e2e.test.ts)
fn runSvgAttributeCase(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<svg id=\"s\" viewBox=\"0 0 10 20\"></svg><div id=\"d\" data-x=\"1\"></div>" ++
        "<script>" ++
        "  (function () {" ++
        "    var s = document.getElementById(\"s\");" ++
        "    var d = document.getElementById(\"d\");" ++
        "    globalThis.__caseReport = JSON.stringify({" ++
        "      svg: [s.getAttribute(\"viewBox\"), s.getAttribute(\"viewbox\"), s.hasAttribute(\"viewBox\")," ++
        "        s.viewBox.baseVal.width, s.viewBox.baseVal.height]," ++
        "      html: [d.getAttribute(\"DATA-X\"), d.hasAttribute(\"Data-X\")]" ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!globalThis.__caseReport) return false;" ++
            "const r = JSON.parse(globalThis.__caseReport);" ++
            "return JSON.stringify(r.svg) === '[\"0 0 10 20\",null,true,10,20]' && " ++
            "  JSON.stringify(r.html) === '[\"1\",true]';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const s = document.getElementById('s');" ++
            "return JSON.stringify([s.getAttribute('viewBox'), s.getAttribute('viewbox'), s.hasAttribute('viewBox')]) === '[\"0 0 10 20\",null,true]';" ++
            "})()",
        );
    }
    recordCase(res, "svg-attribute-case", ok);
}

// 4. svg-geometry-length (test/e2e/svg-geometry-length.e2e.test.ts)
fn runSvgGeometryLength(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate(
        "data:text/html,<!doctype html><html><body><svg width=\"200\" height=\"200\">" ++
        "<circle id=\"circle\" cx=\"50\" cy=\"50\" r=\"20\"></circle>" ++
        "<ellipse id=\"ellipse\" cx=\"50\" cy=\"50\" rx=\"30\" ry=\"30\"></ellipse>" ++
        "<line id=\"line\" x1=\"0\" y1=\"0\" x2=\"3\" y2=\"4\"></line>" ++
        "<rect id=\"rect\" x=\"0\" y=\"0\" width=\"10\" height=\"20\"></rect>" ++
        "<polyline id=\"polyline\" points=\"0,0 3,4 3,10\"></polyline>" ++
        "<polygon id=\"polygon\" points=\"0,0 3,0 3,4\"></polygon>" ++
        "<path id=\"path\" d=\"M0 0 L10 0\"></path>" ++
        "</svg></body></html>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const of = (id) => document.querySelector('#' + id).getTotalLength();" ++
            "let htmlThrows = false;" ++
            "try { document.body.getTotalLength(); } catch (e) { htmlThrows = true; }" ++
            "return Math.abs(of('circle') - 2 * Math.PI * 20) < 1e-6 && " ++
            "  Math.abs(of('ellipse') - 2 * Math.PI * 30) < 1e-6 && " ++
            "  Math.abs(of('line') - 5) < 1e-6 && " ++
            "  Math.abs(of('rect') - 60) < 1e-6 && " ++
            "  Math.abs(of('polyline') - 11) < 1e-6 && " ++
            "  Math.abs(of('polygon') - 12) < 1e-6 && " ++
            "  of('path') === 0 && " ++
            "  htmlThrows === true;" ++
            "})()",
        );
    }
    recordCase(res, "svg-geometry-length", ok);
}

// 5. svg-shape-client-rect (test/e2e/svg-shape-client-rect.e2e.test.ts)
fn runSvgShapeClientRect(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html>" ++
            "<style>body { margin: 8px }</style>" ++
            "<svg width=\"8000\" height=\"8000\">" ++
            "  <rect width=\"100\" height=\"100\" fill=\"blue\" y=\"1950\" id=\"geometry\"/>" ++
            "  <rect width=\"100\" height=\"100\" fill=\"blue\" transform=\"translate(0, 2950)\" id=\"translated\"/>" ++
            "  <g transform=\"translate(300, 400)\"><circle cx=\"50\" cy=\"50\" r=\"40\"/></g>" ++
            "</svg>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const rect = (el) => { const b = el.getBoundingClientRect(); return { x: b.x, y: b.y, w: b.width, h: b.height }; };" ++
            "const geometry = rect(document.getElementById('geometry'));" ++
            "const translated = rect(document.getElementById('translated'));" ++
            "const circle = rect(document.querySelector('circle'));" ++
            "const group = rect(document.querySelector('g'));" ++
            "window.scrollTo(0, 0);" ++
            "document.getElementById('translated').scrollIntoView({ block: 'start', inline: 'start' });" ++
            "const scrolled = { x: window.scrollX, y: window.scrollY };" ++
            "const after = rect(document.getElementById('translated'));" ++
            "return JSON.stringify(geometry) === '{\"x\":8,\"y\":1958,\"w\":100,\"h\":100}' && " ++
            "  JSON.stringify(translated) === '{\"x\":8,\"y\":2958,\"w\":100,\"h\":100}' && " ++
            "  JSON.stringify(circle) === '{\"x\":318,\"y\":418,\"w\":80,\"h\":80}' && " ++
            "  JSON.stringify(group) === JSON.stringify(circle) && " ++
            "  JSON.stringify(scrolled) === '{\"x\":8,\"y\":2958}' && " ++
            "  Math.abs(after.x) < 1e-3 && Math.abs(after.y) < 1e-3;" ++
            "})()",
        );
    }
    recordCase(res, "svg-shape-client-rect", ok);
}

// 6. invalid-selector-throws (test/e2e/invalid-selector-throws.e2e.test.ts)
fn runInvalidSelectorThrows(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.evalTrue(
        "(function(){" ++
        "const t = (sel) => { try { document.querySelector(sel); return 'ok'; } catch (e) { return e.name; } };" ++
        "const r = {" ++
        "  descendantAfterPseudo: t('::before *')," ++
        "  pseudoAfterPseudo: t('::before::selection')," ++
        "  classAfterPseudo: t('::selection.a')," ++
        "  combinatorAfterPseudo: t('::marker + div')," ++
        "  garbage: t('!!')," ++
        "  validPseudo: t('::before')," ++
        "  validSelection: t('::selection')," ++
        "  plain: t('div > a')" ++
        "};" ++
        "return r.descendantAfterPseudo === 'SyntaxError' && " ++
        "  r.pseudoAfterPseudo === 'SyntaxError' && " ++
        "  r.classAfterPseudo === 'SyntaxError' && " ++
        "  r.combinatorAfterPseudo === 'SyntaxError' && " ++
        "  r.garbage === 'SyntaxError' && " ++
        "  r.validPseudo === 'ok' && " ++
        "  r.validSelection === 'ok' && " ++
        "  r.plain === 'ok';" ++
        "})()",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const shape = (list) => ({ isNodeList: list instanceof NodeList, isArray: Array.isArray(list), length: list.length });" ++
            "const d = shape(document.querySelectorAll('::before'));" ++
            "const e = shape(document.documentElement.querySelectorAll('div::after'));" ++
            "return d.isNodeList === true && d.isArray === false && d.length === 0 && " ++
            "  e.isNodeList === true && e.isArray === false && e.length === 0;" ++
            "})()",
        );
    }
    recordCase(res, "invalid-selector-throws", ok);
}

// 7. pseudo-computed-style (test/e2e/pseudo-computed-style.e2e.test.ts)
fn runPseudoComputedStyle(client: *DirectCdpClient, res: *SuiteResult) {
    const ok = client.evalTrue(
        "(function(){" ++
        "document.head.insertAdjacentHTML('beforeend', '<style>' +" ++
        "  'li::marker { color: rgb(0, 128, 0); font-size: 20px; }' +" ++
        "  '.b::before { content: \"x\"; color: rgb(255, 0, 0); }' +" ++
        "  '.s::selection { background-color: rgb(0, 0, 255); }' +" ++
        "  '</style>');" ++
        "document.body.innerHTML = '<ul><li id=li class=\"s\">item</li></ul><div class=\"b\" id=b>t</div>';" ++
        "const li = document.getElementById('li'), b = document.getElementById('b');" ++
        "li.style.color = 'rgb(7, 8, 9)';" ++
        "return getComputedStyle(li, '::marker').color === 'rgb(0, 128, 0)' && " ++
        "  getComputedStyle(li, '::marker').fontSize === '20px' && " ++
        "  getComputedStyle(b, '::before').color === 'rgb(255, 0, 0)' && " ++
        "  getComputedStyle(li, '::selection').backgroundColor === 'rgb(0, 0, 255)' && " ++
        "  getComputedStyle(li).color === 'rgb(7, 8, 9)' && " ++
        "  getComputedStyle(b, ':before').color === 'rgb(255, 0, 0)' && " ++
        "  getComputedStyle(li, '::before').color === 'rgb(7, 8, 9)' && " ++
        "  getComputedStyle(li, '::before').display === 'inline';" ++
        "})()",
    );
    recordCase(res, "pseudo-computed-style", ok);
}

// 8. inner-text-getter (test/e2e/inner-text-getter.e2e.test.ts)
fn runInnerTextGetter(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<div id=\"a\">  abc\n   def  </div>" ++
        "<div id=\"b\">abc <br> def</div>" ++
        "<div id=\"c\"><div>abc</div><p>def</p>ghi</div>" ++
        "<div id=\"d\">abc<span style=\"display:none\">hidden</span><span style=\"visibility:hidden\">gone</span>def</div>" ++
        "<pre id=\"e\">a  b\nc</pre>" ++
        "<table id=\"f\"><tr><td>a</td><td>b</td></tr><tr><td>c</td></tr></table>" ++
        "<div id=\"g\" style=\"display:none\">raw  text</div>" ++
        "<p id=\"status\">init</p>" ++
        "<script>" ++
        "  var report = {};" ++
        "  function t(id) { return document.getElementById(id).innerText; }" ++
        "  report.collapse = t(\"a\") === \"abc def\";" ++
        "  report.hardBreak = t(\"b\") === \"abc\\ndef\";" ++
        "  report.blocks = t(\"c\") === \"abc\\n\\ndef\\n\\nghi\";" ++
        "  report.hidden = t(\"d\") === \"abcdef\";" ++
        "  report.pre = t(\"e\") === \"a  b\\nc\";" ++
        "  report.table = t(\"f\") === \"a\\tb\\nc\";" ++
        "  report.notRenderedFallsBack = t(\"g\") === \"raw  text\";" ++
        "  globalThis.__itReport = JSON.stringify(report);" ++
        "  document.getElementById(\"status\").textContent = \"done\";" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!globalThis.__itReport) return false;" ++
            "const r = JSON.parse(globalThis.__itReport);" ++
            "return r.collapse === true && " ++
            "  r.hardBreak === true && " ++
            "  r.blocks === true && " ++
            "  r.hidden === true && " ++
            "  r.pre === true && " ++
            "  r.table === true && " ++
            "  r.notRenderedFallsBack === true;" ++
            "})()",
        );
    }
    recordCase(res, "inner-text-getter", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSvgAnchorXlinkHref(&client, res);
    runSvgAnimatedString(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSvgAttributeCase(&client, res);
    runSvgGeometryLength(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSvgShapeClientRect(&client, res);
    runInvalidSelectorThrows(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runPseudoComputedStyle(&client, res);
    runInnerTextGetter(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 29 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
