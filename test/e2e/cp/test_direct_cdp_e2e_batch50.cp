// test/e2e/cp/test_direct_cdp_e2e_batch50.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 50 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/CSS/Layout/JS/CDP demo suites:
//   1. range-live-mutation-demo (test/e2e/demo/range-live-mutation-demo.e2e.test.ts)
//   2. scrollintoview-demo (test/e2e/demo/scrollintoview-demo.e2e.test.ts)
//   3. selection-api (test/e2e/demo/selection-api.e2e.test.ts)
//   4. shadow-dir-directionality (test/e2e/demo/shadow-dir-directionality.e2e.test.ts)
//   5. shadow-scroll-ownership (test/e2e/demo/shadow-scroll-ownership.e2e.test.ts)
//   6. transition-settles-demo (test/e2e/demo/transition-settles-demo.e2e.test.ts)
//   7. vertical-scroll-demo (test/e2e/demo/vertical-scroll-demo.e2e.test.ts)
//   8. window-computed-style-probe (test/e2e/demo/window-computed-style-probe.e2e.test.ts)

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

fn dispatchMouseMoved(client: *DirectCdpClient, x: i64, y: i64): bool {
    let buf: [160]u8 = [0; 160];
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"mouseMoved\",\"x\":{d},\"y\":{d}}}",
        .{ x, y },
    ) catch return false;
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, "Input.dispatchMouseEvent", params) catch return false;
    client.alloc.free(res);
    return true;
}

fn dispatchMouseWheel(client: *DirectCdpClient, x: i64, y: i64, dx: i64, dy: i64): bool {
    let buf: [192]u8 = [0; 192];
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"mouseWheel\",\"x\":{d},\"y\":{d},\"deltaX\":{d},\"deltaY\":{d}}}",
        .{ x, y, dx, dy },
    ) catch return false;
    const send_fn = DirectCdpClient.send;
    const res = send_fn(client, "Input.dispatchMouseEvent", params) catch return false;
    client.alloc.free(res);
    return true;
}

