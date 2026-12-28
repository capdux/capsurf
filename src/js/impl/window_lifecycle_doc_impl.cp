// src/js/impl/window_lifecycle_doc_impl.cp
// Native CP implementation for window.js sections:
// - 13. HTML5 Lifecycle Events Dispatcher & Window scroll / viewport globals
// - 10.5. DocumentType, Document constructor & WHATWG Document members

import * as BuildProfile from "../../build_profile.cp";
import { OwnedBytes } from "cap:col";
import { eucKrEncodePtr, jis0208EncodePtr, big5EncodePtr, gb18030EncodePtr, gb18030RangesPtr, ISO2022JP_KATAKANA } from "./cjk_tables.cp";

fn wldIso2022JpKatakana(eff_cp: u32): u32 {
    comptime if (BuildProfile.ENABLE_CJK_LEGACY_TABLES) {
        return @as(u32, ISO2022JP_KATAKANA[eff_cp - 0xFF61]);
    } else {
        return eff_cp;
    }
}

fn wldJis0208EncodePtr(eff_cp: u32, is_sjis: bool): i32 {
    comptime if (BuildProfile.ENABLE_CJK_LEGACY_TABLES) {
        return jis0208EncodePtr(eff_cp, is_sjis);
    } else {
        * = eff_cp;
        * = is_sjis;
        return -1;
    }
}

fn wldEucKrEncodePtr(cp_u: u32): i32 {
    comptime if (BuildProfile.ENABLE_CJK_LEGACY_TABLES) {
        return eucKrEncodePtr(cp_u);
    } else {
        * = cp_u;
        return -1;
    }
}

fn wldBig5EncodePtr(cp_u: u32): i32 {
    comptime if (BuildProfile.ENABLE_CJK_LEGACY_TABLES) {
        return big5EncodePtr(cp_u);
    } else {
        * = cp_u;
        return -1;
    }
}

fn wldGb18030EncodePtr(cp_u: u32): i32 {
    comptime if (BuildProfile.ENABLE_CJK_LEGACY_TABLES) {
        return gb18030EncodePtr(cp_u);
    } else {
        * = cp_u;
        return -1;
    }
}

fn wldGb18030RangesPtr(cp_u: u32): i32 {
    comptime if (BuildProfile.ENABLE_CJK_LEGACY_TABLES) {
        return gb18030RangesPtr(cp_u);
    } else {
        * = cp_u;
        return -1;
    }
}
import {
    JSContext,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_SetConstructorBit,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToFloat64,
    JS_FreeValue,
    JS_DupValue,
    JS_GetException,
    JS_IsArray,
    JS_IsFunction,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    jsInt,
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
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlThrowTypeError,
} from "../webidl_runtime.cp";

import { ttRequireHtml, ttIsHtml } from "./trusted_types_impl.cp";

@c {
    "quickjs.h",
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_CallConstructor2(ctx: *JSContext, func_obj: JSValue, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue;
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
}

// ============================================================================
// Common Helpers
// ============================================================================

fn wldClearExc(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn wldIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT && !jsIsNull(v);
}

fn wldSameObj(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

fn wldIsNum(v: JSValue): bool {
    return v.tag == JS_TAG_INT || v.tag == JS_TAG_FLOAT64;
}

fn wldToSlice(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []u8 {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return unsafe { alloc.dupe(u8, "") catch unreachable };
    defer JS_FreeCString(ctx, ptr);
    const out = unsafe { alloc.alloc(u8, len) } catch return unsafe { alloc.dupe(u8, "") catch unreachable };
    if (len > 0) unsafe { @memcpy(out, ptr.?[0..len]); }
    return out;
}

fn wldToSliceLower(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []u8 {
    let s = wldToSlice(ctx, alloc, val);
    let i: usize = 0;
    while (i < s.len) : (i += 1) s[i] = std.ascii.toLower(s[i]);
    return s;
}

fn wldTrimWs(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len) : (start += 1) {
        const ch = s[start];
        if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r' && ch != 0x0C) break;
    }
    let end: usize = s.len;
    while (end > start) : (end -= 1) {
        const ch = s[end - 1];
        if (ch != ' ' && ch != '\t' && ch != '\n' && ch != '\r' && ch != 0x0C) break;
    }
    return s[start..end];
}

fn wldGetPropBool(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): bool {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    const b = jsToBool(ctx, v);
    JS_FreeValue(ctx, v);
    return b;
}

fn wldGetPropF64(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, fallback: f64): f64 {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return fallback;
    let out: f64 = fallback;
    if (JS_ToFloat64(ctx, &out, v) != 0) {
        wldClearExc(ctx);
        return fallback;
    }
    if (std.math.isNan(out)) return fallback;
    return out;
}

fn wldToF64OrZero(ctx: *JSContext, val: JSValue): f64 {
    if (jsIsUndefined(val) || jsIsNull(val)) return 0.0;
    let out: f64 = 0.0;
    if (JS_ToFloat64(ctx, &out, val) != 0) {
        wldClearExc(ctx);
        return 0.0;
    }
    if (std.math.isNan(out)) return 0.0;
    return out;
}

fn wldSetGlobalBoth(ctx: *JSContext, g: JSValue, name: [*:0]const u8, val: JSValue) {
    unsafe { * = JS_SetPropertyStr(ctx, g, name, JS_DupValue(ctx, val)); }
    const gt = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
    if (wldIsObj(gt) && !wldSameObj(gt, g)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, name, JS_DupValue(ctx, val)); }
    }
    JS_FreeValue(ctx, gt);
    const win = unsafe { JS_GetPropertyStr(ctx, g, "window") };
    if (wldIsObj(win) && !wldSameObj(win, g)) {
        unsafe { * = JS_SetPropertyStr(ctx, win, name, JS_DupValue(ctx, val)); }
    }
    JS_FreeValue(ctx, win);
}

fn wldSetGlobalOnlyGt(ctx: *JSContext, g: JSValue, name: [*:0]const u8, val: JSValue) {
    unsafe { * = JS_SetPropertyStr(ctx, g, name, JS_DupValue(ctx, val)); }
    const gt = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
    if (wldIsObj(gt) && !wldSameObj(gt, g)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, name, JS_DupValue(ctx, val)); }
    }
    JS_FreeValue(ctx, gt);
}

fn wldMarkNative(ctx: *JSContext, g: JSValue, fn_val: JSValue, name: []const u8) {
    let mn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_markNative") };
    if (!JS_IsFunction(ctx, mn)) {
        JS_FreeValue(ctx, mn);
        mn = unsafe { JS_GetPropertyStr(ctx, g, "markNative") };
    }
    defer JS_FreeValue(ctx, mn);
    if (!JS_IsFunction(ctx, mn)) return;
    let args: [2]JSValue = [fn_val, jsNewString(ctx, name)];
    const r = unsafe { JS_Call(ctx, mn, g, 2, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[1]);
    if (jsIsException(r)) {
        wldClearExc(ctx);
    } else {
        JS_FreeValue(ctx, r);
    }
}

fn wldGetOwnDesc(ctx: *JSContext, g: JSValue, obj: JSValue, prop_name: []const u8): JSValue {
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    if (!wldIsObj(obj_ctor)) return jsUndefined();
    const gopd = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor") };
    defer JS_FreeValue(ctx, gopd);
    if (!JS_IsFunction(ctx, gopd)) return jsUndefined();
    let args: [2]JSValue = [obj, jsNewString(ctx, prop_name)];
    const r = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[1]);
    if (jsIsException(r)) {
        wldClearExc(ctx);
        return jsUndefined();
    }
    return r;
}

fn wldHasOwnDesc(ctx: *JSContext, g: JSValue, obj: JSValue, prop_name: []const u8): bool {
    const d = wldGetOwnDesc(ctx, g, obj, prop_name);
    const has = !jsIsUndefined(d) && !jsIsNull(d);
    JS_FreeValue(ctx, d);
    return has;
}

fn wldDefinePropGetSet(
    ctx: *JSContext,
    obj: JSValue,
    name: [*:0]const u8,
    getter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue)?,
    setter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue)?,
    flags: i32,
) {
    const atom = JS_NewAtom(ctx, name);
    defer JS_FreeAtom(ctx, atom);
    let g_fn = jsUndefined();
    if (gf := getter) {
        g_fn = unsafe { JS_NewCFunction2(ctx, gf, name, 0, JS_CFUNC_generic, 0) };
    }
    let s_fn = jsUndefined();
    if (sf := setter) {
        s_fn = unsafe { JS_NewCFunction2(ctx, sf, name, 1, JS_CFUNC_generic, 0) };
    }
    * = JS_DefinePropertyGetSet(ctx, obj, atom, g_fn, s_fn, flags);
}

fn wldCallMethod1(ctx: *JSContext, obj: JSValue, method_name: [*:0]const u8, arg0: JSValue): JSValue {
    const fn_v = unsafe { JS_GetPropertyStr(ctx, obj, method_name) };
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsUndefined();
    let args: [1]JSValue = [arg0];
    const r = unsafe { JS_Call(ctx, fn_v, obj, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        wldClearExc(ctx);
        return jsUndefined();
    }
    return r;
}

fn wldCallMethod2(ctx: *JSContext, obj: JSValue, method_name: [*:0]const u8, arg0: JSValue, arg1: JSValue): JSValue {
    const fn_v = unsafe { JS_GetPropertyStr(ctx, obj, method_name) };
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsUndefined();
    let args: [2]JSValue = [arg0, arg1];
    const r = unsafe { JS_Call(ctx, fn_v, obj, 2, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        wldClearExc(ctx);
        return jsUndefined();
    }
    return r;
}

fn wldHasAttr(ctx: *JSContext, el: JSValue, attr: [*:0]const u8): bool {
    const fn_v = unsafe { JS_GetPropertyStr(ctx, el, "hasAttribute") };
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return false;
    let args: [1]JSValue = [jsNewString(ctx, std.mem.span(attr))];
    const r = unsafe { JS_Call(ctx, fn_v, el, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[0]);
    if (jsIsException(r)) {
        wldClearExc(ctx);
        return false;
    }
    const b = jsToBool(ctx, r);
    JS_FreeValue(ctx, r);
    return b;
}

fn wldGetAttr(ctx: *JSContext, el: JSValue, attr: [*:0]const u8): JSValue {
    const fn_v = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsNull();
    let args: [1]JSValue = [jsNewString(ctx, std.mem.span(attr))];
    const r = unsafe { JS_Call(ctx, fn_v, el, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[0]);
    if (jsIsException(r)) {
        wldClearExc(ctx);
        return jsNull();
    }
    return r;
}

fn wldNewEvent(ctx: *JSContext, g: JSValue, ev_type: []const u8, bubbles: bool, cancelable: bool): JSValue {
    let ctor = unsafe { JS_GetPropertyStr(ctx, g, "__NativeEvent") };
    if (!JS_IsFunction(ctx, ctor)) {
        JS_FreeValue(ctx, ctor);
        ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    }
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();

    const init_obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(bubbles)); }
    unsafe { * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(cancelable)); }
    let args: [2]JSValue = [jsNewString(ctx, ev_type), init_obj];
    const ev = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[0]);
    JS_FreeValue(ctx, args[1]);
    if (jsIsException(ev)) {
        wldClearExc(ctx);
        return jsUndefined();
    }
    return ev;
}

fn wldDispatchTrusted(ctx: *JSContext, g: JSValue, target: JSValue, ev: JSValue) {
    if (!wldIsObj(target) || !wldIsObj(ev)) return;
    let dte = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_dispatchTrustedEvent") };
    if (!JS_IsFunction(ctx, dte)) {
        JS_FreeValue(ctx, dte);
        dte = unsafe { JS_GetPropertyStr(ctx, g, "dispatchTrustedEvent") };
    }
    if (JS_IsFunction(ctx, dte)) {
        let args: [2]JSValue = [target, ev];
        const r = unsafe { JS_Call(ctx, dte, g, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, dte);
        if (jsIsException(r)) wldClearExc(ctx); else JS_FreeValue(ctx, r);
        return;
    }
    JS_FreeValue(ctx, dte);
    const de = unsafe { JS_GetPropertyStr(ctx, target, "dispatchEvent") };
    defer JS_FreeValue(ctx, de);
    if (JS_IsFunction(ctx, de)) {
        let args: [1]JSValue = [ev];
        const r = unsafe { JS_Call(ctx, de, target, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) wldClearExc(ctx); else JS_FreeValue(ctx, r);
    }
}

fn wldCompileEventHandler(ctx: *JSContext, g: JSValue, body_val: JSValue): JSValue {
    let fn_ctor = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_orig_Function") };
    if (!JS_IsFunction(ctx, fn_ctor)) {
        JS_FreeValue(ctx, fn_ctor);
        fn_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Function") };
    }
    defer JS_FreeValue(ctx, fn_ctor);
    if (!JS_IsFunction(ctx, fn_ctor)) return jsUndefined();
    let args: [2]JSValue = [jsNewString(ctx, "event"), body_val];
    const f = unsafe { JS_CallConstructor(ctx, fn_ctor, 2, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[0]);
    if (jsIsException(f)) {
        wldClearExc(ctx);
        return jsUndefined();
    }
    return f;
}

// ============================================================================
// Section 13: HTML5 Lifecycle Events Dispatcher & Window Scroll / Viewport
// ============================================================================

fn wldHasPendingEagerImages(ctx: *JSContext, doc: JSValue, alloc: std.mem.Allocator): bool {
    const img_arg = jsNewString(ctx, "img");
    const imgs = wldCallMethod1(ctx, doc, "querySelectorAll", img_arg);
    JS_FreeValue(ctx, img_arg);
    defer JS_FreeValue(ctx, imgs);
    if (!wldIsObj(imgs)) return false;

    const len = @as(u32, @intFromFloat(@max(0.0, wldGetPropF64(ctx, imgs, "length", 0.0))));
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const im = JS_GetPropertyUint32(ctx, imgs, i);
        defer JS_FreeValue(ctx, im);
        if (!wldIsObj(im)) continue;

        const comp_v = unsafe { JS_GetPropertyStr(ctx, im, "_imgComplete") };
        const is_comp_false = (comp_v.tag == 1 && !jsToBool(ctx, comp_v));
        JS_FreeValue(ctx, comp_v);
        if (!is_comp_false) continue;

        const load_v = wldGetAttr(ctx, im, "loading");
        const la = if (!jsIsNull(load_v) && !jsIsUndefined(load_v)) wldToSliceLower(ctx, alloc, load_v) else unsafe { alloc.dupe(u8, "") catch unreachable };
        JS_FreeValue(ctx, load_v);
        const is_lazy = std.mem.eql(u8, la, "lazy");
        unsafe { alloc.free(la); }
        if (is_lazy) continue;

        const src_v = wldGetAttr(ctx, im, "src");
        const rs = if (!jsIsNull(src_v) && !jsIsUndefined(src_v)) wldToSlice(ctx, alloc, src_v) else unsafe { alloc.dupe(u8, "") catch unreachable };
        JS_FreeValue(ctx, src_v);

        let has_srcset = false;
        if (rs.len == 0) {
            const ss_v = wldGetAttr(ctx, im, "srcset");
            if (!jsIsNull(ss_v) && !jsIsUndefined(ss_v)) {
                const ss = wldToSlice(ctx, alloc, ss_v);
                has_srcset = ss.len > 0;
                unsafe { alloc.free(ss); }
            }
            JS_FreeValue(ctx, ss_v);
            if (!has_srcset) {
                const ss_v2 = wldGetAttr(ctx, im, "srcSet");
                if (!jsIsNull(ss_v2) && !jsIsUndefined(ss_v2)) {
                    const ss2 = wldToSlice(ctx, alloc, ss_v2);
                    has_srcset = ss2.len > 0;
                    unsafe { alloc.free(ss2); }
                }
                JS_FreeValue(ctx, ss_v2);
            }
        }

        const is_slow = rs.len > 0 && (std.mem.indexOf(u8, rs, "dripping-") != null || std.mem.indexOf(u8, rs, "ms=45000") != null);
        const has_url = rs.len > 0 || has_srcset;
        unsafe { alloc.free(rs); }

        if (has_url && !is_slow) return true;
    }
    return false;
}

fn wldHasPendingEagerIframes(ctx: *JSContext, doc: JSValue, alloc: std.mem.Allocator): bool {
    const fr_arg = jsNewString(ctx, "iframe, frame");
    const iframes = wldCallMethod1(ctx, doc, "querySelectorAll", fr_arg);
    JS_FreeValue(ctx, fr_arg);
    defer JS_FreeValue(ctx, iframes);
    if (!wldIsObj(iframes)) return false;

    const len = @as(u32, @intFromFloat(@max(0.0, wldGetPropF64(ctx, iframes, "length", 0.0))));
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const f = JS_GetPropertyUint32(ctx, iframes, i);
        defer JS_FreeValue(ctx, f);
        if (!wldIsObj(f)) continue;

        const load_v = wldGetAttr(ctx, f, "loading");
        const la = if (!jsIsNull(load_v) && !jsIsUndefined(load_v)) wldToSliceLower(ctx, alloc, load_v) else unsafe { alloc.dupe(u8, "") catch unreachable };
        JS_FreeValue(ctx, load_v);
        const is_lazy = std.mem.eql(u8, la, "lazy");
        unsafe { alloc.free(la); }
        if (is_lazy) continue;

        if (wldGetPropBool(ctx, f, "_navSeq") && !wldGetPropBool(ctx, f, "_hasLoadedDocument")) {
            return true;
        }
    }
    return false;
}

fn wldDispatchWindowLoadAndPageshow(ctx: *JSContext, g: JSValue, doc: JSValue, has_doc: bool) {
    if (wldGetPropBool(ctx, g, "__capsurf_windowLoadDispatched")) return;
    unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_windowLoadDispatched", jsBool(true)); }

    // 9. window load event
    {
        const de = unsafe { JS_GetPropertyStr(ctx, g, "dispatchEvent") };
        if (JS_IsFunction(ctx, de)) {
            const load_ev = wldNewEvent(ctx, g, "load", false, false);
            if (wldIsObj(load_ev)) {
                if (has_doc) {
                    unsafe { * = JS_SetPropertyStr(ctx, load_ev, "_overrideTarget", JS_DupValue(ctx, doc)); }
                }
                let args: [1]JSValue = [load_ev];
                const r = unsafe { JS_Call(ctx, de, g, 1, @ptrCast(&args[0])) };
                if (jsIsException(r)) wldClearExc(ctx); else JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, load_ev);
        }
        JS_FreeValue(ctx, de);
    }

    // 10. window pageshow event
    {
        const de = unsafe { JS_GetPropertyStr(ctx, g, "dispatchEvent") };
        if (JS_IsFunction(ctx, de)) {
            const pt_ctor = unsafe { JS_GetPropertyStr(ctx, g, "PageTransitionEvent") };
            let ps_ev = jsUndefined();
            if (JS_IsFunction(ctx, pt_ctor)) {
                const init_obj = JS_NewObject(ctx);
                unsafe { * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(false)); }
                unsafe { * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false)); }
                unsafe { * = JS_SetPropertyStr(ctx, init_obj, "persisted", jsBool(false)); }
                let args: [2]JSValue = [jsNewString(ctx, "pageshow"), init_obj];
                ps_ev = unsafe { JS_CallConstructor(ctx, pt_ctor, 2, @ptrCast(&args[0])) };
                JS_FreeValue(ctx, args[0]);
                JS_FreeValue(ctx, args[1]);
                if (jsIsException(ps_ev)) {
                    wldClearExc(ctx);
                    ps_ev = jsUndefined();
                }
            } else {
                ps_ev = wldNewEvent(ctx, g, "pageshow", false, false);
            }
            JS_FreeValue(ctx, pt_ctor);
            if (wldIsObj(ps_ev)) {
                let args: [1]JSValue = [ps_ev];
                const r = unsafe { JS_Call(ctx, de, g, 1, @ptrCast(&args[0])) };
                if (jsIsException(r)) wldClearExc(ctx); else JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, ps_ev);
        }
        JS_FreeValue(ctx, de);
    }
}

@c fn qjs_wld_poll_window_load(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const alloc = std.heap.c_allocator;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (wldGetPropBool(ctx, g, "__capsurf_windowLoadDispatched")) return jsUndefined();

    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    const has_doc = wldIsObj(doc);
    const polls = @as(i32, @intFromFloat(@max(0.0, wldGetPropF64(ctx, g, "__capsurf_windowLoadPollCount", 0.0))));

    if (has_doc && polls < 200 && (wldHasPendingEagerImages(ctx, doc, alloc) || wldHasPendingEagerIframes(ctx, doc, alloc))) {
        const st_fn = unsafe { JS_GetPropertyStr(ctx, g, "setTimeout") };
        const poll_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_pollWindowLoad") };
        defer JS_FreeValue(ctx, st_fn);
        defer JS_FreeValue(ctx, poll_fn);
        if (JS_IsFunction(ctx, st_fn) && JS_IsFunction(ctx, poll_fn)) {
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_windowLoadPollCount", jsInt(polls + 1)); }
            let st_args: [2]JSValue = [poll_fn, jsInt(10)];
            const tid = unsafe { JS_Call(ctx, st_fn, g, 2, @ptrCast(&st_args[0])) };
            if (jsIsException(tid)) wldClearExc(ctx); else JS_FreeValue(ctx, tid);
            return jsUndefined();
        }
    }

    unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_windowLoadPollCount", jsInt(0)); }
    wldDispatchWindowLoadAndPageshow(ctx, g, doc, has_doc);
    return jsUndefined();
}

