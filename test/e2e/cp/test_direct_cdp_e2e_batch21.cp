// test/e2e/cp/test_direct_cdp_e2e_batch21.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 21 (4-thread concurrent, 32MB stack)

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

fn pollTrue(client: *DirectCdpClient, expr: []const u8, max_polls: usize): bool {
    let i: usize = 0;
    while (i < max_polls) : (i += 1) {
        if (client.evalTrue(expr)) return true;
        * = usleep(10000);
    }
    return false;
}

// 1. blob-mime-type
fn runBlobMimeType(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<p>Blob type normalization</p>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const inputs = [" ++
            "  'TEXT/HTML;CHARSET=GBK'," ++
            "  'text/html;charset=gbk;charset=windows-1255'," ++
            "  'text/html;charset=gbk('," ++
            "  'text/html;charset=\\u000bgbk'," ++
            "  'a'," ++
            "  ' image/gif '," ++
            "  'text/\\u00e5'" ++
            "];" ++
            "const errorName = (construct) => {" ++
            "  try { construct(); return null; } catch (error) { return error.name; }" ++
            "};" ++
            "const captureType = (construct) => {" ++
            "  try { return { value: construct(), error: null }; } catch (error) { return { value: null, error: error.name }; }" ++
            "};" ++
            "const actual = {" ++
            "  types: inputs.map((type) => [new Blob([], { type }).type, new File([], 'mime-test', { type }).type])," ++
            "  frozenTypes: [" ++
            "    captureType(() => new Blob([], Object.freeze({ type: ' TEXT/HTML ' })).type)," ++
            "    captureType(() => new File([], 'mime-test', Object.freeze({ type: ' TEXT/HTML ' })).type)" ++
            "  ]," ++
            "  primitiveOptions: [" ++
            "    errorName(() => Reflect.construct(Blob, [[], 1]))," ++
            "    errorName(() => Reflect.construct(File, [[], 'mime-test', 1]))" ++
            "  ]" ++
            "};" ++
            "const expected = {" ++
            "  types: [" ++
            "    ['text/html;charset=gbk', 'text/html;charset=gbk']," ++
            "    ['text/html;charset=gbk;charset=windows-1255', 'text/html;charset=gbk;charset=windows-1255']," ++
            "    ['text/html;charset=gbk(', 'text/html;charset=gbk(']," ++
            "    ['', '']," ++
            "    ['a', 'a']," ++
            "    [' image/gif ', ' image/gif ']," ++
            "    ['', '']" ++
            "  ]," ++
            "  frozenTypes: [" ++
            "    { value: ' text/html ', error: null }," ++
            "    { value: ' text/html ', error: null }" ++
            "  ]," ++
            "  primitiveOptions: ['TypeError', 'TypeError']" ++
            "};" ++
            "return JSON.stringify(actual) === JSON.stringify(expected);" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent("<p>Response body MIME type</p>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(async function(){" ++
            "const headers = { 'content-type': 'TEXT/HTML;CHARSET=GBK' };" ++
            "const request = new Request('https://example.test/', {" ++
            "  method: 'POST'," ++
            "  headers," ++
            "  body: 'request body'" ++
            "});" ++
            "const response = new Response('response body', { headers });" ++
            "const shadowedResponse = new Response('shadowed body', { headers });" ++
            "Object.defineProperty(shadowedResponse, 'headers', {" ++
            "  get() { throw new Error('instance headers getter was called'); }" ++
            "});" ++
            "const [requestBlob, responseBlob, shadowedBlob] = await Promise.all([" ++
            "  request.blob()," ++
            "  response.blob()," ++
            "  shadowedResponse.blob()" ++
            "]);" ++
            "return JSON.stringify([requestBlob.type, responseBlob.type, shadowedBlob.type]) === " ++
            "  '[\"text/html;charset=GBK\",\"text/html;charset=GBK\",\"text/html;charset=GBK\"]';" ++
            "})()",
        );
    }
    recordCase(res, "blob-mime-type", ok);
}

// 2. crypto-key-usages-array
fn runCryptoKeyUsagesArray(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  (async function () {" ++
        "    var out = { threw: null, extractable: null, type: null };" ++
        "    try {" ++
        "      var key = await crypto.subtle.generateKey(" ++
        "        { name: 'AES-GCM', length: 256 }," ++
        "        true," ++
        "        new Set(['encrypt'])" ++
        "      );" ++
        "      out.extractable = key.extractable;" ++
        "      out.type = key.type;" ++
        "    } catch (e) {" ++
        "      out.threw = String((e && e.message) || e);" ++
        "    }" ++
        "    globalThis.__keyUsagesReport = JSON.stringify(out);" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = pollTrue(client, "globalThis.__keyUsagesReport !== undefined", 500);
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = JSON.parse(globalThis.__keyUsagesReport);" ++
            "return r.threw === null && r.extractable === true && r.type === 'secret';" ++
            "})()",
        );
    }
    recordCase(res, "crypto-key-usages-array", ok);
}

