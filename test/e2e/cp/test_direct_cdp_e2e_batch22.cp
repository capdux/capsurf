// test/e2e/cp/test_direct_cdp_e2e_batch22.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 22 (4-thread concurrent, 32MB stack)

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

fn waitForTrue(client: *DirectCdpClient, expr: []const u8, max_iters: usize): bool {
    let i: usize = 0;
    while (i < max_iters) : (i += 1) {
        if (client.evalTrue(expr)) return true;
        * = usleep(10_000);
    }
    return false;
}

fn verifyNavigateReply(alloc: std.mem.Allocator, raw: []const u8): bool {
    const parsed = std.json.parseFromSlice(std.json.Value, alloc, raw, .{}) catch return false;
    defer parsed.deinit();
    if (parsed.value != .object) return false;
    const obj = parsed.value.object;
    if (obj.count() != 3) return false;
    const frame_id = obj.get("frameId") orelse return false;
    const loader_id = obj.get("loaderId") orelse return false;
    const is_download = obj.get("isDownload") orelse return false;
    if (frame_id != .string) return false;
    if (loader_id != .string) return false;
    if (is_download != .bool || is_download.bool != false) return false;
    return true;
}

// 1. media-text-tracks
fn runMediaTextTracks(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>media-texttracks</title><body>" ++
        "<video id=\"v\"><track id=\"t\" kind=\"captions\" srclang=\"en\" label=\"English\" default></video>" ++
        "<video id=\"bare\"></video>" ++
        "</body>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const v = document.getElementById('v');" ++
            "const list = v.textTracks;" ++
            "const t = list[0];" ++
            "const bare = document.getElementById('bare').textTracks.length;" ++
            "return list.length === 1 && " ++
            "  t && t.kind === 'captions' && t.label === 'English' && " ++
            "  t.language === 'en' && t.mode === 'showing' && bare === 0;" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const v = document.getElementById('v');" ++
            "const el = document.getElementById('t');" ++
            "const track = v.textTracks[0];" ++
            "track.mode = 'hidden';" ++
            "return el.track.mode === 'hidden' && el.track === v.textTracks[0];" ++
            "})()",
        );
    }
    recordCase(res, "media-text-tracks", ok);
}

// 2. message-channel-task-queue
fn runMessageChannelTaskQueue(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<p>ports</p><script>" ++
        "  const seen = [];" ++
        "  for (let i = 0; i < 10; i++) setTimeout(() => seen.push('t'), 0);" ++
        "  const c = new MessageChannel();" ++
        "  c.port1.onmessage = () => {" ++
        "    seen.push('m');" ++
        "    void Promise.resolve().then(() => seen.push('micro'));" ++
        "  };" ++
        "  c.port2.postMessage(0);" ++
        "  setTimeout(() => { globalThis.__order = seen.join(''); }, 50);" ++
        "</script>",
    );
    if (ok) {
        ok = waitForTrue(client, "typeof globalThis.__order === 'string'", 500);
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const order = globalThis.__order;" ++
            "return typeof order === 'string' && " ++
            "  order.indexOf('m') >= 0 && " ++
            "  order.lastIndexOf('t') >= 0 && " ++
            "  order.indexOf('m') < order.lastIndexOf('t') && " ++
            "  order.includes('mmicro');" ++
            "})()",
        );
    }
    recordCase(res, "message-channel-task-queue", ok);
}