// ---------------------------------------------------------------------------
// 1. range-live-mutation-demo (test/e2e/demo/range-live-mutation-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runRangeLiveMutationDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent("<!doctype html><html><body></body></html>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const out = [];\n" ++
            "  const check = (name, got, want) => {\n" ++
            "    out.push({ name, ok: JSON.stringify(got) === JSON.stringify(want) });\n" ++
            "  };\n" ++
            "  function freshText(data) {\n" ++
            "    const t = document.createTextNode(data);\n" ++
            "    document.body.appendChild(t);\n" ++
            "    return t;\n" ++
            "  }\n" ++
            "  function freshComment(data) {\n" ++
            "    const c = document.createComment(data);\n" ++
            "    document.body.appendChild(c);\n" ++
            "    return c;\n" ++
            "  }\n" ++
            "  function mkRange(sc, so, ec, eo) {\n" ++
            "    const r = document.createRange();\n" ++
            "    r.setStart(sc, so);\n" ++
            "    r.setEnd(ec, eo);\n" ++
            "    return r;\n" ++
            "  }\n" ++
            "  const snap = (r) => [r.startOffset, r.endOffset];\n" ++
            "  {\n" ++
            "    const t = freshText('0123456789');\n" ++
            "    const r = mkRange(t, 1, t, 5);\n" ++
            "    t.data = 'foo';\n" ++
            "    check('text .data= collapse', snap(r), [0, 0]);\n" ++
            "    check('text .data= container', r.startContainer === t, true);\n" ++
            "  }\n" ++
            "  {\n" ++
            "    const t = freshText('0123456789');\n" ++
            "    const r = mkRange(t, 1, t, 5);\n" ++
            "    t.textContent = 'foo';\n" ++
            "    check('text .textContent= collapse', snap(r), [0, 0]);\n" ++
            "  }\n" ++
            "  {\n" ++
            "    const t = freshText('0123456789');\n" ++
            "    const r = mkRange(t, 1, t, 5);\n" ++
            "    t.nodeValue = 'foo';\n" ++
            "    check('text .nodeValue= collapse', snap(r), [0, 0]);\n" ++
            "  }\n" ++
            "  {\n" ++
            "    const t = freshText('0123456789');\n" ++
            "    const r = mkRange(t, 0, t, 0);\n" ++
            "    t.data = 'foo';\n" ++
            "    check('text .data= zero stays', snap(r), [0, 0]);\n" ++
            "  }\n" ++
            "  {\n" ++
            "    const t = freshText('0123456789');\n" ++
            "    const r = mkRange(t, 1, t, 10);\n" ++
            "    t.data += 'foo';\n" ++
            "    check('text .data+= collapse', snap(r), [0, 0]);\n" ++
            "  }\n" ++
            "  {\n" ++
            "    const c = freshComment('0123456789');\n" ++
            "    const r = mkRange(c, 1, c, 5);\n" ++
            "    c.data = 'foo';\n" ++
            "    check('comment .data= collapse', snap(r), [0, 0]);\n" ++
            "  }\n" ++
            "  {\n" ++
            "    const c = freshComment('0123456789');\n" ++
            "    const r = mkRange(c, 1, c, 5);\n" ++
            "    c.textContent = 'foo';\n" ++
            "    check('comment .textContent= collapse', snap(r), [0, 0]);\n" ++
            "  }\n" ++
            "  {\n" ++
            "    const t = document.createTextNode('0123456789');\n" ++
            "    const r = mkRange(t, 1, t, 5);\n" ++
            "    t.data = 'foo';\n" ++
            "    check('detached text .data= collapse', snap(r), [0, 0]);\n" ++
            "  }\n" ++
            "  {\n" ++
            "    const t = freshText('0123456789');\n" ++
            "    const r = mkRange(t, 3, t, 8);\n" ++
            "    t.deleteData(2, 4);\n" ++
            "    check('deleteData mid', snap(r), [2, 4]);\n" ++
            "  }\n" ++
            "  {\n" ++
            "    const t = freshText('0123456789');\n" ++
            "    const r = mkRange(t, 3, t, 8);\n" ++
            "    t.replaceData(2, 4, 'xy');\n" ++
            "    check('replaceData mid', snap(r), [2, 6]);\n" ++
            "  }\n" ++
            "  {\n" ++
            "    const t = freshText('0123456789');\n" ++
            "    const r = mkRange(t, 3, t, 8);\n" ++
            "    t.insertData(2, 'xy');\n" ++
            "    check('insertData mid', snap(r), [5, 10]);\n" ++
            "  }\n" ++
            "  {\n" ++
            "    const t = freshText('0123456789');\n" ++
            "    const r = mkRange(t, 2, t, 7);\n" ++
            "    const n = t.splitText(4);\n" ++
            "    check('splitText start stays', [r.startContainer === t, r.startOffset], [true, 2]);\n" ++
            "    check('splitText end migrates', [r.endContainer === n, r.endOffset], [true, 3]);\n" ++
            "  }\n" ++
            "  {\n" ++
            "    const parent = document.createElement('div');\n" ++
            "    document.body.appendChild(parent);\n" ++
            "    const t = document.createTextNode('0123456789');\n" ++
            "    parent.appendChild(t);\n" ++
            "    const r = mkRange(parent, 1, parent, 1);\n" ++
            "    t.splitText(4);\n" ++
            "    check('splitText parent idx+1 bump', snap(r), [2, 2]);\n" ++
            "  }\n" ++
            "  {\n" ++
            "    const t = document.createTextNode('0123456789');\n" ++
            "    const r = mkRange(t, 2, t, 7);\n" ++
            "    t.splitText(4);\n" ++
            "    check('splitText detached', [r.startContainer === t, r.startOffset, r.endContainer === t, r.endOffset], [true, 2, true, 4]);\n" ++
            "  }\n" ++
            "  return out.length === 16 && out.every((x) => x.ok);\n" ++
            "})()",
        );
    }
    recordCase(res, "range-live-mutation-demo", ok);
}

