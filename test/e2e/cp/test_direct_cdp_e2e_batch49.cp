// test/e2e/cp/test_direct_cdp_e2e_batch49.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 49 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/CSS/Layout/JS/CDP demo suites:
//   1. cssom-atrule-mirror (test/e2e/demo/cssom-atrule-mirror.e2e.test.ts)
//   2. cssom-roundtrip-probe (test/e2e/demo/cssom-roundtrip-probe.e2e.test.ts)
//   3. cssom-stub-demo (test/e2e/demo/cssom-stub-demo.e2e.test.ts)
//   4. event-handler-hydration (test/e2e/demo/event-handler-hydration.e2e.test.ts)
//   5. fixed-in-fixed-demo (test/e2e/demo/fixed-in-fixed-demo.e2e.test.ts)
//   6. grid-min-content-floor-demo (test/e2e/demo/grid-min-content-floor-demo.e2e.test.ts)
//   7. forms-instanceof-demo (test/e2e/demo/forms-instanceof-demo.e2e.test.ts)
//   8. forms-misc-demo (test/e2e/demo/forms-misc-demo.e2e.test.ts)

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

// ---------------------------------------------------------------------------
// 1. cssom-atrule-mirror (test/e2e/demo/cssom-atrule-mirror.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCssomAtruleMirror(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><head></head><body>\n" ++
            "<div class=\"probe\" id=\"p\">probe</div>\n" ++
            "<div class=\"csOpzq\" id=\"q\">nested</div>\n" ++
            "<div id=\"out\"></div>\n" ++
            "<script>\n" ++
            "const tag = document.createElement('style');\n" ++
            "tag.setAttribute('data-styled', 'active');\n" ++
            "tag.appendChild(document.createTextNode(''));\n" ++
            "document.head.insertBefore(tag, null);\n" ++
            "const sheet = tag.sheet;\n" ++
            "let fails = 0;\n" ++
            "const ins = (r) => { try { sheet.insertRule(r, sheet.cssRules.length); } catch (e) { fails++; } };\n" ++
            "ins('@media screen and (max-width: 1px) { .csOpzq{height:26px;max-width:248px;} }');\n" ++
            "ins('@media screen and (min-width: 2px) { .csOpzq{margin-top:7px;} }');\n" ++
            "ins('.probe{position:relative;color:rgb(1,2,3)}');\n" ++
            "document.getElementById('out').textContent = 'fails=' + fails;\n" ++
            "</script></body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const p = document.getElementById('p');\n" ++
            "  const q = document.getElementById('q');\n" ++
            "  const tag = document.querySelector(\"style[data-styled='active']\");\n" ++
            "  const text = tag.textContent || '';\n" ++
            "  let depth = 0;\n" ++
            "  for (const ch of text) {\n" ++
            "    if (ch === '{') depth++;\n" ++
            "    else if (ch === '}') depth--;\n" ++
            "  }\n" ++
            "  return document.getElementById('out').textContent === 'fails=0' &&\n" ++
            "    getComputedStyle(p).position === 'relative' &&\n" ++
            "    getComputedStyle(p).color === 'rgb(1, 2, 3)' &&\n" ++
            "    depth === 0 &&\n" ++
            "    text.includes('.csOpzq') &&\n" ++
            "    !text.includes('.cs-opzq') &&\n" ++
            "    getComputedStyle(q).marginTop === '7px' &&\n" ++
            "    getComputedStyle(q).height !== '26px';\n" ++
            "})()",
        );
    }
    recordCase(res, "cssom-atrule-mirror", ok);
}