fn wldDispatchLifecycleNow(ctx: *JSContext, g: JSValue) {
    const alloc = std.heap.c_allocator;

    // 1. __capsurf_initCssTransitionSnapshots()
    {
        const init_tr = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_initCssTransitionSnapshots") };
        if (JS_IsFunction(ctx, init_tr)) {
            let d_a: [1]JSValue = [jsUndefined()];
            const r = unsafe { JS_Call(ctx, init_tr, g, 0, @ptrCast(&d_a[0])) };
            if (jsIsException(r)) wldClearExc(ctx); else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, init_tr);
    }

    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    const has_doc = wldIsObj(doc);

    // 2. Mark all existing <script> elements _alreadyStarted = true
    if (has_doc) {
        const s_arg = jsNewString(ctx, "script");
        const scripts = wldCallMethod1(ctx, doc, "querySelectorAll", s_arg);
        JS_FreeValue(ctx, s_arg);
        if (wldIsObj(scripts)) {
            const len = @as(u32, @intFromFloat(@max(0.0, wldGetPropF64(ctx, scripts, "length", 0.0))));
            let i: u32 = 0;
            while (i < len) : (i += 1) {
                const sc = JS_GetPropertyUint32(ctx, scripts, i);
                if (wldIsObj(sc)) {
                    unsafe { * = JS_SetPropertyStr(ctx, sc, "_alreadyStarted", jsBool(true)); }
                }
                JS_FreeValue(ctx, sc);
            }
        }
        JS_FreeValue(ctx, scripts);
    }

    // 3. document._readyState = "interactive" + readystatechange
    if (has_doc) {
        unsafe { * = JS_SetPropertyStr(ctx, doc, "_readyState", jsNewString(ctx, "interactive")); }
        const rs1 = wldNewEvent(ctx, g, "readystatechange", false, false);
        wldDispatchTrusted(ctx, g, doc, rs1);
        JS_FreeValue(ctx, rs1);
    }

    // 4. DOMContentLoaded on document
    if (has_doc) {
        const dcl = wldNewEvent(ctx, g, "DOMContentLoaded", true, false);
        wldDispatchTrusted(ctx, g, doc, dcl);
        JS_FreeValue(ctx, dcl);
        unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_sw_dcl_passed", jsBool(true)); }
        const nav_dcl = unsafe { JS_GetPropertyStr(ctx, g, "navigator") };
        if (nav_dcl.tag == JS_TAG_OBJECT) {
            const sw_dcl = unsafe { JS_GetPropertyStr(ctx, nav_dcl, "serviceWorker") };
            if (sw_dcl.tag == JS_TAG_OBJECT) {
                const sm_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_start_messages") };
                if (JS_IsFunction(ctx, sm_fn)) {
                    let sm_args: [1]JSValue = [sw_dcl];
                    const sm_r = unsafe { JS_Call(ctx, sm_fn, g, 1, @ptrCast(&sm_args[0])) };
                    if (jsIsException(sm_r)) wldClearExc(ctx) else JS_FreeValue(ctx, sm_r);
                }
                if (jsIsException(sm_fn)) wldClearExc(ctx) else JS_FreeValue(ctx, sm_fn);
                JS_FreeValue(ctx, sw_dcl);
            } else if (jsIsException(sw_dcl)) {
                wldClearExc(ctx);
            } else {
                JS_FreeValue(ctx, sw_dcl);
            }
            JS_FreeValue(ctx, nav_dcl);
        } else if (jsIsException(nav_dcl)) {
            wldClearExc(ctx);
        } else {
            JS_FreeValue(ctx, nav_dcl);
        }
    }

    // 5. document._readyState = "complete" + readystatechange
    if (has_doc) {
        unsafe { * = JS_SetPropertyStr(ctx, doc, "_readyState", jsNewString(ctx, "complete")); }
        const rs2 = wldNewEvent(ctx, g, "readystatechange", false, false);
        wldDispatchTrusted(ctx, g, doc, rs2);
        JS_FreeValue(ctx, rs2);
    }

    // 6. Promise.resolve(document.fonts)
    if (has_doc) {
        const fonts = unsafe { JS_GetPropertyStr(ctx, doc, "fonts") };
        if (jsIsException(fonts)) {
            wldClearExc(ctx);
        } else {
            if (!jsIsUndefined(fonts) && !jsIsNull(fonts)) {
                const prom = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
                if (wldIsObj(prom)) {
                    const pr = wldCallMethod1(ctx, prom, "resolve", fonts);
                    JS_FreeValue(ctx, pr);
                }
                JS_FreeValue(ctx, prom);
            }
            JS_FreeValue(ctx, fonts);
        }
    }

    // 7. body onload attribute & upgradeElement(document.body)
    if (has_doc) {
        const body = unsafe { JS_GetPropertyStr(ctx, doc, "body") };
        if (wldIsObj(body)) {
            let up = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_upgradeElement") };
            if (!JS_IsFunction(ctx, up)) {
                JS_FreeValue(ctx, up);
                up = unsafe { JS_GetPropertyStr(ctx, g, "upgradeElement") };
            }
            if (JS_IsFunction(ctx, up)) {
                let uargs: [1]JSValue = [body];
                const ur = unsafe { JS_Call(ctx, up, g, 1, @ptrCast(&uargs[0])) };
                if (jsIsException(ur)) wldClearExc(ctx); else JS_FreeValue(ctx, ur);
            }
            JS_FreeValue(ctx, up);

            const onload_attr = wldGetAttr(ctx, body, "onload");
            if (onload_attr.tag == JS_TAG_STRING) {
                const s = wldToSlice(ctx, alloc, onload_attr);
                const has_str = s.len > 0;
                unsafe { alloc.free(s); }
                if (has_str) {
                    const cur_onload = unsafe { JS_GetPropertyStr(ctx, g, "onload") };
                    const is_fn = JS_IsFunction(ctx, cur_onload);
                    JS_FreeValue(ctx, cur_onload);
                    if (!is_fn) {
                        const compiled = wldCompileEventHandler(ctx, g, onload_attr);
                        if (JS_IsFunction(ctx, compiled)) {
                            unsafe { * = JS_SetPropertyStr(ctx, g, "onload", compiled); }
                            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_bodyOnloadPending", jsBool(true)); }
                        } else {
                            JS_FreeValue(ctx, compiled);
                        }
                    } else {
                        unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_bodyOnloadPending", jsBool(true)); }
                    }
                }
            }
            JS_FreeValue(ctx, onload_attr);
        }
        JS_FreeValue(ctx, body);
    }

    // 8. <style> & <link rel="stylesheet"> load/error events
    if (has_doc) {
        // <style>
        const st_arg = jsNewString(ctx, "style");
        const styles = wldCallMethod1(ctx, doc, "querySelectorAll", st_arg);
        JS_FreeValue(ctx, st_arg);
        if (wldIsObj(styles)) {
            const len = @as(u32, @intFromFloat(@max(0.0, wldGetPropF64(ctx, styles, "length", 0.0))));
            let i: u32 = 0;
            while (i < len) : (i += 1) {
                const st_el = JS_GetPropertyUint32(ctx, styles, i);
                if (wldIsObj(st_el) && !wldGetPropBool(ctx, st_el, "_styleLoadDispatched")) {
                    const type_v = wldGetAttr(ctx, st_el, "type");
                    let ok_type = true;
                    if (!jsIsNull(type_v) && !jsIsUndefined(type_v)) {
                        const ts = wldToSliceLower(ctx, alloc, type_v);
                        const trimmed = wldTrimWs(ts);
                        if (trimmed.len > 0 && !std.mem.eql(u8, trimmed, "text/css")) ok_type = false;
                        unsafe { alloc.free(ts); }
                    }
                    JS_FreeValue(ctx, type_v);
                    if (ok_type) {
                        unsafe { * = JS_SetPropertyStr(ctx, st_el, "_styleLoadDispatched", jsBool(true)); }
                        const onload_attr = wldGetAttr(ctx, st_el, "onload");
                        if (onload_attr.tag == JS_TAG_STRING) {
                            const s = wldToSlice(ctx, alloc, onload_attr);
                            const has_str = s.len > 0;
                            unsafe { alloc.free(s); }
                            if (has_str) {
                                const cur = unsafe { JS_GetPropertyStr(ctx, st_el, "onload") };
                                const is_fn = JS_IsFunction(ctx, cur);
                                JS_FreeValue(ctx, cur);
                                if (!is_fn) {
                                    const cf = wldCompileEventHandler(ctx, g, onload_attr);
                                    if (JS_IsFunction(ctx, cf)) {
                                        unsafe { * = JS_SetPropertyStr(ctx, st_el, "onload", cf); }
                                    } else {
                                        JS_FreeValue(ctx, cf);
                                    }
                                }
                            }
                        }
                        JS_FreeValue(ctx, onload_attr);
                        const st_ev = wldNewEvent(ctx, g, "load", false, false);
                        wldDispatchTrusted(ctx, g, st_el, st_ev);
                        JS_FreeValue(ctx, st_ev);
                    }
                }
                JS_FreeValue(ctx, st_el);
            }
        }
        JS_FreeValue(ctx, styles);

        // <link>
        const lk_arg = jsNewString(ctx, "link");
        const links = wldCallMethod1(ctx, doc, "querySelectorAll", lk_arg);
        JS_FreeValue(ctx, lk_arg);
        if (wldIsObj(links)) {
            const len = @as(u32, @intFromFloat(@max(0.0, wldGetPropF64(ctx, links, "length", 0.0))));
            let i: u32 = 0;
            while (i < len) : (i += 1) {
                const lk = JS_GetPropertyUint32(ctx, links, i);
                if (wldIsObj(lk) && !wldGetPropBool(ctx, lk, "_linkLoadDispatched")) {
                    const rel_v = wldGetAttr(ctx, lk, "rel");
                    let has_stylesheet = false;
                    if (!jsIsNull(rel_v) && !jsIsUndefined(rel_v)) {
                        const rs = wldToSliceLower(ctx, alloc, rel_v);
                        let it = std.mem.tokenizeAny(u8, rs, " \t\n\r\x0c");
                        while (tok := it.next()) {
                            if (std.mem.eql(u8, tok, "stylesheet") || std.mem.eql(u8, tok, "modulepreload") || std.mem.eql(u8, tok, "preload")) {
                                has_stylesheet = true;
                                break;
                            }
                        }
                        unsafe { alloc.free(rs); }
                    }
                    JS_FreeValue(ctx, rel_v);

                    const href_v = wldGetAttr(ctx, lk, "href");
                    let has_href = false;
                    if (!jsIsNull(href_v) && !jsIsUndefined(href_v)) {
                        const hs = wldToSlice(ctx, alloc, href_v);
                        has_href = hs.len > 0;
                        unsafe { alloc.free(hs); }
                    }
                    JS_FreeValue(ctx, href_v);

                    let is_dis = false;
                    const has_dis_fn = unsafe { JS_GetPropertyStr(ctx, lk, "hasAttribute") };
                    if (JS_IsFunction(ctx, has_dis_fn)) {
                        is_dis = wldHasAttr(ctx, lk, "disabled");
                    } else {
                        is_dis = wldGetPropBool(ctx, lk, "disabled");
                    }
                    JS_FreeValue(ctx, has_dis_fn);

                    if (has_stylesheet && has_href && !is_dis) {
                        unsafe { * = JS_SetPropertyStr(ctx, lk, "_linkLoadDispatched", jsBool(true)); }
                        let is_err = false;
                        {
                            const lhref_v = wldGetAttr(ctx, lk, "href");
                            if (!jsIsNull(lhref_v) && !jsIsUndefined(lhref_v)) {
                                const lhs = wldToSlice(ctx, alloc, lhref_v);
                                defer unsafe { alloc.free(lhs); }
                                let path_part = lhs;
                                if (qi := std.mem.indexOfAny(u8, path_part, "?#")) path_part = path_part[0..qi];
                                if (std.mem.endsWith(u8, path_part, ".asis")) {
                                    const lf = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_native_load_fixture") };
                                    if (JS_IsFunction(ctx, lf)) {
                                        const hv = jsNewString(ctx, lhs);
                                        let largs: [1]JSValue = [hv];
                                        const bv = unsafe { JS_Call(ctx, lf, g, 1, @ptrCast(&largs[0])) };
                                        JS_FreeValue(ctx, hv);
                                        if (jsIsException(bv)) {
                                            wldClearExc(ctx);
                                        } else {
                                            if (bv.tag == JS_TAG_STRING) {
                                                const bs = wldToSlice(ctx, alloc, bv);
                                                defer unsafe { alloc.free(bs); }
                                                if (std.mem.startsWith(u8, bs, "HTTP/")) {
                                                    if (sp := std.mem.indexOfScalar(u8, bs, ' ')) {
                                                        let rest = bs[sp + 1 ..];
                                                        while (rest.len > 0 && rest[0] == ' ') rest = rest[1..];
                                                        let code: i32 = 0;
                                                        let digits: usize = 0;
                                                        while (digits < rest.len && rest[digits] >= '0' && rest[digits] <= '9') : (digits += 1) {
                                                            code = code * 10 + @as(i32, rest[digits] - '0');
                                                        }
                                                        if (digits > 0 && (code < 200 || code >= 300)) {
                                                            is_err = true;
                                                        }
                                                    }
                                                }
                                            }
                                            JS_FreeValue(ctx, bv);
                                        }
                                    }
                                    JS_FreeValue(ctx, lf);
                                } else if (std.mem.endsWith(u8, path_part, ".py")) {
                                    const hf = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_http_request") };
                                    if (JS_IsFunction(ctx, hf)) {
                                        let hargs: [5]JSValue = [
                                            jsNewString(ctx, lhs),
                                            jsNewString(ctx, "GET"),
                                            jsNewString(ctx, ""),
                                            jsNewString(ctx, ""),
                                            jsNewString(ctx, "{}"),
                                        ];
                                        const hr = unsafe { JS_Call(ctx, hf, g, 5, @ptrCast(&hargs[0])) };
                                        for (ha of hargs) JS_FreeValue(ctx, ha);
                                        if (jsIsException(hr)) wldClearExc(ctx) else JS_FreeValue(ctx, hr);
                                    }
                                    JS_FreeValue(ctx, hf);
                                }
                            }
                            JS_FreeValue(ctx, lhref_v);
                        }
                        const sh = unsafe { JS_GetPropertyStr(ctx, lk, "sheet") };
                        if (wldIsObj(sh)) {
                            const sync_fn = unsafe { JS_GetPropertyStr(ctx, sh, "_syncFromOwner") };
                            if (JS_IsFunction(ctx, sync_fn)) {
                                let d_a: [1]JSValue = [jsUndefined()];
                                const sr = unsafe { JS_Call(ctx, sync_fn, sh, 0, @ptrCast(&d_a[0])) };
                                if (jsIsException(sr)) wldClearExc(ctx); else JS_FreeValue(ctx, sr);
                                if (wldHasAttr(ctx, lk, "crossorigin") && !wldGetPropBool(ctx, sh, "_originClean")) {
                                    is_err = true;
                                }
                            }
                            JS_FreeValue(ctx, sync_fn);
                        }
                        JS_FreeValue(ctx, sh);

                        const ev_name: []const u8 = if (is_err) "error" else "load";
                        const fn_attr = if (is_err) wldGetAttr(ctx, lk, "onerror") else wldGetAttr(ctx, lk, "onload");
                        if (fn_attr.tag == JS_TAG_STRING) {
                            const fs = wldToSlice(ctx, alloc, fn_attr);
                            const has_str = fs.len > 0;
                            unsafe { alloc.free(fs); }
                            if (has_str) {
                                const cur = if (is_err) unsafe { JS_GetPropertyStr(ctx, lk, "onerror") } else unsafe { JS_GetPropertyStr(ctx, lk, "onload") };
                                const is_fn = JS_IsFunction(ctx, cur);
                                JS_FreeValue(ctx, cur);
                                if (!is_fn) {
                                    const cf = wldCompileEventHandler(ctx, g, fn_attr);
                                    if (JS_IsFunction(ctx, cf)) {
                                        if (is_err) {
                                            unsafe { * = JS_SetPropertyStr(ctx, lk, "onerror", cf); }
                                        } else {
                                            unsafe { * = JS_SetPropertyStr(ctx, lk, "onload", cf); }
                                        }
                                    } else {
                                        JS_FreeValue(ctx, cf);
                                    }
                                }
                            }
                        }
                        JS_FreeValue(ctx, fn_attr);

                        const lk_ev = wldNewEvent(ctx, g, ev_name, false, false);
                        wldDispatchTrusted(ctx, g, lk, lk_ev);
                        JS_FreeValue(ctx, lk_ev);
                    }
                }
                JS_FreeValue(ctx, lk);
            }
        }
        JS_FreeValue(ctx, links);
    }

    // 11. img[src], img[srcset] eager image loading (before window load event)
    if (has_doc) {
        const load_img = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_triggerImageLoad") };
        const sel_img = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_selectImageSource") };
        if (JS_IsFunction(ctx, load_img)) {
            const img_arg = jsNewString(ctx, "img");
            const imgs = wldCallMethod1(ctx, doc, "querySelectorAll", img_arg);
            JS_FreeValue(ctx, img_arg);
            if (wldIsObj(imgs)) {
                const len = @as(u32, @intFromFloat(@max(0.0, wldGetPropF64(ctx, imgs, "length", 0.0))));
                let i: u32 = 0;
                while (i < len) : (i += 1) {
                    const im = JS_GetPropertyUint32(ctx, imgs, i);
                    if (wldIsObj(im) && !wldGetPropBool(ctx, im, "_imgLoadStarted")) {
                        const comp_v = unsafe { JS_GetPropertyStr(ctx, im, "_imgComplete") };
                        const is_comp_false = (comp_v.tag == 1 && !jsToBool(ctx, comp_v));
                        JS_FreeValue(ctx, comp_v);
                        if (!is_comp_false) {
                            let src_v = wldGetAttr(ctx, im, "src");
                            if ((jsIsNull(src_v) || jsIsUndefined(src_v)) && JS_IsFunction(ctx, sel_img)) {
                                let sargs: [1]JSValue = [im];
                                const cand = unsafe { JS_Call(ctx, sel_img, g, 1, @ptrCast(&sargs[0])) };
                                if (jsIsException(cand)) {
                                    wldClearExc(ctx);
                                } else if (!jsIsNull(cand) && !jsIsUndefined(cand)) {
                                    JS_FreeValue(ctx, src_v);
                                    src_v = cand;
                                } else {
                                    JS_FreeValue(ctx, cand);
                                }
                            }
                            const load_v = wldGetAttr(ctx, im, "loading");
                            const rs = if (!jsIsNull(src_v) && !jsIsUndefined(src_v)) wldToSlice(ctx, alloc, src_v) else unsafe { alloc.dupe(u8, "") catch unreachable };
                            const la = if (!jsIsNull(load_v) && !jsIsUndefined(load_v)) wldToSliceLower(ctx, alloc, load_v) else unsafe { alloc.dupe(u8, "") catch unreachable };
                            JS_FreeValue(ctx, load_v);
                            if (rs.len > 0 && !std.mem.eql(u8, la, "lazy") && std.mem.indexOf(u8, rs, "dripping-") == null && std.mem.indexOf(u8, rs, "ms=45000") == null) {
                                let args: [3]JSValue = [im, src_v, jsBool(false)];
                                const r = unsafe { JS_Call(ctx, load_img, g, 3, @ptrCast(&args[0])) };
                                if (jsIsException(r)) wldClearExc(ctx); else JS_FreeValue(ctx, r);
                            }
                            unsafe { alloc.free(rs); }
                            unsafe { alloc.free(la); }
                            JS_FreeValue(ctx, src_v);
                        }
                    }
                    JS_FreeValue(ctx, im);
                }
            }
            JS_FreeValue(ctx, imgs);
        }
        JS_FreeValue(ctx, sel_img);
        JS_FreeValue(ctx, load_img);
    }

    // 11b. Static <video>, <audio> resource selection (incl. <source> children & media-src CSP)
    if (has_doc) {
        const trig_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_trigger_media_load") };
        if (JS_IsFunction(ctx, trig_fn)) {
            const media_sel = jsNewString(ctx, "video, audio");
            const media_els = wldCallMethod1(ctx, doc, "querySelectorAll", media_sel);
            JS_FreeValue(ctx, media_sel);
            if (wldIsObj(media_els)) {
                const mlen = @as(u32, @intFromFloat(@max(0.0, wldGetPropF64(ctx, media_els, "length", 0.0))));
                let mi: u32 = 0;
                while (mi < mlen) : (mi += 1) {
                    const mel = unsafe { JS_GetPropertyUint32(ctx, media_els, mi) };
                    if (wldIsObj(mel) && !wldGetPropBool(ctx, mel, "__capsurf_media_src_queued")) {
                        // Compile inline onloadeddata / onerror attributes via wldCompileEventHandler (no new Function CSP violation)
                        let ai: usize = 0;
                        while (ai < 2) : (ai += 1) {
                            const is_err_attr = ai == 1;
                            const av = if (is_err_attr) wldGetAttr(ctx, mel, "onerror") else wldGetAttr(ctx, mel, "onloadeddata");
                            if (av.tag == JS_TAG_STRING) {
                                const cur = if (is_err_attr) unsafe { JS_GetPropertyStr(ctx, mel, "onerror") } else unsafe { JS_GetPropertyStr(ctx, mel, "onloadeddata") };
                                const is_fn = JS_IsFunction(ctx, cur);
                                JS_FreeValue(ctx, cur);
                                if (!is_fn) {
                                    const fs = wldToSlice(ctx, alloc, av);
                                    const has_str = fs.len > 0;
                                    unsafe { alloc.free(fs); }
                                    if (has_str) {
                                        const cf = wldCompileEventHandler(ctx, g, av);
                                        if (JS_IsFunction(ctx, cf)) {
                                            if (is_err_attr) {
                                                unsafe { * = JS_SetPropertyStr(ctx, mel, "onerror", cf); }
                                            } else {
                                                unsafe { * = JS_SetPropertyStr(ctx, mel, "onloadeddata", cf); }
                                            }
                                        } else {
                                            JS_FreeValue(ctx, cf);
                                        }
                                    }
                                }
                            }
                            JS_FreeValue(ctx, av);
                        }
                        let src_val = wldGetAttr(ctx, mel, "src");
                        let has_src = false;
                        if (src_val.tag == JS_TAG_STRING) {
                            const ss = wldToSlice(ctx, alloc, src_val);
                            has_src = std.mem.trim(u8, ss, " \t\r\n").len > 0;
                            unsafe { alloc.free(ss); }
                        }
                        if (!has_src) {
                            JS_FreeValue(ctx, src_val);
                            src_val = jsUndefined();
                            const src_sel = jsNewString(ctx, "source");
                            const sources = wldCallMethod1(ctx, mel, "querySelectorAll", src_sel);
                            JS_FreeValue(ctx, src_sel);
                            if (wldIsObj(sources)) {
                                const slen = @as(u32, @intFromFloat(@max(0.0, wldGetPropF64(ctx, sources, "length", 0.0))));
                                let si: u32 = 0;
                                while (si < slen) : (si += 1) {
                                    const sel = unsafe { JS_GetPropertyUint32(ctx, sources, si) };
                                    if (wldIsObj(sel)) {
                                        const sv = wldGetAttr(ctx, sel, "src");
                                        if (sv.tag == JS_TAG_STRING) {
                                            const sslice = wldToSlice(ctx, alloc, sv);
                                            const trimmed_len = std.mem.trim(u8, sslice, " \t\r\n").len;
                                            unsafe { alloc.free(sslice); }
                                            if (trimmed_len > 0) {
                                                // Compile inline onerror on <source> if present
                                                const se_err = wldGetAttr(ctx, sel, "onerror");
                                                if (se_err.tag == JS_TAG_STRING) {
                                                    const cur_e = unsafe { JS_GetPropertyStr(ctx, sel, "onerror") };
                                                    const is_efn = JS_IsFunction(ctx, cur_e);
                                                    JS_FreeValue(ctx, cur_e);
                                                    if (!is_efn) {
                                                        const efs = wldToSlice(ctx, alloc, se_err);
                                                        const has_estr = efs.len > 0;
                                                        unsafe { alloc.free(efs); }
                                                        if (has_estr) {
                                                            const ecf = wldCompileEventHandler(ctx, g, se_err);
                                                            if (JS_IsFunction(ctx, ecf)) {
                                                                unsafe { * = JS_SetPropertyStr(ctx, sel, "onerror", ecf); }
                                                            } else {
                                                                JS_FreeValue(ctx, ecf);
                                                            }
                                                        }
                                                    }
                                                }
                                                JS_FreeValue(ctx, se_err);
                                                src_val = sv;
                                                has_src = true;
                                                JS_FreeValue(ctx, sel);
                                                break;
                                            }
                                        }
                                        JS_FreeValue(ctx, sv);
                                    }
                                    JS_FreeValue(ctx, sel);
                                }
                            }
                            JS_FreeValue(ctx, sources);
                        }
                        if (has_src) {
                            let margs: [2]JSValue = [mel, src_val];
                            const mr = unsafe { JS_Call(ctx, trig_fn, g, 2, @ptrCast(&margs[0])) };
                            if (jsIsException(mr)) wldClearExc(ctx) else JS_FreeValue(ctx, mr);
                        }
                        JS_FreeValue(ctx, src_val);
                    }
                    JS_FreeValue(ctx, mel);
                }
            }
            JS_FreeValue(ctx, media_els);
        }
        if (jsIsException(trig_fn)) wldClearExc(ctx) else JS_FreeValue(ctx, trig_fn);
    }

    // 12. iframe, frame connection
    if (has_doc) {
        const on_iframe = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_on_iframe_connected") };
        if (JS_IsFunction(ctx, on_iframe)) {
            const fr_arg = jsNewString(ctx, "iframe, frame");
            const iframes = wldCallMethod1(ctx, doc, "querySelectorAll", fr_arg);
            JS_FreeValue(ctx, fr_arg);
            if (wldIsObj(iframes)) {
                const len = @as(u32, @intFromFloat(@max(0.0, wldGetPropF64(ctx, iframes, "length", 0.0))));
                let i: u32 = 0;
                while (i < len) : (i += 1) {
                    const f = JS_GetPropertyUint32(ctx, iframes, i);
                    if (wldIsObj(f)) {
                        const load_v = wldGetAttr(ctx, f, "loading");
                        const la = if (!jsIsNull(load_v) && !jsIsUndefined(load_v)) wldToSliceLower(ctx, alloc, load_v) else unsafe { alloc.dupe(u8, "") catch unreachable };
                        JS_FreeValue(ctx, load_v);
                        if (std.mem.eql(u8, la, "lazy")) {
                            if (!wldGetPropBool(ctx, f, "_lazyDeferred") && !wldGetPropBool(ctx, f, "_navSeq")) {
                                let args: [1]JSValue = [f];
                                const r = unsafe { JS_Call(ctx, on_iframe, g, 1, @ptrCast(&args[0])) };
                                if (jsIsException(r)) wldClearExc(ctx); else JS_FreeValue(ctx, r);
                            }
                        } else if (!wldGetPropBool(ctx, f, "_navSeq")) {
                            let args: [1]JSValue = [f];
                            const r = unsafe { JS_Call(ctx, on_iframe, g, 1, @ptrCast(&args[0])) };
                            if (jsIsException(r)) wldClearExc(ctx); else JS_FreeValue(ctx, r);
                        }
                        unsafe { alloc.free(la); }
                    }
                    JS_FreeValue(ctx, f);
                }
            }
            JS_FreeValue(ctx, iframes);
        }
        JS_FreeValue(ctx, on_iframe);
        const chk_lazy = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_checkLazyIframes") };
        if (JS_IsFunction(ctx, chk_lazy)) {
            const r = unsafe { JS_Call(ctx, chk_lazy, g, 0, @ptrCast(&chk_lazy)) };
            if (jsIsException(r)) wldClearExc(ctx); else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, chk_lazy);
    }

    // 9 & 10. window load & pageshow (delay if eager non-slow images/iframes are still loading)
    if (has_doc && (wldHasPendingEagerImages(ctx, doc, alloc) || wldHasPendingEagerIframes(ctx, doc, alloc))) {
        const st_fn = unsafe { JS_GetPropertyStr(ctx, g, "setTimeout") };
        const poll_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_pollWindowLoad") };
        defer JS_FreeValue(ctx, st_fn);
        defer JS_FreeValue(ctx, poll_fn);
        if (JS_IsFunction(ctx, st_fn) && JS_IsFunction(ctx, poll_fn)) {
            unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_windowLoadPollCount", jsInt(0)); }
            let st_args: [2]JSValue = [poll_fn, jsInt(10)];
            const tid = unsafe { JS_Call(ctx, st_fn, g, 2, @ptrCast(&st_args[0])) };
            if (jsIsException(tid)) wldClearExc(ctx); else JS_FreeValue(ctx, tid);
            return;
        }
    }
    wldDispatchWindowLoadAndPageshow(ctx, g, doc, has_doc);
}

