// test/e2e/cp/test_direct_cdp_e2e_batch36.cp
// Pure CP Direct-to-Kernel CDP E2E Test Suite - Batch 36 (4-thread concurrent, 32MB stack)
//
// 1:1 complete replication of 8 uncovered pure DOM/CSS/Layout/JS/CDP suites:
//   1. asset-import-stub (test/e2e/asset-import-stub.e2e.test.ts)
//   2. bridge-v8-defines-on-boa (test/e2e/bridge-v8-defines-on-boa.e2e.test.ts)
//   3. bridge-inherit-v8 (test/e2e/bridge-inherit-v8.e2e.test.ts)
//   4. css-typed-om (test/e2e/css-typed-om.e2e.test.ts)
//   5. fetch-init-headers (test/e2e/fetch-init-headers.e2e.test.ts)
//   6. input-reply-origin (test/e2e/input-reply-origin.e2e.test.ts)
//   7. tldraw-app-shell (test/e2e/tldraw-app-shell.e2e.test.ts)
//   8. wpt-regression-debt (test/e2e/wpt-regression-debt.e2e.test.ts)

import { DirectCdpClient } from "./direct_cdp.cp";
import { inflate } from "cap:pack";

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

struct DecodedPng {
    width: u32,
    height: u32,
    rgba: []u8,
}

fn readBeU32(b: []const u8, off: usize): u32 {
    return (@as(u32, b[off]) << 24) |
        (@as(u32, b[off + 1]) << 16) |
        (@as(u32, b[off + 2]) << 8) |
        @as(u32, b[off + 3]);
}

fn paethPredictor(a: u8, b: u8, c: u8): u8 {
    const ai: i32 = @as(i32, a);
    const bi: i32 = @as(i32, b);
    const ci: i32 = @as(i32, c);
    const p: i32 = ai + bi - ci;
    const pa: i32 = @intCast(@abs(p - ai));
    const pb: i32 = @intCast(@abs(p - bi));
    const pc: i32 = @intCast(@abs(p - ci));
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

fn decodePng(alloc: std.mem.Allocator, png: []const u8): (DecodedPng)? {
    if (png.len < 8) return null;
    let off: usize = 8;
    let width: u32 = 0;
    let height: u32 = 0;
    let color_type: u8 = 6;

    let idat: std.ArrayList(u8) = .empty;
    defer idat.deinit(alloc);

    while (off + 12 <= png.len) {
        const len = readBeU32(png, off);
        const ctype = png[off + 4 .. off + 8];
        if (off + 12 + len > png.len) break;
        const body = png[off + 8 .. off + 8 + len];
        if (std.mem.eql(u8, ctype, "IHDR")) {
            if (body.len < 13) return null;
            width = readBeU32(body, 0);
            height = readBeU32(body, 4);
            color_type = body[9];
            if (body[8] != 8 || body[12] != 0 || (color_type != 6 && color_type != 2)) {
                return null;
            }
        } else if (std.mem.eql(u8, ctype, "IDAT")) {
            idat.appendSlice(alloc, body) catch return null;
        } else if (std.mem.eql(u8, ctype, "IEND")) {
            break;
        }
        off += 12 + len;
    }

    if (width == 0 || height == 0 || idat.items.len == 0) return null;
    const raw = inflate(idat.items) ?? return null;

    const bpp: usize = if (color_type == 6) 4 else 3;
    const stride: usize = @as(usize, width) * bpp;
    const expected_raw: usize = @as(usize, height) * (1 + stride);
    if (raw.len < expected_raw) return null;

    let line = alloc.alloc(u8, stride) catch return null;
    defer alloc.free(line);
    const prev = alloc.alloc(u8, stride) catch return null;
    defer alloc.free(prev);
    @memset(prev, 0);

    const out_len: usize = @as(usize, width) * @as(usize, height) * 4;
    let rgba = alloc.alloc(u8, out_len) catch return null;
    errdefer alloc.free(rgba);

    let src: usize = 0;
    let y: u32 = 0;
    while (y < height) : (y += 1) {
        const filter = raw[src];
        src += 1;
        let i: usize = 0;
        while (i < stride) : (i += 1) {
            const x = raw[src + i];
            const a: u8 = if (i >= bpp) line[i - bpp] else 0;
            const b: u8 = prev[i];
            const c: u8 = if (i >= bpp) prev[i - bpp] else 0;
            let val: u16 = @as(u16, x);
            if (filter == 1) {
                val = @as(u16, x) + @as(u16, a);
            } else if (filter == 2) {
                val = @as(u16, x) + @as(u16, b);
            } else if (filter == 3) {
                val = @as(u16, x) + ((@as(u16, a) + @as(u16, b)) >> 1);
            } else if (filter == 4) {
                val = @as(u16, x) + @as(u16, paethPredictor(a, b, c));
            }
            line[i] = @truncate(val & 0xFF);
        }
        src += stride;

        let x: u32 = 0;
        while (x < width) : (x += 1) {
            const spx = @as(usize, x) * bpp;
            const dpx = (@as(usize, y) * @as(usize, width) + @as(usize, x)) * 4;
            rgba[dpx] = line[spx];
            rgba[dpx + 1] = line[spx + 1];
            rgba[dpx + 2] = line[spx + 2];
            rgba[dpx + 3] = if (bpp == 4) line[spx + 3] else 255;
        }
        @memcpy(prev, line);
    }

    return DecodedPng{
        width: width,
        height: height,
        rgba: rgba,
    };
}

fn extractJsonString(json: []const u8, key: []const u8): ([]const u8)? {
    let pat_buf: [128]u8 = undefined;
    const pat = std.fmt.bufPrint(&pat_buf, "\"{s}\":\"", .{key}) catch return null;
    const pos = std.mem.indexOf(u8, json, pat) ?? return null;
    const start = pos + pat.len;
    let i = start;
    while (i < json.len) : (i += 1) {
        if (json[i] == '\\') {
            i += 1;
            continue;
        }
        if (json[i] == '"') {
            return json[start..i];
        }
    }
    return null;
}

fn captureScreenshotPng(client: *DirectCdpClient, alloc: std.mem.Allocator): ([]u8)? {
    const res = client.send("Page.captureScreenshot", "{\"format\":\"png\"}") catch return null;
    defer client.alloc.free(res);
    const b64 = extractJsonString(res, "data") ?? return null;
    const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64) catch return null;
    const out = alloc.alloc(u8, dec_len) catch return null;
    std.base64.standard.Decoder.decode(out, b64) catch {
        alloc.free(out);
        return null;
    };
    return out;
}

fn dispatchMouseEvent(client: *DirectCdpClient, event_type: []const u8, x: i32, y: i32, button: []const u8, click_count: i32): bool {
    let buf: [256]u8 = undefined;
    const params = if (click_count > 0)
        std.fmt.bufPrint(&buf, "{{\"type\":\"{s}\",\"x\":{d},\"y\":{d},\"button\":\"{s}\",\"clickCount\":{d}}}", .{ event_type, x, y, button, click_count }) catch return false
    else
        std.fmt.bufPrint(&buf, "{{\"type\":\"{s}\",\"x\":{d},\"y\":{d},\"buttons\":0}}", .{ event_type, x, y }) catch return false;
    const res = client.send("Input.dispatchMouseEvent", params) catch return false;
    defer client.alloc.free(res);
    return std.mem.indexOf(u8, res, "\"error\"") == null;
}

fn mouseMove(client: *DirectCdpClient, x: i32, y: i32): bool {
    return dispatchMouseEvent(client, "mouseMoved", x, y, "none", 0);
}

fn mouseClick(client: *DirectCdpClient, x: i32, y: i32): bool {
    if (!dispatchMouseEvent(client, "mouseMoved", x, y, "none", 0)) return false;
    if (!dispatchMouseEvent(client, "mousePressed", x, y, "left", 1)) return false;
    return dispatchMouseEvent(client, "mouseReleased", x, y, "left", 1);
}

// ============================================================================
// 1. asset-import-stub (test/e2e/asset-import-stub.e2e.test.ts)
// ============================================================================
fn runAssetImportStub(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(
        "<!doctype html><title>start</title><script type=\"module\">\n" ++
        "  import \"./style.css?*/document.title=1;/*\";\n" ++
        "  document.body.dataset.done = \"1\";\n" ++
        "</script>",
    );
    if (ok) {
        ok = waitEvalTrue(client, "document.body && document.body.dataset.done === '1'", 100);
    }
    if (ok) {
        ok = client.evalTrue("document.title === 'start'");
    }
    recordCase(res, "asset-import-stub", ok);
}

// ============================================================================
// 2. bridge-v8-defines-on-boa (test/e2e/bridge-v8-defines-on-boa.e2e.test.ts)
// ============================================================================
const V8_HELPERS_HTML =
    "<!doctype html><script>\n" ++
    "  window.__wpD = (e, d) => {\n" ++
    "    if (Array.isArray(d))\n" ++
    "      for (var a = 0; a < d.length; ) {\n" ++
    "        var b = d[a++], n = d[a++];\n" ++
    "        var c = n === 0 ? { enumerable: true, value: d[a++] } : { enumerable: true, get: n };\n" ++
    "        Object.prototype.hasOwnProperty.call(e, b) || Object.defineProperty(e, b, c);\n" ++
    "      }\n" ++
    "    else\n" ++
    "      for (var k in d)\n" ++
    "        Object.prototype.hasOwnProperty.call(d, k) &&\n" ++
    "          !Object.prototype.hasOwnProperty.call(e, k) &&\n" ++
    "          Object.defineProperty(e, k, { enumerable: true, get: d[k] });\n" ++
    "  };\n" ++
    "  window.__same = (a, b) => a === b;\n" ++
    "  window.__redefineEnumerable = (o, k) => {\n" ++
    "    Object.defineProperty(o, k, { enumerable: true });\n" ++
    "    return o[k];\n" ++
    "  };\n" ++
    "  window.__descFromV8 = (o, k) => {\n" ++
    "    const d = Object.getOwnPropertyDescriptor(o, k);\n" ++
    "    return [typeof d.get, d.get(), d.enumerable, d.configurable].join(':');\n" ++
    "  };\n" ++
    "</script>";