// ---------------------------------------------------------------------------
// 2. cssom-roundtrip-probe (test/e2e/demo/cssom-roundtrip-probe.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCssomRoundtripProbe(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html>\n" ++
            "<html><head>\n" ++
            "<style id=\"s\">.original { color: red; }</style>\n" ++
            "</head><body>\n" ++
            "<div class=\"dynamic\" id=\"t\">test</div>\n" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  try {\n" ++
            "    const s = document.getElementById('s');\n" ++
            "    const beforeChildren = s.childNodes.length;\n" ++
            "    const beforeText = s.textContent;\n" ++
            "    const sheetExists = !!s.sheet;\n" ++
            "    const identitySame = s.sheet === s.sheet;\n" ++
            "    s.sheet.insertRule('.dynamic { color: blue; }', 0);\n" ++
            "    const afterInsertChildren = s.childNodes.length;\n" ++
            "    const cssRulesLen = s.sheet.cssRules.length;\n" ++
            "    const firstRuleText = s.sheet.cssRules[0] && s.sheet.cssRules[0].cssText;\n" ++
            "    s.sheet.insertRule('.second { color: green; }', 1);\n" ++
            "    const twoRulesLen = s.sheet.cssRules.length;\n" ++
            "    s.sheet.deleteRule(0);\n" ++
            "    const afterDeleteLen = s.sheet.cssRules.length;\n" ++
            "    const afterDeleteFirstText = s.sheet.cssRules[0] && s.sheet.cssRules[0].cssText;\n" ++
            "    return sheetExists &&\n" ++
            "      identitySame &&\n" ++
            "      !!beforeText && beforeText.includes('.original') &&\n" ++
            "      afterInsertChildren === beforeChildren &&\n" ++
            "      cssRulesLen === 2 &&\n" ++
            "      firstRuleText === '.dynamic { color: blue; }' &&\n" ++
            "      twoRulesLen === 3 &&\n" ++
            "      afterDeleteLen === 2 &&\n" ++
            "      afterDeleteFirstText === '.second { color: green; }';\n" ++
            "  } catch (e) {\n" ++
            "    return false;\n" ++
            "  }\n" ++
            "})()",
        );
    }
    recordCase(res, "cssom-roundtrip-probe", ok);
}

// ---------------------------------------------------------------------------
// 3. cssom-stub-demo (test/e2e/demo/cssom-stub-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runCssomStubDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html>\n" ++
            "<html><head>\n" ++
            "<style id=\"inline-css\">.foo { color: red; }</style>\n" ++
            "<link rel=\"stylesheet\">\n" ++
            "<link rel=\"icon\">\n" ++
            "</head><body></body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  try {\n" ++
            "    const styleSheetsExists = typeof document.styleSheets !== 'undefined';\n" ++
            "    const styleSheetsIterable = Symbol.iterator in document.styleSheets || Array.isArray(Array.from(document.styleSheets));\n" ++
            "    const ruleLengths = [];\n" ++
            "    for (const s of document.styleSheets) {\n" ++
            "      ruleLengths.push(s.cssRules.length);\n" ++
            "    }\n" ++
            "    const first = document.styleSheets[0];\n" ++
            "    const firstOwnerTag = first && first.ownerNode ? first.ownerNode.tagName : null;\n" ++
            "    const firstHref = first && first.href !== undefined ? first.href : null;\n" ++
            "    const styleEl = document.getElementById('inline-css');\n" ++
            "    const styleSheetType = typeof styleEl.sheet;\n" ++
            "    const styleSheetCssRulesLen = styleEl.sheet.cssRules.length;\n" ++
            "    const iconEl = document.querySelector('link[rel=\"icon\"]');\n" ++
            "    const iconSheet = iconEl.sheet;\n" ++
            "    first.insertRule('.x{}', 0);\n" ++
            "    first.deleteRule(0);\n" ++
            "    return styleSheetsExists &&\n" ++
            "      styleSheetsIterable &&\n" ++
            "      firstOwnerTag === 'STYLE' &&\n" ++
            "      firstHref === null &&\n" ++
            "      styleSheetType === 'object' &&\n" ++
            "      styleSheetCssRulesLen === 1 &&\n" ++
            "      iconSheet === null;\n" ++
            "  } catch (e) {\n" ++
            "    return false;\n" ++
            "  }\n" ++
            "})()",
        );
    }
    recordCase(res, "cssom-stub-demo", ok);
}

// ---------------------------------------------------------------------------
// 4. event-handler-hydration (test/e2e/demo/event-handler-hydration.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runEventHandlerHydration(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html>\n" ++
            "<body onresize=\"window.__resized = true\">\n" ++
            "  <div id=\"killed\" onclick=\"window.__resurrected = true\">x</div>\n" ++
            "  <div id=\"alive\" onclick=\"window.__alive = true\">y</div>\n" ++
            "  <script>\n" ++
            "    document.getElementById('killed').onclick = null;\n" ++
            "  </script>\n" ++
            "</body>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  window.__resurrected = false;\n" ++
            "  window.__alive = false;\n" ++
            "  window.__resized = false;\n" ++
            "  document.getElementById('killed').dispatchEvent(new Event('click'));\n" ++
            "  const resurrected = window.__resurrected;\n" ++
            "  document.getElementById('alive').dispatchEvent(new Event('click'));\n" ++
            "  const alive = window.__alive;\n" ++
            "  window.dispatchEvent(new Event('resize'));\n" ++
            "  const resized = window.__resized;\n" ++
            "  return alive === true && resurrected === false && resized === true;\n" ++
            "})()",
        );
    }
    recordCase(res, "event-handler-hydration", ok);
}

