import { CdpClient, checkCase, shouldRunCase } from "./batch97_helpers";

const V8_SIDE: []const u8 =
    "<!doctype html><html><head><meta charset=\"utf-8\" /></head><body>" ++
    "<script>" ++
    "  function Component(props) { this.props = props; this.refs = {}; }" ++
    "  Component.prototype.isReactComponent = {};" ++
    "  Component.prototype.setState = function () {};" ++
    "  globalThis.Component = Component;" ++
    "  globalThis.__ksProbeFn = function () {" ++
    "    var K = globalThis.__K;" ++
    "    var inst = new K(1);" ++
    "    var B = K.bind(null);" ++
    "    return {" ++
    "      boundIsFn: typeof B === 'function'," ++
    "      boundNew: new B(9).v," ++
    "      called: K.call({}, 1) === undefined," ++
    "      isInstance: inst instanceof K," ++
    "      protoIdentity: Object.getPrototypeOf(inst) === K.prototype," ++
    "      tag: K.tag," ++
    "      hasCall: K.call === Function.prototype.call," ++
    "      hasBind: K.bind === Function.prototype.bind," ++
    "      toStringOk: typeof Function.prototype.toString.call(K) === 'string'," ++
    "    };" ++
    "  };" ++
    "  globalThis.__ksProbeFunctionPrototype = function (fp) {" ++
    "    return {" ++
    "      hasCall: fp.call === Function.prototype.call," ++
    "      hasApply: fp.apply === Function.prototype.apply," ++
    "      hasBind: fp.bind === Function.prototype.bind," ++
    "      hasToString: fp.toString === Function.prototype.toString," ++
    "    };" ++
    "  };" ++
    "  globalThis.__ksDescribeProto = function (names) {" ++
    "    var out = {};" ++
    "    for (var i = 0; i < names.length; i++) {" ++
    "      var name = names[i];" ++
    "      var f = arguments[i + 1];" ++
    "      try {" ++
    "        var d = Object.getOwnPropertyDescriptor(f, 'prototype');" ++
    "        out[name] = {" ++
    "          keys: Reflect.ownKeys(f).indexOf('prototype') >= 0," ++
    "          hasPrototype: 'prototype' in f," ++
    "          writable: d.writable," ++
    "          configurable: d.configurable," ++
    "          value: d.value === undefined ? 'undefined' : d.value === f.prototype ? 'same-as-get' : 'other'," ++
    "        };" ++
    "      } catch (e) {" ++
    "        out[name] = { threw: String(e && e.message || e) };" ++
    "      }" ++
    "    }" ++
    "    return out;" ++
    "  };" ++
    "  var isProtoOf = Object.prototype.isPrototypeOf;" ++
    "  function Brand(v) { this._v = v; this.text = this.describe(); this.value = v; }" ++
    "  Brand.prototype.describe = function () {" ++
    "    if (!isProtoOf.call(Brand.prototype, this)) throw new TypeError('Illegal invocation');" ++
    "    return 'brand:' + this._v;" ++
    "  };" ++
    "  Object.defineProperty(Brand.prototype, 'value', {" ++
    "    get: function () { if (!isProtoOf.call(Brand.prototype, this)) throw new TypeError('Illegal invocation'); return this._v; }," ++
    "    set: function (v) { if (!isProtoOf.call(Brand.prototype, this)) throw new TypeError('Illegal invocation'); this._v = v; this.text = this.describe(); }," ++
    "    configurable: true," ++
    "  });" ++
    "  globalThis.Brand = Brand;" ++
    "  globalThis.__ksReadInst = function (inst, Sub) {" ++
    "    try {" ++
    "      return {" ++
    "        describe: inst.describe()," ++
    "        value: inst.value," ++
    "        extra: inst.extra()," ++
    "        ownKeys: Object.keys(inst)," ++
    "        ctorIsSub: inst.constructor === Sub," ++
    "        isSub: inst instanceof Sub," ++
    "        isBrand: inst instanceof Brand," ++
    "        superIsBrand: Object.getPrototypeOf(Sub) === Brand," ++
    "      };" ++
    "    } catch (e) { return { threw: String(e && e.message || e) }; }" ++
    "  };" ++
    "  globalThis.__ksForIn = function (inst) {" ++
    "    var out = []; for (var k in inst) out.push(k); return out;" ++
    "  };" ++
    "  globalThis.__ksMount = function (Ctor, props) {" ++
    "    try {" ++
    "      var isClass = !!(Ctor.prototype && Ctor.prototype.isReactComponent);" ++
    "      var inst = new Ctor(props);" ++
    "      var state = inst.state == null ? null : inst.state;" ++
    "      var derived = typeof Ctor.getDerivedStateFromProps === 'function' ? Ctor.getDerivedStateFromProps(props, state) : 'none';" ++
    "      return {" ++
    "        isClass: isClass," ++
    "        stateKeys: state ? Object.keys(state) : null," ++
    "        instKeys: Object.keys(inst)," ++
    "        protoKeysLeaked: Object.keys(Component.prototype)," ++
    "        derived: derived," ++
    "        defaultProps: Ctor.defaultProps || null," ++
    "        displayName: Ctor.displayName || null," ++
    "        ownKeys: Reflect.ownKeys(Ctor).map(String)," ++
    "        protoDescConfigurable: Object.getOwnPropertyDescriptor(Ctor, 'prototype').configurable," ++
    "        protoDescWritable: Object.getOwnPropertyDescriptor(Ctor, 'prototype').writable," ++
    "        called: Ctor === Component ? 'UNWRAPPED-TO-SUPER' : 'own'," ++
    "      };" ++
    "    } catch (e) { return { threw: String(e && e.message || e) }; }" ++
    "  };" ++
    "</script></body></html>";

