// test/e2e/cp/test_direct_cdp_e2e_batch7.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 7 (4-thread concurrent, 32MB stack)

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

// 1. evaluate-native-throw
fn runEvaluateNativeThrow(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<script>window.fail = () => { throw new TypeError(\"broken styles\"); };</script>");
    if (ok) {
        const exprs: [3][]const u8 = [
            "fail()",
            "[1].map(() => fail())",
            "(async () => fail())()",
        ];
        let i: usize = 0;
        while (i < 3) : (i += 1) {
            const raw = client.eval(exprs[i]) catch {
                ok = false;
                break;
            };
            const has_exc = std.mem.indexOf(u8, raw, "\"exceptionDetails\"") != null;
            const has_cls = std.mem.indexOf(u8, raw, "\"className\":\"TypeError\"") != null;
            const has_msg = std.mem.indexOf(u8, raw, "TypeError: broken styles") != null;
            client.alloc.free(raw);
            if (!has_exc || !has_cls || !has_msg) {
                ok = false;
                break;
            }
        }
    }
    recordCase(res, "evaluate-native-throw", ok);
}

// 2. event-handler-idl
fn runEventHandlerIdl(client: *DirectCdpClient, res: *SuiteResult) {
    // Subtest A: event-handler-idl.html (wiring, [Global] shape, brand checks)
    let ok = client.setContent(
        "<!doctype html><html><body>" ++
        "<div id=\"d\">x</div>" ++
        "<p id=\"status\">init</p>" ++
        "<script>" ++
        "var report = {};" ++
        "var docFired = 0;" ++
        "document.onclick = function () { docFired++; };" ++
        "document.dispatchEvent(new Event('click'));" ++
        "report.documentHandlerFired = docFired === 1;" ++
        "var winFired = 0;" ++
        "window.onstorage = function () { winFired++; };" ++
        "window.dispatchEvent(new Event('storage'));" ++
        "report.windowHandlerFired = winFired === 1;" ++
        "var wd = Object.getOwnPropertyDescriptor(window, 'onstorage');" ++
        "report.windowOwnAccessor = !!wd && typeof wd.get === 'function' && wd.get.name === 'get onstorage';" ++
        "report.windowProtoClean = !Object.prototype.hasOwnProperty.call(Window.prototype, 'onclick');" ++
        "function holderDesc(name) {" ++
        "  var p = HTMLElement.prototype;" ++
        "  var d = null;" ++
        "  while (p && !d) {" ++
        "    d = Object.getOwnPropertyDescriptor(p, name);" ++
        "    if (!d) p = Object.getPrototypeOf(p);" ++
        "  }" ++
        "  return { proto: p, desc: d };" ++
        "}" ++
        "var onclick = holderDesc('onclick');" ++
        "report.elementGetterName = !!onclick.desc && onclick.desc.get.name === 'get onclick';" ++
        "var threw = false;" ++
        "try { onclick.desc.get.call(onclick.proto); } catch (e) { threw = e instanceof TypeError; }" ++
        "report.elementBrandThrows = threw;" ++
        "var enter = holderDesc('onmouseenter');" ++
        "report.lenientUndefined = enter.desc.get.call(enter.proto) === undefined;" ++
        "var el = document.getElementById('d');" ++
        "var elFired = 0;" ++
        "el.onclick = function () { elFired++; };" ++
        "el.dispatchEvent(new Event('click'));" ++
        "report.elementHandlerFired = elFired === 1;" ++
        "var f = function () {};" ++
        "document.body.onafterprint = f;" ++
        "report.bodyForwardsAfterprint = window.onafterprint === f;" ++
        "var g = function () {};" ++
        "window.onafterprint = g;" ++
        "report.bodyReadsWindowState = document.body.onafterprint === g;" ++
        "var arrow = () => 0;" ++
        "window.onblur = arrow;" ++
        "report.arrowHandlerIdentity = window.onblur === arrow && document.body.onblur === arrow;" ++
        "var compiled = new Function('event', 'return 1');" ++
        "window.onblur = compiled;" ++
        "report.compiledHandlerIdentity = window.onblur === compiled;" ++
        "window.onblur = null;" ++
        "document.body.setAttribute('onresize', 'return');" ++
        "report.contentAttrForwardIdentity = typeof window.onresize === 'function' && window.onresize === document.body.onresize && window.onresize === window.onresize;" ++
        "window.onresize = null;" ++
        "document.body.removeAttribute('onresize');" ++
        "var onerrorRuns = 0;" ++
        "window.onerror = function () { onerrorRuns++; throw new Error('nested'); };" ++
        "var el2 = document.getElementById('d');" ++
        "el2.addEventListener('click', function () { throw new Error('outer'); });" ++
        "el2.dispatchEvent(new Event('click'));" ++
        "report.nestedOnerrorBounded = onerrorRuns <= 2;" ++
        "window.onerror = null;" ++
        "var ptrFired = 0;" ++
        "window.onpointerdown = function () { ptrFired++; };" ++
        "window.dispatchEvent(new Event('pointerdown'));" ++
        "report.windowPointerHandlerFired = ptrFired === 1;" ++
        "globalThis.__ehReport = report;" ++
        "document.getElementById('status').textContent = 'done';" ++
        "</script></body></html>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = globalThis.__ehReport;" ++
            "return !!r && " ++
            "r.documentHandlerFired === true && " ++
            "r.windowHandlerFired === true && " ++
            "r.windowOwnAccessor === true && " ++
            "r.windowProtoClean === true && " ++
            "r.elementGetterName === true && " ++
            "r.elementBrandThrows === true && " ++
            "r.lenientUndefined === true && " ++
            "r.elementHandlerFired === true && " ++
            "r.bodyForwardsAfterprint === true && " ++
            "r.bodyReadsWindowState === true && " ++
            "r.arrowHandlerIdentity === true && " ++
            "r.compiledHandlerIdentity === true && " ++
            "r.contentAttrForwardIdentity === true && " ++
            "r.nestedOnerrorBounded === true && " ++
            "r.windowPointerHandlerFired === true;" ++
            "})()",
        );
    }

    // Subtest B: EventTarget methods bridge native AbortSignal receivers
    if (ok) {
        ok = client.setContent("<!doctype html><html><body></body></html>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const controller = new AbortController();" ++
            "const originalAdd = EventTarget.prototype.addEventListener;" ++
            "const remove = EventTarget.prototype.removeEventListener;" ++
            "let patchedCalls = 0;" ++
            "EventTarget.prototype.addEventListener = function(type, listener, options) {" ++
            "  patchedCalls++;" ++
            "  return originalAdd.call(this, type, listener, options);" ++
            "};" ++
            "const add = EventTarget.prototype.addEventListener;" ++
            "const calls = [];" ++
            "const retained = () => { calls.push('retained'); };" ++
            "const removed = () => { calls.push('removed'); };" ++
            "add.call(controller.signal, 'abort', retained, { once: true });" ++
            "add.call(controller.signal, 'abort', removed);" ++
            "remove.call(controller.signal, 'abort', removed);" ++
            "controller.abort();" ++
            "let wrongReceiverThrows = false;" ++
            "try { add.call({}, 'abort', retained); } catch { wrongReceiverThrows = true; }" ++
            "return calls.length === 1 && calls[0] === 'retained' && " ++
            "patchedCalls === 3 && wrongReceiverThrows === true && " ++
            "originalAdd.name === 'addEventListener' && originalAdd.length === 2 && " ++
            "remove.name === 'removeEventListener' && remove.length === 2;" ++
            "})()",
        );
    }

    // Subtest C: Boa preserves V8 event accessor descriptors
    if (ok) {
        ok = client.setContent("<!doctype html><html><body><button id=\"target\">click</button></body></html>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "document.addEventListener('click', (event) => {" ++
            "  const descriptor = Object.getOwnPropertyDescriptor(Event.prototype, 'currentTarget');" ++
            "  globalThis.__eventDescriptorReport = {" ++
            "    getter: typeof (descriptor && descriptor.get)," ++
            "    hasValue: Object.prototype.hasOwnProperty.call(descriptor, 'value')," ++
            "    currentTarget: !!(descriptor && descriptor.get && descriptor.get.call(event) === document)" ++
            "  };" ++
            "});" ++
            "document.getElementById('target').click();" ++
            "const r = globalThis.__eventDescriptorReport;" ++
            "return !!r && r.getter === 'function' && r.hasValue === false && r.currentTarget === true;" ++
            "})()",
        );
    }
    recordCase(res, "event-handler-idl", ok);
}

// 3. event-target-instance-listeners
fn runEventTargetInstanceListeners(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><html><body><script>" ++
        "const out = {};" ++
        "{" ++
        "  const a = new EventTarget(), b = new EventTarget();" ++
        "  let hitsA = 0, hitsB = 0, targetOk = false, thisOk = false;" ++
        "  a.addEventListener('x', function (e) { hitsA++; targetOk = e.target === a && e.currentTarget === a; thisOk = this === a; });" ++
        "  b.addEventListener('x', () => { hitsB++; });" ++
        "  b.dispatchEvent(new Event('x'));" ++
        "  out.bareAfterB = { hitsA, hitsB };" ++
        "  a.dispatchEvent(new Event('x'));" ++
        "  out.bareAfterA = { hitsA, hitsB, targetOk, thisOk };" ++
        "  a.removeEventListener('x', () => {});" ++
        "  a.dispatchEvent(new Event('x'));" ++
        "  out.bareHitsAfterNoopRemove = hitsA;" ++
        "}" ++
        "(async () => {" ++
        "  const blob = new Blob(['kitesurf']);" ++
        "  const others = ['readAsText', 'readAsDataURL', 'readAsArrayBuffer', 'readAsBinaryString'].map((m) => {" ++
        "    const r = new FileReader(); r[m](blob); return r;" ++
        "  });" ++
        "  const reader = new FileReader();" ++
        "  const seen = [];" ++
        "  let waitingFor = null;" ++
        "  const handler = (e) => {" ++
        "    seen.push((waitingFor ? '' : 'STRAY:') + e.type);" ++
        "    if (waitingFor && waitingFor.type === e.type) { const res = waitingFor.resolve; waitingFor = null; res(); }" ++
        "  };" ++
        "  reader.addEventListener('loadstart', handler);" ++
        "  reader.addEventListener('loadend', handler);" ++
        "  const waitFor = (type) => new Promise((resolve) => { waitingFor = { type, resolve }; });" ++
        "  reader.readAsArrayBuffer(blob);" ++
        "  await waitFor('loadstart');" ++
        "  const resultDuringLoadstart = reader.result;" ++
        "  await waitFor('loadend');" ++
        "  reader.readAsArrayBuffer(blob);" ++
        "  await waitFor('loadstart');" ++
        "  const resultDuringSecondLoadstart = reader.result;" ++
        "  await waitFor('loadend');" ++
        "  await new Promise((r) => setTimeout(r, 30));" ++
        "  out.fileReader = { seen, resultDuringLoadstart, resultDuringSecondLoadstart, othersDone: others.every((r) => r.readyState === 2) };" ++
        "  window.__out = out;" ++
        "})();" ++
        "</script></body></html>",
    );
    if (ok) {
        ok = client.evalTrue(
            "new Promise((resolve) => {" ++
            "  let tries = 0;" ++
            "  const check = () => {" ++
            "    if (window.__out) {" ++
            "      const r = window.__out;" ++
            "      const pass = r.bareAfterB.hitsA === 0 && r.bareAfterB.hitsB === 1 && " ++
            "        r.bareAfterA.hitsA === 1 && r.bareAfterA.hitsB === 1 && " ++
            "        r.bareAfterA.targetOk === true && r.bareAfterA.thisOk === true && " ++
            "        r.bareHitsAfterNoopRemove === 2 && " ++
            "        r.fileReader.seen.join(',') === 'loadstart,loadend,loadstart,loadend' && " ++
            "        r.fileReader.resultDuringLoadstart === null && " ++
            "        r.fileReader.resultDuringSecondLoadstart === null && " ++
            "        r.fileReader.othersDone === true;" ++
            "      resolve(pass);" ++
            "      return;" ++
            "    }" ++
            "    if (++tries > 200) { resolve(false); return; }" ++
            "    setTimeout(check, 10);" ++
            "  };" ++
            "  check();" ++
            "})",
        );
    }
    recordCase(res, "event-target-instance-listeners", ok);
}

// 4. form-controls-named-item
fn runFormControlsNamedItem(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><html><body>" ++
        "<form id=\"f\">" ++
        "  <input type=\"radio\" name=\"r\" value=\"a\"><input type=\"radio\" name=\"r\" value=\"b\" checked>" ++
        "  <input id=\"solo\" name=\"t\">" ++
        "</form>" ++
        "<script>" ++
        "  (function () {" ++
        "    var els = document.getElementById('f').elements;" ++
        "    var viaMethod = els.namedItem('r');" ++
        "    var viaProperty = els.r;" ++
        "    var radios = document.querySelectorAll('[name=r]');" ++
        "    var methodValue = viaMethod.value;" ++
        "    var described = Object.getOwnPropertyDescriptor(els, 'r').value;" ++
        "    var descriptor = [described instanceof RadioNodeList, described.length, described.value];" ++
        "    viaMethod.value = 'a';" ++
        "    var afterMethodSet = [radios[0].checked, viaMethod.value];" ++
        "    viaProperty.value = 'b';" ++
        "    var afterPropertySet = [radios[1].checked, viaProperty.value];" ++
        "    var strictIndexWrite = (function () {" ++
        "      'use strict';" ++
        "      try { viaMethod[0] = null; return 'none'; } catch (e) { return e.constructor.name; }" ++
        "    })();" ++
        "    viaMethod.pageProp = 1;" ++
        "    globalThis.__namedReport = {" ++
        "      method: [viaMethod instanceof RadioNodeList, viaMethod.length, methodValue]," ++
        "      property: [viaProperty instanceof RadioNodeList, viaProperty.length]," ++
        "      descriptor: descriptor," ++
        "      set: [afterMethodSet, afterPropertySet, strictIndexWrite, viaMethod.pageProp," ++
        "        Object.keys(viaMethod).indexOf('pageProp') >= 0]," ++
        "      single: [els.namedItem('solo') === document.getElementById('solo')," ++
        "        els.namedItem('t') === document.getElementById('solo'), els.namedItem('none')]," ++
        "      own: Object.prototype.hasOwnProperty.call(HTMLFormControlsCollection.prototype, 'namedItem')" ++
        "    };" ++
        "  })();" ++
        "</script></body></html>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = globalThis.__namedReport;" ++
            "return !!r && " ++
            "r.method[0] === true && r.method[1] === 2 && r.method[2] === 'b' && " ++
            "r.property[0] === true && r.property[1] === 2 && " ++
            "r.descriptor[0] === true && r.descriptor[1] === 2 && r.descriptor[2] === 'b' && " ++
            "r.set[0][0] === true && r.set[0][1] === 'a' && " ++
            "r.set[1][0] === true && r.set[1][1] === 'b' && " ++
            "r.set[2] === 'TypeError' && r.set[3] === 1 && r.set[4] === true && " ++
            "r.single[0] === true && r.single[1] === true && r.single[2] === null && " ++
            "r.own === true;" ++
            "})()",
        );
    }
    recordCase(res, "form-controls-named-item", ok);
}

