// test/e2e/cp/test_direct_cdp_e2e_batch2.cp
// Pure CP Multi-Threaded Direct-to-Kernel CDP E2E Test Suite - Batch 2 (4 worker threads)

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

// 1. iframe-load-order: HTML DOMParser keeps a leading processing instruction as a comment
fn runIframeLoadOrderPiComment(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><html><body></body></html>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const parsed = new DOMParser().parseFromString('<?xml version=\"1.0\">Hi', 'text/html');" ++
            "const children = Array.from(parsed.childNodes);" ++
            "const comment = children[0];" ++
            "if (!comment) return false;" ++
            "comment.nodeValue = 'changed comment';" ++
            "return children.length === 2 && " ++
            "children[0].nodeType === 8 && " ++
            "children[0].nodeName === '#comment' && " ++
            "children[0].nodeValue === 'changed comment' && " ++
            "children[1].nodeType === 1 && " ++
            "children[1].nodeName === 'HTML' && " ++
            "children[1].nodeValue === null && " ++
            "comment.nodeValue === 'changed comment';" ++
            "})()",
        );
    }
    recordCase(res, "iframe-load-order-pi-comment", ok);
}

// 2. options-collection-interface
fn runOptionsCollectionInterface(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<select id=\"s\"><option>a</option><option selected>b</option></select>" ++
        "<script>" ++
        "(function () {" ++
        "  var s = document.getElementById('s');" ++
        "  var options = s.options;" ++
        "  var proto = HTMLOptionsCollection.prototype;" ++
        "  var before = options.selectedIndex;" ++
        "  options.selectedIndex = 0;" ++
        "  Object.getOwnPropertyDescriptor(proto, 'length').set.call(options, 3);" ++
        "  globalThis.__optionsReport = {" ++
        "    iface: [options instanceof HTMLOptionsCollection," ++
        "      Object.getPrototypeOf(proto) === HTMLCollection.prototype," ++
        "      Object.prototype.toString.call(options), typeof proto.add, proto.add.length]," ++
        "    selectedIndex: [before, s.selectedIndex, options.selectedIndex]," ++
        "    length: [s.length, options.length]" ++
        "  };" ++
        "})();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const r = globalThis.__optionsReport;" ++
            "if (!r) return false;" ++
            "return r.iface[0] === true && r.iface[1] === true && " ++
            "r.iface[2] === '[object HTMLOptionsCollection]' && " ++
            "r.iface[3] === 'function' && r.iface[4] === 1 && " ++
            "r.selectedIndex[0] === 1 && r.selectedIndex[1] === 0 && r.selectedIndex[2] === 0 && " ++
            "r.length[0] === 3 && r.length[1] === 3;" ++
            "})()",
        );
    }
    recordCase(res, "options-collection-interface", ok);
}

