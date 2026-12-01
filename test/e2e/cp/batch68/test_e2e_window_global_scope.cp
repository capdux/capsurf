import { CdpClient, checkCase, shouldRunCase, sleepMs } from "./batch68_helpers";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_window_global_scope] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "assigning-an-unforgeable-window-property-no-ops-instead-of-throwing")) {
        const html =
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
            "</script>";
        const nav_ok = client.gotoDataHtmlDomContentLoaded(html, 15000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const r = globalThis.__r;" ++
            "  if (!r) return false;" ++
            "  return r.sloppy === 'no-op' && r.sloppyWindow === 'no-op'" ++
            "    && r.documentIntact === true && r.windowIntact === true" ++
            "    && r.strict === 'TypeError';" ++
            "})()",
        );
        checkCase(
            "e2e_window_global_scope",
            *passed,
            *failed,
            "assigning-an-unforgeable-window-property-no-ops-instead-of-throwing",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "an-accessor-defined-on-window-is-readable-as-a-bare-global")) {
        const html =
            "<script>" ++
            "  window.__r = {};" ++
            "  var backing = { n: 1 };" ++
            "  Object.defineProperty(window, 'liveHandle', {" ++
            "    configurable: true," ++
            "    get: function () { return backing; }," ++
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
            "</script>";
        const nav_ok = client.gotoDataHtmlDomContentLoaded(html, 15000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const r = globalThis.__r;" ++
            "  if (!r) return false;" ++
            "  return r.viaWindow === 1 && r.bare === 1 && r.bareAfterSwap === 2" ++
            "    && r.afterAssign === 2 && r.strictAssign === 'TypeError'" ++
            "    && r.bareFromNextScript === 2;" ++
            "})()",
        );
        checkCase(
            "e2e_window_global_scope",
            *passed,
            *failed,
            "an-accessor-defined-on-window-is-readable-as-a-bare-global",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "install-window-publishes-both-accessors-and-values-to-bare-scope")) {
        const html =
            "<script>" ++
            "  var lib = {" ++
            "    document: document," ++
            "    window: window," ++
            "    Path: function Path() {}," ++
            "    settings: { applyMatrix: true }," ++
            "  };" ++
            "  Object.defineProperty(lib, 'view', {" ++
            "    enumerable: true," ++
            "    get: function () { return { pixelRatio: 2 }; }," ++
            "  });" ++
            "  function install(scope) {" ++
            "    ['view'].forEach(function (key) {" ++
            "      Object.defineProperty(scope, key, {" ++
            "        configurable: true," ++
            "        get: function () { return lib[key]; }," ++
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
            "</script>";
        const nav_ok = client.gotoDataHtmlDomContentLoaded(html, 15000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const r = globalThis.__r;" ++
            "  if (!r) return false;" ++
            "  return r.install === 'ok' && r.bareView === 2 && r.barePath === 'function'" ++
            "    && r.bareSettings === true && r.documentIntact === true;" ++
            "})()",
        );
        checkCase(
            "e2e_window_global_scope",
            *passed,
            *failed,
            "install-window-publishes-both-accessors-and-values-to-bare-scope",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "engine-synthesized-events-survive-a-page-overwriting-window-Event")) {
        const html =
            "<script>" ++
            "  window.__r = { fired: [] };" ++
            "  document.addEventListener('DOMContentLoaded', function () { __r.fired.push('DOMContentLoaded'); });" ++
            "  window.addEventListener('load', function () { __r.fired.push('load'); });" ++
            "  function LibEvent(type) { this.type = type; }" ++
            "  window.Event = LibEvent;" ++
            "  __r.globalEventIsLibs = Event === LibEvent;" ++
            "</script>";
        const nav_ok = client.gotoDataHtml(html, 15000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const r = globalThis.__r;" ++
            "  if (!r) return false;" ++
            "  return JSON.stringify(r.fired) === JSON.stringify(['DOMContentLoaded', 'load'])" ++
            "    && r.globalEventIsLibs === true;" ++
            "})()",
        );
        checkCase(
            "e2e_window_global_scope",
            *passed,
            *failed,
            "engine-synthesized-events-survive-a-page-overwriting-window-Event",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "CDP-input-and-history-survive-a-page-overwriting-the-event-globals")) {
        const html =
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
            "</script>";
        const nav_ok = client.gotoDataHtml(html, 15000);
        const click_ok = nav_ok && client.clickSelector("#t");
        const type_ok = click_ok && client.typeText("hi");
        let hist_ok = false;
        if (type_ok) {
            const hres = client.evaluate("history.pushState({ a: 1 }, '', location.href + '#one'); history.back();") catch "";
            if (hres.len > 0) {
                hist_ok = std.mem.indexOf(u8, hres, "\"error\"") == null;
                alloc.free(hres);
            }
            sleepMs(300);
        }
        const ok = hist_ok && client.evalTrue(
            "(() => {" ++
            "  const out = globalThis.__r;" ++
            "  const el = document.getElementById('t');" ++
            "  if (!out || !el) return false;" ++
            "  return out.hijacked === true && out.seen.indexOf('click') !== -1" ++
            "    && out.seen.indexOf('input') !== -1 && el.value === 'hi';" ++
            "})()",
        );
        checkCase(
            "e2e_window_global_scope",
            *passed,
            *failed,
            "CDP-input-and-history-survive-a-page-overwriting-the-event-globals",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a-write-to-a-shim-owned-window-getter-still-lands")) {
        const html =
            "<script>" ++
            "  window.__r = {};" ++
            "  var real = window.fetch;" ++
            "  var calls = 0;" ++
            "  window.fetch = function (input, init) { calls++; return real(input, init); };" ++
            "  __r.replaced = window.fetch !== real;" ++
            "  __r.bareReplaced = fetch !== real;" ++
            "  fetch('data:text/plain,ok');" ++
            "  __r.calls = calls;" ++
            "</script>";
        const nav_ok = client.gotoDataHtmlDomContentLoaded(html, 15000);
        const ok = nav_ok && client.evalTrue(
            "(() => {" ++
            "  const r = globalThis.__r;" ++
            "  if (!r) return false;" ++
            "  return r.replaced === true && r.bareReplaced === true && r.calls === 1;" ++
            "})()",
        );
        checkCase(
            "e2e_window_global_scope",
            *passed,
            *failed,
            "a-write-to-a-shim-owned-window-getter-still-lands",
            ok,
        );
    }

    std.debug.print("[e2e_window_global_scope] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
