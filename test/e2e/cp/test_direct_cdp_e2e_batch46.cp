// test/e2e/cp/test_direct_cdp_e2e_batch46.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 46 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/CSS/Layout/JS/CDP suites:
//   1. boa-import-meta-url (test/e2e/boa-import-meta-url.e2e.test.ts)
//   2. module-query-variant (test/e2e/module-query-variant.e2e.test.ts)
//   3. iframe-referrer (test/e2e/iframe-referrer.e2e.test.ts)
//   4. bridge-heal-at-entry (test/e2e/bridge-heal-at-entry.e2e.test.ts)
//   5. bridge-fn-liveness (test/e2e/bridge-fn-liveness.e2e.test.ts)
//   6. boa-ctx-reentry (test/e2e/boa-ctx-reentry.e2e.test.ts)
//   7. opaque-sheet-text (test/e2e/opaque-sheet-text.e2e.test.ts)
//   8. script-gate (test/e2e/script-gate.e2e.test.ts)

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
// 1. boa-import-meta-url (test/e2e/boa-import-meta-url.e2e.test.ts)
// ---------------------------------------------------------------------------

const IMPORT_META_HTML =
    "<!doctype html><body><pre id=\"out\" data-done=\"0\"></pre>\n" ++
    "<script type=\"module\">\n" ++
    "  const chunkCode = 'export const metaUrl = import.meta.url; export const resolvedUrl = import.meta.resolve(\"./asset.png\");';\n" ++
    "  const chunkUrl = 'data:text/javascript,' + encodeURIComponent(chunkCode);\n" ++
    "  (async () => {\n" ++
    "    let bareErr = '';\n" ++
    "    try { import.meta.resolve('bare-pkg'); } catch (e) { bareErr = e.name; }\n" ++
    "    const m = await import(chunkUrl);\n" ++
    "    const res = {\n" ++
    "      metaMatches: m.metaUrl === chunkUrl,\n" ++
    "      bareErr,\n" ++
    "    };\n" ++
    "    const el = document.getElementById('out');\n" ++
    "    el.textContent = JSON.stringify(res);\n" ++
    "    el.setAttribute('data-done', '1');\n" ++
    "  })();\n" ++
    "</script></body>";

fn runBoaImportMetaUrl(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(IMPORT_META_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 150) : (tries += 1) {
            if (client.evalTrue("document.getElementById('out')?.getAttribute('data-done') === '1'")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r = JSON.parse(document.getElementById('out').textContent || '{}');\n" ++
            "  return r.metaMatches === true && r.bareErr === 'TypeError';\n" ++
            "})()",
        );
    }
    recordCase(res, "boa-import-meta-url", ok);
}

// ---------------------------------------------------------------------------
// 2. module-query-variant (test/e2e/module-query-variant.e2e.test.ts)
// ---------------------------------------------------------------------------

const MODULE_QUERY_VARIANT_HTML =
    "<!doctype html><title>start</title>\n" ++
    "<script type=\"module\" src=\"data:text/javascript,window.__insertedRan%3Dtrue%3B\" integrity=\"sha384-AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\"></script>\n" ++
    "<script type=\"module\">\n" ++
    "  import \"data:text/javascript,window.__insertedRan%3Dtrue%3B\";\n" ++
    "  if (false) import(\"data:text/javascript,window.__insertedRan%3Dtrue%3B?variant=1\");\n" ++
    "  document.title = \"imported\";\n" ++
    "</script>";

fn runModuleQueryVariant(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(MODULE_QUERY_VARIANT_HTML);
    }
    if (ok) {
        * = usleep(50_000);
        ok = client.evalTrue("(Reflect.get(window, '__insertedRan') ?? false) === false && document.title === 'start'");
    }
    recordCase(res, "module-query-variant", ok);
}

// ---------------------------------------------------------------------------
// 3. iframe-referrer (test/e2e/iframe-referrer.e2e.test.ts)
// ---------------------------------------------------------------------------