// ---------------------------------------------------------------------------
// 5. fixed-in-fixed-demo (test/e2e/demo/fixed-in-fixed-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFixedInFixedDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<style>html,body{height:100%;margin:0}</style>\n" ++
            "<header style=\"position:fixed;top:0;left:0;right:0;height:56px;background:#eee\">\n" ++
            "  <div id=\"sidebar\" style=\"position:fixed;top:56px;bottom:0;left:0;width:288px;background:#ddd\">\n" ++
            "    <a id=\"navlink\" href=\"/x\" style=\"display:block;height:42px;margin-top:50px\">Nav item</a>\n" ++
            "  </div>\n" ++
            "</header>\n" ++
            "<main style=\"height:400px\"></main>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r = (id) => {\n" ++
            "    const b = document.getElementById(id).getBoundingClientRect();\n" ++
            "    return { x: Math.round(b.x), y: Math.round(b.y), w: Math.round(b.width), h: Math.round(b.height) };\n" ++
            "  };\n" ++
            "  const sidebar = r('sidebar');\n" ++
            "  const link = r('navlink');\n" ++
            "  const linkEl = document.getElementById('navlink');\n" ++
            "  const lb = linkEl.getBoundingClientRect();\n" ++
            "  const hit = document.elementFromPoint(lb.x + lb.width / 2, lb.y + lb.height / 2);\n" ++
            "  return sidebar.y === 56 &&\n" ++
            "    sidebar.h === window.innerHeight - 56 &&\n" ++
            "    link.h > 0 && link.w > 0 &&\n" ++
            "    hit === linkEl;\n" ++
            "})()",
        );
    }
    recordCase(res, "fixed-in-fixed-demo", ok);
}

// ---------------------------------------------------------------------------
// 6. grid-min-content-floor-demo (test/e2e/demo/grid-min-content-floor-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runGridMinContentFloorDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<style>\n" ++
            "  html, body { height: 100%; margin: 0; }\n" ++
            "  article { display: flex; gap: 24px; padding: 24px; overflow: hidden; grid-column: span 6; }\n" ++
            "  section { display: flex; flex: 1 1 0%; flex-direction: column; gap: 24px; }\n" ++
            "  figure { min-height: 230px; margin: 0; }\n" ++
            "</style>\n" ++
            "<div style=\"height:100%;display:flex;flex-direction:column\">\n" ++
            "  <header style=\"height:97px;flex-shrink:0\"></header>\n" ++
            "  <main id=\"m\" style=\"flex:1 1 0%;display:flex;flex-direction:column\">\n" ++
            "    <div style=\"height:70px\"></div>\n" ++
            "    <div id=\"g\" style=\"display:grid;grid-template-columns:repeat(6,minmax(0,1fr));gap:24px;width:100%\">\n" ++
            "      <article><section><div style=\"height:69px\"></div><figure></figure></section></article>\n" ++
            "      <article><section><div style=\"height:69px\"></div><figure></figure></section></article>\n" ++
            "      <article><section><div style=\"height:69px\"></div><figure></figure></section></article>\n" ++
            "    </div>\n" ++
            "  </main>\n" ++
            "</div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r = (sel) => {\n" ++
            "    const e = document.querySelector(sel);\n" ++
            "    return e ? Math.round(e.getBoundingClientRect().height) : null;\n" ++
            "  };\n" ++
            "  return r('figure') === 230 &&\n" ++
            "    r('article') === 371 &&\n" ++
            "    r('#g') === 1161 &&\n" ++
            "    r('#m') === 1231;\n" ++
            "})()",
        );
    }
    recordCase(res, "grid-min-content-floor-demo", ok);
}