// 3. named-global-live
fn runNamedGlobalLive(client: *DirectCdpClient, res: *SuiteResult) {
    const page =
        "<main><p id=\"namedBox\">one</p><p id=\"namedBox\">duplicate</p></main><script>" ++
        "  globalThis.readNamedBox = () => typeof namedBox === 'undefined' ? null : namedBox.textContent;" ++
        "</script>";

    // 3a: bare named globals follow removal, duplicate IDs, and replacement
    let ok = client.setContent(page);
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const read = Reflect.get(globalThis, 'readNamedBox');" ++
            "if (typeof read !== 'function') return false;" ++
            "const out = [read()];" ++
            "document.getElementById('namedBox')?.remove();" ++
            "out.push(read());" ++
            "document.getElementById('namedBox')?.remove();" ++
            "out.push(read());" ++
            "const next = document.createElement('p');" ++
            "next.id = 'namedBox';" ++
            "next.textContent = 'two';" ++
            "document.body.appendChild(next);" ++
            "out.push(read());" ++
            "next.id = 'renamedBox';" ++
            "out.push(read());" ++
            "return JSON.stringify(out) === JSON.stringify(['one', 'duplicate', null, 'two', null]);" ++
            "})()",
        );
    }

    // 3b: iframe IDs resolve to elements and frame names resolve to windows
    if (ok) {
        ok = client.setContent(
            "<iframe id=\"frameById\" name=\"frameByName\"></iframe><script>" ++
            "  globalThis.readFrameGlobals = () => {" ++
            "    const frame = document.getElementById('frameById');" ++
            "    return {" ++
            "      bareIdIsElement: frameById === frame," ++
            "      windowIdIsElement: window.frameById === frame," ++
            "      nameIsWindow: window.frameByName === frame.contentWindow," ++
            "      indexIsWindow: window[0] === frame.contentWindow" ++
            "    };" ++
            "  };" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(function(){" ++
                "const read = Reflect.get(globalThis, 'readFrameGlobals');" ++
                "if (typeof read !== 'function') return false;" ++
                "const r = read();" ++
                "return r.bareIdIsElement === true && r.windowIdIsElement === true && " ++
                "  r.nameIsWindow === true && r.indexIsWindow === true;" ++
                "})()",
            );
        }
    }

    // 3c: a page assignment to a named global survives later ID changes
    if (ok) {
        ok = client.setContent(
            "<p id=\"assignedBox\">one</p><script>" ++
            "  assignedBox = 7;" ++
            "  const node = document.getElementById('assignedBox');" ++
            "  node.id = 'renamedAssignedBox';" ++
            "  node.id = 'assignedBox';" ++
            "  globalThis.assignedResult = [assignedBox, globalThis.assignedBox];" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "JSON.stringify(Reflect.get(globalThis, 'assignedResult')) === '[7,7]'",
            );
        }
    }

    // 3d: a cloned duplicate keeps its bare global when the original is renamed
    if (ok) {
        ok = client.setContent(
            "<p id=\"clonedBox\">one</p><script>" ++
            "  globalThis.readClone = () => typeof clonedBox === 'undefined' ? null : clonedBox.textContent;" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(function(){" ++
                "const read = Reflect.get(globalThis, 'readClone');" ++
                "const first = document.getElementById('clonedBox');" ++
                "if (typeof read !== 'function' || !first) return false;" ++
                "const clone = first.cloneNode(true);" ++
                "clone.textContent = 'clone';" ++
                "document.body.appendChild(clone);" ++
                "first.id = 'renamedClone';" ++
                "return read() === 'clone';" ++
                "})()",
            );
        }
    }

    // 3e: fragment IDs resolve after insertion without calling page selectors
    if (ok) {
        ok = client.setContent(
            "<main></main><script>" ++
            "  globalThis.readFragmentBox = () => typeof fragmentBox === 'undefined' ? null : fragmentBox.textContent;" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(function(){" ++
                "const read = Reflect.get(globalThis, 'readFragmentBox');" ++
                "if (typeof read !== 'function') return false;" ++
                "const query = Element.prototype.querySelectorAll;" ++
                "const seen = [read()];" ++
                "let fragment;" ++
                "try {" ++
                "  Element.prototype.querySelectorAll = () => { throw new Error('page selector called'); };" ++
                "  const range = document.createRange();" ++
                "  range.selectNodeContents(document.body);" ++
                "  fragment = range.createContextualFragment('<p id=\"fragmentBox\">fragment</p><p id=\"document\">reserved</p>');" ++
                "} finally {" ++
                "  Element.prototype.querySelectorAll = query;" ++
                "}" ++
                "seen.push(read());" ++
                "document.body.appendChild(fragment);" ++
                "seen.push(read());" ++
                "return JSON.stringify({ seen: seen, reserved: window.document === document }) === " ++
                "  JSON.stringify({ seen: [null, null, 'fragment'], reserved: true });" ++
                "})()",
            );
        }
    }

    // 3f: page-defined globals are not deleted when their former node ID changes
    if (ok) {
        ok = client.setContent(
            page ++
            "<script>" ++
            "  Object.defineProperty(globalThis, 'namedBox', { value: 7, writable: true, configurable: true });" ++
            "  for (const node of document.querySelectorAll('[id=\"namedBox\"]')) node.id = 'renamedBox';" ++
            "  globalThis.definedResult = [namedBox, globalThis.namedBox];" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "JSON.stringify(Reflect.get(globalThis, 'definedResult')) === '[7,7]'",
            );
        }
    }

    // 3g: detached-only IDs do not create named globals
    if (ok) {
        ok = client.setContent(
            "<script>" ++
            "  const probe = ([name, read]) => {" ++
            "    let bare = 'resolved';" ++
            "    try { read(); } catch (error) { bare = error instanceof ReferenceError ? 'ReferenceError' : String(error); }" ++
            "    return { inWindow: name in window, inGlobal: name in globalThis, bare };" ++
            "  };" ++
            "  const host = document.createElement('div');" ++
            "  host.innerHTML = '<p id=\"detachedHtml\"></p>';" ++
            "  const template = document.createElement('template');" ++
            "  template.innerHTML = '<p id=\"templateOnly\"></p>';" ++
            "  const range = document.createRange();" ++
            "  range.selectNodeContents(document.body);" ++
            "  range.createContextualFragment('<p id=\"fragmentOnly\"></p>');" ++
            "  const created = document.createElement('p');" ++
            "  created.id = 'createdOnly';" ++
            "  const namespaced = document.createElement('p');" ++
            "  namespaced.setAttributeNS(null, 'id', 'namespacedOnly');" ++
            "  globalThis.detachedResult = [" ++
            "    ['detachedHtml', () => detachedHtml]," ++
            "    ['templateOnly', () => templateOnly]," ++
            "    ['fragmentOnly', () => fragmentOnly]," ++
            "    ['createdOnly', () => createdOnly]," ++
            "    ['namespacedOnly', () => namespacedOnly]" ++
            "  ].map(probe);" ++
            "</script>",
        );
        if (ok) {
            ok = client.evalTrue(
                "(function(){" ++
                "const absent = { inWindow: false, inGlobal: false, bare: 'ReferenceError' };" ++
                "return JSON.stringify(Reflect.get(globalThis, 'detachedResult')) === JSON.stringify(Array(5).fill(absent));" ++
                "})()",
            );
        }
    }

    recordCase(res, "named-global-live", ok);
}