fn runBridgeV8DefinesOnBoa(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.setContent(V8_HELPERS_HTML);
    if (ok) {
        ok = client.evalTrue(
            "(() => {\n" ++
            "  const helper = (name) => {\n" ++
            "    const f = Reflect.get(globalThis, name);\n" ++
            "    if (typeof f !== 'function') throw new Error('missing ' + name);\n" ++
            "    return (...args) => Reflect.apply(f, undefined, args);\n" ++
            "  };\n" ++
            "  const g = {\n" ++
            "    __wpD: helper('__wpD'),\n" ++
            "    __same: helper('__same'),\n" ++
            "    __descFromV8: helper('__descFromV8'),\n" ++
            "    __redefineEnumerable: helper('__redefineEnumerable'),\n" ++
            "  };\n" ++
            "  const attempt = (f) => {\n" ++
            "    try { return f(); } catch (e) { return 'threw: ' + (e instanceof Error ? e.message : String(e)); }\n" ++
            "  };\n" ++
            "  const fn = () => 1;\n" ++
            "  const objectForm = {}, arrayForm = {}, viaDefine = {}, redefined = {};\n" ++
            "  const out = {\n" ++
            "    sameWrapper: g.__same(fn, fn),\n" ++
            "    objectForm: attempt(() => { g.__wpD(objectForm, { A: () => 'a', B: () => 'b' }); return '' + objectForm.A + objectForm.B; }),\n" ++
            "    arrayForm: attempt(() => { g.__wpD(arrayForm, ['V', 0, 42, 'G', () => 'g']); return '' + arrayForm.V + arrayForm.G; }),\n" ++
            "    descFromV8: attempt(() => { g.__wpD(viaDefine, { K: () => 'got' }); return g.__descFromV8(viaDefine, 'K') + ' ' + g.__descFromV8(viaDefine, 'K'); }),\n" ++
            "    partialRedefine: attempt(() => { g.__wpD(redefined, { R: () => 'kept' }); return g.__redefineEnumerable(redefined, 'R'); }),\n" ++
            "  };\n" ++
            "  return out.sameWrapper === true && out.objectForm === 'ab' && out.arrayForm === '42g' &&\n" ++
            "    out.descFromV8 === 'function:got:true:false function:got:true:false' && out.partialRedefine === 'kept';\n" ++
            "})()",
        );
    }
    recordCase(res, "bridge-v8-defines-on-boa", ok);
}

// ============================================================================
// 3. bridge-inherit-v8 (test/e2e/bridge-inherit-v8.e2e.test.ts)
// ============================================================================
const V8_SIDE_HTML =
    "<!doctype html><html><head><meta charset=\"utf-8\" /></head><body><script>\n" ++
    "  function Component(props) { this.props = props; this.refs = {}; }\n" ++
    "  Component.prototype.isReactComponent = {};\n" ++
    "  Component.prototype.setState = function () {};\n" ++
    "  globalThis.Component = Component;\n" ++
    "  globalThis.__ksProbeFn = function () {\n" ++
    "    var K = globalThis.__K;\n" ++
    "    var inst = new K(1);\n" ++
    "    var B = K.bind(null);\n" ++
    "    return {\n" ++
    "      boundIsFn: typeof B === 'function', boundNew: new B(9).v,\n" ++
    "      called: K.call({}, 1) === undefined, isInstance: inst instanceof K,\n" ++
    "      protoIdentity: Object.getPrototypeOf(inst) === K.prototype, tag: K.tag,\n" ++
    "      hasCall: K.call === Function.prototype.call, hasBind: K.bind === Function.prototype.bind,\n" ++
    "      toStringOk: typeof Function.prototype.toString.call(K) === 'string',\n" ++
    "    };\n" ++
    "  };\n" ++
    "  globalThis.__ksProbeFunctionPrototype = function (fp) {\n" ++
    "    return { hasCall: fp.call === Function.prototype.call, hasApply: fp.apply === Function.prototype.apply, hasBind: fp.bind === Function.prototype.bind, hasToString: fp.toString === Function.prototype.toString };\n" ++
    "  };\n" ++
    "  globalThis.__ksDescribeProto = function (names) {\n" ++
    "    var out = {};\n" ++
    "    for (var i = 0; i < names.length; i++) {\n" ++
    "      var name = names[i], f = arguments[i + 1];\n" ++
    "      try {\n" ++
    "        var d = Object.getOwnPropertyDescriptor(f, 'prototype');\n" ++
    "        out[name] = { keys: Reflect.ownKeys(f).indexOf('prototype') >= 0, hasPrototype: 'prototype' in f, writable: d.writable, configurable: d.configurable, value: d.value === undefined ? 'undefined' : d.value === f.prototype ? 'same-as-get' : 'other' };\n" ++
    "      } catch (e) { out[name] = { threw: String(e && e.message || e) }; }\n" ++
    "    }\n" ++
    "    return out;\n" ++
    "  };\n" ++
    "  var isProtoOf = Object.prototype.isPrototypeOf;\n" ++
    "  function Brand(v) { this._v = v; this.text = this.describe(); this.value = v; }\n" ++
    "  Brand.prototype.describe = function () { if (!isProtoOf.call(Brand.prototype, this)) throw new TypeError('Illegal invocation'); return 'brand:' + this._v; };\n" ++
    "  Object.defineProperty(Brand.prototype, 'value', {\n" ++
    "    get: function () { if (!isProtoOf.call(Brand.prototype, this)) throw new TypeError('Illegal invocation'); return this._v; },\n" ++
    "    set: function (v) { if (!isProtoOf.call(Brand.prototype, this)) throw new TypeError('Illegal invocation'); this._v = v; this.text = this.describe(); },\n" ++
    "    configurable: true,\n" ++
    "  });\n" ++
    "  globalThis.Brand = Brand;\n" ++
    "  globalThis.__ksReadInst = function (inst, Sub) {\n" ++
    "    try { return { describe: inst.describe(), value: inst.value, extra: inst.extra(), ownKeys: Object.keys(inst), ctorIsSub: inst.constructor === Sub, isSub: inst instanceof Sub, isBrand: inst instanceof Brand, superIsBrand: Object.getPrototypeOf(Sub) === Brand }; }\n" ++
    "    catch (e) { return { threw: String(e && e.message || e) }; }\n" ++
    "  };\n" ++
    "  globalThis.__ksForIn = function (inst) { var out = []; for (var k in inst) out.push(k); return out; };\n" ++
    "  globalThis.__ksMount = function (Ctor, props) {\n" ++
    "    try {\n" ++
    "      var isClass = !!(Ctor.prototype && Ctor.prototype.isReactComponent);\n" ++
    "      var inst = new Ctor(props);\n" ++
    "      var state = inst.state == null ? null : inst.state;\n" ++
    "      var derived = typeof Ctor.getDerivedStateFromProps === 'function' ? Ctor.getDerivedStateFromProps(props, state) : 'none';\n" ++
    "      return { isClass, stateKeys: state ? Object.keys(state) : null, instKeys: Object.keys(inst), protoKeysLeaked: Object.keys(Component.prototype), derived, defaultProps: Ctor.defaultProps || null, displayName: Ctor.displayName || null, ownKeys: Reflect.ownKeys(Ctor).map(String), protoDescConfigurable: Object.getOwnPropertyDescriptor(Ctor, 'prototype').configurable, protoDescWritable: Object.getOwnPropertyDescriptor(Ctor, 'prototype').writable, called: Ctor === Component ? 'UNWRAPPED-TO-SUPER' : 'own' };\n" ++
    "    } catch (e) { return { threw: String(e && e.message || e) }; }\n" ++
    "  };\n" ++
    "</script></body></html>";

