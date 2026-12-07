// test/e2e/cp/test_direct_cdp_e2e_batch37.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 37 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/CSS/Layout/JS/CDP suites:
//   1. bridge-array-lazy (test/e2e/bridge-array-lazy.e2e.test.ts)
//   2. bridge-dom-fastpath (test/e2e/bridge-dom-fastpath.e2e.test.ts)
//   3. bridge-cycle-collect (test/e2e/bridge-cycle-collect.e2e.test.ts)
//   4. intersection-observer (test/e2e/intersection-observer.e2e.test.ts)
//   5. page-module-registry (test/e2e/page-module-registry.e2e.test.ts)
//   6. script-font-dir (test/e2e/script-font-dir.e2e.test.ts + test/e2e/html/script-font-dir.html)
//   7. terminal-selection-after-navigation (test/e2e/terminal-selection-after-navigation.e2e.test.ts)
//   8. navigator-send-beacon (test/e2e/navigator-send-beacon.e2e.test.ts)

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

fn waitEvalTrue(client: *DirectCdpClient, expr: []const u8, max_iters: u32): bool {
    let i: u32 = 0;
    while (i < max_iters) : (i += 1) {
        if (client.evalTrue(expr)) return true;
        * = usleep(10_000);
    }
    return false;
}

fn dispatchMouseEvent(client: *DirectCdpClient, event_type: []const u8, x: i32, y: i32, button: []const u8, buttons: i32, click_count: i32): bool {
    let buf: [256]u8 = undefined;
    const params = if (click_count > 0)
        std.fmt.bufPrint(&buf, "{{\"type\":\"{s}\",\"x\":{d},\"y\":{d},\"button\":\"{s}\",\"buttons\":{d},\"clickCount\":{d}}}", .{ event_type, x, y, button, buttons, click_count }) catch return false
    else if (buttons > 0)
        std.fmt.bufPrint(&buf, "{{\"type\":\"{s}\",\"x\":{d},\"y\":{d},\"button\":\"{s}\",\"buttons\":{d}}}", .{ event_type, x, y, button, buttons }) catch return false
    else
        std.fmt.bufPrint(&buf, "{{\"type\":\"{s}\",\"x\":{d},\"y\":{d}}}", .{ event_type, x, y }) catch return false;
    const res = client.send("Input.dispatchMouseEvent", params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

// ============================================================================
// 1. bridge-array-lazy (test/e2e/bridge-array-lazy.e2e.test.ts)
// ============================================================================
const ARRAY_PROBE_HTML =
    "<div id=t>arr</div><script>\n" ++
    "  globalThis.__isArr = (a) => Array.isArray(a);\n" ++
    "  globalThis.__inst = (a) => a instanceof Array;\n" ++
    "  globalThis.__json = (a) => JSON.stringify(a);\n" ++
    "  globalThis.__spread = (a) => [...a].join(',');\n" ++
    "  globalThis.__forof = (a) => { let s = 0; for (const x of a) s += x; return s; };\n" ++
    "  globalThis.__from = (a) => Array.from(a).length;\n" ++
    "  globalThis.__concat = (a) => a.concat([9]).length;\n" ++
    "  globalThis.__slice = (a) => a.slice(1).join(',');\n" ++
    "  globalThis.__map = (a) => a.map((x) => x * 2).join(',');\n" ++
    "  globalThis.__u8 = (a) => new Uint8Array(a).join(',');\n" ++
    "  globalThis.__len = (a) => a.length;\n" ++
    "  globalThis.__gopdLen = (a) => {\n" ++
    "    const d = Object.getOwnPropertyDescriptor(a, 'length');\n" ++
    "    return { c: d.configurable, w: d.writable, v: d.value };\n" ++
    "  };\n" ++
    "  globalThis.__names = (a) => Object.getOwnPropertyNames(a).join(',');\n" ++
    "  globalThis.__mutate = (a) => { a[0] = 42; a.push(7); return a.length; };\n" ++
    "  globalThis.__truncate = (a) => { a.length = 1; return a.length; };\n" ++
    "  globalThis.__delLen = (a) => Reflect.deleteProperty(a, 'length');\n" ++
    "  globalThis.__keepLen = () => globalThis.__keep.length;\n" ++
    "  globalThis.__is = (a, b) => Object.is(a, b);\n" ++
    "  globalThis.__cloneV8Holey = () => {\n" ++
    "    const a = [1, , 3]; a.foo = 'bar';\n" ++
    "    const c = structuredClone(a);\n" ++
    "    return { hole: !(1 in c), foo: c.foo, len: c.length };\n" ++
    "  };\n" ++
    "</script>";

fn runBridgeArrayLazy(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(ARRAY_PROBE_HTML);
    if (ok) {
        const eval_res = client.send("Runtime.evaluate", "{\"expression\":\"[1,2,3]\"}") catch "";
        if (eval_res.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(eval_res);
            ok = std.mem.indexOf(u8, eval_res, "\"subtype\":\"array\"") != null;
        }
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const a = [1, 2, 3];\n" ++
            "  if (!__isArr(a) || !__inst(a)) return false;\n" ++
            "  const holey = [1, , 3];\n" ++
            "  if (__json([1, [2, 3], { x: 1 }]) !== '[1,[2,3],{\"x\":1}]') return false;\n" ++
            "  if (__json(holey) !== '[1,null,3]') return false;\n" ++
            "  if (__spread([1, 2, 3]) !== '1,2,3') return false;\n" ++
            "  if (__forof([1, 2, 3]) !== 6) return false;\n" ++
            "  if (__from([4, 5]) !== 2) return false;\n" ++
            "  if (__concat([1, 2]) !== 3) return false;\n" ++
            "  if (__slice([1, 2, 3]) !== '2,3') return false;\n" ++
            "  if (__map([1, 2, 3]) !== '2,4,6') return false;\n" ++
            "  if (__u8([1, 2, 255]) !== '1,2,255') return false;\n" ++
            "  if (__len([9, 9, 9, 9]) !== 4) return false;\n" ++
            "  const g = __gopdLen([7, 8]);\n" ++
            "  if (g.c !== false || g.w !== true || g.v !== 2) return false;\n" ++
            "  const names = __names([7, 8]).split(',');\n" ++
            "  if (!names.includes('length') || !names.includes('0') || !names.includes('1')) return false;\n" ++
            "  const m = [1, 2, 3];\n" ++
            "  if (__mutate(m) !== 4 || m.join(',') !== '42,2,3,7') return false;\n" ++
            "  if (__truncate(m) !== 1 || m.join(',') !== '42' || __delLen(m) !== false) return false;\n" ++
            "  const lv = [1, 2, 3]; window.__keep = lv; lv.push(4);\n" ++
            "  if (__keepLen() !== 4 || !__is(lv, lv) || window.__keep !== lv) return false;\n" ++
            "  const src = [1, { x: 2 }, [3]];\n" ++
            "  const c = structuredClone(src);\n" ++
            "  src[1].x = 99;\n" ++
            "  if (JSON.stringify(c) !== '[1,{\"x\":2},[3]]' || c[1].x !== 2 || c === src) return false;\n" ++
            "  const h = __cloneV8Holey();\n" ++
            "  if (!h.hole || h.foo !== 'bar' || h.len !== 3) return false;\n" ++
            "  const cyc = [1]; cyc.push(cyc);\n" ++
            "  const cc = structuredClone(cyc);\n" ++
            "  if (__len(cyc) !== 2 || cc[1] !== cc) return false;\n" ++
            "  const st = { a: [1, 2] }; history.pushState(st, '', '#lazy');\n" ++
            "  if (JSON.stringify(history.state) !== '{\"a\":[1,2]}' || history.state !== st) return false;\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const file = new File(['hello ', 'world'], 'a.txt', { type: 'text/plain' });\n" ++
            "  const blob = new Blob(['bin']);\n" ++
            "  const text = await file.text();\n" ++
            "  const sliced = blob.slice(0, 1);\n" ++
            "  return file.name === 'a.txt' && file.size === 11 && text === 'hello world' &&\n" ++
            "    blob.size === 3 && (blob instanceof Blob) && (sliced instanceof Blob) &&\n" ++
            "    (file instanceof File) && (file instanceof Blob);\n" ++
            "})()",
        );
    }
    recordCase(res, "bridge-array-lazy", ok);
}

// ============================================================================
// 2. bridge-dom-fastpath (test/e2e/bridge-dom-fastpath.e2e.test.ts)
// ============================================================================
const DOM_FASTPATH_HTML =
    "<div id=\"box\" class=\"a b\" data-x=\"1\" title=\"T\"><svg viewBox=\"0 0 10 10\"><rect id=\"r\" width=\"4\"></rect></svg></div>\n" ++
    "<div id=\"tree\">t1<span id=\"s1\"></span><!--c--><b id=\"s2\"></b>t2</div>\n" ++
    "<script>\n" ++
    "  const box = document.getElementById('box');\n" ++
    "  const svg = box.firstElementChild;\n" ++
    "  window.__truth = JSON.stringify([\n" ++
    "    box.tagName, box.nodeName, box.nodeType, box.id, box.className,\n" ++
    "    box.getAttribute('data-x'), box.getAttribute('DATA-X'),\n" ++
    "    box.getAttribute('nope'), box.hasAttribute('title'), box.hasAttribute('nope'),\n" ++
    "    svg.tagName, svg.getAttribute('viewBox'), svg.getAttribute('viewbox'),\n" ++
    "  ]);\n" ++
    "  window.__treeProbe = () => {\n" ++
    "    const tree = document.getElementById('tree');\n" ++
    "    const s1 = document.getElementById('s1');\n" ++
    "    const s2 = document.getElementById('s2');\n" ++
    "    const nn = (n) => (n ? n.nodeName : null);\n" ++
    "    return JSON.stringify([\n" ++
    "      nn(tree.firstChild), nn(tree.lastChild),\n" ++
    "      nn(s1.nextSibling), nn(s1.previousSibling),\n" ++
    "      nn(s1.nextElementSibling), nn(s2.previousElementSibling),\n" ++
    "      nn(tree.parentNode), nn(s1.parentElement),\n" ++
    "      tree.parentNode === document.body, s1.parentElement === tree,\n" ++
    "      document.documentElement.parentNode === document,\n" ++
    "      document.body.contains(s1), tree.contains(document.body),\n" ++
    "      tree.contains(tree), tree.contains(tree.firstChild), tree.contains(null),\n" ++
    "    ]);\n" ++
    "  };\n" ++
    "  window.__treeTruth = window.__treeProbe();\n" ++
    "</script>";

fn runBridgeDomFastpath(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(DOM_FASTPATH_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const box = document.getElementById('box');\n" ++
            "  const svg = box.firstElementChild;\n" ++
            "  const side = JSON.stringify([\n" ++
            "    box.tagName, box.nodeName, box.nodeType, box.id, box.className,\n" ++
            "    box.getAttribute('data-x'), box.getAttribute('DATA-X'),\n" ++
            "    box.getAttribute('nope'), box.hasAttribute('title'), box.hasAttribute('nope'),\n" ++
            "    svg.tagName, svg.getAttribute('viewBox'), svg.getAttribute('viewbox'),\n" ++
            "  ]);\n" ++
            "  if (side !== window.__truth) return false;\n" ++
            "  if (box.getAttribute !== box.getAttribute) return false;\n" ++
            "  if (window.__treeProbe() !== window.__treeTruth) return false;\n" ++
            "  const el = document.createElementNS('http://www.w3.org/2000/svg', 'rect');\n" ++
            "  el.setAttribute('width', '5');\n" ++
            "  const nullNs = document.createElementNS('', 'Mixed');\n" ++
            "  if (el.tagName !== 'rect' || el.getAttribute('width') !== '5' || nullNs.tagName !== 'Mixed') return false;\n" ++
            "  const tree = document.getElementById('tree');\n" ++
            "  const s1 = document.getElementById('s1');\n" ++
            "  const nn = (n) => (n ? n.id || n.nodeName : null);\n" ++
            "  const ids = (l) => Array.prototype.map.call(l, nn).join(',');\n" ++
            "  const other = document.implementation.createHTMLDocument('o');\n" ++
            "  other.body.innerHTML = '<p id=\"o\" class=\"k\"><i></i></p>';\n" ++
            "  const op = other.getElementById('o');\n" ++
            "  return nn(document.body) === 'BODY' && document.body === document.querySelector('body') &&\n" ++
            "    nn(document.getElementById('s2')) === 's2' && document.getElementById('') === null &&\n" ++
            "    nn(document.querySelector('#tree b')) === 's2' && nn(tree.querySelector(':scope > b')) === 's2' &&\n" ++
            "    ids(document.querySelectorAll('#tree > *')) === 's1,s2' &&\n" ++
            "    s1.matches('#tree > span') && nn(s1.closest('div')) === 'tree' && s1.closest('p') === null &&\n" ++
            "    nn(document.querySelector('svg rect')) === 'r' &&\n" ++
            "    document.querySelectorAll('span::before').length === 0 &&\n" ++
            "    nn(document.querySelector.call(other, '#o')) === 'o' &&\n" ++
            "    s1.matches.call(op, '.k') && s1.getAttribute.call(op, 'class') === 'k';\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  Element.prototype.getAttribute = function (n) { return 'patched:' + n; };\n" ++
            "  const d = document.getElementById('box');\n" ++
            "  return d.getAttribute('data-x') === 'patched:data-x';\n" ++
            "})()",
        );
    }
    recordCase(res, "bridge-dom-fastpath", ok);
}