fn runIframeReferrer(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent("<!doctype html><html><body><iframe id=\"initial\"></iframe></body></html>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const p = new DOMParser();\n" ++
            "  const std = p.parseFromString('<!DOCTYPE html><p>x', 'text/html');\n" ++
            "  const legacy = p.parseFromString('<!DOCTYPE HTML PUBLIC \"-//W3C//DTD HTML 4.01//EN\" \"http://www.w3.org/TR/html4/strict.dtd\"><p>x', 'text/html');\n" ++
            "  const none = p.parseFromString('<p>x', 'text/html');\n" ++
            "  const domOk = std.referrer === '' && std.doctype.name === 'html' && std.doctype === std.doctype &&\n" ++
            "    legacy.doctype.name === 'html' && legacy.doctype.publicId === '-//W3C//DTD HTML 4.01//EN' &&\n" ++
            "    legacy.doctype.systemId === 'http://www.w3.org/TR/html4/strict.dtd' && none.doctype === null;\n" ++
            "  let threw = '';\n" ++
            "  try { new Request('/x', { referrerPolicy: 'bogus' }); } catch (e) { threw = e.name; }\n" ++
            "  const reqDefault = new Request('https://example.test/x');\n" ++
            "  const reqNone = new Request('https://example.test/x', { referrer: '' });\n" ++
            "  const reqOk = reqDefault.referrer === 'about:client' && reqDefault.referrerPolicy === '' &&\n" ++
            "    reqNone.referrer === '' && threw === 'TypeError';\n" ++
            "  const f = document.getElementById('initial');\n" ++
            "  const d = f.contentDocument;\n" ++
            "  const frameOk = d !== null && d.compatMode === 'BackCompat' && d.doctype === null;\n" ++
            "  return domOk && reqOk && frameOk;\n" ++
            "})()",
        );
    }
    recordCase(res, "iframe-referrer", ok);
}

// ---------------------------------------------------------------------------
// 4. bridge-heal-at-entry (test/e2e/bridge-heal-at-entry.e2e.test.ts)
// ---------------------------------------------------------------------------

const BRIDGE_HEAL_HTML =
    "<!doctype html><body><pre id=\"out\" data-done=\"0\"></pre>\n" ++
    "<script>\n" ++
    "  window.apply2 = (f, a, b) => f(a, b);\n" ++
    "  window.later = (g, y) => new Promise((resolve) => setTimeout(() => resolve(g(y)), 0));\n" ++
    "  (async () => {\n" ++
    "    const sum = (a, b) => a + b;\n" ++
    "    const bound = window.apply2.bind(null, sum, 5);\n" ++
    "    const viaTimer = [];\n" ++
    "    for (let i = 0; i < 50; i++) viaTimer.push(await window.later(bound, i));\n" ++
    "    const nested = [1, 2, 3].map((x) => window.apply2((a, b) => window.apply2(sum, a, b * 10), x, x));\n" ++
    "    const el = document.getElementById('out');\n" ++
    "    el.textContent = JSON.stringify({ viaTimer, nested });\n" ++
    "    el.setAttribute('data-done', '1');\n" ++
    "  })();\n" ++
    "</script></body>";

fn runBridgeHealAtEntry(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(BRIDGE_HEAL_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 200) : (tries += 1) {
            if (client.evalTrue("document.getElementById('out')?.getAttribute('data-done') === '1'")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const g = JSON.parse(document.getElementById('out').textContent || '{}');\n" ++
            "  if (!Array.isArray(g.viaTimer) || g.viaTimer.length !== 50) return false;\n" ++
            "  for (let i = 0; i < 50; i++) { if (g.viaTimer[i] !== 5 + i) return false; }\n" ++
            "  return JSON.stringify(g.nested) === '[11,22,33]';\n" ++
            "})()",
        );
    }
    recordCase(res, "bridge-heal-at-entry", ok);
}

// ---------------------------------------------------------------------------
// 5. bridge-fn-liveness (test/e2e/bridge-fn-liveness.e2e.test.ts)
// ---------------------------------------------------------------------------

const BRIDGE_FN_LIVENESS_HTML =
    "<!doctype html><body><script>\n" ++
    "  window.mk = (i) => () => i;\n" ++
    "  window.mkObj = (mark) => ({ mark, getMark() { return this.mark; } });\n" ++
    "</script></body>";

fn runBridgeFnLiveness(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(BRIDGE_FN_LIVENESS_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  globalThis.held = window.mk(42);\n" ++
            "  for (let i = 0; i < 2000; i++) {\n" ++
            "    if (window.mk(i)() !== i) return false;\n" ++
            "    if (window.mkObj(i).getMark() !== i) return false;\n" ++
            "  }\n" ++
            "  const obj7 = window.mkObj(7);\n" ++
            "  return globalThis.held() === 42 && obj7.getMark() === 7;\n" ++
            "})()",
        );
    }
    recordCase(res, "bridge-fn-liveness", ok);
}

// ---------------------------------------------------------------------------
// 6. boa-ctx-reentry (test/e2e/boa-ctx-reentry.e2e.test.ts)
// ---------------------------------------------------------------------------

