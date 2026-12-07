// test/e2e/cp/test_direct_cdp_e2e.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite (4-thread concurrent)

import { DirectCdpClient } from "./direct_cdp.cp";

@c {
    struct Timespec {
        tv_sec: i64,
        tv_nsec: i64,
    }
    fn clock_gettime(clk_id: i32, tp: *Timespec): i32;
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

fn runDomExceptionBindingShape(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><body></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const proto = DOMException.prototype;" ++
            "const e = new DOMException('msg', 'InvalidCharacterError');" ++
            "const msgDesc = Object.getOwnPropertyDescriptor(proto, 'message');" ++
            "const ctorDesc = Object.getOwnPropertyDescriptor(DOMException, 'INDEX_SIZE_ERR');" ++
            "let brandThrows = false;" ++
            "try { msgDesc.get.apply({}); } catch (err) { brandThrows = err instanceof TypeError; }" ++
            "let protoToStringThrows = false;" ++
            "try { proto.toString(); } catch { protoToStringThrows = true; }" ++
            "return Error.isError(e) === true && " ++
            "!Object.prototype.hasOwnProperty.call(e, 'message') && " ++
            "typeof msgDesc.get === 'function' && " ++
            "brandThrows && protoToStringThrows && " ++
            "e.code === 5 && " ++
            "new DOMException('m', 'ValidationError').code === 0 && " ++
            "ctorDesc.configurable === false && " ++
            "Object.prototype.toString.call(e) === '[object DOMException]' && " ++
            "Object.getPrototypeOf(DOMException) === Function.prototype && " ++
            "e.toString() === 'InvalidCharacterError: msg';" ++
            "})()",
        );
    }
    recordCase(res, "domexception-binding-shape", ok);
}

fn runDomMatrixTransformString(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><body></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const m = new DOMMatrix('matrix(1, 2, 3, 4, 5, 6)');" ++
            "const m3 = new DOMMatrix('matrix3d(1,0,0,0, 0,1,0,0, 0,0,1,0, 7,8,9,1)');" ++
            "const none = new DOMMatrix('none');" ++
            "const valid = m.is2D === true && m.a === 1 && m.b === 2 && m.c === 3 && m.d === 4 && m.e === 5 && m.f === 6 && " ++
            "m3.m41 === 7 && m3.m42 === 8 && m3.m43 === 9 && none.a === 1 && none.e === 0 && none.f === 0;" ++
            "let err1 = ''; try { new DOMMatrix('translateX(10px)'); } catch (e) { err1 = e.name; }" ++
            "let err2 = ''; try { new DOMMatrix('foobar'); } catch (e) { err2 = e.name; }" ++
            "return valid && err1 === 'SyntaxError' && err2 === 'SyntaxError';" ++
            "})()",
        );
    }
    recordCase(res, "dommatrix-transform-string", ok);
}

fn runEventOwnProperties(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><body></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const ev = new Event('x');" ++
            "const internalKeys = [];" ++
            "for (const k in ev) { if (k.charAt(0) === '_') internalKeys.push(k); }" ++
            "const custom = new CustomEvent('x', { detail: 1 });" ++
            "const mouse = new MouseEvent('click', { clientX: 5, relatedTarget: document.body });" ++
            "const keys = Object.keys(ev);" ++
            "const ckeys = Object.keys(custom);" ++
            "return internalKeys.length === 0 && " ++
            "keys.length === 1 && keys[0] === 'isTrusted' && " ++
            "ckeys.length === 1 && ckeys[0] === 'isTrusted' && " ++
            "JSON.stringify(ev) === '{\"isTrusted\":false}' && " ++
            "mouse.clientX === 5 && mouse.relatedTarget === document.body;" ++
            "})()",
        );
    }
    recordCase(res, "event-own-properties", ok);
}

fn runExecCommand(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><body><div id=\"host\" contenteditable>foo bar</div></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const d = document;" ++
            "const host = d.getElementById('host');" ++
            "const text = host.firstChild;" ++
            "const boldNoRange = d.execCommand('bold');" ++
            "const boldEnabledNoRange = d.queryCommandEnabled('bold');" ++
            "const range = d.createRange();" ++
            "range.setStart(text, 0);" ++
            "range.setEnd(text, 3);" ++
            "getSelection().removeAllRanges();" ++
            "getSelection().addRange(range);" ++
            "const stateBefore = d.queryCommandState('bold');" ++
            "const boldRet = d.execCommand('bold');" ++
            "const htmlAfterBold = host.innerHTML;" ++
            "const stateAfter = d.queryCommandState('bold');" ++
            "const all = d.createRange();" ++
            "all.selectNodeContents(host);" ++
            "getSelection().removeAllRanges();" ++
            "getSelection().addRange(all);" ++
            "const indetermMixed = d.queryCommandIndeterm('bold');" ++
            "return boldNoRange === false && boldEnabledNoRange === false && " ++
            "stateBefore === false && boldRet === true && " ++
            "htmlAfterBold === '<b>foo</b> bar' && stateAfter === true && " ++
            "indetermMixed === true && " ++
            "d.execCommand('copy') === false && " ++
            "d.queryCommandSupported('copy') === false && " ++
            "d.queryCommandSupported('bold') === true;" ++
            "})()",
        );
    }
    recordCase(res, "exec-command", ok);
}

