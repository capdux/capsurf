// src/js/impl/svg_classes_impl.cp
// Native CP implementation for SVG & MathML DOM classes and geometry/viewBox helpers:
// SVGAnimatedString, SVGElement, SVGNumber/SVGAnimated*/SVG*List,
// SVGAnimatedEnumeration, SVGUnitTypes, SVG_DIRECT_SUBS inheritance,
// SVGFEBlendElement.prototype.mode, MathMLElement, SVG href descriptors,
// Element.prototype.getTotalLength, Element.prototype.viewBox.

import {
    JSRuntime,
    JSContext,
    JSValue,
    JS_GetRuntime,
    JS_GetGlobalObject,
    JS_NewObject,
    JS_NewArray,
    JS_IsFunction,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_NewAtom,
    JS_FreeAtom,
    JS_DefinePropertyGetSet,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Call,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToBool,
    JS_ToFloat64,
    JS_FreeValue,
    JS_DupValue,
    JS_GetException,
    JS_PROP_CONFIGURABLE,
    JS_PROP_C_W_E,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    jsInt,
    jsFloat,
    jsBool,
    jsNull,
    jsUndefined,
    jsException,
    jsNewString,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlThrowTypeError,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

const SVG_NS: []const u8 = "http://www.w3.org/2000/svg";
const XLINK_NS: []const u8 = "http://www.w3.org/1999/xlink";

fn isObject(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn isObjectOrFunction(ctx: *JSContext, v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, v);
}

fn jsCall0(ctx: *JSContext, fn_val: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, fn_val, this_val, 0, &dummy);
}

fn jsCall1(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue): JSValue {
    let args: [1]JSValue = [a0];
    return JS_Call(ctx, fn_val, this_val, 1, &args);
}

fn jsCall2(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue): JSValue {
    let args: [2]JSValue = [a0, a1];
    return JS_Call(ctx, fn_val, this_val, 2, &args);
}

fn jsCall3(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue, a2: JSValue): JSValue {
    let args: [3]JSValue = [a0, a1, a2];
    return JS_Call(ctx, fn_val, this_val, 3, &args);
}

fn jsGetAttr(ctx: *JSContext, el: JSValue, attr_name: []const u8): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, el, "getAttribute");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    const k = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, k);
    return jsCall1(ctx, fn_val, el, k);
}

fn jsGetAttrVal(ctx: *JSContext, el: JSValue, attr_val: JSValue): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, el, "getAttribute");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    return jsCall1(ctx, fn_val, el, attr_val);
}

fn jsSetAttr(ctx: *JSContext, el: JSValue, attr_name: []const u8, val: JSValue): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, el, "setAttribute");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const k = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, k);
    return jsCall2(ctx, fn_val, el, k, val);
}

fn jsSetAttrVal(ctx: *JSContext, el: JSValue, attr_val: JSValue, val: JSValue): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, el, "setAttribute");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    return jsCall2(ctx, fn_val, el, attr_val, val);
}

fn jsHasAttr(ctx: *JSContext, el: JSValue, attr_name: []const u8): bool {
    const fn_val = JS_GetPropertyStr(ctx, el, "hasAttribute");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return false;
    const k = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, k);
    const res = jsCall1(ctx, fn_val, el, k);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return false;
    return JS_ToBool(ctx, res) > 0;
}

fn jsHasAttrNS(ctx: *JSContext, el: JSValue, ns: []const u8, local: []const u8): bool {
    const fn_val = JS_GetPropertyStr(ctx, el, "hasAttributeNS");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return false;
    const ns_v = jsNewString(ctx, ns);
    defer JS_FreeValue(ctx, ns_v);
    const l_v = jsNewString(ctx, local);
    defer JS_FreeValue(ctx, l_v);
    const res = jsCall2(ctx, fn_val, el, ns_v, l_v);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return false;
    return JS_ToBool(ctx, res) > 0;
}

fn jsGetAttrNS(ctx: *JSContext, el: JSValue, ns: []const u8, local: []const u8): JSValue {
    const fn_val = JS_GetPropertyStr(ctx, el, "getAttributeNS");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    const ns_v = jsNewString(ctx, ns);
    defer JS_FreeValue(ctx, ns_v);
    const l_v = jsNewString(ctx, local);
    defer JS_FreeValue(ctx, l_v);
    return jsCall2(ctx, fn_val, el, ns_v, l_v);
}

fn jsSetAttrNS(ctx: *JSContext, el: JSValue, ns: []const u8, qname: []const u8, val: JSValue): bool {
    const fn_val = JS_GetPropertyStr(ctx, el, "setAttributeNS");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return false;
    const ns_v = jsNewString(ctx, ns);
    defer JS_FreeValue(ctx, ns_v);
    const q_v = jsNewString(ctx, qname);
    defer JS_FreeValue(ctx, q_v);
    const res = jsCall3(ctx, fn_val, el, ns_v, q_v, val);
    defer JS_FreeValue(ctx, res);
    return !jsIsException(res);
}

fn jsToStringVal(ctx: *JSContext, v: JSValue): JSValue {
    if (v.tag == JS_TAG_STRING) return JS_DupValue(ctx, v);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const str_fn = JS_GetPropertyStr(ctx, g, "String");
    defer JS_FreeValue(ctx, str_fn);
    if (JS_IsFunction(ctx, str_fn)) {
        return jsCall1(ctx, str_fn, jsUndefined(), v);
    }
    return jsNewString(ctx, "");
}

fn jsOrEmptyString(ctx: *JSContext, v: JSValue): JSValue {
    if (JS_ToBool(ctx, v) > 0) {
        return v;
    }
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "");
}

fn jsParseFloatVal(ctx: *JSContext, v: JSValue): f64 {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const pf = JS_GetPropertyStr(ctx, g, "parseFloat");
    defer JS_FreeValue(ctx, pf);
    if (!JS_IsFunction(ctx, pf)) return std.math.nan(f64);
    const res = jsCall1(ctx, pf, jsUndefined(), v);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return std.math.nan(f64);
    }
    let out: f64 = 0.0;
    if (JS_ToFloat64(ctx, &out, res) < 0) return std.math.nan(f64);
    return out;
}

fn registerGlobalCtor(ctx: *JSContext, global_obj: JSValue, name_cstr: [*:0]const u8, ctor: JSValue) {
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, name_cstr, JS_DupValue(ctx, ctor), JS_PROP_C_W_E); }
    const gt = JS_GetPropertyStr(ctx, global_obj, "globalThis");
    defer JS_FreeValue(ctx, gt);
    if (isObject(gt)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, name_cstr, JS_DupValue(ctx, ctor)); }
    }
    const win = JS_GetPropertyStr(ctx, global_obj, "window");
    defer JS_FreeValue(ctx, win);
    if (isObject(win)) {
        unsafe { * = JS_SetPropertyStr(ctx, win, name_cstr, JS_DupValue(ctx, ctor)); }
    }
    JS_FreeValue(ctx, ctor);
}

