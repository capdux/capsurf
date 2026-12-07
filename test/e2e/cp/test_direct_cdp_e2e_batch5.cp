// test/e2e/cp/test_direct_cdp_e2e_batch5.cp
// Pure CP Multi-Threaded Direct-to-Kernel CDP E2E Test Suite - Batch 5 (4 worker threads)

import { DirectCdpClient } from "./direct_cdp.cp";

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

fn runIframeSrcdocOpaqueIdentity(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><html><body>" ++
        "<script>window.__opaqueRes = null; addEventListener('message', function(e) { window.__opaqueRes = e.data; });</script>" ++
        "<iframe sandbox=\"allow-scripts\" srcdoc=\"" ++
        "&lt;!doctype html&gt;&lt;script&gt;" ++
        "(async function(){" ++
        "const selfOrigin = await new Promise(function(resolve){" ++
        "addEventListener('message', function(e){ resolve(e.origin); }, { once: true });" ++
        "window.postMessage('self', '*');" ++
        "});" ++
        "const specific = await new Promise(function(resolve){" ++
        "addEventListener('message', function(){ resolve('delivered'); }, { once: true });" ++
        "window.postMessage('self', 'https://ks.invalid');" ++
        "setTimeout(function(){ resolve('dropped'); }, 150);" ++
        "});" ++
        "parent.postMessage(JSON.stringify({" ++
        "locationOrigin: location.origin," ++
        "windowOrigin: window.origin," ++
        "selfOrigin: selfOrigin," ++
        "specific: specific" ++
        "}), '*');" ++
        "})();" ++
        "&lt;/script&gt;" ++
        "\"></iframe></body></html>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(async function(){" ++
            "for (let i = 0; i < 40 && !window.__opaqueRes; i++) {" ++
            "  await new Promise(function(r){ setTimeout(r, 50); });" ++
            "}" ++
            "if (!window.__opaqueRes) return false;" ++
            "const r = JSON.parse(window.__opaqueRes);" ++
            "return r.locationOrigin === 'null' && r.windowOrigin === 'null' && " ++
            "r.selfOrigin === 'null' && r.specific === 'dropped';" ++
            "})()",
        );
    }
    recordCase(res, "iframe-srcdoc-opaque-identity", ok);
}

fn runWrittenScriptOrderData(client: *DirectCdpClient, res: *SuiteResult) {
    // Case 1: two written external data: scripts + DOMContentLoaded ordering
    let ok = client.setContent(
        "<!doctype html><html><body><script>" ++
        "globalThis.__written = [];" ++
        "document.addEventListener('DOMContentLoaded', function(){" ++
        "  globalThis.__atDcl = globalThis.__written.join(',');" ++
        "});" ++
        "document.write(" ++
        "  '<script src=\"data:text/javascript,globalThis.__written.push(%27a%27)\"></scr' + 'ipt>' +" ++
        "  '<script src=\"data:text/javascript,globalThis.__written.push(%27b%27)\"></scr' + 'ipt>'" ++
        ");" ++
        "</script></body></html>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(async function(){" ++
            "for (let i = 0; i < 40 && typeof globalThis.__atDcl !== 'string'; i++) {" ++
            "  await new Promise(function(r){ setTimeout(r, 25); });" ++
            "}" ++
            "return globalThis.__atDcl === 'a,b' && globalThis.__written.join(',') === 'a,b';" ++
            "})()",
        );
    }

    // Case 2: inline written script waits for external data: script written before it
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body><script>" ++
            "globalThis.__written = [];" ++
            "document.addEventListener('DOMContentLoaded', function(){" ++
            "  globalThis.__atDcl = globalThis.__written.join(',');" ++
            "});" ++
            "document.write(" ++
            "  '<script src=\"data:text/javascript,globalThis.__written.push(%27a%27)\"></scr' + 'ipt>' +" ++
            "  '<script>globalThis.__written.push(\"inline\")</scr' + 'ipt>'" ++
            ");" ++
            "</script></body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async function(){" ++
            "for (let i = 0; i < 40 && typeof globalThis.__atDcl !== 'string'; i++) {" ++
            "  await new Promise(function(r){ setTimeout(r, 25); });" ++
            "}" ++
            "return globalThis.__atDcl === 'a,inline' && globalThis.__written.join(',') === 'a,inline';" ++
            "})()",
        );
    }

    // Case 3: nested document.write inside a written script runs before later siblings
    if (ok) {
        ok = client.setContent(
            "<!doctype html><html><body><script>" ++
            "globalThis.__written = [];" ++
            "document.addEventListener('DOMContentLoaded', function(){" ++
            "  globalThis.__atDcl = globalThis.__written.join(',');" ++
            "});" ++
            "document.write(" ++
            "  '<script src=\"data:text/javascript,' +" ++
            "    encodeURIComponent(\"globalThis.__written.push('a');document.write('<script>globalThis.__written.push(\\\"i\\\")</scr' + 'ipt>');globalThis.__written.push('a-after');\") +" ++
            "  '\"></scr' + 'ipt>' +" ++
            "  '<script src=\"data:text/javascript,globalThis.__written.push(%27c%27)\"></scr' + 'ipt>'" ++
            ");" ++
            "</script></body></html>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async function(){" ++
            "for (let i = 0; i < 40 && typeof globalThis.__atDcl !== 'string'; i++) {" ++
            "  await new Promise(function(r){ setTimeout(r, 25); });" ++
            "}" ++
            "return globalThis.__atDcl === 'a,i,a-after,c' && globalThis.__written.join(',') === 'a,i,a-after,c';" ++
            "})()",
        );
    }

    recordCase(res, "written-script-order-data", ok);
}