// 4. native-function-shape
fn runNativeFunctionShape(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>t</title><script>" ++
        "  var F = Function.prototype.toString;" ++
        "  function pageFn(a) { return a + 1; }" ++
        "  var d = Object.getOwnPropertyDescriptor(Node.prototype, 'firstChild');" ++
        "  document.title = JSON.stringify({" ++
        "    timeout: F.call(setTimeout)," ++
        "    timeoutName: setTimeout.name," ++
        "    rafViaWindow: F.call(window.requestAnimationFrame)," ++
        "    createElement: F.call(document.createElement)," ++
        "    getter: F.call(d.get)," ++
        "    fn: [Function.name, F.call(Function)]," ++
        "    toStringItself: F.call(F)," ++
        "    page: F.call(pageFn)," ++
        "    pageArrow: String(() => 1)" ++
        "  });" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const got = JSON.parse(document.title);" ++
            "const exp = {" ++
            "  timeout: 'function setTimeout() { [native code] }'," ++
            "  timeoutName: 'setTimeout'," ++
            "  rafViaWindow: 'function requestAnimationFrame() { [native code] }'," ++
            "  createElement: 'function createElement() { [native code] }'," ++
            "  getter: 'function get firstChild() { [native code] }'," ++
            "  fn: ['Function', 'function Function() { [native code] }']," ++
            "  toStringItself: 'function toString() { [native code] }'," ++
            "  page: 'function pageFn(a) { return a + 1; }'," ++
            "  pageArrow: '() => 1'" ++
            "};" ++
            "return JSON.stringify(got) === JSON.stringify(exp);" ++
            "})()",
        );
    }
    recordCase(res, "native-function-shape", ok);
}