fn defineDataGetter(
    ctx: *JSContext,
    obj: JSValue,
    name_cstr: [*:0]const u8,
    getter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue),
    magic: i32,
    data: [*]const JSValue!,
    data_len: i32,
    flags: i32,
) {
    const atom = JS_NewAtom(ctx, name_cstr);
    defer JS_FreeAtom(ctx, atom);
    const g_fn = JS_NewCFunctionData2(ctx, getter, name_cstr, 0, magic, data_len, data);
    * = JS_DefinePropertyGetSet(ctx, obj, atom, g_fn, jsUndefined(), flags);
}

fn defineDataGetterSetter(
    ctx: *JSContext,
    obj: JSValue,
    name_cstr: [*:0]const u8,
    getter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue),
    setter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue),
    magic: i32,
    data: [*]const JSValue!,
    data_len: i32,
    flags: i32,
) {
    const atom = JS_NewAtom(ctx, name_cstr);
    defer JS_FreeAtom(ctx, atom);
    const g_fn = JS_NewCFunctionData2(ctx, getter, name_cstr, 0, magic, data_len, data);
    const s_fn = JS_NewCFunctionData2(ctx, setter, name_cstr, 1, magic, data_len, data);
    * = JS_DefinePropertyGetSet(ctx, obj, atom, g_fn, s_fn, flags);
}

fn asciiLowerEq(a: []const u8, b_lower: []const u8): bool {
    if (a.len != b_lower.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        let ch = a[i];
        if (ch >= 'A' && ch <= 'Z') ch += 32;
        if (ch != b_lower[i]) return false;
    }
    return true;
}

fn sliceEquals(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

// ============================================================================
// 1. Constructors (Illegal / No-op)
// ============================================================================

@c fn qjs_svg_illegal_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_svg_noop_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = new_target;
    * = argc;
    * = argv;
    return jsUndefined();
}

// ============================================================================
// 2. SVGAnimatedString
// ============================================================================

fn svgAnimStrAttrNameLen(ctx: *JSContext, this_val: JSValue, out_buf: *[128]u8): usize {
    const attr_val = JS_GetPropertyStr(ctx, this_val, "_attrName");
    defer JS_FreeValue(ctx, attr_val);
    if (JS_ToBool(ctx, attr_val) <= 0) {
        @memcpy(out_buf[0..5], "class");
        return 5;
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, attr_val, 0);
    if (ptr == null) {
        @memcpy(out_buf[0..5], "class");
        return 5;
    }
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    const n = @min(s.len, out_buf.len);
    @memcpy(out_buf[0..n], s[0..n]);
    return n;
}

@c fn qjs_svg_anim_str_get_baseVal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const el = JS_GetPropertyStr(ctx, this_val, "_element");
    if (JS_ToBool(ctx, el) > 0) {
        const get_attr_fn = JS_GetPropertyStr(ctx, el, "getAttribute");
        const has_get_attr = JS_IsFunction(ctx, get_attr_fn);
        JS_FreeValue(ctx, get_attr_fn);
        if (has_get_attr) {
            let attr_buf: [128]u8 = [0; 128];
            const attr_len = svgAnimStrAttrNameLen(ctx, this_val, &attr_buf);
            const attr = attr_buf[0..attr_len];
            if (sliceEquals(attr, "href")) {
                if (jsHasAttr(ctx, el, "href")) {
                    const res = jsGetAttr(ctx, el, "href");
                    JS_FreeValue(ctx, el);
                    if (jsIsException(res)) return res;
                    return jsOrEmptyString(ctx, res);
                }
                if (jsHasAttrNS(ctx, el, XLINK_NS, "href")) {
                    const res = jsGetAttrNS(ctx, el, XLINK_NS, "href");
                    JS_FreeValue(ctx, el);
                    if (jsIsException(res)) return res;
                    return jsOrEmptyString(ctx, res);
                }
                if (jsHasAttr(ctx, el, "xlink:href")) {
                    const res = jsGetAttr(ctx, el, "xlink:href");
                    JS_FreeValue(ctx, el);
                    if (jsIsException(res)) return res;
                    return jsOrEmptyString(ctx, res);
                }
                JS_FreeValue(ctx, el);
                return jsNewString(ctx, "");
            }
            const res = jsGetAttr(ctx, el, attr);
            JS_FreeValue(ctx, el);
            if (jsIsException(res)) return res;
            return jsOrEmptyString(ctx, res);
        }
    }
    JS_FreeValue(ctx, el);
    const bv = JS_GetPropertyStr(ctx, this_val, "_baseVal");
    if (jsIsException(bv)) return bv;
    return jsOrEmptyString(ctx, bv);
}

@c fn qjs_svg_anim_str_set_baseVal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const str_val = jsToStringVal(ctx, val);
    if (jsIsException(str_val)) return str_val;
    defer JS_FreeValue(ctx, str_val);

    const el = JS_GetPropertyStr(ctx, this_val, "_element");
    defer JS_FreeValue(ctx, el);
    if (JS_ToBool(ctx, el) > 0) {
        const set_attr_fn = JS_GetPropertyStr(ctx, el, "setAttribute");
        const has_set_attr = JS_IsFunction(ctx, set_attr_fn);
        JS_FreeValue(ctx, set_attr_fn);
        if (has_set_attr) {
            let attr_buf: [128]u8 = [0; 128];
            const attr_len = svgAnimStrAttrNameLen(ctx, this_val, &attr_buf);
            const attr = attr_buf[0..attr_len];
            if (sliceEquals(attr, "href")) {
                if (!jsHasAttr(ctx, el, "href") && (jsHasAttrNS(ctx, el, XLINK_NS, "href") || jsHasAttr(ctx, el, "xlink:href"))) {
                    const set_ns_fn = JS_GetPropertyStr(ctx, el, "setAttributeNS");
                    const has_set_ns = JS_IsFunction(ctx, set_ns_fn);
                    JS_FreeValue(ctx, set_ns_fn);
                    if (has_set_ns) {
                        * = jsSetAttrNS(ctx, el, XLINK_NS, "xlink:href", str_val);
                    } else {
                        const r = jsSetAttr(ctx, el, "xlink:href", str_val);
                        JS_FreeValue(ctx, r);
                    }
                } else {
                    const r = jsSetAttr(ctx, el, "href", str_val);
                    JS_FreeValue(ctx, r);
                }
            } else {
                const r = jsSetAttr(ctx, el, attr, str_val);
                JS_FreeValue(ctx, r);
            }
            return jsUndefined();
        }
    }
    * = JS_SetPropertyStr(ctx, this_val, "_baseVal", JS_DupValue(ctx, str_val));
    return jsUndefined();
}

@c fn qjs_svg_anim_str_get_animVal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return JS_GetPropertyStr(ctx, this_val, "baseVal");
}

@c fn qjs_svg_anim_str_toString(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return JS_GetPropertyStr(ctx, this_val, "baseVal");
}

