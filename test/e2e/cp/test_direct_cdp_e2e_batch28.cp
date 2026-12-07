// test/e2e/cp/test_direct_cdp_e2e_batch28.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 28 (4-thread concurrent, 32MB stack)
// Covers 8 pure DOM/JS/Layout/CDP suites:
//   1. invalid-selector-throws.e2e.test.ts
//   2. domexception-binding-shape.e2e.test.ts
//   3. dommatrix-transform-string.e2e.test.ts
//   4. event-own-properties.e2e.test.ts
//   5. inner-text-getter.e2e.test.ts
//   6. pseudo-computed-style.e2e.test.ts
//   7. stylo-layout-misc-values.e2e.test.ts
//   8. svg-attribute-case.e2e.test.ts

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

// 1. invalid-selector-throws.e2e.test.ts
fn runInvalidSelectorThrows(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<div></div>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const t = (sel) => { try { document.querySelector(sel); return 'ok'; } catch (e) { return e.name; } };" ++
            "  return t('::before *') === 'SyntaxError' &&" ++
            "    t('::before::selection') === 'SyntaxError' &&" ++
            "    t('::selection.a') === 'SyntaxError' &&" ++
            "    t('::marker + div') === 'SyntaxError' &&" ++
            "    t('!!') === 'SyntaxError' &&" ++
            "    t('::before') === 'ok' &&" ++
            "    t('::selection') === 'ok' &&" ++
            "    t('div > a') === 'ok';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const shape = (list) => (" ++
            "    list instanceof NodeList &&" ++
            "    !Array.isArray(list) &&" ++
            "    list.length === 0" ++
            "  );" ++
            "  return shape(document.querySelectorAll('::before')) &&" ++
            "    shape(document.documentElement.querySelectorAll('div::after'));" ++
            "})()",
        );
    }
    recordCase(res, "invalid-selector-throws", ok);
}

// 2. domexception-binding-shape.e2e.test.ts
fn runDomExceptionBindingShape(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  const proto = DOMException.prototype;" ++
        "  const e = new DOMException('msg', 'InvalidCharacterError');" ++
        "  const msgDesc = Object.getOwnPropertyDescriptor(proto, 'message');" ++
        "  const ctorDesc = Object.getOwnPropertyDescriptor(DOMException, 'INDEX_SIZE_ERR');" ++
        "  let brandThrows = false;" ++
        "  try { msgDesc.get.apply({}); } catch (err) { brandThrows = err instanceof TypeError; }" ++
        "  let protoToStringThrows = false;" ++
        "  try { proto.toString(); } catch { protoToStringThrows = true; }" ++
        "  document.title = JSON.stringify({" ++
        "    messageIsOwn: Object.prototype.hasOwnProperty.call(e, 'message')," ++
        "    getterOnProto: typeof msgDesc.get," ++
        "    brandThrows," ++
        "    protoToStringThrows," ++
        "    code: e.code," ++
        "    droppedNameCode: new DOMException('m', 'ValidationError').code," ++
        "    constantConfigurable: ctorDesc.configurable," ++
        "    toStringTag: Object.prototype.toString.call(e)," ++
        "    classSideProto: Object.getPrototypeOf(DOMException) === Function.prototype," ++
        "    isError: Error.isError(e)," ++
        "    toString: e.toString()" ++
        "  });" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(document.title);" ++
            "  return r.messageIsOwn === false &&" ++
            "    r.getterOnProto === 'function' &&" ++
            "    r.brandThrows === true &&" ++
            "    r.protoToStringThrows === true &&" ++
            "    r.code === 5 &&" ++
            "    r.droppedNameCode === 0 &&" ++
            "    r.constantConfigurable === false &&" ++
            "    r.toStringTag === '[object DOMException]' &&" ++
            "    r.classSideProto === true &&" ++
            "    r.isError === true &&" ++
            "    r.toString === 'InvalidCharacterError: msg';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<script>" ++
            "  try {" ++
            "    structuredClone(Symbol('x'));" ++
            "    document.title = JSON.stringify({ threw: false });" ++
            "  } catch (err) {" ++
            "    document.title = JSON.stringify({" ++
            "      threw: true," ++
            "      isDOMException: err instanceof DOMException," ++
            "      name: err.name" ++
            "    });" ++
            "  }" ++
            "</script>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const r = JSON.parse(document.title);" ++
            "  return r.threw === true && r.isDOMException === true && r.name === 'DataCloneError';" ++
            "})()",
        );
    }
    recordCase(res, "domexception-binding-shape", ok);
}