// 5. navigate-reply-shape
fn runNavigateReplyShape(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = true;
    const loaded = client.send("Page.navigate", "{\"url\":\"data:text/html,<p>loaded</p>\"}") catch {
        ok = false;
        recordCase(res, "navigate-reply-shape", ok);
        return;
    };
    defer client.alloc.free(loaded);
    if (!verifyNavigateReply(client.alloc, loaded)) {
        ok = false;
    }

    if (ok) {
        const blank = client.send("Page.navigate", "{\"url\":\"about:blank\"}") catch {
            ok = false;
            recordCase(res, "navigate-reply-shape", ok);
            return;
        };
        defer client.alloc.free(blank);
        if (!verifyNavigateReply(client.alloc, blank)) {
            ok = false;
        }
    }

    recordCase(res, "navigate-reply-shape", ok);
}

// 6. script-element-idl
fn runScriptElementIdl(client: *DirectCdpClient, res: *SuiteResult) {
    // 6a: script inserted through a consent-style createElement wrapper still loads
    let ok = client.setContent(
        "<!doctype html><html><head></head><body><script>" ++
        "  var w = document.createElement('script');" ++
        "  w.textContent = " ++
        "    \"var own = {\" +" ++
        "    \"  src: Object.getOwnPropertyDescriptor(HTMLScriptElement.prototype, 'src'),\" +" ++
        "    \"  type: Object.getOwnPropertyDescriptor(HTMLScriptElement.prototype, 'type')\" +" ++
        "    \"};\" +" ++
        "    \"var create = document.createElement;\" +" ++
        "    \"document.createElement = function (tag) {\" +" ++
        "    \"  var el = create.apply(document, arguments);\" +" ++
        "    \"  if (String(tag).toLowerCase() !== 'script') return el;\" +" ++
        "    \"  Object.defineProperties(el, {\" +" ++
        "    \"    src: { get: function () { return own.src.get.call(this); }, set: function (v) { own.src.set.call(this, v); } },\" +" ++
        "    \"    type: { get: function () { return own.type.get.call(this); }, set: function (v) { own.type.set.call(this, v); } }\" +" ++
        "    \"  });\" +" ++
        "    \"  el.setAttribute = function (name, value) {\" +" ++
        "    \"    if (name === 'type') own.type.set.call(el, value);\" +" ++
        "    \"    else if (name === 'src') own.src.set.call(el, value);\" +" ++
        "    \"    else HTMLScriptElement.prototype.setAttribute.call(el, name, value);\" +" ++
        "    \"  };\" +" ++
        "    \"  return el;\" +" ++
        "    \"};\" +" ++
        "    \"var s = document.createElement('script');\" +" ++
        "    \"s.type = 'text/javascript';\" +" ++
        "    \"s.src = 'data:application/javascript,window.__ksRan=(window.__ksRan||[]).concat([\\\"wrapped\\\"]);';\" +" ++
        "    \"s.onload = function () { window.__outcome = 'load:' + (window.__ksRan || []).join(); };\" +" ++
        "    \"s.onerror = function () { window.__outcome = 'error'; };\" +" ++
        "    \"document.head.appendChild(s);\";" ++
        "  document.head.appendChild(w);" ++
        "</script></body></html>",
    );
    if (ok) {
        ok = waitForTrue(client, "typeof globalThis.__outcome === 'string'", 500);
    }
    if (ok) {
        ok = client.evalTrue("globalThis.__outcome === 'load:wrapped'");
    }

    // 6b: src, type and async are own accessors, and async follows force async
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><head></head><body>" ++
            "<script id=\"p\"></script>" ++
            "<script id=\"pa\" async src=\"data:application/javascript,window.__ksRan=(window.__ksRan||[]).concat(['pa']);\"></script>" ++
            "<script>" ++
            "  var own = function (proto, name) {" ++
            "    var d = Object.getOwnPropertyDescriptor(proto, name);" ++
            "    return !!(d && d.get && d.set);" ++
            "  };" ++
            "  var created = document.createElement('script');" ++
            "  var cleared = document.createElement('script');" ++
            "  cleared.async = false;" ++
            "  var added = document.createElement('script');" ++
            "  added.setAttribute('async', '');" ++
            "  added.removeAttribute('async');" ++
            "  window.__result = {" ++
            "    own: [" ++
            "      own(HTMLScriptElement.prototype, 'src')," ++
            "      own(HTMLScriptElement.prototype, 'type')," ++
            "      own(HTMLScriptElement.prototype, 'async')," ++
            "      own(HTMLImageElement.prototype, 'src')," ++
            "      own(HTMLIFrameElement.prototype, 'src')" ++
            "    ]," ++
            "    async: [" ++
            "      document.getElementById('p').async," ++
            "      document.getElementById('pa').async," ++
            "      created.async," ++
            "      cleared.async," ++
            "      cleared.hasAttribute('async')," ++
            "      added.async" ++
            "    ]" ++
            "  };" ++
            "</script></body></html>",
        );
        if (ok) {
            ok = client.evalTrue(
                "JSON.stringify(globalThis.__result) === " ++
                "JSON.stringify({ own: [true, true, true, true, true], async: [false, true, true, false, false, false] })",
            );
        }
    }

    // 6c: a reflected boolean ignores a page override of getAttribute
    if (ok) {
        ok = client.setContent("<!doctype html><html><body></body></html>");
        if (ok) {
            ok = client.evalTrue(
                "(function(){" ++
                "const el = document.createElement('div');" ++
                "el.setAttribute('hidden', '');" ++
                "el.getAttribute = () => null;" ++
                "return el.hidden === true;" ++
                "})()",
            );
        }
    }

    recordCase(res, "script-element-idl", ok);
}