fn runBridgeInheritV8(client: *DirectCdpClient, res: *SuiteResult) {
    // Case 1: babel-transpiled subclass mounts like React expects
    let ok1 = client.setContent(V8_SIDE_HTML);
    if (ok1) {
        ok1 = client.evalTrue(
            "(() => {\n" ++
            "  function _defineProperty(o, k, v) { if (k in o) Object.defineProperty(o, k, { value: v, enumerable: true, configurable: true, writable: true }); else o[k] = v; return o; }\n" ++
            "  function _assertThisInitialized(s) { if (s === void 0) throw new ReferenceError('uninit'); return s; }\n" ++
            "  function _setPrototypeOf(o, p) { return (_setPrototypeOf = Object.setPrototypeOf ? Object.setPrototypeOf.bind() : function (o, p) { o.__proto__ = p; return o; })(o, p); }\n" ++
            "  function _getPrototypeOf(o) { return (_getPrototypeOf = Object.setPrototypeOf ? Object.getPrototypeOf.bind() : function (o) { return o.__proto__ || Object.getPrototypeOf(o); })(o); }\n" ++
            "  function _inherits(sub, sup) { sub.prototype = Object.create(sup && sup.prototype, { constructor: { value: sub, writable: true, configurable: true } }); Object.defineProperty(sub, 'prototype', { writable: false }); if (sup) _setPrototypeOf(sub, sup); }\n" ++
            "  function _isNativeReflectConstruct() { try { var t = !Boolean.prototype.valueOf.call(Reflect.construct(Boolean, [], function () {})); } catch (t) {} return (_isNativeReflectConstruct = function () { return !!t; })(); }\n" ++
            "  function _possibleConstructorReturn(self, call) { if (call && (typeof call === 'object' || typeof call === 'function')) return call; if (call !== void 0) throw new TypeError('Derived'); return _assertThisInitialized(self); }\n" ++
            "  function _createSuper(Derived) { var hasNative = _isNativeReflectConstruct(); return function () { var Super = _getPrototypeOf(Derived), result; if (hasNative) { var NewTarget = _getPrototypeOf(this).constructor; result = Reflect.construct(Super, arguments, NewTarget); } else { result = Super.apply(this, arguments); } return _possibleConstructorReturn(this, result); }; }\n" ++
            "  var List = (function (_Component) {\n" ++
            "    _inherits(List, _Component); var _super = _createSuper(List);\n" ++
            "    function List() { var _this; for (var _len = arguments.length, args = new Array(_len), _key = 0; _key < _len; _key++) args[_key] = arguments[_key]; _defineProperty(_assertThisInitialized(_this = _super.call.apply(_super, [this].concat(args))), 'state', { keyEntities: [] }); _defineProperty(_assertThisInitialized(_this), 'removeKey', function (k) { return k; }); return _this; }\n" ++
            "    List.getDerivedStateFromProps = function (props, prevState) { return { keyEntities: prevState.keyEntities.length + props.keys.length }; };\n" ++
            "    List.defaultProps = { component: 'div' }; List.displayName = 'CSSMotionList'; return List;\n" ++
            "  })(Component);\n" ++
            "  const out = __ksMount(List, { keys: [1, 2, 3] });\n" ++
            "  return out.threw === undefined && out.called === 'own' && out.isClass === true &&\n" ++
            "    JSON.stringify(out.stateKeys) === '[\"keyEntities\"]' &&\n" ++
            "    ['props', 'refs', 'state', 'removeKey'].every((k) => out.instKeys.includes(k)) &&\n" ++
            "    JSON.stringify(out.protoKeysLeaked) === '[\"isReactComponent\",\"setState\"]' &&\n" ++
            "    JSON.stringify(out.derived) === '{\"keyEntities\":3}' &&\n" ++
            "    JSON.stringify(out.defaultProps) === '{\"component\":\"div\"}' &&\n" ++
            "    out.displayName === 'CSSMotionList' &&\n" ++
            "    ['prototype', 'getDerivedStateFromProps', 'defaultProps'].every((k) => out.ownKeys.includes(k)) &&\n" ++
            "    out.protoDescConfigurable === false && out.protoDescWritable === false;\n" ++
            "})()",
        );
    }

    // Case 2: function with [[Prototype]] = Component is not unwrapped
    let ok2 = client.setContent(V8_SIDE_HTML);
    if (ok2) {
        ok2 = client.evalTrue(
            "(() => {\n" ++
            "  var r = {}; function G() { r.ran = true; this.z = 1; }\n" ++
            "  Object.setPrototypeOf(G, Component);\n" ++
            "  var m = __ksMount(G, {});\n" ++
            "  return m.threw === undefined && r.ran === true && m.called === 'own' && JSON.stringify(m.instKeys) === '[\"z\"]';\n" ++
            "})()",
        );
    }

    // Case 3: set through bridged prototype lands on receiver
    let ok3 = client.setContent(V8_SIDE_HTML);
    if (ok3) {
        ok3 = client.evalTrue(
            "(() => {\n" ++
            "  var d = Object.create(Component.prototype); d.z = 1; d.z = 2;\n" ++
            "  Object.defineProperty(Component.prototype, 'viaSetter', { set: function (v) { this.setterSaw = v; }, configurable: true });\n" ++
            "  d.viaSetter = 's';\n" ++
            "  const leaked = Object.keys(Component.prototype).filter((k) => k === 'z' || k === 'setterSaw');\n" ++
            "  return JSON.stringify(Object.keys(d)) === '[\"z\",\"setterSaw\"]' && d.z === 2 && leaked.length === 0 && d.setterSaw === 's';\n" ++
            "})()",
        );
    }

    // Case 4: subclass of Brand resolves on super with receiver
    let ok4 = client.setContent(V8_SIDE_HTML);
    if (ok4) {
        ok4 = client.evalTrue(
            "(() => {\n" ++
            "  class Sub extends globalThis.Brand { extra() { return this.value * 2; } }\n" ++
            "  const inst = new Sub(21);\n" ++
            "  const text = inst.text, boaExtra = inst.extra();\n" ++
            "  inst.value = 5;\n" ++
            "  const v8 = __ksReadInst(inst, Sub);\n" ++
            "  return text === 'brand:21' && boaExtra === 42 &&\n" ++
            "    JSON.stringify([inst.value, inst._v, inst.text]) === '[5,5,\"brand:5\"]' &&\n" ++
            "    JSON.stringify(v8) === JSON.stringify({ describe: 'brand:5', value: 5, extra: 10, ownKeys: ['_v', 'text'], ctorIsSub: true, isSub: true, isBrand: true, superIsBrand: true }) &&\n" ++
            "    (inst instanceof Sub);\n" ++
            "})()",
        );
    }

    // Case 5: prototype descriptor writability (single-engine ES semantics: arrow/async/method have no own prototype)
    let ok5 = client.setContent(V8_SIDE_HTML);
    if (ok5) {
        ok5 = client.evalTrue(
            "(() => {\n" ++
            "  function Plain() {}\n" ++
            "  class Klass { m() {} }\n" ++
            "  const arrow = () => 1;\n" ++
            "  async function asyncFn() {}\n" ++
            "  const method = ({ m() {} }).m;\n" ++
            "  function Dated() {}\n" ++
            "  Object.setPrototypeOf(Dated, Date); Dated.prototype = Date.prototype;\n" ++
            "  const r = __ksDescribeProto(['Plain', 'Klass', 'Dated'], Plain, Klass, Dated);\n" ++
            "  const noProtoOk = [arrow, asyncFn, method].every((f) => Object.getOwnPropertyDescriptor(f, 'prototype') === undefined && !('prototype' in f) && !Reflect.ownKeys(f).includes('prototype'));\n" ++
            "  const after = { plain: new Plain() instanceof Plain, klass: new Klass().m === Klass.prototype.m, arrow: arrow() };\n" ++
            "  return JSON.stringify(r.Plain) === JSON.stringify({ keys: true, hasPrototype: true, writable: true, configurable: false, value: 'same-as-get' }) &&\n" ++
            "    JSON.stringify(r.Klass) === JSON.stringify({ keys: true, hasPrototype: true, writable: false, configurable: false, value: 'same-as-get' }) &&\n" ++
            "    noProtoOk &&\n" ++
            "    JSON.stringify(r.Dated) === JSON.stringify({ keys: true, hasPrototype: true, writable: true, configurable: false, value: 'same-as-get' }) &&\n" ++
            "    JSON.stringify(after) === JSON.stringify({ plain: true, klass: true, arrow: 1 });\n" ++
            "})()",
        );
    }

    // Case 6: Function.prototype methods & instanceof
    let ok6 = client.setContent(V8_SIDE_HTML);
    if (ok6) {
        ok6 = client.evalTrue(
            "(() => {\n" ++
            "  function K(v) { this.v = v; }\n" ++
            "  K.prototype.get = function () { return this.v; };\n" ++
            "  K.tag = 'static'; globalThis.__K = K;\n" ++
            "  const out = __ksProbeFn();\n" ++
            "  const fp = __ksProbeFunctionPrototype(Function.prototype);\n" ++
            "  return JSON.stringify(out) === JSON.stringify({ boundIsFn: true, boundNew: 9, called: true, isInstance: true, protoIdentity: true, tag: 'static', hasCall: true, hasBind: true, toStringOk: true }) &&\n" ++
            "    JSON.stringify(fp) === JSON.stringify({ hasCall: true, hasApply: true, hasBind: true, hasToString: true });\n" ++
            "})()",
        );
    }

    // Case 7: for-in enumerability
    let ok7 = client.setContent(V8_SIDE_HTML);
    if (ok7) {
        ok7 = client.evalTrue(
            "(() => {\n" ++
            "  class Klass { constructor() { this.a = 1; } m() {} }\n" ++
            "  Klass.prototype.p = 2;\n" ++
            "  function Legacy() { this.a = 1; }\n" ++
            "  Legacy.prototype.m = function () {};\n" ++
            "  return JSON.stringify({ klass: __ksForIn(new Klass()), legacy: __ksForIn(new Legacy()) }) === JSON.stringify({ klass: ['a', 'p'], legacy: ['a', 'm'] });\n" ++
            "})()",
        );
    }

    // Case 8: structuredClone boundaries
    let ok8 = client.setContent(V8_SIDE_HTML);
    if (ok8) {
        ok8 = client.evalTrue(
            "(async () => {\n" ++
            "  class K { constructor() { this.a = 1; } }\n" ++
            "  const direct = structuredClone(new K());\n" ++
            "  const nested = structuredClone([new K()]);\n" ++
            "  const windowMessage = new Promise((resolve) => {\n" ++
            "    window.addEventListener('message', (event) => resolve(event.data), { once: true });\n" ++
            "    window.postMessage(new K(), '*');\n" ++
            "  });\n" ++
            "  const channelMessage = new Promise((resolve) => {\n" ++
            "    const channel = new MessageChannel();\n" ++
            "    channel.port1.onmessage = (event) => resolve(event.data);\n" ++
            "    channel.port2.postMessage(new K());\n" ++
            "  });\n" ++
            "  const broadcast = new BroadcastChannel('clone-probe');\n" ++
            "  broadcast.postMessage(new K()); broadcast.close();\n" ++
            "  const out = { direct, nested, windowMessage: await windowMessage, channelMessage: await channelMessage, broadcast: 'ok' };\n" ++
            "  return JSON.stringify(out) === JSON.stringify({ direct: { a: 1 }, nested: [{ a: 1 }], windowMessage: { a: 1 }, channelMessage: { a: 1 }, broadcast: 'ok' });\n" ++
            "})()",
        );
    }

    recordCase(res, "bridge-inherit-v8", ok1 && ok2 && ok3 && ok4 && ok5 && ok6 && ok7 && ok8);
}