fn runInlineMetricsAbsposSrOnly(client: *DirectCdpClient, res: *SuiteResult) {
    * = client.setViewport(1280, 720);

    // Subcase 1: sr-only absolute child inside <label> -> label is 0x0, abs is 1x1
    let ok = client.setContent(
        "<!doctype html><style>" ++
        "html, body { margin: 0 }" ++
        "#pad { height: 40px }" ++
        "#root { position: relative; width: 200px; font-size: 16px; line-height: 19.2px }" ++
        "#abs { position: absolute; width: 1px; height: 1px; overflow: hidden; clip: rect(0 0 0 0); white-space: nowrap; }" ++
        "</style><div id=\"pad\"></div><div id=\"root\"><label id=\"label\"><span id=\"abs\">Download</span></label></div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const l = document.getElementById('label').getBoundingClientRect();" ++
            "const a = document.getElementById('abs').getBoundingClientRect();" ++
            "return l.width === 0 && l.height === 0 && Math.round(a.width) === 1 && Math.round(a.height) === 1;" ++
            "})()",
        );
    }

    // Subcase 2: sr-only fixed child inside <label> -> label is 0x0, abs is 1x1
    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>" ++
            "html, body { margin: 0 }" ++
            "#pad { height: 40px }" ++
            "#root { position: relative; width: 200px; font-size: 16px; line-height: 19.2px }" ++
            "#abs { position: fixed; width: 1px; height: 1px; overflow: hidden; clip: rect(0 0 0 0); white-space: nowrap; }" ++
            "</style><div id=\"pad\"></div><div id=\"root\"><label id=\"label\"><span id=\"abs\">Download</span></label></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const l = document.getElementById('label').getBoundingClientRect();" ++
            "const a = document.getElementById('abs').getBoundingClientRect();" ++
            "return l.width === 0 && l.height === 0 && Math.round(a.width) === 1 && Math.round(a.height) === 1;" ++
            "})()",
        );
    }

    // Subcase 3: excludes an abs-pos child's glyphs from its inline ancestor's rect
    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>" ++
            "html, body { margin: 0 }" ++
            "#root { position: relative; width: 400px; font-size: 16px; line-height: 20px }" ++
            "#abs { position: absolute; left: 0; top: 0; font-size: 40px; line-height: 40px }" ++
            "</style><div id=\"root\"><label id=\"label\">Hi<span id=\"abs\">wide wide wide</span></label></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const l = document.getElementById('label').getBoundingClientRect();" ++
            "const a = document.getElementById('abs').getBoundingClientRect();" ++
            "return l.width > 0 && l.width < a.width && l.height < a.height && a.width > 0 && a.height > 0;" ++
            "})()",
        );
    }

    // Subcase 4: excludes a nested abs-pos ancestor but still measures its inner child
    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>" ++
            "html, body { margin: 0 }" ++
            "#root { position: relative; width: 400px; font-size: 16px; line-height: 20px }" ++
            "#abs { position: absolute; left: 0; top: 0; font-size: 40px }" ++
            "</style><div id=\"root\"><label id=\"label\">Hi<span id=\"abs\"><span id=\"inner\">wide wide wide</span></span></label></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const l = document.getElementById('label').getBoundingClientRect();" ++
            "const i = document.getElementById('inner').getBoundingClientRect();" ++
            "return l.width > 0 && l.width < i.width && l.height < i.height && i.width > 0 && i.height > 0;" ++
            "})()",
        );
    }

    recordCase(res, "inline-metrics-abspos-sr-only", ok);
}