// 3. range-contextual-fragment: full 1:1 port
fn runRangeContextualFragment(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<table><tbody id=tb></tbody></table><div id=d>text</div><template id=tpl></template><svg id=sv></svg>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(async function(){" ++
            "function fragmentAt(node, markup) {" ++
            "  var r = document.createRange();" ++
            "  r.setStart(node, 0);" ++
            "  return r.createContextualFragment(markup);" ++
            "}" ++
            "function firstName(fragment) {" ++
            "  return fragment.firstChild ? fragment.firstChild.nodeName : null;" ++
            "}" ++
            "var tpl = document.getElementById('tpl');" ++
            "var tplFrag = fragmentAt(tpl, '<b>x</b>');" ++
            "var tplOk = tplFrag.childNodes.length === 1 && firstName(tplFrag) === 'B' && " ++
            "  firstName(fragmentAt(tpl, '<tr><td>x</td></tr>')) === 'TR';" ++
            "var constructed = 0;" ++
            "customElements.define('x-probe', class extends HTMLElement {" ++
            "  constructor() { super(); constructed++; }" ++
            "});" ++
            "var probe = document.body.appendChild(document.createElement('x-probe'));" ++
            "var created = constructed;" ++
            "var ceFrag = fragmentAt(probe, '<i>c</i>');" ++
            "var ceOk = created === 1 && constructed === 1 && firstName(ceFrag) === 'I';" ++
            "var tb = document.getElementById('tb');" ++
            "var hooked = [];" ++
            "function hookMethod(obj, name) {" ++
            "  var owner = obj;" ++
            "  while (owner && !Object.prototype.hasOwnProperty.call(owner, name)) {" ++
            "    owner = Object.getPrototypeOf(owner);" ++
            "  }" ++
            "  var orig = owner[name];" ++
            "  owner[name] = function () {" ++
            "    hooked.push(name);" ++
            "    return orig.apply(this, arguments);" ++
            "  };" ++
            "  return function () { owner[name] = orig; };" ++
            "}" ++
            "var unhooks = [" ++
            "  hookMethod(document.createDocumentFragment(), 'querySelectorAll')," ++
            "  hookMethod(document.body, 'getAttribute')," ++
            "  hookMethod(document, 'getElementById')" ++
            "];" ++
            "var origCreateElementNS = document.createElementNS;" ++
            "var origCreateFragment = document.createDocumentFragment;" ++
            "var innerHTMLDesc = Object.getOwnPropertyDescriptor(Element.prototype, 'innerHTML');" ++
            "document.createElementNS = function () {" ++
            "  hooked.push('createElementNS');" ++
            "  return origCreateElementNS.apply(this, arguments);" ++
            "};" ++
            "document.createDocumentFragment = function () {" ++
            "  hooked.push('createDocumentFragment');" ++
            "  return origCreateFragment.apply(this, arguments);" ++
            "};" ++
            "Object.defineProperty(Element.prototype, 'innerHTML', {" ++
            "  configurable: true," ++
            "  get: innerHTMLDesc.get," ++
            "  set: function (v) { hooked.push('innerHTML'); innerHTMLDesc.set.call(this, v); }" ++
            "});" ++
            "var hookFirst = null;" ++
            "try {" ++
            "  hookFirst = firstName(fragmentAt(tb, '<tr id=hk><td>h</td></tr>'));" ++
            "} finally {" ++
            "  unhooks.forEach(function (unhook) { unhook(); });" ++
            "  document.createElementNS = origCreateElementNS;" ++
            "  document.createDocumentFragment = origCreateFragment;" ++
            "  Object.defineProperty(Element.prototype, 'innerHTML', innerHTMLDesc);" ++
            "}" ++
            "var hooksOk = hooked.length === 0 && hookFirst === 'TR';" ++
            "var idFrag = fragmentAt(document.body, '<p id=cfp>x</p>');" ++
            "var idTarget = idFrag.firstChild;" ++
            "document.body.appendChild(idFrag);" ++
            "var namedGlobalOk = window.cfp === idTarget;" ++
            "var demands = 0;" ++
            "var ksInternals = globalThis[Symbol.for('kitesurf.internals')];" ++
            "var origDemand = ksInternals ? ksInternals.demandFontOutlines : undefined;" ++
            "if (ksInternals) {" ++
            "  ksInternals.demandFontOutlines = function () {" ++
            "    demands++;" ++
            "    return origDemand ? origDemand.apply(this, arguments) : undefined;" ++
            "  };" ++
            "}" ++
            "try {" ++
            "  fragmentAt(document.body, '<svg><text x=0 y=10>Hi</text></svg>');" ++
            "  fragmentAt(document.getElementById('sv'), '<text x=0 y=10>Hi</text>');" ++
            "  fragmentAt(document.body, '<p>no svg text</p>');" ++
            "} finally {" ++
            "  if (ksInternals) ksInternals.demandFontOutlines = origDemand;" ++
            "}" ++
            "var fontDemandOk = !ksInternals || demands === 2;" ++
            "var tbodyOk = fragmentAt(document.getElementById('tb'), '<tr><td>x</td></tr>').firstChild.nodeName === 'TR';" ++
            "var divOk = fragmentAt(document.getElementById('d'), '<tr><td>x</td></tr>').firstChild.nodeName === '#text';" ++
            "var textOk = fragmentAt(document.getElementById('d').firstChild, '<b>t</b>').firstChild.nodeName === 'B';" ++
            "var docStartOk = fragmentAt(document, '<p>a</p>').firstChild.nodeName === 'P';" ++
            "var htmlStartOk = fragmentAt(document.documentElement, '<p>a</p>').firstChild.nodeName === 'P';" ++
            "var frag = fragmentAt(document.body, '<i>1</i>2');" ++
            "var shapeOk = (frag instanceof DocumentFragment) && frag.ownerDocument === document && " ++
            "  frag.childNodes.length === 2 && Range.prototype.createContextualFragment.length === 1;" ++
            "var nullOk = fragmentAt(document.body, null).textContent === 'null';" ++
            "document.body.appendChild(fragmentAt(document.body, '<script>window.__fragRan = 1</' + 'script>'));" ++
            "var div = document.createElement('div');" ++
            "div.innerHTML = '<script>window.__innerRan = 1</' + 'script>';" ++
            "document.body.appendChild(div);" ++
            "await new Promise(function(r){ setTimeout(r, 50); });" ++
            "var scriptsOk = window.__fragRan === 1 && window.__innerRan === undefined;" ++
            "return tplOk && ceOk && hooksOk && namedGlobalOk && fontDemandOk && " ++
            "  tbodyOk && divOk && textOk && docStartOk && htmlStartOk && shapeOk && nullOk && scriptsOk;" ++
            "})()",
        );
    }
    recordCase(res, "range-contextual-fragment", ok);
}