// ============================================================================
// 3. SVGElement
// ============================================================================

@c fn qjs_svg_el_getComputedTextLength(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const tc = JS_GetPropertyStr(ctx, this_val, "textContent");
    if (jsIsException(tc)) return tc;
    const txt = if (JS_ToBool(ctx, tc) > 0) jsToStringVal(ctx, tc) else jsNewString(ctx, "");
    JS_FreeValue(ctx, tc);
    if (jsIsException(txt)) return txt;
    defer JS_FreeValue(ctx, txt);

    if (JS_ToBool(ctx, txt) <= 0) return jsInt(0);

    const len_val = JS_GetPropertyStr(ctx, txt, "length");
    defer JS_FreeValue(ctx, len_val);
    let txt_len: f64 = 0.0;
    * = JS_ToFloat64(ctx, &txt_len, len_val);
    if (txt_len <= 0.0) return jsInt(0);

    let fs: f64 = 16.0;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gcs = JS_GetPropertyStr(ctx, g, "getComputedStyle");
    defer JS_FreeValue(ctx, gcs);
    if (JS_IsFunction(ctx, gcs)) {
        const cs = jsCall1(ctx, gcs, jsUndefined(), this_val);
        if (jsIsException(cs)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else {
            defer JS_FreeValue(ctx, cs);
            if (JS_ToBool(ctx, cs) > 0) {
                const font_size = JS_GetPropertyStr(ctx, cs, "fontSize");
                if (jsIsException(font_size)) {
                    const exc = JS_GetException(ctx);
                    JS_FreeValue(ctx, exc);
                } else {
                    defer JS_FreeValue(ctx, font_size);
                    if (JS_ToBool(ctx, font_size) > 0) {
                        const parsed = jsParseFloatVal(ctx, font_size);
                        if (!std.math.isNan(parsed) && parsed > 0.0) {
                            fs = parsed;
                        }
                    }
                }
            }
        }
    }
    return jsFloat(txt_len * fs * 0.6);
}

@c fn qjs_svg_el_get_className(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const existing = JS_GetPropertyStr(ctx, this_val, "_svgClassName");
    if (jsIsException(existing)) return existing;
    if (JS_ToBool(ctx, existing) > 0) return existing;
    JS_FreeValue(ctx, existing);

    const anim_proto = unsafe { func_data[0] };
    const anim_str = JS_NewObject(ctx);
    if (jsIsException(anim_str)) return anim_str;
    * = JS_SetPrototype(ctx, anim_str, anim_proto);
    * = JS_SetPropertyStr(ctx, anim_str, "_element", JS_DupValue(ctx, this_val));
    * = JS_SetPropertyStr(ctx, this_val, "_svgClassName", JS_DupValue(ctx, anim_str));
    return anim_str;
}

@c fn qjs_svg_el_set_className(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    * = func_data;
    if (argc > 0) {
        const arg0 = unsafe { argv[0] };
        if (arg0.tag == JS_TAG_STRING) {
            const r = jsSetAttr(ctx, this_val, "class", arg0);
            JS_FreeValue(ctx, r);
        }
    }
    return jsUndefined();
}

@c fn qjs_svg_el_get_ownerSVGElement(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let cur = JS_GetPropertyStr(ctx, this_val, "parentNode");
    if (jsIsException(cur)) return cur;
    if (JS_ToBool(ctx, cur) <= 0) {
        JS_FreeValue(ctx, cur);
        cur = JS_GetPropertyStr(ctx, this_val, "parentElement");
        if (jsIsException(cur)) return cur;
    }

    let guard: usize = 0;
    while (JS_ToBool(ctx, cur) > 0 && guard < 4096) : (guard += 1) {
        const ns_val = JS_GetPropertyStr(ctx, cur, "namespaceURI");
        if (jsIsException(ns_val)) {
            JS_FreeValue(ctx, cur);
            return ns_val;
        }
        let ns_ok = false;
        if (ns_val.tag == JS_TAG_STRING) {
            let nlen: usize = 0;
            const nptr = JS_ToCStringLen2(ctx, &nlen, ns_val, 0);
            if (nptr != null) {
                ns_ok = sliceEquals(unsafe { nptr.?[0..nlen] }, SVG_NS);
                JS_FreeCString(ctx, nptr);
            }
        }
        JS_FreeValue(ctx, ns_val);
        if (!ns_ok) {
            JS_FreeValue(ctx, cur);
            return jsNull();
        }

        let tag_val = JS_GetPropertyStr(ctx, cur, "localName");
        if (jsIsException(tag_val)) {
            JS_FreeValue(ctx, cur);
            return tag_val;
        }
        if (JS_ToBool(ctx, tag_val) <= 0) {
            JS_FreeValue(ctx, tag_val);
            tag_val = JS_GetPropertyStr(ctx, cur, "tagName");
            if (jsIsException(tag_val)) {
                JS_FreeValue(ctx, cur);
                return tag_val;
            }
        }
        const tag_str = if (JS_ToBool(ctx, tag_val) > 0) jsToStringVal(ctx, tag_val) else jsNewString(ctx, "");
        JS_FreeValue(ctx, tag_val);
        if (jsIsException(tag_str)) {
            JS_FreeValue(ctx, cur);
            return tag_str;
        }
        let is_fo = false;
        let is_svg = false;
        let tlen: usize = 0;
        const tptr = JS_ToCStringLen2(ctx, &tlen, tag_str, 0);
        if (tptr != null) {
            const ts = unsafe { tptr.?[0..tlen] };
            is_fo = asciiLowerEq(ts, "foreignobject");
            is_svg = asciiLowerEq(ts, "svg");
            JS_FreeCString(ctx, tptr);
        }
        JS_FreeValue(ctx, tag_str);
        if (is_fo) {
            JS_FreeValue(ctx, cur);
            return jsNull();
        }
        if (is_svg) {
            return cur;
        }

        let next = JS_GetPropertyStr(ctx, cur, "parentNode");
        if (jsIsException(next)) {
            JS_FreeValue(ctx, cur);
            return next;
        }
        if (JS_ToBool(ctx, next) <= 0) {
            JS_FreeValue(ctx, next);
            next = JS_GetPropertyStr(ctx, cur, "parentElement");
            if (jsIsException(next)) {
                JS_FreeValue(ctx, cur);
                return next;
            }
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return jsNull();
}

// ============================================================================
// 4. SVGAnimatedEnumeration & SVGFEBlendElement.mode
// ============================================================================

@c fn qjs_svg_anim_enum_get_baseVal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const el = JS_GetPropertyStr(ctx, this_val, "_element");
    defer JS_FreeValue(ctx, el);
    const enum_map = JS_GetPropertyStr(ctx, this_val, "_enumMap");
    defer JS_FreeValue(ctx, enum_map);
    if (JS_ToBool(ctx, el) <= 0 || JS_ToBool(ctx, enum_map) <= 0) {
        return jsInt(0);
    }

    const def_val_js = JS_GetPropertyStr(ctx, this_val, "_defaultVal");
    defer JS_FreeValue(ctx, def_val_js);
    const def_out = if (JS_ToBool(ctx, def_val_js) > 0) JS_DupValue(ctx, def_val_js) else jsInt(0);

    const attr_name = JS_GetPropertyStr(ctx, this_val, "_attrName");
    defer JS_FreeValue(ctx, attr_name);

    const raw_attr = jsGetAttrVal(ctx, el, attr_name);
    if (jsIsException(raw_attr)) {
        JS_FreeValue(ctx, def_out);
        return raw_attr;
    }
    const raw_str = if (JS_ToBool(ctx, raw_attr) > 0) jsToStringVal(ctx, raw_attr) else jsNewString(ctx, "");
    JS_FreeValue(ctx, raw_attr);
    if (jsIsException(raw_str)) {
        JS_FreeValue(ctx, def_out);
        return raw_str;
    }
    defer JS_FreeValue(ctx, raw_str);

    let rlen: usize = 0;
    const rptr = JS_ToCStringLen2(ctx, &rlen, raw_str, 0);
    if (rptr == null) return def_out;
    defer JS_FreeCString(ctx, rptr);
    const trimmed = std.mem.trim(u8, unsafe { rptr.?[0..rlen] }, " \t\n\r\x0c\x0b");
    if (trimmed.len == 0) return def_out;

    let lower_buf: [128]u8 = [0; 128];
    const n = @min(trimmed.len, lower_buf.len - 1);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        let ch = trimmed[i];
        if (ch >= 'A' && ch <= 'Z') ch += 32;
        lower_buf[i] = ch;
    }
    lower_buf[n] = 0;

    const mapped = unsafe { JS_GetPropertyStr(ctx, enum_map, @ptrCast(&lower_buf)) };
    if (jsIsException(mapped)) {
        JS_FreeValue(ctx, def_out);
        return mapped;
    }
    if (JS_ToBool(ctx, mapped) > 0) {
        JS_FreeValue(ctx, def_out);
        return mapped;
    }
    JS_FreeValue(ctx, mapped);
    return def_out;
}

@c fn qjs_svg_anim_enum_set_baseVal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const el = JS_GetPropertyStr(ctx, this_val, "_element");
    defer JS_FreeValue(ctx, el);
    const rev_map = JS_GetPropertyStr(ctx, this_val, "_revMap");
    defer JS_FreeValue(ctx, rev_map);
    if (JS_ToBool(ctx, el) <= 0 || JS_ToBool(ctx, rev_map) <= 0) {
        return jsUndefined();
    }

    const v = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    let num: f64 = 0.0;
    if (JS_ToFloat64(ctx, &num, v) < 0) return jsException();

    if (std.math.isNan(num) || std.math.isInf(num) || @floor(num) != num || num <= 0.0 || num > 2147483647.0) {
        return webidlThrowTypeError(ctx, "Failed to set the 'baseVal' property on 'SVGAnimatedEnumeration': Invalid enumeration value.");
    }

    const idx = @as(u32, @intFromFloat(num));
    const rev_val = JS_GetPropertyUint32(ctx, rev_map, idx);
    defer JS_FreeValue(ctx, rev_val);
    if (JS_ToBool(ctx, rev_val) <= 0) {
        return webidlThrowTypeError(ctx, "Failed to set the 'baseVal' property on 'SVGAnimatedEnumeration': Invalid enumeration value.");
    }

    const attr_name = JS_GetPropertyStr(ctx, this_val, "_attrName");
    defer JS_FreeValue(ctx, attr_name);
    const res = jsSetAttrVal(ctx, el, attr_name, rev_val);
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_svg_anim_enum_get_animVal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return JS_GetPropertyStr(ctx, this_val, "baseVal");
}