// 5. form-named-properties
fn runFormNamedProperties(client: *DirectCdpClient, res: *SuiteResult) {
    // Subtest 1: named controls override form own members (v8 & boa)
    let ok = client.setContent(
        "<!doctype html><title>t</title>" ++
        "<form id=\"f\"><input name=\"id\" value=\"1\" disabled><input name=\"action\"><input name=\"method\"></form>" ++
        "<input form=\"f\" name=\"outside\">" ++
        "<form id=\"g\"><input name=\"quantity\"></form>" ++
        "<script>" ++
        "var PROBE = function (realm) {" ++
        "  'use strict';" ++
        "  var f = document.getElementById('f');" ++
        "  var tag = function (v) { return v && v.tagName ? v.tagName + ':' + v.getAttribute('name') : typeof v; };" ++
        "  f.id.disabled = false;" ++
        "  (window.__forms = window.__forms || {})[realm] = {" ++
        "    id: tag(f.id)," ++
        "    action: tag(f.action)," ++
        "    method: tag(f.method)," ++
        "    byIndex: tag(f[0])," ++
        "    attribute: f.getAttribute('id')," ++
        "    elements: f.elements.length," ++
        "    submit: typeof f.submit," ++
        "    plain: tag(document.getElementById('g').id) + ':' + document.getElementById('g').id," ++
        "    enabled: !f.id.disabled" ++
        "  };" ++
        "};" ++
        "PROBE('v8');" ++
        "var s = document.createElement('script');" ++
        "s.textContent = '(' + PROBE.toString() + ')(\"boa\");';" ++
        "document.head.appendChild(s);" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const check = (o) => !!o && o.id === 'INPUT:id' && o.action === 'INPUT:action' && " ++
            "  o.method === 'INPUT:method' && o.byIndex === 'INPUT:id' && o.attribute === 'f' && " ++
            "  o.elements === 4 && o.submit === 'function' && o.plain === 'string:g' && o.enabled === true;" ++
            "return !!window.__forms && check(window.__forms.v8) && check(window.__forms.boa);" ++
            "})()",
        );
    }

    // Subtest 2: engine form algorithms ignore the named-control override
    if (ok) {
        ok = client.setContent(
            "<!doctype html><title>t</title>" ++
            "<form id=\"r\"><input name=\"q\" value=\"orig\"><input id=\"reset-click\" type=\"reset\" name=\"reset\"></form>" ++
            "<form id=\"s\"><input name=\"q\" value=\"orig\"><input id=\"reset-js\" type=\"reset\" name=\"reset\"></form>" ++
            "<form id=\"e\"><input name=\"a\" value=\"1\"><input name=\"elements\" value=\"2\"></form>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "document.querySelector('#r input[name=q]').value = 'changed';" ++
            "document.querySelector('#s input[name=q]').value = 'changed';" ++
            "const s = document.getElementById('s');" ++
            "s.addEventListener('reset', (e) => { globalThis.__resetTarget = e.target === s; });" ++
            "document.getElementById('reset-click').click();" ++
            "document.getElementById('reset-js').click();" ++
            "const form = document.getElementById('e');" ++
            "const fd = [...new FormData(form).entries()].map(([k, v]) => k + '=' + String(v)).join(',');" ++
            "return document.querySelector('#r input[name=q]').value === 'orig' && " ++
            "document.querySelector('#s input[name=q]').value === 'orig' && " ++
            "fd === 'a=1,elements=2' && globalThis.__resetTarget === true;" ++
            "})()",
        );
    }

    // Subtest 3: a form with a control named elements submits all its fields
    if (ok) {
        ok = client.setContent(
            "<!doctype html><form id=\"e\"><input name=\"a\" value=\"1\"><input name=\"elements\" value=\"2\"><button id=\"go\">go</button></form>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const form = document.getElementById('e');" ++
            "const qs = new URLSearchParams(new FormData(form)).toString();" ++
            "return qs === 'a=1&elements=2';" ++
            "})()",
        );
    }

    // Subtest 4: controls named after tree members do not break engine walks
    if (ok) {
        ok = client.setContent(
            "<!doctype html><title>t</title><div id=\"host\"><form id=\"f\">" ++
            "<input name=\"parentNode\" value=\"x\"><input name=\"firstChild\"><input name=\"nextSibling\">" ++
            "</form></div>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const form = document.getElementById('f');" ++
            "const host = document.getElementById('host');" ++
            "let insert = '';" ++
            "try { form.appendChild(host); } catch (e) { insert = e.name; }" ++
            "const entries = [...new FormData(form).entries()].map(([k, v]) => k + '=' + String(v)).join(',');" ++
            "return entries === 'parentNode=x,firstChild=,nextSibling=' && " ++
            "insert === 'HierarchyRequestError' && form.parentNode === host && " ++
            "(form.firstChild && form.firstChild.tagName) === 'INPUT';" ++
            "})()",
        );
    }

    // Subtest 5: numeric names do not override form indices
    if (ok) {
        ok = client.setContent(
            "<!doctype html><title>t</title><form id=\"f\"><input name=\"first\"><input name=\"0\"><input name=\"5\"></form>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const form = document.getElementById('f');" ++
            "return form[0] === form.elements[0] && form[5] === undefined;" ++
            "})()",
        );
    }

    // Subtest 6: detached forms keep externally associated controls
    if (ok) {
        ok = client.setContent("<!doctype html><title>t</title>");
    }
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const doc = document.implementation.createHTMLDocument('t');" ++
            "const form = doc.createElement('form');" ++
            "form.id = 'f';" ++
            "const input = doc.createElement('input');" ++
            "input.name = 'q';" ++
            "input.value = 'x';" ++
            "input.setAttribute('form', 'f');" ++
            "doc.body.appendChild(form);" ++
            "doc.body.appendChild(input);" ++
            "return form.ownerDocument === doc && input.form === form && " ++
            "form.elements.length === 1 && new FormData(form).get('q') === 'x';" ++
            "})()",
        );
    }
    recordCase(res, "form-named-properties", ok);
}