// 4. inline-box-baseline-shift (lines 1-80)
fn runInlineBoxBaselineShift(client: *DirectCdpClient, res: *SuiteResult) {
    * = client.setViewport(1280, 720);
    let ok1 = client.setContent(
        "<body style=\"margin:0;font:20px/30px sans-serif\">" ++
        "<div>" ++
        "<span id=\"ref\" style=\"display:inline-block;width:10px;height:10px\"></span>" ++
        "<span id=\"len\" style=\"display:inline-block;width:10px;height:10px;vertical-align:6px\"></span>" ++
        "<span id=\"pct\" style=\"display:inline-block;width:10px;height:10px;vertical-align:20%\"></span>" ++
        "<span id=\"sup\" style=\"display:inline-block;width:10px;height:10px;vertical-align:super\"></span>" ++
        "<span id=\"sub\" style=\"display:inline-block;width:10px;height:10px;vertical-align:sub\"></span>" ++
        "<span id=\"neg\" style=\"display:inline-block;width:10px;height:10px;vertical-align:-4px\"></span>" ++
        "</div>" ++
        "<div id=\"flat\" style=\"line-height:20px\">x<span style=\"display:inline-block\">2</span></div>" ++
        "<div id=\"raised\" style=\"line-height:20px\">x<span style=\"display:inline-block;vertical-align:30px\">2</span></div>" ++
        "<div id=\"lowered\" style=\"line-height:20px\">x<span style=\"display:inline-block;vertical-align:-30px\">2</span></div>",
    );
    if (ok1) {
        ok1 = client.evalTrue(
            "(function(){" ++
            "const rect = (id) => document.getElementById(id).getBoundingClientRect();" ++
            "const ref = rect('ref').top;" ++
            "const raisedBy = (id) => ref - rect(id).top;" ++
            "return raisedBy('len') === 6 && " ++
            "raisedBy('pct') === 6 && " ++
            "Math.abs(raisedBy('sup') - 7.67) < 0.5 && " ++
            "raisedBy('sub') === -5 && " ++
            "raisedBy('neg') === -4 && " ++
            "(rect('raised').height - rect('flat').height) === 30 && " ++
            "(rect('lowered').height - rect('flat').height) === 30;" ++
            "})()",
        );
    }

    let ok2 = client.setContent(
        "<body style=\"margin:0;font:20px sans-serif\"><div id=\"tight\" style=\"line-height:8px;width:40px\">text text</div>",
    );
    if (ok2) {
        ok2 = client.evalTrue(
            "document.getElementById('tight').getBoundingClientRect().height === 16",
        );
    }

    let ok3 = client.setContent(
        "<body style=\"margin:0;font:16px/20px sans-serif\"><div id=\"line\">" ++
        "<span id=\"ref\" style=\"display:inline-block;width:10px;height:10px\"></span>" ++
        "<span id=\"up\" style=\"display:inline-block;width:10px;height:10px;vertical-align:30px\"></span>" ++
        "</div>",
    );
    if (ok3) {
        ok3 = client.evalTrue(
            "(function(){" ++
            "const line = document.getElementById('line').getBoundingClientRect();" ++
            "const ref = document.getElementById('ref').getBoundingClientRect();" ++
            "const up = document.getElementById('up').getBoundingClientRect();" ++
            "return (up.top - line.top) === 0 && (ref.top - line.top) === 30;" ++
            "})()",
        );
    }

    let ok4 = client.setContent(
        "<body style=\"margin:0;font:16px/20px sans-serif\"><div id=\"d\">x<span id=\"b\" style=\"display:inline-block;width:10px;height:40px;vertical-align:-10px\"></span></div>",
    );
    if (ok4) {
        ok4 = client.evalTrue(
            "(function(){" ++
            "const d = document.getElementById('d').getBoundingClientRect();" ++
            "const b = document.getElementById('b').getBoundingClientRect();" ++
            "return d.height === 40 && (b.top - d.top) === 0;" ++
            "})()",
        );
    }

    let ok5 = client.setContent(
        "<body style=\"margin:0;font:20px/30px sans-serif\"><div>" ++
        "<span id=\"ref\" style=\"display:inline-block;width:10px;height:10px\"></span>" ++
        "<span id=\"b\" style=\"display:inline-block;width:10px;height:10px\"></span>" ++
        "</div>",
    );
    if (ok5) {
        ok5 = client.evalTrue(
            "(function(){" ++
            "const top = (id) => document.getElementById(id).getBoundingClientRect().top;" ++
            "const before = top('ref') - top('b');" ++
            "const b = document.getElementById('b');" ++
            "b.style.verticalAlign = '6px';" ++
            "const after = top('ref') - top('b');" ++
            "return before === 0 && after === 6;" ++
            "})()",
        );
    }

    recordCase(res, "inline-box-baseline-shift", ok1 && ok2 && ok3 && ok4 && ok5);
}