// 3. dommatrix-transform-string.e2e.test.ts
fn runDomMatrixTransformString(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<script>" ++
        "  (function () {" ++
        "    var m = new DOMMatrix('matrix(1, 2, 3, 4, 5, 6)');" ++
        "    var m3 = new DOMMatrix('matrix3d(1,0,0,0, 0,1,0,0, 0,0,1,0, 7,8,9,1)');" ++
        "    var none = new DOMMatrix('none');" ++
        "    globalThis.__matrixReport = JSON.stringify({" ++
        "      m2d: [m.a, m.b, m.c, m.d, m.e, m.f]," ++
        "      is2D: m.is2D," ++
        "      m3d: [m3.m41, m3.m42, m3.m43]," ++
        "      noneIdentity: [none.a, none.e, none.f]" ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  if (!globalThis.__matrixReport) return false;" ++
            "  const r = JSON.parse(globalThis.__matrixReport);" ++
            "  return JSON.stringify(r.m2d) === '[1,2,3,4,5,6]' &&" ++
            "    r.is2D === true &&" ++
            "    JSON.stringify(r.m3d) === '[7,8,9]' &&" ++
            "    JSON.stringify(r.noneIdentity) === '[1,0,0]';" ++
            "})()",
        );
    }
    if (ok) {
        ok = client.setContent(
            "<script>" ++
            "  (function () {" ++
            "    var out = {};" ++
            "    for (var value of ['translateX(10px)', 'foobar']) {" ++
            "      try {" ++
            "        new DOMMatrix(value);" ++
            "        out[value] = 'ok';" ++
            "      } catch (e) {" ++
            "        out[value] = e.name;" ++
            "      }" ++
            "    }" ++
            "    globalThis.__matrixInvalid = JSON.stringify(out);" ++
            "  })();" ++
            "</script>",
        );
    }
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  if (!globalThis.__matrixInvalid) return false;" ++
            "  const r = JSON.parse(globalThis.__matrixInvalid);" ++
            "  return r['translateX(10px)'] === 'SyntaxError' && r.foobar === 'SyntaxError';" ++
            "})()",
        );
    }
    recordCase(res, "dommatrix-transform-string", ok);
}

// 4. event-own-properties.e2e.test.ts
fn runEventOwnProperties(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<body><script>" ++
        "  (function () {" ++
        "    var events = [" ++
        "      new Event('x')," ++
        "      new CustomEvent('x', { detail: 1 })," ++
        "      new MouseEvent('click', { clientX: 5, relatedTarget: document.body })," ++
        "      new PointerEvent('pointerdown', { pointerId: 2 })," ++
        "      new KeyboardEvent('keydown', { key: 'a' })," ++
        "      new MessageEvent('message', { data: 1 })," ++
        "      new FocusEvent('focus')" ++
        "    ];" ++
        "    var ev = events[2];" ++
        "    var illegal = null;" ++
        "    try { Object.getOwnPropertyDescriptor(MouseEvent.prototype, 'clientX').get.call(new Event('x')); }" ++
        "    catch (e) { illegal = e.constructor.name; }" ++
        "    var dispatched = [];" ++
        "    document.body.addEventListener('click', function (e) {" ++
        "      dispatched.push(e.eventPhase, e.currentTarget === document.body, e.relatedTarget === document.body);" ++
        "      e.stopPropagation();" ++
        "    });" ++
        "    document.body.dispatchEvent(new MouseEvent('click', { bubbles: true, relatedTarget: document.body }));" ++
        "    var rejectionErrors = [undefined, {}, { promise: 1 }, { promise: null }].map(function (init) {" ++
        "      try { new PromiseRejectionEvent('x', init); return 'none'; } catch (e) { return e.constructor.name; }" ++
        "    });" ++
        "    var promise = Promise.resolve();" ++
        "    var motion = new DeviceMotionEvent('x', { acceleration: { x: 1 }, rotationRate: { gamma: 2 } });" ++
        "    var motionErrors = [" ++
        "      function () { new DeviceMotionEventAcceleration(); }," ++
        "      function () { new DeviceMotionEvent('x', { acceleration: { x: NaN } }); }" ++
        "    ].map(function (f) { try { f(); return 'none'; } catch (e) { return e.constructor.name; } });" ++
        "    globalThis.__eventReport = JSON.stringify({" ++
        "      motion: [motion.acceleration instanceof DeviceMotionEventAcceleration," ++
        "        motion.acceleration.x, motion.acceleration.y, motion.rotationRate.gamma, motion.rotationRate.alpha," ++
        "        motion.accelerationIncludingGravity, Object.keys(motion.acceleration)].concat(motionErrors)," ++
        "      rejection: rejectionErrors.concat(new PromiseRejectionEvent('x', { promise: promise }).promise === promise)," ++
        "      ownKeys: events.map(function (e) { return Object.keys(e); })," ++
        "      forIn: (function () { var k = []; for (var p in ev) if (p.charAt(0) === '_') k.push(p); return k; })()," ++
        "      json: JSON.stringify(ev)," ++
        "      values: [ev.clientX, ev.x, ev.pageX, ev.relatedTarget === document.body, events[4].keyCode, events[1].detail," ++
        "        new PointerEvent('x', { persistentDeviceId: 3 }).persistentDeviceId," ++
        "        new WheelEvent('x', { momentum: true }).momentum, new WheelEvent('x').momentum]," ++
        "      illegal: illegal," ++
        "      dispatched: dispatched," ++
        "      afterDispatch: [ev.eventPhase, ev.cancelBubble, ev.composedPath().length]" ++
        "    });" ++
        "  })();" ++
        "</script></body>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  if (!globalThis.__eventReport) return false;" ++
            "  const r = JSON.parse(globalThis.__eventReport);" ++
            "  return JSON.stringify(r.motion) === '[true,1,null,2,null,null,[],\"TypeError\",\"TypeError\"]' &&" ++
            "    JSON.stringify(r.rejection) === '[\"TypeError\",\"TypeError\",\"TypeError\",\"TypeError\",true]' &&" ++
            "    JSON.stringify(r.ownKeys) === JSON.stringify(Array(7).fill(['isTrusted'])) &&" ++
            "    JSON.stringify(r.forIn) === '[]' &&" ++
            "    r.json === '{\"isTrusted\":false}' &&" ++
            "    JSON.stringify(r.values) === '[5,5,5,true,65,1,3,true,false]' &&" ++
            "    r.illegal === 'TypeError' &&" ++
            "    JSON.stringify(r.dispatched) === '[2,true,true]' &&" ++
            "    JSON.stringify(r.afterDispatch) === '[0,false,0]';" ++
            "})()",
        );
    }
    recordCase(res, "event-own-properties", ok);
}

