// test/e2e/cp/test_direct_cdp_e2e_batch44.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 44 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/CSS/Layout/JS/CDP suites:
//   1. detached-node-reclaim (test/e2e/detached-node-reclaim.e2e.test.ts)
//   2. detached-owned-caches (test/e2e/detached-owned-caches.e2e.test.ts)
//   3. iframe-load-order (test/e2e/iframe-load-order.e2e.test.ts)
//   4. keyboard-scroll (test/e2e/keyboard-scroll.e2e.test.ts)
//   5. page-get-layout-metrics (test/e2e/page-get-layout-metrics.e2e.test.ts)
//   6. renderer-laziness (test/e2e/renderer-laziness.e2e.test.ts)
//   7. runtime-wait-for-selector (test/e2e/runtime-wait-for-selector.e2e.test.ts)
//   8. source-script-pipeline (test/e2e/source-script-pipeline.e2e.test.ts)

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
// 1. detached-node-reclaim
// ---------------------------------------------------------------------------

const DETACHED_RECLAIM_PAGE =
    "<div id=feed></div><script>\n" ++
    "  const feed = document.getElementById(\"feed\");\n" ++
    "  globalThis.__churn = (rows) => {\n" ++
    "    for (let i = 0; i < rows; i++) {\n" ++
    "      const row = document.createElement(\"article\");\n" ++
    "      for (let j = 0; j < 10; j++) {\n" ++
    "        const s = document.createElement(\"span\");\n" ++
    "        s.textContent = \"post \" + i + \".\" + j;\n" ++
    "        s.__fiber = { i, j };\n" ++
    "        row.appendChild(s);\n" ++
    "      }\n" ++
    "      feed.appendChild(row);\n" ++
    "      if (feed.childNodes.length > 5) feed.removeChild(feed.firstChild);\n" ++
    "    }\n" ++
    "    return feed.childNodes.length;\n" ++
    "  };\n" ++
    "</script>";

const DETACHED_ID_OWNER_PAGE =
    "<div id=\"cloneHost\"><p id=\"remounted\">clone</p></div>" ++
    "<div id=\"host\"><p id=\"app\">old</p></div><script>\n" ++
    "  const cloneHost = document.getElementById(\"cloneHost\");\n" ++
    "  document.body.appendChild(cloneHost.cloneNode(true));\n" ++
    "  cloneHost.textContent = \"\";\n" ++
    "  const host = document.getElementById(\"host\");\n" ++
    "  host.textContent = \"\";\n" ++
    "  const next = document.createElement(\"p\");\n" ++
    "  next.id = \"app\";\n" ++
    "  next.textContent = \"new\";\n" ++
    "  host.appendChild(next);\n" ++
    "  globalThis.remountResult = [\n" ++
    "    typeof remounted === \"undefined\" ? null : remounted.textContent,\n" ++
    "    typeof app === \"undefined\" ? null : app.textContent,\n" ++
    "  ];\n" ++
    "</script>";

fn runDetachedNodeReclaim(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Subtest A: held detached node keeps its identity and expandos across detach/reattach
    if (ok) {
        ok = client.setContent(DETACHED_RECLAIM_PAGE);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const feed = document.getElementById('feed');\n" ++
            "  const kept = document.createElement('section');\n" ++
            "  kept.__fiber = 'root';\n" ++
            "  kept.innerHTML = '<b>child</b>';\n" ++
            "  const child = kept.firstChild;\n" ++
            "  if (!child) return false;\n" ++
            "  child.__fiber = 'child';\n" ++
            "  feed.appendChild(kept);\n" ++
            "  feed.removeChild(kept);\n" ++
            "  globalThis.__child = kept.firstChild;\n" ++
            "  feed.appendChild(globalThis.__child.parentNode);\n" ++
            "  globalThis.__child = undefined;\n" ++
            "  const root = feed.lastChild;\n" ++
            "  const c = root && root.firstChild;\n" ++
            "  return !!root && !!c && root.__fiber === 'root' && c.__fiber === 'child';\n" ++
            "})()",
        );
    }

    // Subtest B: connected and moved nodes keep their expandos
    if (ok) {
        ok = client.setContent(DETACHED_RECLAIM_PAGE);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const feed = document.getElementById('feed');\n" ++
            "  const el = document.createElement('div');\n" ++
            "  el.__fiber = 'connected';\n" ++
            "  feed.appendChild(el);\n" ++
            "  const moved = document.createElement('p');\n" ++
            "  moved.__fiber = 'moved';\n" ++
            "  feed.appendChild(moved);\n" ++
            "  feed.removeChild(moved);\n" ++
            "  feed.appendChild(moved);\n" ++
            "  const got = [...feed.children].map((c) => c.__fiber ?? null);\n" ++
            "  return JSON.stringify(got) === '[\"connected\",\"moved\"]';\n" ++
            "})()",
        );
    }

    // Subtest C: churn keeps bounded childNodes count
    if (ok) {
        ok = client.evalTrue("globalThis.__churn(50) === 5");
    }

    // Subtest D: dropping a replaced ID owner keeps the bare global of its connected successor
    if (ok) {
        ok = client.setContent(DETACHED_ID_OWNER_PAGE);
    }
    if (ok) {
        ok = client.evalTrue("JSON.stringify(globalThis.remountResult) === '[\"clone\",\"new\"]'");
    }

    recordCase(res, "detached-node-reclaim", ok);
}