// 5. inline-svg-vertical-align (lines 1-50)
fn runInlineSvgVerticalAlign(client: *DirectCdpClient, res: *SuiteResult) {
    * = client.setViewport(1280, 720);
    let ok = client.setContent(
        "<style>" ++
        "body { margin: 0; font: 20px/28px sans-serif; }" ++
        ".row { margin: 20px; }" ++
        "svg { width: 16px; height: 16px; }" ++
        ".middle { vertical-align: middle; }" ++
        ".baseline { vertical-align: baseline; }" ++
        ".large { font-size: 40px; }" ++
        ".nested-parent { font-size: 40px; }" ++
        "</style>" ++
        "<div id=text class=row>text <svg id=text-middle class=middle viewBox=\"0 0 16 16\"></svg><svg id=text-baseline class=baseline viewBox=\"0 0 16 16\"></svg></div>" ++
        "<div id=icon class=row><svg id=icon-middle class=middle viewBox=\"0 0 16 16\"></svg><svg id=icon-baseline class=baseline viewBox=\"0 0 16 16\"></svg></div>" ++
        "<div id=mixed class=row><span class=large>large</span><svg id=mixed-middle class=middle viewBox=\"0 0 16 16\"></svg><svg id=mixed-baseline class=baseline viewBox=\"0 0 16 16\"></svg></div>" ++
        "<div id=nested class=row><span class=nested-parent><svg id=nested-middle class=middle viewBox=\"0 0 16 16\"></svg><svg id=nested-baseline class=baseline viewBox=\"0 0 16 16\"></svg></span></div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const middleMinusBaseline = (name) => {" ++
            "  const middle = document.querySelector('#' + name + '-middle').getBoundingClientRect();" ++
            "  const baseline = document.querySelector('#' + name + '-baseline').getBoundingClientRect();" ++
            "  return middle.top - baseline.top;" ++
            "};" ++
            "const t = middleMinusBaseline('text');" ++
            "const i = middleMinusBaseline('icon');" ++
            "const m = middleMinusBaseline('mixed');" ++
            "const n = middleMinusBaseline('nested');" ++
            "return t > 0 && Math.abs(t - i) < 0.5 && Math.abs(t - m) < 0.5 && Math.abs(n - t) > 0.5;" ++
            "})()",
        );
    }
    recordCase(res, "inline-svg-vertical-align", ok);
}