// ---------------------------------------------------------------------------
// 2. scrollintoview-demo (test/e2e/demo/scrollintoview-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runScrollIntoViewDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.navigate(
            "data:text/html,<!doctype html><html><body style='margin:0'>" ++
            "<div id='top' style='height:50px;background:blue'>top</div>" ++
            "<div style='height:3000px'></div>" ++
            "<div id='target' style='height:100px;background:red'>target</div>" ++
            "<div style='height:3000px'></div>" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const wait = (ms) => new Promise((r) => setTimeout(r, ms));\n" ++
            "  const target = document.getElementById('target');\n" ++
            "  const evs = [];\n" ++
            "  window.addEventListener('scroll', (e) => evs.push('win:' + e.type + '(' + e.isTrusted + ')'));\n" ++
            "  document.addEventListener('scroll', (e) => evs.push('doc:' + e.type + '(' + e.isTrusted + ')'));\n" ++
            "  window.addEventListener('scrollend', (e) => evs.push('win:' + e.type));\n" ++
            "  document.addEventListener('scrollend', (e) => evs.push('doc:' + e.type));\n" ++
            "  const hasMethod = typeof target.scrollIntoView === 'function';\n" ++
            "  window.scrollTo(0, 0); target.scrollIntoView(); const afterDefault = window.scrollY;\n" ++
            "  window.scrollTo(0, 0); target.scrollIntoView(true); const afterTrue = window.scrollY;\n" ++
            "  window.scrollTo(0, 0); target.scrollIntoView(false); const afterFalse = window.scrollY;\n" ++
            "  window.scrollTo(0, 0); target.scrollIntoView({ block: 'start' }); const afterStart = window.scrollY;\n" ++
            "  window.scrollTo(0, 0); target.scrollIntoView({ block: 'center' }); const afterCenter = window.scrollY;\n" ++
            "  window.scrollTo(0, 0); target.scrollIntoView({ block: 'end' }); const afterEnd = window.scrollY;\n" ++
            "  target.scrollIntoView({ block: 'start' });\n" ++
            "  const stayAt = window.scrollY;\n" ++
            "  target.scrollIntoView({ block: 'nearest' });\n" ++
            "  const nearestNoMove = window.scrollY === stayAt;\n" ++
            "  window.scrollTo(0, 9999);\n" ++
            "  target.scrollIntoView({ block: 'nearest' });\n" ++
            "  const nearestFromAbove = window.scrollY;\n" ++
            "  window.scrollTo(0, 0);\n" ++
            "  target.scrollIntoView({ behavior: 'smooth', block: 'start' });\n" ++
            "  const afterSmooth = window.scrollY;\n" ++
            "  evs.length = 0;\n" ++
            "  window.scrollTo(0, 100);\n" ++
            "  window.scrollTo(0, 200);\n" ++
            "  window.scrollTo(0, 300);\n" ++
            "  await wait(200);\n" ++
            "  const scrollEvents = evs.filter((e) => e.includes(':scroll('));\n" ++
            "  const scrollendEvents = evs.filter((e) => e.includes(':scrollend'));\n" ++
            "  return hasMethod &&\n" ++
            "    afterDefault > 0 &&\n" ++
            "    afterDefault === afterTrue &&\n" ++
            "    afterTrue > afterFalse &&\n" ++
            "    afterStart === afterTrue &&\n" ++
            "    afterEnd === afterFalse &&\n" ++
            "    afterCenter < afterStart && afterCenter > afterEnd &&\n" ++
            "    nearestNoMove &&\n" ++
            "    nearestFromAbove === afterStart &&\n" ++
            "    afterSmooth === afterStart &&\n" ++
            "    typeof target.scrollTop === 'number' &&\n" ++
            "    typeof target.scrollLeft === 'number' &&\n" ++
            "    typeof target.scrollWidth === 'number' &&\n" ++
            "    typeof target.scrollHeight === 'number' &&\n" ++
            "    target.scrollHeight >= 0 &&\n" ++
            "    scrollEvents.length === 6 &&\n" ++
            "    scrollendEvents.length === 2 &&\n" ++
            "    scrollEvents.every((e) => e.endsWith('(true)')) &&\n" ++
            "    evs.includes('doc:scroll(true)') &&\n" ++
            "    evs.includes('win:scroll(true)') &&\n" ++
            "    evs.includes('doc:scrollend') &&\n" ++
            "    evs.includes('win:scrollend') &&\n" ++
            "    scrollendEvents.length < scrollEvents.length;\n" ++
            "})()",
        );
    }
    recordCase(res, "scrollintoview-demo", ok);
}

