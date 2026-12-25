// src/js/impl/window_css_typed_om_impl.cp
// Native CP implementation for window.js section:
// - Full CSS Typed OM + DOMMatrix (DOMQuad, makeStylePropertyMap, CSS.<unit>,
//   getTypedComputedStyle, Element.prototype.attributeStyleMap & computedStyleMap,
//   CSSStyleDeclaration & getComputedStyle global bindings)

import { OwnedBytes } from "cap:col";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetRuntime,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_ValueToAtom,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToFloat64,
    JS_FreeValue,
    JS_DupValue,
    JS_GetException,
    JS_IsFunction,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    jsFloat,
    jsBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    jsToBool,
} from "../qjs_engine.cp";

import {
    webidlRegisterDescriptor,
    webidlDefineMethod,
    webidlDefineToStringTag,
    webidlThrowTypeError,
} from "../webidl_runtime.cp";

@c {
    "quickjs.h",
    fn JS_NewObjectProtoClass(ctx: *JSContext, proto: JSValue, class_id: u32): JSValue;
}

pub let g_domquad_class_id: u32 = 0;

// ============================================================================
// Common Helpers
// ============================================================================

fn wctClearExc(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn wctIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT && !jsIsNull(v);
}

fn wctSameObj(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

fn wctToSlice(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): OwnedBytes {
    let out = OwnedBytes.init(alloc);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return out;
    defer JS_FreeCString(ctx, ptr);
    if (len > 0) unsafe { out.appendSlice(ptr.?[0..len]) catch {}; }
    return out;
}

fn wctToLowerDup(alloc: std.mem.Allocator, s: []const u8): OwnedBytes {
    let out = OwnedBytes.init(alloc);
    out.reserve(s.len) catch return out;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        out.appendByte(if (ch >= 'A' && ch <= 'Z') ch + 32 else ch) catch return out;
    }
    return out;
}

fn wctTrim(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0b\x0c");
}

fn wctStartsWithCaseInsensitive(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.ascii.eqlIgnoreCase(s[0..prefix.len], prefix);
}

fn wctContainsCaseInsensitive(s: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (s.len < needle.len) return false;
    const limit = s.len - needle.len;
    let i: usize = 0;
    while (i <= limit) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(s[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn wctIsSizingCalcSizeProp(p: []const u8): bool {
    return std.mem.eql(u8, p, "width") ||
        std.mem.eql(u8, p, "height") ||
        std.mem.eql(u8, p, "min-width") ||
        std.mem.eql(u8, p, "min-height") ||
        std.mem.eql(u8, p, "max-width") ||
        std.mem.eql(u8, p, "max-height") ||
        std.mem.eql(u8, p, "inline-size") ||
        std.mem.eql(u8, p, "block-size") ||
        std.mem.eql(u8, p, "min-inline-size") ||
        std.mem.eql(u8, p, "min-block-size") ||
        std.mem.eql(u8, p, "max-inline-size") ||
        std.mem.eql(u8, p, "max-block-size");
}

fn wctNewCStringVal(ctx: *JSContext, s: []const u8): JSValue {
    return jsNewString(ctx, s);
}

fn wctNumberToJsString(ctx: *JSContext, num: f64): JSValue {
    const fv = jsFloat(num);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, fv, 0);
    if (ptr == null) return jsNewString(ctx, "0");
    defer JS_FreeCString(ctx, ptr);
    return jsNewString(ctx, unsafe { ptr.?[0..len] });
}

fn wctMarkNative(ctx: *JSContext, global: JSValue, func: JSValue, name_str: []const u8) {
    let mark_fn = unsafe { JS_GetPropertyStr(ctx, global, "markNative") };
    if (!JS_IsFunction(ctx, mark_fn)) {
        JS_FreeValue(ctx, mark_fn);
        mark_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_markNative") };
    }
    if (JS_IsFunction(ctx, mark_fn)) {
        const nv = jsNewString(ctx, name_str);
        const args: [2]JSValue = [ func, nv ];
        const res = unsafe { JS_Call(ctx, mark_fn, jsUndefined(), 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, nv);
    }
    JS_FreeValue(ctx, mark_fn);
}

fn wctSetGlobalAll(ctx: *JSContext, global: JSValue, name: [*:0]const u8, val: JSValue) {
    unsafe { * = JS_SetPropertyStr(ctx, global, name, JS_DupValue(ctx, val)); }
    const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    if (wctIsObj(win) && !wctSameObj(win, global)) {
        unsafe { * = JS_SetPropertyStr(ctx, win, name, JS_DupValue(ctx, val)); }
    }
    JS_FreeValue(ctx, win);
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (wctIsObj(gt) && !wctSameObj(gt, global)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, name, JS_DupValue(ctx, val)); }
    }
    JS_FreeValue(ctx, gt);
}

fn wctGetGlobalProp(ctx: *JSContext, global: JSValue, name: [*:0]const u8): JSValue {
    let v = unsafe { JS_GetPropertyStr(ctx, global, name) };
    if (!jsIsUndefined(v)) return v;
    JS_FreeValue(ctx, v);
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (wctIsObj(gt)) {
        v = unsafe { JS_GetPropertyStr(ctx, gt, name) };
        JS_FreeValue(ctx, gt);
        return v;
    }
    JS_FreeValue(ctx, gt);
    return jsUndefined();
}

fn wctCallGlobalFn1(ctx: *JSContext, global: JSValue, name: [*:0]const u8, arg0: JSValue): JSValue {
    const fn_val = wctGetGlobalProp(ctx, global, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const args: [1]JSValue = [ arg0 ];
    return unsafe { JS_Call(ctx, fn_val, jsUndefined(), 1, @ptrCast(&args[0])) };
}

fn wctCallGlobalFn2(ctx: *JSContext, global: JSValue, name: [*:0]const u8, arg0: JSValue, arg1: JSValue): JSValue {
    const fn_val = wctGetGlobalProp(ctx, global, name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const args: [2]JSValue = [ arg0, arg1 ];
    return unsafe { JS_Call(ctx, fn_val, jsUndefined(), 2, @ptrCast(&args[0])) };
}

fn wctJsMin4(a: f64, b: f64, c: f64, d: f64): f64 {
    if (std.math.isNan(a) || std.math.isNan(b) || std.math.isNan(c) || std.math.isNan(d)) {
        return std.math.nan(f64);
    }
    let m = a;
    if (b < m || (b == 0.0 && m == 0.0 && std.math.signbit(b))) m = b;
    if (c < m || (c == 0.0 && m == 0.0 && std.math.signbit(c))) m = c;
    if (d < m || (d == 0.0 && m == 0.0 && std.math.signbit(d))) m = d;
    return m;
}

fn wctJsMax4(a: f64, b: f64, c: f64, d: f64): f64 {
    if (std.math.isNan(a) || std.math.isNan(b) || std.math.isNan(c) || std.math.isNan(d)) {
        return std.math.nan(f64);
    }
    let m = a;
    if (b > m || (b == 0.0 && m == 0.0 && !std.math.signbit(b))) m = b;
    if (c > m || (c == 0.0 && m == 0.0 && !std.math.signbit(c))) m = c;
    if (d > m || (d == 0.0 && m == 0.0 && !std.math.signbit(d))) m = d;
    return m;
}

// ============================================================================
// 1. DOMQuad
// ============================================================================

@c fn qjs_domquad_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    * = val;
}

fn wctDomPointFromPoint(ctx: *JSContext, global: JSValue, arg: JSValue): JSValue {
    const dp_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMPoint") };
    defer JS_FreeValue(ctx, dp_ctor);
    if (!wctIsObj(dp_ctor)) return webidlThrowTypeError(ctx, "DOMPoint is not defined");
    const from_pt = unsafe { JS_GetPropertyStr(ctx, dp_ctor, "fromPoint") };
    defer JS_FreeValue(ctx, from_pt);
    if (!JS_IsFunction(ctx, from_pt)) return webidlThrowTypeError(ctx, "DOMPoint.fromPoint is not a function");
    const args: [1]JSValue = [ arg ];
    return unsafe { JS_Call(ctx, from_pt, dp_ctor, 1, @ptrCast(&args[0])) };
}

@c fn qjs_domquad_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'DOMQuad': Please use the 'new' operator.");
    }
    let i: i32 = 0;
    while (i < 4) : (i += 1) {
        if (i < argc) {
            const pt = unsafe { argv[@as(usize, @intCast(i))] };
            if (!jsIsUndefined(pt)) {
                if (pt.tag != JS_TAG_OBJECT || jsIsNull(pt) || JS_IsFunction(ctx, pt)) {
                    return webidlThrowTypeError(ctx, "Failed to construct 'DOMQuad': parameter is not of type 'DOMPointInit'.");
                }
            }
        }
    }

    let proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    let obj = jsUndefined();
    if (wctIsObj(proto)) {
        obj = JS_NewObjectProtoClass(ctx, proto, g_domquad_class_id);
    } else {
        obj = JS_NewObjectClass(ctx, g_domquad_class_id);
    }
    JS_FreeValue(ctx, proto);
    if (jsIsException(obj)) return obj;

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    const field_names: [4][]const u8 = [ "p1", "p2", "p3", "p4" ];
    i = 0;
    while (i < 4) : (i += 1) {
        let pt_arg = jsUndefined();
        let need_free_arg = false;
        if (i < argc && !jsIsUndefined(unsafe { argv[@as(usize, @intCast(i))] })) {
            pt_arg = unsafe { argv[@as(usize, @intCast(i))] };
        } else {
            pt_arg = JS_NewObject(ctx);
            need_free_arg = true;
        }
        const dp = wctDomPointFromPoint(ctx, g, pt_arg);
        if (need_free_arg) JS_FreeValue(ctx, pt_arg);
        if (jsIsException(dp)) {
            JS_FreeValue(ctx, obj);
            return dp;
        }
        unsafe { * = JS_SetPropertyStr(ctx, obj, @ptrCast(field_names[@as(usize, @intCast(i))].ptr), dp); }
    }
    return obj;
}