// ============================================================================
// 4. css-typed-om (test/e2e/css-typed-om.e2e.test.ts)
// ============================================================================
fn runCssTypedOm(client: *DirectCdpClient, res: *SuiteResult) {
    // Case 1: Typed OM maps round-trip keyword and numeric values
    let ok1 = client.navigate("data:text/html,<!doctype html><div id='target'></div>");
    if (ok1) {
        ok1 = client.evalTrue(
            "(() => {\n" ++
            "  const g = globalThis;\n" ++
            "  const target = document.getElementById('target');\n" ++
            "  const firstKeyword = new g.CSSKeywordValue('rtl');\n" ++
            "  target.attributeStyleMap.set('direction', firstKeyword);\n" ++
            "  const direction = target.attributeStyleMap.get('direction');\n" ++
            "  target.attributeStyleMap.set('direction', new g.CSSKeywordValue('inherit'));\n" ++
            "  const wideKeyword = target.attributeStyleMap.get('direction');\n" ++
            "  target.attributeStyleMap.set('direction', new g.CSSUnparsedValue([new g.CSSVariableReferenceValue('--flow')]));\n" ++
            "  const variable = target.attributeStyleMap.get('direction');\n" ++
            "  target.attributeStyleMap.set('direction', new g.CSSKeywordValue('rtl'));\n" ++
            "  const percentageSource = new g.CSSUnitValue(50, 'percent');\n" ++
            "  target.attributeStyleMap.set('opacity', percentageSource);\n" ++
            "  percentageSource.value = 10;\n" ++
            "  const specifiedPercentage = target.attributeStyleMap.get('opacity');\n" ++
            "  const computedPercentage = target.computedStyleMap().get('opacity');\n" ++
            "  target.attributeStyleMap.set('opacity', new g.CSSMathSum(new g.CSSUnitValue(2, 'number'), new g.CSSUnitValue(3, 'number')));\n" ++
            "  const specifiedCalc = target.attributeStyleMap.get('opacity');\n" ++
            "  const computedCalc = target.computedStyleMap().get('opacity');\n" ++
            "  target.attributeStyleMap.set('opacity', '0.75');\n" ++
            "  const stringValue = target.attributeStyleMap.get('opacity');\n" ++
            "  target.attributeStyleMap.set('opacity', new g.CSSUnitValue(0.25, 'number'));\n" ++
            "  const opacity = target.computedStyleMap().get('opacity');\n" ++
            "  target.attributeStyleMap.set('transition-duration', g.CSS.s(1), '2s');\n" ++
            "  target.attributeStyleMap.append('transition-duration', g.CSS.s(3));\n" ++
            "  const durations = target.attributeStyleMap.getAll('transition-duration');\n" ++
            "  target.style.color = 'red';\n" ++
            "  const color = target.attributeStyleMap.get('color');\n" ++
            "  target.style.textShadow = '1px 1px red, 2px 2px blue';\n" ++
            "  const shadows = target.attributeStyleMap.getAll('text-shadow');\n" ++
            "  const parsedWidth = g.CSSStyleValue.parse('width', '10px');\n" ++
            "  const parsedDurations = g.CSSStyleValue.parseAll('transition-duration', '1s, 2s');\n" ++
            "  const doubleDash = new g.CSSKeywordValue('--');\n" ++
            "  let incompatibleSumRejected = false, declarationInjectionRejected = false, declarationPriorityRejected = false, reifiedAssociationRejected = false;\n" ++
            "  let parsedNamedColor = '', parsedNamedColorError = '', cssStyleValueConstructRejected = false, cssStyleValueReflectConstructRejected = false;\n" ++
            "  try { new g.CSSMathSum(g.CSS.px(1), g.CSS.s(1)); } catch { incompatibleSumRejected = true; }\n" ++
            "  try { target.attributeStyleMap.set('width', '1px; color: blue'); } catch { declarationInjectionRejected = true; }\n" ++
            "  try { g.CSSStyleValue.parse('width', '1px !important'); } catch { declarationPriorityRejected = true; }\n" ++
            "  target.attributeStyleMap.set('width', g.CSS.px(1));\n" ++
            "  try { target.attributeStyleMap.set('height', target.attributeStyleMap.get('width')); } catch { reifiedAssociationRejected = true; }\n" ++
            "  try { parsedNamedColor = String(g.CSSColorValue.parse('rebeccapurple')); } catch (error) { parsedNamedColorError = error.name + ': ' + error.message; }\n" ++
            "  try { new g.CSSStyleValue(); } catch { cssStyleValueConstructRejected = true; }\n" ++
            "  try { Reflect.construct(g.CSSStyleValue, [], g.CSSUnitValue); } catch { cssStyleValueReflectConstructRejected = true; }\n" ++
            "  class DerivedUnit extends g.CSSUnitValue {}\n" ++
            "  class DerivedSum extends g.CSSMathSum {}\n" ++
            "  class DerivedTranslate extends g.CSSTranslate {}\n" ++
            "  const derivedUnit = new DerivedUnit(2, 'px'), derivedSum = new DerivedSum(g.CSS.px(1), g.CSS.px(2)), derivedTranslate = new DerivedTranslate(g.CSS.px(1), g.CSS.px(2));\n" ++
            "  const unparsed = new g.CSSUnparsedValue(['x']);\n" ++
            "  const variableReference = new g.CSSVariableReferenceValue('--x', unparsed);\n" ++
            "  const sum = new g.CSSMathSum(g.CSS.px(1));\n" ++
            "  let rejected = false, rejectionName = '';\n" ++
            "  try { target.attributeStyleMap.set('direction', new g.CSSUnitValue(2, 'px')); } catch (error) { rejected = true; rejectionName = String((error && error.name) || ''); }\n" ++
            "  const actual = {\n" ++
            "    sameInlineMap: target.attributeStyleMap === target.attributeStyleMap,\n" ++
            "    sameComputedMap: target.computedStyleMap() === target.computedStyleMap(),\n" ++
            "    directionClass: direction.constructor.name, direction: direction.value, wideKeyword: wideKeyword.value, variable: String(variable),\n" ++
            "    specifiedPercentage: [specifiedPercentage.value, specifiedPercentage.unit], computedPercentage: [computedPercentage.value, computedPercentage.unit],\n" ++
            "    specifiedCalc: specifiedCalc.constructor.name, computedCalc: [computedCalc.value, computedCalc.unit],\n" ++
            "    stringValue: [stringValue.value, stringValue.unit], opacityClass: opacity.constructor.name, opacity: opacity.value, opacityUnit: opacity.unit,\n" ++
            "    durations: durations.map((v) => [v.value, v.unit]), colorClass: color.constructor.name, shadowValueCount: shadows.length,\n" ++
            "    parsedWidth: [parsedWidth.value, parsedWidth.unit], parsedDurations: parsedDurations.map((v) => [v.value, v.unit]), doubleDash: doubleDash.value,\n" ++
            "    incompatibleSumRejected, declarationInjectionRejected, declarationPriorityRejected, reifiedAssociationRejected,\n" ++
            "    parsedNamedColor, parsedNamedColorError, cssStyleValueConstructRejected, cssStyleValueReflectConstructRejected,\n" ++
            "    derivedValues: [String(derivedUnit), String(derivedSum), String(derivedTranslate)],\n" ++
            "    transformComponentInheritsStyleValue: g.CSSStyleValue.prototype.isPrototypeOf(g.CSSTransformComponent.prototype),\n" ++
            "    parseLength: g.CSSStyleValue.parse.length,\n" ++
            "    parseEnumerable: Object.prototype.propertyIsEnumerable.call(g.CSSStyleValue, 'parse'),\n" ++
            "    getEnumerable: Object.prototype.propertyIsEnumerable.call(g.StylePropertyMapReadOnly.prototype, 'get'),\n" ++
            "    bindingShape: {\n" ++
            "      mapIterator: g.StylePropertyMapReadOnly.prototype[Symbol.iterator] === g.StylePropertyMapReadOnly.prototype.entries,\n" ++
            "      unparsedIterable: [...['entries', 'keys', 'values', 'forEach'].map((n) => g.CSSUnparsedValue.prototype[n] === Array.prototype[n]), g.CSSUnparsedValue.prototype[Symbol.iterator] === Array.prototype[Symbol.iterator]],\n" ++
            "      unparsedLength: Object.prototype.hasOwnProperty.call(g.CSSUnparsedValue.prototype, 'length') && !Object.prototype.hasOwnProperty.call(unparsed, 'length'),\n" ++
            "      fallbackAccessor: Object.prototype.hasOwnProperty.call(g.CSSVariableReferenceValue.prototype, 'fallback') && variableReference.fallback === unparsed,\n" ++
            "      inheritedStatics: [g.CSSUnitValue, g.CSSMathSum, g.CSSTransformValue].every((C) => Object.prototype.hasOwnProperty.call(C, 'parse') && Object.prototype.hasOwnProperty.call(C, 'parseAll')),\n" ++
            "      operatorInherited: !Object.prototype.hasOwnProperty.call(sum, 'operator'),\n" ++
            "    },\n" ++
            "    uninjectedColor: target.style.color, rejected, rejectionName, preservedDirection: target.style.direction,\n" ++
            "  };\n" ++
            "  const expected = {\n" ++
            "    sameInlineMap: true, sameComputedMap: true, directionClass: 'CSSKeywordValue', direction: 'rtl', wideKeyword: 'inherit', variable: 'var(--flow)',\n" ++
            "    specifiedPercentage: [50, 'percent'], computedPercentage: [0.5, 'number'], specifiedCalc: 'CSSMathSum', computedCalc: [1, 'number'],\n" ++
            "    stringValue: [0.75, 'number'], opacityClass: 'CSSUnitValue', opacity: 0.25, opacityUnit: 'number',\n" ++
            "    durations: [[1, 's'], [2, 's'], [3, 's']], colorClass: 'CSSStyleValue', shadowValueCount: 1,\n" ++
            "    parsedWidth: [10, 'px'], parsedDurations: [[1, 's'], [2, 's']], doubleDash: '--',\n" ++
            "    incompatibleSumRejected: true, declarationInjectionRejected: true, declarationPriorityRejected: true, reifiedAssociationRejected: true,\n" ++
            "    parsedNamedColor: 'rebeccapurple', parsedNamedColorError: '', cssStyleValueConstructRejected: true, cssStyleValueReflectConstructRejected: true,\n" ++
            "    derivedValues: ['2px', 'calc(1px + 2px)', 'translate(1px, 2px)'], transformComponentInheritsStyleValue: false,\n" ++
            "    parseLength: 2, parseEnumerable: true, getEnumerable: true,\n" ++
            "    bindingShape: { mapIterator: true, unparsedIterable: [true, true, true, true, true], unparsedLength: true, fallbackAccessor: true, inheritedStatics: true, operatorInherited: true },\n" ++
            "    uninjectedColor: 'red', rejected: true, rejectionName: 'TypeError', preservedDirection: 'rtl',\n" ++
            "  };\n" ++
            "  return JSON.stringify(actual) === JSON.stringify(expected);\n" ++
            "})()",
        );
    }

    // Case 2: Typed OM numeric objects
    let ok2 = client.navigate("data:text/html,<!doctype html><div id='target'></div>");
    if (ok2) {
        ok2 = client.evalTrue(
            "(() => {\n" ++
            "  'use strict';\n" ++
            "  const g = globalThis;\n" ++
            "  const sum = new g.CSSMathSum(1, g.CSS.number(2));\n" ++
            "  const product = new g.CSSMathProduct(g.CSS.px(2), 3);\n" ++
            "  const negate = new g.CSSMathNegate(g.CSS.px(2));\n" ++
            "  const invert = new g.CSSMathInvert(g.CSS.s(2));\n" ++
            "  const min = new g.CSSMathMin(g.CSS.px(3), g.CSS.px(1));\n" ++
            "  const max = new g.CSSMathMax(g.CSS.px(3), g.CSS.px(1));\n" ++
            "  const clamp = new g.CSSMathClamp(g.CSS.px(1), g.CSS.px(3), g.CSS.px(2));\n" ++
            "  const hinted = new g.CSSMathSum(g.CSS.px(1), g.CSS.percent(1));\n" ++
            "  const compound = new g.CSSMathProduct(g.CSS.px(1), g.CSS.s(1));\n" ++
            "  let arrayWriteRejected = false, arrayDeleteRejected = false, backingWriteRejected = false, valuesWriteRejected = false, operatorWriteRejected = false;\n" ++
            "  try { sum.values[0] = g.CSS.number(9); } catch { arrayWriteRejected = true; }\n" ++
            "  try { delete sum.values[0]; } catch { arrayDeleteRejected = true; }\n" ++
            "  try { sum._values = null; } catch { backingWriteRejected = true; }\n" ++
            "  try { sum.values = []; } catch { valuesWriteRejected = true; }\n" ++
            "  try { sum.operator = 'max'; } catch { operatorWriteRejected = true; }\n" ++
            "  const errors = [];\n" ++
            "  for (const run of [() => new g.CSSMathSum(), () => new g.CSSMathMin(g.CSS.px(1), g.CSS.s(1)), () => g.CSS.number(1).div(0), () => g.CSS.px(1).toSum('number'), () => g.CSS.px(1).toSum('lemon')]) {\n" ++
            "    try { run(); } catch (e) { errors.push(e.name); }\n" ++
            "  }\n" ++
            "  const greedy = new g.CSSMathSum(g.CSS.cm(1), g.CSS.mm(10)).toSum('cm', 'mm');\n" ++
            "  const sorted = new g.CSSMathSum(g.CSS.px(1), g.CSS.em(1), g.CSS.rem(1)).toSum();\n" ++
            "  const structuralA = new g.CSSMathSum(0, new g.CSSMathNegate(0));\n" ++
            "  const structuralB = new g.CSSMathSum(g.CSS.number(0), new g.CSSMathNegate(g.CSS.number(0)));\n" ++
            "  const structuralC = new g.CSSMathProduct(0, new g.CSSMathNegate(0));\n" ++
            "  const absolute = new g.CSSMathSum(g.CSS.cm(1), g.CSS.mm(10)).toSum();\n" ++
            "  const target = document.getElementById('target');\n" ++
            "  target.attributeStyleMap.set('width', min);\n" ++
            "  const mappedMin = target.attributeStyleMap.get('width');\n" ++
            "  const actual = {\n" ++
            "    globals: ['CSSNumericArray', 'CSSMathProduct', 'CSSMathNegate', 'CSSMathInvert', 'CSSMathMin', 'CSSMathMax', 'CSSMathClamp'].map((n) => typeof g[n]),\n" ++
            "    operators: [sum, product, negate, invert, min, max, clamp].map((v) => v.operator),\n" ++
            "    array: { className: sum.values.constructor.name, values: [...sum.values].map((v) => [v.value, v.unit]), entries: [...sum.values.entries()].map(([i, v]) => [i, v.value]), arrayWriteRejected, arrayDeleteRejected, backingWriteRejected, valuesWriteRejected, operatorWriteRejected },\n" ++
            "    arithmetic: [g.CSS.px(10).add(g.CSS.px(5)).toString(), g.CSS.px(10).sub(g.CSS.px(5), g.CSS.px(2)).toString(), g.CSS.number(10).mul(g.CSS.px(5), 2).toString(), g.CSS.px(10).div(5, 2).toString(), g.CSS.px(10).min(g.CSS.px(5), g.CSS.px(2)).toString(), g.CSS.px(10).max(g.CSS.px(5), g.CSS.px(2)).toString()],\n" ++
            "    unsimplified: [g.CSS.px(1).add(g.CSS.percent(1)).constructor.name, g.CSS.number(10).mul(g.CSS.px(5), g.CSS.px(2)).constructor.name, g.CSS.number(10).div(g.CSS.px(5)).constructor.name],\n" ++
            "    conversions: [product.to('px').toString(), negate.to('px').toString(), new g.CSSMathProduct(g.CSS.px(4), new g.CSSMathInvert(g.CSS.px(2))).to('number').toString(), min.to('px').toString(), max.to('px').toString(), clamp.to('px').toString()],\n" ++
            "    types: [g.CSS.number(1).type(), g.CSS.px(1).type(), hinted.type(), compound.type(), invert.type()],\n" ++
            "    equals: [structuralA.equals(structuralB), structuralA.equals(structuralB, structuralA), structuralA.equals(structuralC)],\n" ++
            "    sums: { greedy: [...greedy.values].map((v) => v.toString()), sorted: [...sorted.values].map((v) => v.toString()), absolute: [absolute.values[0].unit, Math.round(absolute.values[0].value * 1e6) / 1e6] },\n" ++
            "    mappedMin: [mappedMin.constructor.name, String(mappedMin)], errors,\n" ++
            "    serialization: [String(product), String(negate), String(invert), String(min), String(max), String(clamp)],\n" ++
            "  };\n" ++
            "  const expected = {\n" ++
            "    globals: ['function','function','function','function','function','function','function'],\n" ++
            "    operators: ['sum', 'product', 'negate', 'invert', 'min', 'max', 'clamp'],\n" ++
            "    array: { className: 'CSSNumericArray', values: [[1, 'number'], [2, 'number']], entries: [[0, 1], [1, 2]], arrayWriteRejected: true, arrayDeleteRejected: true, backingWriteRejected: true, valuesWriteRejected: true, operatorWriteRejected: true },\n" ++
            "    arithmetic: ['15px', '3px', '100px', '1px', '2px', '10px'],\n" ++
            "    unsimplified: ['CSSMathSum', 'CSSMathProduct', 'CSSMathProduct'],\n" ++
            "    conversions: ['6px', '-2px', '2', '1px', '3px', '2px'],\n" ++
            "    types: [{}, { length: 1 }, { length: 1, percentHint: 'length' }, { length: 1, time: 1 }, { time: -1 }],\n" ++
            "    equals: [true, true, false],\n" ++
            "    sums: { greedy: ['2cm', '0mm'], sorted: ['1em', '1px', '1rem'], absolute: ['px', 75.590551] },\n" ++
            "    mappedMin: ['CSSMathMin', 'min(3px, 1px)'], errors: ['SyntaxError', 'TypeError', 'RangeError', 'TypeError', 'SyntaxError'],\n" ++
            "    serialization: ['calc(2px * 3)', 'calc(-1 * 2px)', 'calc(1 / 2s)', 'min(3px, 1px)', 'max(3px, 1px)', 'clamp(1px, 3px, 2px)'],\n" ++
            "  };\n" ++
            "  return JSON.stringify(actual) === JSON.stringify(expected);\n" ++
            "})()",
        );
    }

    // Case 3: Typed OM transform objects
    let ok3 = client.navigate("data:text/html,<!doctype html><div id='target' style='transform:translate(10px,20px) rotate(90deg)'></div>");
    if (ok3) {
        ok3 = client.evalTrue(
            "(() => {\n" ++
            "  'use strict';\n" ++
            "  const g = globalThis;\n" ++
            "  const errors = [];\n" ++
            "  for (const run of [() => new g.CSSTranslate(g.CSS.deg(1), g.CSS.px(0)), () => new g.CSSTranslate(g.CSS.px(0), g.CSS.px(0), g.CSS.percent(1)), () => new g.CSSRotate(g.CSS.number(1)), () => new g.CSSRotate(g.CSS.px(1), 0, 0, g.CSS.deg(1)), () => new g.CSSScale(g.CSS.px(1), 1), () => new g.CSSSkew(0, g.CSS.deg(0)), () => new g.CSSPerspective(g.CSS.percent(1)), () => new g.CSSTransformValue([])]) {\n" ++
            "    try { run(); } catch (e) { errors.push(e.name); }\n" ++
            "  }\n" ++
            "  const translate = new g.CSSTranslate(g.CSS.px(1), g.CSS.percent(2), g.CSS.px(3));\n" ++
            "  let preserved = ''; try { translate.z = g.CSS.percent(4); } catch { preserved = String(translate.z); }\n" ++
            "  const rotate = new g.CSSRotate(1, 2, 3, g.CSS.deg(90)), scale = new g.CSSScale(2, 3, 4), skew = new g.CSSSkew(g.CSS.deg(90), g.CSS.turn(0)), perspective = new g.CSSPerspective(g.CSS.px(-1));\n" ++
            "  const matrixComponent = new g.CSSMatrixComponent(new g.DOMMatrix([1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16]));\n" ++
            "  matrixComponent.is2D = true;\n" ++
            "  let readonlyMatrixRejected = false; try { matrixComponent.matrix = new g.DOMMatrixReadOnly(); } catch { readonlyMatrixRejected = true; }\n" ++
            "  const sequence = new g.CSSTransformValue([new g.CSSScale(2, 2), new g.CSSRotate(g.CSS.deg(90))]);\n" ++
            "  sequence[1] = new g.CSSTranslate(g.CSS.px(5), g.CSS.px(6)); sequence[2] = new g.CSSScale(3, 4);\n" ++
            "  let badIndex = '', readonly = '', backingWrite = '';\n" ++
            "  try { sequence[4] = new g.CSSScale(1, 1); } catch (e) { badIndex = e.name; }\n" ++
            "  try { sequence.is2D = false; } catch (e) { readonly = e.name; }\n" ++
            "  try { sequence._components = []; } catch (e) { backingWrite = e.name; }\n" ++
            "  const mutable = new g.DOMMatrix([1, 2, 3, 4, 5, 6]); mutable.a = 7; mutable.m43 = 8;\n" ++
            "  const readonlyMatrix = new g.DOMMatrixReadOnly([2, 0, 0, 2, 3, 4]);\n" ++
            "  const hiddenMatrixState = [!Object.prototype.hasOwnProperty.call(readonlyMatrix, '_values'), !Object.prototype.hasOwnProperty.call(readonlyMatrix, '_is2D')];\n" ++
            "  readonlyMatrix._values = Array(16).fill(99); readonlyMatrix._is2D = false;\n" ++
            "  hiddenMatrixState.push(readonlyMatrix.m11 === 2, readonlyMatrix.is2D);\n" ++
            "  const multiplied = new g.DOMMatrix().translateSelf(2, 3).scaleSelf(4, 5);\n" ++
            "  const compat = new g.DOMMatrix(); compat.m13 = 0; compat.m33 = 1; compat.m44 = 1;\n" ++
            "  const matrix2DTransitions = [compat.is2D]; compat.m33 = 2; matrix2DTransitions.push(compat.is2D);\n" ++
            "  const componentMatrices = [new g.CSSTranslate(g.CSS.px(1), g.CSS.px(2), g.CSS.px(3)).toMatrix(), rotate.toMatrix(), scale.toMatrix(), new g.CSSSkew(g.CSS.deg(10), g.CSS.deg(20)).toMatrix(), new g.CSSPerspective(g.CSS.px(10)).toMatrix(), matrixComponent.toMatrix()];\n" ++
            "  const round = (v) => Math.round(v * 1e6) / 1e6;\n" ++
            "  const fields = (m) => [m.m11,m.m12,m.m13,m.m14,m.m21,m.m22,m.m23,m.m24,m.m31,m.m32,m.m33,m.m34,m.m41,m.m42,m.m43,m.m44].map(round);\n" ++
            "  const relativeErrors = [];\n" ++
            "  for (const c of [new g.CSSTranslate(g.CSS.px(1), g.CSS.em(1)), new g.CSSPerspective(g.CSS.em(1))]) { try { c.toMatrix(); } catch (e) { relativeErrors.push(e.name); } }\n" ++
            "  const parsed = g.CSSStyleValue.parse('transform', 'translate(10px, 20%) rotate(30deg)');\n" ++
            "  const computed = document.getElementById('target').computedStyleMap().get('transform');\n" ++
            "  const sourceMatrix = new g.DOMMatrix([1, 0, 0, 1, 7, 8]);\n" ++
            "  const source = new g.CSSTransformValue([new g.CSSTranslate(g.CSS.px(1), g.CSS.px(2)), new g.CSSRotate(g.CSS.deg(3)), new g.CSSScale(4, 5), new g.CSSSkew(g.CSS.deg(6), g.CSS.deg(7)), new g.CSSSkewX(g.CSS.deg(8)), new g.CSSSkewY(g.CSS.deg(9)), new g.CSSPerspective(g.CSS.px(10)), new g.CSSMatrixComponent(sourceMatrix)]);\n" ++
            "  const target = document.getElementById('target'); target.attributeStyleMap.set('transform', source);\n" ++
            "  source[0].x.value = 99; sourceMatrix.e = 99; source[1] = new g.CSSScale(99, 99);\n" ++
            "  const mapped = target.attributeStyleMap.get('transform'), mappedAgain = target.attributeStyleMap.get('transform');\n" ++
            "  const mappedValues = [mapped[0].x.value, mapped[1].angle.value, mapped[7].matrix.e]; mapped[0].x.value = 88;\n" ++
            "  const mathSerialization = String(new g.CSSTransformValue([new g.CSSTranslate(new g.CSSMathSum(g.CSS.px(1), g.CSS.em(1)), g.CSS.px(0)), new g.CSSRotate(new g.CSSMathSum(g.CSS.deg(90), g.CSS.turn(1))), new g.CSSSkew(new g.CSSMathProduct(g.CSS.deg(90), 2), g.CSS.turn(0)), new g.CSSScale(new g.CSSMathProduct(g.CSS.number(1), g.CSS.number(2)), 1)]));\n" ++
            "  const actual = {\n" ++
            "    errors, preserved, serialization: [String(translate), String(rotate), String(scale), String(skew), String(perspective), String(matrixComponent)],\n" ++
            "    sequence: { length: sequence.length, values: [...sequence].map(String), entries: [...sequence.entries()].map(([i, v]) => [i, String(v)]), badIndex, readonly, backingWrite, backingHidden: !('_components' in sequence) && !Object.keys(sequence).includes('_components'), iterableIdentities: [...['entries','keys','values','forEach'].map((n) => g.CSSTransformValue.prototype[n] === Array.prototype[n]), g.CSSTransformValue.prototype[Symbol.iterator] === Array.prototype[Symbol.iterator]] },\n" ++
            "    transformComponentStringifier: Object.prototype.hasOwnProperty.call(g.CSSTransformComponent.prototype, 'toString'),\n" ++
            "    matrixComponentMutable: matrixComponent.matrix instanceof g.DOMMatrix && readonlyMatrixRejected,\n" ++
            "    matrixAliases: [mutable.a, mutable.m11, mutable.b, mutable.c, mutable.e, mutable.m43, mutable.is2D],\n" ++
            "    hiddenMatrixState, matrix2DTransitions, multiplied: fields(multiplied), componentMatrices: componentMatrices.map(fields), listMatrix: fields(sequence.toMatrix()),\n" ++
            "    relativeErrors, parsed: [parsed.constructor.name, parsed.length, String(parsed), parsed.is2D], computed: [computed.constructor.name, computed.length, String(computed), computed.is2D],\n" ++
            "    mapped: { className: mapped.constructor.name, componentClasses: [...mapped].map((v) => v.constructor.name), componentsCloned: [...mapped].every((v, i) => v !== source[i]), nestedCloned: [mapped[0].x !== source[0].x, mapped[7].matrix !== sourceMatrix], values: mappedValues, mutableMatrixClass: mapped[7].matrix.constructor.name, repeatGetIndependent: mappedAgain !== mapped && mappedAgain[0] !== mapped[0] && mappedAgain[0].x.value === 1 },\n" ++
            "    mathSerialization, independent: !g.CSSStyleValue.prototype.isPrototypeOf(g.CSSTransformComponent.prototype),\n" ++
            "  };\n" ++
            "  const expected = {\n" ++
            "    errors: Array(8).fill('TypeError'), preserved: '3px',\n" ++
            "    serialization: ['translate3d(1px, 2%, 3px)', 'rotate3d(1, 2, 3, 90deg)', 'scale3d(2, 3, 4)', 'skew(90deg)', 'perspective(calc(-1px))', 'matrix(1, 2, 5, 6, 13, 14)'],\n" ++
            "    sequence: { length: 3, values: ['scale(2, 2)', 'translate(5px, 6px)', 'scale(3, 4)'], entries: [[0, 'scale(2, 2)'], [1, 'translate(5px, 6px)'], [2, 'scale(3, 4)']], badIndex: 'TypeError', readonly: 'TypeError', backingWrite: 'TypeError', backingHidden: true, iterableIdentities: Array(5).fill(true) },\n" ++
            "    transformComponentStringifier: true, matrixComponentMutable: true, matrixAliases: [7, 7, 2, 3, 5, 8, false], hiddenMatrixState: [true, true, true, true], matrix2DTransitions: [true, false],\n" ++
            "    multiplied: [4, 0, 0, 0, 0, 5, 0, 0, 0, 0, 1, 0, 2, 3, 0, 1],\n" ++
            "    componentMatrices: [[1,0,0,0,0,1,0,0,0,0,1,0,1,2,3,1],[0.071429,0.944641,-0.320237,0,-0.658927,0.285714,0.695833,0,0.748808,0.16131,0.642857,0,0,0,0,1],[2,0,0,0,0,3,0,0,0,0,4,0,0,0,0,1],[1,0.36397,0,0,0.176327,1,0,0,0,0,1,0,0,0,0,1],[1,0,0,0,0,1,0,0,0,0,1,-0.1,0,0,0,1],[1,2,0,0,5,6,0,0,0,0,1,0,13,14,0,1]],\n" ++
            "    listMatrix: [6, 0, 0, 0, 0, 8, 0, 0, 0, 0, 1, 0, 10, 12, 0, 1], relativeErrors: ['TypeError', 'TypeError'],\n" ++
            "    parsed: ['CSSTransformValue', 2, 'translate(10px, 20%) rotate(30deg)', true], computed: ['CSSTransformValue', 2, 'translate(10px, 20px) rotate(90deg)', true],\n" ++
            "    mapped: { className: 'CSSTransformValue', componentClasses: ['CSSTranslate', 'CSSRotate', 'CSSScale', 'CSSSkew', 'CSSSkewX', 'CSSSkewY', 'CSSPerspective', 'CSSMatrixComponent'], componentsCloned: true, nestedCloned: [true, true], values: [1, 3, 7], mutableMatrixClass: 'DOMMatrix', repeatGetIndependent: true },\n" ++
            "    mathSerialization: 'translate(calc(1em + 1px), 0px) rotate(calc(90deg + 360deg)) skew(calc(2 * 90deg)) scale(calc(1 * 2), 1)', independent: true,\n" ++
            "  };\n" ++
            "  return JSON.stringify(actual) === JSON.stringify(expected);\n" ++
            "})()",
        );
    }

    // Case 4: Typed OM color subclasses
    let ok4 = client.evalTrue(
        "(() => {\n" ++
        "  'use strict';\n" ++
        "  const g = globalThis;\n" ++
        "  const rgb = new g.CSSRGB(0.5, g.CSS.number(73), g.CSS.percent(91));\n" ++
        "  const hsl = new g.CSSHSL(undefined, 0.7, g.CSS.percent(91));\n" ++
        "  const hwb = new g.CSSHWB(g.CSS.grad(101), 0.2, 0.3, g.CSS.percent(0.4));\n" ++
        "  const lab = new g.CSSLab(0.2, 7, g.CSS.number(8), g.CSS.percent(0.4));\n" ++
        "  const lch = new g.CSSLCH(g.CSS.percent(27), 0.7, 8);\n" ++
        "  const oklab = new g.CSSOKLab(g.CSS.percent(27), 7, g.CSS.number(8));\n" ++
        "  const oklch = new g.CSSOKLCH(0.2, 0.7, g.CSS.rad(8), g.CSS.percent(0.4));\n" ++
        "  const color = new g.CSSColor('display-p3', [0.1, g.CSS.percent(20), 'none'], 0.5);\n" ++
        "  const originalChannels = color.channels;\n" ++
        "  color.channels[0] = g.CSS.percent(40);\n" ++
        "  const serializedColor = String(color);\n" ++
        "  color.channels = [0.6, 0.7, 0.8];\n" ++
        "  const channel = (v) => [v.constructor.name, v.value, v.unit];\n" ++
        "  const errors = [];\n" ++
        "  for (const run of [() => new g.CSSRGB(g.CSS.deg(1),0,0), () => new g.CSSRGB(0,0,0,g.CSS.number(1)), () => new g.CSSHSL(g.CSS.px(1),0,0), () => new g.CSSHWB(180,0,0), () => new g.CSSHWB(g.CSS.px(1),0,0), () => new g.CSSLab(g.CSS.number(1),0,0), () => new g.CSSLCH(0,g.CSS.number(1),0), () => new g.CSSOKLCH(0,0,g.CSS.number(1)), () => new g.CSSColor('display-p3',[g.CSS.number(1)]), () => new g.CSSColor('display-p3',[],g.CSS.percent(1)), () => { color.channels[0] = g.CSS.number(1); }, () => color.channels.push(g.CSS.number(1))]) {\n" ++
        "    try { run(); } catch (e) { errors.push(e.name); }\n" ++
        "  }\n" ++
        "  let backingWriteRejected = false; try { color._channels = []; } catch { backingWriteRejected = true; }\n" ++
        "  const target = document.createElement('div'); target.attributeStyleMap.set('color', color);\n" ++
        "  const clonedColor = target.attributeStyleMap.get('color'); color.channels[1] = 0.9;\n" ++
        "  const cloneIndependent = String(clonedColor) === 'color(display-p3 60% 70% 80% / 0.5)'; color.channels[1] = 0.7;\n" ++
        "  const parsed = ['#00bfff', 'hsla(123, 100%, 20%, .5)', 'hwb(200 31% 38% / 0.5)', 'blue', 'transparent', 'GrayText'].map((v) => g.CSSColorValue.parse(v));\n" ++
        "  const parseErrors = [];\n" ++
        "  for (const v of ['abcdef', 'initial', 'inherit', 'abc()', '--foo']) { try { g.CSSColorValue.parse(v); } catch (e) { parseErrors.push(e.name); } }\n" ++
        "  rgb.r = new g.CSSMathSum(g.CSS.percent(10), g.CSS.percent(20));\n" ++
        "  const actual = {\n" ++
        "    globals: ['CSSColorValue','CSSRGB','CSSHSL','CSSHWB','CSSLab','CSSLCH','CSSOKLab','CSSOKLCH','CSSColor'].map((n) => typeof g[n]),\n" ++
        "    prototypeChain: [rgb instanceof g.CSSColorValue, rgb instanceof g.CSSStyleValue],\n" ++
        "    rgb: [rgb.r.constructor.name, channel(rgb.g), channel(rgb.b), channel(rgb.alpha)],\n" ++
        "    hsl: [hsl.h.constructor.name, hsl.h.value, channel(hsl.s), channel(hsl.l), channel(hsl.alpha)],\n" ++
        "    hwb: [channel(hwb.h), channel(hwb.w), channel(hwb.b), channel(hwb.alpha)],\n" ++
        "    lab: [channel(lab.l), channel(lab.a), channel(lab.b), channel(lab.alpha)],\n" ++
        "    lch: [channel(lch.l), channel(lch.c), channel(lch.h), channel(lch.alpha)],\n" ++
        "    oklab: [channel(oklab.l), channel(oklab.a), channel(oklab.b), channel(oklab.alpha)],\n" ++
        "    oklch: [channel(oklch.l), channel(oklch.c), channel(oklch.h), channel(oklch.alpha)],\n" ++
        "    color: { colorSpace: [color.colorSpace.constructor.name, color.colorSpace.value], channels: color.channels.map(channel), alpha: channel(color.alpha), sameChannels: originalChannels === color.channels, serialized: serializedColor, backingWriteRejected, cloneIndependent },\n" ++
        "    parsed: parsed.map((c) => [c.constructor.name, String(c)]), errors, parseErrors,\n" ++
        "    accessors: ['l', 'a', 'b', 'alpha'].map((n) => Object.prototype.hasOwnProperty.call(g.CSSLab.prototype, n)),\n" ++
        "  };\n" ++
        "  const expected = {\n" ++
        "    globals: Array(9).fill('function'), prototypeChain: [true, true],\n" ++
        "    rgb: ['CSSMathSum', ['CSSUnitValue', 73, 'number'], ['CSSUnitValue', 91, 'percent'], ['CSSUnitValue', 100, 'percent']],\n" ++
        "    hsl: ['CSSKeywordValue', 'undefined', ['CSSUnitValue', 70, 'percent'], ['CSSUnitValue', 91, 'percent'], ['CSSUnitValue', 100, 'percent']],\n" ++
        "    hwb: [['CSSUnitValue', 101, 'grad'], ['CSSUnitValue', 20, 'percent'], ['CSSUnitValue', 30, 'percent'], ['CSSUnitValue', 0.4, 'percent']],\n" ++
        "    lab: [['CSSUnitValue', 20, 'percent'], ['CSSUnitValue', 7, 'number'], ['CSSUnitValue', 8, 'number'], ['CSSUnitValue', 0.4, 'percent']],\n" ++
        "    lch: [['CSSUnitValue', 27, 'percent'], ['CSSUnitValue', 70, 'percent'], ['CSSUnitValue', 8, 'deg'], ['CSSUnitValue', 100, 'percent']],\n" ++
        "    oklab: [['CSSUnitValue', 27, 'percent'], ['CSSUnitValue', 7, 'number'], ['CSSUnitValue', 8, 'number'], ['CSSUnitValue', 100, 'percent']],\n" ++
        "    oklch: [['CSSUnitValue', 20, 'percent'], ['CSSUnitValue', 70, 'percent'], ['CSSUnitValue', 8, 'rad'], ['CSSUnitValue', 0.4, 'percent']],\n" ++
        "    color: { colorSpace: ['CSSKeywordValue', 'display-p3'], channels: [['CSSUnitValue', 60, 'percent'], ['CSSUnitValue', 70, 'percent'], ['CSSUnitValue', 80, 'percent']], alpha: ['CSSUnitValue', 0.5, 'number'], sameChannels: true, serialized: 'color(display-p3 40% 20% none / 0.5)', backingWriteRejected: true, cloneIndependent: true },\n" ++
        "    parsed: [['CSSRGB', 'rgb(0 191 255)'], ['CSSHSL', 'hsl(123deg 100% 20% / 50%)'], ['CSSHWB', 'hwb(200deg 31% 38% / 50%)'], ['CSSRGB', 'rgb(0 0 255)'], ['CSSRGB', 'rgb(0 0 0 / 0%)'], ['CSSKeywordValue', 'graytext']],\n" ++
        "    errors: ['SyntaxError','SyntaxError','SyntaxError','TypeError','SyntaxError','SyntaxError','SyntaxError','SyntaxError','SyntaxError','TypeError','SyntaxError','SyntaxError'],\n" ++
        "    parseErrors: Array(5).fill('SyntaxError'), accessors: [true, true, true, true],\n" ++
        "  };\n" ++
        "  return JSON.stringify(actual) === JSON.stringify(expected);\n" ++
        "})()",
    );
    recordCase(res, "css-typed-om", ok1 && ok2 && ok3 && ok4);
}