// ---------------------------------------------------------------------------
// 3. selection-api (test/e2e/demo/selection-api.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runSelectionApi(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><body>" ++
            "<div id=\"a\">alpha</div><div id=\"b\">beta</div>" ++
            "<input id=\"inp\" value=\"hello\">" ++
            "<div id=\"host\"></div>" ++
            "<div id=\"attr\" onselectionchange=\"window.__attrFired = true\"></div>" ++
            "</body>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const sel = getSelection();\n" ++
            "  const a = document.getElementById('a');\n" ++
            "  const b = document.getElementById('b');\n" ++
            "  sel.collapse(b.firstChild, 2);\n" ++
            "  sel.extend(a.firstChild, 1);\n" ++
            "  const direction = sel.direction;\n" ++
            "  const anchorIsB = sel.anchorNode === b.firstChild;\n" ++
            "  const focusIsA = sel.focusNode === a.firstChild;\n" ++
            "  const rangeStartIsA = sel.getRangeAt(0).startContainer === a.firstChild;\n" ++
            "  let collapseThrow = 'none';\n" ++
            "  try { sel.collapse(a.firstChild, 999); } catch (e) { collapseThrow = e.name; }\n" ++
            "  const detached = document.createElement('div');\n" ++
            "  detached.textContent = 'x';\n" ++
            "  const before = sel.anchorNode;\n" ++
            "  sel.collapse(detached.firstChild, 0);\n" ++
            "  const detachedAborts = sel.anchorNode === before;\n" ++
            "  sel.selectAllChildren(a.firstChild);\n" ++
            "  const textSelectAll = sel.getRangeAt(0).endOffset === 0;\n" ++
            "  let removeThrow = 'none';\n" ++
            "  try { sel.removeRange(document.createRange()); } catch (e) { removeThrow = e.name; }\n" ++
            "  sel.selectAllChildren(a);\n" ++
            "  const frag = document.createDocumentFragment();\n" ++
            "  frag.append(document.createElement('span'));\n" ++
            "  sel.getRangeAt(0).selectNodeContents(frag.firstChild);\n" ++
            "  const rerootedCount = sel.rangeCount;\n" ++
            "  let docEvents = 0;\n" ++
            "  document.addEventListener('selectionchange', () => docEvents++);\n" ++
            "  sel.collapse(a.firstChild, 0);\n" ++
            "  sel.collapse(a.firstChild, 1);\n" ++
            "  const syncEvents = docEvents;\n" ++
            "  await new Promise((r) => setTimeout(r, 0));\n" ++
            "  const asyncEvents = docEvents;\n" ++
            "  const inp = document.getElementById('inp');\n" ++
            "  let inpEvents = 0;\n" ++
            "  inp.addEventListener('selectionchange', () => inpEvents++);\n" ++
            "  inp.setSelectionRange(1, 3);\n" ++
            "  await new Promise((r) => setTimeout(r, 0));\n" ++
            "  const controlEvents = inpEvents;\n" ++
            "  window.__attrFired = false;\n" ++
            "  document.getElementById('attr').dispatchEvent(new Event('selectionchange'));\n" ++
            "  const attrHandler = window.__attrFired;\n" ++
            "  return direction === 'backward' &&\n" ++
            "    anchorIsB && focusIsA && rangeStartIsA &&\n" ++
            "    collapseThrow === 'IndexSizeError' &&\n" ++
            "    detachedAborts && textSelectAll &&\n" ++
            "    removeThrow === 'NotFoundError' &&\n" ++
            "    rerootedCount === 0 &&\n" ++
            "    syncEvents === 0 && asyncEvents === 1 &&\n" ++
            "    controlEvents === 1 && attrHandler === true;\n" ++
            "})()",
        );
    }
    recordCase(res, "selection-api", ok);
}