@c fn qjs_svg_feblend_get_mode(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const existing = JS_GetPropertyStr(ctx, this_val, "_feBlendMode");
    if (jsIsException(existing)) return existing;
    if (JS_ToBool(ctx, existing) > 0) return existing;
    JS_FreeValue(ctx, existing);

    const anim_enum_proto = unsafe { func_data[0] };
    const enum_map = unsafe { func_data[1] };
    const rev_map = unsafe { func_data[2] };

    const ae = JS_NewObject(ctx);
    if (jsIsException(ae)) return ae;
    * = JS_SetPrototype(ctx, ae, anim_enum_proto);
    * = JS_SetPropertyStr(ctx, ae, "_element", JS_DupValue(ctx, this_val));
    * = JS_SetPropertyStr(ctx, ae, "_attrName", jsNewString(ctx, "mode"));
    * = JS_SetPropertyStr(ctx, ae, "_enumMap", JS_DupValue(ctx, enum_map));
    * = JS_SetPropertyStr(ctx, ae, "_revMap", JS_DupValue(ctx, rev_map));
    * = JS_SetPropertyStr(ctx, ae, "_defaultVal", jsInt(1));
    * = JS_SetPropertyStr(ctx, this_val, "_feBlendMode", JS_DupValue(ctx, ae));
    return ae;
}

// ============================================================================
// 5. Shared SVG href getter
// ============================================================================

@c fn qjs_svg_get_href(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const existing = JS_GetPropertyStr(ctx, this_val, "_svgHref");
    if (jsIsException(existing)) return existing;
    if (JS_ToBool(ctx, existing) > 0) return existing;
    JS_FreeValue(ctx, existing);

    const anim_str_proto = unsafe { func_data[0] };
    const anim_str = JS_NewObject(ctx);
    if (jsIsException(anim_str)) return anim_str;
    * = JS_SetPrototype(ctx, anim_str, anim_str_proto);
    * = JS_SetPropertyStr(ctx, anim_str, "_element", JS_DupValue(ctx, this_val));
    * = JS_SetPropertyStr(ctx, anim_str, "_attrName", jsNewString(ctx, "href"));
    * = JS_SetPropertyStr(ctx, this_val, "_svgHref", JS_DupValue(ctx, anim_str));
    return anim_str;
}

// ============================================================================
// 6. Element.prototype.getTotalLength
// ============================================================================

fn isSvgGeometryLocal(s: []const u8): bool {
    return asciiLowerEq(s, "circle") ||
        asciiLowerEq(s, "ellipse") ||
        asciiLowerEq(s, "line") ||
        asciiLowerEq(s, "path") ||
        asciiLowerEq(s, "polygon") ||
        asciiLowerEq(s, "polyline") ||
        asciiLowerEq(s, "rect");
}

fn svgNumAttr(ctx: *JSContext, el: JSValue, attr: []const u8, fallback: f64): f64 {
    const raw = jsGetAttr(ctx, el, attr);
    defer JS_FreeValue(ctx, raw);
    if (jsIsException(raw) || jsIsNull(raw) || jsIsUndefined(raw)) return fallback;
    const parsed = jsParseFloatVal(ctx, raw);
    if (std.math.isNan(parsed) || std.math.isInf(parsed)) return fallback;
    return parsed;
}