// 7. script-nomodule
fn runScriptNomodule(client: *DirectCdpClient, res: *SuiteResult) {
    // 7a: nomodule classic scripts are skipped; modules ignore the attribute
    let ok = client.setContent(
        "<!doctype html><html><head></head><body>" ++
        "<script>window.__ev = [];" ++
        "  window.__mark = function (tag) { window.__ksRan = (window.__ksRan || []).concat([tag]); };</script>" ++
        "<script nomodule>__mark('parser-inline-nomodule');</script>" ++
        "<script nomodule src=\"data:application/javascript,__mark('parser-external-nomodule')\" onload=\"__ev.push('load:parser')\" onerror=\"__ev.push('error:parser')\"></script>" ++
        "<script type=\"module\" nomodule>__mark('parser-module-nomodule');</script>" ++
        "<script>" ++
        "  var legacy = document.createElement('script');" ++
        "  legacy.src = \"data:application/javascript,__mark('inserted-nomodule')\";" ++
        "  legacy.setAttribute('nomodule', '');" ++
        "  legacy.onload = function () { __ev.push('load:inserted-nomodule'); };" ++
        "  legacy.onerror = function () { __ev.push('error:inserted-nomodule'); };" ++
        "  document.head.appendChild(legacy);" ++
        "  var modern = document.createElement('script');" ++
        "  modern.type = 'module';" ++
        "  modern.src = \"data:application/javascript,__mark('inserted-module')\";" ++
        "  modern.onload = function () { __ev.push('load:inserted-module'); };" ++
        "  document.head.appendChild(modern);" ++
        "</script></body></html>",
    );
    if (ok) {
        ok = waitForTrue(client, "(globalThis.__ev || []).includes('load:inserted-module')", 500);
    }
    if (ok) {
        * = usleep(500_000);
        ok = client.evalTrue(
            "(function(){" ++
            "const ran = (globalThis.__ksRan || []).slice().sort();" ++
            "const events = globalThis.__ev;" ++
            "return JSON.stringify({ ran: ran, events: events }) === " ++
            "  JSON.stringify({ ran: ['inserted-module', 'parser-module-nomodule'], events: ['load:inserted-module'] });" ++
            "})()",
        );
    }

    // 7b: an empty nomodule script can still run later
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><head></head><body><script>" ++
            "  var s = document.createElement('script');" ++
            "  s.setAttribute('nomodule', '');" ++
            "  document.head.appendChild(s);" ++
            "  s.remove();" ++
            "  s.removeAttribute('nomodule');" ++
            "  s.src = \"data:application/javascript,window.__ksRan=(window.__ksRan||[]).concat(['empty-reuse'])\";" ++
            "  document.head.appendChild(s);" ++
            "</script></body></html>",
        );
        if (ok) {
            ok = waitForTrue(client, "(globalThis.__ksRan || []).includes('empty-reuse')", 500);
        }
    }

    recordCase(res, "script-nomodule", ok);
}