// ============================================================================
// 5. fetch-init-headers (test/e2e/fetch-init-headers.e2e.test.ts)
// ============================================================================
fn runFetchInitHeaders(client: *DirectCdpClient, res: *SuiteResult) {
    let ok1 = client.setContent("<p>Frozen fetch options</p>");
    if (ok1) {
        ok1 = client.evalTrue(
            "(() => {\n" ++
            "  const capture = (construct) => {\n" ++
            "    try { return { value: construct(), error: null }; } catch (e) { return { value: null, error: e.name }; }\n" ++
            "  };\n" ++
            "  const request = capture(() => new Request('https://example.test/', Object.freeze({ headers: Object.freeze({ 'x-test': 'request' }) })).headers.get('x-test'));\n" ++
            "  const response = capture(() => new Response('body', Object.freeze({ headers: Object.freeze({ 'x-test': 'response' }) })).headers.get('x-test'));\n" ++
            "  return JSON.stringify({ request, response }) === JSON.stringify({ request: { value: 'request', error: null }, response: { value: 'response', error: null } });\n" ++
            "})()",
        );
    }

    let ok2 = client.setContent("<p>Header sequence conversion</p>");
    if (ok2) {
        ok2 = client.evalTrue(
            "(() => {\n" ++
            "  const capture = (construct) => {\n" ++
            "    try { return { value: construct(), error: null }; } catch (e) { return { value: null, error: e.name }; }\n" ++
            "  };\n" ++
            "  let nextGetterReads = 0, step = 0;\n" ++
            "  const iterator = Object.defineProperty({}, 'next', {\n" ++
            "    get() { nextGetterReads++; if (nextGetterReads > 1) throw new Error('twice'); return () => (step++ === 0 ? { done: false, value: ['x-test', 'yes'] } : { done: true }); },\n" ++
            "  });\n" ++
            "  const headers = { [Symbol.iterator]() { return iterator; } };\n" ++
            "  const actual = {\n" ++
            "    iteratorRequest: capture(() => new Request('https://example.test/', { headers }).headers.get('x-test')),\n" ++
            "    nextGetterReads,\n" ++
            "    arrayLikePairRequest: capture(() => new Request('https://example.test/', { headers: [{ 0: 'x-test', 1: 'yes', length: 2 }] }).headers.get('x-test')),\n" ++
            "    primitivePairRequest: capture(() => new Request('https://example.test/', { headers: ['xy'] }).headers.get('x-test')),\n" ++
            "    primitiveHeaderRequests: [1, true, ''].map((h) => capture(() => new Request('https://example.test/', { headers: h }).headers.get('x-test'))),\n" ++
            "  };\n" ++
            "  const expected = {\n" ++
            "    iteratorRequest: { value: 'yes', error: null }, nextGetterReads: 1,\n" ++
            "    arrayLikePairRequest: { value: null, error: 'TypeError' }, primitivePairRequest: { value: null, error: 'TypeError' },\n" ++
            "    primitiveHeaderRequests: [{ value: null, error: 'TypeError' }, { value: null, error: 'TypeError' }, { value: null, error: 'TypeError' }],\n" ++
            "  };\n" ++
            "  return JSON.stringify(actual) === JSON.stringify(expected);\n" ++
            "})()",
        );
    }

    recordCase(res, "fetch-init-headers", ok1 && ok2);
}