// 6. web-animations: paused animations compute the values Chrome computes
fn runWebAnimationsPaused(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "const mk = () => { const d = document.createElement('div'); document.body.appendChild(d); return d; };" ++
        "const probe = (kf, opts, t) => {" ++
        "  const el = mk(); const a = el.animate(kf, opts); a.pause(); a.currentTime = t;" ++
        "  const cs = getComputedStyle(el);" ++
        "  return { color: cs.color, opacity: cs.opacity, width: cs.width, ps: a.playState, ct: a.currentTime," ++
        "    prog: a.effect.getComputedTiming().progress };" ++
        "};" ++
        "window.__probes = {" ++
        "  xlike: probe({ color: ['#4a8e2c', '#c3d1f0'], transform: ['rotate(0deg)', 'rotate(217deg)']," ++
        "    easing: 'cubic-bezier(0.25,0.1,0.6,0.9)' }, 4096, 2050)," ++
        "  opacityMid: probe([{ opacity: 0 }, { opacity: 1 }], { duration: 1000, easing: 'ease-in' }, 300)," ++
        "  widthKeyframes: probe([{ width: '10px' }, { width: '50px', offset: 0.25 }, { width: '110px' }], 1000, 500)," ++
        "  beforeNoFill: probe({ opacity: [0.2, 0.8] }, { duration: 1000, delay: 500 }, 100)," ++
        "  beforeBackwards: probe({ opacity: [0.2, 0.8] }, { duration: 1000, delay: 500, fill: 'backwards' }, 100)," ++
        "  alternate: probe({ opacity: [0, 1] }, { duration: 1000, iterations: 3, direction: 'alternate' }, 1250)," ++
        "  afterForwards: probe({ opacity: [0, 1] }, { duration: 1000, fill: 'forwards' }, 5000)" ++
        "};" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const g = window.__probes;" ++
            "if (!g) return false;" ++
            "const x = g.xlike;" ++
            "const om = g.opacityMid;" ++
            "const wk = g.widthKeyframes;" ++
            "const bnf = g.beforeNoFill;" ++
            "const bb = g.beforeBackwards;" ++
            "const alt = g.alternate;" ++
            "const af = g.afterForwards;" ++
            "return x.color === 'rgb(144, 180, 157)' && x.opacity === '1' && typeof x.width === 'string' && x.ps === 'paused' && x.ct === 2050 && x.prog === 0.50048828125 && " ++
            "om.color === 'rgb(0, 0, 0)' && om.opacity === '0.129577' && typeof om.width === 'string' && om.ps === 'paused' && om.ct === 300 && Math.abs(om.prog - 0.12957676074547098) < 5e-7 && " ++
            "wk.color === 'rgb(0, 0, 0)' && wk.opacity === '1' && wk.width === '70px' && wk.ps === 'paused' && wk.ct === 500 && wk.prog === 0.5 && " ++
            "bnf.color === 'rgb(0, 0, 0)' && bnf.opacity === '1' && typeof bnf.width === 'string' && bnf.ps === 'paused' && bnf.ct === 100 && bnf.prog === null && " ++
            "bb.color === 'rgb(0, 0, 0)' && bb.opacity === '0.2' && typeof bb.width === 'string' && bb.ps === 'paused' && bb.ct === 100 && bb.prog === 0 && " ++
            "alt.color === 'rgb(0, 0, 0)' && alt.opacity === '0.75' && typeof alt.width === 'string' && alt.ps === 'paused' && alt.ct === 1250 && alt.prog === 0.75 && " ++
            "af.color === 'rgb(0, 0, 0)' && af.opacity === '1' && typeof af.width === 'string' && af.ps === 'paused' && af.ct === 5000 && af.prog === 1;" ++
            "})()",
        );
    }
    recordCase(res, "web-animations-paused", ok);
}