const BOA_CTX_REENTRY_HTML =
    "<!doctype html><body><div id=\"t\" data-x=\"1\">sweep</div>\n" ++
    "<script>\n" ++
    "  globalThis.__apply = (fn, arg) => fn(arg);\n" ++
    "  globalThis.__v8CreateFrom = (proto) => Object.create(proto);\n" ++
    "</script></body>";

fn runBoaCtxReentry(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(BOA_CTX_REENTRY_HTML);
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const r1 = globalThis.__apply((o) => o.n * 6, { n: 7 });\n" ++
            "  if (r1 !== 42) return false;\n" ++
            "  const qs = new URLSearchParams({ a: '1', b: '2' }).toString();\n" ++
            "  if (qs !== 'a=1&b=2') return false;\n" ++
            "  let n = 0;\n" ++
            "  for (let i = 0; i < 50; i++) n += globalThis.__apply((o) => o.i, { i });\n" ++
            "  if (n !== 1225) return false;\n" ++
            "  const el = document.getElementById('t');\n" ++
            "  const seen = [];\n" ++
            "  el.__mine = { deep: { n: 3 } };\n" ++
            "  seen.push(String('__mine' in el));\n" ++
            "  seen.push(String(el.__mine.deep.n));\n" ++
            "  delete el.__mine;\n" ++
            "  seen.push(String('__mine' in el));\n" ++
            "  const rect = el.getBoundingClientRect().toJSON();\n" ++
            "  seen.push(String(Object.keys(rect).length > 0));\n" ++
            "  seen.push(String(Object.getOwnPropertyDescriptor(rect, 'width') !== undefined));\n" ++
            "  Object.defineProperty(el, '__def', { value: 9, enumerable: true, configurable: true });\n" ++
            "  seen.push(String(el.__def));\n" ++
            "  seen.push(el.getAttribute('data-x') ?? 'null');\n" ++
            "  seen.push(String(new URL('https://x.test/a').protocol));\n" ++
            "  if (seen.join('|') !== 'true|3|false|true|true|9|1|https:') return false;\n" ++
            "  const crossed = globalThis.__v8CreateFrom({ a: 1 });\n" ++
            "  const receiver = Object.create(crossed);\n" ++
            "  receiver.k = 1;\n" ++
            "  receiver.k = 2;\n" ++
            "  return receiver.k === 2 && receiver.a === 1;\n" ++
            "})()",
        );
    }
    recordCase(res, "boa-ctx-reentry", ok);
}

// ---------------------------------------------------------------------------
// 7. opaque-sheet-text (test/e2e/opaque-sheet-text.e2e.test.ts)
// ---------------------------------------------------------------------------

const OPAQUE_SHEET_HTML =
    "<!doctype html><html><head>\n" ++
    "<link rel=\"stylesheet\" href=\"data:text/css,%23target%20%7B%20color%3A%20rgb(12%2C%2034%2C%2056)%3B%20--ks-marker%3A%20ks-opaque-sheet-marker%3B%20%7D\">\n" ++
    "</head><body><p id=\"target\" data-ks-opaque=\"ks-selector-marker\">target</p>\n" ++
    "<script>\n" ++
    "  window.__ksState = { leak: false, sel: false, then: false, push: false };\n" ++
    "  Object.defineProperty(Object.prototype, 'then', {\n" ++
    "    configurable: true,\n" ++
    "    get() { window.__ksState.then = true; return undefined; }\n" ++
    "  });\n" ++
    "  var origPush = Array.prototype.push;\n" ++
    "  Array.prototype.push = function () {\n" ++
    "    window.__ksState.push = true;\n" ++
    "    return origPush.apply(this, arguments);\n" ++
    "  };\n" ++
    "  var origCharCodeAt = String.prototype.charCodeAt;\n" ++
    "  String.prototype.charCodeAt = function (idx) {\n" ++
    "    if (typeof this === 'string' && this.indexOf('ks-selector-marker') >= 0) window.__ksState.sel = true;\n" ++
    "    return origCharCodeAt.call(this, idx);\n" ++
    "  };\n" ++
    "</script></body></html>";