@c fn qjs_domquad_from_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    const drro = unsafe { JS_GetPropertyStr(ctx, g, "DOMRectReadOnly") };
    defer JS_FreeValue(ctx, drro);
    const from_rect = unsafe { JS_GetPropertyStr(ctx, drro, "fromRect") };
    defer JS_FreeValue(ctx, from_rect);
    if (!JS_IsFunction(ctx, from_rect)) return webidlThrowTypeError(ctx, "DOMRectReadOnly.fromRect is not a function");

    let rect_arg = jsUndefined();
    let free_rect_arg = false;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        rect_arg = unsafe { argv[0] };
    } else {
        rect_arg = JS_NewObject(ctx);
        free_rect_arg = true;
    }
    const r = unsafe { JS_Call(ctx, from_rect, drro, 1, @ptrCast(&rect_arg)) };
    if (free_rect_arg) JS_FreeValue(ctx, rect_arg);
    if (jsIsException(r)) return r;
    defer JS_FreeValue(ctx, r);

    let rx: f64 = 0.0;
    let ry: f64 = 0.0;
    let rw: f64 = 0.0;
    let rh: f64 = 0.0;
    const vx = unsafe { JS_GetPropertyStr(ctx, r, "x") };
    const vy = unsafe { JS_GetPropertyStr(ctx, r, "y") };
    const vw = unsafe { JS_GetPropertyStr(ctx, r, "width") };
    const vh = unsafe { JS_GetPropertyStr(ctx, r, "height") };
    * = JS_ToFloat64(ctx, &rx, vx);
    * = JS_ToFloat64(ctx, &ry, vy);
    * = JS_ToFloat64(ctx, &rw, vw);
    * = JS_ToFloat64(ctx, &rh, vh);
    JS_FreeValue(ctx, vx);
    JS_FreeValue(ctx, vy);
    JS_FreeValue(ctx, vw);
    JS_FreeValue(ctx, vh);

    const p1 = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, p1, "x", jsFloat(rx)); }
    unsafe { * = JS_SetPropertyStr(ctx, p1, "y", jsFloat(ry)); }

    const p2 = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, p2, "x", jsFloat(rx + rw)); }
    unsafe { * = JS_SetPropertyStr(ctx, p2, "y", jsFloat(ry)); }

    const p3 = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, p3, "x", jsFloat(rx + rw)); }
    unsafe { * = JS_SetPropertyStr(ctx, p3, "y", jsFloat(ry + rh)); }

    const p4 = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, p4, "x", jsFloat(rx)); }
    unsafe { * = JS_SetPropertyStr(ctx, p4, "y", jsFloat(ry + rh)); }

    let ctor = this_val;
    let free_ctor = false;
    if (!JS_IsFunction(ctx, ctor)) {
        ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMQuad") };
        free_ctor = true;
    }
    const qargs: [4]JSValue = [ p1, p2, p3, p4 ];
    const res = unsafe { JS_CallConstructor(ctx, ctor, 4, @ptrCast(&qargs[0])) };
    JS_FreeValue(ctx, p1);
    JS_FreeValue(ctx, p2);
    JS_FreeValue(ctx, p3);
    JS_FreeValue(ctx, p4);
    if (free_ctor) JS_FreeValue(ctx, ctor);
    return res;
}

@c fn qjs_domquad_from_quad(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let other = jsUndefined();
    let free_other = false;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        other = unsafe { argv[0] };
    } else {
        other = JS_NewObject(ctx);
        free_other = true;
    }
    defer if (free_other) JS_FreeValue(ctx, other);

    const p1 = unsafe { JS_GetPropertyStr(ctx, other, "p1") };
    if (jsIsException(p1)) return p1;
    const p2 = unsafe { JS_GetPropertyStr(ctx, other, "p2") };
    if (jsIsException(p2)) { JS_FreeValue(ctx, p1); return p2; }
    const p3 = unsafe { JS_GetPropertyStr(ctx, other, "p3") };
    if (jsIsException(p3)) { JS_FreeValue(ctx, p1); JS_FreeValue(ctx, p2); return p3; }
    const p4 = unsafe { JS_GetPropertyStr(ctx, other, "p4") };
    if (jsIsException(p4)) { JS_FreeValue(ctx, p1); JS_FreeValue(ctx, p2); JS_FreeValue(ctx, p3); return p4; }

    let ctor = this_val;
    let free_ctor = false;
    if (!JS_IsFunction(ctx, ctor)) {
        const g = JS_GetGlobalObject(ctx);
        ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMQuad") };
        JS_FreeValue(ctx, g);
        free_ctor = true;
    }
    const qargs: [4]JSValue = [ p1, p2, p3, p4 ];
    const res = unsafe { JS_CallConstructor(ctx, ctor, 4, @ptrCast(&qargs[0])) };
    JS_FreeValue(ctx, p1);
    JS_FreeValue(ctx, p2);
    JS_FreeValue(ctx, p3);
    JS_FreeValue(ctx, p4);
    if (free_ctor) JS_FreeValue(ctx, ctor);
    return res;
}

@c fn qjs_domquad_get_bounds(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const names: [4][]const u8 = [ "p1", "p2", "p3", "p4" ];
    let xs: [4]f64 = [ 0.0, 0.0, 0.0, 0.0 ];
    let ys: [4]f64 = [ 0.0, 0.0, 0.0, 0.0 ];
    let i: usize = 0;
    while (i < 4) : (i += 1) {
        const p = unsafe { JS_GetPropertyStr(ctx, this_val, @ptrCast(names[i].ptr)) };
        if (jsIsException(p)) return p;
        const vx = unsafe { JS_GetPropertyStr(ctx, p, "x") };
        if (jsIsException(vx)) { JS_FreeValue(ctx, p); return vx; }
        const vy = unsafe { JS_GetPropertyStr(ctx, p, "y") };
        if (jsIsException(vy)) { JS_FreeValue(ctx, vx); JS_FreeValue(ctx, p); return vy; }
        * = JS_ToFloat64(ctx, &xs[i], vx);
        * = JS_ToFloat64(ctx, &ys[i], vy);
        JS_FreeValue(ctx, vx);
        JS_FreeValue(ctx, vy);
        JS_FreeValue(ctx, p);
    }

    const min_x = wctJsMin4(xs[0], xs[1], xs[2], xs[3]);
    const max_x = wctJsMax4(xs[0], xs[1], xs[2], xs[3]);
    const min_y = wctJsMin4(ys[0], ys[1], ys[2], ys[3]);
    const max_y = wctJsMax4(ys[0], ys[1], ys[2], ys[3]);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const rect_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMRect") };
    defer JS_FreeValue(ctx, rect_ctor);
    const rargs: [4]JSValue = [ jsFloat(min_x), jsFloat(min_y), jsFloat(max_x - min_x), jsFloat(max_y - min_y) ];
    return unsafe { JS_CallConstructor(ctx, rect_ctor, 4, @ptrCast(&rargs[0])) };
}

@c fn qjs_domquad_to_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const out = JS_NewObject(ctx);
    if (jsIsException(out)) return out;
    const names: [4][]const u8 = [ "p1", "p2", "p3", "p4" ];
    let i: usize = 0;
    while (i < 4) : (i += 1) {
        const p = unsafe { JS_GetPropertyStr(ctx, this_val, @ptrCast(names[i].ptr)) };
        if (jsIsException(p)) { JS_FreeValue(ctx, out); return p; }
        const to_json = unsafe { JS_GetPropertyStr(ctx, p, "toJSON") };
        if (jsIsException(to_json)) { JS_FreeValue(ctx, p); JS_FreeValue(ctx, out); return to_json; }
        let d_a: [1]JSValue = [jsUndefined()];
        const json_val = unsafe { JS_Call(ctx, to_json, p, 0, @ptrCast(&d_a[0])) };
        JS_FreeValue(ctx, to_json);
        JS_FreeValue(ctx, p);
        if (jsIsException(json_val)) { JS_FreeValue(ctx, out); return json_val; }
        unsafe { * = JS_SetPropertyStr(ctx, out, @ptrCast(names[i].ptr), json_val); }
    }
    return out;
}

// ============================================================================
// 2. StylePropertyMap / ComputedStyleMap Helpers
// ============================================================================

@c fn qjs_wct_attr_style_getter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const el = unsafe { func_data[0] };
    return unsafe { JS_GetPropertyStr(ctx, el, "style") };
}

@c fn qjs_wct_decl_style_getter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    return JS_DupValue(ctx, unsafe { func_data[0] });
}

fn wctMakeStylePropertyMap(ctx: *JSContext, global: JSValue, decl: JSValue): JSValue {
    const spm_ctor = unsafe { JS_GetPropertyStr(ctx, global, "StylePropertyMap") };
    defer JS_FreeValue(ctx, spm_ctor);
    const data: [1]JSValue = [ decl ];
    const getter_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_wct_decl_style_getter, "getStyle", 0, 0, 1, @ptrCast(&data[0])) };
    defer JS_FreeValue(ctx, getter_fn);
    const args: [1]JSValue = [ getter_fn ];
    return unsafe { JS_CallConstructor(ctx, spm_ctor, 1, @ptrCast(&args[0])) };
}

@c fn qjs_wct_make_style_property_map(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const decl = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return wctMakeStylePropertyMap(ctx, g, decl);
}

