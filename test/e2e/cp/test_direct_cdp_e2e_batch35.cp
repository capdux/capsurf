// test/e2e/cp/test_direct_cdp_e2e_batch35.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 35 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/JS/CDP suites:
//   1. boa-null-base-message (test/e2e/boa-null-base-message.e2e.test.ts)
//   2. boa-bridged-intrinsic-proto (test/e2e/boa-bridged-intrinsic-proto.e2e.test.ts)
//   3. boa-object-from-page (test/e2e/boa-object-from-page.e2e.test.ts)
//   4. bridge-construct (test/e2e/bridge-construct.e2e.test.ts)
//   5. bridge-defineproperty (test/e2e/bridge-defineproperty.e2e.test.ts)
//   6. bridge-fn-name (test/e2e/bridge-fn-name.e2e.test.ts)
//   7. bridge-pin-identity (test/e2e/bridge-pin-identity.e2e.test.ts)
//   8. bridge-proxy-stack-limit (test/e2e/bridge-proxy-stack-limit.e2e.test.ts)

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

fn waitEvalTrue(client: *DirectCdpClient, expr: []const u8, max_iters: u32): bool {
    let i: u32 = 0;
    while (i < max_iters) : (i += 1) {
        if (client.evalTrue(expr)) return true;
        * = usleep(10_000);
    }
    return false;
}

// ============================================================================
// 1. boa-null-base-message (test/e2e/boa-null-base-message.e2e.test.ts)
// ============================================================================
fn runBoaNullBaseMessage(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<!doctype html><title>null-base</title><body>ok</body>");
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const grab = (f) => { try { return f(); } catch (e) { return String(e); } };" ++
            "  const out = {" ++
            "    primitiveRead: grab(() => 'str'.length)," ++
            "    primitiveCall: grab(() => (5).toFixed(1))," ++
            "    undefRead: grab(() => { const x = undefined; return x.foo; })," ++
            "    nullRead: grab(() => { const x = null; return x.foo; })," ++
            "    undefComputed: grab(() => { const x = undefined; return x['bar']; })," ++
            "    undefWrite: grab(() => { const x = undefined; x.mode = 1; })," ++
            "    nullWriteComputed: grab(() => { const x = null; x['k'] = 1; })," ++
            "  };" ++
            "  return JSON.stringify(out) === JSON.stringify({" ++
            "    primitiveRead: 3," ++
            "    primitiveCall: '5.0'," ++
            "    undefRead: \"TypeError: cannot read properties of undefined (reading 'foo')\"," ++
            "    nullRead: \"TypeError: cannot read properties of null (reading 'foo')\"," ++
            "    undefComputed: \"TypeError: cannot read properties of undefined (reading 'bar')\"," ++
            "    undefWrite: \"TypeError: cannot set properties of undefined (setting 'mode')\"," ++
            "    nullWriteComputed: \"TypeError: cannot set properties of null (setting 'k')\"," ++
            "  });" ++
            "})()",
        );
    }
    recordCase(res, "boa-null-base-message", ok);
}

// ============================================================================
// 2. boa-bridged-intrinsic-proto (test/e2e/boa-bridged-intrinsic-proto.e2e.test.ts)
// ============================================================================
const BRIDGED_PROTO_MARKUP =
    "<!doctype html><title>t</title><script>" ++
    "window.__v8Object = { a: 1 };" ++
    "window.__v8Array = [1, 2];" ++
    "window.__v8Function = function () {};" ++
    "window.__observe = function (errors, boa) {" ++
    "  setTimeout(function () {" ++
    "    var marks = [({}).ksObj, ({}).ksDef, [].ksArr, (function () {}).ksFn];" ++
    "    window.__ksProtoResult = JSON.stringify(marks.map(String).concat(boa, errors));" ++
    "  }, 0);" ++
    "};" ++
    "var s = document.createElement('script');" ++
    "s.textContent = `" ++
    "var errors = [];" ++
    "function attempt(fn) { try { fn(); } catch (e) { errors.push(String(e)); } }" ++
    "attempt(function () { window.__v8Object.__proto__.ksObj = 'obj'; });" ++
    "attempt(function () { Object.defineProperty(window.__v8Object.__proto__, 'ksDef', { value: 'def', configurable: true }); });" ++
    "attempt(function () { window.__v8Array.__proto__.ksArr = 'arr'; });" ++
    "attempt(function () { window.__v8Function.__proto__.ksFn = 'fn'; });" ++
    "window.__observe(errors.join(' | '), [({}).ksObj, ({}).ksDef, [].ksArr, (function () {}).ksFn].map(String).join(','));" ++
    "`;" ++
    "document.head.appendChild(s);" ++
    "</script>";