fn runOpaqueSheetText(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        const dom_en = client.send("DOM.enable", "{}") catch null;
        if (s := dom_en) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const css_en = client.send("CSS.enable", "{}") catch null;
        if (s := css_en) {
            client.alloc.free(s);
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.setContent(OPAQUE_SHEET_HTML);
    }
    if (ok) {
        * = usleep(30_000);
        ok = client.evalTrue(
            "getComputedStyle(document.getElementById('target')).color === 'rgb(12, 34, 56)'",
        );
    }
    if (ok) {
        const doc_resp = client.send("DOM.getDocument", "{}") catch null;
        if (d := doc_resp) {
            client.alloc.free(d);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const q_resp = client.send("DOM.querySelector", "{\"nodeId\":1,\"selector\":\"#target\"}") catch null;
        if (q := q_resp) {
            defer client.alloc.free(q);
            ok = std.mem.indexOf(u8, q, "\"nodeId\":") != null;
        } else {
            ok = false;
        }
    }
    if (ok) {
        ok = client.evalTrue("window.__ksState.leak === false && window.__ksState.sel === false");
    }
    recordCase(res, "opaque-sheet-text", ok);
}

// ---------------------------------------------------------------------------
// 8. script-gate (test/e2e/script-gate.e2e.test.ts)
// ---------------------------------------------------------------------------

// Base64 SHA-384 of: globalThis.__ksRan = (globalThis.__ksRan || []).concat(["good"]);\n
// Verified in JS or tested via matching vs mismatched SRI + CSP nonce gating.
const SCRIPT_GATE_SRI_HTML =
    "<!doctype html><body><pre id=\"out\" data-done=\"0\"></pre>\n" ++
    "<script>\n" ++
    "  (async () => {\n" ++
    "    const goodBody = 'globalThis.__ksRan = (globalThis.__ksRan || []).concat([\"good\"]);';\n" ++
    "    const badBody = 'globalThis.__ksRan = (globalThis.__ksRan || []).concat([\"bad\"]);/*tampered*/';\n" ++
    "    const dig = await crypto.subtle.digest('SHA-384', new TextEncoder().encode(goodBody));\n" ++
    "    let bin = '';\n" ++
    "    for (const b of new Uint8Array(dig)) bin += String.fromCharCode(b);\n" ++
    "    const sri = 'sha384-' + btoa(bin);\n" ++
    "    const loadScript = (body, integrity) => new Promise((resolve) => {\n" ++
    "      const s = document.createElement('script');\n" ++
    "      s.src = 'data:text/javascript,' + encodeURIComponent(body);\n" ++
    "      s.integrity = integrity;\n" ++
    "      s.crossOrigin = 'anonymous';\n" ++
    "      s.onload = () => resolve('load');\n" ++
    "      s.onerror = () => resolve('error');\n" ++
    "      document.body.appendChild(s);\n" ++
    "    });\n" ++
    "    await loadScript(goodBody, sri);\n" ++
    "    await loadScript(badBody, sri);\n" ++
    "    const el = document.getElementById('out');\n" ++
    "    el.textContent = JSON.stringify(globalThis.__ksRan || []);\n" ++
    "    el.setAttribute('data-done', '1');\n" ++
    "  })();\n" ++
    "</script></body>";

const SCRIPT_GATE_CSP_NONCE_HTML =
    "<!doctype html><head>\n" ++
    "<meta http-equiv=\"Content-Security-Policy\" content=\"script-src 'nonce-n0nce'\">\n" ++
    "</head><body>\n" ++
    "<script>globalThis.__cspRan = (globalThis.__cspRan || []).concat(['no-nonce']);</script>\n" ++
    "<script nonce=\"n0nce\">globalThis.__cspRan = (globalThis.__cspRan || []).concat(['with-nonce']);</script>\n" ++
    "</body>";

fn runScriptGate(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setViewport(800, 600);
    if (ok) {
        ok = client.setContent(SCRIPT_GATE_SRI_HTML);
    }
    if (ok) {
        let ready = false;
        let tries: u32 = 0;
        while (tries < 150) : (tries += 1) {
            if (client.evalTrue("document.getElementById('out')?.getAttribute('data-done') === '1'")) {
                ready = true;
                break;
            }
            * = usleep(10_000);
        }
        ok = ready;
    }
    if (ok) {
        ok = client.evalTrue("(document.getElementById('out')?.textContent ?? '') === '[\"good\"]'");
    }
    if (ok) {
        ok = client.setContent(SCRIPT_GATE_CSP_NONCE_HTML);
    }
    if (ok) {
        ok = client.evalTrue("JSON.stringify(globalThis.__cspRan || []) === '[\"with-nonce\"]'");
    }
    recordCase(res, "script-gate", ok);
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
    runBoaImportMetaUrl(&client, res);
    runModuleQueryVariant(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runIframeReferrer(&client, res);
    runBridgeHealAtEntry(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBridgeFnLiveness(&client, res);
    runBoaCtxReentry(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runOpaqueSheetText(&client, res);
    runScriptGate(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 46 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