fn wctMakeAttributeStyleMap(ctx: *JSContext, global: JSValue, el: JSValue): JSValue {
    const spm_ctor = unsafe { JS_GetPropertyStr(ctx, global, "StylePropertyMap") };
    defer JS_FreeValue(ctx, spm_ctor);
    const data: [1]JSValue = [ el ];
    const getter_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_wct_attr_style_getter, "getStyle", 0, 0, 1, @ptrCast(&data[0])) };
    defer JS_FreeValue(ctx, getter_fn);
    const args: [1]JSValue = [ getter_fn ];
    return unsafe { JS_CallConstructor(ctx, spm_ctor, 1, @ptrCast(&args[0])) };
}

@c fn qjs_wct_empty_get_prop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return jsNewString(ctx, "");
}

@c fn qjs_wct_empty_iter_next(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const res = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, res, "value", jsUndefined()); }
    unsafe { * = JS_SetPropertyStr(ctx, res, "done", jsBool(true)); }
    return res;
}

@c fn qjs_wct_empty_iter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const it = JS_NewObject(ctx);
    const next_fn = unsafe { JS_NewCFunction2(ctx, qjs_wct_empty_iter_next, "next", 0, JS_CFUNC_generic, 0) };
    unsafe { * = JS_SetPropertyStr(ctx, it, "next", next_fn); }
    return it;
}

fn wctMakeEmptyStyleObj(ctx: *JSContext): JSValue {
    const obj = JS_NewObject(ctx);
    const gp_fn = unsafe { JS_NewCFunction2(ctx, qjs_wct_empty_get_prop, "getPropertyValue", 1, JS_CFUNC_generic, 0) };
    unsafe { * = JS_SetPropertyStr(ctx, obj, "getPropertyValue", gp_fn); }

    const g = JS_GetGlobalObject(ctx);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    if (!jsIsUndefined(sym_iter)) {
        const it_fn = unsafe { JS_NewCFunction2(ctx, qjs_wct_empty_iter, "[Symbol.iterator]", 0, JS_CFUNC_generic, 0) };
        const atom = JS_ValueToAtom(ctx, sym_iter);
        * = JS_DefinePropertyValue(ctx, obj, atom, it_fn, JS_PROP_C_W_E);
        JS_FreeAtom(ctx, atom);
    }
    JS_FreeValue(ctx, sym_iter);
    JS_FreeValue(ctx, sym_ctor);
    JS_FreeValue(ctx, g);
    return obj;
}

@c fn qjs_wct_comp_style_getter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const el = unsafe { func_data[0] };
    const gcs_fn = unsafe { func_data[1] };
    if (wctIsObj(el)) {
        const is_conn = unsafe { JS_GetPropertyStr(ctx, el, "isConnected") };
        const connected = jsToBool(ctx, is_conn);
        JS_FreeValue(ctx, is_conn);
        if (connected && JS_IsFunction(ctx, gcs_fn)) {
            const args: [1]JSValue = [ el ];
            return unsafe { JS_Call(ctx, gcs_fn, jsUndefined(), 1, @ptrCast(&args[0])) };
        }
    }
    return wctMakeEmptyStyleObj(ctx);
}

@c fn qjs_wct_comp_map_get_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const el = unsafe { func_data[0] };
    const gcs_fn = unsafe { func_data[1] };
    const orig_get_all = unsafe { func_data[2] };
    const map_obj = unsafe { func_data[3] };

    const alloc = std.heap.c_allocator;
    const prop_arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s_ob = wctToSlice(ctx, alloc, prop_arg);
    const s = s_ob.asSlice();

    const is_custom = std.mem.startsWith(u8, s, "--");
    const prop_ob = if (is_custom) (OwnedBytes.fromSlice(alloc, s) catch OwnedBytes.init(alloc)) else wctToLowerDup(alloc, s);
    const prop_slice = prop_ob.asSlice();

    if (is_custom && wctIsObj(el)) {
        const is_conn = unsafe { JS_GetPropertyStr(ctx, el, "isConnected") };
        const connected = jsToBool(ctx, is_conn);
        JS_FreeValue(ctx, is_conn);
        if (connected) {
            const g = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, g);

            const sync_fn = wctGetGlobalProp(ctx, g, "__capsurf_syncAtProperties");
            if (JS_IsFunction(ctx, sync_fn)) {
                const owner_doc = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
                const sargs: [1]JSValue = [ owner_doc ];
                const sres = unsafe { JS_Call(ctx, sync_fn, jsUndefined(), 1, @ptrCast(&sargs[0])) };
                JS_FreeValue(ctx, sres);
                JS_FreeValue(ctx, owner_doc);
            }
            JS_FreeValue(ctx, sync_fn);

            const prop_js = wctNewCStringVal(ctx, prop_slice);
            let reg = jsUndefined();

            const reg_map = wctGetGlobalProp(ctx, g, "__capsurf_registeredProperties");
            if (wctIsObj(reg_map)) {
                const get_fn = unsafe { JS_GetPropertyStr(ctx, reg_map, "get") };
                if (JS_IsFunction(ctx, get_fn)) {
                    const gargs: [1]JSValue = [ prop_js ];
                    reg = unsafe { JS_Call(ctx, get_fn, reg_map, 1, @ptrCast(&gargs[0])) };
                }
                JS_FreeValue(ctx, get_fn);
            }
            JS_FreeValue(ctx, reg_map);

            if (!jsToBool(ctx, reg)) {
                JS_FreeValue(ctx, reg);
                reg = jsUndefined();
                const at_map = wctGetGlobalProp(ctx, g, "__capsurf_atProperties");
                if (wctIsObj(at_map)) {
                    const get_fn = unsafe { JS_GetPropertyStr(ctx, at_map, "get") };
                    if (JS_IsFunction(ctx, get_fn)) {
                        const gargs: [1]JSValue = [ prop_js ];
                        reg = unsafe { JS_Call(ctx, get_fn, at_map, 1, @ptrCast(&gargs[0])) };
                    }
                    JS_FreeValue(ctx, get_fn);
                }
                JS_FreeValue(ctx, at_map);
            }

            let is_typed_syntax = false;
            if (wctIsObj(reg)) {
                const syn_val = unsafe { JS_GetPropertyStr(ctx, reg, "syntax") };
                if (jsToBool(ctx, syn_val)) {
                    const syn_ob = wctToSlice(ctx, alloc, syn_val);
                    const syn_trim = wctTrim(syn_ob.asSlice());
                    if (!std.mem.eql(u8, syn_trim, "*")) {
                        is_typed_syntax = true;
                    }
                }
                JS_FreeValue(ctx, syn_val);
            }
            JS_FreeValue(ctx, reg);

            if (is_typed_syntax && JS_IsFunction(ctx, gcs_fn)) {
                const cargs: [1]JSValue = [ el ];
                const cs = unsafe { JS_Call(ctx, gcs_fn, jsUndefined(), 1, @ptrCast(&cargs[0])) };
                if (!jsIsException(cs) && wctIsObj(cs)) {
                    const gp_fn = unsafe { JS_GetPropertyStr(ctx, cs, "getPropertyValue") };
                    if (JS_IsFunction(ctx, gp_fn)) {
                        const pvals: [1]JSValue = [ prop_js ];
                        const raw_v = unsafe { JS_Call(ctx, gp_fn, cs, 1, @ptrCast(&pvals[0])) };
                        if (!jsIsException(raw_v)) {
                            const raw_ob = wctToSlice(ctx, alloc, raw_v);
                            const raw_trim = wctTrim(raw_ob.asSlice());
                            if (raw_trim.len > 0) {
                                const raw_js = wctNewCStringVal(ctx, raw_trim);
                                const sv_ctor = unsafe { JS_GetPropertyStr(ctx, g, "CSSStyleValue") };
                                const parse_fn = unsafe { JS_GetPropertyStr(ctx, sv_ctor, "parse") };
                                let parsed_item = jsUndefined();
                                if (JS_IsFunction(ctx, parse_fn)) {
                                    const pargs: [2]JSValue = [ prop_js, raw_js ];
                                    parsed_item = unsafe { JS_Call(ctx, parse_fn, sv_ctor, 2, @ptrCast(&pargs[0])) };
                                    if (jsIsException(parsed_item)) {
                                        wctClearExc(ctx);
                                        parsed_item = jsUndefined();
                                    }
                                }
                                JS_FreeValue(ctx, parse_fn);
                                JS_FreeValue(ctx, sv_ctor);

                                if (jsIsUndefined(parsed_item)) {
                                    const uv_ctor = unsafe { JS_GetPropertyStr(ctx, g, "CSSUnparsedValue") };
                                    const arr_in = JS_NewArray(ctx);
                                    * = JS_SetPropertyUint32(ctx, arr_in, 0, JS_DupValue(ctx, raw_js));
                                    const uargs: [1]JSValue = [ arr_in ];
                                    parsed_item = unsafe { JS_CallConstructor(ctx, uv_ctor, 1, @ptrCast(&uargs[0])) };
                                    JS_FreeValue(ctx, arr_in);
                                    JS_FreeValue(ctx, uv_ctor);
                                }
                                JS_FreeValue(ctx, raw_js);
                                JS_FreeValue(ctx, raw_v);
                                JS_FreeValue(ctx, gp_fn);
                                JS_FreeValue(ctx, cs);
                                JS_FreeValue(ctx, prop_js);

                                if (jsIsException(parsed_item)) return parsed_item;
                                const out_arr = JS_NewArray(ctx);
                                * = JS_SetPropertyUint32(ctx, out_arr, 0, parsed_item);
                                return out_arr;
                            }
                        }
                        JS_FreeValue(ctx, raw_v);
                    }
                    JS_FreeValue(ctx, gp_fn);
                }
                JS_FreeValue(ctx, cs);
            }
            JS_FreeValue(ctx, prop_js);
        }
    }

    const prop_out = wctNewCStringVal(ctx, prop_slice);
    defer JS_FreeValue(ctx, prop_out);
    const oargs: [1]JSValue = [ prop_out ];
    return unsafe { JS_Call(ctx, orig_get_all, map_obj, 1, @ptrCast(&oargs[0])) };
}