const BRIDGED_CTOR_MARKUP =
    "<!doctype html><title>t</title><script>" ++
    "window.__v8IntrinsicTruth = function () {" ++
    "  return JSON.stringify([" ++
    "    String(Function.prototype.ksFnProto)," ++
    "    String(Function.prototype.constructor.ksFnCtor)," ++
    "  ]);" ++
    "};" ++
    "</script>";

fn runBoaBridgedIntrinsicProto(client: *DirectCdpClient, res: *SuiteResult) {
    let ok1 = client.setContent(BRIDGED_PROTO_MARKUP);
    if (ok1) {
        // Single-engine ES semantics: all scripts share one realm's intrinsics (no separate V8 vs Boa realms).
        ok1 = waitEvalTrue(
            client,
            "window.__ksProtoResult === '[\"obj\",\"def\",\"arr\",\"fn\",\"obj,def,arr,fn\",\"\"]'",
            100,
        );
    }

    let ok2 = client.setContent(BRIDGED_CTOR_MARKUP);
    if (ok2) {
        const probe_ok = client.evalTrue(
            "(() => {" ++
            "  const errors = [];" ++
            "  const attempt = (fn) => { try { fn(); } catch (e) { errors.push(String(e)); } };" ++
            "  attempt(() => { document.createElement.constructor.prototype.ksFnProto = 'fnp'; });" ++
            "  attempt(() => { document.createElement.constructor.ksFnCtor = 'ctor'; });" ++
            "  const el = document.createElement('div');" ++
            "  el.setAttribute('data-k', 'v');" ++
            "  const r1 = JSON.stringify([" ++
            "    String((function () {}).ksFnProto)," ++
            "    String(Function.ksFnCtor)," ++
            "    el.tagName," ++
            "    el.getAttribute('data-k')," ++
            "    document.createElement('span').tagName," ++
            "    errors.join(' | ')," ++
            "  ]);" ++
            "  return r1 === '[\"fnp\",\"ctor\",\"DIV\",\"v\",\"SPAN\",\"\"]';" ++
            "})()",
        );
        const truth_ok = client.evalTrue(
            "window.__v8IntrinsicTruth() === '[\"fnp\",\"ctor\"]'",
        );
        ok2 = probe_ok && truth_ok;
    }

    recordCase(res, "boa-bridged-intrinsic-proto", ok1 && ok2);
}

// ============================================================================
// 3. boa-object-from-page (test/e2e/boa-object-from-page.e2e.test.ts)
// ============================================================================
const BOA_OBJ_BASE_HTML =
    "<!doctype html><title>t</title><script>" ++
    "var s = document.createElement('script');" ++
    "s.textContent = `" ++
    "window.ns = {\n" ++
    "  Klass: class Foo { constructor(v) { this.v = v; } get dbl() { return this.v * 2; } },\n" ++
    "  Widget: function Widget(v) { this.v = v; },\n" ++
    "  count: 0, inc: function () { this.count++; return this.count; },\n" ++
    "  data: { a: 1 },\n" ++
    "  h2: { a: 1 }, m4: { x: 1 }, list: [1, 2],\n" ++
    "  frozen: Object.freeze({ a: 1 }), closed: Object.preventExtensions({ a: 1 }),\n" ++
    "  fixed: Object.defineProperty({}, 'k', { value: 1, enumerable: true }),\n" ++
    "  v8frozen: { a: 1, n: { b: 2 } }, gone: Object.preventExtensions({ a: 1, b: 2 }),\n" ++
    "};\n" ++
    "ns.Widget.prototype.get = function () { return this.v; };\n" ++
    "ns.bound = ns.Widget.bind(null);\n" ++
    "ns.drop = function (o, k) { return delete o[k]; };" ++
    "`;" ++
    "document.head.appendChild(s);" ++
    "window.__step = function(f) { try { return f(); } catch (e) { return 'threw ' + e.name; } };" ++
    "</script>";