// ---------------------------------------------------------------------------
// 4. shadow-dir-directionality (test/e2e/demo/shadow-dir-directionality.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runShadowDirDirectionality(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body>" ++
            "<div id=\"hostRtlSlot\"><p>paragraph.</p></div>" ++
            "<div id=\"hostAutoSlot\"><p>&#x5D0;&#x5D1;&#x5D2;.</p></div>" ++
            "<span id=\"hostAuto\" dir=\"auto\"></span>" ++
            "<bdi id=\"bdi\">&#x5D0;&#x5D1;</bdi>" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const h1 = document.getElementById('hostRtlSlot');\n" ++
            "  h1.attachShadow({ mode: 'open' }).innerHTML = '<slot dir=\"rtl\"></slot>';\n" ++
            "  const p1 = h1.querySelector('p');\n" ++
            "  const h2 = document.getElementById('hostAutoSlot');\n" ++
            "  h2.attachShadow({ mode: 'open' }).innerHTML = '<slot dir=\"auto\"></slot>';\n" ++
            "  const p2 = h2.querySelector('p');\n" ++
            "  const h3 = document.getElementById('hostAuto');\n" ++
            "  h3.attachShadow({ mode: 'open' }).innerHTML = '\\u05D0\\u05D1\\u05D2.';\n" ++
            "  const bdi = document.getElementById('bdi');\n" ++
            "  return p1.matches(':dir(ltr)') === true &&\n" ++
            "    getComputedStyle(p1).direction === 'rtl' &&\n" ++
            "    p2.matches(':dir(ltr)') === true &&\n" ++
            "    getComputedStyle(p2).direction === 'rtl' &&\n" ++
            "    h3.matches(':dir(ltr)') === true &&\n" ++
            "    getComputedStyle(h3).direction === 'ltr' &&\n" ++
            "    bdi.matches(':dir(rtl)') === true &&\n" ++
            "    getComputedStyle(bdi).direction === 'rtl' &&\n" ++
            "    bdi.matches(':dir(sideways)') === false;\n" ++
            "})()",
        );
    }
    recordCase(res, "shadow-dir-directionality", ok);
}