// 3. css-highlight-api
fn runCssHighlightApi(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<p id=\"p\">hello</p>" ++
        "<script>" ++
        "  const range = document.createRange();" ++
        "  range.selectNodeContents(document.getElementById('p'));" ++
        "  const hl = new Highlight(range);" ++
        "  CSS.highlights.set('search', hl);" ++
        "  let rejected = false;" ++
        "  try { CSS.highlights.set('bad', {}); } catch (e) { rejected = e instanceof TypeError; }" ++
        "  window.__hl = JSON.stringify({" ++
        "    size: hl.size," ++
        "    has: hl.has(range)," ++
        "    priority: hl.priority," ++
        "    type: hl.type," ++
        "    same: CSS.highlights.get('search') === hl," ++
        "    registry: CSS.highlights instanceof HighlightRegistry," ++
        "    fromPoint: CSS.highlights.highlightsFromPoint(0, 0).length," ++
        "    rejected" ++
        "  });" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!window.__hl) return false;" ++
            "const r = JSON.parse(window.__hl);" ++
            "return r.size === 1 && r.has === true && r.priority === 0 && " ++
            "  r.type === 'highlight' && r.same === true && r.registry === true && " ++
            "  r.fromPoint === 0 && r.rejected === true;" ++
            "})()",
        );
    }
    recordCase(res, "css-highlight-api", ok);
}

// 4. current-script-microtask
fn runCurrentScriptMicrotask(client: *DirectCdpClient, res: *SuiteResult) {
    const src_a = "data:text/javascript,(function()%7Bvar%20out%3D(globalThis.__csOut%3DglobalThis.__csOut%7C%7C%7B%7D)%3Bfunction%20describe(el)%7Bif(!el)return%20null%3Breturn%7Bsrc%3Ael.getAttribute%3Fel.getAttribute(%22src%22)%3Anull%2CisScriptEl%3Atypeof%20HTMLScriptElement%3D%3D%3D%22function%22%26%26el%20instanceof%20HTMLScriptElement%7D%3B%7Dout.syncRead%3Ddescribe(document.currentScript)%3BPromise.resolve().then(function()%7Bout.microtaskRead%3Ddescribe(document.currentScript)%3B%7D)%3Bvar%20resolveGate%3BglobalThis.__csGate%3Dnew%20Promise(function(r)%7BresolveGate%3Dr%3B%7D)%3BglobalThis.__csOpenGate%3DresolveGate%3BglobalThis.__csGate.then(function()%7B%7D).then(function()%7B%7D).then(function()%7B%7D).then(function()%7B%7D).then(function()%7Bout.deepRead%3Ddescribe(document.currentScript)%3B%7D)%3BsetTimeout(function()%7Bout.macrotaskRead%3Ddescribe(document.currentScript)%3Bdocument.title%3D%22CSMICRO%3A%22%2BJSON.stringify(out)%3B%7D%2C0)%3B%7D)()%3B";
    const src_b = "data:text/javascript,(function()%7Bvar%20out%3D(globalThis.__csOut%3DglobalThis.__csOut%7C%7C%7B%7D)%3Bout.bSyncRead%3Ddocument.currentScript%3Fdocument.currentScript.getAttribute(%22src%22)%3Anull%3Bif(globalThis.__csOpenGate)globalThis.__csOpenGate()%3B%7D)()%3B";

    let ok = client.setContent(
        "<!doctype html><html><head><meta charset=\"utf-8\" /><title>cs-microtask</title></head><body>" ++
        "<script src=\"" ++ src_a ++ "\" async></script>" ++
        "<script src=\"" ++ src_b ++ "\" async></script>" ++
        "</body></html>",
    );
    if (ok) {
        ok = pollTrue(client, "document.title.startsWith('CSMICRO:')", 500);
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const srcA = '" ++ src_a ++ "';" ++
            "const srcB = '" ++ src_b ++ "';" ++
            "const out = JSON.parse(document.title.slice('CSMICRO:'.length));" ++
            "return out.syncRead && out.syncRead.src === srcA && out.syncRead.isScriptEl === true && " ++
            "  out.bSyncRead === srcB && " ++
            "  out.microtaskRead && out.microtaskRead.src === srcA && out.microtaskRead.isScriptEl === true && " ++
            "  out.deepRead && out.deepRead.src === srcB && out.deepRead.isScriptEl === true && " ++
            "  out.macrotaskRead === null;" ++
            "})()",
        );
    }
    recordCase(res, "current-script-microtask", ok);
}