fn isSepByte(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c' || c == '\x0b' || c == ',';
}

fn svgPolylineLength(ctx: *JSContext, el: JSValue, close: bool): f64 {
    const raw = jsGetAttr(ctx, el, "points");
    defer JS_FreeValue(ctx, raw);
    if (jsIsException(raw) || jsIsNull(raw) || jsIsUndefined(raw)) return 0.0;
    const s_val = jsToStringVal(ctx, raw);
    if (jsIsException(s_val)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return 0.0;
    }
    defer JS_FreeValue(ctx, s_val);
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, s_val, 0);
    if (sptr == null) return 0.0;
    defer JS_FreeCString(ctx, sptr);
    const s = std.mem.trim(u8, unsafe { sptr.?[0..slen] }, " \t\n\r\x0c\x0b");
    if (s.len == 0) return 0.0;

    let total: f64 = 0.0;
    let count: usize = 0;
    let first_x: f64 = 0.0;
    let first_y: f64 = 0.0;
    let prev_x: f64 = 0.0;
    let prev_y: f64 = 0.0;
    let has_x = false;
    let cur_x: f64 = 0.0;

    let i: usize = 0;
    while (i < s.len) {
        while (i < s.len && isSepByte(s[i])) : (i += 1) {}
        if (i >= s.len) break;
        const start = i;
        while (i < s.len && !isSepByte(s[i])) : (i += 1) {}
        const tok = s[start..i];
        const tok_js = jsNewString(ctx, tok);
        const val = jsParseFloatVal(ctx, tok_js);
        JS_FreeValue(ctx, tok_js);
        if (!has_x) {
            cur_x = val;
            has_x = true;
        } else {
            const cur_y = val;
            has_x = false;
            if (!std.math.isNan(cur_x) && !std.math.isInf(cur_x) && !std.math.isNan(cur_y) && !std.math.isInf(cur_y)) {
                if (count == 0) {
                    first_x = cur_x;
                    first_y = cur_y;
                } else {
                    const dx = cur_x - prev_x;
                    const dy = cur_y - prev_y;
                    total += std.math.sqrt(dx * dx + dy * dy);
                }
                prev_x = cur_x;
                prev_y = cur_y;
                count += 1;
            }
        }
    }
    if (close && count > 2) {
        const dx = first_x - prev_x;
        const dy = first_y - prev_y;
        total += std.math.sqrt(dx * dx + dy * dy);
    }
    return total;
}

@c fn qjs_svg_el_getTotalLength(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let ns_ok = false;
    if (JS_ToBool(ctx, this_val) > 0) {
        const ns_val = JS_GetPropertyStr(ctx, this_val, "namespaceURI");
        if (jsIsException(ns_val)) return ns_val;
        if (ns_val.tag == JS_TAG_STRING) {
            let nlen: usize = 0;
            const nptr = JS_ToCStringLen2(ctx, &nlen, ns_val, 0);
            if (nptr != null) {
                ns_ok = sliceEquals(unsafe { nptr.?[0..nlen] }, SVG_NS);
                JS_FreeCString(ctx, nptr);
            }
        }
        JS_FreeValue(ctx, ns_val);
    }

    let local_buf: [64]u8 = [0; 64];
    let local_len: usize = 0;
    if (JS_ToBool(ctx, this_val) > 0) {
        let tag_val = JS_GetPropertyStr(ctx, this_val, "localName");
        if (jsIsException(tag_val)) return tag_val;
        if (JS_ToBool(ctx, tag_val) <= 0) {
            JS_FreeValue(ctx, tag_val);
            tag_val = JS_GetPropertyStr(ctx, this_val, "tagName");
            if (jsIsException(tag_val)) return tag_val;
        }
        if (JS_ToBool(ctx, tag_val) > 0) {
            const ts = jsToStringVal(ctx, tag_val);
            if (!jsIsException(ts)) {
                let tlen: usize = 0;
                const tptr = JS_ToCStringLen2(ctx, &tlen, ts, 0);
                if (tptr != null) {
                    const n = @min(tlen, local_buf.len);
                    @memcpy(local_buf[0..n], unsafe { tptr.?[0..n] });
                    local_len = n;
                    JS_FreeCString(ctx, tptr);
                }
            }
            JS_FreeValue(ctx, ts);
        }
        JS_FreeValue(ctx, tag_val);
    }
    const local = local_buf[0..local_len];

    if (!ns_ok || !isSvgGeometryLocal(local)) {
        return webidlThrowTypeError(ctx, "getTotalLength is only defined on SVG geometry elements");
    }

    if (asciiLowerEq(local, "circle")) {
        const radius = svgNumAttr(ctx, this_val, "r", 0.0);
        return jsFloat(if (radius > 0.0) 2.0 * std.math.pi * radius else 0.0);
    }
    if (asciiLowerEq(local, "ellipse")) {
        const rx = svgNumAttr(ctx, this_val, "rx", 0.0);
        const ry = svgNumAttr(ctx, this_val, "ry", 0.0);
        if (rx <= 0.0 || ry <= 0.0) return jsInt(0);
        const h = ((rx - ry) * (rx - ry)) / ((rx + ry) * (rx + ry));
        return jsFloat(std.math.pi * (rx + ry) * (1.0 + (3.0 * h) / (10.0 + std.math.sqrt(4.0 - 3.0 * h))));
    }
    if (asciiLowerEq(local, "line")) {
        const dx = svgNumAttr(ctx, this_val, "x2", 0.0) - svgNumAttr(ctx, this_val, "x1", 0.0);
        const dy = svgNumAttr(ctx, this_val, "y2", 0.0) - svgNumAttr(ctx, this_val, "y1", 0.0);
        return jsFloat(std.math.sqrt(dx * dx + dy * dy));
    }
    if (asciiLowerEq(local, "rect")) {
        const w = svgNumAttr(ctx, this_val, "width", 0.0);
        const h = svgNumAttr(ctx, this_val, "height", 0.0);
        return jsFloat(if (w > 0.0 && h > 0.0) 2.0 * (w + h) else 0.0);
    }
    if (asciiLowerEq(local, "polyline")) {
        return jsFloat(svgPolylineLength(ctx, this_val, false));
    }
    if (asciiLowerEq(local, "polygon")) {
        return jsFloat(svgPolylineLength(ctx, this_val, true));
    }
    return jsInt(0);
}

// ============================================================================
// 7. Element.prototype.viewBox
// ============================================================================