fn runInlinePositioningFixedPct(client: *DirectCdpClient, res: *SuiteResult) {
    * = client.setViewport(800, 600);

    // Subcase 1: relative percentages inside fixed viewport box (inset: 0)
    let ok = client.setContent(
        "<!doctype html><style>" ++
        "html, body { margin: 0; width: 800px; height: 600px }" ++
        "#overlay { position: fixed; inset: 0; background: #eef2f5 }" ++
        "#form { position: relative; top: 50%; left: 50%; transform: translate(-50%, -50%); width: 200px; height: 40px; background: #f00; }" ++
        "</style><div id=\"overlay\"><form id=\"form\"></form></div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = document.getElementById('form').getBoundingClientRect();" ++
            "return Math.round(r.left) === 300 && Math.round(r.top) === 280 && Math.round(r.width) === 200 && Math.round(r.height) === 40;" ++
            "})()",
        );
    }

    // Subcase 2: relative percentages against an asymmetric fixed parent (top: 20px, bottom: 60px -> height 520)
    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>" ++
            "html, body { margin: 0; width: 800px; height: 600px }" ++
            "#overlay { position: fixed; top: 20px; right: 0; bottom: 60px; left: 0; background: #eef2f5 }" ++
            "#form { position: relative; top: 50%; left: 50%; transform: translate(-50%, -50%); width: 200px; height: 40px; background: #f00; }" ++
            "</style><div id=\"overlay\"><form id=\"form\"></form></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = document.getElementById('form').getBoundingClientRect();" ++
            "return Math.round(r.left) === 300 && Math.round(r.top) === 260 && Math.round(r.width) === 200 && Math.round(r.height) === 40;" ++
            "})()",
        );
    }

    // Subcase 3: fixed viewport percentages remain stable when content overflows (4000px)
    if (ok) {
        ok = client.setContent(
            "<!doctype html><style>" ++
            "html, body { margin: 0; width: 800px; height: 600px }" ++
            "#overlay { position: fixed; inset: 0; background: #eef2f5 }" ++
            "#long { height: 4000px; visibility: hidden }" ++
            "#form { position: relative; top: 50%; left: 50%; transform: translate(-50%, -50%); width: 200px; height: 40px; background: #f00; }" ++
            "</style><div id=\"overlay\"><form id=\"form\"></form><div id=\"long\"></div></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = document.getElementById('form').getBoundingClientRect();" ++
            "return Math.round(r.left) === 300 && Math.round(r.top) === 280 && Math.round(r.width) === 200 && Math.round(r.height) === 40;" ++
            "})()",
        );
    }

    recordCase(res, "inline-positioning-fixed-pct", ok);
}