// ============================================================================
// 3. bridge-cycle-collect (test/e2e/bridge-cycle-collect.e2e.test.ts)
// ============================================================================
fn runBridgeCycleCollect(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<div id=host></div><script>window.v8kept = [];</script>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const host = document.getElementById('host');\n" ++
            "  if (!host) return false;\n" ++
            "  for (let i = 0; i < 500; i++) {\n" ++
            "    const el = document.createElement('div');\n" ++
            "    Object.assign(el, { __fiber: { stateNode: el, i } });\n" ++
            "    host.appendChild(el);\n" ++
            "    host.removeChild(el);\n" ++
            "  }\n" ++
            "  for (let i = 0; i < 200; i++) {\n" ++
            "    const el = document.createElement('div');\n" ++
            "    Object.assign(el, { __fiber: { stateNode: el, i } });\n" ++
            "    host.appendChild(el);\n" ++
            "    host.removeChild(el);\n" ++
            "    window.v8kept.push(el);\n" ++
            "  }\n" ++
            "  return window.v8kept.every((el, i) => {\n" ++
            "    if (!(el instanceof HTMLDivElement)) return false;\n" ++
            "    const f = el.__fiber;\n" ++
            "    return f && f.stateNode === el && f.i === i;\n" ++
            "  });\n" ++
            "})()",
        );
    }
    recordCase(res, "bridge-cycle-collect", ok);
}