// ---------------------------------------------------------------------------
// 7. forms-instanceof-demo (test/e2e/demo/forms-instanceof-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFormsInstanceofDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body>\n" ++
            "  <form id=\"f\"><input id=\"i\" type=\"text\"><textarea id=\"t\"></textarea>\n" ++
            "  <select id=\"s\"><option>a</option></select>\n" ++
            "  <button id=\"b\">x</button><label id=\"l\" for=\"i\">L</label>\n" ++
            "  </form>\n" ++
            "  <a href=\"/\" id=\"a\">link</a><img src=\"x\" id=\"img\"><div id=\"d\"></div>\n" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const el = (id) => document.getElementById(id);\n" ++
            "  const newInput = document.createElement('input');\n" ++
            "  const newForm = document.createElement('form');\n" ++
            "  const h1 = document.createElement('h1');\n" ++
            "  const h3 = document.createElement('h3');\n" ++
            "  return (el('i') instanceof HTMLInputElement) &&\n" ++
            "    (el('i') instanceof HTMLElement) &&\n" ++
            "    (el('i') instanceof Element) &&\n" ++
            "    (el('t') instanceof HTMLTextAreaElement) &&\n" ++
            "    (el('s') instanceof HTMLSelectElement) &&\n" ++
            "    (el('s').firstElementChild instanceof HTMLOptionElement) &&\n" ++
            "    (el('b') instanceof HTMLButtonElement) &&\n" ++
            "    (el('l') instanceof HTMLLabelElement) &&\n" ++
            "    (el('f') instanceof HTMLFormElement) &&\n" ++
            "    (el('a') instanceof HTMLAnchorElement) &&\n" ++
            "    (el('img') instanceof HTMLImageElement) &&\n" ++
            "    (el('d') instanceof HTMLDivElement) &&\n" ++
            "    !(el('i') instanceof HTMLTextAreaElement) &&\n" ++
            "    Object.prototype.toString.call(el('i')) === '[object HTMLInputElement]' &&\n" ++
            "    Object.prototype.toString.call(el('t')) === '[object HTMLTextAreaElement]' &&\n" ++
            "    (newInput instanceof HTMLInputElement) &&\n" ++
            "    (newForm instanceof HTMLFormElement) &&\n" ++
            "    (h1 instanceof HTMLHeadingElement) &&\n" ++
            "    (h3 instanceof HTMLHeadingElement);\n" ++
            "})()",
        );
    }
    recordCase(res, "forms-instanceof-demo", ok);
}

// ---------------------------------------------------------------------------
// 8. forms-misc-demo (test/e2e/demo/forms-misc-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runFormsMiscDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body>\n" ++
            "  <form id=\"f\">\n" ++
            "    <fieldset disabled>\n" ++
            "      <input name=\"hidden-in-disabled\" value=\"x\">\n" ++
            "      <select name=\"select-in-disabled\"><option value=\"y\" selected>Y</option></select>\n" ++
            "    </fieldset>\n" ++
            "    <input name=\"normal\" value=\"z\">\n" ++
            "    <input list=\"cities\" name=\"city\">\n" ++
            "    <datalist id=\"cities\">\n" ++
            "      <option value=\"London\">\n" ++
            "      <option value=\"Tokyo\">\n" ++
            "    </datalist>\n" ++
            "  </form>\n" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const f = document.getElementById('f');\n" ++
            "  const fd = new FormData(f);\n" ++
            "  const cityInput = document.querySelector('input[name=\"city\"]');\n" ++
            "  const normalInput = document.querySelector('input[name=\"normal\"]');\n" ++
            "  let formdataFired = 0;\n" ++
            "  let lastEvent = null;\n" ++
            "  f.addEventListener('formdata', (e) => {\n" ++
            "    formdataFired++;\n" ++
            "    lastEvent = e;\n" ++
            "    e.formData.append('injected', 'from-formdata-handler');\n" ++
            "  });\n" ++
            "  const fd2 = new FormData(f);\n" ++
            "  return fd.has('normal') &&\n" ++
            "    !fd.has('hidden-in-disabled') &&\n" ++
            "    !fd.has('select-in-disabled') &&\n" ++
            "    (cityInput.list instanceof HTMLDataListElement) &&\n" ++
            "    cityInput.list.children.length === 2 &&\n" ++
            "    normalInput.list === null &&\n" ++
            "    formdataFired === 1 &&\n" ++
            "    !!lastEvent && (lastEvent.formData instanceof FormData) &&\n" ++
            "    fd2.has('injected') &&\n" ++
            "    fd2.get('injected') === 'from-formdata-handler';\n" ++
            "})()",
        );
    }
    recordCase(res, "forms-misc-demo", ok);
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
    runCssomAtruleMirror(&client, res);
    runCssomRoundtripProbe(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCssomStubDemo(&client, res);
    runEventHandlerHydration(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFixedInFixedDemo(&client, res);
    runGridMinContentFloorDemo(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFormsInstanceofDemo(&client, res);
    runFormsMiscDemo(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 49 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