fn wctMakeComputedStyleMap(ctx: *JSContext, global: JSValue, el: JSValue, gcs_fn: JSValue, specified: JSValue): JSValue {
    const spmro_ctor = unsafe { JS_GetPropertyStr(ctx, global, "StylePropertyMapReadOnly") };
    defer JS_FreeValue(ctx, spmro_ctor);
    const gdata: [2]JSValue = [ el, gcs_fn ];
    const getter_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_wct_comp_style_getter, "getStyle", 0, 0, 2, @ptrCast(&gdata[0])) };
    defer JS_FreeValue(ctx, getter_fn);
    const cargs: [1]JSValue = [ getter_fn ];
    const map = unsafe { JS_CallConstructor(ctx, spmro_ctor, 1, @ptrCast(&cargs[0])) };
    if (jsIsException(map) || !jsToBool(ctx, specified)) return map;

    const orig_get_all = unsafe { JS_GetPropertyStr(ctx, map, "getAll") };
    defer JS_FreeValue(ctx, orig_get_all);
    const mdata: [4]JSValue = [ el, gcs_fn, orig_get_all, map ];
    const new_get_all = unsafe { JS_NewCFunctionData2(ctx, qjs_wct_comp_map_get_all, "getAll", 1, 0, 4, @ptrCast(&mdata[0])) };
    unsafe { * = JS_SetPropertyStr(ctx, map, "getAll", new_get_all); }
    return map;
}

// ============================================================================
// 3. CSS.<unit>(value) Factory Functions
// ============================================================================

@c fn qjs_wct_css_unit_factory(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const uv_ctor = unsafe { JS_GetPropertyStr(ctx, g, "CSSUnitValue") };
    defer JS_FreeValue(ctx, uv_ctor);
    const val_arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const unit_arg = unsafe { func_data[0] };
    const args: [2]JSValue = [ val_arg, unit_arg ];
    return unsafe { JS_CallConstructor(ctx, uv_ctor, 2, @ptrCast(&args[0])) };
}

fn wctInstallCssUnitFactories(ctx: *JSContext, global: JSValue) {
    let css_obj = unsafe { JS_GetPropertyStr(ctx, global, "CSS") };
    if (!wctIsObj(css_obj)) {
        JS_FreeValue(ctx, css_obj);
        css_obj = wctGetGlobalProp(ctx, global, "CSS");
    }
    if (!wctIsObj(css_obj)) {
        JS_FreeValue(ctx, css_obj);
        return;
    }
    defer JS_FreeValue(ctx, css_obj);

    const fn_names: [63][]const u8 = [
        "number", "percent",
        "em", "ex", "ch", "cap", "ic", "rem", "rcap", "rch", "rex", "ric", "lh", "rlh",
        "vw", "vh", "vi", "vb", "vmin", "vmax",
        "svw", "svh", "svi", "svb", "svmin", "svmax",
        "lvw", "lvh", "lvi", "lvb", "lvmin", "lvmax",
        "dvw", "dvh", "dvi", "dvb", "dvmin", "dvmax",
        "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax",
        "cm", "mm", "Q", "in", "pt", "pc", "px",
        "deg", "grad", "rad", "turn",
        "s", "ms", "Hz", "kHz",
        "dpi", "dpcm", "dppx", "fr"
    ];
    const unit_names: [63][]const u8 = [
        "number", "percent",
        "em", "ex", "ch", "cap", "ic", "rem", "rcap", "rch", "rex", "ric", "lh", "rlh",
        "vw", "vh", "vi", "vb", "vmin", "vmax",
        "svw", "svh", "svi", "svb", "svmin", "svmax",
        "lvw", "lvh", "lvi", "lvb", "lvmin", "lvmax",
        "dvw", "dvh", "dvi", "dvb", "dvmin", "dvmax",
        "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax",
        "cm", "mm", "q", "in", "pt", "pc", "px",
        "deg", "grad", "rad", "turn",
        "s", "ms", "hz", "khz",
        "dpi", "dpcm", "dppx", "fr"
    ];

    let i: usize = 0;
    while (i < 63) : (i += 1) {
        const unit_val = jsNewString(ctx, unit_names[i]);
        const data: [1]JSValue = [ unit_val ];
        const f = unsafe { JS_NewCFunctionData2(ctx, qjs_wct_css_unit_factory, @ptrCast(fn_names[i].ptr), 1, 0, 1, @ptrCast(&data[0])) };
        JS_FreeValue(ctx, unit_val);
        unsafe { * = JS_SetPropertyStr(ctx, css_obj, @ptrCast(fn_names[i].ptr), f); }
    }
}

// ============================================================================
// 4. getTypedComputedStyle(el)
// ============================================================================

fn isTypedPctAutoProp(p: []const u8): bool {
    const props: [47][]const u8 = [
        "width", "height", "min-width", "min-height", "max-width", "max-height",
        "block-size", "inline-size", "min-block-size", "min-inline-size", "max-block-size", "max-inline-size",
        "top", "right", "bottom", "left",
        "inset-block-start", "inset-block-end", "inset-inline-start", "inset-inline-end",
        "margin-top", "margin-right", "margin-bottom", "margin-left",
        "margin-block-start", "margin-block-end", "margin-inline-start", "margin-inline-end",
        "padding-top", "padding-right", "padding-bottom", "padding-left",
        "padding-block-start", "padding-block-end", "padding-inline-start", "padding-inline-end",
        "flex-basis", "row-gap", "column-gap", "background-size", "text-indent",
        "border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius",
        "cx", "cy"
    ];
    for (item of props) {
        if (std.mem.eql(u8, p, item)) return true;
    }
    const props2: [7][]const u8 = [
        "x", "y", "r", "rx", "ry", "shape-margin",
        "grid-auto-columns"
    ];
    for (item of props2) {
        if (std.mem.eql(u8, p, item)) return true;
    }
    return std.mem.eql(u8, p, "grid-auto-rows") ||
        std.mem.eql(u8, p, "grid-template-columns") ||
        std.mem.eql(u8, p, "grid-template-rows");
}

fn isTypedNonNegProp(p: []const u8): bool {
    const props: [32][]const u8 = [
        "width", "height", "min-width", "min-height", "max-width", "max-height",
        "block-size", "inline-size", "min-block-size", "min-inline-size", "max-block-size", "max-inline-size",
        "padding-top", "padding-right", "padding-bottom", "padding-left",
        "padding-block-start", "padding-block-end", "padding-inline-start", "padding-inline-end",
        "flex-basis", "row-gap", "column-gap", "background-size",
        "border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius",
        "r", "rx", "ry", "shape-margin"
    ];
    for (item of props) {
        if (std.mem.eql(u8, p, item)) return true;
    }
    return std.mem.eql(u8, p, "grid-auto-columns") ||
        std.mem.eql(u8, p, "grid-auto-rows") ||
        std.mem.eql(u8, p, "grid-template-columns") ||
        std.mem.eql(u8, p, "grid-template-rows");
}

fn isAutoIfMissingProp(p: []const u8): bool {
    return std.mem.eql(u8, p, "width") ||
        std.mem.eql(u8, p, "height") ||
        std.mem.eql(u8, p, "min-width") ||
        std.mem.eql(u8, p, "min-height") ||
        std.mem.eql(u8, p, "block-size") ||
        std.mem.eql(u8, p, "inline-size") ||
        std.mem.eql(u8, p, "min-block-size") ||
        std.mem.eql(u8, p, "min-inline-size");
}

fn isTypedColorKeywordProp(p: []const u8): bool {
    const props: [17][]const u8 = [
        "color",
        "background-color",
        "border-top-color",
        "border-right-color",
        "border-bottom-color",
        "border-left-color",
        "border-block-start-color",
        "border-block-end-color",
        "border-inline-start-color",
        "border-inline-end-color",
        "caret-color",
        "column-rule-color",
        "outline-color",
        "text-decoration-color",
        "text-emphasis-color",
        "accent-color",
        "stop-color"
    ];
    for (item of props) {
        if (std.mem.eql(u8, p, item)) return true;
    }
    return false;
}

fn isSimplePercentNumber(s: []const u8): f64? {
    if (s.len < 2 || s[s.len - 1] != '%') return null;
    const num_str = s[0 .. s.len - 1];
    const v = std.fmt.parseFloat(f64, num_str) catch return null;
    if (!std.math.isFinite(v)) return null;
    // Ensure valid CSS number syntax: optional +/-, digits/dot, optional exponent
    let i: usize = 0;
    if (num_str[0] == '+' || num_str[0] == '-') i += 1;
    if (i >= num_str.len) return null;
    let has_digit = false;
    while (i < num_str.len && num_str[i] >= '0' && num_str[i] <= '9') : (i += 1) has_digit = true;
    if (i < num_str.len && num_str[i] == '.') {
        i += 1;
        while (i < num_str.len && num_str[i] >= '0' && num_str[i] <= '9') : (i += 1) has_digit = true;
    }
    if (!has_digit) return null;
    if (i < num_str.len && (num_str[i] == 'e' || num_str[i] == 'E')) {
        i += 1;
        if (i < num_str.len && (num_str[i] == '+' || num_str[i] == '-')) i += 1;
        if (i >= num_str.len) return null;
        while (i < num_str.len) : (i += 1) {
            if (num_str[i] < '0' || num_str[i] > '9') return null;
        }
    }
    if (i != num_str.len) return null;
    return v;
}