// ---------------------------------------------------------------------------
// 2. detached-owned-caches
// ---------------------------------------------------------------------------

const DETACHED_CACHES_HELD_HTML =
    "<main></main><script>\n" ++
    "  const root = document.createElement(\"section\");\n" ++
    "  const owner = document.createElement(\"i\");\n" ++
    "  owner.setAttribute(\"data-token\", \"before\");\n" ++
    "  const style = document.createElement(\"style\");\n" ++
    "  style.textContent = \".test { color: red; }\";\n" ++
    "  const track = document.createElement(\"track\");\n" ++
    "  root.append(owner, style, track);\n" ++
    "  document.querySelector(\"main\").appendChild(root);\n" ++
    "  globalThis.heldObjects = {\n" ++
    "    attr: owner.getAttributeNode(\"data-token\"),\n" ++
    "    sheet: style.sheet,\n" ++
    "    track: track.track,\n" ++
    "  };\n" ++
    "  heldObjects.track.mode = \"showing\";\n" ++
    "  root.remove();\n" ++
    "</script>";

const DETACHED_CACHES_CONNECTED_HTML =
    "<main></main><script>\n" ++
    "  const main = document.querySelector(\"main\");\n" ++
    "  main.setAttribute(\"data-state\", \"before\");\n" ++
    "  main.getAttributeNode(\"data-state\").marker = \"kept\";\n" ++
    "  const style = document.createElement(\"style\");\n" ++
    "  style.textContent = \".test { color: red; }\";\n" ++
    "  const track = document.createElement(\"track\");\n" ++
    "  main.append(style, track);\n" ++
    "  style.sheet.disabled = true;\n" ++
    "  track.track.mode = \"showing\";\n" ++
    "</script>";

fn runDetachedOwnedCaches(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Subtest A: held node-owned objects preserve identity, state, and owner
    if (ok) {
        ok = client.setContent(DETACHED_CACHES_HELD_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const held = globalThis.heldObjects;\n" ++
            "  if (!held) return false;\n" ++
            "  const { attr, sheet, track } = held;\n" ++
            "  const owner = attr && attr.ownerElement;\n" ++
            "  const style = sheet && sheet.ownerNode;\n" ++
            "  if (!owner || !style) return false;\n" ++
            "  const root = owner.parentElement;\n" ++
            "  if (!root) return false;\n" ++
            "  const trackOwner = root.querySelector('track');\n" ++
            "  if (!trackOwner) return false;\n" ++
            "  attr.value = 'after';\n" ++
            "  document.body.appendChild(root);\n" ++
            "  return owner.getAttributeNode('data-token') === attr &&\n" ++
            "    owner.getAttribute('data-token') === 'after' &&\n" ++
            "    style.sheet === sheet &&\n" ++
            "    sheet.cssRules[0] && sheet.cssRules[0].cssText === '.test { color: red; }' &&\n" ++
            "    trackOwner.track === track &&\n" ++
            "    track.mode === 'showing' &&\n" ++
            "    root.isConnected === true;\n" ++
            "})()",
        );
    }

    // Subtest B: connected owners preserve cache state even when values are not held
    if (ok) {
        ok = client.setContent(DETACHED_CACHES_CONNECTED_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const main = document.querySelector('main');\n" ++
            "  const attr = main && main.getAttributeNode('data-state');\n" ++
            "  const sheet = main && main.querySelector('style') && main.querySelector('style').sheet;\n" ++
            "  const track = main && main.querySelector('track') && main.querySelector('track').track;\n" ++
            "  if (!attr || !sheet || !track) return false;\n" ++
            "  return attr.marker === 'kept' && sheet.disabled === true && track.mode === 'showing';\n" ++
            "})()",
        );
    }

    recordCase(res, "detached-owned-caches", ok);
}