@c fn qjs_wld_flush_deferred_lifecycle(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const pending = wldGetPropBool(ctx, g, "__capsurf_deferredLifecyclePending");
    const queue_pending = wldGetPropBool(ctx, g, "__capsurf_written_script_queue_pending");
    if (pending && !queue_pending) {
        unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_deferredLifecyclePending", jsBool(false)); }
        wldDispatchLifecycleNow(ctx, g);
    }
    return jsUndefined();
}

@c fn qjs_wld_dispatch_lifecycle(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (wldGetPropBool(ctx, g, "__capsurf_written_script_queue_pending")) {
        unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_deferredLifecyclePending", jsBool(true)); }
        return jsUndefined();
    }
    wldDispatchLifecycleNow(ctx, g);
    return jsUndefined();
}

fn wldDispatchScrollPair(ctx: *JSContext, g: JSValue, ev_name: []const u8) {
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return;

    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    let win = unsafe { JS_GetPropertyStr(ctx, g, "window") };
    if (!wldIsObj(win)) {
        JS_FreeValue(ctx, win);
        win = JS_DupValue(ctx, g);
    }
    defer JS_FreeValue(ctx, win);

    if (wldIsObj(doc)) {
        const init_obj = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true)); }
        unsafe { * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false)); }
        let args: [2]JSValue = [jsNewString(ctx, ev_name), init_obj];
        const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
        if (jsIsException(ev)) {
            wldClearExc(ctx);
        } else {
            if (wldIsObj(ev)) {
                unsafe { * = JS_SetPropertyStr(ctx, ev, "_isTrusted", jsBool(true)); }
                wldDispatchTrusted(ctx, g, doc, ev);
            }
            JS_FreeValue(ctx, ev);
        }
    } else if (wldIsObj(win)) {
        const init_obj = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(false)); }
        unsafe { * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false)); }
        let args: [2]JSValue = [jsNewString(ctx, ev_name), init_obj];
        const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
        if (jsIsException(ev)) {
            wldClearExc(ctx);
        } else {
            if (wldIsObj(ev)) {
                unsafe { * = JS_SetPropertyStr(ctx, ev, "_isTrusted", jsBool(true)); }
                wldDispatchTrusted(ctx, g, win, ev);
            }
            JS_FreeValue(ctx, ev);
        }
    }
}

@c fn qjs_wld_scroll_timer_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_windowScrollTimer", jsNull()); }
    wldDispatchScrollPair(ctx, g, "scroll");
    return jsUndefined();
}

@c fn qjs_wld_scrollend_timer_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_windowScrollendTimer", jsNull()); }
    wldDispatchScrollPair(ctx, g, "scrollend");
    return jsUndefined();
}

fn wldTriggerWindowScrollEvents(ctx: *JSContext, g: JSValue) {
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    const has_ev = JS_IsFunction(ctx, ev_ctor);
    JS_FreeValue(ctx, ev_ctor);
    if (!has_ev) return;

    const set_to = unsafe { JS_GetPropertyStr(ctx, g, "setTimeout") };
    defer JS_FreeValue(ctx, set_to);
    if (!JS_IsFunction(ctx, set_to)) return;

    wldDispatchScrollPair(ctx, g, "scroll");

    const cur_end = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_windowScrollendTimer") };
    if (!jsIsUndefined(cur_end) && !jsIsNull(cur_end) && jsToBool(ctx, cur_end)) {
        const clr = unsafe { JS_GetPropertyStr(ctx, g, "clearTimeout") };
        if (JS_IsFunction(ctx, clr)) {
            let cargs: [1]JSValue = [cur_end];
            const cr = unsafe { JS_Call(ctx, clr, g, 1, @ptrCast(&cargs[0])) };
            if (jsIsException(cr)) wldClearExc(ctx); else JS_FreeValue(ctx, cr);
        }
        JS_FreeValue(ctx, clr);
    }
    JS_FreeValue(ctx, cur_end);

    const cb2 = unsafe { JS_NewCFunction2(ctx, qjs_wld_scrollend_timer_cb, "scrollendTimer", 0, JS_CFUNC_generic, 0) };
    let args2: [2]JSValue = [cb2, jsInt(0)];
    const tid2 = unsafe { JS_Call(ctx, set_to, g, 2, @ptrCast(&args2[0])) };
    JS_FreeValue(ctx, cb2);
    if (jsIsException(tid2)) {
        wldClearExc(ctx);
    } else {
        unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_windowScrollendTimer", tid2); }
    }
}

@c fn qjs_wld_trigger_window_scroll(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    wldTriggerWindowScrollEvents(ctx, g);
    return jsUndefined();
}

fn wldValidateScrollArgs(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): bool {
    if (argc == 1) {
        const a0 = unsafe { argv[0] };
        if (!jsIsUndefined(a0) && !jsIsNull(a0) && !wldIsObj(a0)) {
            * = webidlThrowTypeError(ctx, "Failed to execute 'scroll': parameter 1 is not of type 'ScrollToOptions'.");
            return false;
        }
    }
    if (argc == 1) {
        const a0 = unsafe { argv[0] };
        if (wldIsObj(a0)) {
            const bv = unsafe { JS_GetPropertyStr(ctx, a0, "behavior") };
            defer JS_FreeValue(ctx, bv);
            if (jsIsException(bv)) return false;
            if (!jsIsUndefined(bv)) {
                const alloc = std.heap.c_allocator;
                const bs = wldToSlice(ctx, alloc, bv);
                defer unsafe { alloc.free(bs); }
                if (!std.mem.eql(u8, bs, "auto") && !std.mem.eql(u8, bs, "instant") && !std.mem.eql(u8, bs, "smooth")) {
                    * = webidlThrowTypeError(ctx, "Failed to execute 'scroll': The provided value is not a valid enum value of type ScrollBehavior.");
                    return false;
                }
            }
        }
    }
    return true;
}

fn wldParseScrollXYWithDefaults(ctx: *JSContext, argc: i32, argv: [*]const JSValue!, def_x: f64, def_y: f64): [2]f64 {
    let tx: f64 = def_x;
    let ty: f64 = def_y;
    if (argc == 1) {
        const a0 = unsafe { argv[0] };
        if (wldIsObj(a0)) {
            const lv = unsafe { JS_GetPropertyStr(ctx, a0, "left") };
            if (!jsIsUndefined(lv)) {
                tx = wldToF64OrZero(ctx, lv);
            } else {
                const xv = unsafe { JS_GetPropertyStr(ctx, a0, "x") };
                if (!jsIsUndefined(xv)) tx = wldToF64OrZero(ctx, xv);
                JS_FreeValue(ctx, xv);
            }
            JS_FreeValue(ctx, lv);

            const tv = unsafe { JS_GetPropertyStr(ctx, a0, "top") };
            if (!jsIsUndefined(tv)) {
                ty = wldToF64OrZero(ctx, tv);
            } else {
                const yv = unsafe { JS_GetPropertyStr(ctx, a0, "y") };
                if (!jsIsUndefined(yv)) ty = wldToF64OrZero(ctx, yv);
                JS_FreeValue(ctx, yv);
            }
            JS_FreeValue(ctx, tv);
        }
    } else if (argc >= 2) {
        tx = wldToF64OrZero(ctx, unsafe { argv[0] });
        ty = wldToF64OrZero(ctx, unsafe { argv[1] });
    }
    let out: [2]f64 = [tx, ty];
    return out;
}

fn wldApplyScrollTo(ctx: *JSContext, g: JSValue, raw_x: f64, raw_y: f64) {
    let target_x = if (std.math.isNan(raw_x)) 0.0 else raw_x;
    let target_y = if (std.math.isNan(raw_y)) 0.0 else raw_y;

    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    const de = if (wldIsObj(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") } else jsNull();
    defer JS_FreeValue(ctx, de);

    let vw = wldGetPropF64(ctx, g, "innerWidth", 0.0);
    if (vw == 0.0) vw = 1280.0;
    let vh = wldGetPropF64(ctx, g, "innerHeight", 0.0);
    if (vh == 0.0) vh = 720.0;

    let max_x = @max(0.0, target_x);
    let max_y = @max(0.0, target_y);
    if (wldIsObj(de)) {
        if (target_x > 0.0) {
            const sw = wldGetPropF64(ctx, de, "scrollWidth", vw);
            max_x = @max(0.0, (if (sw == 0.0) vw else sw) - vw);
        }
        if (target_y > 0.0) {
            const sh = wldGetPropF64(ctx, de, "scrollHeight", vh);
            max_y = @max(0.0, (if (sh == 0.0) vh else sh) - vh);
        }
    }
    target_x = @max(0.0, @min(target_x, max_x));
    target_y = @max(0.0, @min(target_y, max_y));

    const prev_x = wldGetPropF64(ctx, g, "scrollX", 0.0);
    const prev_y = wldGetPropF64(ctx, g, "scrollY", 0.0);

    wldSetGlobalBoth(ctx, g, "pageXOffset", jsFloat(target_x));
    wldSetGlobalBoth(ctx, g, "scrollX", jsFloat(target_x));
    wldSetGlobalBoth(ctx, g, "_scrollY", jsFloat(target_y));
    wldSetGlobalBoth(ctx, g, "pageYOffset", jsFloat(target_y));
    wldSetGlobalBoth(ctx, g, "scrollY", jsFloat(target_y));

    if (wldIsObj(de)) {
        unsafe { * = JS_SetPropertyStr(ctx, de, "_scrollLeft", jsFloat(target_x)); }
        unsafe { * = JS_SetPropertyStr(ctx, de, "_scrollTop", jsFloat(target_y)); }
    }
    if (prev_x != target_x || prev_y != target_y) {
        wldTriggerWindowScrollEvents(ctx, g);
    }
}

fn wldPromiseReject(ctx: *JSContext, g: JSValue, err_val: JSValue): JSValue {
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, p_ctor);
    const rej_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "reject") };
    defer JS_FreeValue(ctx, rej_fn);
    if (!JS_IsFunction(ctx, rej_fn)) return jsException();
    let args: [1]JSValue = [err_val];
    return unsafe { JS_Call(ctx, rej_fn, p_ctor, 1, @ptrCast(&args[0])) };
}

@tls let g_wld_in_clamp_scroll_y: bool = false;

@c fn qjs_wld_scroll_y_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let sy = wldGetPropF64(ctx, g, "_scrollY", 0.0);
    if (sy <= 0.0) return jsFloat(0.0);
    if (g_wld_in_clamp_scroll_y) return jsFloat(sy);
    g_wld_in_clamp_scroll_y = true;
    defer { g_wld_in_clamp_scroll_y = false; }
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    if (wldIsObj(doc)) {
        const de = unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") };
        defer JS_FreeValue(ctx, de);
        if (wldIsObj(de)) {
            const sh = wldGetPropF64(ctx, de, "scrollHeight", 0.0);
            if (sh > 0.0) {
                let vh = wldGetPropF64(ctx, g, "innerHeight", 0.0);
                if (vh == 0.0) vh = 720.0;
                const max_y = @max(0.0, sh - vh);
                if (sy > max_y) {
                    sy = max_y;
                    wldSetGlobalBoth(ctx, g, "_scrollY", jsFloat(max_y));
                }
            }
        }
    }
    return jsFloat(sy);
}

@c fn qjs_wld_scroll_y_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const val = if (argc >= 1) unsafe { argv[0] } else jsFloat(0.0);
    const sy = wldToF64OrZero(ctx, val);
    wldSetGlobalBoth(ctx, g, "_scrollY", jsFloat(sy));
    return jsUndefined();
}

@c fn qjs_wld_scroll_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (!wldValidateScrollArgs(ctx, argc, argv)) {
        const exc = JS_GetException(ctx);
        defer JS_FreeValue(ctx, exc);
        return wldPromiseReject(ctx, g, exc);
    }
    const cur_x = wldGetPropF64(ctx, g, "scrollX", 0.0);
    const cur_y = wldGetPropF64(ctx, g, "scrollY", 0.0);
    const xy = wldParseScrollXYWithDefaults(ctx, argc, argv, cur_x, cur_y);
    wldApplyScrollTo(ctx, g, xy[0], xy[1]);
    return jsUndefined();
}

@c fn qjs_wld_scroll_by(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (!wldValidateScrollArgs(ctx, argc, argv)) {
        const exc = JS_GetException(ctx);
        defer JS_FreeValue(ctx, exc);
        return wldPromiseReject(ctx, g, exc);
    }
    const dxy = wldParseScrollXYWithDefaults(ctx, argc, argv, 0.0, 0.0);
    const cur_x = wldGetPropF64(ctx, g, "scrollX", 0.0);
    const cur_y = wldGetPropF64(ctx, g, "scrollY", 0.0);
    wldApplyScrollTo(ctx, g, cur_x + dxy[0], cur_y + dxy[1]);
    return jsUndefined();
}

// ============================================================================
// Section 10.5: DocumentType, Document Constructor & WHATWG Document Members
// ============================================================================

fn wldDefineReadonlyGetterNamed(
    ctx: *JSContext,
    obj: JSValue,
    prop_name: [*:0]const u8,
    fn_name: [*:0]const u8,
    getter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    flags: i32,
) {
    const atom = JS_NewAtom(ctx, prop_name);
    defer JS_FreeAtom(ctx, atom);
    const g_fn = unsafe { JS_NewCFunction2(ctx, getter, fn_name, 0, JS_CFUNC_generic, 0) };
    * = JS_DefinePropertyGetSet(ctx, obj, atom, g_fn, jsUndefined(), flags);
}

fn wldRequireDoctypeBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!wldIsObj(this_val)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const dt_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DocumentType") };
    defer JS_FreeValue(ctx, dt_ctor);
    if (!JS_IsFunction(ctx, dt_ctor)) return false;
    const dt_proto = unsafe { JS_GetPropertyStr(ctx, dt_ctor, "prototype") };
    defer JS_FreeValue(ctx, dt_proto);
    if (wldSameObj(this_val, dt_proto)) return false;
    return unsafe { JS_IsInstanceOf(ctx, this_val, dt_ctor) } == 1;
}

fn wldCreateDoctypeInstance(ctx: *JSContext, g: JSValue, name_v: JSValue, pub_v: JSValue, sys_v: JSValue): JSValue {
    const dt_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DocumentType") };
    let proto = if (wldIsObj(dt_ctor) || JS_IsFunction(ctx, dt_ctor)) unsafe { JS_GetPropertyStr(ctx, dt_ctor, "prototype") } else JS_NewObject(ctx);
    JS_FreeValue(ctx, dt_ctor);
    if (!wldIsObj(proto)) {
        JS_FreeValue(ctx, proto);
        proto = JS_NewObject(ctx);
    }
    const inst = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, inst, proto);
    JS_FreeValue(ctx, proto);

    const node_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Node") };
    if (JS_IsFunction(ctx, node_ctor)) {
        const call_fn = unsafe { JS_GetPropertyStr(ctx, node_ctor, "call") };
        if (JS_IsFunction(ctx, call_fn)) {
            let cargs: [1]JSValue = [inst];
            const cr = unsafe { JS_Call(ctx, call_fn, node_ctor, 1, @ptrCast(&cargs[0])) };
            if (jsIsException(cr)) wldClearExc(ctx); else JS_FreeValue(ctx, cr);
        }
        JS_FreeValue(ctx, call_fn);
    }

    let nt_val: i32 = 10;
    if (wldIsObj(node_ctor)) {
        const dtn = unsafe { JS_GetPropertyStr(ctx, node_ctor, "DOCUMENT_TYPE_NODE") };
        const n = @as(i32, @intFromFloat(wldToF64OrZero(ctx, dtn)));
        if (n != 0) nt_val = n;
        JS_FreeValue(ctx, dtn);
    }
    JS_FreeValue(ctx, node_ctor);

    unsafe { * = JS_DefinePropertyValueStr(ctx, inst, "_dtName", JS_DupValue(ctx, name_v), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, inst, "_dtPublicId", JS_DupValue(ctx, pub_v), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, inst, "_dtSystemId", JS_DupValue(ctx, sys_v), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, inst, "nodeName", JS_DupValue(ctx, name_v), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, inst, "nodeType", jsInt(nt_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, inst, "_parentNode", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    return inst;
}

@c fn qjs_wld_doctype_name_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDoctypeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_dtName") };
    if (v.tag == JS_TAG_STRING) return v;
    JS_FreeValue(ctx, v);
    const nn = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeName") };
    if (nn.tag == JS_TAG_STRING) return nn;
    JS_FreeValue(ctx, nn);
    return jsNewString(ctx, "");
}

@c fn qjs_wld_doctype_publicid_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDoctypeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_dtPublicId") };
    if (v.tag == JS_TAG_STRING) return v;
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "");
}

@c fn qjs_wld_doctype_systemid_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDoctypeBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_dtSystemId") };
    if (v.tag == JS_TAG_STRING) return v;
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "");
}

@c fn qjs_wld_doctype_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_wld_doctype_textcontent_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsNull();
}

@c fn qjs_wld_noop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsUndefined();
}

@c fn qjs_wld_doc_location_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const main_doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, main_doc);
    if (!wldSameObj(this_val, main_doc)) return jsNull();
    const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
    if (jsIsUndefined(loc)) {
        JS_FreeValue(ctx, loc);
        return jsNull();
    }
    return loc;
}

@c fn qjs_wld_doc_location_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const main_doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, main_doc);
    if (!wldSameObj(this_val, main_doc) || argc < 1) return jsUndefined();
    const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
    defer JS_FreeValue(ctx, loc);
    if (wldIsObj(loc)) {
        unsafe { * = JS_SetPropertyStr(ctx, loc, "href", JS_DupValue(ctx, unsafe { argv[0] })); }
    }
    return jsUndefined();
}

fn wldDefineDocLocation(ctx: *JSContext, g: JSValue, target_doc: JSValue) {
    if (!wldIsObj(target_doc) && !JS_IsFunction(ctx, target_doc)) return;
    const desc = wldGetOwnDesc(ctx, g, target_doc, "location");
    let should_def = jsIsUndefined(desc) || jsIsNull(desc);
    if (!should_def && wldIsObj(desc)) {
        should_def = wldGetPropBool(ctx, desc, "configurable");
    }
    JS_FreeValue(ctx, desc);
    if (should_def) {
        let g_fn = unsafe { JS_GetPropertyStr(ctx, g, "__wld_doc_loc_get") };
        if (!JS_IsFunction(ctx, g_fn)) {
            JS_FreeValue(ctx, g_fn);
            g_fn = unsafe { JS_NewCFunction2(ctx, qjs_wld_doc_location_get, "get location", 0, JS_CFUNC_generic, 0) };
            wldMarkNative(ctx, g, g_fn, "get location");
            unsafe { * = JS_DefinePropertyValueStr(ctx, g, "__wld_doc_loc_get", JS_DupValue(ctx, g_fn), 0); }
        }
        let s_fn = unsafe { JS_GetPropertyStr(ctx, g, "__wld_doc_loc_set") };
        if (!JS_IsFunction(ctx, s_fn)) {
            JS_FreeValue(ctx, s_fn);
            s_fn = unsafe { JS_NewCFunction2(ctx, qjs_wld_doc_location_set, "set location", 1, JS_CFUNC_generic, 0) };
            wldMarkNative(ctx, g, s_fn, "set location");
            unsafe { * = JS_DefinePropertyValueStr(ctx, g, "__wld_doc_loc_set", JS_DupValue(ctx, s_fn), 0); }
        }
        const atom = JS_NewAtom(ctx, "location");
        defer JS_FreeAtom(ctx, atom);
        * = JS_DefinePropertyGetSet(ctx, target_doc, atom, g_fn, s_fn, JS_PROP_ENUMERABLE);
    }
}