pub fn runSuite(port: u16, dir: []const u8, case_filter: []const u8): bool {
    let gpa: std.heap.DebugAllocator(.{}) = .init;
    defer * = gpa.deinit();
    const alloc: std.mem.Allocator = gpa.allocator();

    let passed: u32 = 0;
    let failed: u32 = 0;

    let client = CdpClient.launch(alloc, port, dir) catch |e| {
        std.debug.print("[e2e_bridge_inherit_v8] launch error: {any}\n", .{e});
        return false;
    };
    defer client.deinit();
    defer client.close();

    if (shouldRunCase(case_filter, "a babel-transpiled boa subclass of a V8 class mounts like React expects")) {
        const set_ok = client.setContent(V8_SIDE);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  function _defineProperty(o, k, v) { if (k in o) Object.defineProperty(o, k, { value: v, enumerable: true, configurable: true, writable: true }); else o[k] = v; return o; }" ++
            "  function _assertThisInitialized(s) { if (s === void 0) throw new ReferenceError('this not init'); return s; }" ++
            "  function _setPrototypeOf(o, p) { return (_setPrototypeOf = Object.setPrototypeOf ? Object.setPrototypeOf.bind() : function (o, p) { o.__proto__ = p; return o; })(o, p); }" ++
            "  function _getPrototypeOf(o) { return (_getPrototypeOf = Object.setPrototypeOf ? Object.getPrototypeOf.bind() : function (o) { return o.__proto__ || Object.getPrototypeOf(o); })(o); }" ++
            "  function _inherits(sub, sup) { sub.prototype = Object.create(sup && sup.prototype, { constructor: { value: sub, writable: true, configurable: true } }); Object.defineProperty(sub, 'prototype', { writable: false }); if (sup) _setPrototypeOf(sub, sup); }" ++
            "  function _isNativeReflectConstruct() { try { var t = !Boolean.prototype.valueOf.call(Reflect.construct(Boolean, [], function () {})); } catch (t) {} return (_isNativeReflectConstruct = function () { return !!t; })(); }" ++
            "  function _possibleConstructorReturn(self, call) { if (call && (typeof call === 'object' || typeof call === 'function')) return call; if (call !== void 0) throw new TypeError('Derived ctors'); return _assertThisInitialized(self); }" ++
            "  function _createSuper(Derived) { var hasNative = _isNativeReflectConstruct(); return function () { var Super = _getPrototypeOf(Derived), result; if (hasNative) { var NewTarget = _getPrototypeOf(this).constructor; result = Reflect.construct(Super, arguments, NewTarget); } else { result = Super.apply(this, arguments); } return _possibleConstructorReturn(this, result); }; }" ++
            "  var List = (function (_Component) {" ++
            "    _inherits(List, _Component);" ++
            "    var _super = _createSuper(List);" ++
            "    function List() {" ++
            "      var _this;" ++
            "      for (var _len = arguments.length, args = new Array(_len), _key = 0; _key < _len; _key++) args[_key] = arguments[_key];" ++
            "      _defineProperty(_assertThisInitialized(_this = _super.call.apply(_super, [this].concat(args))), 'state', { keyEntities: [] });" ++
            "      _defineProperty(_assertThisInitialized(_this), 'removeKey', function (k) { return k; });" ++
            "      return _this;" ++
            "    }" ++
            "    List.getDerivedStateFromProps = function (props, prevState) { return { keyEntities: prevState.keyEntities.length + props.keys.length }; };" ++
            "    List.defaultProps = { component: 'div' };" ++
            "    List.displayName = 'CSSMotionList';" ++
            "    return List;" ++
            "  })(Component);" ++
            "  const out = __ksMount(List, { keys: [1, 2, 3] });" ++
            "  return out.threw === undefined" ++
            "    && out.called === 'own'" ++
            "    && out.isClass === true" ++
            "    && JSON.stringify(out.stateKeys) === JSON.stringify(['keyEntities'])" ++
            "    && ['props', 'refs', 'state', 'removeKey'].every((k) => out.instKeys.includes(k))" ++
            "    && JSON.stringify(out.protoKeysLeaked) === JSON.stringify(['isReactComponent', 'setState'])" ++
            "    && out.derived && out.derived.keyEntities === 3" ++
            "    && out.defaultProps && out.defaultProps.component === 'div'" ++
            "    && out.displayName === 'CSSMotionList'" ++
            "    && ['prototype', 'getDerivedStateFromProps', 'defaultProps'].every((k) => out.ownKeys.includes(k))" ++
            "    && out.protoDescConfigurable === false" ++
            "    && out.protoDescWritable === false;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_inherit_v8",
            *passed,
            *failed,
            "a babel-transpiled boa subclass of a V8 class mounts like React expects",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a boa function with a V8 function as its [[Prototype]] is not unwrapped to it")) {
        const set_ok = client.setContent(V8_SIDE);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  var r = {};" ++
            "  function G() { r.ran = true; this.z = 1; }" ++
            "  Object.setPrototypeOf(G, Component);" ++
            "  var m = __ksMount(G, {});" ++
            "  return m.threw === undefined && r.ran === true && m.called === 'own' && JSON.stringify(m.instKeys) === JSON.stringify(['z']);" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_inherit_v8",
            *passed,
            *failed,
            "a boa function with a V8 function as its [[Prototype]] is not unwrapped to it",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a set through a bridged prototype lands on the receiver")) {
        const set_ok = client.setContent(V8_SIDE);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  var d = Object.create(Component.prototype);" ++
            "  d.z = 1;" ++
            "  d.z = 2;" ++
            "  Object.defineProperty(Component.prototype, 'viaSetter', { set: function (v) { this.setterSaw = v; }, configurable: true });" ++
            "  d.viaSetter = 's';" ++
            "  var own = Object.keys(d);" ++
            "  var leaked = Object.keys(Component.prototype).filter((k) => k === 'z' || k === 'setterSaw');" ++
            "  return JSON.stringify(own) === JSON.stringify(['z', 'setterSaw'])" ++
            "    && d.z === 2" ++
            "    && leaked.length === 0" ++
            "    && d.setterSaw === 's';" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_inherit_v8",
            *passed,
            *failed,
            "a set through a bridged prototype lands on the receiver",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "V8 reads through a boa subclass prototype resolve on the V8 super with the receiver")) {
        const set_ok = client.setContent(V8_SIDE);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  class Sub extends globalThis.Brand { extra() { return this.value * 2; } }" ++
            "  const r = {};" ++
            "  try {" ++
            "    const inst = new Sub(21);" ++
            "    r.text = inst.text;" ++
            "    r.boaExtra = inst.extra();" ++
            "    inst.value = 5;" ++
            "    r.afterSet = [inst.value, inst._v, inst.text];" ++
            "    r.v8 = __ksReadInst(inst, Sub);" ++
            "    r.isSubBoa = inst instanceof Sub;" ++
            "  } catch (e) {" ++
            "    return false;" ++
            "  }" ++
            "  return r.text === 'brand:21'" ++
            "    && r.boaExtra === 42" ++
            "    && JSON.stringify(r.afterSet) === JSON.stringify([5, 5, 'brand:5'])" ++
            "    && r.v8.describe === 'brand:5'" ++
            "    && r.v8.value === 5" ++
            "    && r.v8.extra === 10" ++
            "    && JSON.stringify(r.v8.ownKeys) === JSON.stringify(['_v', 'text'])" ++
            "    && r.v8.ctorIsSub === true" ++
            "    && r.v8.isSub === true" ++
            "    && r.v8.isBrand === true" ++
            "    && r.v8.superIsBrand === true" ++
            "    && r.isSubBoa === true;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_inherit_v8",
            *passed,
            *failed,
            "V8 reads through a boa subclass prototype resolve on the V8 super with the receiver",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "a bridged function's prototype descriptor mirrors Boa's writability")) {
        const set_ok = client.setContent(V8_SIDE);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  function Plain() {}" ++
            "  class Klass { m() {} }" ++
            "  const arrow = () => 1;" ++
            "  async function asyncFn() {}" ++
            "  const method = ({ m() {} }).m;" ++
            "  function Dated() {}" ++
            "  Object.setPrototypeOf(Dated, Date);" ++
            "  Dated.prototype = Date.prototype;" ++
            "  const r = __ksDescribeProto(['Plain', 'Klass', 'arrow', 'asyncFn', 'method', 'Dated'], Plain, Klass, arrow, asyncFn, method, Dated);" ++
            "  const eq = (a, b) => JSON.stringify(a) === JSON.stringify(b);" ++
            "  const noProto = { keys: true, hasPrototype: true, writable: false, configurable: false, value: 'undefined' };" ++
            "  return eq(r.Plain, { keys: true, hasPrototype: true, writable: true, configurable: false, value: 'same-as-get' })" ++
            "    && eq(r.Klass, { keys: true, hasPrototype: true, writable: false, configurable: false, value: 'same-as-get' })" ++
            "    && eq(r.arrow, noProto) && eq(r.asyncFn, noProto) && eq(r.method, noProto)" ++
            "    && eq(r.Dated, { keys: true, hasPrototype: true, writable: true, configurable: false, value: 'same-as-get' })" ++
            "    && (new Plain() instanceof Plain) === true" ++
            "    && (new Klass().m === Klass.prototype.m)" ++
            "    && arrow() === 1;" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_inherit_v8",
            *passed,
            *failed,
            "a bridged function's prototype descriptor mirrors Boa's writability",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "Function.prototype methods and instanceof on a bridged boa function stay V8's")) {
        const set_ok = client.setContent(V8_SIDE);
        const p1 = client.evalTrue(
            "(() => {" ++
            "  function K(v) { this.v = v; }" ++
            "  K.prototype.get = function () { return this.v; };" ++
            "  K.tag = 'static';" ++
            "  globalThis.__K = K;" ++
            "  const out = __ksProbeFn();" ++
            "  return out.boundIsFn === true && out.boundNew === 9 && out.called === true" ++
            "    && out.isInstance === true && out.protoIdentity === true && out.tag === 'static'" ++
            "    && out.hasCall === true && out.hasBind === true && out.toStringOk === true;" ++
            "})()",
        );
        const p2 = client.evalTrue(
            "(() => {" ++
            "  const fp = __ksProbeFunctionPrototype(Function.prototype);" ++
            "  return fp.hasCall === true && fp.hasApply === true && fp.hasBind === true && fp.hasToString === true;" ++
            "})()",
        );
        const ok = set_ok && p1 && p2;
        checkCase(
            "e2e_bridge_inherit_v8",
            *passed,
            *failed,
            "Function.prototype methods and instanceof on a bridged boa function stay V8's",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "V8 for-in sees Boa's real prototype enumerability")) {
        const set_ok = client.setContent(V8_SIDE);
        const ok = set_ok && client.evalTrue(
            "(() => {" ++
            "  class Klass { constructor() { this.a = 1; } m() {} }" ++
            "  Klass.prototype.p = 2;" ++
            "  function Legacy() { this.a = 1; }" ++
            "  Legacy.prototype.m = function () {};" ++
            "  const out = { klass: __ksForIn(new Klass()), legacy: __ksForIn(new Legacy()) };" ++
            "  return JSON.stringify(out) === JSON.stringify({ klass: ['a', 'p'], legacy: ['a', 'm'] });" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_inherit_v8",
            *passed,
            *failed,
            "V8 for-in sees Boa's real prototype enumerability",
            ok,
        );
    }

    if (shouldRunCase(case_filter, "boa class instances clone across every structured-clone boundary")) {
        const set_ok = client.setContent(V8_SIDE);
        const ok = set_ok && client.evalTrue(
            "(async () => {" ++
            "  class K { constructor() { this.a = 1; } }" ++
            "  const direct = structuredClone(new K());" ++
            "  const nested = structuredClone([new K()]);" ++
            "  const windowMessage = new Promise((resolve) => {" ++
            "    window.addEventListener('message', (event) => resolve(event.data), { once: true });" ++
            "    window.postMessage(new K(), '*');" ++
            "  });" ++
            "  const channelMessage = new Promise((resolve) => {" ++
            "    const channel = new MessageChannel();" ++
            "    channel.port1.onmessage = (event) => resolve(event.data);" ++
            "    channel.port2.postMessage(new K());" ++
            "  });" ++
            "  const broadcast = new BroadcastChannel('clone-probe');" ++
            "  broadcast.postMessage(new K());" ++
            "  broadcast.close();" ++
            "  const out = { direct, nested, windowMessage: await windowMessage, channelMessage: await channelMessage, broadcast: 'ok' };" ++
            "  return JSON.stringify(out) === JSON.stringify({ direct: { a: 1 }, nested: [{ a: 1 }], windowMessage: { a: 1 }, channelMessage: { a: 1 }, broadcast: 'ok' });" ++
            "})()",
        );
        checkCase(
            "e2e_bridge_inherit_v8",
            *passed,
            *failed,
            "boa class instances clone across every structured-clone boundary",
            ok,
        );
    }

    std.debug.print("[e2e_bridge_inherit_v8] Summary: passed={d}, failed={d}\n", .{ passed, failed });
    return failed == 0;
}