fn runSourceScriptPipelineSetContent(client: *DirectCdpClient, res: *SuiteResult) {
    // Subcase 1: setDocumentContent on synthetic origin runs classic & module scripts
    let ok = client.setContent(
        "<!doctype html><body>" ++
        "<script>window.r = {}; var shared = 41;</script>" ++
        "<script>window.r.shared = shared + 1; window.r.awaitInString = \"please await\";</script>" ++
        "<script type=\"module\">const s = `\nimport x from \"./missing-from-template.js\";\n`; window.r.importInTemplate = 1;</script>" ++
        "<script type=\"module\">// import y from \"./missing-from-comment.js\";\nwindow.r.importInComment = 1;</script>" ++
        "<script type=\"module\">export default function f() { return 3; }\nwindow.r.exportDefault = f();</script>" ++
        "<script type=\"module\">await Promise.resolve(); window.r.topLevelAwait = 1;</script>" ++
        "<script type=\"module\">try { undeclared = 1; window.r.strict = false; } catch (e) { window.r.strict = e instanceof ReferenceError; }\nwindow.r.thisUndefined = this === undefined; window.r.metaUrl = typeof import.meta.url;</script>" ++
        "</body>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = window.r;" ++
            "return location.href === 'https://kitesurf.local/' && " ++
            "r && r.shared === 42 && r.awaitInString === 'please await' && " ++
            "r.importInTemplate === 1 && r.importInComment === 1 && " ++
            "r.exportDefault === 3 && r.topLevelAwait === 1 && " ++
            "r.strict === true && r.thisUndefined === true && r.metaUrl === 'string';" ++
            "})()",
        );
    }

    // Subcase 2: setDocumentContent enforces meta CSP
    if (ok) {
        ok = client.setContent(
            "<!doctype html><head><meta http-equiv=\"Content-Security-Policy\" content=\"script-src 'nonce-ok'\"></head>" ++
            "<body><script nonce=\"ok\">window.ran = [\"classic\"];</script>" ++
            "<script type=\"module\" nonce=\"ok\">window.ran.push(\"module\");</script>" ++
            "<script>window.ran.push(\"blocked classic\");</script>" ++
            "<script type=\"module\">window.ran.push(\"blocked module\");</script></body>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "return Array.isArray(window.ran) && window.ran.length === 2 && " ++
            "window.ran[0] === 'classic' && window.ran[1] === 'module';" ++
            "})()",
        );
    }

    recordCase(res, "source-script-pipeline-setcontent", ok);
}

fn runEvalAcrossNavigation(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate("data:text/html,<title>one</title><script>window.__navIsolated = 123;</script>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){ return document.title === 'one' && window.__navIsolated === 123; })()",
        );
    }
    if (ok) {
        ok = client.navigate("data:text/html,<title>two</title>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){ return document.title === 'two' && window.__navIsolated === undefined; })()",
        );
    }
    recordCase(res, "eval-across-navigation", ok);
}