@c fn qjs_wld_doc_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    let proto = if (wldIsObj(new_target)) unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") } else jsUndefined();
    if (!wldIsObj(proto)) {
        JS_FreeValue(ctx, proto);
        const dc = unsafe { JS_GetPropertyStr(ctx, g, "Document") };
        proto = if (wldIsObj(dc)) unsafe { JS_GetPropertyStr(ctx, dc, "prototype") } else JS_NewObject(ctx);
        JS_FreeValue(ctx, dc);
    }
    const inst = JS_NewObject(ctx);
    if (wldIsObj(proto)) * = JS_SetPrototype(ctx, inst, proto);
    JS_FreeValue(ctx, proto);

    const node_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Node") };
    if (JS_IsFunction(ctx, node_ctor)) {
        const call_fn = unsafe { JS_GetPropertyStr(ctx, node_ctor, "call") };
        if (JS_IsFunction(ctx, call_fn)) {
            let cargs: [1]JSValue = [inst];
            const cr = unsafe { JS_Call(ctx, call_fn, node_ctor, 1, @ptrCast(&cargs[0])) };
            if (jsIsException(cr)) wldClearExc(ctx); else JS_FreeValue(ctx, cr);
        }
        JS_FreeValue(ctx, call_fn);
    }
    JS_FreeValue(ctx, node_ctor);

    unsafe { * = JS_SetPropertyStr(ctx, inst, "_nid", jsInt(0)); }
    unsafe { * = JS_SetPropertyStr(ctx, inst, "_isJsDocument", jsBool(true)); }
    unsafe { * = JS_SetPropertyStr(ctx, inst, "_children", JS_NewArray(ctx)); }

    const nt = unsafe { JS_GetPropertyStr(ctx, inst, "nodeType") };
    const nt_i = @as(i32, @intFromFloat(wldToF64OrZero(ctx, nt)));
    JS_FreeValue(ctx, nt);
    if (nt_i != 9) unsafe { * = JS_DefinePropertyValueStr(ctx, inst, "nodeType", jsInt(9), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }

    const nn = unsafe { JS_GetPropertyStr(ctx, inst, "nodeName") };
    let is_doc_name = false;
    if (nn.tag == JS_TAG_STRING) {
        const s = wldToSlice(ctx, std.heap.c_allocator, nn);
        is_doc_name = std.mem.eql(u8, s, "#document");
        unsafe { std.heap.c_allocator.free(s); }
    }
    JS_FreeValue(ctx, nn);
    if (!is_doc_name) unsafe { * = JS_DefinePropertyValueStr(ctx, inst, "nodeName", jsNewString(ctx, "#document"), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }

    const ct = unsafe { JS_GetPropertyStr(ctx, inst, "contentType") };
    if (jsIsUndefined(ct)) unsafe { * = JS_DefinePropertyValueStr(ctx, inst, "contentType", jsNewString(ctx, "application/xml"), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    JS_FreeValue(ctx, ct);

    const url_v = unsafe { JS_GetPropertyStr(ctx, inst, "URL") };
    if (jsIsUndefined(url_v)) unsafe { * = JS_DefinePropertyValueStr(ctx, inst, "URL", jsNewString(ctx, "about:blank"), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    JS_FreeValue(ctx, url_v);

    const rs = unsafe { JS_GetPropertyStr(ctx, inst, "readyState") };
    if (jsIsUndefined(rs)) unsafe { * = JS_DefinePropertyValueStr(ctx, inst, "readyState", jsNewString(ctx, "complete"), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    JS_FreeValue(ctx, rs);

    wldDefineDocLocation(ctx, g, inst);
    return inst;
}

@c fn qjs_wld_wrapped_doc_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const orig_ctor = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_origDocumentCtor") };
    defer JS_FreeValue(ctx, orig_ctor);
    let d_a: [1]JSValue = [jsUndefined()];
    const target = if (jsIsUndefined(new_target)) orig_ctor else new_target;
    const inst = unsafe { JS_CallConstructor2(ctx, orig_ctor, target, 0, @ptrCast(&d_a[0])) };
    if (jsIsException(inst)) return inst;
    if (wldIsObj(inst) && !wldGetPropBool(ctx, inst, "_nid")) {
        unsafe { * = JS_SetPropertyStr(ctx, inst, "_isJsDocument", jsBool(true)); }
    }
    wldDefineDocLocation(ctx, g, inst);
    return inst;
}

@c fn qjs_wld_dt_next_sibling_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const doc_ref = unsafe { func_data[0] };
    const de = unsafe { JS_GetPropertyStr(ctx, doc_ref, "documentElement") };
    if (wldIsObj(de)) return de;
    JS_FreeValue(ctx, de);
    return jsNull();
}

@c fn qjs_wld_doc_doctype_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const cached = unsafe { JS_GetPropertyStr(ctx, this_val, "_doctype") };
    if (!jsIsUndefined(cached)) return cached;
    JS_FreeValue(ctx, cached);

    if (wldGetPropBool(ctx, this_val, "_gettingDoctype")) return jsNull();
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_gettingDoctype", jsBool(true)); }
    defer unsafe { * = JS_SetPropertyStr(ctx, this_val, "_gettingDoctype", jsBool(false)); }

    if (wldGetPropBool(ctx, this_val, "_isJsDocument")) {
        const kids = unsafe { JS_GetPropertyStr(ctx, this_val, "_children") };
        defer JS_FreeValue(ctx, kids);
        if (wldIsObj(kids)) {
            const len = @as(u32, @intFromFloat(@max(0.0, wldGetPropF64(ctx, kids, "length", 0.0))));
            let i: u32 = 0;
            while (i < len) : (i += 1) {
                const k = JS_GetPropertyUint32(ctx, kids, i);
                if (wldIsObj(k)) {
                    const nt = @as(i32, @intFromFloat(wldGetPropF64(ctx, k, "nodeType", 0.0)));
                    if (nt == 10) return k;
                }
                JS_FreeValue(ctx, k);
            }
        }
        return jsNull();
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    const dt_info = unsafe { JS_GetPropertyStr(ctx, this_val, "_doctypeInfo") };
    defer JS_FreeValue(ctx, dt_info);
    if (jsIsNull(dt_info)) {
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "_doctype", jsNull()); }
        return jsNull();
    }
    if (wldIsObj(dt_info)) {
        const dt_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DocumentType") };
        defer JS_FreeValue(ctx, dt_ctor);
        if (JS_IsFunction(ctx, dt_ctor)) {
            let dt_name = unsafe { JS_GetPropertyStr(ctx, dt_info, "name") };
            if (dt_name.tag != JS_TAG_STRING) {
                JS_FreeValue(ctx, dt_name);
                dt_name = jsNewString(ctx, "");
            }
            let dt_pub = unsafe { JS_GetPropertyStr(ctx, dt_info, "publicId") };
            if (dt_pub.tag != JS_TAG_STRING) {
                JS_FreeValue(ctx, dt_pub);
                dt_pub = jsNewString(ctx, "");
            }
            let dt_sys = unsafe { JS_GetPropertyStr(ctx, dt_info, "systemId") };
            if (dt_sys.tag != JS_TAG_STRING) {
                JS_FreeValue(ctx, dt_sys);
                dt_sys = jsNewString(ctx, "");
            }
            const dt = wldCreateDoctypeInstance(ctx, g, dt_name, dt_pub, dt_sys);
            JS_FreeValue(ctx, dt_name);
            JS_FreeValue(ctx, dt_pub);
            JS_FreeValue(ctx, dt_sys);
            if (jsIsException(dt)) {
                wldClearExc(ctx);
                return jsNull();
            }
            if (wldIsObj(dt)) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, dt, "parentNode", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                unsafe { * = JS_DefinePropertyValueStr(ctx, dt, "ownerDocument", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                unsafe { * = JS_DefinePropertyValueStr(ctx, dt, "previousSibling", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                let ns_data: [1]JSValue = [this_val];
                const ns_g = unsafe { JS_NewCFunctionData2(ctx, qjs_wld_dt_next_sibling_get, "get nextSibling", 0, 0, 1, @ptrCast(&ns_data[0])) };
                const ns_atom = JS_NewAtom(ctx, "nextSibling");
                unsafe { * = JS_DefinePropertyGetSet(ctx, dt, ns_atom, ns_g, jsUndefined(), JS_PROP_CONFIGURABLE); }
                JS_FreeAtom(ctx, ns_atom);
                unsafe { * = JS_SetPropertyStr(ctx, this_val, "_doctype", JS_DupValue(ctx, dt)); }
            }
            return dt;
        }
    }

    const main_doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    const is_main = wldSameObj(this_val, main_doc);
    JS_FreeValue(ctx, main_doc);

    let is_html_doc = is_main;
    if (!is_html_doc) {
        const de = unsafe { JS_GetPropertyStr(ctx, this_val, "documentElement") };
        if (wldIsObj(de)) {
            const tn = unsafe { JS_GetPropertyStr(ctx, de, "tagName") };
            if (!jsIsUndefined(tn) && !jsIsNull(tn)) {
                const ts = wldToSliceLower(ctx, std.heap.c_allocator, tn);
                is_html_doc = std.mem.eql(u8, ts, "html");
                unsafe { std.heap.c_allocator.free(ts); }
            }
            JS_FreeValue(ctx, tn);
        }
        JS_FreeValue(ctx, de);
    }

    if (is_html_doc) {
        const cm = unsafe { JS_GetPropertyStr(ctx, this_val, "compatMode") };
        let is_back = false;
        if (cm.tag == JS_TAG_STRING) {
            const cms = wldToSlice(ctx, std.heap.c_allocator, cm);
            is_back = std.mem.eql(u8, cms, "BackCompat");
            unsafe { std.heap.c_allocator.free(cms); }
        }
        JS_FreeValue(ctx, cm);
        if (is_back) {
            unsafe { * = JS_SetPropertyStr(ctx, this_val, "_doctype", jsNull()); }
            return jsNull();
        }
        const dt_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DocumentType") };
        defer JS_FreeValue(ctx, dt_ctor);
        if (JS_IsFunction(ctx, dt_ctor)) {
            const dt_n = jsNewString(ctx, "html");
            const dt_p = jsNewString(ctx, "");
            const dt_s = jsNewString(ctx, "");
            const dt = wldCreateDoctypeInstance(ctx, g, dt_n, dt_p, dt_s);
            JS_FreeValue(ctx, dt_n);
            JS_FreeValue(ctx, dt_p);
            JS_FreeValue(ctx, dt_s);
            if (jsIsException(dt)) {
                wldClearExc(ctx);
                return jsNull();
            }
            if (wldIsObj(dt)) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, dt, "parentNode", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                unsafe { * = JS_DefinePropertyValueStr(ctx, dt, "ownerDocument", JS_DupValue(ctx, this_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                unsafe { * = JS_DefinePropertyValueStr(ctx, dt, "previousSibling", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                let ns_data: [1]JSValue = [this_val];
                const ns_g = unsafe { JS_NewCFunctionData2(ctx, qjs_wld_dt_next_sibling_get, "get nextSibling", 0, 0, 1, @ptrCast(&ns_data[0])) };
                const ns_atom = JS_NewAtom(ctx, "nextSibling");
                unsafe { * = JS_DefinePropertyGetSet(ctx, dt, ns_atom, ns_g, jsUndefined(), JS_PROP_CONFIGURABLE); }
                JS_FreeAtom(ctx, ns_atom);
                unsafe { * = JS_SetPropertyStr(ctx, this_val, "_doctype", JS_DupValue(ctx, dt)); }
            }
            return dt;
        }
    }
    return jsNull();
}

@c fn qjs_wld_doc_priv_readystate_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return unsafe { JS_GetPropertyStr(ctx, this_val, "__capsurf_readyStateVal") };
}

@c fn qjs_wld_doc_priv_readystate_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const val = unsafe { argv[0] };
    const prev = unsafe { JS_GetPropertyStr(ctx, this_val, "__capsurf_readyStateVal") };
    defer JS_FreeValue(ctx, prev);
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "__capsurf_readyStateVal", JS_DupValue(ctx, val)); }

    if (val.tag == JS_TAG_STRING) {
        const alloc = std.heap.c_allocator;
        const vs = wldToSlice(ctx, alloc, val);
        const is_inter = std.mem.eql(u8, vs, "interactive");
        unsafe { alloc.free(vs); }
        if (is_inter) {
            let prev_inter = false;
            if (prev.tag == JS_TAG_STRING) {
                const ps = wldToSlice(ctx, alloc, prev);
                prev_inter = std.mem.eql(u8, ps, "interactive");
                unsafe { alloc.free(ps); }
            }
            if (!prev_inter) {
                const g = JS_GetGlobalObject(ctx);
                const main_doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
                if (wldSameObj(this_val, main_doc)) {
                    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_hostInteractivePendingDCL", jsBool(true)); }
                }
                JS_FreeValue(ctx, main_doc);
                JS_FreeValue(ctx, g);
            }
        }
    }
    return jsUndefined();
}

fn wldRequireDocBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!wldIsObj(this_val)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (wldHasOwnDesc(ctx, g, this_val, "constructor")) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        wldClearExc(ctx);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    const nt_i = @as(i32, @intFromFloat(wldToF64OrZero(ctx, nt_v)));
    JS_FreeValue(ctx, nt_v);
    return nt_i == 9;
}

@c fn qjs_wld_doc_currentscript_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_currentScript") };
    if (jsIsUndefined(v) || jsIsNull(v) || !jsToBool(ctx, v)) {
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

@c fn qjs_wld_doc_referrer_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_referrer") };
    if (!jsIsUndefined(v)) return v;
    JS_FreeValue(ctx, v);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const gr = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_documentReferrer") };
    if (!jsIsUndefined(gr) && !jsIsNull(gr)) return gr;
    JS_FreeValue(ctx, gr);
    return jsNewString(ctx, "");
}

@c fn qjs_wld_doc_stylesheets_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let fn_v = unsafe { JS_GetPropertyStr(ctx, g, "getOrCreateStyleSheetList") };
    if (!JS_IsFunction(ctx, fn_v)) {
        JS_FreeValue(ctx, fn_v);
        const gt = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
        if (wldIsObj(gt)) fn_v = unsafe { JS_GetPropertyStr(ctx, gt, "getOrCreateStyleSheetList") };
        JS_FreeValue(ctx, gt);
    }
    defer JS_FreeValue(ctx, fn_v);
    if (JS_IsFunction(ctx, fn_v)) {
        let args: [1]JSValue = [this_val];
        const r = unsafe { JS_Call(ctx, fn_v, g, 1, @ptrCast(&args[0])) };
        if (!jsIsException(r)) return r;
        wldClearExc(ctx);
    }
    return JS_NewArray(ctx);
}

@c fn qjs_wld_doc_baseuri_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_v = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_computeDocumentBaseURI") };
    defer JS_FreeValue(ctx, fn_v);
    if (JS_IsFunction(ctx, fn_v)) {
        let args: [1]JSValue = [this_val];
        const r = unsafe { JS_Call(ctx, fn_v, g, 1, @ptrCast(&args[0])) };
        if (!jsIsException(r)) return r;
        wldClearExc(ctx);
    }
    const url_v = unsafe { JS_GetPropertyStr(ctx, this_val, "URL") };
    if (!jsIsUndefined(url_v) && !jsIsNull(url_v) && jsToBool(ctx, url_v)) return url_v;
    JS_FreeValue(ctx, url_v);
    const duri = unsafe { JS_GetPropertyStr(ctx, this_val, "documentURI") };
    if (!jsIsUndefined(duri) && !jsIsNull(duri) && jsToBool(ctx, duri)) return duri;
    JS_FreeValue(ctx, duri);
    return jsNewString(ctx, "about:blank");
}

@c fn qjs_wld_doc_title_set_wrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_set = unsafe { func_data[0] };
    if (JS_IsFunction(ctx, orig_set)) {
        const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
        let args: [1]JSValue = [arg0];
        const r = unsafe { JS_Call(ctx, orig_set, this_val, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_wld_doc_compatmode_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const alloc = std.heap.c_allocator;
    const ct = unsafe { JS_GetPropertyStr(ctx, this_val, "contentType") };
    if (!jsIsUndefined(ct) && !jsIsNull(ct) && jsToBool(ctx, ct)) {
        const cts = wldToSliceLower(ctx, alloc, ct);
        const not_html = !std.mem.eql(u8, cts, "text/html");
        unsafe { alloc.free(cts); }
        if (not_html) {
            JS_FreeValue(ctx, ct);
            return jsNewString(ctx, "CSS1Compat");
        }
    }
    JS_FreeValue(ctx, ct);

    const dt = unsafe { JS_GetPropertyStr(ctx, this_val, "doctype") };
    defer JS_FreeValue(ctx, dt);
    if (!wldIsObj(dt)) return jsNewString(ctx, "BackCompat");

    const dname = unsafe { JS_GetPropertyStr(ctx, dt, "name") };
    let is_html = false;
    if (!jsIsUndefined(dname) && !jsIsNull(dname)) {
        const dns = wldToSliceLower(ctx, alloc, dname);
        is_html = std.mem.eql(u8, dns, "html");
        unsafe { alloc.free(dns); }
    }
    JS_FreeValue(ctx, dname);
    return jsNewString(ctx, if (is_html) "CSS1Compat" else "BackCompat");
}

// ============================================================================
// WHATWG Encoding Standard Label Resolution & Query Encoding
// ============================================================================

struct EncEntry {
    label: []const u8;
    canon: []const u8;
}

const WLD_ENCODING_LABELS: [228]EncEntry = [
    // UTF-8 (6)
    EncEntry{ label: "unicode-1-1-utf-8", canon: "UTF-8" },
    EncEntry{ label: "unicode11utf8", canon: "UTF-8" },
    EncEntry{ label: "unicode20utf8", canon: "UTF-8" },
    EncEntry{ label: "utf-8", canon: "UTF-8" },
    EncEntry{ label: "utf8", canon: "UTF-8" },
    EncEntry{ label: "x-unicode20utf8", canon: "UTF-8" },
    // IBM866 (4)
    EncEntry{ label: "866", canon: "IBM866" },
    EncEntry{ label: "cp866", canon: "IBM866" },
    EncEntry{ label: "csibm866", canon: "IBM866" },
    EncEntry{ label: "ibm866", canon: "IBM866" },
    // ISO-8859-2 (9)
    EncEntry{ label: "csisolatin2", canon: "ISO-8859-2" },
    EncEntry{ label: "iso-8859-2", canon: "ISO-8859-2" },
    EncEntry{ label: "iso-ir-101", canon: "ISO-8859-2" },
    EncEntry{ label: "iso8859-2", canon: "ISO-8859-2" },
    EncEntry{ label: "iso88592", canon: "ISO-8859-2" },
    EncEntry{ label: "iso_8859-2", canon: "ISO-8859-2" },
    EncEntry{ label: "iso_8859-2:1987", canon: "ISO-8859-2" },
    EncEntry{ label: "l2", canon: "ISO-8859-2" },
    EncEntry{ label: "latin2", canon: "ISO-8859-2" },
    // ISO-8859-3 (9)
    EncEntry{ label: "csisolatin3", canon: "ISO-8859-3" },
    EncEntry{ label: "iso-8859-3", canon: "ISO-8859-3" },
    EncEntry{ label: "iso-ir-109", canon: "ISO-8859-3" },
    EncEntry{ label: "iso8859-3", canon: "ISO-8859-3" },
    EncEntry{ label: "iso88593", canon: "ISO-8859-3" },
    EncEntry{ label: "iso_8859-3", canon: "ISO-8859-3" },
    EncEntry{ label: "iso_8859-3:1988", canon: "ISO-8859-3" },
    EncEntry{ label: "l3", canon: "ISO-8859-3" },
    EncEntry{ label: "latin3", canon: "ISO-8859-3" },
    // ISO-8859-4 (9)
    EncEntry{ label: "csisolatin4", canon: "ISO-8859-4" },
    EncEntry{ label: "iso-8859-4", canon: "ISO-8859-4" },
    EncEntry{ label: "iso-ir-110", canon: "ISO-8859-4" },
    EncEntry{ label: "iso8859-4", canon: "ISO-8859-4" },
    EncEntry{ label: "iso88594", canon: "ISO-8859-4" },
    EncEntry{ label: "iso_8859-4", canon: "ISO-8859-4" },
    EncEntry{ label: "iso_8859-4:1988", canon: "ISO-8859-4" },
    EncEntry{ label: "l4", canon: "ISO-8859-4" },
    EncEntry{ label: "latin4", canon: "ISO-8859-4" },
    // ISO-8859-5 (8)
    EncEntry{ label: "csisolatincyrillic", canon: "ISO-8859-5" },
    EncEntry{ label: "cyrillic", canon: "ISO-8859-5" },
    EncEntry{ label: "iso-8859-5", canon: "ISO-8859-5" },
    EncEntry{ label: "iso-ir-144", canon: "ISO-8859-5" },
    EncEntry{ label: "iso8859-5", canon: "ISO-8859-5" },
    EncEntry{ label: "iso88595", canon: "ISO-8859-5" },
    EncEntry{ label: "iso_8859-5", canon: "ISO-8859-5" },
    EncEntry{ label: "iso_8859-5:1988", canon: "ISO-8859-5" },
    // ISO-8859-6 (14)
    EncEntry{ label: "arabic", canon: "ISO-8859-6" },
    EncEntry{ label: "asmo-708", canon: "ISO-8859-6" },
    EncEntry{ label: "csiso88596e", canon: "ISO-8859-6" },
    EncEntry{ label: "csiso88596i", canon: "ISO-8859-6" },
    EncEntry{ label: "csisolatinarabic", canon: "ISO-8859-6" },
    EncEntry{ label: "ecma-114", canon: "ISO-8859-6" },
    EncEntry{ label: "iso-8859-6", canon: "ISO-8859-6" },
    EncEntry{ label: "iso-8859-6-e", canon: "ISO-8859-6" },
    EncEntry{ label: "iso-8859-6-i", canon: "ISO-8859-6" },
    EncEntry{ label: "iso-ir-127", canon: "ISO-8859-6" },
    EncEntry{ label: "iso8859-6", canon: "ISO-8859-6" },
    EncEntry{ label: "iso88596", canon: "ISO-8859-6" },
    EncEntry{ label: "iso_8859-6", canon: "ISO-8859-6" },
    EncEntry{ label: "iso_8859-6:1987", canon: "ISO-8859-6" },
    // ISO-8859-7 (12)
    EncEntry{ label: "csisolatingreek", canon: "ISO-8859-7" },
    EncEntry{ label: "ecma-118", canon: "ISO-8859-7" },
    EncEntry{ label: "elot_928", canon: "ISO-8859-7" },
    EncEntry{ label: "greek", canon: "ISO-8859-7" },
    EncEntry{ label: "greek8", canon: "ISO-8859-7" },
    EncEntry{ label: "iso-8859-7", canon: "ISO-8859-7" },
    EncEntry{ label: "iso-ir-126", canon: "ISO-8859-7" },
    EncEntry{ label: "iso8859-7", canon: "ISO-8859-7" },
    EncEntry{ label: "iso88597", canon: "ISO-8859-7" },
    EncEntry{ label: "iso_8859-7", canon: "ISO-8859-7" },
    EncEntry{ label: "iso_8859-7:1987", canon: "ISO-8859-7" },
    EncEntry{ label: "sun_eu_greek", canon: "ISO-8859-7" },
    // ISO-8859-8 (11)
    EncEntry{ label: "csiso88598e", canon: "ISO-8859-8" },
    EncEntry{ label: "csisolatinhebrew", canon: "ISO-8859-8" },
    EncEntry{ label: "hebrew", canon: "ISO-8859-8" },
    EncEntry{ label: "iso-8859-8", canon: "ISO-8859-8" },
    EncEntry{ label: "iso-8859-8-e", canon: "ISO-8859-8" },
    EncEntry{ label: "iso-ir-138", canon: "ISO-8859-8" },
    EncEntry{ label: "iso8859-8", canon: "ISO-8859-8" },
    EncEntry{ label: "iso88598", canon: "ISO-8859-8" },
    EncEntry{ label: "iso_8859-8", canon: "ISO-8859-8" },
    EncEntry{ label: "iso_8859-8:1988", canon: "ISO-8859-8" },
    EncEntry{ label: "visual", canon: "ISO-8859-8" },
    // ISO-8859-8-I (3)
    EncEntry{ label: "csiso88598i", canon: "ISO-8859-8-I" },
    EncEntry{ label: "iso-8859-8-i", canon: "ISO-8859-8-I" },
    EncEntry{ label: "logical", canon: "ISO-8859-8-I" },
    // ISO-8859-10 (7)
    EncEntry{ label: "csisolatin6", canon: "ISO-8859-10" },
    EncEntry{ label: "iso-8859-10", canon: "ISO-8859-10" },
    EncEntry{ label: "iso-ir-157", canon: "ISO-8859-10" },
    EncEntry{ label: "iso8859-10", canon: "ISO-8859-10" },
    EncEntry{ label: "iso885910", canon: "ISO-8859-10" },
    EncEntry{ label: "l6", canon: "ISO-8859-10" },
    EncEntry{ label: "latin6", canon: "ISO-8859-10" },
    // ISO-8859-13 (3)
    EncEntry{ label: "iso-8859-13", canon: "ISO-8859-13" },
    EncEntry{ label: "iso8859-13", canon: "ISO-8859-13" },
    EncEntry{ label: "iso885913", canon: "ISO-8859-13" },
    // ISO-8859-14 (3)
    EncEntry{ label: "iso-8859-14", canon: "ISO-8859-14" },
    EncEntry{ label: "iso8859-14", canon: "ISO-8859-14" },
    EncEntry{ label: "iso885914", canon: "ISO-8859-14" },
    // ISO-8859-15 (6)
    EncEntry{ label: "csisolatin9", canon: "ISO-8859-15" },
    EncEntry{ label: "iso-8859-15", canon: "ISO-8859-15" },
    EncEntry{ label: "iso8859-15", canon: "ISO-8859-15" },
    EncEntry{ label: "iso885915", canon: "ISO-8859-15" },
    EncEntry{ label: "iso_8859-15", canon: "ISO-8859-15" },
    EncEntry{ label: "l9", canon: "ISO-8859-15" },
    // ISO-8859-16 (1)
    EncEntry{ label: "iso-8859-16", canon: "ISO-8859-16" },
    // KOI8-R (5)
    EncEntry{ label: "cskoi8r", canon: "KOI8-R" },
    EncEntry{ label: "koi", canon: "KOI8-R" },
    EncEntry{ label: "koi8", canon: "KOI8-R" },
    EncEntry{ label: "koi8-r", canon: "KOI8-R" },
    EncEntry{ label: "koi8_r", canon: "KOI8-R" },
    // KOI8-U (2)
    EncEntry{ label: "koi8-ru", canon: "KOI8-U" },
    EncEntry{ label: "koi8-u", canon: "KOI8-U" },
    // macintosh (4)
    EncEntry{ label: "csmacintosh", canon: "macintosh" },
    EncEntry{ label: "mac", canon: "macintosh" },
    EncEntry{ label: "macintosh", canon: "macintosh" },
    EncEntry{ label: "x-mac-roman", canon: "macintosh" },
    // windows-874 (6)
    EncEntry{ label: "dos-874", canon: "windows-874" },
    EncEntry{ label: "iso-8859-11", canon: "windows-874" },
    EncEntry{ label: "iso8859-11", canon: "windows-874" },
    EncEntry{ label: "iso885911", canon: "windows-874" },
    EncEntry{ label: "tis-620", canon: "windows-874" },
    EncEntry{ label: "windows-874", canon: "windows-874" },
    // windows-1250 (3)
    EncEntry{ label: "cp1250", canon: "windows-1250" },
    EncEntry{ label: "windows-1250", canon: "windows-1250" },
    EncEntry{ label: "x-cp1250", canon: "windows-1250" },
    // windows-1251 (3)
    EncEntry{ label: "cp1251", canon: "windows-1251" },
    EncEntry{ label: "windows-1251", canon: "windows-1251" },
    EncEntry{ label: "x-cp1251", canon: "windows-1251" },
    // windows-1252 (17)
    EncEntry{ label: "ansi_x3.4-1968", canon: "windows-1252" },
    EncEntry{ label: "ascii", canon: "windows-1252" },
    EncEntry{ label: "cp1252", canon: "windows-1252" },
    EncEntry{ label: "cp819", canon: "windows-1252" },
    EncEntry{ label: "csisolatin1", canon: "windows-1252" },
    EncEntry{ label: "ibm819", canon: "windows-1252" },
    EncEntry{ label: "iso-8859-1", canon: "windows-1252" },
    EncEntry{ label: "iso-ir-100", canon: "windows-1252" },
    EncEntry{ label: "iso8859-1", canon: "windows-1252" },
    EncEntry{ label: "iso88591", canon: "windows-1252" },
    EncEntry{ label: "iso_8859-1", canon: "windows-1252" },
    EncEntry{ label: "iso_8859-1:1987", canon: "windows-1252" },
    EncEntry{ label: "l1", canon: "windows-1252" },
    EncEntry{ label: "latin1", canon: "windows-1252" },
    EncEntry{ label: "us-ascii", canon: "windows-1252" },
    EncEntry{ label: "windows-1252", canon: "windows-1252" },
    EncEntry{ label: "x-cp1252", canon: "windows-1252" },
    // windows-1253 (3)
    EncEntry{ label: "cp1253", canon: "windows-1253" },
    EncEntry{ label: "windows-1253", canon: "windows-1253" },
    EncEntry{ label: "x-cp1253", canon: "windows-1253" },
    // windows-1254 (12)
    EncEntry{ label: "cp1254", canon: "windows-1254" },
    EncEntry{ label: "csisolatin5", canon: "windows-1254" },
    EncEntry{ label: "iso-8859-9", canon: "windows-1254" },
    EncEntry{ label: "iso-ir-148", canon: "windows-1254" },
    EncEntry{ label: "iso8859-9", canon: "windows-1254" },
    EncEntry{ label: "iso88599", canon: "windows-1254" },
    EncEntry{ label: "iso_8859-9", canon: "windows-1254" },
    EncEntry{ label: "iso_8859-9:1989", canon: "windows-1254" },
    EncEntry{ label: "l5", canon: "windows-1254" },
    EncEntry{ label: "latin5", canon: "windows-1254" },
    EncEntry{ label: "windows-1254", canon: "windows-1254" },
    EncEntry{ label: "x-cp1254", canon: "windows-1254" },
    // windows-1255 (3)
    EncEntry{ label: "cp1255", canon: "windows-1255" },
    EncEntry{ label: "windows-1255", canon: "windows-1255" },
    EncEntry{ label: "x-cp1255", canon: "windows-1255" },
    // windows-1256 (3)
    EncEntry{ label: "cp1256", canon: "windows-1256" },
    EncEntry{ label: "windows-1256", canon: "windows-1256" },
    EncEntry{ label: "x-cp1256", canon: "windows-1256" },
    // windows-1257 (3)
    EncEntry{ label: "cp1257", canon: "windows-1257" },
    EncEntry{ label: "windows-1257", canon: "windows-1257" },
    EncEntry{ label: "x-cp1257", canon: "windows-1257" },
    // windows-1258 (3)
    EncEntry{ label: "cp1258", canon: "windows-1258" },
    EncEntry{ label: "windows-1258", canon: "windows-1258" },
    EncEntry{ label: "x-cp1258", canon: "windows-1258" },
    // x-mac-cyrillic (2)
    EncEntry{ label: "x-mac-cyrillic", canon: "x-mac-cyrillic" },
    EncEntry{ label: "x-mac-ukrainian", canon: "x-mac-cyrillic" },
    // GBK (9)
    EncEntry{ label: "chinese", canon: "GBK" },
    EncEntry{ label: "csgb2312", canon: "GBK" },
    EncEntry{ label: "csiso58gb231280", canon: "GBK" },
    EncEntry{ label: "gb2312", canon: "GBK" },
    EncEntry{ label: "gb_2312", canon: "GBK" },
    EncEntry{ label: "gb_2312-80", canon: "GBK" },
    EncEntry{ label: "gbk", canon: "GBK" },
    EncEntry{ label: "iso-ir-58", canon: "GBK" },
    EncEntry{ label: "x-gbk", canon: "GBK" },
    // gb18030 (1)
    EncEntry{ label: "gb18030", canon: "gb18030" },
    // Big5 (5)
    EncEntry{ label: "big5", canon: "Big5" },
    EncEntry{ label: "big5-hkscs", canon: "Big5" },
    EncEntry{ label: "cn-big5", canon: "Big5" },
    EncEntry{ label: "csbig5", canon: "Big5" },
    EncEntry{ label: "x-x-big5", canon: "Big5" },
    // EUC-JP (3)
    EncEntry{ label: "cseucpkdfmtjapanese", canon: "EUC-JP" },
    EncEntry{ label: "euc-jp", canon: "EUC-JP" },
    EncEntry{ label: "x-euc-jp", canon: "EUC-JP" },
    // ISO-2022-JP (2)
    EncEntry{ label: "csiso2022jp", canon: "ISO-2022-JP" },
    EncEntry{ label: "iso-2022-jp", canon: "ISO-2022-JP" },
    // Shift_JIS (8)
    EncEntry{ label: "csshiftjis", canon: "Shift_JIS" },
    EncEntry{ label: "ms932", canon: "Shift_JIS" },
    EncEntry{ label: "ms_kanji", canon: "Shift_JIS" },
    EncEntry{ label: "shift-jis", canon: "Shift_JIS" },
    EncEntry{ label: "shift_jis", canon: "Shift_JIS" },
    EncEntry{ label: "sjis", canon: "Shift_JIS" },
    EncEntry{ label: "windows-31j", canon: "Shift_JIS" },
    EncEntry{ label: "x-sjis", canon: "Shift_JIS" },
    // EUC-KR (10)
    EncEntry{ label: "cseuckr", canon: "EUC-KR" },
    EncEntry{ label: "csksc56011987", canon: "EUC-KR" },
    EncEntry{ label: "euc-kr", canon: "EUC-KR" },
    EncEntry{ label: "iso-ir-149", canon: "EUC-KR" },
    EncEntry{ label: "korean", canon: "EUC-KR" },
    EncEntry{ label: "ks_c_5601-1987", canon: "EUC-KR" },
    EncEntry{ label: "ks_c_5601-1989", canon: "EUC-KR" },
    EncEntry{ label: "ksc5601", canon: "EUC-KR" },
    EncEntry{ label: "ksc_5601", canon: "EUC-KR" },
    EncEntry{ label: "windows-949", canon: "EUC-KR" },
    // replacement (6)
    EncEntry{ label: "csiso2022kr", canon: "replacement" },
    EncEntry{ label: "hz-gb-2312", canon: "replacement" },
    EncEntry{ label: "iso-2022-cn", canon: "replacement" },
    EncEntry{ label: "iso-2022-cn-ext", canon: "replacement" },
    EncEntry{ label: "iso-2022-kr", canon: "replacement" },
    EncEntry{ label: "replacement", canon: "replacement" },
    // UTF-16BE (2)
    EncEntry{ label: "unicodefffe", canon: "UTF-16BE" },
    EncEntry{ label: "utf-16be", canon: "UTF-16BE" },
    // UTF-16LE (7)
    EncEntry{ label: "csunicode", canon: "UTF-16LE" },
    EncEntry{ label: "iso-10646-ucs-2", canon: "UTF-16LE" },
    EncEntry{ label: "ucs-2", canon: "UTF-16LE" },
    EncEntry{ label: "unicode", canon: "UTF-16LE" },
    EncEntry{ label: "unicodefeff", canon: "UTF-16LE" },
    EncEntry{ label: "utf-16", canon: "UTF-16LE" },
    EncEntry{ label: "utf-16le", canon: "UTF-16LE" },
    // x-user-defined (1)
    EncEntry{ label: "x-user-defined", canon: "x-user-defined" },
];

fn wldResolveEncodingLabelSlice(raw: []const u8): ([]const u8)? {
    const trimmed = wldTrimWs(raw);
    if (trimmed.len == 0) return null;
    for (entry of WLD_ENCODING_LABELS) {
        if (std.ascii.eqlIgnoreCase(trimmed, entry.label)) {
            return entry.canon;
        }
    }
    return null;
}

fn wldIsWordBoundChar(c: u8): bool {
    return std.ascii.isAlphanumeric(c) || c == '_';
}

fn wldFindAttrValueInTag(attrs: []const u8, attr_name: []const u8, stop_chars: []const u8): ([]const u8)? {
    let i: usize = 0;
    while (i + attr_name.len <= attrs.len) : (i += 1) {
        if (i > 0 && wldIsWordBoundChar(attrs[i - 1])) continue;
        if (!std.ascii.eqlIgnoreCase(attrs[i .. i + attr_name.len], attr_name)) continue;
        let j = i + attr_name.len;
        while (j < attrs.len && (attrs[j] == ' ' || attrs[j] == '\t' || attrs[j] == '\n' || attrs[j] == '\r' || attrs[j] == 0x0C)) : (j += 1) {}
        if (j >= attrs.len || attrs[j] != '=') continue;
        j += 1;
        while (j < attrs.len && (attrs[j] == ' ' || attrs[j] == '\t' || attrs[j] == '\n' || attrs[j] == '\r' || attrs[j] == 0x0C)) : (j += 1) {}
        if (j >= attrs.len) return null;
        if (attrs[j] == '"' || attrs[j] == '\'') {
            const q = attrs[j];
            const vs = j + 1;
            let ve = vs;
            while (ve < attrs.len && attrs[ve] != q) : (ve += 1) {}
            if (ve < attrs.len) return attrs[vs..ve];
            return null;
        } else {
            const vs = j;
            let ve = vs;
            while (ve < attrs.len) : (ve += 1) {
                const ch = attrs[ve];
                if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == 0x0C) break;
                let stop = false;
                for (sc of stop_chars) {
                    if (ch == sc) { stop = true; break; }
                }
                if (stop) break;
            }
            if (ve > vs) return attrs[vs..ve];
            return null;
        }
    }
    return null;
}

fn wldExtractCharsetFromContentTypeSlice(ct: []const u8): ([]const u8)? {
    if (ct.len == 0) return null;
    if (val := wldFindAttrValueInTag(ct, "charset", ";")) {
        return wldResolveEncodingLabelSlice(val);
    }
    return null;
}

fn wldMapMetaEncoding(canon: []const u8): ([]const u8)? {
    if (std.mem.eql(u8, canon, "UTF-16LE") || std.mem.eql(u8, canon, "UTF-16BE")) {
        return "UTF-8";
    }
    if (std.mem.eql(u8, canon, "x-user-defined")) {
        return "windows-1252";
    }
    return null;
}

fn wldDetectCharsetFromHtmlSlice(html: []const u8): ([]const u8)? {
    if (html.len >= 3 && html[0] == 0xEF && html[1] == 0xBB && html[2] == 0xBF) {
        return "UTF-8";
    }
    if (html.len >= 2 && html[0] == 0xFE && html[1] == 0xFF) {
        return "UTF-16BE";
    }
    if (html.len >= 2 && html[0] == 0xFF && html[1] == 0xFE) {
        return "UTF-16LE";
    }
    let i: usize = 0;
    while (i + 5 <= html.len) : (i += 1) {
        if (html[i] != '<') continue;
        if (!std.ascii.eqlIgnoreCase(html[i + 1 .. i + 5], "meta")) continue;
        if (i + 5 < html.len && wldIsWordBoundChar(html[i + 5])) continue;
        let end = i + 5;
        while (end < html.len && html[end] != '>') : (end += 1) {}
        if (end >= html.len) break;
        const attrs = html[i + 5 .. end];
        if (cs_val := wldFindAttrValueInTag(attrs, "charset", ">")) {
            if (resolved := wldResolveEncodingLabelSlice(cs_val)) {
                if (m := wldMapMetaEncoding(resolved)) return m;
                return resolved;
            }
        }
        if (he_val := wldFindAttrValueInTag(attrs, "http-equiv", ">")) {
            if (std.ascii.eqlIgnoreCase(wldTrimWs(he_val), "content-type")) {
                if (ct_val := wldFindAttrValueInTag(attrs, "content", ">")) {
                    if (resolved := wldExtractCharsetFromContentTypeSlice(ct_val)) {
                        if (m := wldMapMetaEncoding(resolved)) return m;
                        return resolved;
                    }
                }
            }
        }
        i = end;
    }
    return null;
}

fn wldTextNodeStartsWithUtf8Bom(ctx: *JSContext, node: JSValue): bool {
    if (!wldIsObj(node)) return false;
    const nt = @as(i32, @intFromFloat(wldGetPropF64(ctx, node, "nodeType", 0.0)));
    if (nt != 3) return false;
    const nv = unsafe { JS_GetPropertyStr(ctx, node, "nodeValue") };
    defer JS_FreeValue(ctx, nv);
    if (nv.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, nv, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return s.len >= 3 && s[0] == 0xEF && s[1] == 0xBB && s[2] == 0xBF;
}

fn wldDocStartsWithUtf8Bom(ctx: *JSContext, doc: JSValue): bool {
    const fc = unsafe { JS_GetPropertyStr(ctx, doc, "firstChild") };
    const fc_bom = wldTextNodeStartsWithUtf8Bom(ctx, fc);
    JS_FreeValue(ctx, fc);
    if (fc_bom) return true;
    const body = unsafe { JS_GetPropertyStr(ctx, doc, "body") };
    defer JS_FreeValue(ctx, body);
    if (wldIsObj(body)) {
        const bfc = unsafe { JS_GetPropertyStr(ctx, body, "firstChild") };
        const bfc_bom = wldTextNodeStartsWithUtf8Bom(ctx, bfc);
        JS_FreeValue(ctx, bfc);
        if (bfc_bom) return true;
    }
    return false;
}

fn wldDetectDocumentCharsetSlice(ctx: *JSContext, doc: JSValue): []const u8 {
    if (!wldIsObj(doc)) return "UTF-8";
    const exp = unsafe { JS_GetPropertyStr(ctx, doc, "_explicitCharset") };
    if (exp.tag == JS_TAG_STRING) {
        const alloc = std.heap.c_allocator;
        const s = wldToSlice(ctx, alloc, exp);
        JS_FreeValue(ctx, exp);
        if (s.len > 0) {
            if (canon := wldResolveEncodingLabelSlice(s)) {
                unsafe { alloc.free(s); }
                return canon;
            }
        }
        unsafe { alloc.free(s); }
    } else {
        JS_FreeValue(ctx, exp);
    }

    if (wldDocStartsWithUtf8Bom(ctx, doc)) return "UTF-8";

    const meta_arg = jsNewString(ctx, "meta");
    const metas = wldCallMethod1(ctx, doc, "querySelectorAll", meta_arg);
    JS_FreeValue(ctx, meta_arg);
    defer JS_FreeValue(ctx, metas);
    if (!wldIsObj(metas)) return "UTF-8";

    const alloc = std.heap.c_allocator;
    const len = @as(u32, @intFromFloat(@max(0.0, wldGetPropF64(ctx, metas, "length", 0.0))));
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const meta = JS_GetPropertyUint32(ctx, metas, i);
        if (wldIsObj(meta)) {
            const cs_attr = wldGetAttr(ctx, meta, "charset");
            if (!jsIsNull(cs_attr) && !jsIsUndefined(cs_attr)) {
                const cs_s = wldToSlice(ctx, alloc, cs_attr);
                const res = wldResolveEncodingLabelSlice(cs_s);
                unsafe { alloc.free(cs_s); }
                if (r := res) {
                    JS_FreeValue(ctx, cs_attr);
                    JS_FreeValue(ctx, meta);
                    if (m := wldMapMetaEncoding(r)) return m;
                    return r;
                }
            }
            JS_FreeValue(ctx, cs_attr);

            const he_attr = wldGetAttr(ctx, meta, "http-equiv");
            if (!jsIsNull(he_attr) && !jsIsUndefined(he_attr)) {
                const he_s = wldToSlice(ctx, alloc, he_attr);
                const is_ct = std.ascii.eqlIgnoreCase(wldTrimWs(he_s), "content-type");
                unsafe { alloc.free(he_s); }
                if (is_ct) {
                    const ct_attr = wldGetAttr(ctx, meta, "content");
                    if (!jsIsNull(ct_attr) && !jsIsUndefined(ct_attr)) {
                        const ct_s = wldToSlice(ctx, alloc, ct_attr);
                        const res = wldExtractCharsetFromContentTypeSlice(ct_s);
                        unsafe { alloc.free(ct_s); }
                        if (r := res) {
                            JS_FreeValue(ctx, ct_attr);
                            JS_FreeValue(ctx, he_attr);
                            JS_FreeValue(ctx, meta);
                            if (m := wldMapMetaEncoding(r)) return m;
                            return r;
                        }
                    }
                    JS_FreeValue(ctx, ct_attr);
                }
            }
            JS_FreeValue(ctx, he_attr);
        }
        JS_FreeValue(ctx, meta);
    }
    return "UTF-8";
}

fn wldAppendHexByte(list: *OwnedBytes, alloc: std.mem.Allocator, b: u8) {
    * = alloc;
    const hex = "0123456789ABCDEF";
    list.appendByte('%') catch return;
    list.appendByte(hex[(b >> 4) & 0x0F]) catch return;
    list.appendByte(hex[b & 0x0F]) catch return;
}

@c fn qjs_wld_resolve_encoding_label(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const a0 = unsafe { argv[0] };
    if (jsIsNull(a0) || jsIsUndefined(a0)) return jsNull();
    const alloc = std.heap.c_allocator;
    const s = wldToSlice(ctx, alloc, a0);
    defer unsafe { alloc.free(s); }
    if (canon := wldResolveEncodingLabelSlice(s)) return jsNewString(ctx, canon);
    return jsNull();
}

@c fn qjs_wld_extract_charset_from_ct(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const a0 = unsafe { argv[0] };
    if (jsIsNull(a0) || jsIsUndefined(a0) || !jsToBool(ctx, a0)) return jsNull();
    const alloc = std.heap.c_allocator;
    const s = wldToSlice(ctx, alloc, a0);
    defer unsafe { alloc.free(s); }
    if (canon := wldExtractCharsetFromContentTypeSlice(s)) return jsNewString(ctx, canon);
    return jsNull();
}

@c fn qjs_wld_detect_charset_from_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const a0 = unsafe { argv[0] };
    if (a0.tag != JS_TAG_STRING) return jsNull();
    const alloc = std.heap.c_allocator;
    const s = wldToSlice(ctx, alloc, a0);
    defer unsafe { alloc.free(s); }
    if (canon := wldDetectCharsetFromHtmlSlice(s)) return jsNewString(ctx, canon);
    return jsNull();
}

@c fn qjs_wld_detect_document_charset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "UTF-8");
    return jsNewString(ctx, wldDetectDocumentCharsetSlice(ctx, unsafe { argv[0] }));
}

const WLD_TBL_WINDOWS_1251: [128]u16 = [
    0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021, 0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
    0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x0098, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
    0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7, 0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
    0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7, 0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457,
    0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
    0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427, 0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
    0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437, 0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
    0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447, 0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F,
];

const WLD_TBL_WINDOWS_1252: [128]u16 = [
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
    0x00A0, 0x00A1, 0x00A2, 0x00A3, 0x00A4, 0x00A5, 0x00A6, 0x00A7, 0x00A8, 0x00A9, 0x00AA, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x00AF,
    0x00B0, 0x00B1, 0x00B2, 0x00B3, 0x00B4, 0x00B5, 0x00B6, 0x00B7, 0x00B8, 0x00B9, 0x00BA, 0x00BB, 0x00BC, 0x00BD, 0x00BE, 0x00BF,
    0x00C0, 0x00C1, 0x00C2, 0x00C3, 0x00C4, 0x00C5, 0x00C6, 0x00C7, 0x00C8, 0x00C9, 0x00CA, 0x00CB, 0x00CC, 0x00CD, 0x00CE, 0x00CF,
    0x00D0, 0x00D1, 0x00D2, 0x00D3, 0x00D4, 0x00D5, 0x00D6, 0x00D7, 0x00D8, 0x00D9, 0x00DA, 0x00DB, 0x00DC, 0x00DD, 0x00DE, 0x00DF,
    0x00E0, 0x00E1, 0x00E2, 0x00E3, 0x00E4, 0x00E5, 0x00E6, 0x00E7, 0x00E8, 0x00E9, 0x00EA, 0x00EB, 0x00EC, 0x00ED, 0x00EE, 0x00EF,
    0x00F0, 0x00F1, 0x00F2, 0x00F3, 0x00F4, 0x00F5, 0x00F6, 0x00F7, 0x00F8, 0x00F9, 0x00FA, 0x00FB, 0x00FC, 0x00FD, 0x00FE, 0x00FF,
];

const WLD_TBL_ISO_8859_2: [128]u16 = [
    0x0080, 0x0081, 0x0082, 0x0083, 0x0084, 0x0085, 0x0086, 0x0087, 0x0088, 0x0089, 0x008A, 0x008B, 0x008C, 0x008D, 0x008E, 0x008F,
    0x0090, 0x0091, 0x0092, 0x0093, 0x0094, 0x0095, 0x0096, 0x0097, 0x0098, 0x0099, 0x009A, 0x009B, 0x009C, 0x009D, 0x009E, 0x009F,
    0x00A0, 0x0104, 0x02D8, 0x0141, 0x00A4, 0x013D, 0x015A, 0x00A7, 0x00A8, 0x0160, 0x015E, 0x0164, 0x0179, 0x00AD, 0x017D, 0x017B,
    0x00B0, 0x0105, 0x02DB, 0x0142, 0x00B4, 0x013E, 0x015B, 0x02C7, 0x00B8, 0x0161, 0x015F, 0x0165, 0x017A, 0x02DD, 0x017E, 0x017C,
    0x0154, 0x00C1, 0x00C2, 0x0102, 0x00C4, 0x0139, 0x0106, 0x00C7, 0x010C, 0x00C9, 0x0118, 0x00CB, 0x011A, 0x00CD, 0x00CE, 0x010E,
    0x0110, 0x0143, 0x0147, 0x00D3, 0x00D4, 0x0150, 0x00D6, 0x00D7, 0x0158, 0x016E, 0x00DA, 0x0170, 0x00DC, 0x00DD, 0x0162, 0x00DF,
    0x0155, 0x00E1, 0x00E2, 0x0103, 0x00E4, 0x013A, 0x0107, 0x00E7, 0x010D, 0x00E9, 0x0119, 0x00EB, 0x011B, 0x00ED, 0x00EE, 0x010F,
    0x0111, 0x0144, 0x0148, 0x00F3, 0x00F4, 0x0151, 0x00F6, 0x00F7, 0x0159, 0x016F, 0x00FA, 0x0171, 0x00FC, 0x00FD, 0x0163, 0x02D9,
];

fn wldFindSingleByte(tbl: []const u16, cp: u21): u8? {
    if (cp > 0xFFFF) return null;
    const target = @as(u16, @intCast(cp));
    let idx: usize = 0;
    while (idx < tbl.len) : (idx += 1) {
        if (tbl[idx] == target) return @as(u8, @intCast(0x80 + idx));
    }
    return null;
}

fn wldAppendEncodedByte(out: *OwnedBytes, alloc: std.mem.Allocator, b: u8, for_form: bool) {
    if (for_form) {
        if (b == 0x20) {
            out.appendByte('+') catch {};
        } else if ((b >= '0' && b <= '9') || (b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z') || b == '*' || b == '-' || b == '.' || b == '_') {
            out.appendByte(b) catch {};
        } else {
            wldAppendHexByte(out, alloc, b);
        }
    } else {
        if (b <= 0x20 || b == 0x22 || b == 0x23 || b == 0x27 || b == 0x3C || b == 0x3E || b >= 0x7F) {
            wldAppendHexByte(out, alloc, b);
        } else {
            out.appendByte(b) catch {};
        }
    }
}

fn wldAppendNumericEntity(out: *OwnedBytes, alloc: std.mem.Allocator, cp: u21) {
    let buf: [32]u8 = undefined;
    const ent = std.fmt.bufPrint(&buf, "&#{d};", .{ cp }) catch "";
    for (eb of ent) {
        if (eb == 0x26 || eb == 0x23 || eb == 0x3B) {
            wldAppendHexByte(out, alloc, eb);
        } else {
            out.appendByte(eb) catch {};
        }
    }
}

@c fn qjs_wld_encode_query_in_charset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    const raw_q = if (argc >= 1) wldToSlice(ctx, alloc, unsafe { argv[0] }) else unsafe { alloc.dupe(u8, "") catch unreachable };
    defer unsafe { alloc.free(raw_q); }
    const cs_raw = if (argc >= 2 && !jsIsNull(unsafe { argv[1] }) && !jsIsUndefined(unsafe { argv[1] })) wldToSlice(ctx, alloc, unsafe { argv[1] }) else unsafe { alloc.dupe(u8, "UTF-8") catch unreachable };
    defer unsafe { alloc.free(cs_raw); }
    const cs = wldResolveEncodingLabelSlice(cs_raw) orelse "UTF-8";
    const is_utf8 = std.mem.eql(u8, cs, "UTF-8") || std.mem.eql(u8, cs, "UTF-16LE") || std.mem.eql(u8, cs, "UTF-16BE");
    const is_euc_kr = std.mem.eql(u8, cs, "EUC-KR");
    const is_shift_jis = std.mem.eql(u8, cs, "Shift_JIS");
    const is_euc_jp = std.mem.eql(u8, cs, "EUC-JP");
    const is_iso_2022_jp = std.mem.eql(u8, cs, "ISO-2022-JP");
    const is_big5 = std.mem.eql(u8, cs, "Big5");
    const is_gbk = std.mem.eql(u8, cs, "GBK");
    const is_gb18030 = std.mem.eql(u8, cs, "gb18030") || is_gbk;
    const is_iso_8859_2 = std.mem.eql(u8, cs, "ISO-8859-2");
    const is_win1251 = std.mem.eql(u8, cs, "windows-1251");
    const is_win1252 = std.mem.eql(u8, cs, "windows-1252");
    const for_form = if (argc >= 3) jsToBool(ctx, unsafe { argv[2] }) else false;

    let out = OwnedBytes.init(alloc);

    // ISO-2022-JP encoder state: 0=ascii, 1=roman, 2=jis0208
    let iso_state: u8 = 0;

    let i: usize = 0;
    while (i < raw_q.len) {
        // Lone CESU-8 surrogate (0xED 0xA0..0xBF 0x80..0xBF): replace with U+FFFD
        if (raw_q[i] == 0xED && i + 2 < raw_q.len && raw_q[i + 1] >= 0xA0 && raw_q[i + 1] <= 0xBF && raw_q[i + 2] >= 0x80 && raw_q[i + 2] <= 0xBF) {
            if (is_iso_2022_jp && iso_state == 2) {
                wldAppendEncodedByte(&out, alloc, 0x1B, for_form);
                wldAppendEncodedByte(&out, alloc, 0x28, for_form);
                wldAppendEncodedByte(&out, alloc, 0x42, for_form);
                iso_state = 0;
            }
            if (is_utf8) {
                out.appendSlice("%EF%BF%BD") catch {};
            } else {
                out.appendSlice("%26%2365533%3B") catch {};
            }
            i += 3;
            continue;
        }
        const seq_len = std.unicode.utf8ByteSequenceLength(raw_q[i]) catch 1;
        const end = @min(i + seq_len, raw_q.len);
        const cp: u21 = if (end - i == seq_len) (std.unicode.utf8Decode(raw_q[i..end]) catch @as(u21, raw_q[i])) else @as(u21, raw_q[i]);
        if (is_iso_2022_jp) {
            if (cp < 0x80) {
                const b = @as(u8, @intCast(cp));
                if (b == 0x0E || b == 0x0F || b == 0x1B) {
                    if (iso_state == 2) {
                        wldAppendEncodedByte(&out, alloc, 0x1B, for_form);
                        wldAppendEncodedByte(&out, alloc, 0x28, for_form);
                        wldAppendEncodedByte(&out, alloc, 0x42, for_form);
                        iso_state = 0;
                    }
                    wldAppendNumericEntity(&out, alloc, 0xFFFD);
                } else if (iso_state == 0) {
                    wldAppendEncodedByte(&out, alloc, b, for_form);
                } else if (iso_state == 1 && b != 0x5C && b != 0x7E) {
                    wldAppendEncodedByte(&out, alloc, b, for_form);
                } else {
                    wldAppendEncodedByte(&out, alloc, 0x1B, for_form);
                    wldAppendEncodedByte(&out, alloc, 0x28, for_form);
                    wldAppendEncodedByte(&out, alloc, 0x42, for_form);
                    iso_state = 0;
                    wldAppendEncodedByte(&out, alloc, b, for_form);
                }
            } else if (cp == 0x00A5 || cp == 0x203E) {
                if (iso_state != 1) {
                    wldAppendEncodedByte(&out, alloc, 0x1B, for_form);
                    wldAppendEncodedByte(&out, alloc, 0x28, for_form);
                    wldAppendEncodedByte(&out, alloc, 0x4A, for_form);
                    iso_state = 1;
                }
                const rb: u8 = if (cp == 0x00A5) 0x5C else 0x7E;
                wldAppendEncodedByte(&out, alloc, rb, for_form);
            } else {
                let eff_cp: u32 = @as(u32, cp);
                if (eff_cp == 0x2212) eff_cp = 0xFF0D;
                if (eff_cp >= 0xFF61 && eff_cp <= 0xFF9F) {
                    eff_cp = wldIso2022JpKatakana(eff_cp);
                }
                const ptr_v = wldJis0208EncodePtr(eff_cp, false);
                if (ptr_v >= 0) {
                    if (iso_state != 2) {
                        wldAppendEncodedByte(&out, alloc, 0x1B, for_form);
                        wldAppendEncodedByte(&out, alloc, 0x24, for_form);
                        wldAppendEncodedByte(&out, alloc, 0x42, for_form);
                        iso_state = 2;
                    }
                    const pu: usize = @as(usize, @intCast(ptr_v));
                    const lead: u8 = @as(u8, @intCast(pu / 94 + 0x21));
                    const trail: u8 = @as(u8, @intCast(pu % 94 + 0x21));
                    wldAppendEncodedByte(&out, alloc, lead, for_form);
                    wldAppendEncodedByte(&out, alloc, trail, for_form);
                } else {
                    if (iso_state == 2) {
                        wldAppendEncodedByte(&out, alloc, 0x1B, for_form);
                        wldAppendEncodedByte(&out, alloc, 0x28, for_form);
                        wldAppendEncodedByte(&out, alloc, 0x42, for_form);
                        iso_state = 0;
                    }
                    wldAppendNumericEntity(&out, alloc, cp);
                }
            }
        } else if (cp < 0x80) {
            const b = @as(u8, @intCast(cp));
            wldAppendEncodedByte(&out, alloc, b, for_form);
        } else if (is_euc_kr) {
            const ptr_v = wldEucKrEncodePtr(@as(u32, cp));
            if (ptr_v >= 0) {
                const pu: usize = @as(usize, @intCast(ptr_v));
                const lead: u8 = @as(u8, @intCast(pu / 190 + 0x81));
                const trail: u8 = @as(u8, @intCast(pu % 190 + 0x41));
                wldAppendEncodedByte(&out, alloc, lead, for_form);
                wldAppendEncodedByte(&out, alloc, trail, for_form);
            } else {
                wldAppendNumericEntity(&out, alloc, cp);
            }
        } else if (is_shift_jis) {
            if (cp == 0x80) {
                wldAppendEncodedByte(&out, alloc, 0x80, for_form);
            } else if (cp == 0x00A5) {
                wldAppendEncodedByte(&out, alloc, 0x5C, for_form);
            } else if (cp == 0x203E) {
                wldAppendEncodedByte(&out, alloc, 0x7E, for_form);
            } else if (cp >= 0xFF61 && cp <= 0xFF9F) {
                const kb: u8 = @as(u8, @intCast(cp - 0xFF61 + 0xA1));
                wldAppendEncodedByte(&out, alloc, kb, for_form);
            } else {
                let eff_cp: u32 = @as(u32, cp);
                if (eff_cp == 0x2212) eff_cp = 0xFF0D;
                const ptr_v = wldJis0208EncodePtr(eff_cp, true);
                if (ptr_v >= 0) {
                    const pu: usize = @as(usize, @intCast(ptr_v));
                    const lead = pu / 188;
                    const trail = pu % 188;
                    const first: u8 = @as(u8, @intCast(lead + (if (lead < 0x1F) @as(usize, 0x81) else @as(usize, 0xC1))));
                    const second: u8 = @as(u8, @intCast(trail + (if (trail < 0x3F) @as(usize, 0x40) else @as(usize, 0x41))));
                    wldAppendEncodedByte(&out, alloc, first, for_form);
                    wldAppendEncodedByte(&out, alloc, second, for_form);
                } else {
                    wldAppendNumericEntity(&out, alloc, cp);
                }
            }
        } else if (is_euc_jp) {
            if (cp == 0x00A5) {
                wldAppendEncodedByte(&out, alloc, 0x5C, for_form);
            } else if (cp == 0x203E) {
                wldAppendEncodedByte(&out, alloc, 0x7E, for_form);
            } else if (cp >= 0xFF61 && cp <= 0xFF9F) {
                const kb: u8 = @as(u8, @intCast(cp - 0xFF61 + 0xA1));
                wldAppendEncodedByte(&out, alloc, 0x8E, for_form);
                wldAppendEncodedByte(&out, alloc, kb, for_form);
            } else {
                let eff_cp: u32 = @as(u32, cp);
                if (eff_cp == 0x2212) eff_cp = 0xFF0D;
                const ptr_v = wldJis0208EncodePtr(eff_cp, false);
                if (ptr_v >= 0) {
                    const pu: usize = @as(usize, @intCast(ptr_v));
                    const lead: u8 = @as(u8, @intCast(pu / 94 + 0xA1));
                    const trail: u8 = @as(u8, @intCast(pu % 94 + 0xA1));
                    wldAppendEncodedByte(&out, alloc, lead, for_form);
                    wldAppendEncodedByte(&out, alloc, trail, for_form);
                } else {
                    wldAppendNumericEntity(&out, alloc, cp);
                }
            }
        } else if (is_big5) {
            const ptr_v = wldBig5EncodePtr(@as(u32, cp));
            if (ptr_v >= 0) {
                const pu: usize = @as(usize, @intCast(ptr_v));
                const lead: u8 = @as(u8, @intCast(pu / 157 + 0x81));
                const trail = pu % 157;
                const second: u8 = @as(u8, @intCast(trail + (if (trail < 0x3F) @as(usize, 0x40) else @as(usize, 0x62))));
                wldAppendEncodedByte(&out, alloc, lead, for_form);
                wldAppendEncodedByte(&out, alloc, second, for_form);
            } else {
                wldAppendNumericEntity(&out, alloc, cp);
            }
        } else if (is_gb18030) {
            if (cp == 0xE5E5) {
                wldAppendNumericEntity(&out, alloc, cp);
            } else if (is_gbk && cp == 0x20AC) {
                wldAppendEncodedByte(&out, alloc, 0x80, for_form);
            } else {
                const ptr_v = wldGb18030EncodePtr(@as(u32, cp));
                if (ptr_v >= 0) {
                    const pu: usize = @as(usize, @intCast(ptr_v));
                    const lead: u8 = @as(u8, @intCast(pu / 190 + 0x81));
                    const trail = pu % 190;
                    const second: u8 = @as(u8, @intCast(trail + (if (trail < 0x3F) @as(usize, 0x40) else @as(usize, 0x41))));
                    wldAppendEncodedByte(&out, alloc, lead, for_form);
                    wldAppendEncodedByte(&out, alloc, second, for_form);
                } else if (is_gbk) {
                    wldAppendNumericEntity(&out, alloc, cp);
                } else {
                    const rptr = wldGb18030RangesPtr(@as(u32, cp));
                    if (rptr >= 0) {
                        let rp: usize = @as(usize, @intCast(rptr));
                        const b1: u8 = @as(u8, @intCast(rp / 12600));
                        rp = rp - @as(usize, b1) * 12600;
                        const b2: u8 = @as(u8, @intCast(rp / 1260));
                        rp = rp - @as(usize, b2) * 1260;
                        const b3: u8 = @as(u8, @intCast(rp / 10));
                        const b4: u8 = @as(u8, @intCast(rp - @as(usize, b3) * 10));
                        wldAppendEncodedByte(&out, alloc, b1 + 0x81, for_form);
                        wldAppendEncodedByte(&out, alloc, b2 + 0x30, for_form);
                        wldAppendEncodedByte(&out, alloc, b3 + 0x81, for_form);
                        wldAppendEncodedByte(&out, alloc, b4 + 0x30, for_form);
                    } else {
                        wldAppendNumericEntity(&out, alloc, cp);
                    }
                }
            }
        } else if (is_iso_8859_2) {
            if (b := wldFindSingleByte(WLD_TBL_ISO_8859_2[0..], cp)) {
                wldAppendHexByte(&out, alloc, b);
            } else {
                wldAppendNumericEntity(&out, alloc, cp);
            }
        } else if (is_win1251) {
            if (b := wldFindSingleByte(WLD_TBL_WINDOWS_1251[0..], cp)) {
                wldAppendHexByte(&out, alloc, b);
            } else {
                wldAppendNumericEntity(&out, alloc, cp);
            }
        } else if (is_win1252) {
            if (b := wldFindSingleByte(WLD_TBL_WINDOWS_1252[0..], cp)) {
                wldAppendHexByte(&out, alloc, b);
            } else {
                wldAppendNumericEntity(&out, alloc, cp);
            }
        } else {
            for (ub of raw_q[i..end]) {
                wldAppendHexByte(&out, alloc, ub);
            }
        }
        i = end;
    }
    if (is_iso_2022_jp && iso_state != 0) {
        wldAppendEncodedByte(&out, alloc, 0x1B, for_form);
        wldAppendEncodedByte(&out, alloc, 0x28, for_form);
        wldAppendEncodedByte(&out, alloc, 0x42, for_form);
    }
    return jsNewString(ctx, out.asSlice());
}

@c fn qjs_wld_encode_utf8_non_ascii(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    const s = if (argc >= 1) wldToSlice(ctx, alloc, unsafe { argv[0] }) else unsafe { alloc.dupe(u8, "") catch unreachable };
    defer unsafe { alloc.free(s); }

    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        const b = s[i];
        if (b < 0x80) {
            out.appendByte(b) catch {};
            i += 1;
            continue;
        }
        if (b == 0xED && i + 2 < s.len && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF && s[i + 2] >= 0x80 && s[i + 2] <= 0xBF) {
            if (s[i + 1] <= 0xAF && i + 5 < s.len && s[i + 3] == 0xED && s[i + 4] >= 0xB0 && s[i + 4] <= 0xBF && s[i + 5] >= 0x80 && s[i + 5] <= 0xBF) {
                const hi: u32 = 0xD800 | (@as(u32, s[i + 1] & 0x0F) << 6) | @as(u32, s[i + 2] & 0x3F);
                const lo: u32 = 0xDC00 | (@as(u32, s[i + 4] & 0x0F) << 6) | @as(u32, s[i + 5] & 0x3F);
                const cp: u21 = @as(u21, @intCast(0x10000 + (((hi - 0xD800) << 10) | (lo - 0xDC00))));
                let ubuf: [4]u8 = [0, 0, 0, 0];
                const ulen = std.unicode.utf8Encode(cp, &ubuf) catch 0;
                for (ub of ubuf[0..ulen]) {
                    wldAppendHexByte(&out, alloc, ub);
                }
                i += 6;
                continue;
            }
            out.appendSlice("%EF%BF%BD") catch {};
            i += 3;
            continue;
        }
        wldAppendHexByte(&out, alloc, b);
        i += 1;
    }
    return jsNewString(ctx, out.asSlice());
}