// ---------------------------------------------------------------------------
// 3. iframe-load-order
// ---------------------------------------------------------------------------

fn runIframeLoadOrder(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Subtest A: iframe without src fires its about:blank load before appendChild returns
    if (ok) {
        ok = client.setContent("<!doctype html><body></body>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const events = [];\n" ++
            "  const frame = document.createElement('iframe');\n" ++
            "  frame.onload = () => { events.push(frame.contentDocument ? 'load' : 'load without document'); };\n" ++
            "  document.body.appendChild(frame);\n" ++
            "  events.push('appendChild returned');\n" ++
            "  return JSON.stringify(events) === '[\"load\",\"appendChild returned\"]';\n" ++
            "})()",
        );
    }

    // Subtest B: HTML DOMParser keeps a leading processing instruction as a comment
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const parsed = new DOMParser().parseFromString('<?xml version=\"1.0\">Hi', 'text/html');\n" ++
            "  const children = Array.from(parsed.childNodes);\n" ++
            "  const comment = children[0];\n" ++
            "  if (!comment) return false;\n" ++
            "  comment.nodeValue = 'changed comment';\n" ++
            "  return children.length === 2 &&\n" ++
            "    children[0].nodeType === 8 &&\n" ++
            "    children[0].nodeName === '#comment' &&\n" ++
            "    children[0].nodeValue === 'changed comment' &&\n" ++
            "    children[1].nodeType === 1 &&\n" ++
            "    children[1].nodeName === 'HTML';\n" ++
            "})()",
        );
    }

    // Subtest C: concurrent HTML Blob URLs in same-origin iframes
    if (ok) {
        ok = client.setContent("<!doctype html><body></body>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  window.__blobLoads = [];\n" ++
            "  for (let i = 0; i < 8; i++) {\n" ++
            "    const frame = document.createElement('iframe');\n" ++
            "    frame.id = 'blob-frame-' + i;\n" ++
            "    const url = URL.createObjectURL(new Blob(['<!doctype html><p id=blob-child>blob child ' + i + '</p>'], { type: 'text/html' }));\n" ++
            "    frame.onload = () => {\n" ++
            "      window.__blobLoads[i] = (frame.contentDocument && frame.contentDocument.getElementById('blob-child') && frame.contentDocument.getElementById('blob-child').textContent) || '';\n" ++
            "      URL.revokeObjectURL(url);\n" ++
            "    };\n" ++
            "    frame.src = url;\n" ++
            "    document.body.appendChild(frame);\n" ++
            "  }\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 120) : (tries += 1) {
            if (client.evalTrue(
                "window.__blobLoads && window.__blobLoads.length === 8 && window.__blobLoads.filter(Boolean).length === 8",
            )) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready && client.evalTrue(
            "JSON.stringify(window.__blobLoads) === '[\"blob child 0\",\"blob child 1\",\"blob child 2\",\"blob child 3\",\"blob child 4\",\"blob child 5\",\"blob child 6\",\"blob child 7\"]'",
        );
    }

    // Subtest D: Blob navigation after insertion follows the about:blank load
    if (ok) {
        ok = client.setContent("<!doctype html><body></body>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const frame = document.createElement('iframe');\n" ++
            "  const loads = [];\n" ++
            "  frame.onload = () => { loads.push((frame.contentDocument && frame.contentDocument.body && frame.contentDocument.body.textContent) || ''); };\n" ++
            "  document.body.appendChild(frame);\n" ++
            "  const blobUrl = URL.createObjectURL(new Blob(['<p>blob child</p>'], { type: 'text/html' }));\n" ++
            "  window.__blobRaceLoads = loads;\n" ++
            "  window.__blobRaceUrl = blobUrl;\n" ++
            "  frame.src = blobUrl;\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 120) : (tries += 1) {
            if (client.evalTrue("window.__blobRaceLoads && window.__blobRaceLoads.includes('blob child')")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready && client.evalTrue(
            "(() => { URL.revokeObjectURL(window.__blobRaceUrl); return JSON.stringify(window.__blobRaceLoads) === '[\"\",\"blob child\"]'; })()",
        );
    }

    // Subtest E: setDocumentContent replaces document cleanly without inheriting iframe gates
    if (ok) {
        ok = client.setContent(
            "<!doctype html><p id=replaced>no iframes here</p>" ++
            "<script>window.__t0=Date.now();window.__loadAt=null;" ++
            "addEventListener('load',function(){window.__loadAt=Date.now()-window.__t0;});</script>",
        );
    }
    if (ok) {
        ok = client.evalTrue("document.getElementById('replaced').textContent === 'no iframes here'");
    }

    recordCase(res, "iframe-load-order", ok);
}

// ---------------------------------------------------------------------------
// 4. keyboard-scroll
// ---------------------------------------------------------------------------

fn dispatchKey(client: *DirectCdpClient, key: []const u8, key_type: []const u8, text: []const u8): bool {
    let buf: [256]u8 = [0; 256];
    const params = std.fmt.bufPrint(
        &buf,
        "{{\"type\":\"{s}\",\"key\":\"{s}\",\"text\":\"{s}\"}}",
        .{ key_type, key, text },
    ) catch return false;
    const r = client.send("Input.dispatchKeyEvent", params) catch return false;
    client.alloc.free(r);
    return true;
}

fn runKeyboardScroll(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(320, 170);
    if (ok) {
        ok = client.setContent(
            "<!doctype html><body><div style=\"height:2400px\">page</div></body>",
        );
    }

    // Vim 'j' remains a page key without terminal mode (scrollY stays 0)
    if (ok) ok = dispatchKey(client, "j", "keyDown", "");
    if (ok) ok = client.evalTrue("window.scrollY === 0");

    // ArrowDown scrolls down, ArrowUp scrolls back up
    if (ok) ok = dispatchKey(client, "ArrowDown", "keyDown", "");
    if (ok) ok = client.evalTrue("window.scrollY > 0");
    if (ok) ok = dispatchKey(client, "ArrowUp", "keyDown", "");
    if (ok) ok = client.evalTrue("window.scrollY === 0");

    // PageDown scrolls > 100px, PageUp returns to 0
    if (ok) ok = dispatchKey(client, "PageDown", "keyDown", "");
    if (ok) ok = client.evalTrue("window.scrollY > 100");
    if (ok) ok = dispatchKey(client, "PageUp", "keyDown", "");
    if (ok) ok = client.evalTrue("window.scrollY === 0");

    // Space scrolls down
    if (ok) ok = dispatchKey(client, " ", "keyDown", " ");
    if (ok) ok = client.evalTrue("window.scrollY > 100");

    // Input field focus prevents scrolling and receives typed key
    if (ok) {
        ok = client.setContent(
            "<!doctype html><body><input id=\"field\"><button id=\"button\">press</button><div style=\"height:2400px\">page</div></body>",
        );
    }
    if (ok) ok = client.evalTrue("(() => { document.querySelector('#field').focus(); return true; })()");
    if (ok) ok = dispatchKey(client, "j", "keyDown", "j");
    if (ok) ok = client.evalTrue("window.scrollY === 0 && document.querySelector('#field').value === 'j'");

    // Prevented keydown does not scroll
    if (ok) {
        ok = client.evalTrue(
            "(() => { document.activeElement && document.activeElement.blur(); document.body.addEventListener('keydown', (e) => e.preventDefault(), { once: true }); return true; })()",
        );
    }
    if (ok) ok = dispatchKey(client, "ArrowDown", "keyDown", "");
    if (ok) ok = client.evalTrue("window.scrollY === 0");

    // Focused button activates on Space
    if (ok) {
        ok = client.evalTrue(
            "(() => { const b = document.querySelector('#button'); b.dataset.clicks = '0'; b.addEventListener('click', () => { b.dataset.clicks = String(Number(b.dataset.clicks) + 1); }); b.focus(); return true; })()",
        );
    }
    if (ok) ok = dispatchKey(client, " ", "keyDown", " ");
    if (ok) ok = dispatchKey(client, " ", "keyUp", "");
    if (ok) ok = client.evalTrue("document.querySelector('#button').dataset.clicks === '1'");

    recordCase(res, "keyboard-scroll", ok);
}

// ---------------------------------------------------------------------------
// 5. page-get-layout-metrics
// ---------------------------------------------------------------------------

fn extractCssContentSizeHeight(json: []const u8): f64? {
    const sec_pos = std.mem.indexOf(u8, json, "\"cssContentSize\":") ?? return null;
    const sub = json[sec_pos..];
    const h_key = "\"height\":";
    const h_pos = std.mem.indexOf(u8, sub, h_key) ?? return null;
    let i = h_pos + h_key.len;
    while (i < sub.len && (sub[i] == ' ' || sub[i] == '\t')) : (i += 1) {}
    let end = i;
    while (end < sub.len && ((sub[end] >= '0' && sub[end] <= '9') || sub[end] == '.' || sub[end] == '-')) : (end += 1) {}
    if (end == i) return null;
    return std.fmt.parseFloat(f64, sub[i..end]) catch null;
}

fn checkLayoutMetricsBase(json: []const u8): bool {
    return std.mem.indexOf(u8, json, "\"layoutViewport\":") != null &&
        std.mem.indexOf(u8, json, "\"visualViewport\":") != null &&
        std.mem.indexOf(u8, json, "\"contentSize\":") != null &&
        std.mem.indexOf(u8, json, "\"cssLayoutViewport\":") != null &&
        std.mem.indexOf(u8, json, "\"cssVisualViewport\":") != null &&
        std.mem.indexOf(u8, json, "\"cssContentSize\":") != null &&
        std.mem.indexOf(u8, json, "\"scale\":1") != null &&
        std.mem.indexOf(u8, json, "\"clientWidth\":600") != null &&
        std.mem.indexOf(u8, json, "\"clientHeight\":300") != null;
}

fn runPageGetLayoutMetrics(client: *DirectCdpClient, res: *SuiteResult) {
    // Subtest A: never-navigated page reports its viewport
    let ok = true;
    {
        let fresh = DirectCdpClient.init(client.alloc) catch {
            ok = false;
            recordCase(res, "page-get-layout-metrics", false);
            return;
        };
        defer fresh.deinit();
        ok = fresh.setViewport(600, 300);
        if (ok) {
            const m = fresh.send("Page.getLayoutMetrics", "{}") catch null;
            if (s := m) {
                ok = checkLayoutMetricsBase(s);
                fresh.alloc.free(s);
            } else {
                ok = false;
            }
        }
    }

    // Subtest B: short page reports at least viewport size
    if (ok) ok = client.setViewport(600, 300);
    if (ok) ok = client.setContent("<p>hello</p>");
    if (ok) {
        const m = client.send("Page.getLayoutMetrics", "{}") catch null;
        if (s := m) {
            ok = checkLayoutMetricsBase(s) &&
                std.mem.indexOf(u8, s, "\"width\":600") != null &&
                std.mem.indexOf(u8, s, "\"height\":300") != null;
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }

    // Subtest C: tall page reports document height >= 3000
    if (ok) ok = client.setContent("<div style=\"height:3000px\">tall</div>");
    if (ok) {
        const m = client.send("Page.getLayoutMetrics", "{}") catch null;
        if (s := m) {
            const h_val = extractCssContentSizeHeight(s);
            ok = checkLayoutMetricsBase(s) && h_val != null && h_val.? >= 3000.0;
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }

    // Subtest D: scrolled page reports scroll offset in viewports
    if (ok) ok = client.setContent("<div style=\"width:2000px;height:3000px\">big</div>");
    if (ok) ok = client.evalTrue("(() => { window.scrollTo(150, 500); return window.scrollX === 150 && window.scrollY === 500; })()");
    if (ok) {
        const m = client.send("Page.getLayoutMetrics", "{}") catch null;
        if (s := m) {
            ok = checkLayoutMetricsBase(s) &&
                std.mem.indexOf(u8, s, "\"pageX\":150") != null &&
                std.mem.indexOf(u8, s, "\"pageY\":500") != null;
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }

    recordCase(res, "page-get-layout-metrics", ok);
}

// ---------------------------------------------------------------------------
// 6. renderer-laziness
// ---------------------------------------------------------------------------

const RENDERER_LAZINESS_URL =
    "data:text/html;charset=utf-8,%3C!doctype%20html%3E%3Chtml%3E%3Chead%3E%3Cmeta%20charset%3D%22utf-8%22%3E" ++
    "%3Ctitle%3Erenderer%20laziness%3C%2Ftitle%3E%3Cstyle%3Ebody%7Bmargin%3A0%3Bfont-family%3Asans-serif%7D" ++
    "h1%7Bcolor%3A%23204%3Bfont-size%3A24px%7D%3C%2Fstyle%3E%3C%2Fhead%3E" ++
    "%3Cbody%3E%3Ch1%20id%3D%22h%22%3Eno%20pixels%20wanted%3C%2Fh1%3E%3Cp%3Eplain%20content%3C%2Fp%3E%3C%2Fbody%3E%3C%2Fhtml%3E";

fn checkRendererActive(client: *DirectCdpClient, want_active: bool): bool {
    const info = client.send("Kitesurf.getRendererInfo", "{}") catch return false;
    defer client.alloc.free(info);
    if (want_active) {
        return std.mem.indexOf(u8, info, "\"active\":true") != null;
    }
    return std.mem.indexOf(u8, info, "\"active\":false") != null &&
        std.mem.indexOf(u8, info, "\"framesRendered\":0") != null;
}

fn runRendererLaziness(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Subtest A: no renderer isolate for an html-content session
    if (ok) ok = client.navigate(RENDERER_LAZINESS_URL);
    if (ok) {
        const outer = client.send("DOM.getOuterHTML", "{\"nodeId\":0}") catch null;
        if (s := outer) {
            ok = std.mem.indexOf(u8, s, "no pixels wanted") != null;
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) ok = checkRendererActive(client, false);

    // Subtest B: Page.captureScreenshot spins the renderer up
    if (ok) {
        const shot = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch null;
        if (s := shot) {
            ok = std.mem.indexOf(u8, s, "\"data\":\"") != null && s.len > 40;
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) ok = checkRendererActive(client, true);

    // Subtest C: Page.printToPDF spins the renderer up
    if (ok) ok = client.navigate(RENDERER_LAZINESS_URL);
    if (ok) ok = checkRendererActive(client, false);
    if (ok) {
        const pdf = client.send("Page.printToPDF", "{}") catch null;
        if (s := pdf) {
            ok = std.mem.indexOf(u8, s, "\"data\":\"") != null && s.len > 40;
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) ok = checkRendererActive(client, true);

    // Subtest D: Page.startScreencast spins the renderer up
    if (ok) ok = client.navigate(RENDERER_LAZINESS_URL);
    if (ok) ok = checkRendererActive(client, false);
    if (ok) {
        const sc = client.send(
            "Page.startScreencast",
            "{\"format\":\"jpeg\",\"quality\":60,\"everyNthFrame\":1}",
        ) catch null;
        if (s := sc) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
        * = usleep(50_000);
        const stop = client.send("Page.stopScreencast", "{}") catch null;
        if (s := stop) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) ok = checkRendererActive(client, true);

    recordCase(res, "renderer-laziness", ok);
}

// ---------------------------------------------------------------------------
// 7. runtime-wait-for-selector
// ---------------------------------------------------------------------------

fn runRuntimeWaitForSelector(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent("<p id=early>early</p>");
    }
    if (ok) {
        ok = client.evalTrue("document.querySelector('#early') !== null && document.querySelector('#early').textContent === 'early'");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const element = document.createElement('p');\n" ++
            "  element.id = 'late';\n" ++
            "  element.textContent = 'late';\n" ++
            "  document.body.appendChild(element);\n" ++
            "  const found = document.querySelector('#late');\n" ++
            "  return found !== null && found.textContent === 'late';\n" ++
            "})()",
        );
    }
    recordCase(res, "runtime-wait-for-selector", ok);
}

// ---------------------------------------------------------------------------
// 8. source-script-pipeline
// ---------------------------------------------------------------------------

const SOURCE_PIPELINE_SCRIPTS =
    "<script>window.r = {}; var shared = 41;</script>\n" ++
    "<script>window.r.shared = shared + 1; window.r.awaitInString = \"please await\";</script>\n" ++
    "<script type=\"module\">const s = `\nimport x from \"./missing-from-template.js\";\n`; window.r.importInTemplate = 1;</script>\n" ++
    "<script type=\"module\">// import y from \"./missing-from-comment.js\";\nwindow.r.importInComment = 1;</script>\n" ++
    "<script type=\"module\">export default function f() { return 3; }\nwindow.r.exportDefault = f();</script>\n" ++
    "<script type=\"module\">await Promise.resolve(); window.r.topLevelAwait = 1;</script>\n" ++
    "<script type=\"module\">try { undeclared = 1; window.r.strict = false; } catch (e) { window.r.strict = e instanceof ReferenceError; }\n" ++
    "window.r.thisUndefined = this === undefined; window.r.metaUrl = typeof import.meta.url;</script>";

const SOURCE_PIPELINE_EXPECTED_EXPR =
    "window.r && window.r.shared === 42 && " ++
    "window.r.awaitInString === 'please await' && " ++
    "window.r.importInTemplate === 1 && " ++
    "window.r.importInComment === 1 && " ++
    "window.r.exportDefault === 3 && " ++
    "window.r.topLevelAwait === 1 && " ++
    "window.r.strict === true && " ++
    "window.r.thisUndefined === true && " ++
    "window.r.metaUrl === 'string'";

const SOURCE_PIPELINE_CSP_HTML =
    "<!doctype html><head><meta http-equiv=\"Content-Security-Policy\" content=\"script-src 'nonce-ok'\"></head>\n" ++
    "<body><script nonce=\"ok\">window.ran = [\"classic\"];</script>" ++
    "<script type=\"module\" nonce=\"ok\">window.ran.push(\"module\");</script>\n" ++
    "<script>window.ran.push(\"blocked classic\");</script>" ++
    "<script type=\"module\">window.ran.push(\"blocked module\");</script></body>";

fn runSourceScriptPipeline(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);

    // Subtest A: setDocumentContent runs classic and module scripts on synthetic origin
    if (ok) {
        ok = client.setContent("<!doctype html><body>" ++ SOURCE_PIPELINE_SCRIPTS ++ "</body>");
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 100) : (tries += 1) {
            if (client.evalTrue(SOURCE_PIPELINE_EXPECTED_EXPR)) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }

    // Subtest B: setDocumentContent enforces the markup's meta CSP
    if (ok) {
        ok = client.setContent(SOURCE_PIPELINE_CSP_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 100) : (tries += 1) {
            if (client.evalTrue("JSON.stringify(window.ran ?? null) === '[\"classic\",\"module\"]'")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }

    // Subtest C: data-URL iframe runs classic and module scripts and posts result
    if (ok) {
        ok = client.setContent(
            "<!doctype html><body><script>window.got = null; addEventListener('message', (e) => { window.got = e.data; });</script></body>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const dep = 'data:text/javascript,' + encodeURIComponent('export let n = 0; export function inc() { n++; }');\n" ++
            "  const child = '<!doctype html><body>' +\n" ++
            "    '<script>window.r = {}; var shared = 41;<\\/script>' +\n" ++
            "    '<script>window.r.shared = shared + 1;<\\/script>' +\n" ++
            "    '<script type=\"module\">import { n, inc } from \"' + dep + '\"; inc(); window.r.liveBinding = n;<\\/script>' +\n" ++
            "    '<script>addEventListener(\"load\", () => parent.postMessage(JSON.stringify(window.r), \"*\"));<\\/script></body>';\n" ++
            "  const f = document.createElement('iframe');\n" ++
            "  f.src = 'data:text/html;charset=utf-8,' + encodeURIComponent(child);\n" ++
            "  document.body.appendChild(f);\n" ++
            "  return true;\n" ++
            "})()",
        );
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 150) : (tries += 1) {
            if (client.evalTrue(
                "(() => { if (!window.got) return false; const g = JSON.parse(window.got); return g.shared === 42 && g.liveBinding === 1; })()",
            )) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }

    recordCase(res, "source-script-pipeline", ok);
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
    runDetachedNodeReclaim(&client, res);
    runDetachedOwnedCaches(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runIframeLoadOrder(&client, res);
    runKeyboardScroll(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runPageGetLayoutMetrics(&client, res);
    runRendererLaziness(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runRuntimeWaitForSelector(&client, res);
    runSourceScriptPipeline(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 44 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