// ---------------------------------------------------------------------------
// 5. shadow-scroll-ownership (test/e2e/demo/shadow-scroll-ownership.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runShadowScrollOwnership(client: *DirectCdpClient, res: *SuiteResult) {
    const html = "<style>body{margin:0;height:3000px}</style>" ++
        "<div id=\"host\" style=\"width:200px;height:200px;overflow:scroll\"></div>";
    let ok = client.setViewport(800, 600);

    // Case 1: wheel over shadow content scrolls its host
    if (ok) {
        ok = client.setContent(html);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const host = document.getElementById('host');\n" ++
            "  host.attachShadow({ mode: 'open' }).innerHTML = '<div style=\"height:800px\"></div><div id=\"target\" style=\"height:50px\">target</div>';\n" ++
            "  return !!host.shadowRoot;\n" ++
            "})()",
        );
    }
    if (ok) {
        const rect_res = client.eval(
            "(() => { const r = document.getElementById('host').getBoundingClientRect(); return { left: Math.round(r.left), top: Math.round(r.top) }; })()",
        ) catch null;
        if (rr := rect_res) {
            defer client.alloc.free(rr);
            const left_opt = extractJsonInt(rr, "\"left\":");
            const top_opt = extractJsonInt(rr, "\"top\":");
            if (lx := left_opt) {
                if (ty := top_opt) {
                    ok = dispatchMouseMoved(client, lx + 100, ty + 100);
                    if (ok) {
                        ok = dispatchMouseWheel(client, lx + 100, ty + 100, 0, 120);
                    }
                    * = usleep(60_000);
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
    if (ok) {
        ok = client.evalTrue(
            "(() => document.getElementById('host').scrollTop === 120 && window.scrollY === 0)()",
        );
    }

    // Case 2: scrollIntoView traverses shadow-root parents safely
    if (ok) {
        ok = client.setContent(html);
    }
    if (ok) {
        ok = client.evalTrue(
            "(async () => {\n" ++
            "  const host = document.getElementById('host');\n" ++
            "  host.attachShadow({ mode: 'open' }).innerHTML = '<div style=\"height:800px\"></div><div id=\"target\" style=\"height:50px\">target</div>';\n" ++
            "  host.shadowRoot.querySelector('#target').scrollIntoView();\n" ++
            "  await new Promise((r) => setTimeout(r, 30));\n" ++
            "  return host.scrollTop > 0 && window.scrollY === 150;\n" ++
            "})()",
        );
    }
    recordCase(res, "shadow-scroll-ownership", ok);
}

// ---------------------------------------------------------------------------
// 6. transition-settles-demo (test/e2e/demo/transition-settles-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runTransitionSettlesDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><head><style>" ++
            "#t { background-color: rgb(0, 255, 0); animation: go 10s linear; }" ++
            "@keyframes go { from { background-color: rgb(255, 0, 0); } to { background-color: rgb(0, 0, 255); } }" ++
            "</style></head><body><div id=\"t\">x</div></body></html>",
        );
    }
    if (ok) {
        * = usleep(80_000);
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const t = document.getElementById('t');\n" ++
            "  window.__read1 = getComputedStyle(t).backgroundColor;\n" ++
            "  return window.__read1 !== 'rgb(0, 255, 0)';\n" ++
            "})()",
        );
    }
    if (ok) {
        * = usleep(500_000);
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const t = document.getElementById('t');\n" ++
            "  t.setAttribute('data-poke', '1');\n" ++
            "  const read2 = getComputedStyle(t).backgroundColor;\n" ++
            "  return read2 !== 'rgb(0, 255, 0)' && read2 !== window.__read1;\n" ++
            "})()",
        );
    }
    recordCase(res, "transition-settles-demo", ok);
}