// ============================================================================
// 4. intersection-observer (test/e2e/intersection-observer.e2e.test.ts)
// ============================================================================
fn runIntersectionObserver(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(200, 100);
    if (ok) {
        ok = client.setContent(
            "<style>html,body{margin:0}#below{margin-top:150px;width:40px;height:20px}#visible{width:40px;height:20px}</style>" ++
            "<div id=\"visible\"></div><div id=\"below\"></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const below = document.getElementById('below');\n" ++
            "  const visible = document.getElementById('visible');\n" ++
            "  const r = await new Promise((resolve) => {\n" ++
            "    const observer = new IntersectionObserver(function (entries) {\n" ++
            "      resolve({\n" ++
            "        thisIsObserver: this === observer,\n" ++
            "        secondIsObserver: arguments[1] === observer,\n" ++
            "        entries: entries.map((e) => ({\n" ++
            "          id: e.target.id, is: e.isIntersecting,\n" ++
            "          hasRoot: !!e.rootBounds, isEntry: e instanceof IntersectionObserverEntry,\n" ++
            "        })),\n" ++
            "      });\n" ++
            "    }, { threshold: [0, 0.5, 1] });\n" ++
            "    observer.observe(below);\n" ++
            "    observer.observe(visible);\n" ++
            "  });\n" ++
            "  const b = r.entries.find((e) => e.id === 'below');\n" ++
            "  const v = r.entries.find((e) => e.id === 'visible');\n" ++
            "  return r.thisIsObserver && r.secondIsObserver && b && !b.is && v && v.is && v.hasRoot && v.isEntry;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent("<style>html,body{margin:0}#target{display:none}</style><div id=\"target\"></div>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const target = document.getElementById('target');\n" ++
            "  const r = await new Promise((resolve) => {\n" ++
            "    new IntersectionObserver(([e]) => resolve({\n" ++
            "      tw: e.boundingClientRect.width, th: e.boundingClientRect.height,\n" ++
            "      iw: e.intersectionRect.width, ih: e.intersectionRect.height,\n" ++
            "      is: e.isIntersecting,\n" ++
            "    })).observe(target);\n" ++
            "  });\n" ++
            "  return r.tw === 0 && r.th === 0 && r.iw === 0 && r.ih === 0 && r.is === false;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent("<style>html,body{margin:0}#root,#target{width:40px;height:20px}</style><div id=\"root\"></div><div id=\"target\"></div>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const root = document.getElementById('root');\n" ++
            "  const target = document.getElementById('target');\n" ++
            "  const r = await new Promise((resolve) => {\n" ++
            "    new IntersectionObserver(([e]) => resolve({ is: e.isIntersecting, ratio: e.intersectionRatio }), { root }).observe(target);\n" ++
            "  });\n" ++
            "  return r.is === false && r.ratio === 0;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent("<style>html,body{margin:0}</style><svg width=\"100\" height=\"100\" viewBox=\"0 0 100 100\"><rect id=\"target\" x=\"10\" y=\"20\" width=\"30\" height=\"40\"/></svg>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const target = document.getElementById('target');\n" ++
            "  const r = await new Promise((resolve) => {\n" ++
            "    new IntersectionObserver(([e]) => resolve({\n" ++
            "      x: e.boundingClientRect.x, y: e.boundingClientRect.y,\n" ++
            "      w: e.boundingClientRect.width, h: e.boundingClientRect.height,\n" ++
            "      ratio: e.intersectionRatio, is: e.isIntersecting,\n" ++
            "    })).observe(target);\n" ++
            "  });\n" ++
            "  return r.x === 10 && r.y === 20 && r.w === 30 && r.h === 40 && r.ratio === 1 && r.is === true;\n" ++
            "})()",
        );
    }
    recordCase(res, "intersection-observer", ok);
}