fn parseViewBoxNums(ctx: *JSContext, el: JSValue): [4]f64 {
    let out: [4]f64 = [0.0, 0.0, 0.0, 0.0];
    const raw = jsGetAttr(ctx, el, "viewBox");
    defer JS_FreeValue(ctx, raw);
    if (jsIsException(raw) || jsIsNull(raw) || jsIsUndefined(raw)) return out;
    const s_val = jsToStringVal(ctx, raw);
    if (jsIsException(s_val)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return out;
    }
    defer JS_FreeValue(ctx, s_val);

    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, s_val, 0);
    if (sptr == null) return out;
    defer JS_FreeCString(ctx, sptr);
    const s = unsafe { sptr.?[0..slen] };

    let parsed: [4]f64 = [0.0, 0.0, 0.0, 0.0];
    let count: usize = 0;
    let i: usize = 0;
    while (i < s.len) {
        while (i < s.len && isSepByte(s[i])) : (i += 1) {}
        if (i >= s.len) break;
        const start = i;
        while (i < s.len && !isSepByte(s[i])) : (i += 1) {}
        if (count >= 4) return out;
        const tok_js = jsNewString(ctx, s[start..i]);
        let num: f64 = 0.0;
        const rc = JS_ToFloat64(ctx, &num, tok_js);
        JS_FreeValue(ctx, tok_js);
        if (rc < 0 || std.math.isNan(num) || std.math.isInf(num)) return out;
        parsed[count] = num;
        count += 1;
    }
    if (count == 4) return parsed;
    return out;
}

@c fn qjs_viewbox_rect_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const el = unsafe { func_data[0] };
    const nums = parseViewBoxNums(ctx, el);
    const idx = @as(usize, @intCast(magic));
    return jsFloat(nums[idx]);
}

@c fn qjs_viewbox_rect_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    const el = unsafe { func_data[0] };
    let nums = parseViewBoxNums(ctx, el);
    const v = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    let num: f64 = 0.0;
    if (JS_ToFloat64(ctx, &num, v) < 0) return jsException();
    if (std.math.isNan(num) || num == 0.0) num = 0.0;
    const idx = @as(usize, @intCast(magic));
    nums[idx] = num;

    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    defer JS_FreeValue(ctx, arr);
    let i: u32 = 0;
    while (i < 4) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, i, jsFloat(nums[i]));
    }
    const join_fn = JS_GetPropertyStr(ctx, arr, "join");
    defer JS_FreeValue(ctx, join_fn);
    const sep = jsNewString(ctx, " ");
    defer JS_FreeValue(ctx, sep);
    const joined = jsCall1(ctx, join_fn, arr, sep);
    if (jsIsException(joined)) return joined;
    defer JS_FreeValue(ctx, joined);
    const r = jsSetAttr(ctx, el, "viewBox", joined);
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

fn makeViewBoxRect(ctx: *JSContext, el: JSValue): JSValue {
    const rect = JS_NewObject(ctx);
    if (jsIsException(rect)) return rect;
    let data: [1]JSValue = [el];
    const flags = JS_PROP_C_W_E;
    defineDataGetterSetter(ctx, rect, "x", qjs_viewbox_rect_get, qjs_viewbox_rect_set, 0, &data, 1, flags);
    defineDataGetterSetter(ctx, rect, "y", qjs_viewbox_rect_get, qjs_viewbox_rect_set, 1, &data, 1, flags);
    defineDataGetterSetter(ctx, rect, "width", qjs_viewbox_rect_get, qjs_viewbox_rect_set, 2, &data, 1, flags);
    defineDataGetterSetter(ctx, rect, "height", qjs_viewbox_rect_get, qjs_viewbox_rect_set, 3, &data, 1, flags);
    return rect;
}

@c fn qjs_svg_el_get_viewBox(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    let tag_val = JS_GetPropertyStr(ctx, this_val, "localName");
    if (jsIsException(tag_val)) return tag_val;
    if (JS_ToBool(ctx, tag_val) <= 0) {
        JS_FreeValue(ctx, tag_val);
        tag_val = JS_GetPropertyStr(ctx, this_val, "tagName");
        if (jsIsException(tag_val)) return tag_val;
    }
    const tag_str = if (JS_ToBool(ctx, tag_val) > 0) jsToStringVal(ctx, tag_val) else jsNewString(ctx, "");
    JS_FreeValue(ctx, tag_val);
    if (jsIsException(tag_str)) return tag_str;
    defer JS_FreeValue(ctx, tag_str);

    let is_vb_tag = false;
    let tlen: usize = 0;
    const tptr = JS_ToCStringLen2(ctx, &tlen, tag_str, 0);
    if (tptr != null) {
        const ts = unsafe { tptr.?[0..tlen] };
        is_vb_tag = asciiLowerEq(ts, "svg") ||
            asciiLowerEq(ts, "symbol") ||
            asciiLowerEq(ts, "marker") ||
            asciiLowerEq(ts, "pattern") ||
            asciiLowerEq(ts, "view");
        JS_FreeCString(ctx, tptr);
    }
    if (!is_vb_tag) return jsUndefined();

    const out = JS_NewObject(ctx);
    if (jsIsException(out)) return out;
    * = JS_SetPropertyStr(ctx, out, "baseVal", makeViewBoxRect(ctx, this_val));
    * = JS_SetPropertyStr(ctx, out, "animVal", makeViewBoxRect(ctx, this_val));
    return out;
}

// ============================================================================
// 8. Registration Helpers
// ============================================================================

fn toCStrBuf(s: []const u8, buf: *[64]u8): [*:0]const u8 {
    const n = @min(s.len, buf.len - 1);
    @memcpy(buf[0..n], s[0..n]);
    buf[n] = 0;
    return unsafe { @ptrCast(&buf[0]) };
}

fn copyOwnPropertyIfMissing(
    ctx: *JSContext,
    object_ctor: JSValue,
    get_desc: JSValue,
    def_prop: JSValue,
    src_proto: JSValue,
    dst_proto: JSValue,
    prop_name: []const u8,
) {
    if (!isObjectOrFunction(ctx, src_proto) || !isObjectOrFunction(ctx, dst_proto)) return;
    const key = jsNewString(ctx, prop_name);
    defer JS_FreeValue(ctx, key);
    const existing = jsCall2(ctx, get_desc, object_ctor, dst_proto, key);
    if (jsIsException(existing)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return;
    }
    const has_existing = !jsIsUndefined(existing);
    JS_FreeValue(ctx, existing);
    if (has_existing) return;

    const desc = jsCall2(ctx, get_desc, object_ctor, src_proto, key);
    if (jsIsException(desc)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return;
    }
    defer JS_FreeValue(ctx, desc);
    if (!jsIsUndefined(desc)) {
        const r = jsCall3(ctx, def_prop, object_ctor, dst_proto, key, desc);
        JS_FreeValue(ctx, r);
    }
}