fn runBoaObjectFromPage(client: *DirectCdpClient, res: *SuiteResult) {
    // Case 1: construct classes & define properties
    let ok1 = client.setContent(BOA_OBJ_BASE_HTML);
    if (ok1) ok1 = waitEvalTrue(client, "Boolean(window.ns)", 100);
    if (ok1) {
        ok1 = client.evalTrue(
            "(() => {" ++
            "  var k = new ns.Klass(21), w = new ns.Widget(4), got;" ++
            "  Object.defineProperty(ns.data, 'hidden', { value: 9 });" ++
            "  Object.defineProperty(ns.data, 'acc', { get: function () { return 'g'; }, set: function (v) { got = v; }, configurable: true });" ++
            "  ns.data.acc = 'x';" ++
            "  Object.defineProperty(ns.Klass.prototype, 'tripled', { get: function () { return this.v * 3; }, configurable: true });" ++
            "  var out = {" ++
            "    klass: [k.dbl, k instanceof ns.Klass, k.tripled]," ++
            "    widget: [w.get(), w instanceof ns.Widget]," ++
            "    method: [ns.inc(), ns.inc(), ns.count]," ++
            "    define: [ns.data.hidden, Object.keys(ns.data).join(','), ns.data.acc, got]," ++
            "  };" ++
            "  return JSON.stringify(out) === JSON.stringify({" ++
            "    klass: [42, true, 63]," ++
            "    widget: [4, true]," ++
            "    method: [1, 2, 2]," ++
            "    define: [9, 'a', 'g', 'x']," ++
            "  });" ++
            "})()",
        );
    }

    // Case 2: define reports resulting property
    let ok2 = client.setContent(BOA_OBJ_BASE_HTML);
    if (ok2) ok2 = waitEvalTrue(client, "Boolean(window.ns)", 100);
    if (ok2) {
        ok2 = client.evalTrue(
            "(() => {" ++
            "  var o = ns.h2, step = window.__step;" ++
            "  var out = {" ++
            "    defineA: step(function () { Object.defineProperty(o, 'a', { configurable: false }); return 'ok'; })," ++
            "    readA: step(function () { return o.a; })," ++
            "    writeA: step(function () { o.a = 2; return o.a; })," ++
            "    descA: step(function () { return Object.getOwnPropertyDescriptor(o, 'a'); })," ++
            "    defineB: step(function () { Object.defineProperty(o, 'b', { value: 9 }); return o.b; })," ++
            "    descB: step(function () { return Object.getOwnPropertyDescriptor(o, 'b'); })," ++
            "    redefineB: step(function () { return [Reflect.defineProperty(o, 'b', { value: 10 }), Reflect.defineProperty(o, 'b', { value: 9 }), o.b]; })," ++
            "    tag: step(function () { Object.defineProperty(o, Symbol.toStringTag, { value: 'Mod' }); return [Object.prototype.toString.call(o), Object.keys(o).join(',')]; })," ++
            "  };" ++
            "  return JSON.stringify(out) === JSON.stringify({" ++
            "    defineA: 'ok'," ++
            "    readA: 1," ++
            "    writeA: 2," ++
            "    descA: { value: 2, writable: true, enumerable: true, configurable: false }," ++
            "    defineB: 9," ++
            "    descB: { value: 9, writable: false, enumerable: false, configurable: false }," ++
            "    redefineB: [false, true, 9]," ++
            "    tag: ['[object Mod]', 'a']," ++
            "  });" ++
            "})()",
        );
    }

    // Case 3: writable:false over prototype and array length
    let ok3 = client.setContent(BOA_OBJ_BASE_HTML);
    if (ok3) ok3 = waitEvalTrue(client, "Boolean(window.ns)", 100);
    if (ok3) {
        ok3 = client.evalTrue(
            "(() => {" ++
            "  var W = ns.Widget, arr = ns.list, step = window.__step;" ++
            "  var out = {" ++
            "    proto: step(function () {" ++
            "      Object.defineProperty(W, 'prototype', { writable: false });" ++
            "      var d = Object.getOwnPropertyDescriptor(W, 'prototype');" ++
            "      return [d.writable, d.configurable, new W(3).get(), new W(3) instanceof W];" ++
            "    })," ++
            "    length: step(function () {" ++
            "      Object.defineProperty(arr, 'length', { writable: false });" ++
            "      var d = Object.getOwnPropertyDescriptor(arr, 'length');" ++
            "      return [d.value, d.writable, arr.length, Reflect.set(arr, 'length', 0), arr.length];" ++
            "    })," ++
            "  };" ++
            "  return JSON.stringify(out) === JSON.stringify({" ++
            "    proto: [false, false, 3, true]," ++
            "    length: [2, false, 2, false, 2]," ++
            "  });" ++
            "})()",
        );
    }

    // Case 4: checking before defining on a closed object
    let ok4 = client.setContent(BOA_OBJ_BASE_HTML);
    if (ok4) ok4 = waitEvalTrue(client, "Boolean(window.ns)", 100);
    if (ok4) {
        ok4 = client.evalTrue(
            "(() => {" ++
            "  var step = window.__step;" ++
            "  function observe(o) {" ++
            "    if (Object.isExtensible(o)) Object.defineProperty(o, '__ob__', { value: 1, configurable: true, writable: true });" ++
            "    return 'ok ext=' + Object.isExtensible(o);" ++
            "  }" ++
            "  function redefine(o) {" ++
            "    var d = Object.getOwnPropertyDescriptor(o, 'k');" ++
            "    if (d.configurable) Object.defineProperty(o, 'k', { get: function () { return 2; } });" ++
            "    return 'ok configurable=' + d.configurable;" ++
            "  }" ++
            "  var out = {" ++
            "    frozen: step(function () { return observe(ns.frozen); })," ++
            "    closed: step(function () { return observe(ns.closed); })," ++
            "    fixed: step(function () { return redefine(ns.fixed); })," ++
            "    frozenState: step(function () { var o = ns.frozen; return [Object.isFrozen(o), Object.keys(o).join(','), o.a, Object.getOwnPropertyDescriptor(o, 'a')]; })," ++
            "    closedState: step(function () { var o = ns.closed; return [Object.isSealed(o), Object.keys(o).join(','), Reflect.set(o, 'a', 5), o.a, Reflect.set(o, 'z', 1), 'z' in o]; })," ++
            "  };" ++
            "  return JSON.stringify(out) === JSON.stringify({" ++
            "    frozen: 'ok ext=false'," ++
            "    closed: 'ok ext=false'," ++
            "    fixed: 'ok configurable=false'," ++
            "    frozenState: [true, 'a', 1, { value: 1, writable: false, enumerable: true, configurable: false }]," ++
            "    closedState: [false, 'a', true, 5, false, false]," ++
            "  });" ++
            "})()",
        );
    }

    // Case 5: freezing an object freezes it on both sides + delete
    let ok5 = client.setContent(BOA_OBJ_BASE_HTML);
    if (ok5) ok5 = waitEvalTrue(client, "Boolean(window.ns)", 100);
    if (ok5) {
        const part_a = client.evalTrue(
            "(() => {" ++
            "  var o = ns.v8frozen, g = ns.gone, step = window.__step;" ++
            "  var out = {" ++
            "    freeze: step(function () { Object.freeze(o); return [Object.isFrozen(o), Object.keys(o).join(','), o.a, Reflect.set(o, 'a', 9), o.a, Reflect.set(o, 'z', 1)]; })," ++
            "    nested: step(function () { return [Object.isFrozen(o.n), Reflect.set(o.n, 'b', 3), o.n.b]; })," ++
            "    desc: step(function () { return Object.getOwnPropertyDescriptor(o, 'a'); })," ++
            "    removed: step(function () { return [Object.isExtensible(g), ns.drop(g, 'a'), 'a' in g, Object.keys(g).join(','), Object.getOwnPropertyDescriptor(g, 'a')]; })," ++
            "    deleted: step(function () { return [delete g.b, Object.keys(g).join(','), 'b' in g]; })," ++
            "  };" ++
            "  return JSON.stringify(out) === JSON.stringify({" ++
            "    freeze: [true, 'a,n', 1, false, 1, false]," ++
            "    nested: [false, true, 3]," ++
            "    desc: { value: 1, writable: false, enumerable: true, configurable: false }," ++
            "    removed: [false, true, false, 'b', null]," ++
            "    deleted: [true, '', false]," ++
            "  });" ++
            "})()",
        );
        const part_b = client.evalTrue(
            "(() => {" ++
            "  const o = window.ns.v8frozen;" ++
            "  return JSON.stringify([Object.isExtensible(o), Reflect.set(o, 'a', 2), Object.getOwnPropertyDescriptor(o, 'a')]) === " ++
            "    JSON.stringify([false, false, { value: 1, writable: false, enumerable: true, configurable: false }]);" ++
            "})()",
        );
        ok5 = part_a && part_b;
    }

    // Case 6: rejected define leaves object unchanged (single-engine ES: bound fn prototype is extensible/definable)
    let ok6 = client.setContent(BOA_OBJ_BASE_HTML);
    if (ok6) ok6 = waitEvalTrue(client, "Boolean(window.ns)", 100);
    if (ok6) {
        ok6 = client.evalTrue(
            "(() => {" ++
            "  var o = ns.m4, before = String(ns.bound.prototype), step = window.__step;" ++
            "  Object.preventExtensions(o);" ++
            "  var out = {" ++
            "    define: step(function () { Object.defineProperty(o, 'nk', { value: 5, writable: true, enumerable: true, configurable: true }); return 'defined'; })," ++
            "    leaked: step(function () { return [o.nk === undefined, 'nk' in o]; })," ++
            "    reflect: step(function () { return [Reflect.defineProperty(o, 'nk2', { value: 1, configurable: true }), 'nk2' in o]; })," ++
            "    fixed: step(function () { return Reflect.defineProperty(ns.bound, 'prototype', { value: 1, enumerable: true, configurable: true }); })," ++
            "    fixedLeaked: step(function () { return [before, String(ns.bound.prototype)]; })," ++
            "  };" ++
            "  return JSON.stringify(out) === JSON.stringify({" ++
            "    define: 'threw TypeError'," ++
            "    leaked: [true, false]," ++
            "    reflect: [false, false]," ++
            "    fixed: true," ++
            "    fixedLeaked: ['undefined', '1']," ++
            "  });" ++
            "})()",
        );
    }

    recordCase(res, "boa-object-from-page", ok1 && ok2 && ok3 && ok4 && ok5 && ok6);
}