// 6. hostile-global-timers
fn runHostileGlobalTimers(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = true;
    const p1 = client.send("Page.enable", "{}") catch {
        ok = false;
        recordCase(res, "hostile-global-timers", false);
        return;
    };
    client.alloc.free(p1);
    const p2 = client.send("Page.setLifecycleEventsEnabled", "{\"enabled\":true}") catch {
        ok = false;
        recordCase(res, "hostile-global-timers", false);
        return;
    };
    client.alloc.free(p2);

    ok = client.navigate(
        "data:text/html,<!doctype html><html><head><meta charset=\"utf-8\"><title>hostile timers</title>" ++
        "<script>(function(){" ++
        "globalThis.__ks_hostileDropped = 0;" ++
        "globalThis.setTimeout = function(){ globalThis.__ks_hostileDropped++; return 0; };" ++
        "globalThis.setInterval = function(){ return 0; };" ++
        "globalThis.clearTimeout = function(){};" ++
        "globalThis.clearInterval = function(){};" ++
        "document.title = 'HOSTILE_TIMERS_INSTALLED';" ++
        "})();</script></head><body><h1 id=\"h\">hostile timers</h1></body></html>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "return document.title === 'HOSTILE_TIMERS_INSTALLED' && globalThis.__ks_hostileDropped === 0;" ++
            "})()",
        );
    }
    recordCase(res, "hostile-global-timers", ok);
}