// 8. navigator-user-agent-data
fn runNavigatorUserAgentData(client: *DirectCdpClient, res: *SuiteResult) {
    // 8a: the engine's own default UA has no userAgentData (run before any UA override)
    let ok = client.setContent("<p>ua</p>");
    if (ok) {
        ok = client.evalTrue(
            "(async function(){" ++
            "if (navigator.userAgent.includes('Chrome/')) return false;" ++
            "const data = Reflect.get(navigator, 'userAgentData');" ++
            "return typeof data !== 'object' || data === null;" ++
            "})()",
        );
    }

    // 8b: a Chrome UA override gets matching userAgentData
    if (ok) {
        const chrome_ua = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/151.0.7000.12 Safari/537.36";
        const ua_res = client.send(
            "Emulation.setUserAgentOverride",
            "{\"userAgent\":\"Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/151.0.7000.12 Safari/537.36\"}",
        ) catch {
            ok = false;
            recordCase(res, "navigator-user-agent-data", ok);
            return;
        };
        client.alloc.free(ua_res);

        ok = client.setContent("<p>ua</p>");
        if (ok) {
            ok = client.evalTrue(
                "(async function(){" ++
                "if (navigator.userAgent !== '" ++ chrome_ua ++ "') return false;" ++
                "const data = Reflect.get(navigator, 'userAgentData');" ++
                "if (typeof data !== 'object' || data === null) return false;" ++
                "const getHigh = Reflect.get(data, 'getHighEntropyValues');" ++
                "const high = typeof getHigh === 'function' ? await Reflect.apply(getHigh, data, [['uaFullVersion', 'architecture']]) : null;" ++
                "const brands = Reflect.get(data, 'brands');" ++
                "const hasChromium = Array.isArray(brands) && brands.some((b) => b && b.brand === 'Chromium' && b.version === '151');" ++
                "return Reflect.get(data, 'mobile') === false && " ++
                "  Reflect.get(data, 'platform') === 'Linux' && " ++
                "  hasChromium && " ++
                "  high !== null && high.uaFullVersion === '151.0.7000.12' && high.architecture === 'x86';" ++
                "})()",
            );
        }
    }

    // 8c: a non-Chromium UA has no userAgentData
    if (ok) {
        const ff_res = client.send(
            "Emulation.setUserAgentOverride",
            "{\"userAgent\":\"Mozilla/5.0 (X11; Linux x86_64; rv:140.0) Gecko/20100101 Firefox/140.0\"}",
        ) catch {
            ok = false;
            recordCase(res, "navigator-user-agent-data", ok);
            return;
        };
        client.alloc.free(ff_res);

        ok = client.setContent("<p>ua</p>");
        if (ok) {
            ok = client.evalTrue(
                "navigator.userAgent.includes('Firefox/140.0') && !('userAgentData' in navigator)",
            );
        }
    }

    recordCase(res, "navigator-user-agent-data", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runMediaTextTracks(&client, res);
    runMessageChannelTaskQueue(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runNamedGlobalLive(&client, res);
    runNativeFunctionShape(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runNavigateReplyShape(&client, res);
    runScriptElementIdl(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runScriptNomodule(&client, res);
    runNavigatorUserAgentData(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 22 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