// ============================================================================
// 5. page-module-registry (test/e2e/page-module-registry.e2e.test.ts)
// ============================================================================
fn runPageModuleRegistry(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>start</title><script type=\"module\">\n" ++
        "  import * as ns from \"file:///bundle/internal-state.js\";\n" ++
        "  document.title = \"static:\" + typeof ns.getInternalState;\n" ++
        "</script>",
    );
    if (ok) {
        ok = waitEvalTrue(client, "document.readyState === 'complete'", 100);
    }
    if (ok) {
        ok = client.evalTrue("document.title === 'start'");
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><title>start</title><script>\n" ++
            "  import(\"file:///bundle/internal-state.js\").then(\n" ++
            "    (ns) => { document.title = \"dynamic:\" + typeof ns.getInternalState; },\n" ++
            "    () => { document.title = \"refused\"; }\n" ++
            "  );\n" ++
            "</script>",
        );
    }
    if (ok) {
        ok = waitEvalTrue(client, "document.title === 'refused'", 100);
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><title>start</title><script>\n" ++
            "  const s = document.createElement(\"script\");\n" ++
            "  s.textContent = 'import(\"file:///bundle/internal-state.js\").then((ns) => { document.title = \"inserted:\" + typeof ns.getInternalState; }, () => { document.title = \"refused\"; });';\n" ++
            "  document.body.appendChild(s);\n" ++
            "</script>",
        );
    }
    if (ok) {
        ok = waitEvalTrue(client, "document.title === 'refused'", 100);
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><title>start</title><script>\n" ++
            "  {}\n" ++
            "  /}/.test(\"\");\n" ++
            "  import(\"./internal-state.js\").then(\n" ++
            "    (ns) => { document.title = \"lexer:\" + typeof ns.getInternalState; },\n" ++
            "    () => { document.title = \"refused\"; }\n" ++
            "  );\n" ++
            "</script>",
        );
    }
    if (ok) {
        ok = waitEvalTrue(client, "document.title === 'refused'", 100);
    }
    recordCase(res, "page-module-registry", ok);
}