// 7. html-element-chain
fn runHtmlElementChain(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><html><body><div id=d></div><span id=s></span>" ++
        "<script>" ++
        "  (function () {" ++
        "    HTMLElement.prototype.__ksPatched = function () { return this.localName; };" ++
        "    var d = document.getElementById('d');" ++
        "    var s = document.getElementById('s');" ++
        "    class Custom extends HTMLElement {}" ++
        "    customElements.define('x-chain', Custom);" ++
        "    var c = document.createElement('x-chain');" ++
        "    globalThis.__chainReport = {" ++
        "      objectChain: Object.getPrototypeOf(HTMLDivElement) === HTMLElement," ++
        "      prototypeChain: Object.getPrototypeOf(HTMLDivElement.prototype) === HTMLElement.prototype," ++
        "      patchReachesParsed: typeof d.__ksPatched === 'function' ? d.__ksPatched() : null," ++
        "      divIsDiv: d instanceof HTMLDivElement," ++
        "      spanIsDiv: s instanceof HTMLDivElement," ++
        "      divIsHTMLElement: d instanceof HTMLElement," ++
        "      customIsCustom: c instanceof Custom," ++
        "      customIsHTMLElement: c instanceof HTMLElement" ++
        "    };" ++
        "  })();" ++
        "</script></body></html>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = globalThis.__chainReport;" ++
            "return !!r && r.objectChain === true && r.prototypeChain === true && " ++
            "r.patchReachesParsed === 'div' && r.divIsDiv === true && " ++
            "r.spanIsDiv === false && r.divIsHTMLElement === true && " ++
            "r.customIsCustom === true && r.customIsHTMLElement === true;" ++
            "})()",
        );
    }
    recordCase(res, "html-element-chain", ok);
}

// 8. no-set-immediate
fn runNoSetImmediate(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><script>globalThis.__seen = [typeof setImmediate, typeof clearImmediate, 'setImmediate' in globalThis].join();</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "return globalThis.__seen === 'undefined,undefined,false' && " ++
            "[typeof setImmediate, typeof clearImmediate].join() === 'undefined,undefined';" ++
            "})()",
        );
    }
    recordCase(res, "no-set-immediate", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runEvaluateNativeThrow(&client, res);
    runEventHandlerIdl(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runEventTargetInstanceListeners(&client, res);
    runFormControlsNamedItem(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runFormNamedProperties(&client, res);
    runHostileGlobalTimers(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runHtmlElementChain(&client, res);
    runNoSetImmediate(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 7 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