fn runPageWrappedCreateElement(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><title>t</title><p id=\"p\">x</p>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const calls = [];" ++
            "for (const m of ['createElement', 'createElementNS', 'createTextNode', 'createComment', 'createDocumentFragment']) {" ++
            "  const orig = document[m];" ++
            "  document[m] = function () { calls.push(m); return orig.apply(this, arguments); };" ++
            "}" ++
            "document.getElementById('p').outerHTML = '<b id=b>y</b>';" ++
            "document.adoptedStyleSheets = [new CSSStyleSheet()];" ++
            "const d = document.implementation.createHTMLDocument('t');" ++
            "const made = [d.createElement('i'), d.createElementNS('http://www.w3.org/1999/xhtml', 'u')," ++
            "  d.createTextNode('x'), d.createComment('c'), d.createDocumentFragment().cloneNode(true)].map((n) => n.nodeType);" ++
            "const xml = document.implementation.createDocument(null, 'root', null);" ++
            "return calls.length === 0 && " ++
            "document.getElementById('b').textContent === 'y' && " ++
            "d.title === 't' && " ++
            "made.join(',') === '1,1,3,8,11' && " ++
            "xml.documentElement.localName === 'root';" ++
            "})()",
        );
    }
    recordCase(res, "page-wrapped-create-element", ok);
}

fn runShadowDom(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><html><head><style>span { color: rgb(7, 8, 9); }</style></head>" ++
        "<body><div id=\"host\"></div><span id=\"lightspan\">light span</span></body></html>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const host = document.getElementById('host');" ++
            "const root = host.attachShadow({ mode: 'open' });" ++
            "root.innerHTML = '<style>span { color: rgb(4, 5, 6); } .box { width: 120px; height: 40px; }</style>' +" ++
            "'<span id=\"shadowspan\">shadow span</span><div class=\"box\"></div>';" ++
            "const shadowSpan = root.querySelector('#shadowspan');" ++
            "const lightSpan = document.getElementById('lightspan');" ++
            "const boxRect = root.querySelector('.box').getBoundingClientRect();" ++
            "return document.querySelector('#shadowspan') === null && " ++
            "shadowSpan !== null && " ++
            "getComputedStyle(shadowSpan).color === 'rgb(4, 5, 6)' && " ++
            "getComputedStyle(lightSpan).color === 'rgb(7, 8, 9)' && " ++
            "boxRect.width === 120 && boxRect.height === 40;" ++
            "})()",
        );
    }
    recordCase(res, "shadow-dom", ok);
}

fn runTextSetters(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><body><div id=\"c\"></div></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const c = document.getElementById('c');" ++
            "c.appendChild(document.createElement('span'));" ++
            "c.childNodes[0].outerText = '\\n\\r\\n\\r';" ++
            "const outerTextBrs = c.childNodes.length === 3 && c.innerHTML === '<br><br><br>';" ++
            "let threw = false;" ++
            "try { document.createElement('span').outerText = ''; } catch (e) { threw = e && e.name === 'NoModificationAllowedError'; }" ++
            "return outerTextBrs && threw;" ++
            "})()",
        );
    }
    recordCase(res, "text-setters", ok);
}

fn runInlineMetricsSrOnly(client: *DirectCdpClient, res: *SuiteResult) {
    * = client.setViewport(1280, 720);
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
            "const labelRect = document.getElementById('label').getBoundingClientRect();" ++
            "const absRect = document.getElementById('abs').getBoundingClientRect();" ++
            "return labelRect.width === 0 && labelRect.height === 0 && " ++
            "Math.round(absRect.width) === 1 && Math.round(absRect.height) === 1;" ++
            "})()",
        );
    }
    recordCase(res, "inline-metrics-sr-only", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDomExceptionBindingShape(&client, res);
    runDomMatrixTransformString(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runEventOwnProperties(&client, res);
    runExecCommand(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runPageWrappedCreateElement(&client, res);
    runShadowDom(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runTextSetters(&client, res);
    runInlineMetricsSrOnly(&client, res);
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
    std.debug.print("Direct CDP E2E Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