fn runMutationObserverCreatedDocument(client: *DirectCdpClient, res: *SuiteResult) {
    // Subcase 1: MutationObserver accepts a created document
    let ok = client.setContent(
        "<!doctype html><body><script>" ++
        "(function(){" ++
        "  var doc = document.implementation.createHTMLDocument('t');" ++
        "  var mo = new MutationObserver(function(list){" ++
        "    globalThis.__moReport = JSON.stringify({ threw: null, records: list.length });" ++
        "  });" ++
        "  try {" ++
        "    mo.observe(doc, { childList: true, subtree: true });" ++
        "    doc.body.appendChild(doc.createElement('div'));" ++
        "  } catch (e) {" ++
        "    globalThis.__moReport = JSON.stringify({ threw: String((e && e.message) || e), records: 0 });" ++
        "  }" ++
        "})();" ++
        "</script></body>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(async function(){" ++
            "for (let i = 0; i < 40 && globalThis.__moReport === undefined; i++) {" ++
            "  await new Promise(function(r){ setTimeout(r, 25); });" ++
            "}" ++
            "if (!globalThis.__moReport) return false;" ++
            "const r = JSON.parse(globalThis.__moReport);" ++
            "return r.threw === null && r.records === 1;" ++
            "})()",
        );
    }

    // Subcase 2: records for a created document's own children name the document
    if (ok) {
        ok = client.setContent(
            "<!doctype html><body><script>" ++
            "(function(){" ++
            "  var doc = document.implementation.createHTMLDocument('t');" ++
            "  var seen = [];" ++
            "  var mo = new MutationObserver(function(list){" ++
            "    for (var i = 0; i < list.length; i++) {" ++
            "      seen.push({ isDoc: list[i].target === doc, nodeName: String(list[i].target && list[i].target.nodeName) });" ++
            "    }" ++
            "    globalThis.__moChildren = JSON.stringify({ records: seen });" ++
            "  });" ++
            "  mo.observe(doc, { childList: true });" ++
            "  doc.removeChild(doc.documentElement);" ++
            "  doc.appendChild(doc.createElement('html'));" ++
            "})();" ++
            "</script></body>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(async function(){" ++
            "for (let i = 0; i < 40 && globalThis.__moChildren === undefined; i++) {" ++
            "  await new Promise(function(r){ setTimeout(r, 25); });" ++
            "}" ++
            "if (!globalThis.__moChildren) return false;" ++
            "const r = JSON.parse(globalThis.__moChildren);" ++
            "return r.records.length === 2 && " ++
            "r.records[0].isDoc === true && r.records[0].nodeName === '#document' && " ++
            "r.records[1].isDoc === true && r.records[1].nodeName === '#document';" ++
            "})()",
        );
    }

    recordCase(res, "mutation-observer-created-document", ok);
}

fn runHtmlParserAaa(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<html><body><h1>Hello</h1></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){ return document.querySelector('h1').textContent === 'Hello'; })()",
        );
    }
    if (ok) {
        ok = client.setContent("<div><b>Bold <i>Italic</b> Still Italic?</i></div>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const b = document.querySelector('b');" ++
            "const div = document.querySelector('div');" ++
            "const bt = b ? b.textContent : '';" ++
            "const dt = div ? div.textContent : '';" ++
            "return bt.indexOf('Bold ') !== -1 && bt.indexOf('Italic') !== -1 && " ++
            "bt.indexOf('Still Italic?') === -1 && dt.indexOf('Still Italic?') !== -1;" ++
            "})()",
        );
    }
    recordCase(res, "html-parser-aaa", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runIframeSrcdocOpaqueIdentity(&client, res);
    runWrittenScriptOrderData(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runInlineMetricsAbsposSrOnly(&client, res);
    runInlinePositioningFixedPct(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runSourceScriptPipelineSetContent(&client, res);
    runEvalAcrossNavigation(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runMutationObserverCreatedDocument(&client, res);
    runHtmlParserAaa(&client, res);
}

pub fn main() {
    let r1 = SuiteResult{};
    let r2 = SuiteResult{};
    let r3 = SuiteResult{};
    let r4 = SuiteResult{};

    let th1: std.Thread? = null;
    let th2: std.Thread? = null;
    let th3: std.Thread? = null;
    let th4: std.Thread? = null;

    th1 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, worker1, .{&r1}) catch null;
    th2 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, worker2, .{&r2}) catch null;
    th3 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, worker3, .{&r3}) catch null;
    th4 = std.Thread.spawn(.{ .stack_size = 32 * 1024 * 1024 }, worker4, .{&r4}) catch null;

    if (t := th1) t.join();
    if (t := th2) t.join();
    if (t := th3) t.join();
    if (t := th4) t.join();

    const total_passed = r1.passed + r2.passed + r3.passed + r4.passed;
    const total_failed = r1.failed + r2.failed + r3.failed + r4.failed;
    std.debug.print("Direct CDP E2E Batch 5 Summary: {d} passed, {d} failed\n", .{ total_passed, total_failed });
    if (total_failed > 0) {
        std.process.exit(1);
    }
}