// ============================================================================
// 6. script-font-dir (test/e2e/script-font-dir.e2e.test.ts + html/script-font-dir.html)
// ============================================================================
const SCRIPT_FONT_DIR_HTML =
    "<meta charset=\"utf-8\">\n" ++
    "<p id=\"encoded-hebrew\">&#x05D0;</p>\n" ++
    "<div id=\"inherited\" dir=\"rtl\"><span id=\"inherited-child\">latin</span></div>\n" ++
    "<div id=\"auto-pruned\" dir=\"auto\"><span dir=\"ltr\">latin</span>\u{0627}\u{062E}\u{062A}\u{0628}\u{0631}</div>\n" ++
    "<div id=\"mutable\" dir=\"auto\">latin</div>\n" ++
    "<input id=\"input-auto\" dir=\"auto\" value=\"latin\" placeholder=\"\u{0627}\u{062E}\u{062A}\u{0628}\u{0631}\">\n" ++
    "<textarea id=\"textarea-auto\" dir=\"auto\">latin</textarea>\n" ++
    "<div id=\"shadow-host\" dir=\"rtl\"></div>\n" ++
    "<script>\n" ++
    "  const root = document.getElementById('shadow-host').attachShadow({ mode: 'open' });\n" ++
    "  root.innerHTML = '<span id=\"shadow-child\">latin</span>';\n" ++
    "</script>";