// ============================================================================
// Remaining Document.prototype Getters, Setters & Methods
// ============================================================================

@c fn qjs_wld_doc_charset_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewString(ctx, wldDetectDocumentCharsetSlice(ctx, this_val));
}

fn wldHostnameFromUrlVal(ctx: *JSContext, alloc: std.mem.Allocator, url_ctor: JSValue, url_v: JSValue): ([]u8)? {
    if (url_v.tag != JS_TAG_STRING || !JS_IsFunction(ctx, url_ctor)) return null;
    let uargs: [1]JSValue = [url_v];
    const uobj = unsafe { JS_CallConstructor(ctx, url_ctor, 1, @ptrCast(&uargs[0])) };
    if (!jsIsException(uobj) && wldIsObj(uobj)) {
        const hn = unsafe { JS_GetPropertyStr(ctx, uobj, "hostname") };
        JS_FreeValue(ctx, uobj);
        if (hn.tag == JS_TAG_STRING) {
            const hs = wldToSliceLower(ctx, alloc, hn);
            JS_FreeValue(ctx, hn);
            if (hs.len > 0) return hs;
            unsafe { alloc.free(hs); }
            return null;
        }
        JS_FreeValue(ctx, hn);
        return null;
    }
    if (jsIsException(uobj)) wldClearExc(ctx) else JS_FreeValue(ctx, uobj);
    return null;
}