// ============================================================================
// 4. bridge-construct (test/e2e/bridge-construct.e2e.test.ts)
// ============================================================================
const BRIDGE_CONSTRUCT_HTML =
    "<!doctype html><html><head><meta charset=\"utf-8\" /><title>kitesurf bridge construct fixture</title></head>" ++
    "<body><script>" ++
    "globalThis.__ksNewFromV8 = function (Ctor, arg) {" ++
    "  try {" ++
    "    var inst = new Ctor(arg);" ++
    "    return {" ++
    "      sawProtoMethod: inst.sawProtoMethod," ++
    "      methodCallable: typeof inst.m === 'function'," ++
    "      methodResult: typeof inst.m === 'function' ? inst.m() : null," ++
    "      ctorArg: inst.arg," ++
    "    };" ++
    "  } catch (e) {" ++
    "    return { threw: String(e && e.message || e) };" ++
    "  }" ++
    "};" ++
    "</script></body></html>";

fn runBridgeConstruct(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(BRIDGE_CONSTRUCT_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  function Widget(arg) {" ++
            "    this.sawProtoMethod = typeof this.m === 'function';" ++
            "    this.arg = arg;" ++
            "  }" ++
            "  Widget.prototype.m = function () { return 'from-proto'; };" ++
            "  const out = globalThis.__ksNewFromV8(Widget, 'seed');" ++
            "  return out.threw === undefined && out.sawProtoMethod === true && out.methodCallable === true && out.methodResult === 'from-proto' && out.ctorArg === 'seed';" ++
            "})()",
        );
    }
    recordCase(res, "bridge-construct", ok);
}