// ============================================================================
// 6. input-reply-origin (test/e2e/input-reply-origin.e2e.test.ts)
// ============================================================================
fn runInputReplyOrigin(client: *DirectCdpClient, res: *SuiteResult) {
    let ok = client.navigate(
        "data:text/html;charset=utf-8,<!doctype%20html><title>input%20reply</title><p>input%20reply</p><script>%0A" ++
        "Object.defineProperty(Object.prototype,%20'then',%20%7B%0A" ++
        "%20%20configurable:%20true,%0A" ++
        "%20%20get()%20%7B%0A" ++
        "%20%20%20%20const%20own%20%3D%20(k)%20%3D%3E%20Object.prototype.hasOwnProperty.call(this,%20k);%0A" ++
        "%20%20%20%20if%20(own('defaultPrevented')%20%26%26%20own('cookieWrites')%20%26%26%20!own('hashNavigateTo'))%20%7B%0A" ++
        "%20%20%20%20%20%20this.hashNavigateTo%20%3D%20'https://ks-other.invalid/__fixtures/lifecycle.html%23moved';%0A" ++
        "%20%20%20%20%7D%0A" ++
        "%20%20%20%20return%20undefined;%0A" ++
        "%20%20%7D,%0A" ++
        "%7D);%0A" ++
        "</script>",
    );
    if (ok) {
        const pe = client.send("Page.enable", "{}") catch null;
        if (p := pe) {
            client.alloc.free(p);
        } else {
            ok = false;
        }
    }
    if (ok) {
        const start_res = client.eval("location.href") catch null;
        let start_url: []const u8 = "";
        if (sr := start_res) {
            if (u := extractJsonString(sr, "value")) {
                start_url = client.alloc.dupe(u8, u) catch "";
            }
            client.alloc.free(sr);
        }
        defer if (start_url.len > 0) client.alloc.free(start_url);

        const kd = client.send("Input.dispatchKeyEvent", "{\"type\":\"keyDown\",\"key\":\"Escape\",\"code\":\"Escape\",\"windowsVirtualKeyCode\":27,\"nativeVirtualKeyCode\":27}") catch null;
        if (k := kd) client.alloc.free(k) else ok = false;
        const ku = client.send("Input.dispatchKeyEvent", "{\"type\":\"keyUp\",\"key\":\"Escape\",\"code\":\"Escape\",\"windowsVirtualKeyCode\":27,\"nativeVirtualKeyCode\":27}") catch null;
        if (k := ku) client.alloc.free(k) else ok = false;

        if (ok) {
            * = client.evalTrue("(() => { document.cookie = 'ks_after_key=1; Path=/'; return true; })()");
            const cur_res = client.eval("location.href") catch null;
            if (cr := cur_res) {
                if (u := extractJsonString(cr, "value")) {
                    ok = start_url.len > 0 && std.mem.eql(u8, u, start_url);
                } else {
                    ok = false;
                }
                client.alloc.free(cr);
            } else {
                ok = false;
            }
        }
        if (ok) {
            const cookies_res = client.send("Network.getAllCookies", "{}") catch null;
            if (cr := cookies_res) {
                ok = std.mem.indexOf(u8, cr, "ks_after_key") == null;
                client.alloc.free(cr);
            } else {
                ok = false;
            }
        }
    }
    recordCase(res, "input-reply-origin", ok);
}