// 7. domparser-adoption-handle-privacy
fn runDomparserAdoptionHandlePrivacy(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<div id=\"host\"></div>");
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const host = document.getElementById('host');" ++
            "const forgedDom = { nodeInfo: () => ({ nodeType: 1, nodeName: 'SPAN', attributes: [] }) };" ++
            "const forged = { _dom: forgedDom, _id: -1, nodeType: 1 };" ++
            "let forgedError = '';" ++
            "try { Reflect.apply(host.appendChild, host, [forged]); } catch (error) { forgedError = error.name; }" ++
            "const parsed = new DOMParser().parseFromString('<b data-x=\"1\">hi</b>', 'text/html');" ++
            "const real = parsed.querySelector('b');" ++
            "const text = parsed.createTextNode('hi');" ++
            "const appended = host.appendChild(real);" ++
            "host.appendChild(text);" ++
            "return forged._dom === forgedDom && " ++
            "forgedError === 'TypeError' && " ++
            "typeof Reflect.get(real, '_dom') === 'undefined' && " ++
            "appended === real && " ++
            "real.getAttribute('data-x') === '1' && " ++
            "text.textContent === 'hi' && " ++
            "host.textContent === 'hihi';" ++
            "})()",
        );
    }
    recordCase(res, "domparser-adoption-handle-privacy", ok);
}

// 8. inline-span-white-space (lines 1-50)
fn runInlineSpanWhiteSpace(client: *DirectCdpClient, res: *SuiteResult) {
    * = client.setViewport(1280, 720);
    let ok = client.setContent(
        "<style>body { margin: 0; font: 16px/20px sans-serif } p { margin: 0; width: max-content }</style>" ++
        "<p id=plain>a b</p>" ++
        "<p id=leading>a<span> b</span></p>" ++
        "<p id=trailing><a>a </a>b</p>" ++
        "<p id=only-space><span>a</span><span> </span><span>b</span></p>" ++
        "<p id=glued>ab</p>" ++
        "<p id=collapsed><span>a </span><span> </span><span> b</span></p>" ++
        "<p id=edges><span> </span> a b <span> </span></p>" ++
        "<div style=\"width: 200px\"><p id=wrapped style=\"width: auto\"></p></div>" ++
        "<div style=\"display: grid; width: 200px; place-content: center\"><p id=grid style=\"width: auto\"></p></div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(function(){" ++
            "const sentence = 'aaaa bbbb cccc dddd eeee ffff gggg hhhh iiii jjjj kkkk llll';" ++
            "const perCharSpans = (text) => [...text].map((c) => '<span>' + c + '</span>').join('');" ++
            "document.getElementById('wrapped').innerHTML = perCharSpans(sentence);" ++
            "document.getElementById('grid').innerHTML = perCharSpans(sentence);" ++
            "const boxes = {};" ++
            "for (const p of document.querySelectorAll('p')) {" ++
            "  const r = p.getBoundingClientRect();" ++
            "  boxes[p.id] = { w: Math.round(r.width), h: Math.round(r.height) };" ++
            "}" ++
            "const plainW = boxes.plain.w;" ++
            "for (const id of ['leading', 'trailing', 'only-space', 'collapsed']) {" ++
            "  if (boxes[id].w !== plainW) return false;" ++
            "}" ++
            "if (!(plainW > boxes.glued.w)) return false;" ++
            "if (boxes.edges.w !== plainW) return false;" ++
            "for (const id of ['wrapped', 'grid']) {" ++
            "  if (!(boxes[id].w <= 200 && boxes[id].h >= 60)) return false;" ++
            "}" ++
            "return true;" ++
            "})()",
        );
    }
    recordCase(res, "inline-span-white-space", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runIframeLoadOrderPiComment(&client, res);
    runOptionsCollectionInterface(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runRangeContextualFragment(&client, res);
    runInlineBoxBaselineShift(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runInlineSvgVerticalAlign(&client, res);
    runWebAnimationsPaused(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDomparserAdoptionHandlePrivacy(&client, res);
    runInlineSpanWhiteSpace(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 2 Summary: {d} passed, {d} failed\n", .{ total_passed, total_failed });
    if (total_failed > 0) {
        std.process.exit(1);
    }
}