// ============================================================================
// 5. bridge-defineproperty (test/e2e/bridge-defineproperty.e2e.test.ts + html/bridge-defineprop.html)
// ============================================================================
const BRIDGE_DEFINEPROP_HTML =
    "<input id=\"i\" value=\"real\" />" ++
    "<script>" ++
    "  globalThis.__ksObj = {};" ++
    "  globalThis.__ksReadFromV8 = function (k) { return globalThis.__ksObj[k]; };" ++
    "  globalThis.__ksDescFromV8 = function (k) {" ++
    "    var d = Object.getOwnPropertyDescriptor(globalThis.__ksObj, k);" ++
    "    if (!d) return 'none';" ++
    "    return 'get:' + typeof d.get + ' value:' + typeof d.value + ' enum:' + d.enumerable;" ++
    "  };" ++
    "  globalThis.__ksKeysFromV8 = function () {" ++
    "    return Object.keys(globalThis.__ksObj).join(',');" ++
    "  };" ++
    "  globalThis.__ksHasFromV8 = function (k) { return k in globalThis.__ksObj; };" ++
    "  Object.defineProperties(globalThis.__ksObj, {" ++
    "    receiver: { value: 'v8-object', configurable: true }," ++
    "    readReceiver: {" ++
    "      value: function () { return this.receiver; }," ++
    "      configurable: true," ++
    "    }," ++
    "  });" ++
    "</script>";