// ---------------------------------------------------------------------------
// 7. vertical-scroll-demo (test/e2e/demo/vertical-scroll-demo.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runVerticalScrollDemo(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(1280, 720);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><head><meta charset=\"utf-8\"><title>vertical-scroll</title>" ++
            "<style>" ++
            "body { margin: 0; font-family: sans-serif; }" ++
            "section { height: 700px; padding: 24px; box-sizing: border-box; font-size: 32px; }" ++
            "#top { background: #f6d365; }" ++
            "#middle { background: #96e6a1; }" ++
            "#bottom { background: #84fab0; }" ++
            "</style></head><body>" ++
            "<section id=\"top\">top</section>" ++
            "<section id=\"middle\">middle</section>" ++
            "<section id=\"bottom\">bottom</section>" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const h0 = document.elementFromPoint(20, 20)?.id || '';\n" ++
            "  if (window.scrollY !== 0 || h0 !== 'top') return false;\n" ++
            "  window.scrollTo(0, 720);\n" ++
            "  const sy = window.scrollY;\n" ++
            "  const py = window.pageYOffset;\n" ++
            "  const h1 = document.elementFromPoint(20, 20)?.id || '';\n" ++
            "  if (sy < 700 || py !== sy || h1 !== 'middle') return false;\n" ++
            "  window.scrollTo(0, 0);\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = dispatchMouseMoved(client, 20, 20);
    }
    if (ok) {
        ok = dispatchMouseWheel(client, 20, 20, 0, 760);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const hit = document.elementFromPoint(20, 20)?.id || '';\n" ++
            "  return window.scrollY >= 700 && hit === 'middle';\n" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><head><style>" ++
            "html, body { height: 100%; margin: 0; }" ++
            "body { overflow: visible; }" ++
            "#tall { height: 5000px; background: linear-gradient(#f6d365, #84fab0); }" ++
            "</style></head><body><div id=\"tall\">tall</div></body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  window.scrollTo(0, 1500);\n" ++
            "  const bodyRectH = document.body.getBoundingClientRect().height;\n" ++
            "  const bodyScrollH = document.body.scrollHeight;\n" ++
            "  return bodyRectH < bodyScrollH && window.scrollY >= 1400;\n" ++
            "})()",
        );
    }
    recordCase(res, "vertical-scroll-demo", ok);
}

// ---------------------------------------------------------------------------
// 8. window-computed-style-probe (test/e2e/demo/window-computed-style-probe.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runWindowComputedStyleProbe(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><head><style>" ++
            "#target { color: rgb(255, 0, 0); background-color: rgb(0, 128, 255); font-size: 24px; display: block; }" ++
            "#parent { background-color: rgb(0, 200, 100); }" ++
            "#child { }" ++
            "</style></head><body>" ++
            "<div id=\"target\">styled</div>" ++
            "<div id=\"parent\"><div id=\"child\">child</div></div>" ++
            "</body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const target = document.getElementById('target');\n" ++
            "  if (!target) return false;\n" ++
            "  const s = window.getComputedStyle(target);\n" ++
            "  const bodyStyle = window.getComputedStyle(document.body);\n" ++
            "  let assignThrew = false; let assignError = '';\n" ++
            "  try { s.color = 'blue'; } catch (e) { assignThrew = true; assignError = e && e.name; }\n" ++
            "  let setPropThrew = false; let setPropError = '';\n" ++
            "  try { s.setProperty('color', 'blue'); } catch (e) { setPropThrew = true; setPropError = e && e.name; }\n" ++
            "  return s.color === 'rgb(255, 0, 0)' &&\n" ++
            "    s.backgroundColor === 'rgb(0, 128, 255)' &&\n" ++
            "    s.fontSize === '24px' &&\n" ++
            "    s.display === 'block' &&\n" ++
            "    s['background-color'] === 'rgb(0, 128, 255)' &&\n" ++
            "    s.getPropertyValue('background-color') === 'rgb(0, 128, 255)' &&\n" ++
            "    s.getPropertyValue('backgroundColor') === '' &&\n" ++
            "    s.parentRule === null &&\n" ++
            "    typeof s.length === 'number' && s.length > 100 &&\n" ++
            "    s.thisPropertyDoesNotExist === undefined &&\n" ++
            "    typeof bodyStyle.display === 'string' && bodyStyle.display.length > 0 &&\n" ++
            "    assignThrew === true && assignError === 'NoModificationAllowedError' &&\n" ++
            "    setPropThrew === true && setPropError === 'NoModificationAllowedError';\n" ++
            "})()",
        );
    }
    recordCase(res, "window-computed-style-probe", ok);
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
    runRangeLiveMutationDemo(&client, res);
    runScrollIntoViewDemo(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSelectionApi(&client, res);
    runShadowDirDirectionality(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runShadowScrollOwnership(&client, res);
    runTransitionSettlesDemo(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runVerticalScrollDemo(&client, res);
    runWindowComputedStyleProbe(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 50 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