fn wctHasAbsoluteUnitInCalc(s: []const u8): bool {
    const units: [15][]const u8 = [
        "px", "em", "rem", "vw", "vh", "vmin", "vmax",
        "ch", "ex", "cm", "mm", "in", "pt", "pc", "q"
    ];
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] >= '0' && s[i] <= '9') {
            const rest = s[i + 1 ..];
            for (u of units) {
                if (wctStartsWithCaseInsensitive(rest, u)) {
                    const after = i + 1 + u.len;
                    if (after >= s.len) return true;
                    const ch = s[after];
                    const is_word = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
                    if (!is_word) return true;
                }
            }
        }
    }
    return false;
}

fn wctParseFloatPrefix(s: []const u8): f64? {
    const t = wctTrim(s);
    if (t.len == 0) return null;
    let i: usize = 0;
    if (t[i] == '+' || t[i] == '-') i += 1;
    let has_digit = false;
    while (i < t.len && t[i] >= '0' && t[i] <= '9') : (i += 1) has_digit = true;
    if (i < t.len && t[i] == '.') {
        i += 1;
        while (i < t.len && t[i] >= '0' && t[i] <= '9') : (i += 1) has_digit = true;
    }
    if (!has_digit) return null;
    if (i < t.len && (t[i] == 'e' || t[i] == 'E')) {
        const exp_start = i;
        i += 1;
        if (i < t.len && (t[i] == '+' || t[i] == '-')) i += 1;
        let exp_digits = false;
        while (i < t.len && t[i] >= '0' && t[i] <= '9') : (i += 1) exp_digits = true;
        if (!exp_digits) i = exp_start;
    }
    const v = std.fmt.parseFloat(f64, t[0..i]) catch return null;
    if (std.math.isNan(v)) return null;
    return v;
}

fn wctParseTypedCalcToUnit(ctx: *JSContext, global: JSValue, prop_js: JSValue, raw_js: JSValue, target_unit: []const u8): f64? {
    const sv_ctor = unsafe { JS_GetPropertyStr(ctx, global, "CSSStyleValue") };
    defer JS_FreeValue(ctx, sv_ctor);
    const parse_fn = unsafe { JS_GetPropertyStr(ctx, sv_ctor, "parse") };
    defer JS_FreeValue(ctx, parse_fn);
    if (!JS_IsFunction(ctx, parse_fn)) return null;

    const pargs: [2]JSValue = [ prop_js, raw_js ];
    const parsed = unsafe { JS_Call(ctx, parse_fn, sv_ctor, 2, @ptrCast(&pargs[0])) };
    if (jsIsException(parsed)) {
        wctClearExc(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, parsed);
    if (!wctIsObj(parsed)) return null;

    const to_fn = unsafe { JS_GetPropertyStr(ctx, parsed, "to") };
    defer JS_FreeValue(ctx, to_fn);
    if (!JS_IsFunction(ctx, to_fn)) return null;

    const unit_js = jsNewString(ctx, target_unit);
    defer JS_FreeValue(ctx, unit_js);
    const targs: [1]JSValue = [ unit_js ];
    const conv = unsafe { JS_Call(ctx, to_fn, parsed, 1, @ptrCast(&targs[0])) };
    if (jsIsException(conv)) {
        wctClearExc(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, conv);
    if (!wctIsObj(conv)) return null;

    const val_prop = unsafe { JS_GetPropertyStr(ctx, conv, "value") };
    defer JS_FreeValue(ctx, val_prop);
    let num: f64 = 0.0;
    if (JS_ToFloat64(ctx, &num, val_prop) != 0) return null;
    if (!std.math.isFinite(num)) return null;
    return num;
}

fn wctEnsureRawMap(ctx: *JSContext, global: JSValue, el: JSValue, holder: JSValue): JSValue {
    let raw_map = unsafe { JS_GetPropertyStr(ctx, holder, "rawMap") };
    if (!jsIsNull(raw_map) && !jsIsUndefined(raw_map)) {
        return raw_map;
    }
    JS_FreeValue(ctx, raw_map);

    const empty_str = jsNewString(ctx, "");
    defer JS_FreeValue(ctx, empty_str);
    raw_map = wctCallGlobalFn2(ctx, global, "collectRawComputedMap", el, empty_str);
    if (jsIsException(raw_map)) {
        wctClearExc(ctx);
        raw_map = jsUndefined();
    }
    if (jsIsUndefined(raw_map)) {
        raw_map = wctCallGlobalFn2(ctx, global, "__capsurf_win_collectRawComputedMap", el, empty_str);
        if (jsIsException(raw_map)) {
            wctClearExc(ctx);
            raw_map = jsUndefined();
        }
    }
    if (jsIsUndefined(raw_map)) {
        raw_map = wctCallGlobalFn2(ctx, global, "__capsurf_win_collectRawComputedMapReadonly", el, empty_str);
        if (jsIsException(raw_map)) {
            wctClearExc(ctx);
            raw_map = jsUndefined();
        }
    }
    unsafe { * = JS_SetPropertyStr(ctx, holder, "rawMap", JS_DupValue(ctx, raw_map)); }
    return raw_map;
}

fn wctFormatNumWithSuffix(ctx: *JSContext, num: f64, suffix: []const u8): JSValue {
    const num_js = wctNumberToJsString(ctx, num);
    defer JS_FreeValue(ctx, num_js);
    if (suffix.len == 0) return JS_DupValue(ctx, num_js);
    const alloc = std.heap.c_allocator;
    const ns_ob = wctToSlice(ctx, alloc, num_js);
    const ns = ns_ob.asSlice();
    let out = OwnedBytes.init(alloc);
    out.appendSlice(ns) catch return jsNewString(ctx, "0%");
    out.appendSlice(suffix) catch return jsNewString(ctx, "0%");
    return jsNewString(ctx, out.asSlice());
}

fn wctStripBgSizeSingleAuto(s: []const u8): []const u8 {
    if (s.len <= 5) return s;
    const tail = s[s.len - 5 ..];
    if (!std.ascii.eqlIgnoreCase(tail, " auto")) return s;
    const first = wctTrim(s[0 .. s.len - 5]);
    if (first.len == 0) return s;
    let depth: i32 = 0;
    for (c of first) {
        if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            if (depth == 0) return s;
            depth -= 1;
        } else if (depth == 0 && (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',')) {
            return s;
        }
    }
    if (depth != 0) return s;
    return first;
}

fn wctResolveSimpleLenPx(s: []const u8, font_size_px: f64): f64? {
    const t = wctTrim(s);
    if (t.len < 3) return null;
    const num = wctParseFloatPrefix(t) ?? return null;
    let i: usize = 0;
    if (i < t.len && (t[i] == '+' || t[i] == '-')) i += 1;
    let saw_digit = false;
    while (i < t.len && t[i] >= '0' && t[i] <= '9') : (i += 1) {
        saw_digit = true;
    }
    if (i < t.len && t[i] == '.') {
        i += 1;
        while (i < t.len && t[i] >= '0' && t[i] <= '9') : (i += 1) {
            saw_digit = true;
        }
    }
    if (!saw_digit) return null;
    if (i < t.len && (t[i] == 'e' || t[i] == 'E')) {
        let j = i + 1;
        if (j < t.len && (t[j] == '+' || t[j] == '-')) j += 1;
        let saw_exp = false;
        while (j < t.len && t[j] >= '0' && t[j] <= '9') : (j += 1) {
            saw_exp = true;
        }
        if (saw_exp) i = j;
    }
    const unit = t[i..];
    if (unit.len == 0) return null;
    if (std.ascii.eqlIgnoreCase(unit, "px")) return num;
    if (std.ascii.eqlIgnoreCase(unit, "em") || std.ascii.eqlIgnoreCase(unit, "rem")) return num * font_size_px;
    if (std.ascii.eqlIgnoreCase(unit, "in")) return num * 96.0;
    if (std.ascii.eqlIgnoreCase(unit, "cm")) return num * (96.0 / 2.54);
    if (std.ascii.eqlIgnoreCase(unit, "mm")) return num * (96.0 / 25.4);
    if (std.ascii.eqlIgnoreCase(unit, "q")) return num * (96.0 / 101.6);
    if (std.ascii.eqlIgnoreCase(unit, "pt")) return num * (96.0 / 72.0);
    if (std.ascii.eqlIgnoreCase(unit, "pc")) return num * 16.0;
    return null;
}

fn wctGetFontSizePx(ctx: *JSContext, alloc: std.mem.Allocator, cs: JSValue): f64 {
    const cs_gp = unsafe { JS_GetPropertyStr(ctx, cs, "getPropertyValue") };
    defer JS_FreeValue(ctx, cs_gp);
    if (!JS_IsFunction(ctx, cs_gp)) return 16.0;
    const fs_key = jsNewString(ctx, "font-size");
    defer JS_FreeValue(ctx, fs_key);
    const args: [1]JSValue = [ fs_key ];
    const fs_val = unsafe { JS_Call(ctx, cs_gp, cs, 1, @ptrCast(&args[0])) };
    defer JS_FreeValue(ctx, fs_val);
    if (jsIsException(fs_val) || jsIsUndefined(fs_val) || jsIsNull(fs_val)) return 16.0;
    const fs_ob = wctToSlice(ctx, alloc, fs_val);
    if (n := wctParseFloatPrefix(wctTrim(fs_ob.asSlice()))) {
        if (n > 0.0 && std.math.isFinite(n)) return n;
    }
    return 16.0;
}

fn wctFormatCalcSizePx(alloc: std.mem.Allocator, val: f64): OwnedBytes {
    let v = val;
    if (v == 0.0) v = 0.0;
    let out = OwnedBytes.init(alloc);
    const rounded = @round(v);
    if (@abs(v - rounded) < 1.0e-6 && @abs(rounded) < 1.0e15) {
        out.appendFmt("{d:.0}px", .{ rounded }) catch {
            out.appendSlice("0px") catch {};
        };
        return out;
    }
    let raw_ob = OwnedBytes.init(alloc);
    raw_ob.appendFmt("{d:.6}", .{ v }) catch {
        out.appendSlice("0px") catch {};
        return out;
    };
    const raw = raw_ob.asSlice();
    let end = raw.len;
    if (std.mem.indexOfScalar(u8, raw, '.') != null) {
        while (end > 0 && raw[end - 1] == '0') : (end -= 1) {}
        if (end > 0 && raw[end - 1] == '.') end -= 1;
    }
    out.appendSlice(raw[0..end]) catch {};
    out.appendSlice("px") catch {};
    return out;
}

fn wctHasTopLevelAddSub(s: []const u8): bool {
    let pd: i32 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '(') pd += 1
        else if (c == ')' && pd > 0) pd -= 1
        else if (pd == 0 && (c == '+' || c == '-')) {
            if (i > 0 && i + 1 < s.len && s[i - 1] == ' ' && s[i + 1] == ' ') return true;
        }
    }
    return false;
}