// 5. parser-script-lifecycle (inline / data: scripts)
fn runParserScriptLifecycle(client: *DirectCdpClient, res: *SuiteResult) {
    const recorder =
        "<script>" ++
        "window.__ev = [];" ++
        "var isScript = function (e) { return e.target && e.target.tagName === 'SCRIPT'; };" ++
        "document.addEventListener('load', function (e) {" ++
        "  if (isScript(e)) __ev.push('capture:' + e.target.id + ':' + e.eventPhase + ':' + e.bubbles + ':' + e.cancelable);" ++
        "}, true);" ++
        "document.addEventListener('load', function (e) { if (isScript(e)) __ev.push('bubble:' + e.target.id); });" ++
        "document.addEventListener('error', function (e) { if (isScript(e)) __ev.push('error:' + e.target.id); }, true);" ++
        "document.addEventListener('DOMContentLoaded', function () { __ev.push('dcl'); });" ++
        "window.addEventListener('load', function () { __ev.push('window-load:' + !!window.__done); });" ++
        "</script>";

    // 5a: regular and defer scripts fire load after their body, before DOMContentLoaded
    let ok = client.setContent(
        recorder ++
        "<script id=\"r\" src=\"data:text/javascript,globalThis.__ksRan=(globalThis.__ksRan||[]).concat(['r']);\" onload=\"__ev.push('onload:r:' + __ksRan.join())\"></script>" ++
        "<script id=\"i\">__ev.push('inline');</script>" ++
        "<script id=\"d\" defer src=\"data:text/javascript,globalThis.__ksRan=(globalThis.__ksRan||[]).concat(['d']);\" onload=\"__ev.push('onload:d:' + __ksRan.join())\"></script>",
    );
    if (ok) {
        ok = pollTrue(client, "(globalThis.__ev || []).some((e) => e.startsWith('window-load'))", 500);
    }
    if (ok) {
        ok = client.evalTrue(
            "JSON.stringify(globalThis.__ev) === JSON.stringify(['capture:r:1:false:false','onload:r:r','inline','capture:d:1:false:false','onload:d:r,d','dcl','window-load:false'])",
        );
    }

    // 5b: an async script's onload runs before window load
    if (ok) {
        ok = client.setContent(
            recorder ++
            "<script id=\"a\" async src=\"data:text/javascript,globalThis.__ksRan=(globalThis.__ksRan||[]).concat(['a']);\" onload=\"window.__done = true\"></script>",
        );
        if (ok) {
            ok = pollTrue(client, "(globalThis.__ev || []).some((e) => e.startsWith('window-load'))", 500);
        }
        if (ok) {
            ok = client.evalTrue(
                "JSON.stringify(globalThis.__ev) === JSON.stringify(['dcl','capture:a:1:false:false','window-load:true'])",
            );
        }
    }

    // 5c: duplicate script URLs keep their own lifecycle targets
    if (ok) {
        const dup_src = "data:text/javascript,globalThis.__ksRan=(globalThis.__ksRan||[]).concat(['dup']);";
        ok = client.setContent(
            recorder ++
            "<script src=\"" ++ dup_src ++ "\" onload=\"__ev.push('onload:a'); this.parentNode.insertBefore(document.createElement('script'), this)\"></script>" ++
            "<script src=\"" ++ dup_src ++ "\" onload=\"__ev.push('onload:b')\"></script>",
        );
        if (ok) {
            ok = pollTrue(client, "(globalThis.__ev || []).some((e) => e.startsWith('window-load'))", 500);
        }
        if (ok) {
            ok = client.evalTrue(
                "JSON.stringify((globalThis.__ev || []).filter((e) => e.startsWith('onload:'))) === JSON.stringify(['onload:a','onload:b'])",
            );
        }
    }

    // 5d: a script inside a template does not shift lifecycle targets
    if (ok) {
        const tpl_src = "data:text/javascript,globalThis.__ksRan=(globalThis.__ksRan||[]).concat(['tpl']);";
        ok = client.setContent(
            recorder ++
            "<template><script src=\"data:text/javascript,globalThis.__ksRan=(globalThis.__ksRan||[]).concat(['inert']);\"></script></template>" ++
            "<script id=\"a\" src=\"" ++ tpl_src ++ "\" onload=\"__ev.push('onload:a')\"></script>" ++
            "<script id=\"b\" src=\"" ++ tpl_src ++ "\" onload=\"__ev.push('onload:b')\"></script>",
        );
        if (ok) {
            ok = pollTrue(client, "(globalThis.__ev || []).some((e) => e.startsWith('window-load'))", 500);
        }
        if (ok) {
            ok = client.evalTrue(
                "JSON.stringify((globalThis.__ev || []).filter((e) => e.startsWith('onload:'))) === JSON.stringify(['onload:a','onload:b'])",
            );
        }
    }

    recordCase(res, "parser-script-lifecycle", ok);
}