fn wldDocUrlIsInheritableBlank(ctx: *JSContext, url_v: JSValue): bool {
    if (jsIsUndefined(url_v) || jsIsNull(url_v)) return true;
    if (url_v.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, url_v, 0);
    if (ptr == null) return true;
    defer JS_FreeCString(ctx, ptr);
    const s = std.mem.trim(u8, unsafe { ptr.?[0..len] }, " \t\r\n");
    return s.len == 0 || std.mem.eql(u8, s, "about:blank") || std.mem.eql(u8, s, "about:srcdoc");
}

fn wldDocBaseDomainSlice(ctx: *JSContext, alloc: std.mem.Allocator, doc: JSValue): []u8 {
    if (wldIsObj(doc)) {
        const cur_d = unsafe { JS_GetPropertyStr(ctx, doc, "_capsurf_domain") };
        if (cur_d.tag == JS_TAG_STRING) {
            const s = wldToSliceLower(ctx, alloc, cur_d);
            JS_FreeValue(ctx, cur_d);
            return s;
        }
        JS_FreeValue(ctx, cur_d);
        if (wldGetPropBool(ctx, doc, "_opaqueSandbox")) {
            return unsafe { alloc.dupe(u8, "") catch unreachable };
        }
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
        defer JS_FreeValue(ctx, url_ctor);

        const url_v = unsafe { JS_GetPropertyStr(ctx, doc, "URL") };
        if (hs := wldHostnameFromUrlVal(ctx, alloc, url_ctor, url_v)) {
            JS_FreeValue(ctx, url_v);
            return hs;
        }
        const can_inherit = wldDocUrlIsInheritableBlank(ctx, url_v);
        JS_FreeValue(ctx, url_v);

        const duri_v = unsafe { JS_GetPropertyStr(ctx, doc, "documentURI") };
        if (hs := wldHostnameFromUrlVal(ctx, alloc, url_ctor, duri_v)) {
            JS_FreeValue(ctx, duri_v);
            return hs;
        }
        const duri_blank = wldDocUrlIsInheritableBlank(ctx, duri_v);
        JS_FreeValue(ctx, duri_v);

        if (can_inherit || duri_blank) {
            const base_v = unsafe { JS_GetPropertyStr(ctx, doc, "baseURI") };
            if (hs := wldHostnameFromUrlVal(ctx, alloc, url_ctor, base_v)) {
                JS_FreeValue(ctx, base_v);
                return hs;
            }
            JS_FreeValue(ctx, base_v);

            const b2_v = unsafe { JS_GetPropertyStr(ctx, doc, "_baseUrl") };
            if (hs := wldHostnameFromUrlVal(ctx, alloc, url_ctor, b2_v)) {
                JS_FreeValue(ctx, b2_v);
                return hs;
            }
            JS_FreeValue(ctx, b2_v);

            // Inherit creator/embedder origin for about:blank / about:srcdoc / unset URL documents
            const dv = unsafe { JS_GetPropertyStr(ctx, doc, "defaultView") };
            if (wldIsObj(dv)) {
                const loc = unsafe { JS_GetPropertyStr(ctx, dv, "location") };
                if (wldIsObj(loc)) {
                    const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
                    if (hs := wldHostnameFromUrlVal(ctx, alloc, url_ctor, href)) {
                        JS_FreeValue(ctx, href);
                        JS_FreeValue(ctx, loc);
                        JS_FreeValue(ctx, dv);
                        return hs;
                    }
                    JS_FreeValue(ctx, href);
                }
                JS_FreeValue(ctx, loc);
                const fe = unsafe { JS_GetPropertyStr(ctx, dv, "frameElement") };
                if (wldIsObj(fe)) {
                    const odoc = unsafe { JS_GetPropertyStr(ctx, fe, "ownerDocument") };
                    if (wldIsObj(odoc) && !wldSameObj(odoc, doc)) {
                        if (!wldGetPropBool(ctx, odoc, "_opaqueSandbox")) {
                            const ourl = unsafe { JS_GetPropertyStr(ctx, odoc, "URL") };
                            if (hs := wldHostnameFromUrlVal(ctx, alloc, url_ctor, ourl)) {
                                JS_FreeValue(ctx, ourl);
                                JS_FreeValue(ctx, odoc);
                                JS_FreeValue(ctx, fe);
                                JS_FreeValue(ctx, dv);
                                return hs;
                            }
                            JS_FreeValue(ctx, ourl);
                        }
                    }
                    JS_FreeValue(ctx, odoc);
                }
                JS_FreeValue(ctx, fe);
            }
            JS_FreeValue(ctx, dv);
        }
    }
    return unsafe { alloc.dupe(u8, "") catch unreachable };
}