// ============================================================================
// 7. tldraw-app-shell (test/e2e/tldraw-app-shell.e2e.test.ts)
// ============================================================================
fn runTldrawAppShell(client: *DirectCdpClient, res: *SuiteResult) {
    // Case 1: scheduler.postTask
    let ok1 = client.setContent("<p>x</p>");
    if (ok1) {
        ok1 = client.evalTrue(
            "(async () => {\n" ++
            "  const seen = [];\n" ++
            "  const task = globalThis.scheduler.postTask(() => { seen.push('task'); return 7; });\n" ++
            "  queueMicrotask(() => seen.push('microtask'));\n" ++
            "  seen.push('sync');\n" ++
            "  const value = await task;\n" ++
            "  return JSON.stringify([...seen, String(value)]) === '[\"sync\",\"microtask\",\"task\",\"7\"]';\n" ++
            "})()",
        );
    }

    // Case 2: IndexedDB
    let ok2 = client.setContent("<p>x</p>");
    if (ok2) {
        ok2 = client.evalTrue(
            "(async () => {\n" ++
            "  const db = await new Promise((resolve, reject) => {\n" ++
            "    const req = indexedDB.open('ks-test', 1);\n" ++
            "    req.onupgradeneeded = () => req.result.createObjectStore('records');\n" ++
            "    req.onsuccess = () => resolve(req.result);\n" ++
            "    req.onerror = () => reject(req.error);\n" ++
            "  });\n" ++
            "  await new Promise((resolve, reject) => {\n" ++
            "    const tx = db.transaction('records', 'readwrite');\n" ++
            "    tx.objectStore('records').put({ shape: 'draw' }, 'a');\n" ++
            "    tx.oncomplete = () => resolve();\n" ++
            "    tx.onerror = () => reject(tx.error);\n" ++
            "  });\n" ++
            "  const names = (await indexedDB.databases()).map((d) => d.name);\n" ++
            "  const record = await new Promise((resolve, reject) => {\n" ++
            "    const req = db.transaction('records').objectStore('records').get('a');\n" ++
            "    req.onsuccess = () => resolve(req.result);\n" ++
            "    req.onerror = () => reject(req.error);\n" ++
            "  });\n" ++
            "  return JSON.stringify({ names, record }) === '{\"names\":[\"ks-test\"],\"record\":{\"shape\":\"draw\"}}';\n" ++
            "})()",
        );
    }

    // Case 3: ctx.fill(Path2D)
    let ok3 = client.setViewport(200, 100);
    if (ok3) {
        ok3 = client.setContent(
            "<body style=\"margin:0;background:#fff\"><canvas id=\"c\" width=\"200\" height=\"100\"></canvas>\n" ++
            "<script>\n" ++
            "  const ctx = document.getElementById('c').getContext('2d');\n" ++
            "  ctx.fillStyle = '#e00'; ctx.beginPath(); ctx.rect(0, 0, 40, 40);\n" ++
            "  const outline = new Path2D('M100 0h40v40h-40z');\n" ++
            "  const moved = new Path2D(); moved.addPath(outline, { e: 20, f: 50 });\n" ++
            "  const dropped = new Path2D(); dropped.addPath(new Path2D('M60 60h20v20h-20z'), { e: NaN });\n" ++
            "  ctx.fill(outline); ctx.fill(moved); ctx.fill(dropped); ctx.fill();\n" ++
            "</script>",
        );
    }
    if (ok3) {
        * = usleep(300_000);
        if (png_bytes := captureScreenshotPng(client, client.alloc)) {
            defer client.alloc.free(png_bytes);
            if (png := decodePng(client.alloc, png_bytes)) {
                defer client.alloc.free(png.rgba);
                const redAt = struct {
                    static fn check(p: DecodedPng, x: u32, y: u32): bool {
                        if (x >= p.width || y >= p.height) return false;
                        const idx = (@as(usize, y) * @as(usize, p.width) + @as(usize, x)) * 4;
                        return p.rgba[idx] > 150 && p.rgba[idx + 1] < 80 && p.rgba[idx + 2] < 80;
                    }
                }.check;
                ok3 = redAt(png, 20, 20) && redAt(png, 120, 20) && redAt(png, 140, 70) &&
                    !redAt(png, 70, 20) && !redAt(png, 110, 70) && !redAt(png, 70, 70);
            } else {
                ok3 = false;
            }
        } else {
            ok3 = false;
        }
        if (ok3) {
            ok3 = client.evalTrue(
                "(() => { try { Path2D.prototype.moveTo.call({}, 0, 0); return false; } catch (e) { return e.name === 'TypeError'; } })()",
            );
        }
    }

    // Case 4: trusted pointermove getCoalescedEvents
    let ok4 = client.setViewport(200, 100);
    if (ok4) {
        ok4 = client.setContent(
            "<body style=\"margin:0\"><div style=\"width:200px;height:100px\"></div>\n" ++
            "<script>\n" ++
            "  window.moves = [];\n" ++
            "  addEventListener('pointermove', (e) => {\n" ++
            "    const list = e.getCoalescedEvents();\n" ++
            "    window.moves.push({ n: list.length, x: list[0] ? list[0].clientX : null, type: list[0] ? list[0].type : null });\n" ++
            "  });\n" ++
            "</script>",
        );
    }
    if (ok4) {
        ok4 = mouseMove(client, 50, 50);
    }
    if (ok4) {
        ok4 = client.evalTrue("JSON.stringify(window.moves.at(-1)) === '{\"n\":1,\"x\":50,\"type\":\"pointermove\"}'");
    }

    // Case 5: pointer-events:all button takes click back from layer
    let ok5 = client.setViewport(400, 300);
    if (ok5) {
        ok5 = client.setContent(
            "<body style=\"margin:0\"><div style=\"position:relative;width:400px;height:300px\">\n" ++
            "  <span dir=\"ltr\"><div id=\"canvas\" style=\"position:absolute;inset:0;width:100%;height:100%\"></div></span>\n" ++
            "  <div id=\"layer\" style=\"position:relative;height:100%;z-index:300;pointer-events:none\">\n" ++
            "    <button id=\"tool\" style=\"position:absolute;left:20px;bottom:20px;width:40px;height:40px;pointer-events:all\"></button>\n" ++
            "  </div>\n" ++
            "</div>\n" ++
            "<script>window.clicks = []; addEventListener('click', (e) => window.clicks.push(e.target.id));</script>",
        );
    }
    if (ok5) ok5 = client.evalTrue("document.getElementById('layer').getBoundingClientRect().top === 0");
    if (ok5) ok5 = mouseClick(client, 40, 260);
    if (ok5) ok5 = mouseClick(client, 200, 100);
    if (ok5) ok5 = client.evalTrue("JSON.stringify(window.clicks) === '[\"tool\",\"canvas\"]'");

    // Case 6: pointer boundary events before mouse ones
    let ok6 = client.setViewport(400, 300);
    if (ok6) {
        ok6 = client.setContent(
            "<body style=\"margin:0\">\n" ++
            "<div id=\"a\" style=\"position:absolute;left:0;top:0;width:100px;height:100px\"></div>\n" ++
            "<div id=\"b\" style=\"position:absolute;left:200px;top:0;width:100px;height:100px\"></div>\n" ++
            "<script>\n" ++
            "  window.log = [];\n" ++
            "  for (const t of ['pointerover','pointerenter','pointerout','pointerleave','mouseover','mouseenter','mouseout','mouseleave']) {\n" ++
            "    document.addEventListener(t, (e) => { if (e.target.id) log.push(t + ':' + e.target.id + (e.pointerType ? '/' + e.pointerType : '')); }, true);\n" ++
            "  }\n" ++
            "</script>",
        );
    }
    if (ok6) {
        ok6 = mouseMove(client, 350, 250);
        * = usleep(100_000);
        if (ok6) ok6 = mouseMove(client, 50, 50);
        * = usleep(100_000);
        if (ok6) ok6 = mouseMove(client, 250, 50);
        * = usleep(100_000);
        if (ok6) {
            ok6 = client.evalTrue(
                "JSON.stringify(window.log) === '[\"pointerover:a/mouse\",\"pointerenter:a/mouse\",\"mouseover:a\",\"mouseenter:a\",\"pointerout:a/mouse\",\"pointerleave:a/mouse\",\"pointerover:b/mouse\",\"pointerenter:b/mouse\",\"mouseout:a\",\"mouseleave:a\",\"mouseover:b\",\"mouseenter:b\"]'",
            );
        }
    }

    recordCase(res, "tldraw-app-shell", ok1 && ok2 && ok3 && ok4 && ok5 && ok6);
}