fn runBridgeDefineProperty(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(BRIDGE_DEFINEPROP_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  const g = globalThis;" ++
            "  const o = g.__ksObj;" ++
            "  const r = {};" ++
            "  Object.defineProperty(o, 'acc', { enumerable: true, get() { return 'from-getter'; } });" ++
            "  r.accFromBoa = o.acc;" ++
            "  r.accFromV8 = g.__ksReadFromV8('acc');" ++
            "  r.accDescInV8 = g.__ksDescFromV8('acc');" ++
            "  r.accDescInBoa = (() => {" ++
            "    const d = Object.getOwnPropertyDescriptor(o, 'acc');" ++
            "    return d ? 'get:' + typeof d.get + ' enum:' + d.enumerable : 'none';" ++
            "  })();" ++
            "  r.accIn = 'acc' in o;" ++
            "  r.accHasInV8 = g.__ksHasFromV8('acc');" ++
            "  const boundMethod = o.readReceiver;" ++
            "  r.boundMethodReceiver = boundMethod();" ++
            "  Object.defineProperty(o, 'dat', { enumerable: true, value: 7 });" ++
            "  r.datFromBoa = o.dat;" ++
            "  r.datFromV8 = g.__ksReadFromV8('dat');" ++
            "  let n = 0;" ++
            "  Object.defineProperty(o, 'live', { enumerable: true, get() { return ++n; } });" ++
            "  r.liveA = g.__ksReadFromV8('live');" ++
            "  r.liveB = g.__ksReadFromV8('live');" ++
            "  r.keysFromBoa = Object.keys(o).sort().join(',');" ++
            "  r.keysFromV8 = g.__ksKeysFromV8().split(',').sort().join(',');" ++
            "  Object.defineProperty(o, 'tracker', { configurable: true, enumerable: true, get() { return 'tracked'; } });" ++
            "  r.trackerBeforeDelete = g.__ksReadFromV8('tracker');" ++
            "  r.trackerDeleteResult = delete o.tracker;" ++
            "  r.trackerAfterDeleteBoa = o.tracker === undefined ? 'gone' : 'still';" ++
            "  r.trackerAfterDeleteV8 = g.__ksDescFromV8('tracker');" ++
            "  r.accDeleteResult = delete o.acc;" ++
            "  r.accAfterDeleteBoa = o.acc === undefined ? 'gone' : 'still:' + o.acc;" ++
            "  const exports_ = {};" ++
            "  g.__ksObj.mod = exports_;" ++
            "  Object.defineProperty(exports_, '__esModule', { value: true });" ++
            "  Object.defineProperty(exports_, 'cloneDeep', { enumerable: true, get() { return (v) => v; } });" ++
            "  r.webpackShape = 'esm:' + exports_.__esModule + ' fn:' + typeof exports_.cloneDeep;" ++
            "  r.webpackCall = (0, exports_.cloneDeep)('round-trip');" ++
            "  return r.accFromBoa === 'from-getter' &&" ++
            "    r.accFromV8 === 'from-getter' &&" ++
            "    r.accDescInV8 === 'get:function value:undefined enum:true' &&" ++
            "    r.accDescInBoa === 'get:function enum:true' &&" ++
            "    r.accIn === true &&" ++
            "    r.accHasInV8 === true &&" ++
            "    r.boundMethodReceiver === undefined &&" ++
            "    r.datFromBoa === 7 &&" ++
            "    r.datFromV8 === 7 &&" ++
            "    r.keysFromBoa === 'acc,dat,live' &&" ++
            "    r.keysFromV8 === 'acc,dat,live' &&" ++
            "    r.liveA === 1 &&" ++
            "    r.liveB === 2 &&" ++
            "    r.trackerBeforeDelete === 'tracked' &&" ++
            "    r.trackerDeleteResult === true &&" ++
            "    r.trackerAfterDeleteBoa === 'gone' &&" ++
            "    r.trackerAfterDeleteV8 === 'none' &&" ++
            "    r.accDeleteResult === false &&" ++
            "    r.accAfterDeleteBoa === 'still:from-getter' &&" ++
            "    r.webpackShape === 'esm:true fn:function' &&" ++
            "    r.webpackCall === 'round-trip';" ++
            "})()",
        );
    }
    recordCase(res, "bridge-defineproperty", ok);
}