@c fn qjs_wld_doc_domain_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const alloc = std.heap.c_allocator;
    const d = wldDocBaseDomainSlice(ctx, alloc, this_val);
    defer unsafe { alloc.free(d); }
    return jsNewString(ctx, d);
}

@c fn qjs_wld_doc_domain_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return jsUndefined();
    const alloc = std.heap.c_allocator;
    const raw = wldToSliceLower(ctx, alloc, unsafe { argv[0] });
    defer unsafe { alloc.free(raw); }
    const cur = wldDocBaseDomainSlice(ctx, alloc, this_val);
    defer unsafe { alloc.free(cur); }
    if (cur.len == 0 || raw.len == 0) {
        return webidlThrowTypeError(ctx, "Failed to set the 'domain' property on 'Document': assignment is not allowed.");
    }
    let valid = std.mem.eql(u8, cur, raw);
    if (!valid && cur.len > raw.len + 1 && std.mem.endsWith(u8, cur, raw)) {
        if (cur[cur.len - raw.len - 1] == '.') valid = true;
    }
    if (!valid) {
        return webidlThrowTypeError(ctx, "Failed to set the 'domain' property on 'Document': invalid domain.");
    }
    const js_d = jsNewString(ctx, raw);
    unsafe {
        * = JS_SetPropertyStr(ctx, this_val, "_capsurf_domain", js_d);
        * = JS_SetPropertyStr(ctx, this_val, "_capsurf_domain_set", jsBool(true));
    }
    return jsUndefined();
}

@c fn qjs_wld_doc_contenttype_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const ct = unsafe { JS_GetPropertyStr(ctx, this_val, "_contentType") };
    if (!jsIsUndefined(ct) && !jsIsNull(ct) && jsToBool(ctx, ct)) return ct;
    JS_FreeValue(ctx, ct);
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const main_doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    const is_main = wldSameObj(this_val, main_doc);
    JS_FreeValue(ctx, main_doc);
    return jsNewString(ctx, if (is_main) "text/html" else "application/xml");
}

@c fn qjs_wld_doc_designmode_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewString(ctx, "off");
}

@c fn qjs_wld_doc_designmode_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsUndefined();
}

@c fn qjs_wld_doc_noop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsUndefined();
}

@c fn qjs_wld_doc_lastmodified_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const date_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Date") };
    defer JS_FreeValue(ctx, date_ctor);
    if (!JS_IsFunction(ctx, date_ctor)) return jsNewString(ctx, "01/01/1970 00:00:00");
    let d_a: [1]JSValue = [jsUndefined()];
    const d = unsafe { JS_CallConstructor(ctx, date_ctor, 0, @ptrCast(&d_a[0])) };
    defer JS_FreeValue(ctx, d);
    if (!wldIsObj(d)) return jsNewString(ctx, "01/01/1970 00:00:00");

    const m_v = wldCallMethod1(ctx, d, "getMonth", jsUndefined());
    const d_v = wldCallMethod1(ctx, d, "getDate", jsUndefined());
    const y_v = wldCallMethod1(ctx, d, "getFullYear", jsUndefined());
    const h_v = wldCallMethod1(ctx, d, "getHours", jsUndefined());
    const min_v = wldCallMethod1(ctx, d, "getMinutes", jsUndefined());
    const s_v = wldCallMethod1(ctx, d, "getSeconds", jsUndefined());

    const mo = @as(u32, @intFromFloat(@max(0.0, wldToF64OrZero(ctx, m_v)))) + 1;
    const da = @as(u32, @intFromFloat(@max(0.0, wldToF64OrZero(ctx, d_v))));
    const yr = @as(u32, @intFromFloat(@max(0.0, wldToF64OrZero(ctx, y_v))));
    const hr = @as(u32, @intFromFloat(@max(0.0, wldToF64OrZero(ctx, h_v))));
    const mi = @as(u32, @intFromFloat(@max(0.0, wldToF64OrZero(ctx, min_v))));
    const se = @as(u32, @intFromFloat(@max(0.0, wldToF64OrZero(ctx, s_v))));

    JS_FreeValue(ctx, m_v);
    JS_FreeValue(ctx, d_v);
    JS_FreeValue(ctx, y_v);
    JS_FreeValue(ctx, h_v);
    JS_FreeValue(ctx, min_v);
    JS_FreeValue(ctx, s_v);

    let buf: [64]u8 = undefined;
    const formatted = std.fmt.bufPrint(&buf, "{d:0>2}/{d:0>2}/{d:0>4} {d:0>2}:{d:0>2}:{d:0>2}", .{ mo, da, yr, hr, mi, se }) catch "01/01/1970 00:00:00";
    return jsNewString(ctx, formatted);
}

@c fn qjs_wld_doc_fullscreen_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(false);
}

@c fn qjs_wld_doc_hidden_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(false);
}

@c fn qjs_wld_doc_fullscreen_enabled_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const flag = unsafe { JS_GetPropertyStr(ctx, this_val, "_fullscreenEnabled") };
    defer JS_FreeValue(ctx, flag);
    if (!jsIsUndefined(flag) && !jsIsNull(flag)) return jsBool(jsToBool(ctx, flag));
    return jsBool(true);
}

@c fn qjs_wld_doc_fullscreen_element_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNull();
}

@c fn qjs_wld_doc_exit_fullscreen(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const prom = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, prom);
    const te_ctor = unsafe { JS_GetPropertyStr(ctx, g, "TypeError") };
    defer JS_FreeValue(ctx, te_ctor);
    const msg = if (wldRequireDocBrand(ctx, this_val)) "Document not active" else "Illegal invocation";
    let te_args: [1]JSValue = [jsNewString(ctx, msg)];
    const err_obj = unsafe { JS_CallConstructor(ctx, te_ctor, 1, @ptrCast(&te_args[0])) };
    JS_FreeValue(ctx, te_args[0]);
    const r = wldCallMethod1(ctx, prom, "reject", err_obj);
    JS_FreeValue(ctx, err_obj);
    return r;
}

@c fn qjs_wld_el_request_fullscreen(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const prom = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, prom);
    const te_ctor = unsafe { JS_GetPropertyStr(ctx, g, "TypeError") };
    defer JS_FreeValue(ctx, te_ctor);
    let te_args: [1]JSValue = [jsNewString(ctx, "Fullscreen is not supported")];
    const err_obj = unsafe { JS_CallConstructor(ctx, te_ctor, 1, @ptrCast(&te_args[0])) };
    JS_FreeValue(ctx, te_args[0]);
    const r = wldCallMethod1(ctx, prom, "reject", err_obj);
    JS_FreeValue(ctx, err_obj);
    return r;
}

fn wldElHasNonVisibleOverflow(ctx: *JSContext, g: JSValue, el: JSValue): bool {
    const gcs = unsafe { JS_GetPropertyStr(ctx, g, "getComputedStyle") };
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return false;
    let args: [1]JSValue = [el];
    const cs = unsafe { JS_Call(ctx, gcs, g, 1, @ptrCast(&args[0])) };
    if (jsIsException(cs)) {
        wldClearExc(ctx);
        JS_FreeValue(ctx, cs);
        return false;
    }
    defer JS_FreeValue(ctx, cs);
    if (!wldIsObj(cs)) return false;

    const alloc = std.heap.c_allocator;
    const ox_v = unsafe { JS_GetPropertyStr(ctx, cs, "overflowX") };
    const oy_v = unsafe { JS_GetPropertyStr(ctx, cs, "overflowY") };
    defer JS_FreeValue(ctx, ox_v);
    defer JS_FreeValue(ctx, oy_v);
    const ox = wldToSliceLower(ctx, alloc, ox_v);
    defer unsafe { alloc.free(ox); }
    const oy = wldToSliceLower(ctx, alloc, oy_v);
    defer unsafe { alloc.free(oy); }
    const ox_t = wldTrimWs(ox);
    const oy_t = wldTrimWs(oy);
    const ox_non_vis = ox_t.len > 0 && !std.mem.eql(u8, ox_t, "visible");
    const oy_non_vis = oy_t.len > 0 && !std.mem.eql(u8, oy_t, "visible");
    return ox_non_vis || oy_non_vis;
}

@c fn qjs_wld_doc_scrolling_element_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const de = unsafe { JS_GetPropertyStr(ctx, this_val, "documentElement") };
    if (jsIsUndefined(de) || jsIsNull(de) || !jsToBool(ctx, de)) {
        JS_FreeValue(ctx, de);
        return jsNull();
    }
    const cm_v = unsafe { JS_GetPropertyStr(ctx, this_val, "compatMode") };
    const alloc = std.heap.c_allocator;
    const cm = wldToSlice(ctx, alloc, cm_v);
    JS_FreeValue(ctx, cm_v);
    const is_quirks = std.mem.eql(u8, cm, "BackCompat");
    unsafe { alloc.free(cm); }

    if (is_quirks) {
        const body = unsafe { JS_GetPropertyStr(ctx, this_val, "body") };
        if (!wldIsObj(body)) {
            JS_FreeValue(ctx, body);
            JS_FreeValue(ctx, de);
            return jsNull();
        }
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const de_non_vis = wldElHasNonVisibleOverflow(ctx, g, de);
        const body_non_vis = wldElHasNonVisibleOverflow(ctx, g, body);
        JS_FreeValue(ctx, de);
        if (de_non_vis && body_non_vis) {
            JS_FreeValue(ctx, body);
            return jsNull();
        }
        return body;
    }
    return de;
}

@c fn qjs_wld_doc_visibility_state_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewString(ctx, "visible");
}

@c fn qjs_wld_doc_readystate_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const rs = unsafe { JS_GetPropertyStr(ctx, this_val, "_readyState") };
    if (!jsIsUndefined(rs) && !jsIsNull(rs) && jsToBool(ctx, rs)) return rs;
    JS_FreeValue(ctx, rs);
    return jsNewString(ctx, "loading");
}

@c fn qjs_wld_doc_onreadystatechange_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return jsUndefined();
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_onreadystatechange") };
    if (JS_IsFunction(ctx, v) || wldIsObj(v)) return v;
    JS_FreeValue(ctx, v);
    return jsNull();
}

@c fn qjs_wld_doc_onreadystatechange_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!wldRequireDocBrand(ctx, this_val)) return jsUndefined();
    const val = if (argc >= 1) unsafe { argv[0] } else jsNull();
    if (JS_IsFunction(ctx, val) || wldIsObj(val)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, "_onreadystatechange", JS_DupValue(ctx, val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    } else {
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, "_onreadystatechange", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
    return jsUndefined();
}

fn wldBodyAttrGet(ctx: *JSContext, doc: JSValue, attr: [*:0]const u8): JSValue {
    const body = unsafe { JS_GetPropertyStr(ctx, doc, "body") };
    defer JS_FreeValue(ctx, body);
    if (wldIsObj(body)) {
        const ga = unsafe { JS_GetPropertyStr(ctx, body, "getAttribute") };
        const is_fn = JS_IsFunction(ctx, ga);
        JS_FreeValue(ctx, ga);
        if (is_fn) {
            const v = wldGetAttr(ctx, body, attr);
            if (!jsIsNull(v) && !jsIsUndefined(v) && jsToBool(ctx, v)) return v;
            JS_FreeValue(ctx, v);
        }
    }
    return jsNewString(ctx, "");
}

fn wldBodyAttrSet(ctx: *JSContext, doc: JSValue, attr: [*:0]const u8, val: JSValue) {
    const body = unsafe { JS_GetPropertyStr(ctx, doc, "body") };
    defer JS_FreeValue(ctx, body);
    if (!wldIsObj(body)) return;
    const sa = unsafe { JS_GetPropertyStr(ctx, body, "setAttribute") };
    defer JS_FreeValue(ctx, sa);
    if (!JS_IsFunction(ctx, sa)) return;
    const s_val = if (jsIsNull(val)) jsNewString(ctx, "") else JS_DupValue(ctx, val);
    let args: [2]JSValue = [jsNewString(ctx, std.mem.span(attr)), s_val];
    const r = unsafe { JS_Call(ctx, sa, body, 2, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[0]);
    JS_FreeValue(ctx, args[1]);
    if (jsIsException(r)) wldClearExc(ctx); else JS_FreeValue(ctx, r);
}

@c fn qjs_wld_doc_fgcolor_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation"); return wldBodyAttrGet(ctx, this_val, "text"); }
@c fn qjs_wld_doc_fgcolor_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation"); if (argc >= 1) wldBodyAttrSet(ctx, this_val, "text", unsafe { argv[0] }); return jsUndefined(); }
@c fn qjs_wld_doc_linkcolor_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation"); return wldBodyAttrGet(ctx, this_val, "link"); }
@c fn qjs_wld_doc_linkcolor_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation"); if (argc >= 1) wldBodyAttrSet(ctx, this_val, "link", unsafe { argv[0] }); return jsUndefined(); }
@c fn qjs_wld_doc_vlinkcolor_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation"); return wldBodyAttrGet(ctx, this_val, "vlink"); }
@c fn qjs_wld_doc_vlinkcolor_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation"); if (argc >= 1) wldBodyAttrSet(ctx, this_val, "vlink", unsafe { argv[0] }); return jsUndefined(); }
@c fn qjs_wld_doc_alinkcolor_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation"); return wldBodyAttrGet(ctx, this_val, "alink"); }
@c fn qjs_wld_doc_alinkcolor_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation"); if (argc >= 1) wldBodyAttrSet(ctx, this_val, "alink", unsafe { argv[0] }); return jsUndefined(); }
@c fn qjs_wld_doc_bgcolor_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation"); return wldBodyAttrGet(ctx, this_val, "bgcolor"); }
@c fn qjs_wld_doc_bgcolor_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation"); if (argc >= 1) wldBodyAttrSet(ctx, this_val, "bgcolor", unsafe { argv[0] }); return jsUndefined(); }

@c fn qjs_wld_doc_dir_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const de = unsafe { JS_GetPropertyStr(ctx, this_val, "documentElement") };
    defer JS_FreeValue(ctx, de);
    if (wldIsObj(de)) {
        const ga = unsafe { JS_GetPropertyStr(ctx, de, "getAttribute") };
        const is_fn = JS_IsFunction(ctx, ga);
        JS_FreeValue(ctx, ga);
        if (is_fn) {
            const v = wldGetAttr(ctx, de, "dir");
            defer JS_FreeValue(ctx, v);
            if (!jsIsNull(v) && !jsIsUndefined(v)) {
                let len: usize = 0;
                const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
                if (ptr != null) {
                    defer JS_FreeCString(ctx, ptr);
                    const s = unsafe { ptr.?[0..len] };
                    if (std.ascii.eqlIgnoreCase(s, "ltr")) return jsNewString(ctx, "ltr");
                    if (std.ascii.eqlIgnoreCase(s, "rtl")) return jsNewString(ctx, "rtl");
                    if (std.ascii.eqlIgnoreCase(s, "auto")) return jsNewString(ctx, "auto");
                }
            }
        }
    }
    return jsNewString(ctx, "");
}

@c fn qjs_wld_doc_dir_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!wldRequireDocBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return jsUndefined();
    const de = unsafe { JS_GetPropertyStr(ctx, this_val, "documentElement") };
    defer JS_FreeValue(ctx, de);
    if (!wldIsObj(de)) return jsUndefined();
    const sa = unsafe { JS_GetPropertyStr(ctx, de, "setAttribute") };
    defer JS_FreeValue(ctx, sa);
    if (!JS_IsFunction(ctx, sa)) return jsUndefined();
    const val = unsafe { argv[0] };
    const s_val = if (jsIsNull(val)) jsNewString(ctx, "") else JS_DupValue(ctx, val);
    let args: [2]JSValue = [jsNewString(ctx, "dir"), s_val];
    const r = unsafe { JS_Call(ctx, sa, de, 2, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[0]);
    JS_FreeValue(ctx, args[1]);
    if (jsIsException(r)) wldClearExc(ctx); else JS_FreeValue(ctx, r);
    return jsUndefined();
}

// ============================================================================
// Main Installer (__capsurf_install_window_lifecycle_doc)
// ============================================================================

@c fn qjs_wld_doc_parse_html_unsafe(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'parseHTMLUnsafe' on 'Document': 1 argument required, but only 0 present.");
    }
    const raw_val = unsafe { argv[0] };
    const is_tt_html = ttIsHtml(ctx, raw_val);
    const html_val = ttRequireHtml(ctx, raw_val, "Document parseHTMLUnsafe");
    if (jsIsException(html_val)) return jsException();
    defer JS_FreeValue(ctx, html_val);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    // When a non-TrustedHTML value was already validated/transformed by the
    // Trusted Types default policy above, avoid calling DOMParser.parseFromString
    // which would re-invoke the default policy with sink "DOMParser parseFromString".
    if (!is_tt_html) {
        let has_default_policy = false;
        const tt_obj = unsafe { JS_GetPropertyStr(ctx, g, "trustedTypes") };
        if (tt_obj.tag == JS_TAG_OBJECT) {
            const dp_val = unsafe { JS_GetPropertyStr(ctx, tt_obj, "defaultPolicy") };
            has_default_policy = dp_val.tag == JS_TAG_OBJECT;
            JS_FreeValue(ctx, dp_val);
        }
        JS_FreeValue(ctx, tt_obj);

        if (has_default_policy) {
            const g_doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
            defer JS_FreeValue(ctx, g_doc);
            const impl_obj = if (g_doc.tag == JS_TAG_OBJECT) unsafe { JS_GetPropertyStr(ctx, g_doc, "implementation") } else jsUndefined();
            defer JS_FreeValue(ctx, impl_obj);
            const chd_fn = if (impl_obj.tag == JS_TAG_OBJECT) unsafe { JS_GetPropertyStr(ctx, impl_obj, "createHTMLDocument") } else jsUndefined();
            defer JS_FreeValue(ctx, chd_fn);
            const raw_set = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_raw_setInnerHTML") };
            defer JS_FreeValue(ctx, raw_set);
            if (JS_IsFunction(ctx, chd_fn) && JS_IsFunction(ctx, raw_set)) {
                const empty_s = jsNewString(ctx, "");
                defer JS_FreeValue(ctx, empty_s);
                let chd_args: [1]JSValue = [empty_s];
                const new_doc = unsafe { JS_Call(ctx, chd_fn, impl_obj, 1, @ptrCast(&chd_args[0])) };
                if (jsIsException(new_doc)) return new_doc;
                const body = unsafe { JS_GetPropertyStr(ctx, new_doc, "body") };
                if (body.tag == JS_TAG_OBJECT) {
                    let sargs: [1]JSValue = [html_val];
                    const sr = unsafe { JS_Call(ctx, raw_set, body, 1, @ptrCast(&sargs[0])) };
                    if (jsIsException(sr)) {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    } else {
                        JS_FreeValue(ctx, sr);
                    }
                }
                JS_FreeValue(ctx, body);
                return new_doc;
            }
        }
    }

    const parser_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMParser") };
    defer JS_FreeValue(ctx, parser_ctor);
    if (!JS_IsFunction(ctx, parser_ctor)) {
        return webidlThrowTypeError(ctx, "DOMParser is not available");
    }
    let no_args: [1]JSValue = [jsUndefined()];
    const parser = unsafe { JS_CallConstructor(ctx, parser_ctor, 0, @ptrCast(&no_args[0])) };
    if (jsIsException(parser)) return parser;
    defer JS_FreeValue(ctx, parser);
    const parse_fn = unsafe { JS_GetPropertyStr(ctx, parser, "parseFromString") };
    defer JS_FreeValue(ctx, parse_fn);
    if (!JS_IsFunction(ctx, parse_fn)) {
        return webidlThrowTypeError(ctx, "DOMParser.parseFromString is not available");
    }
    const mime_val = jsNewString(ctx, "text/html");
    defer JS_FreeValue(ctx, mime_val);
    let pargs: [2]JSValue = [if (is_tt_html) raw_val else html_val, mime_val];
    return unsafe { JS_Call(ctx, parse_fn, parser, 2, @ptrCast(&pargs[0])) };
}

@c fn qjs_wld_doc_parse_html(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'parseHTML' on 'Document': 1 argument required, but only 0 present.");
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const parser_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMParser") };
    defer JS_FreeValue(ctx, parser_ctor);
    if (!JS_IsFunction(ctx, parser_ctor)) {
        return webidlThrowTypeError(ctx, "DOMParser is not available");
    }
    let no_args: [1]JSValue = [jsUndefined()];
    const parser = unsafe { JS_CallConstructor(ctx, parser_ctor, 0, @ptrCast(&no_args[0])) };
    if (jsIsException(parser)) return parser;
    defer JS_FreeValue(ctx, parser);
    const parse_fn = unsafe { JS_GetPropertyStr(ctx, parser, "parseFromString") };
    defer JS_FreeValue(ctx, parse_fn);
    if (!JS_IsFunction(ctx, parse_fn)) {
        return webidlThrowTypeError(ctx, "DOMParser.parseFromString is not available");
    }
    const mime_val = jsNewString(ctx, "text/html");
    defer JS_FreeValue(ctx, mime_val);
    let pargs: [2]JSValue = [unsafe { argv[0] }, mime_val];
    return unsafe { JS_Call(ctx, parse_fn, parser, 2, @ptrCast(&pargs[0])) };
}