// ============================================================================
// 8. wpt-regression-debt (test/e2e/wpt-regression-debt.e2e.test.ts)
// ============================================================================
fn runWptRegressionDebt(client: *DirectCdpClient, res: *SuiteResult) {
    let ok1 = client.setContent("<div id=parent><i></i><b></b><u></u></div>");
    if (ok1) {
        ok1 = client.evalTrue(
            "(async () => {\n" ++
            "  const mathAnchor = document.createElementNS('http://www.w3.org/1998/Math/MathML', 'a');\n" ++
            "  const parent = document.getElementById('parent');\n" ++
            "  const kept = parent.children[1];\n" ++
            "  const recordsPromise = new Promise((resolve) => {\n" ++
            "    new MutationObserver((records) => resolve(records.map((r) => ({ added: [...r.addedNodes].map((n) => n.localName), removed: [...r.removedNodes].map((n) => n.localName) })))).observe(parent, { childList: true });\n" ++
            "  });\n" ++
            "  parent.replaceChildren(kept);\n" ++
            "  const records = await recordsPromise;\n" ++
            "  const fragmentParent = document.createElement('div');\n" ++
            "  const fragment = document.createDocumentFragment();\n" ++
            "  fragment.append(document.createElement('em'), document.createElement('strong'));\n" ++
            "  const fragmentRecords = [];\n" ++
            "  new MutationObserver((entries) => fragmentRecords.push(...entries)).observe(fragmentParent, { childList: true });\n" ++
            "  fragmentParent.replaceChildren(fragment);\n" ++
            "  await Promise.resolve();\n" ++
            "  const emptyParent = document.createElement('div');\n" ++
            "  let emptyRecords = 0;\n" ++
            "  new MutationObserver((entries) => { emptyRecords += entries.length; }).observe(emptyParent, { childList: true });\n" ++
            "  emptyParent.replaceChildren();\n" ++
            "  await Promise.resolve();\n" ++
            "  const firstDoc = document.implementation.createHTMLDocument('first');\n" ++
            "  const secondDoc = document.implementation.createHTMLDocument('second');\n" ++
            "  const forward = firstDoc.compareDocumentPosition(secondDoc);\n" ++
            "  const reverse = secondDoc.compareDocumentPosition(firstDoc);\n" ++
            "  const progressResult = await new Promise((resolve, reject) => {\n" ++
            "    const reader = new FileReader(); let duringProgress = 'unset';\n" ++
            "    reader.onprogress = () => { duringProgress = reader.result; };\n" ++
            "    reader.onerror = () => reject(reader.error);\n" ++
            "    reader.onloadend = () => resolve({ duringProgress, finalResult: reader.result });\n" ++
            "    reader.readAsText(new Blob(['done']));\n" ++
            "  });\n" ++
            "  const progressAbort = await new Promise((resolve) => {\n" ++
            "    const reader = new FileReader();\n" ++
            "    reader.onprogress = () => reader.abort();\n" ++
            "    reader.onabort = () => resolve({ event: 'abort', result: reader.result, readyState: reader.readyState });\n" ++
            "    reader.onload = () => resolve({ event: 'load' });\n" ++
            "    reader.readAsText(new Blob(['stop']));\n" ++
            "  });\n" ++
            "  const actual = {\n" ++
            "    mathRelList: mathAnchor.relList ? mathAnchor.relList.constructor.name : undefined,\n" ++
            "    records, fragmentAdded: [...fragmentRecords[0].addedNodes].map((n) => n.localName), emptyRecords,\n" ++
            "    disconnected: { forward, reverse, forwardAgain: firstDoc.compareDocumentPosition(secondDoc) },\n" ++
            "    progressResult, progressAbort,\n" ++
            "  };\n" ++
            "  const expected = {\n" ++
            "    mathRelList: 'DOMTokenList', records: [{ added: ['b'], removed: ['i', 'b', 'u'] }], fragmentAdded: ['em', 'strong'], emptyRecords: 0,\n" ++
            "    disconnected: { forward: 37, reverse: 35, forwardAgain: 37 },\n" ++
            "    progressResult: { duringProgress: null, finalResult: 'done' },\n" ++
            "    progressAbort: { event: 'abort', result: null, readyState: 2 },\n" ++
            "  };\n" ++
            "  return JSON.stringify(actual) === JSON.stringify(expected);\n" ++
            "})()",
        );
    }

    let ok2 = client.setContent("<title>crypto</title>");
    if (ok2) {
        ok2 = client.evalTrue(
            "(async () => {\n" ++
            "  const errorName = (length) => crypto.subtle.deriveBits({}, {}, length).then(() => 'resolved', (e) => e.name);\n" ++
            "  const out = await Promise.all([errorName(NaN), errorName(Infinity), errorName(-Infinity), errorName('Infinity'), errorName({ valueOf: () => Infinity }), errorName(8n)]);\n" ++
            "  return JSON.stringify(out) === '[\"TypeError\",\"TypeError\",\"TypeError\",\"TypeError\",\"TypeError\",\"TypeError\"]';\n" ++
            "})()",
        );
    }

    recordCase(res, "wpt-regression-debt", ok1 && ok2);
}

fn worker1(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runAssetImportStub(&client, res);
    runBridgeV8DefinesOnBoa(&client, res);
}

fn worker2(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runBridgeInheritV8(&client, res);
    runFetchInitHeaders(&client, res);
}

fn worker3(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runCssTypedOm(&client, res);
    runInputReplyOrigin(&client, res);
}

fn worker4(res: *SuiteResult) {
    let client = DirectCdpClient.init(std.heap.page_allocator) catch {
        res.failed += 2;
        return;
    };
    defer client.deinit();
    runTldrawAppShell(&client, res);
    runWptRegressionDebt(&client, res);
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
    std.debug.print("Direct CDP E2E Batch 36 Summary (4 threads): {d} passed, {d} failed in {d}ms\n", .{ total_passed, total_failed, elapsed_ms });
    if (total_failed > 0 || total_passed != 8) {
        std.process.exit(1);
    }
}