// 6. performance-navigation-timing
fn runPerformanceNavigationTiming(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  (function () {" ++
        "    var nav = performance.getEntriesByType('navigation')[0];" ++
        "    globalThis.__navReport = JSON.stringify({" ++
        "      ctor: typeof PerformanceNavigationTiming," ++
        "      isInstance: nav instanceof PerformanceNavigationTiming," ++
        "      entryType: nav && nav.entryType," ++
        "      nameMatches: !!nav && nav.name === location.href," ++
        "      type: nav && nav.type" ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "if (!globalThis.__navReport) return false;" ++
            "const r = JSON.parse(globalThis.__navReport);" ++
            "return r.ctor === 'function' && r.isInstance === true && " ++
            "  r.entryType === 'navigation' && r.nameMatches === true && r.type === 'navigate';" ++
            "})()",
        );
    }
    recordCase(res, "performance-navigation-timing", ok);
}

// 7. perf-resource-timing-buffer
fn runPerfResourceTimingBuffer(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<p>timing</p>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const setSize = Reflect.get(performance, 'setResourceTimingBufferSize');" ++
            "if (typeof setSize !== 'function') return false;" ++
            "performance.mark('before-sizing');" ++
            "let missingArgument = false;" ++
            "try {" ++
            "  setSize.call(performance);" ++
            "} catch (error) {" ++
            "  missingArgument = String(error).includes('TypeError');" ++
            "}" ++
            "const res = setSize.call(performance, 10000);" ++
            "const marks = performance.getEntriesByName('before-sizing', 'mark').length;" ++
            "return missingArgument === true && res === undefined && marks === 1;" ++
            "})()",
        );
    }
    recordCase(res, "perf-resource-timing-buffer", ok);
}

// 8. import-map (inline importmap + data:text/javascript modules)
fn runImportMap(client: *DirectCdpClient, res: *SuiteResult) {
    const mod_early = "data:text/javascript,export%20default%20%22early%22%3B";
    const mod_42 = "data:text/javascript,export%20default%2042%3B";
    const mod_43 = "data:text/javascript,import%20answer%20from%20%22react%22%3Bexport%20default%20answer%2B1%3B";

    let ok = client.setContent(
        "<!doctype html>" ++
        "<script type=\"importmap\">" ++
        "{\"imports\":{" ++
        "\"react\":\"" ++ mod_42 ++ "\"," ++
        "\"react-dom\":\"" ++ mod_43 ++ "\"" ++
        "}}" ++
        "</script>" ++
        "<script type=\"module\">" ++
        "import answer from 'react-dom';" ++
        "globalThis.importMapResult = { staticAnswer: answer };" ++
        "</script>" ++
        "<script type=\"module\">" ++
        "const specifier = 'react-dom';" ++
        "globalThis.importMapResult.dynamicAnswer = (await import(specifier)).default;" ++
        "</script>" ++
        "<script type=\"importmap\">" ++
        "{\"imports\":{\"late\":\"" ++ mod_early ++ "\"}}" ++
        "</script>" ++
        "<script type=\"module\">" ++
        "import late from 'late';" ++
        "globalThis.importMapResult.lateAnswer = late;" ++
        "</script>",
    );
    if (ok) {
        ok = pollTrue(
            client,
            "!!(globalThis.importMapResult && globalThis.importMapResult.lateAnswer === 'early')",
            500,
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = globalThis.importMapResult;" ++
            "return r.staticAnswer === 43 && r.dynamicAnswer === 43 && r.lateAnswer === 'early';" ++
            "})()",
        );
    }

    // Over-budget import map (> 2048-code-unit key is ignored, not applied or fatal)
    if (ok) {
        const long_key = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
        ok = client.setContent(
            "<!doctype html>" ++
            "<script type=\"importmap\">" ++
            "{\"imports\":{\"" ++ long_key ++ "\":\"/never-loaded.js\",\"pkg/\":\"/never-loaded.js\"}}" ++
            "</script>" ++
            "<script type=\"module\">" ++
            "try {" ++
            "  await import('pkg/a.js');" ++
            "  globalThis.importMapBudget = 'loaded';" ++
            "} catch (error) {" ++
            "  globalThis.importMapBudget = String(error);" ++
            "}" ++
            "</script>",
        );
        if (ok) {
            ok = pollTrue(client, "globalThis.importMapBudget !== undefined", 500);
        }
        if (ok) {
            ok = client.evalTrue(
                "typeof globalThis.importMapBudget === 'string' && globalThis.importMapBudget.includes('requires an import map')",
            );
        }
    }

    recordCase(res, "import-map", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBlobMimeType(&client, res);
    runCryptoKeyUsagesArray(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCssHighlightApi(&client, res);
    runCurrentScriptMicrotask(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runParserScriptLifecycle(&client, res);
    runPerformanceNavigationTiming(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runPerfResourceTimingBuffer(&client, res);
    runImportMap(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 21 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