// 5. inner-text-getter.e2e.test.ts
fn runInnerTextGetter(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<div id=\"a\">  abc\n" ++
        "   def  </div>\n" ++
        "<div id=\"b\">abc <br> def</div>\n" ++
        "<div id=\"c\"><div>abc</div><p>def</p>ghi</div>\n" ++
        "<div id=\"d\">abc<span style=\"display:none\">hidden</span><span style=\"visibility:hidden\">gone</span>def</div>\n" ++
        "<pre id=\"e\">a  b\n" ++
        "c</pre>\n" ++
        "<table id=\"f\"><tr><td>a</td><td>b</td></tr><tr><td>c</td></tr></table>\n" ++
        "<div id=\"g\" style=\"display:none\">raw  text</div>\n" ++
        "<p id=\"status\">init</p>\n" ++
        "<script>\n" ++
        "  var report = {};\n" ++
        "  function t(id) { return document.getElementById(id).innerText; }\n" ++
        "  report.collapse = t('a') === 'abc def';\n" ++
        "  report.hardBreak = t('b') === 'abc\\ndef';\n" ++
        "  report.blocks = t('c') === 'abc\\n\\ndef\\n\\nghi';\n" ++
        "  report.hidden = t('d') === 'abcdef';\n" ++
        "  report.pre = t('e') === 'a  b\\nc';\n" ++
        "  report.table = t('f') === 'a\\tb\\nc';\n" ++
        "  report.notRenderedFallsBack = t('g') === 'raw  text';\n" ++
        "  globalThis.__itReport = JSON.stringify(report);\n" ++
        "  document.getElementById('status').textContent = 'done';\n" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  if (!globalThis.__itReport) return false;" ++
            "  const r = JSON.parse(globalThis.__itReport);" ++
            "  return r.collapse === true &&" ++
            "    r.hardBreak === true &&" ++
            "    r.blocks === true &&" ++
            "    r.hidden === true &&" ++
            "    r.pre === true &&" ++
            "    r.table === true &&" ++
            "    r.notRenderedFallsBack === true;" ++
            "})()",
        );
    }
    recordCase(res, "inner-text-getter", ok);
}