fn runScriptFontDir(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(SCRIPT_FONT_DIR_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const inherited = document.getElementById('inherited-child');\n" ++
            "  const auto = document.getElementById('auto-pruned');\n" ++
            "  const mutable = document.getElementById('mutable');\n" ++
            "  const shadow = document.getElementById('shadow-host').shadowRoot.getElementById('shadow-child');\n" ++
            "  const input = document.getElementById('input-auto');\n" ++
            "  const textarea = document.getElementById('textarea-auto');\n" ++
            "  const beforeMutation = mutable.matches(':dir(ltr)');\n" ++
            "  input.value = '';\n" ++
            "  const inputPlaceholderIgnored = input.matches(':dir(ltr)');\n" ++
            "  mutable.textContent = '\u{0627}\u{062E}\u{062A}\u{0628}\u{0631}';\n" ++
            "  input.value = '\u{0627}\u{062E}\u{062A}\u{0628}\u{0631}';\n" ++
            "  textarea.value = '\u{0627}\u{062E}\u{062A}\u{0628}\u{0631}';\n" ++
            "  return inherited.matches(':dir(rtl)') === true &&\n" ++
            "    auto.matches(':dir(rtl)') === true &&\n" ++
            "    shadow.matches(':dir(rtl)') === true &&\n" ++
            "    beforeMutation === true &&\n" ++
            "    inputPlaceholderIgnored === true &&\n" ++
            "    mutable.matches(':dir(rtl)') === true &&\n" ++
            "    input.matches(':dir(rtl)') === true &&\n" ++
            "    textarea.matches(':dir(rtl)') === true;\n" ++
            "})()",
        );
    }
    recordCase(res, "script-font-dir", ok);
}

// ============================================================================
// 7. terminal-selection-after-navigation (test/e2e/terminal-selection-after-navigation.e2e.test.ts)
// ============================================================================
fn extractEscapedJsonInt(haystack: []const u8, key: []const u8): i32? {
    let pat_buf: [64]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\\\"{s}\\\":", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, haystack, pat) ?? return null;
    let i = pos + pat.len;
    while (i < haystack.len && (haystack[i] == ' ' || haystack[i] == '\t')) : (i += 1) {}
    if (i >= haystack.len) return null;
    let neg = false;
    if (haystack[i] == '-') {
        neg = true;
        i += 1;
    }
    let val: i32 = 0;
    let digits: usize = 0;
    while (i < haystack.len && haystack[i] >= '0' && haystack[i] <= '9') : (i += 1) {
        val = val * 10 + @as(i32, haystack[i] - '0');
        digits += 1;
    }
    if (digits == 0) return null;
    return if (neg) -val else val;
}