fn wctEvalSimpleMinMaxPx(s: []const u8, font_size_px: f64): f64? {
    const t = wctTrim(s);
    let is_min = false;
    let open_len: usize = 0;
    if (wctStartsWithCaseInsensitive(t, "min(") && t.len >= 6 && t[t.len - 1] == ')') {
        is_min = true;
        open_len = 4;
    } else if (wctStartsWithCaseInsensitive(t, "max(") && t.len >= 6 && t[t.len - 1] == ')') {
        is_min = false;
        open_len = 4;
    } else {
        return null;
    }
    const inner = wctTrim(t[open_len .. t.len - 1]);
    if (inner.len == 0) return null;
    let pd: i32 = 0;
    let start: usize = 0;
    let best: f64? = null;
    let i: usize = 0;
    while (i <= inner.len) : (i += 1) {
        const at_end = i == inner.len;
        if (!at_end) {
            if (inner[i] == '(') pd += 1
            else if (inner[i] == ')' && pd > 0) pd -= 1;
        }
        if (at_end || (inner[i] == ',' && pd == 0)) {
            const part = wctTrim(inner[start..i]);
            if (part.len == 0) return null;
            const px = wctResolveSimpleLenPx(part, font_size_px) ?? wctEvalSimpleMinMaxPx(part, font_size_px) ?? return null;
            if (cur := best) {
                if (is_min) {
                    if (px < cur) best = px;
                } else {
                    if (px > cur) best = px;
                }
            } else {
                best = px;
            }
            start = i + 1;
        }
    }
    return best;
}

fn wctIsFracTimesSize(s: []const u8): bool {
    const mul_idx = std.mem.indexOf(u8, s, " * ") ?? return false;
    const lhs = wctTrim(s[0..mul_idx]);
    const rhs = wctTrim(s[(mul_idx + 3)..]);
    if (!std.mem.eql(u8, rhs, "size")) return false;
    if (lhs.len == 0 || std.mem.indexOfScalar(u8, lhs, '.') == null) return false;
    const n = wctParseFloatPrefix(lhs) ?? return false;
    return std.math.isFinite(n) && @abs(n - @round(n)) > 1.0e-9;
}

fn wctNormalizeCalcSizeForTypedOm(alloc: std.mem.Allocator, raw: []const u8, font_size_px: f64): OwnedBytes {
    const s = wctTrim(raw);
    if (!wctStartsWithCaseInsensitive(s, "calc-size(") || s.len < 12 || s[s.len - 1] != ')') {
        return OwnedBytes.fromSlice(alloc, s) catch OwnedBytes.init(alloc);
    }
    const inner = wctTrim(s[10 .. s.len - 1]);
    let pd: i32 = 0;
    let comma_idx: usize? = null;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        if (inner[i] == '(') pd += 1
        else if (inner[i] == ')' && pd > 0) pd -= 1
        else if (inner[i] == ',' && pd == 0) {
            comma_idx = i;
            break;
        }
    }
    const ci = comma_idx ?? return OwnedBytes.fromSlice(alloc, s) catch OwnedBytes.init(alloc);
    const raw_basis = wctTrim(inner[0..ci]);
    const raw_expr = wctTrim(inner[(ci + 1)..]);

    let norm_basis: OwnedBytes = OwnedBytes.init(alloc);
    if (wctStartsWithCaseInsensitive(raw_basis, "calc-size(")) {
        norm_basis = wctNormalizeCalcSizeForTypedOm(alloc, raw_basis, font_size_px);
    } else if (px := wctResolveSimpleLenPx(raw_basis, font_size_px)) {
        norm_basis = wctFormatCalcSizePx(alloc, px);
    } else {
        norm_basis = wctToLowerDup(alloc, raw_basis);
    }

    let norm_expr: OwnedBytes = OwnedBytes.init(alloc);
    if (px := wctResolveSimpleLenPx(raw_expr, font_size_px)) {
        norm_expr = wctFormatCalcSizePx(alloc, px);
    } else if (mm := wctEvalSimpleMinMaxPx(raw_expr, font_size_px)) {
        norm_expr = wctFormatCalcSizePx(alloc, mm);
    } else if (raw_expr.len >= 3 && raw_expr[0] != '(' && !wctHasTopLevelAddSub(raw_expr) && wctIsFracTimesSize(raw_expr)) {
        norm_expr.appendFmt("({s})", .{ raw_expr }) catch {
            norm_expr.appendSlice(raw_expr) catch {};
        };
    } else {
        norm_expr.appendSlice(raw_expr) catch {};
    }

    let res = OwnedBytes.init(alloc);
    res.appendFmt("calc-size({s}, {s})", .{ norm_basis.asSlice(), norm_expr.asSlice() }) catch {
        res.appendSlice(s) catch {};
    };
    return res;
}