fn registerSvgClassesImpl(ctx: *JSContext, global_obj: JSValue) {
    const el_ctor = JS_GetPropertyStr(ctx, global_obj, "Element");
    defer JS_FreeValue(ctx, el_ctor);
    const el_proto = if (isObjectOrFunction(ctx, el_ctor)) JS_GetPropertyStr(ctx, el_ctor, "prototype") else JS_NewObject(ctx);
    defer JS_FreeValue(ctx, el_proto);

    const html_el_ctor = JS_GetPropertyStr(ctx, global_obj, "HTMLElement");
    defer JS_FreeValue(ctx, html_el_ctor);
    const html_el_proto = if (isObjectOrFunction(ctx, html_el_ctor)) JS_GetPropertyStr(ctx, html_el_ctor, "prototype") else JS_NewObject(ctx);
    defer JS_FreeValue(ctx, html_el_proto);

    const obj_ctor = JS_GetPropertyStr(ctx, global_obj, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    const get_desc_fn = JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor");
    defer JS_FreeValue(ctx, get_desc_fn);
    const def_prop_fn = JS_GetPropertyStr(ctx, obj_ctor, "defineProperty");
    defer JS_FreeValue(ctx, def_prop_fn);

    // 1. SVGAnimatedString
    const anim_str_proto = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, anim_str_proto);
    webidlDefineGetterSetter(ctx, anim_str_proto, "baseVal", qjs_svg_anim_str_get_baseVal, qjs_svg_anim_str_set_baseVal);
    webidlDefineGetterSetter(ctx, anim_str_proto, "animVal", qjs_svg_anim_str_get_animVal, null);
    webidlDefineMethod(ctx, anim_str_proto, "toString", qjs_svg_anim_str_toString, 0);
    const anim_str_ctor = unsafe { JS_NewCFunction2(ctx, qjs_svg_illegal_ctor, "SVGAnimatedString", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, anim_str_ctor, anim_str_proto);
    registerGlobalCtor(ctx, global_obj, "SVGAnimatedString", anim_str_ctor);

    // 2. SVGElement
    const svg_el_proto = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, svg_el_proto);
    if (isObjectOrFunction(ctx, el_proto)) {
        * = JS_SetPrototype(ctx, svg_el_proto, el_proto);
    }
    webidlDefineMethod(ctx, svg_el_proto, "getComputedTextLength", qjs_svg_el_getComputedTextLength, 0);
    let anim_str_data: [1]JSValue = [anim_str_proto];
    defineDataGetterSetter(ctx, svg_el_proto, "className", qjs_svg_el_get_className, qjs_svg_el_set_className, 0, &anim_str_data, 1, JS_PROP_C_W_E);
    webidlDefineGetterSetter(ctx, svg_el_proto, "ownerSVGElement", qjs_svg_el_get_ownerSVGElement, null);
    if (JS_IsFunction(ctx, get_desc_fn) && JS_IsFunction(ctx, def_prop_fn)) {
        copyOwnPropertyIfMissing(ctx, obj_ctor, get_desc_fn, def_prop_fn, html_el_proto, svg_el_proto, "dataset");
        copyOwnPropertyIfMissing(ctx, obj_ctor, get_desc_fn, def_prop_fn, el_proto, html_el_proto, "dataset");
        copyOwnPropertyIfMissing(ctx, obj_ctor, get_desc_fn, def_prop_fn, el_proto, svg_el_proto, "dataset");
    }
    const svg_el_ctor = unsafe { JS_NewCFunction2(ctx, qjs_svg_noop_ctor, "SVGElement", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, svg_el_ctor, svg_el_proto);
    registerGlobalCtor(ctx, global_obj, "SVGElement", JS_DupValue(ctx, svg_el_ctor));
    defer JS_FreeValue(ctx, svg_el_ctor);

    // 3. SVGNumber / SVGAnimated* / SVG*List
    const anim_names: [10][]const u8 = [
        "SVGNumber",
        "SVGAnimatedLength",
        "SVGAnimatedNumber",
        "SVGAnimatedBoolean",
        "SVGAnimatedInteger",
        "SVGAnimatedRect",
        "SVGAnimatedTransformList",
        "SVGStringList",
        "SVGTransformList",
        "SVGLength",
    ];
    let ai: usize = 0;
    while (ai < 10) : (ai += 1) {
        let name_buf: [64]u8 = [0; 64];
        const cname = toCStrBuf(anim_names[ai], &name_buf);
        const existing = unsafe { JS_GetPropertyStr(ctx, global_obj, cname) };
        const has_existing = JS_ToBool(ctx, existing) > 0;
        JS_FreeValue(ctx, existing);
        if (!has_existing) {
            const p = JS_NewObject(ctx);
            webidlDefineToStringTag(ctx, p, anim_names[ai]);
            const c = unsafe { JS_NewCFunction2(ctx, qjs_svg_noop_ctor, cname, 0, JS_CFUNC_constructor, 0) };
            * = JS_SetConstructor(ctx, c, p);
            JS_FreeValue(ctx, p);
            registerGlobalCtor(ctx, global_obj, cname, c);
        }
    }

    // 4. SVGAnimatedEnumeration
    const anim_enum_proto = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, anim_enum_proto);
    webidlDefineToStringTag(ctx, anim_enum_proto, "SVGAnimatedEnumeration");
    webidlDefineGetterSetter(ctx, anim_enum_proto, "baseVal", qjs_svg_anim_enum_get_baseVal, qjs_svg_anim_enum_set_baseVal);
    webidlDefineGetterSetter(ctx, anim_enum_proto, "animVal", qjs_svg_anim_enum_get_animVal, null);
    const anim_enum_ctor = unsafe { JS_NewCFunction2(ctx, qjs_svg_illegal_ctor, "SVGAnimatedEnumeration", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, anim_enum_ctor, anim_enum_proto);
    registerGlobalCtor(ctx, global_obj, "SVGAnimatedEnumeration", anim_enum_ctor);

    // 5. SVGUnitTypes
    const unit_proto = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, unit_proto);
    const unit_ctor = unsafe { JS_NewCFunction2(ctx, qjs_svg_noop_ctor, "SVGUnitTypes", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetPropertyStr(ctx, unit_ctor, "SVG_UNIT_TYPE_UNKNOWN", jsInt(0));
    * = JS_SetPropertyStr(ctx, unit_ctor, "SVG_UNIT_TYPE_USERSPACEONUSE", jsInt(1));
    * = JS_SetPropertyStr(ctx, unit_ctor, "SVG_UNIT_TYPE_OBJECTBOUNDINGBOX", jsInt(2));
    * = JS_SetConstructor(ctx, unit_ctor, unit_proto);
    registerGlobalCtor(ctx, global_obj, "SVGUnitTypes", unit_ctor);

    // 6. SVG_DIRECT_SUBS inheritance
    const direct_subs: [37][]const u8 = [
        "SVGGraphicsElement", "SVGGradientElement", "SVGStopElement", "SVGClipPathElement",
        "SVGMaskElement", "SVGMarkerElement", "SVGPatternElement", "SVGViewElement",
        "SVGTitleElement", "SVGDescElement", "SVGMetadataElement", "SVGFilterElement",
        "SVGFEBlendElement", "SVGFEColorMatrixElement", "SVGFEComponentTransferElement",
        "SVGFECompositeElement", "SVGFEConvolveMatrixElement", "SVGFEDiffuseLightingElement",
        "SVGFEDisplacementMapElement", "SVGFEDistantLightElement", "SVGFEDropShadowElement",
        "SVGFEFloodElement", "SVGFEFuncAElement", "SVGFEFuncBElement", "SVGFEFuncGElement",
        "SVGFEFuncRElement", "SVGFEGaussianBlurElement", "SVGFEImageElement", "SVGFEMergeElement",
        "SVGFEMergeNodeElement", "SVGFEMorphologyElement", "SVGFEOffsetElement",
        "SVGFEPointLightElement", "SVGFESpecularLightingElement", "SVGFESpotLightElement",
        "SVGFETileElement", "SVGFETurbulenceElement",
    ];
    let si: usize = 0;
    while (si < 37) : (si += 1) {
        let sub_buf: [64]u8 = [0; 64];
        const cname = toCStrBuf(direct_subs[si], &sub_buf);
        const sub_fn = unsafe { JS_GetPropertyStr(ctx, global_obj, cname) };
        if (JS_IsFunction(ctx, sub_fn)) {
            const sub_proto = JS_GetPropertyStr(ctx, sub_fn, "prototype");
            if (isObjectOrFunction(ctx, sub_proto)) {
                * = JS_SetPrototype(ctx, sub_proto, svg_el_proto);
            }
            JS_FreeValue(ctx, sub_proto);
            * = JS_SetPrototype(ctx, sub_fn, svg_el_ctor);
        }
        JS_FreeValue(ctx, sub_fn);
    }

    // 7. SVGFEBlendElement.prototype.mode
    const feblend_ctor = JS_GetPropertyStr(ctx, global_obj, "SVGFEBlendElement");
    defer JS_FreeValue(ctx, feblend_ctor);
    if (isObjectOrFunction(ctx, feblend_ctor)) {
        const feblend_proto = JS_GetPropertyStr(ctx, feblend_ctor, "prototype");
        defer JS_FreeValue(ctx, feblend_proto);
        if (isObjectOrFunction(ctx, feblend_proto)) {
            const str_to_num = JS_NewObject(ctx);
            defer JS_FreeValue(ctx, str_to_num);
            const num_to_str = JS_NewArray(ctx);
            defer JS_FreeValue(ctx, num_to_str);
            const modes: [17][]const u8 = [
                "", "normal", "multiply", "screen", "darken", "lighten",
                "overlay", "color-dodge", "color-burn", "hard-light",
                "soft-light", "difference", "exclusion", "hue",
                "saturation", "color", "luminosity",
            ];
            * = JS_SetPropertyUint32(ctx, num_to_str, 0, jsNewString(ctx, ""));
            let mi: u32 = 1;
            while (mi < 17) : (mi += 1) {
                let mbuf: [64]u8 = [0; 64];
                const cmode = toCStrBuf(modes[mi], &mbuf);
                unsafe { * = JS_SetPropertyStr(ctx, str_to_num, cmode, jsInt(@as(i32, @intCast(mi)))); }
                * = JS_SetPropertyUint32(ctx, num_to_str, mi, jsNewString(ctx, modes[mi]));
            }
            let mode_data: [3]JSValue = [anim_enum_proto, str_to_num, num_to_str];
            defineDataGetter(ctx, feblend_proto, "mode", qjs_svg_feblend_get_mode, 0, &mode_data, 3, JS_PROP_C_W_E);
        }
    }

    // 8. MathMLElement
    const mathml_proto = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, mathml_proto);
    if (isObjectOrFunction(ctx, el_proto)) {
        * = JS_SetPrototype(ctx, mathml_proto, el_proto);
    }
    webidlDefineToStringTag(ctx, mathml_proto, "MathMLElement");
    if (JS_IsFunction(ctx, get_desc_fn) && JS_IsFunction(ctx, def_prop_fn)) {
        const mprops: [7][]const u8 = ["style", "dataset", "tabIndex", "focus", "blur", "nonce", "autofocus"];
        let pi: usize = 0;
        while (pi < 7) : (pi += 1) {
            const p = mprops[pi];
            // Check via copyOwnPropertyIfMissing (tries HTMLElement.prototype first, then Element.prototype)
            copyOwnPropertyIfMissing(ctx, obj_ctor, get_desc_fn, def_prop_fn, html_el_proto, mathml_proto, p);
            copyOwnPropertyIfMissing(ctx, obj_ctor, get_desc_fn, def_prop_fn, el_proto, mathml_proto, p);
        }
    }
    const mathml_ctor = unsafe { JS_NewCFunction2(ctx, qjs_svg_illegal_ctor, "MathMLElement", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, mathml_ctor, mathml_proto);
    registerGlobalCtor(ctx, global_obj, "MathMLElement", mathml_ctor);

    // 9. SVG href descriptors
    const href_classes: [7][]const u8 = [
        "SVGUseElement", "SVGAElement", "SVGImageElement",
        "SVGLinearGradientElement", "SVGRadialGradientElement",
        "SVGPatternElement", "SVGTextPathElement",
    ];
    let hi: usize = 0;
    while (hi < 7) : (hi += 1) {
        let hbuf: [64]u8 = [0; 64];
        const cname = toCStrBuf(href_classes[hi], &hbuf);
        const cls_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, cname) };
        if (isObjectOrFunction(ctx, cls_ctor)) {
            const cls_proto = JS_GetPropertyStr(ctx, cls_ctor, "prototype");
            if (isObjectOrFunction(ctx, cls_proto)) {
                defineDataGetter(ctx, cls_proto, "href", qjs_svg_get_href, 0, &anim_str_data, 1, JS_PROP_C_W_E);
            }
            JS_FreeValue(ctx, cls_proto);
        }
        JS_FreeValue(ctx, cls_ctor);
    }

    // 10. Element.prototype.getTotalLength & Element.prototype.viewBox
    if (isObjectOrFunction(ctx, el_proto)) {
        webidlDefineMethod(ctx, el_proto, "getTotalLength", qjs_svg_el_getTotalLength, 0);
        const vb_atom = JS_NewAtom(ctx, "viewBox");
        defer JS_FreeAtom(ctx, vb_atom);
        const vb_get = JS_NewCFunction2(ctx, qjs_svg_el_get_viewBox, "viewBox", 0, JS_CFUNC_generic, 0);
        * = JS_DefinePropertyGetSet(ctx, el_proto, vb_atom, vb_get, jsUndefined(), JS_PROP_CONFIGURABLE);
    }
}

@c fn qjs_register_svg_classes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    * = rt;
    registerSvgClassesImpl(ctx, g);
    return jsBool(true);
}

pub fn registerSvgClasses(ctx: *JSContext, global: JSValue) {
    webidlDefineMethod(ctx, global, "__capsurf_register_svg_classes", qjs_register_svg_classes, 0);
}