fn runTerminalSelectionAfterNavigation(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate("data:text/html,%3C!doctype%20html%3E%3Ca%20id%3Dnext%20href%3D%22data%3Atext%2Fhtml%2C%253C!doctype%2520html%253E%253Cp%2520id%253Dtarget%253Ezero%2520one%2520two%2520three%2520four%253C%2Fp%253E%22%3Enext%3C%2Fa%3E?ks_tty_css=1&ks_tty_cell=8x17");
    if (ok) {
        ok = waitEvalTrue(client, "!!document.querySelector('#next')", 100);
    }
    if (ok) {
        ok = client.evalTrue("(() => { document.querySelector('#next').click(); return true; })()");
    }
    if (ok) {
        ok = waitEvalTrue(client, "!!document.querySelector('#target')", 150);
    }
    if (ok) {
        const coords_res = client.eval(
            "JSON.stringify((() => { const r = document.querySelector('#target').getBoundingClientRect(); const i = globalThis[Symbol.for('kitesurf.internals')]; return { cellW: (typeof i === 'object' && i !== null) ? Number(i.ttyCellWidth || 0) : 0, left: Math.round(r.left), y: Math.round(r.top + r.height / 2) }; })())",
        ) catch "";
        if (coords_res.len == 0) {
            ok = false;
        } else {
            defer client.alloc.free(coords_res);
            const cw_opt = extractEscapedJsonInt(coords_res, "cellW");
            const left_opt = extractEscapedJsonInt(coords_res, "left");
            const y_opt = extractEscapedJsonInt(coords_res, "y");
            if (cw_opt == null || left_opt == null || y_opt == null || cw_opt.? != 8) {
                ok = false;
            } else {
                const cw = cw_opt.?;
                const left = left_opt.?;
                const y = y_opt.?;
                const start_x = left + 5 * cw + @divTrunc(cw, 2);
                const end_x = left + 11 * cw + @divTrunc(cw, 2);
                ok = dispatchMouseEvent(client, "mouseMoved", start_x, y, "none", 0, 0) &&
                    dispatchMouseEvent(client, "mousePressed", start_x, y, "left", 1, 1) &&
                    dispatchMouseEvent(client, "mouseMoved", end_x, y, "left", 1, 0);
                if (ok) {
                    ok = client.evalTrue("String(getSelection()) === 'one two'");
                }
                * = dispatchMouseEvent(client, "mouseReleased", end_x, y, "left", 0, 1);
            }
        }
    }
    recordCase(res, "terminal-selection-after-navigation", ok);
}

// ============================================================================
// 8. navigator-send-beacon (test/e2e/navigator-send-beacon.e2e.test.ts)
// ============================================================================
fn runNavigatorSendBeacon(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<button id=send>send</button>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  let returned = false;\n" ++
            "  let threw = false;\n" ++
            "  document.querySelector('#send').addEventListener('click', () => {\n" ++
            "    try {\n" ++
            "      returned = navigator.sendBeacon('https://example.com/analytics', 'event');\n" ++
            "    } catch {\n" ++
            "      threw = true;\n" ++
            "    }\n" ++
            "  });\n" ++
            "  document.querySelector('#send').click();\n" ++
            "  return returned === true && threw === false && typeof navigator.sendBeacon === 'function';\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  try {\n" ++
            "    navigator.sendBeacon('http://example.com:80:');\n" ++
            "    return false;\n" ++
            "  } catch (e) {\n" ++
            "    return (e && e.name) === 'TypeError';\n" ++
            "  }\n" ++
            "})()",
        );
    }
    recordCase(res, "navigator-send-beacon", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBridgeArrayLazy(&client, res);
    runBridgeDomFastpath(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBridgeCycleCollect(&client, res);
    runIntersectionObserver(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runPageModuleRegistry(&client, res);
    runScriptFontDir(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runTerminalSelectionAfterNavigation(&client, res);
    runNavigatorSendBeacon(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 37 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