@c fn qjs_wct_typed_cs_get_prop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const el = unsafe { func_data[0] };
    const cs = unsafe { func_data[1] };
    const holder = unsafe { func_data[2] };

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const alloc = std.heap.c_allocator;

    const prop_arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const p_raw_ob = if (jsIsUndefined(prop_arg) || jsIsNull(prop_arg)) OwnedBytes.init(alloc) else wctToSlice(ctx, alloc, prop_arg);
    const p_ob = wctToLowerDup(alloc, p_raw_ob.asSlice());
    const p = p_ob.asSlice();

    const p_js = jsNewString(ctx, p);
    defer JS_FreeValue(ctx, p_js);

    if (std.mem.eql(u8, p, "transform")) {
        const raw_map = wctEnsureRawMap(ctx, g, el, holder);
        defer JS_FreeValue(ctx, raw_map);
        if (wctIsObj(raw_map)) {
            const get_fn = unsafe { JS_GetPropertyStr(ctx, raw_map, "get") };
            defer JS_FreeValue(ctx, get_fn);
            if (JS_IsFunction(ctx, get_fn)) {
                const gargs: [1]JSValue = [ p_js ];
                const raw_val_js = unsafe { JS_Call(ctx, get_fn, raw_map, 1, @ptrCast(&gargs[0])) };
                defer JS_FreeValue(ctx, raw_val_js);
                if (!jsIsUndefined(raw_val_js) && !jsIsNull(raw_val_js)) {
                    const raw_ob = wctToSlice(ctx, alloc, raw_val_js);
                    const raw_trim = wctTrim(raw_ob.asSlice());
                    if (raw_trim.len > 0 && std.mem.indexOf(u8, raw_trim, "var(") == null) {
                        return jsNewString(ctx, raw_trim);
                    }
                }
            }
        }
    }

    if (isTypedPctAutoProp(p)) {
        const raw_map = wctEnsureRawMap(ctx, g, el, holder);
        defer JS_FreeValue(ctx, raw_map);
        if (wctIsObj(raw_map)) {
            const has_fn = unsafe { JS_GetPropertyStr(ctx, raw_map, "has") };
            let has_prop = false;
            if (JS_IsFunction(ctx, has_fn)) {
                const hargs: [1]JSValue = [ p_js ];
                const hres = unsafe { JS_Call(ctx, has_fn, raw_map, 1, @ptrCast(&hargs[0])) };
                has_prop = jsToBool(ctx, hres);
                JS_FreeValue(ctx, hres);
            }
            JS_FreeValue(ctx, has_fn);

            if (has_prop) {
                const get_fn = unsafe { JS_GetPropertyStr(ctx, raw_map, "get") };
                let raw_val_js = jsUndefined();
                if (JS_IsFunction(ctx, get_fn)) {
                    const gargs: [1]JSValue = [ p_js ];
                    raw_val_js = unsafe { JS_Call(ctx, get_fn, raw_map, 1, @ptrCast(&gargs[0])) };
                }
                JS_FreeValue(ctx, get_fn);
                defer JS_FreeValue(ctx, raw_val_js);

                const raw_ob = if (jsIsUndefined(raw_val_js) || jsIsNull(raw_val_js)) OwnedBytes.init(alloc) else wctToSlice(ctx, alloc, raw_val_js);
                let raw_trim = wctTrim(raw_ob.asSlice());
                if (std.mem.eql(u8, p, "background-size")) {
                    raw_trim = wctStripBgSizeSingleAuto(raw_trim);
                }
                const raw_low_ob = wctToLowerDup(alloc, raw_trim);
                const raw_low = raw_low_ob.asSlice();

                if (std.mem.eql(u8, raw_low, "auto") ||
                    std.mem.eql(u8, raw_low, "none") ||
                    std.mem.eql(u8, raw_low, "normal") ||
                    std.mem.eql(u8, raw_low, "min-content") ||
                    std.mem.eql(u8, raw_low, "max-content") ||
                    std.mem.eql(u8, raw_low, "fit-content")) {
                    return jsNewString(ctx, raw_low);
                }

                if (pct_num := isSimplePercentNumber(raw_trim)) {
                    let num = pct_num;
                    if (isTypedNonNegProp(p) && num < 0.0) num = 0.0;
                    return wctFormatNumWithSuffix(ctx, num, "%");
                }

                if (wctStartsWithCaseInsensitive(raw_trim, "calc(") &&
                    std.mem.indexOfScalar(u8, raw_trim, '%') != null &&
                    !wctHasAbsoluteUnitInCalc(raw_trim) &&
                    !wctContainsCaseInsensitive(raw_trim, "calc-size(")) {
                    const rt_js = jsNewString(ctx, raw_trim);
                    defer JS_FreeValue(ctx, rt_js);
                    if (calc_num := wctParseTypedCalcToUnit(ctx, g, p_js, rt_js, "percent")) {
                        let num = calc_num;
                        if (isTypedNonNegProp(p) && num < 0.0) num = 0.0;
                        return wctFormatNumWithSuffix(ctx, num, "%");
                    }
                }

                if (wctStartsWithCaseInsensitive(raw_trim, "calc-size(")) {
                    const fs_px = wctGetFontSizePx(ctx, alloc, cs);
                    const pucs_fn = unsafe { JS_GetPropertyStr(ctx, cs, "__capsurf_getPreUsedCalcSize") };
                    defer JS_FreeValue(ctx, pucs_fn);
                    if (JS_IsFunction(ctx, pucs_fn)) {
                        const pargs: [1]JSValue = [ p_js ];
                        const pre_js = unsafe { JS_Call(ctx, pucs_fn, cs, 1, @ptrCast(&pargs[0])) };
                        if (jsIsException(pre_js)) return pre_js;
                        defer JS_FreeValue(ctx, pre_js);
                        if (!jsIsUndefined(pre_js) && !jsIsNull(pre_js)) {
                            const pre_ob = wctToSlice(ctx, alloc, pre_js);
                            const pre_trim = wctTrim(pre_ob.asSlice());
                            if (wctStartsWithCaseInsensitive(pre_trim, "calc-size(")) {
                                const norm_pre = wctNormalizeCalcSizeForTypedOm(alloc, pre_trim, fs_px);
                                return jsNewString(ctx, norm_pre.asSlice());
                            }
                        }
                    }
                    const cs_gp0 = unsafe { JS_GetPropertyStr(ctx, cs, "getPropertyValue") };
                    defer JS_FreeValue(ctx, cs_gp0);
                    if (JS_IsFunction(ctx, cs_gp0)) {
                        const cargs0: [1]JSValue = [ p_js ];
                        const live_js = unsafe { JS_Call(ctx, cs_gp0, cs, 1, @ptrCast(&cargs0[0])) };
                        if (jsIsException(live_js)) return live_js;
                        defer JS_FreeValue(ctx, live_js);
                        if (!jsIsUndefined(live_js) && !jsIsNull(live_js)) {
                            const live_ob = wctToSlice(ctx, alloc, live_js);
                            const live_trim = wctTrim(live_ob.asSlice());
                            if (wctStartsWithCaseInsensitive(live_trim, "calc-size(") && !std.mem.eql(u8, live_trim, raw_trim)) {
                                const norm_live = wctNormalizeCalcSizeForTypedOm(alloc, live_trim, fs_px);
                                return jsNewString(ctx, norm_live.asSlice());
                            }
                        }
                    }
                    const norm_cs = wctNormalizeCalcSizeForTypedOm(alloc, raw_trim, fs_px);
                    return jsNewString(ctx, norm_cs.asSlice());
                }

                if (wctIsSizingCalcSizeProp(p) && wctContainsCaseInsensitive(raw_trim, "calc-size(")) {
                    return jsNewString(ctx, raw_trim);
                }
            }
        }
    }

    if (isAutoIfMissingProp(p)) {
        const raw_map = wctEnsureRawMap(ctx, g, el, holder);
        defer JS_FreeValue(ctx, raw_map);
        if (wctIsObj(raw_map)) {
            const has_fn = unsafe { JS_GetPropertyStr(ctx, raw_map, "has") };
            let has_prop = false;
            if (JS_IsFunction(ctx, has_fn)) {
                const hargs: [1]JSValue = [ p_js ];
                const hres = unsafe { JS_Call(ctx, has_fn, raw_map, 1, @ptrCast(&hargs[0])) };
                has_prop = jsToBool(ctx, hres);
                JS_FreeValue(ctx, hres);
            }
            JS_FreeValue(ctx, has_fn);
            if (!has_prop) return jsNewString(ctx, "auto");
        }
    }

    if (isTypedColorKeywordProp(p)) {
        const raw_map = wctEnsureRawMap(ctx, g, el, holder);
        defer JS_FreeValue(ctx, raw_map);
        if (wctIsObj(raw_map)) {
            const get_fn = unsafe { JS_GetPropertyStr(ctx, raw_map, "get") };
            defer JS_FreeValue(ctx, get_fn);
            if (JS_IsFunction(ctx, get_fn)) {
                const gargs: [1]JSValue = [ p_js ];
                const raw_val_js = unsafe { JS_Call(ctx, get_fn, raw_map, 1, @ptrCast(&gargs[0])) };
                defer JS_FreeValue(ctx, raw_val_js);
                if (!jsIsUndefined(raw_val_js) && !jsIsNull(raw_val_js)) {
                    const raw_ob = wctToSlice(ctx, alloc, raw_val_js);
                    const raw_low_ob = wctToLowerDup(alloc, wctTrim(raw_ob.asSlice()));
                    const raw_low = raw_low_ob.asSlice();
                    if (std.mem.eql(u8, raw_low, "currentcolor") || std.mem.eql(u8, raw_low, "auto")) {
                        return jsNewString(ctx, raw_low);
                    }
                }
            }
        }
    }

    const cs_gp = unsafe { JS_GetPropertyStr(ctx, cs, "getPropertyValue") };
    defer JS_FreeValue(ctx, cs_gp);
    let raw = jsUndefined();
    if (JS_IsFunction(ctx, cs_gp)) {
        const cargs: [1]JSValue = [ p_js ];
        raw = unsafe { JS_Call(ctx, cs_gp, cs, 1, @ptrCast(&cargs[0])) };
    }
    if (jsIsException(raw)) return raw;

    if ((std.mem.eql(u8, p, "opacity") || std.mem.eql(u8, p, "fill-opacity") || std.mem.eql(u8, p, "stroke-opacity")) && jsToBool(ctx, raw)) {
        const raw_ob = wctToSlice(ctx, alloc, raw);
        const trimmed = wctTrim(raw_ob.asSlice());
        if (std.mem.endsWith(u8, trimmed, "%")) {
            if (n := wctParseFloatPrefix(trimmed)) {
                let clamped = n / 100.0;
                if (clamped < 0.0) clamped = 0.0;
                if (clamped > 1.0) clamped = 1.0;
                JS_FreeValue(ctx, raw);
                return wctNumberToJsString(ctx, clamped);
            }
        }
        if (wctStartsWithCaseInsensitive(trimmed, "calc(")) {
            const tr_js = jsNewString(ctx, trimmed);
            defer JS_FreeValue(ctx, tr_js);
            let num_opt = wctParseTypedCalcToUnit(ctx, g, p_js, tr_js, "number");
            if (num_opt == null) {
                if (pct := wctParseTypedCalcToUnit(ctx, g, p_js, tr_js, "percent")) {
                    num_opt = pct / 100.0;
                }
            }
            if (num := num_opt) {
                let clamped = num;
                if (clamped < 0.0) clamped = 0.0;
                if (clamped > 1.0) clamped = 1.0;
                JS_FreeValue(ctx, raw);
                return wctNumberToJsString(ctx, clamped);
            }
        }
        if (n := wctParseFloatPrefix(trimmed)) {
            let clamped = n;
            if (clamped < 0.0) clamped = 0.0;
            if (clamped > 1.0) clamped = 1.0;
            JS_FreeValue(ctx, raw);
            return wctNumberToJsString(ctx, clamped);
        }
    }

    if (std.mem.eql(u8, p, "stroke-miterlimit") && jsToBool(ctx, raw)) {
        const raw_ob = wctToSlice(ctx, alloc, raw);
        const trimmed = wctTrim(raw_ob.asSlice());
        if (wctStartsWithCaseInsensitive(trimmed, "calc(")) {
            const tr_js = jsNewString(ctx, trimmed);
            defer JS_FreeValue(ctx, tr_js);
            if (num := wctParseTypedCalcToUnit(ctx, g, p_js, tr_js, "number")) {
                const clamped = if (num < 0.0) 0.0 else num;
                JS_FreeValue(ctx, raw);
                return wctNumberToJsString(ctx, clamped);
            }
        }
        if (n := wctParseFloatPrefix(trimmed)) {
            const clamped = if (n < 0.0) 0.0 else n;
            JS_FreeValue(ctx, raw);
            return wctNumberToJsString(ctx, clamped);
        }
    }

    if (std.mem.eql(u8, p, "background-size") && jsToBool(ctx, raw)) {
        const raw_ob = wctToSlice(ctx, alloc, raw);
        const trimmed = wctTrim(raw_ob.asSlice());
        const stripped = wctStripBgSizeSingleAuto(trimmed);
        if (stripped.len != trimmed.len) {
            JS_FreeValue(ctx, raw);
            return jsNewString(ctx, stripped);
        }
    }

    return raw;
}