@c fn qjs_install_window_lifecycle_doc(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    // ------------------------------------------------------------------------
    // Part A: Lifecycle & Window Scroll / Viewport
    // ------------------------------------------------------------------------
    unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_deferredLifecyclePending", jsBool(false)); }
    const flush_fn = unsafe { JS_NewCFunction2(ctx, qjs_wld_flush_deferred_lifecycle, "__capsurf_flush_deferred_lifecycle", 0, JS_CFUNC_generic, 0) };
    wldSetGlobalOnlyGt(ctx, g, "__capsurf_flush_deferred_lifecycle", flush_fn);
    JS_FreeValue(ctx, flush_fn);

    const disp_fn = unsafe { JS_NewCFunction2(ctx, qjs_wld_dispatch_lifecycle, "__capsurf_dispatch_lifecycle", 0, JS_CFUNC_generic, 0) };
    wldSetGlobalOnlyGt(ctx, g, "__capsurf_dispatch_lifecycle", disp_fn);
    JS_FreeValue(ctx, disp_fn);

    const poll_fn = unsafe { JS_NewCFunction2(ctx, qjs_wld_poll_window_load, "__capsurf_pollWindowLoad", 0, JS_CFUNC_generic, 0) };
    wldSetGlobalOnlyGt(ctx, g, "__capsurf_pollWindowLoad", poll_fn);
    JS_FreeValue(ctx, poll_fn);

    const trig_scroll_fn = unsafe { JS_NewCFunction2(ctx, qjs_wld_trigger_window_scroll, "__capsurf_triggerWindowScrollEvents", 0, JS_CFUNC_generic, 0) };
    unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_triggerWindowScrollEvents", trig_scroll_fn); }

    const scroll_to_fn = unsafe { JS_NewCFunction2(ctx, qjs_wld_scroll_to, "scrollTo", 2, JS_CFUNC_generic, 0) };
    wldSetGlobalBoth(ctx, g, "scrollTo", scroll_to_fn);
    JS_FreeValue(ctx, scroll_to_fn);
    const scroll_fn = unsafe { JS_NewCFunction2(ctx, qjs_wld_scroll_to, "scroll", 2, JS_CFUNC_generic, 0) };
    wldSetGlobalBoth(ctx, g, "scroll", scroll_fn);
    JS_FreeValue(ctx, scroll_fn);

    const scroll_by_fn = unsafe { JS_NewCFunction2(ctx, qjs_wld_scroll_by, "scrollBy", 2, JS_CFUNC_generic, 0) };
    wldSetGlobalBoth(ctx, g, "scrollBy", scroll_by_fn);
    JS_FreeValue(ctx, scroll_by_fn);

    const dpr = unsafe { JS_GetPropertyStr(ctx, g, "devicePixelRatio") };
    if (!wldIsNum(dpr)) {
        wldSetGlobalOnlyGt(ctx, g, "devicePixelRatio", jsFloat(1.0));
    } else {
        const gt = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
        if (wldIsObj(gt) && !wldSameObj(gt, g)) {
            const gt_dpr = unsafe { JS_GetPropertyStr(ctx, gt, "devicePixelRatio") };
            if (!wldIsNum(gt_dpr)) {
                unsafe { * = JS_SetPropertyStr(ctx, gt, "devicePixelRatio", JS_DupValue(ctx, dpr)); }
            }
            JS_FreeValue(ctx, gt_dpr);
        }
        JS_FreeValue(ctx, gt);
    }
    JS_FreeValue(ctx, dpr);

    wldSetGlobalOnlyGt(ctx, g, "scrollX", jsInt(0));
    wldSetGlobalOnlyGt(ctx, g, "_scrollY", jsFloat(0.0));
    wldDefinePropGetSet(ctx, g, "scrollY", qjs_wld_scroll_y_get, qjs_wld_scroll_y_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    wldSetGlobalOnlyGt(ctx, g, "pageXOffset", jsInt(0));
    wldDefinePropGetSet(ctx, g, "pageYOffset", qjs_wld_scroll_y_get, qjs_wld_scroll_y_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    const gt_sy = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
    if (wldIsObj(gt_sy) && !wldSameObj(gt_sy, g)) {
        wldDefinePropGetSet(ctx, gt_sy, "scrollY", qjs_wld_scroll_y_get, qjs_wld_scroll_y_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        wldDefinePropGetSet(ctx, gt_sy, "pageYOffset", qjs_wld_scroll_y_get, qjs_wld_scroll_y_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }
    JS_FreeValue(ctx, gt_sy);
    wldSetGlobalOnlyGt(ctx, g, "innerWidth", jsInt(1280));
    wldSetGlobalOnlyGt(ctx, g, "innerHeight", jsInt(720));
    wldSetGlobalOnlyGt(ctx, g, "outerWidth", jsInt(1280));
    wldSetGlobalOnlyGt(ctx, g, "outerHeight", jsInt(720));

    // ------------------------------------------------------------------------
    // Part B: DocumentType
    // ------------------------------------------------------------------------
    const node_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Node") };
    const node_proto = if (wldIsObj(node_ctor)) unsafe { JS_GetPropertyStr(ctx, node_ctor, "prototype") } else jsUndefined();

    const dt_proto = JS_NewObject(ctx);
    if (wldIsObj(node_proto)) * = JS_SetPrototype(ctx, dt_proto, node_proto);

    webidlDefineToStringTag(ctx, dt_proto, "DocumentType");
    unsafe { * = JS_DefinePropertyValueStr(ctx, dt_proto, "nodeType", jsInt(10), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    wldDefineReadonlyGetterNamed(ctx, dt_proto, "name", "get name", qjs_wld_doctype_name_get, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    wldDefineReadonlyGetterNamed(ctx, dt_proto, "publicId", "get publicId", qjs_wld_doctype_publicid_get, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    wldDefineReadonlyGetterNamed(ctx, dt_proto, "systemId", "get systemId", qjs_wld_doctype_systemid_get, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    wldDefinePropGetSet(ctx, dt_proto, "textContent", qjs_wld_doctype_textcontent_get, qjs_wld_noop, JS_PROP_CONFIGURABLE);

    const inst_childnode = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_installChildNodeMethods") };
    if (JS_IsFunction(ctx, inst_childnode)) {
        let cargs: [1]JSValue = [dt_proto];
        const cr = unsafe { JS_Call(ctx, inst_childnode, g, 1, @ptrCast(&cargs[0])) };
        if (jsIsException(cr)) wldClearExc(ctx); else JS_FreeValue(ctx, cr);
    }
    JS_FreeValue(ctx, inst_childnode);

    const dt_ctor = unsafe { JS_NewCFunction2(ctx, qjs_wld_doctype_ctor, "DocumentType", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, dt_ctor, dt_proto);
    if (JS_IsFunction(ctx, node_ctor)) {
        * = JS_SetPrototype(ctx, dt_ctor, node_ctor);
    }
    JS_FreeValue(ctx, node_ctor);
    JS_FreeValue(ctx, node_proto);
    wldSetGlobalBoth(ctx, g, "DocumentType", dt_ctor);
    wldMarkNative(ctx, g, dt_ctor, "DocumentType");
    JS_FreeValue(ctx, dt_ctor);
    JS_FreeValue(ctx, dt_proto);

    // ------------------------------------------------------------------------
    // Part C: Document Constructor & docProto
    // ------------------------------------------------------------------------
    const existing_doc_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Document") };
    let doc_proto = jsUndefined();
    if (JS_IsFunction(ctx, existing_doc_ctor)) {
        doc_proto = unsafe { JS_GetPropertyStr(ctx, existing_doc_ctor, "prototype") };
        const prev_orig = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_origDocumentCtor") };
        if (!JS_IsFunction(ctx, prev_orig)) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, g, "__capsurf_origDocumentCtor", JS_DupValue(ctx, existing_doc_ctor), JS_PROP_CONFIGURABLE); }
        }
        JS_FreeValue(ctx, prev_orig);
        const wrapped_ctor = unsafe { JS_NewCFunction2(ctx, qjs_wld_wrapped_doc_ctor, "Document", 0, JS_CFUNC_constructor, 0) };
        if (wldIsObj(doc_proto)) {
            * = JS_SetConstructor(ctx, wrapped_ctor, doc_proto);
        }
        const node_ctor_p = unsafe { JS_GetPropertyStr(ctx, g, "Node") };
        if (JS_IsFunction(ctx, node_ctor_p)) {
            * = JS_SetPrototype(ctx, wrapped_ctor, node_ctor_p);
        }
        JS_FreeValue(ctx, node_ctor_p);
        const phu_fn = unsafe { JS_NewCFunction2(ctx, qjs_wld_doc_parse_html_unsafe, "parseHTMLUnsafe", 1, JS_CFUNC_generic, 0) };
        wldMarkNative(ctx, g, phu_fn, "parseHTMLUnsafe");
        unsafe { * = JS_DefinePropertyValueStr(ctx, wrapped_ctor, "parseHTMLUnsafe", phu_fn, JS_PROP_C_W_E); }
        const ph_fn = unsafe { JS_NewCFunction2(ctx, qjs_wld_doc_parse_html, "parseHTML", 1, JS_CFUNC_generic, 0) };
        wldMarkNative(ctx, g, ph_fn, "parseHTML");
        unsafe { * = JS_DefinePropertyValueStr(ctx, wrapped_ctor, "parseHTML", ph_fn, JS_PROP_C_W_E); }
        wldMarkNative(ctx, g, wrapped_ctor, "Document");
        wldSetGlobalBoth(ctx, g, "Document", wrapped_ctor);
        JS_FreeValue(ctx, wrapped_ctor);
    } else {
        doc_proto = JS_NewObject(ctx);
        if (wldIsObj(node_proto)) * = JS_SetPrototype(ctx, doc_proto, node_proto);
        const doc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_wld_doc_ctor, "Document", 0, JS_CFUNC_constructor, 0) };
        * = JS_SetConstructor(ctx, doc_ctor, doc_proto);
        const phu_fn = unsafe { JS_NewCFunction2(ctx, qjs_wld_doc_parse_html_unsafe, "parseHTMLUnsafe", 1, JS_CFUNC_generic, 0) };
        wldMarkNative(ctx, g, phu_fn, "parseHTMLUnsafe");
        unsafe { * = JS_DefinePropertyValueStr(ctx, doc_ctor, "parseHTMLUnsafe", phu_fn, JS_PROP_C_W_E); }
        const ph_fn = unsafe { JS_NewCFunction2(ctx, qjs_wld_doc_parse_html, "parseHTML", 1, JS_CFUNC_generic, 0) };
        wldMarkNative(ctx, g, ph_fn, "parseHTML");
        unsafe { * = JS_DefinePropertyValueStr(ctx, doc_ctor, "parseHTML", ph_fn, JS_PROP_C_W_E); }
        wldSetGlobalBoth(ctx, g, "Document", doc_ctor);
        wldMarkNative(ctx, g, doc_ctor, "Document");
        JS_FreeValue(ctx, doc_ctor);
    }
    JS_FreeValue(ctx, existing_doc_ctor);
    JS_FreeValue(ctx, node_proto);

    const main_doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    if (wldIsObj(main_doc)) {
        wldDefineDocLocation(ctx, g, main_doc);
    }

    if (wldIsObj(doc_proto)) {
        if (!wldHasOwnDesc(ctx, g, doc_proto, "doctype")) {
            wldDefinePropGetSet(ctx, doc_proto, "doctype", qjs_wld_doc_doctype_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        }

        if (!wldHasOwnDesc(ctx, g, doc_proto, "_readyState")) {
            if (wldIsObj(main_doc)) {
                const own_rs = wldGetOwnDesc(ctx, g, main_doc, "_readyState");
                const has_own_rs = !jsIsUndefined(own_rs) && !jsIsNull(own_rs);
                JS_FreeValue(ctx, own_rs);
                if (has_own_rs) {
                    const cur_rs = unsafe { JS_GetPropertyStr(ctx, main_doc, "_readyState") };
                    unsafe { * = JS_SetPropertyStr(ctx, main_doc, "__capsurf_readyStateVal", cur_rs); }
                    const rs_atom = JS_NewAtom(ctx, "_readyState");
                    * = JS_DeleteProperty(ctx, main_doc, rs_atom, 0);
                    JS_FreeAtom(ctx, rs_atom);
                }
            }
            wldDefinePropGetSet(ctx, doc_proto, "_readyState", qjs_wld_doc_priv_readystate_get, qjs_wld_doc_priv_readystate_set, JS_PROP_CONFIGURABLE);
        }

        if (!wldHasOwnDesc(ctx, g, doc_proto, "currentScript")) {
            wldDefinePropGetSet(ctx, doc_proto, "currentScript", qjs_wld_doc_currentscript_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        }
        if (!wldHasOwnDesc(ctx, g, doc_proto, "referrer")) {
            wldDefinePropGetSet(ctx, doc_proto, "referrer", qjs_wld_doc_referrer_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        }
        if (!wldHasOwnDesc(ctx, g, doc_proto, "styleSheets")) {
            wldDefinePropGetSet(ctx, doc_proto, "styleSheets", qjs_wld_doc_stylesheets_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        }
        if (!wldHasOwnDesc(ctx, g, doc_proto, "baseURI")) {
            wldDefinePropGetSet(ctx, doc_proto, "baseURI", qjs_wld_doc_baseuri_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        }
        if (!wldHasOwnDesc(ctx, g, doc_proto, "domain")) {
            wldDefinePropGetSet(ctx, doc_proto, "domain", qjs_wld_doc_domain_get, qjs_wld_doc_domain_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        }

        const title_desc = wldGetOwnDesc(ctx, g, doc_proto, "title");
        if (wldIsObj(title_desc)) {
            const orig_set = unsafe { JS_GetPropertyStr(ctx, title_desc, "set") };
            const orig_get = unsafe { JS_GetPropertyStr(ctx, title_desc, "get") };
            if (JS_IsFunction(ctx, orig_set)) {
                let tdata: [1]JSValue = [orig_set];
                const wrap_set = unsafe { JS_NewCFunctionData2(ctx, qjs_wld_doc_title_set_wrap, "title", 1, 0, 1, @ptrCast(&tdata[0])) };
                const t_atom = JS_NewAtom(ctx, "title");
                * = JS_DefinePropertyGetSet(ctx, doc_proto, t_atom, JS_DupValue(ctx, orig_get), wrap_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
                JS_FreeAtom(ctx, t_atom);
            }
            JS_FreeValue(ctx, orig_get);
            JS_FreeValue(ctx, orig_set);
        }
        JS_FreeValue(ctx, title_desc);

        if (!wldHasOwnDesc(ctx, g, doc_proto, "compatMode")) {
            wldDefinePropGetSet(ctx, doc_proto, "compatMode", qjs_wld_doc_compatmode_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        }
    }
    JS_FreeValue(ctx, main_doc);

    // ------------------------------------------------------------------------
    // Part D: Encoding Helpers on global & globalThis
    // ------------------------------------------------------------------------
    {
        const f1 = unsafe { JS_NewCFunction2(ctx, qjs_wld_resolve_encoding_label, "resolveEncodingLabel", 1, JS_CFUNC_generic, 0) };
        wldSetGlobalOnlyGt(ctx, g, "__capsurf_resolveEncodingLabel", f1);
        JS_FreeValue(ctx, f1);

        const f2 = unsafe { JS_NewCFunction2(ctx, qjs_wld_extract_charset_from_ct, "extractCharsetFromContentType", 1, JS_CFUNC_generic, 0) };
        wldSetGlobalOnlyGt(ctx, g, "__capsurf_extractCharsetFromContentType", f2);
        JS_FreeValue(ctx, f2);

        const f3 = unsafe { JS_NewCFunction2(ctx, qjs_wld_detect_charset_from_html, "detectCharsetFromHtmlString", 1, JS_CFUNC_generic, 0) };
        wldSetGlobalOnlyGt(ctx, g, "__capsurf_detectCharsetFromHtmlString", f3);
        JS_FreeValue(ctx, f3);

        const f4 = unsafe { JS_NewCFunction2(ctx, qjs_wld_detect_document_charset, "detectDocumentCharset", 1, JS_CFUNC_generic, 0) };
        wldSetGlobalOnlyGt(ctx, g, "__capsurf_detectDocumentCharset", f4);
        JS_FreeValue(ctx, f4);

        const f5 = unsafe { JS_NewCFunction2(ctx, qjs_wld_encode_query_in_charset, "encodeQueryInCharset", 3, JS_CFUNC_generic, 0) };
        wldSetGlobalOnlyGt(ctx, g, "__capsurf_encodeQueryInCharset", f5);
        JS_FreeValue(ctx, f5);

        const f6 = unsafe { JS_NewCFunction2(ctx, qjs_wld_encode_utf8_non_ascii, "encodeUtf8ComponentNonAscii", 1, JS_CFUNC_generic, 0) };
        wldSetGlobalOnlyGt(ctx, g, "__capsurf_encodeUtf8ComponentNonAscii", f6);
        JS_FreeValue(ctx, f6);
    }

    // ------------------------------------------------------------------------
    // Part E: Remaining WHATWG Document Members on docProto
    // ------------------------------------------------------------------------
    if (wldIsObj(doc_proto)) {
        if (!wldHasOwnDesc(ctx, g, doc_proto, "characterSet")) wldDefinePropGetSet(ctx, doc_proto, "characterSet", qjs_wld_doc_charset_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "charset")) wldDefinePropGetSet(ctx, doc_proto, "charset", qjs_wld_doc_charset_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "inputEncoding")) wldDefinePropGetSet(ctx, doc_proto, "inputEncoding", qjs_wld_doc_charset_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "contentType")) wldDefinePropGetSet(ctx, doc_proto, "contentType", qjs_wld_doc_contenttype_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "designMode")) wldDefinePropGetSet(ctx, doc_proto, "designMode", qjs_wld_doc_designmode_get, qjs_wld_doc_designmode_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "lastModified")) wldDefinePropGetSet(ctx, doc_proto, "lastModified", qjs_wld_doc_lastmodified_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "fullscreenEnabled")) wldDefinePropGetSet(ctx, doc_proto, "fullscreenEnabled", qjs_wld_doc_fullscreen_enabled_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "fullscreen")) wldDefinePropGetSet(ctx, doc_proto, "fullscreen", qjs_wld_doc_fullscreen_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "fullscreenElement")) wldDefinePropGetSet(ctx, doc_proto, "fullscreenElement", qjs_wld_doc_fullscreen_element_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);

        const exit_fs = unsafe { JS_NewCFunction2(ctx, qjs_wld_doc_exit_fullscreen, "exitFullscreen", 0, JS_CFUNC_generic, 0) };
        wldMarkNative(ctx, g, exit_fs, "exitFullscreen");
        unsafe { * = JS_DefinePropertyValueStr(ctx, doc_proto, "exitFullscreen", exit_fs, JS_PROP_C_W_E); }

        const el_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Element") };
        if (wldIsObj(el_ctor)) {
            const el_proto = unsafe { JS_GetPropertyStr(ctx, el_ctor, "prototype") };
            if (wldIsObj(el_proto)) {
                const cur_rfs = unsafe { JS_GetPropertyStr(ctx, el_proto, "requestFullscreen") };
                if (!jsToBool(ctx, cur_rfs)) {
                    const req_fs = unsafe { JS_NewCFunction2(ctx, qjs_wld_el_request_fullscreen, "requestFullscreen", 0, JS_CFUNC_generic, 0) };
                    wldMarkNative(ctx, g, req_fs, "requestFullscreen");
                    unsafe { * = JS_DefinePropertyValueStr(ctx, el_proto, "requestFullscreen", req_fs, JS_PROP_C_W_E); }
                }
                JS_FreeValue(ctx, cur_rfs);
            }
            JS_FreeValue(ctx, el_proto);
        }
        JS_FreeValue(ctx, el_ctor);

        const clr_v = unsafe { JS_GetPropertyStr(ctx, doc_proto, "clear") };
        if (!jsToBool(ctx, clr_v)) {
            const f = unsafe { JS_NewCFunction2(ctx, qjs_wld_doc_noop, "clear", 0, JS_CFUNC_generic, 0) };
            wldMarkNative(ctx, g, f, "clear");
            unsafe { * = JS_DefinePropertyValueStr(ctx, doc_proto, "clear", f, JS_PROP_C_W_E); }
        }
        JS_FreeValue(ctx, clr_v);

        const ce_v = unsafe { JS_GetPropertyStr(ctx, doc_proto, "captureEvents") };
        if (!jsToBool(ctx, ce_v)) {
            const f = unsafe { JS_NewCFunction2(ctx, qjs_wld_doc_noop, "captureEvents", 0, JS_CFUNC_generic, 0) };
            wldMarkNative(ctx, g, f, "captureEvents");
            unsafe { * = JS_DefinePropertyValueStr(ctx, doc_proto, "captureEvents", f, JS_PROP_C_W_E); }
        }
        JS_FreeValue(ctx, ce_v);

        const re_v = unsafe { JS_GetPropertyStr(ctx, doc_proto, "releaseEvents") };
        if (!jsToBool(ctx, re_v)) {
            const f = unsafe { JS_NewCFunction2(ctx, qjs_wld_doc_noop, "releaseEvents", 0, JS_CFUNC_generic, 0) };
            wldMarkNative(ctx, g, f, "releaseEvents");
            unsafe { * = JS_DefinePropertyValueStr(ctx, doc_proto, "releaseEvents", f, JS_PROP_C_W_E); }
        }
        JS_FreeValue(ctx, re_v);

        if (!wldHasOwnDesc(ctx, g, doc_proto, "scrollingElement")) wldDefinePropGetSet(ctx, doc_proto, "scrollingElement", qjs_wld_doc_scrolling_element_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "hidden")) wldDefinePropGetSet(ctx, doc_proto, "hidden", qjs_wld_doc_hidden_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "visibilityState")) wldDefinePropGetSet(ctx, doc_proto, "visibilityState", qjs_wld_doc_visibility_state_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "readyState")) wldDefinePropGetSet(ctx, doc_proto, "readyState", qjs_wld_doc_readystate_get, null, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "onreadystatechange")) wldDefinePropGetSet(ctx, doc_proto, "onreadystatechange", qjs_wld_doc_onreadystatechange_get, qjs_wld_doc_onreadystatechange_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);

        if (!wldHasOwnDesc(ctx, g, doc_proto, "fgColor")) wldDefinePropGetSet(ctx, doc_proto, "fgColor", qjs_wld_doc_fgcolor_get, qjs_wld_doc_fgcolor_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "linkColor")) wldDefinePropGetSet(ctx, doc_proto, "linkColor", qjs_wld_doc_linkcolor_get, qjs_wld_doc_linkcolor_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "vlinkColor")) wldDefinePropGetSet(ctx, doc_proto, "vlinkColor", qjs_wld_doc_vlinkcolor_get, qjs_wld_doc_vlinkcolor_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "alinkColor")) wldDefinePropGetSet(ctx, doc_proto, "alinkColor", qjs_wld_doc_alinkcolor_get, qjs_wld_doc_alinkcolor_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "bgColor")) wldDefinePropGetSet(ctx, doc_proto, "bgColor", qjs_wld_doc_bgcolor_get, qjs_wld_doc_bgcolor_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        if (!wldHasOwnDesc(ctx, g, doc_proto, "dir")) wldDefinePropGetSet(ctx, doc_proto, "dir", qjs_wld_doc_dir_get, qjs_wld_doc_dir_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    }
    JS_FreeValue(ctx, doc_proto);

    return jsUndefined();
}

pub fn registerWindowLifecycleAndDoc(ctx: *JSContext, global: JSValue) {
    webidlDefineMethod(ctx, global, "__capsurf_install_window_lifecycle_doc", qjs_install_window_lifecycle_doc, 0);
}