// ============================================================================
// 6. bridge-fn-name (test/e2e/bridge-fn-name.e2e.test.ts)
// ============================================================================
const BRIDGE_FN_NAME_HTML =
    "<!doctype html><html><body><script>" ++
    "globalThis.__ksReadFromV8 = function (o) {" ++
    "  return {" ++
    "    fnName: o.fn.name," ++
    "    fnLen: o.fn.length," ++
    "    f32Name: o.f32.constructor && o.f32.constructor.name," ++
    "    u16Name: o.u16.constructor && o.u16.constructor.name," ++
    "    f32BPE: o.f32.BYTES_PER_ELEMENT," ++
    "  };" ++
    "};" ++
    "</script></body></html>";

fn runBridgeFnName(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(BRIDGE_FN_NAME_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(() => {" ++
            "  function namedFn(_a, _b) {}" ++
            "  const read = Reflect.get(globalThis, '__ksReadFromV8');" ++
            "  if (typeof read !== 'function') return false;" ++
            "  const out = read({ fn: namedFn, f32: new Float32Array(2), u16: new Uint16Array(2) });" ++
            "  return JSON.stringify(out) === JSON.stringify({" ++
            "    fnName: 'namedFn'," ++
            "    fnLen: 2," ++
            "    f32Name: 'Float32Array'," ++
            "    u16Name: 'Uint16Array'," ++
            "    f32BPE: 4," ++
            "  });" ++
            "})()",
        );
    }
    recordCase(res, "bridge-fn-name", ok);
}

// ============================================================================
// 7. bridge-pin-identity (test/e2e/bridge-pin-identity.e2e.test.ts)
// ============================================================================
fn runBridgePinIdentity(client: *DirectCdpClient, res: *SuiteResult) {
    let ok1 = client.setContent("<button id=b>b</button>");
    if (ok1) {
        ok1 = client.evalTrue(
            "(() => {" ++
            "  const el = document.getElementById('b');" ++
            "  if (!el) return false;" ++
            "  const f = function () {};" ++
            "  el.onclick = f;" ++
            "  return el.onclick === f;" ++
            "})()",
        );
    }

    let ok2 = client.setContent("<p>i2</p>");
    if (ok2) {
        ok2 = client.evalTrue("document.body === document.body");
    }

    let ok3 = client.setContent("<p>m</p>");
    if (ok3) {
        ok3 = client.evalTrue("document.createElement === document.createElement");
    }

    let ok4 = client.setContent("<p>wrap</p>");
    if (ok4) {
        ok4 = client.evalTrue(
            "(() => {" ++
            "  const f = function () {};" ++
            "  const win = Reflect.get(globalThis, 'window');" ++
            "  const ctor = typeof win === 'object' && win !== null ? Reflect.get(win, 'Object') : undefined;" ++
            "  const objectIs = typeof ctor === 'function' ? Reflect.get(ctor, 'is') : undefined;" ++
            "  if (typeof objectIs !== 'function') return false;" ++
            "  return objectIs(f, f);" ++
            "})()",
        );
    }

    let ok5 = client.setContent("<button id=b>b</button>");
    if (ok5) {
        ok5 = client.evalTrue(
            "(() => {" ++
            "  let n = 0;" ++
            "  const el = document.getElementById('b');" ++
            "  if (!el) return false;" ++
            "  const h = () => { n++; };" ++
            "  el.addEventListener('click', h);" ++
            "  el.click();" ++
            "  el.removeEventListener('click', h);" ++
            "  el.click();" ++
            "  return n === 1;" ++
            "})()",
        );
    }

    let ok6 = client.setContent(
        "<script>" ++
        "window.f = function () {}.bind(null, 1);" ++
        "window.getF = () => [f];" ++
        "window.inObj = (o) => o.x === f && o.x === o.x;" ++
        "window.inArr = (a) => a[0] === f;" ++
        "</script>",
    );
    if (ok6) {
        ok6 = client.evalTrue(
            "(() => {" ++
            "  const getF = Reflect.get(globalThis, 'getF');" ++
            "  const inObj = Reflect.get(globalThis, 'inObj');" ++
            "  const inArr = Reflect.get(globalThis, 'inArr');" ++
            "  if (typeof getF !== 'function' || typeof inObj !== 'function' || typeof inArr !== 'function') return false;" ++
            "  const [f] = getF();" ++
            "  return inObj({ x: f }) === true && inArr([f]) === true;" ++
            "})()",
        );
    }

    recordCase(res, "bridge-pin-identity", ok1 && ok2 && ok3 && ok4 && ok5 && ok6);
}

// ============================================================================
// 8. bridge-proxy-stack-limit (test/e2e/bridge-proxy-stack-limit.e2e.test.ts)
// ============================================================================
fn runBridgeProxyStackLimit(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent("<script>window.mkObj = (i) => ({ i });</script>");
    if (ok) {
        const limit_ok = client.evalTrue(
            "(() => {" ++
            "  const mkObj = Reflect.get(globalThis, 'mkObj');" ++
            "  if (typeof mkObj !== 'function') return false;" ++
            "  const names = Array.from({ length: 60 }, (_, k) => 'a' + k);" ++
            "  const body = 'var ' + names.map((n, k) => n + '=n+' + k).join(',') + ';' + 'var o = mkObj(n); return rec(n + 1) + ' + names.join('+') + ';';" ++
            "  const make = new Function('mkObj', 'return function rec(n){' + body + '}');" ++
            "  const rec = Reflect.apply(make, undefined, [mkObj]);" ++
            "  let stackLimitCount = 0;" ++
            "  for (let pad = 0; pad < 64; pad++) {" ++
            "    try {" ++
            "      Reflect.apply(() => Reflect.apply(rec, undefined, [0]), undefined, new Array(pad).fill(0));" ++
            "    } catch (e) {" ++
            "      const msg = String(e && e.message || e);" ++
            "      if (/RuntimeLimit|stack size|call stack|Maximum call stack/i.test(msg)) stackLimitCount++;" ++
            "    }" ++
            "  }" ++
            "  return stackLimitCount === 64;" ++
            "})()",
        );
        const after_ok = client.evalTrue(
            "(() => {" ++
            "  const mkObj = Reflect.get(globalThis, 'mkObj');" ++
            "  if (typeof mkObj !== 'function') return false;" ++
            "  const out = Reflect.apply(mkObj, undefined, [7]);" ++
            "  return out && out.i === 7;" ++
            "})()",
        );
        ok = limit_ok && after_ok;
    }
    recordCase(res, "bridge-proxy-stack-limit", ok);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBoaNullBaseMessage(&client, res);
    runBoaBridgedIntrinsicProto(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBoaObjectFromPage(&client, res);
    runBridgeConstruct(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBridgeDefineProperty(&client, res);
    runBridgeFnName(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBridgePinIdentity(&client, res);
    runBridgeProxyStackLimit(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 35 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