@c fn qjs_wct_typed_cs_forward(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const cs = unsafe { func_data[0] };
    const fn_val = if (magic == 0)
        unsafe { JS_GetPropertyStr(ctx, cs, "setProperty") }
    else if (magic == 1)
        unsafe { JS_GetPropertyStr(ctx, cs, "removeProperty") }
    else
        unsafe { JS_GetPropertyStr(ctx, cs, "item") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    return unsafe { JS_Call(ctx, fn_val, cs, argc, argv) };
}

@c fn qjs_wct_typed_cs_length_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const cs = unsafe { func_data[0] };
    return unsafe { JS_GetPropertyStr(ctx, cs, "length") };
}

@c fn qjs_wct_get_typed_computed_style(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    const el = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const cs = wctCallGlobalFn1(ctx, g, "getComputedStyle", el);
    if (jsIsException(cs)) return cs;
    defer JS_FreeValue(ctx, cs);

    const holder = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, holder, "rawMap", jsNull()); }
    defer JS_FreeValue(ctx, holder);

    const wrapper = JS_NewObject(ctx);

    const gp_data: [3]JSValue = [ el, cs, holder ];
    const gp_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_wct_typed_cs_get_prop, "getPropertyValue", 1, 0, 3, @ptrCast(&gp_data[0])) };
    unsafe { * = JS_SetPropertyStr(ctx, wrapper, "getPropertyValue", gp_fn); }

    const fwd_data: [1]JSValue = [ cs ];
    const sp_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_wct_typed_cs_forward, "setProperty", 3, 0, 1, @ptrCast(&fwd_data[0])) };
    unsafe { * = JS_SetPropertyStr(ctx, wrapper, "setProperty", sp_fn); }

    const rp_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_wct_typed_cs_forward, "removeProperty", 1, 1, 1, @ptrCast(&fwd_data[0])) };
    unsafe { * = JS_SetPropertyStr(ctx, wrapper, "removeProperty", rp_fn); }

    const it_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_wct_typed_cs_forward, "item", 1, 2, 1, @ptrCast(&fwd_data[0])) };
    unsafe { * = JS_SetPropertyStr(ctx, wrapper, "item", it_fn); }

    const len_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_wct_typed_cs_length_get, "get length", 0, 0, 1, @ptrCast(&fwd_data[0])) };
    const len_atom = JS_NewAtom(ctx, "length");
    * = JS_DefinePropertyGetSet(ctx, wrapper, len_atom, len_fn, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, len_atom);

    return wrapper;
}

// ============================================================================
// 5. Element.prototype.attributeStyleMap & computedStyleMap
// ============================================================================

@c fn qjs_wct_el_attribute_style_map_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const attr_maps = unsafe { func_data[0] };
    const get_fn = unsafe { JS_GetPropertyStr(ctx, attr_maps, "get") };
    defer JS_FreeValue(ctx, get_fn);
    const args: [1]JSValue = [ this_val ];
    let m = unsafe { JS_Call(ctx, get_fn, attr_maps, 1, @ptrCast(&args[0])) };
    if (jsIsException(m)) return m;
    if (!jsToBool(ctx, m)) {
        JS_FreeValue(ctx, m);
        const g = JS_GetGlobalObject(ctx);
        m = wctMakeAttributeStyleMap(ctx, g, this_val);
        JS_FreeValue(ctx, g);
        if (jsIsException(m)) return m;
        const set_fn = unsafe { JS_GetPropertyStr(ctx, attr_maps, "set") };
        const sargs: [2]JSValue = [ this_val, m ];
        const sres = unsafe { JS_Call(ctx, set_fn, attr_maps, 2, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, sres);
        JS_FreeValue(ctx, set_fn);
    }
    return m;
}

@c fn qjs_wct_el_computed_style_map(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const comp_maps = unsafe { func_data[0] };
    const get_typed_cs = unsafe { func_data[1] };

    const get_fn = unsafe { JS_GetPropertyStr(ctx, comp_maps, "get") };
    defer JS_FreeValue(ctx, get_fn);
    const args: [1]JSValue = [ this_val ];
    let m = unsafe { JS_Call(ctx, get_fn, comp_maps, 1, @ptrCast(&args[0])) };
    if (jsIsException(m)) return m;
    if (!jsToBool(ctx, m)) {
        JS_FreeValue(ctx, m);
        const specified = unsafe { JS_GetPropertyStr(ctx, this_val, "attributeStyleMap") };
        if (jsIsException(specified)) return specified;
        const g = JS_GetGlobalObject(ctx);
        m = wctMakeComputedStyleMap(ctx, g, this_val, get_typed_cs, specified);
        JS_FreeValue(ctx, g);
        JS_FreeValue(ctx, specified);
        if (jsIsException(m)) return m;
        const set_fn = unsafe { JS_GetPropertyStr(ctx, comp_maps, "set") };
        const sargs: [2]JSValue = [ this_val, m ];
        const sres = unsafe { JS_Call(ctx, set_fn, comp_maps, 2, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, sres);
        JS_FreeValue(ctx, set_fn);
    }
    return m;
}

// ============================================================================
// 6. Installer Entry (__capsurf_install_css_typed_om)
// ============================================================================

@c fn qjs_install_css_typed_om(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const rt = JS_GetRuntime(ctx);

    // 1. Register DOMQuad class
    if (g_domquad_class_id == 0) * = JS_NewClassID(rt, &g_domquad_class_id);
    let dq_def = JSClassDef{
        class_name: "DOMQuad",
        finalizer: qjs_domquad_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_domquad_class_id, &dq_def);
    webidlRegisterDescriptor(g_domquad_class_id, 0, "DOMQuad");

    const dq_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, dq_proto, "getBounds", qjs_domquad_get_bounds, 0);
    webidlDefineMethod(ctx, dq_proto, "toJSON", qjs_domquad_to_json, 0);
    webidlDefineToStringTag(ctx, dq_proto, "DOMQuad");
    JS_SetClassProto(ctx, g_domquad_class_id, JS_DupValue(ctx, dq_proto));

    const dq_ctor = unsafe { JS_NewCFunction2(ctx, qjs_domquad_ctor, "DOMQuad", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, dq_ctor, dq_proto);
    webidlDefineMethod(ctx, dq_ctor, "fromRect", qjs_domquad_from_rect, 0);
    webidlDefineMethod(ctx, dq_ctor, "fromQuad", qjs_domquad_from_quad, 0);
    wctSetGlobalAll(ctx, g, "DOMQuad", dq_ctor);
    JS_FreeValue(ctx, dq_ctor);
    JS_FreeValue(ctx, dq_proto);

    // 2. globalThis.__capsurf_makeStylePropertyMap
    const mspm_fn = unsafe { JS_NewCFunction2(ctx, qjs_wct_make_style_property_map, "__capsurf_makeStylePropertyMap", 1, JS_CFUNC_generic, 0) };
    wctSetGlobalAll(ctx, g, "__capsurf_makeStylePropertyMap", mspm_fn);
    JS_FreeValue(ctx, mspm_fn);

    // 3. CSS.<unit>(value) factories
    wctInstallCssUnitFactories(ctx, g);

    // 4. Element.prototype.attributeStyleMap & computedStyleMap
    const wm_ctor = wctGetGlobalProp(ctx, g, "WeakMap");
    if (JS_IsFunction(ctx, wm_ctor)) {
        let d_a: [1]JSValue = [jsUndefined()];
        const attr_maps = unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&d_a[0])) };
        const comp_maps = unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&d_a[0])) };
        const get_typed_cs = unsafe { JS_NewCFunction2(ctx, qjs_wct_get_typed_computed_style, "getTypedComputedStyle", 1, JS_CFUNC_generic, 0) };

        const el_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Element") };
        if (wctIsObj(el_ctor)) {
            const el_proto = unsafe { JS_GetPropertyStr(ctx, el_ctor, "prototype") };
            if (wctIsObj(el_proto)) {
                const adata: [1]JSValue = [ attr_maps ];
                const asm_get = unsafe { JS_NewCFunctionData2(ctx, qjs_wct_el_attribute_style_map_get, "attributeStyleMap", 0, 0, 1, @ptrCast(&adata[0])) };
                wctMarkNative(ctx, g, asm_get, "get attributeStyleMap");
                const asm_atom = JS_NewAtom(ctx, "attributeStyleMap");
                * = JS_DefinePropertyGetSet(ctx, el_proto, asm_atom, asm_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
                JS_FreeAtom(ctx, asm_atom);

                const cdata: [2]JSValue = [ comp_maps, get_typed_cs ];
                const csm_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_wct_el_computed_style_map, "computedStyleMap", 0, 0, 2, @ptrCast(&cdata[0])) };
                wctMarkNative(ctx, g, csm_fn, "computedStyleMap");
                unsafe { * = JS_SetPropertyStr(ctx, el_proto, "computedStyleMap", csm_fn); }
            }
            JS_FreeValue(ctx, el_proto);
        }
        JS_FreeValue(ctx, el_ctor);

        JS_FreeValue(ctx, get_typed_cs);
        JS_FreeValue(ctx, comp_maps);
        JS_FreeValue(ctx, attr_maps);
    }
    JS_FreeValue(ctx, wm_ctor);

    // 5. Expose CSSStyleDeclaration & getComputedStyle on global, window, globalThis
    const csd = wctGetGlobalProp(ctx, g, "CSSStyleDeclaration");
    if (!jsIsUndefined(csd)) {
        wctSetGlobalAll(ctx, g, "CSSStyleDeclaration", csd);
    }
    JS_FreeValue(ctx, csd);

    const gcs = wctGetGlobalProp(ctx, g, "getComputedStyle");
    if (!jsIsUndefined(gcs)) {
        wctSetGlobalAll(ctx, g, "getComputedStyle", gcs);
    }
    JS_FreeValue(ctx, gcs);

    return jsUndefined();
}

pub fn registerWindowCssTypedOm(ctx: *JSContext, global: JSValue) {
    webidlDefineMethod(ctx, global, "__capsurf_install_css_typed_om", qjs_install_css_typed_om, 0);
}