// 6. pseudo-computed-style.e2e.test.ts
fn runPseudoComputedStyle(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<div></div>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  document.head.insertAdjacentHTML('beforeend', `<style>" ++
            "    li::marker { color: rgb(0, 128, 0); font-size: 20px; }" ++
            "    .b::before { content: \"x\"; color: rgb(255, 0, 0); }" ++
            "    .s::selection { background-color: rgb(0, 0, 255); }" ++
            "  </style>`);" ++
            "  document.body.innerHTML = '<ul><li id=li class=\"s\">item</li></ul><div class=\"b\" id=b>t</div>';" ++
            "  const li = document.getElementById('li'), b = document.getElementById('b');" ++
            "  li.style.color = 'rgb(7, 8, 9)';" ++
            "  return getComputedStyle(li, '::marker').color === 'rgb(0, 128, 0)' &&" ++
            "    getComputedStyle(li, '::marker').fontSize === '20px' &&" ++
            "    getComputedStyle(b, '::before').color === 'rgb(255, 0, 0)' &&" ++
            "    getComputedStyle(li, '::selection').backgroundColor === 'rgb(0, 0, 255)' &&" ++
            "    getComputedStyle(li).color === 'rgb(7, 8, 9)' &&" ++
            "    getComputedStyle(b, ':before').color === 'rgb(255, 0, 0)' &&" ++
            "    getComputedStyle(li, '::before').color === 'rgb(7, 8, 9)' &&" ++
            "    getComputedStyle(li, '::before').display === 'inline';" ++
            "})()",
        );
    }
    recordCase(res, "pseudo-computed-style", ok);
}

// 7. stylo-layout-misc-values.e2e.test.ts
fn runStyloLayoutMiscValues(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<div id=\"target\" style=\"" ++
        "  clip-rule: evenodd;" ++
        "  image-rendering: high-quality;" ++
        "  transform-box: stroke-box;" ++
        "  column-fill: balance-all;" ++
        "  break-before: recto;" ++
        "  break-inside: avoid-region;" ++
        "  flood-color: rgb(1, 2, 3);" ++
        "  lighting-color: currentcolor;" ++
        "  shape-outside: path('M 10 10 h 80 v 80 h -80 Z');" ++
        "\">target</div>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const el = document.querySelector('#target');" ++
            "  if (!el) return false;" ++
            "  const style = getComputedStyle(el);" ++
            "  return style.getPropertyValue('clip-rule') === 'evenodd' &&" ++
            "    style.getPropertyValue('image-rendering') === 'high-quality' &&" ++
            "    style.getPropertyValue('transform-box') === 'stroke-box' &&" ++
            "    style.getPropertyValue('column-fill') === 'balance-all' &&" ++
            "    style.getPropertyValue('break-before') === 'recto' &&" ++
            "    style.getPropertyValue('break-inside') === 'avoid-region' &&" ++
            "    style.getPropertyValue('flood-color') === 'rgb(1, 2, 3)' &&" ++
            "    style.getPropertyValue('lighting-color') === 'rgb(0, 0, 0)' &&" ++
            "    style.getPropertyValue('shape-outside') === 'path(\"M 10 10 h 80 v 80 h -80 Z\")';" ++
            "})()",
        );
    }
    recordCase(res, "stylo-layout-misc-values", ok);
}

// 8. svg-attribute-case.e2e.test.ts
fn runSvgAttributeCase(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<svg id=\"s\" viewBox=\"0 0 10 20\"></svg><div id=\"d\" data-x=\"1\"></div>" ++
        "<script>" ++
        "  (function () {" ++
        "    var s = document.getElementById('s');" ++
        "    var d = document.getElementById('d');" ++
        "    globalThis.__caseReport = JSON.stringify({" ++
        "      svg: [s.getAttribute('viewBox'), s.getAttribute('viewbox'), s.hasAttribute('viewBox')," ++
        "        s.viewBox.baseVal.width, s.viewBox.baseVal.height]," ++
        "      html: [d.getAttribute('DATA-X'), d.hasAttribute('Data-X')]" ++
        "    });" ++
        "  })();" ++
        "</script>",
    );
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  if (!globalThis.__caseReport) return false;" ++
            "  const r = JSON.parse(globalThis.__caseReport);" ++
            "  const s = document.getElementById('s');" ++
            "  return JSON.stringify(r.svg) === '[\"0 0 10 20\",null,true,10,20]' &&" ++
            "    JSON.stringify(r.html) === '[\"1\",true]' &&" ++
            "    s.getAttribute('viewBox') === '0 0 10 20' &&" ++
            "    s.getAttribute('viewbox') === null &&" ++
            "    s.hasAttribute('viewBox') === true;" ++
            "})()",
        );
    }
    recordCase(res, "svg-attribute-case", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runInvalidSelectorThrows(&client, res);
    runDomExceptionBindingShape(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runDomMatrixTransformString(&client, res);
    runEventOwnProperties(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runInnerTextGetter(&client, res);
    runPseudoComputedStyle(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runStyloLayoutMiscValues(&client, res);
    runSvgAttributeCase(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 28 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
