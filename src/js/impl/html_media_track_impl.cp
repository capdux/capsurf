// src/js/impl/html_media_track_impl.cp
// Native CP implementation for TextTrackCueList, TextTrackCue, VTTCue, TrackEvent,
// TextTrack, TextTrackList, SIMPLE_HTML_CLASSES, HTMLTitleElement.text,
// HTMLFrameSetElement rows/cols, Window-reflecting event handlers, and processSubtreeTemplates.

import {
    JSRuntime,
    JSContext,
    JSValue,
    JSPropertyDescriptor,
    JS_NewObject,
    JS_NewArray,
    JS_IsFunction,
    JS_IsArray,
    JS_SetPrototype,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetProperty,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_NewAtom,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToBool,
    JS_ToInt32,
    JS_ToFloat64,
    JS_FreeValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_GetGlobalObject,
    JS_GetException,
    JS_PROP_C_W_E,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
    JS_TAG_OBJECT,
    JS_TAG_UNDEFINED,
    JS_TAG_NULL,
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

@c {
    fn JS_SetProperty(ctx: *JSContext, this_obj: JSValue, prop: u32, val: JSValue): i32;
    fn JS_GetOwnProperty(ctx: *JSContext, desc: *JSPropertyDescriptor, obj: JSValue, prop: u32): i32;
}
import {
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";
import { getBatch3RealmStateClassId } from "./html_classes_batch3_impl.cp";

struct HmtBatch3RealmStateView {
    media_state: JSValue,
}

// ============================================================================
// JS Helpers
// ============================================================================

fn hmtIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn hmtClearException(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn hmtCall0(ctx: *JSContext, func: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, func, this_val, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn hmtCall1(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue): JSValue {
    let args: [1]JSValue = [a0];
    return JS_Call(ctx, func, this_val, 1, unsafe { @ptrCast(&args[0]) });
}

fn hmtCall2(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue): JSValue {
    let args: [2]JSValue = [a0, a1];
    return JS_Call(ctx, func, this_val, 2, unsafe { @ptrCast(&args[0]) });
}

fn hmtObjectIs(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const is_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "is") };
    defer JS_FreeValue(ctx, is_fn);
    if (JS_IsFunction(ctx, is_fn)) {
        const res = hmtCall2(ctx, is_fn, obj_ctor, a, b);
        const eq = JS_ToBool(ctx, res) > 0;
        JS_FreeValue(ctx, res);
        return eq;
    }
    return false;
}

fn hmtToJsString(ctx: *JSContext, v: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const str_ctor = unsafe { JS_GetPropertyStr(ctx, g, "String") };
    defer JS_FreeValue(ctx, str_ctor);
    if (JS_IsFunction(ctx, str_ctor)) {
        return hmtCall1(ctx, str_ctor, jsUndefined(), v);
    }
    return JS_DupValue(ctx, v);
}

fn hmtGetArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    const lv = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    * = JS_ToInt32(ctx, &n, lv);
    return if (n > 0) @as(u32, @intCast(n)) else 0;
}

fn hmtIsAllDigits(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

fn hmtAsciiLowerSlice(buf: []u8, src: []const u8): []const u8 {
    const n = if (src.len < buf.len) src.len else buf.len;
    let i: usize = 0;
    while (i < n) : (i += 1) {
        const c = src[i];
        buf[i] = if (c >= 'A' && c <= 'Z') c + 32 else c;
    }
    return buf[0..n];
}

fn hmtGetLowerTagNameLen(ctx: *JSContext, el: JSValue, buf: []u8): usize {
    let tv = unsafe { JS_GetPropertyStr(ctx, el, "localName") };
    if (jsIsNull(tv) || jsIsUndefined(tv)) {
        JS_FreeValue(ctx, tv);
        tv = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsNull(tv) || jsIsUndefined(tv)) return 0;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) return 0;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    const n = if (s.len < buf.len) s.len else buf.len;
    let i: usize = 0;
    while (i < n) : (i += 1) {
        const c = s[i];
        buf[i] = if (c >= 'A' && c <= 'Z') c + 32 else c;
    }
    return n;
}

fn hmtMarkNative(ctx: *JSContext, global_obj: JSValue, ctor: JSValue, name: []const u8) {
    const mn = unsafe { JS_GetPropertyStr(ctx, global_obj, "markNative") };
    defer JS_FreeValue(ctx, mn);
    if (JS_IsFunction(ctx, mn)) {
        const nm = jsNewString(ctx, name);
        const res = hmtCall2(ctx, mn, global_obj, ctor, nm);
        if (jsIsException(res)) hmtClearException(ctx);
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, nm);
    }
}

fn hmtRegisterGlobal(ctx: *JSContext, global_obj: JSValue, name: [*:0]const u8, val: JSValue) {
    unsafe { * = JS_SetPropertyStr(ctx, global_obj, name, JS_DupValue(ctx, val)); }
    const gt = unsafe { JS_GetPropertyStr(ctx, global_obj, "globalThis") };
    if (hmtIsObj(gt) && !hmtObjectIs(ctx, gt, global_obj)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, name, JS_DupValue(ctx, val)); }
    }
    JS_FreeValue(ctx, gt);
    const win = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
    if (hmtIsObj(win)) {
        unsafe { * = JS_SetPropertyStr(ctx, win, name, val); }
    } else {
        JS_FreeValue(ctx, val);
    }
    JS_FreeValue(ctx, win);
}

fn hmtUpgradeElementIfAvail(ctx: *JSContext, node: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const upg = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_upgradeElement") };
    defer JS_FreeValue(ctx, upg);
    if (JS_IsFunction(ctx, upg)) {
        const res = hmtCall1(ctx, upg, jsUndefined(), node);
        if (!jsIsException(res) && !jsIsUndefined(res)) return res;
        if (jsIsException(res)) hmtClearException(ctx);
        JS_FreeValue(ctx, res);
    }
    return JS_DupValue(ctx, node);
}

fn hmtNewProxy(ctx: *JSContext, target: JSValue, handler: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const proxy_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Proxy") };
    defer JS_FreeValue(ctx, proxy_ctor);
    if (!JS_IsFunction(ctx, proxy_ctor)) return JS_DupValue(ctx, target);
    let args: [2]JSValue = [target, handler];
    return JS_CallConstructor(ctx, proxy_ctor, 2, unsafe { @ptrCast(&args[0]) });
}

fn hmtReflectGet(ctx: *JSContext, target: JSValue, prop: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const refl = unsafe { JS_GetPropertyStr(ctx, g, "Reflect") };
    defer JS_FreeValue(ctx, refl);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, refl, "get") };
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        return hmtCall2(ctx, fn_val, refl, target, prop);
    }
    const atom = JS_ValueToAtom(ctx, prop);
    const val = unsafe { JS_GetProperty(ctx, target, atom) };
    JS_FreeAtom(ctx, atom);
    return val;
}

fn hmtReflectHas(ctx: *JSContext, target: JSValue, prop: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const refl = unsafe { JS_GetPropertyStr(ctx, g, "Reflect") };
    defer JS_FreeValue(ctx, refl);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, refl, "has") };
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        return hmtCall2(ctx, fn_val, refl, target, prop);
    }
    return jsBool(false);
}

fn hmtReflectSet(ctx: *JSContext, target: JSValue, prop: JSValue, val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const refl = unsafe { JS_GetPropertyStr(ctx, g, "Reflect") };
    defer JS_FreeValue(ctx, refl);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, refl, "set") };
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        let args: [3]JSValue = [target, prop, val];
        return JS_Call(ctx, fn_val, refl, 3, unsafe { @ptrCast(&args[0]) });
    }
    const atom = JS_ValueToAtom(ctx, prop);
    * = JS_DefinePropertyValue(ctx, target, atom, JS_DupValue(ctx, val), JS_PROP_C_W_E);
    JS_FreeAtom(ctx, atom);
    return jsBool(true);
}

fn hmtIsSymbolIterator(ctx: *JSContext, prop: JSValue): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    defer JS_FreeValue(ctx, sym_iter);
    return hmtObjectIs(ctx, prop, sym_iter);
}

fn hmtGetSymbolIterator(ctx: *JSContext): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    return unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
}

fn hmtGetSymbolToStringTag(ctx: *JSContext): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    return unsafe { JS_GetPropertyStr(ctx, sym_ctor, "toStringTag") };
}

fn hmtHasOwnPropVal(ctx: *JSContext, obj: JSValue, prop: JSValue): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const has_own = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "hasOwn") };
    defer JS_FreeValue(ctx, has_own);
    if (JS_IsFunction(ctx, has_own)) {
        const r = hmtCall2(ctx, has_own, obj_ctor, obj, prop);
        const b = JS_ToBool(ctx, r) > 0;
        JS_FreeValue(ctx, r);
        return b;
    }
    return false;
}

fn hmtIsValidHtmlElementReceiver(ctx: *JSContext, obj: JSValue): bool {
    if (!hmtIsObj(obj)) return false;
    const ctor_key = jsNewString(ctx, "constructor");
    defer JS_FreeValue(ctx, ctor_key);
    if (hmtHasOwnPropVal(ctx, obj, ctor_key)) {
        const ctor = unsafe { JS_GetPropertyStr(ctx, obj, "constructor") };
        defer JS_FreeValue(ctx, ctor);
        if (hmtIsObj(ctor)) {
            const cproto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
            defer JS_FreeValue(ctx, cproto);
            if (hmtObjectIs(ctx, cproto, obj)) return false;
        }
    }
    const sym_tag = hmtGetSymbolToStringTag(ctx);
    defer JS_FreeValue(ctx, sym_tag);
    if (hmtHasOwnPropVal(ctx, obj, sym_tag)) return false;

    const ntv = unsafe { JS_GetPropertyStr(ctx, obj, "nodeType") };
    defer JS_FreeValue(ctx, ntv);
    let nt: i32 = 0;
    if (JS_ToInt32(ctx, &nt, ntv) < 0) {
        hmtClearException(ctx);
        return false;
    }
    return nt == 1;
}

fn hmtCallAttrGet(ctx: *JSContext, el: JSValue, attr: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let fn_val = unsafe { JS_GetPropertyStr(ctx, g, "nativeGetAttribute") };
    if (!JS_IsFunction(ctx, fn_val)) {
        JS_FreeValue(ctx, fn_val);
        fn_val = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    }
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    const k = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, k);
    return hmtCall1(ctx, fn_val, el, k);
}

fn hmtCallAttrSet(ctx: *JSContext, el: JSValue, attr: []const u8, val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let fn_val = unsafe { JS_GetPropertyStr(ctx, g, "nativeSetAttribute") };
    if (!JS_IsFunction(ctx, fn_val)) {
        JS_FreeValue(ctx, fn_val);
        fn_val = unsafe { JS_GetPropertyStr(ctx, el, "setAttribute") };
    }
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const k = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, k);
    return hmtCall2(ctx, fn_val, el, k, val);
}

fn hmtCallAttrHas(ctx: *JSContext, el: JSValue, attr: []const u8): bool {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, el, "hasAttribute") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) {
        const raw = hmtCallAttrGet(ctx, el, attr);
        const present = !jsIsNull(raw) && !jsIsUndefined(raw);
        JS_FreeValue(ctx, raw);
        return present;
    }
    const k = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, k);
    const r = hmtCall1(ctx, fn_val, el, k);
    const present = JS_ToBool(ctx, r) > 0;
    JS_FreeValue(ctx, r);
    return present;
}

fn hmtCallAttrRemove(ctx: *JSContext, el: JSValue, attr: []const u8) {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, el, "removeAttribute") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;
    const k = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, k);
    const r = hmtCall1(ctx, fn_val, el, k);
    JS_FreeValue(ctx, r);
}

// ============================================================================
// 1. TextTrackCueList
// ============================================================================

@c fn qjs_ttcl_iter_next(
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
    * = magic;
    const arr = unsafe { func_data[0] };
    const state = unsafe { func_data[1] };
    const iv = unsafe { JS_GetPropertyStr(ctx, state, "idx") };
    let idx: i32 = 0;
    * = JS_ToInt32(ctx, &idx, iv);
    JS_FreeValue(ctx, iv);
    const len = hmtGetArrayLen(ctx, arr);
    const res = JS_NewObject(ctx);
    if (idx >= 0 && @as(u32, @intCast(idx)) < len) {
        unsafe {
            * = JS_SetPropertyStr(ctx, state, "idx", jsInt(idx + 1));
            * = JS_SetPropertyStr(ctx, res, "value", JS_GetPropertyUint32(ctx, arr, @as(u32, @intCast(idx))));
            * = JS_SetPropertyStr(ctx, res, "done", jsBool(false));
        }
    } else {
        unsafe {
            * = JS_SetPropertyStr(ctx, res, "value", jsUndefined());
            * = JS_SetPropertyStr(ctx, res, "done", jsBool(true));
        }
    }
    return res;
}

@c fn qjs_ttcl_iter(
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
    * = magic;
    const get_cues_fn = unsafe { func_data[0] };
    const arr = hmtCall0(ctx, get_cues_fn, jsUndefined());
    if (jsIsException(arr)) return arr;
    defer JS_FreeValue(ctx, arr);
    const state = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, state, "idx", jsInt(0)); }
    defer JS_FreeValue(ctx, state);
    let data: [2]JSValue = [arr, state];
    const next_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_ttcl_iter_next, "next", 0, 0, 2, @ptrCast(&data[0])) };
    const iter_obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, iter_obj, "next", next_fn); }
    return iter_obj;
}

@c fn qjs_ttcl_proxy_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2) return jsUndefined();
    const t = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const get_cues_fn = unsafe { func_data[0] };

    if (hmtIsSymbolIterator(ctx, prop)) {
        let data: [1]JSValue = [get_cues_fn];
        return unsafe { JS_NewCFunctionData2(ctx, qjs_ttcl_iter, "", 0, 0, 1, @ptrCast(&data[0])) };
    }

    if (prop.tag == JS_TAG_STRING) {
        let plen: usize = 0;
        const pptr = JS_ToCStringLen2(ctx, &plen, prop, 0);
        if (pptr != null) {
            const ps = unsafe { pptr.?[0..plen] };
            const is_len = std.mem.eql(u8, ps, "length");
            const is_num = hmtIsAllDigits(ps);
            JS_FreeCString(ctx, pptr);
            if (is_len) {
                const arr = hmtCall0(ctx, get_cues_fn, jsUndefined());
                if (jsIsException(arr)) return arr;
                const alen = hmtGetArrayLen(ctx, arr);
                JS_FreeValue(ctx, arr);
                return jsInt(@as(i32, @intCast(alen)));
            }
            if (is_num) {
                let idx: i32 = 0;
                * = JS_ToInt32(ctx, &idx, prop);
                const arr = hmtCall0(ctx, get_cues_fn, jsUndefined());
                if (jsIsException(arr)) return arr;
                const alen = hmtGetArrayLen(ctx, arr);
                let out = jsUndefined();
                if (idx >= 0 && @as(u32, @intCast(idx)) < alen) {
                    out = JS_GetPropertyUint32(ctx, arr, @as(u32, @intCast(idx)));
                }
                JS_FreeValue(ctx, arr);
                return out;
            }
        }
    }
    return hmtReflectGet(ctx, t, prop);
}

@c fn qjs_ttcl_proxy_has(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 2) return jsBool(false);
    const t = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const get_cues_fn = unsafe { func_data[0] };
    if (prop.tag == JS_TAG_STRING) {
        let plen: usize = 0;
        const pptr = JS_ToCStringLen2(ctx, &plen, prop, 0);
        if (pptr != null) {
            const ps = unsafe { pptr.?[0..plen] };
            const is_len = std.mem.eql(u8, ps, "length");
            const is_num = hmtIsAllDigits(ps);
            JS_FreeCString(ctx, pptr);
            if (is_len) return jsBool(true);
            if (is_num) {
                let idx: i32 = 0;
                * = JS_ToInt32(ctx, &idx, prop);
                const arr = hmtCall0(ctx, get_cues_fn, jsUndefined());
                if (jsIsException(arr)) return arr;
                const alen = hmtGetArrayLen(ctx, arr);
                JS_FreeValue(ctx, arr);
                return jsBool(idx >= 0 && @as(u32, @intCast(idx)) < alen);
            }
        }
    }
    return hmtReflectHas(ctx, t, prop);
}

@c fn qjs_ttcl_proxy_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    * = func_data;
    if (argc < 3) return jsBool(false);
    const t = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const val = unsafe { argv[2] };
    if (prop.tag == JS_TAG_STRING) {
        let plen: usize = 0;
        const pptr = JS_ToCStringLen2(ctx, &plen, prop, 0);
        if (pptr != null) {
            const is_num = hmtIsAllDigits(unsafe { pptr.?[0..plen] });
            JS_FreeCString(ctx, pptr);
            if (is_num) return jsBool(false);
        }
    }
    return hmtReflectSet(ctx, t, prop, val);
}

fn hmtRequireTextTrackCueListBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!hmtIsObj(this_val)) return false;
    if (hmtHasOwnCtor(ctx, this_val)) return false;
    const atom = unsafe { JS_NewAtom(ctx, "_getCues") };
    let own_desc: JSPropertyDescriptor = undefined;
    const rc = unsafe { JS_GetOwnProperty(ctx, &own_desc, this_val, atom) };
    JS_FreeAtom(ctx, atom);
    if (rc < 0) {
        hmtClearException(ctx);
        return false;
    }
    if (rc == 0) return false;
    const ok = JS_IsFunction(ctx, own_desc.value);
    JS_FreeValue(ctx, own_desc.value);
    JS_FreeValue(ctx, own_desc.getter);
    JS_FreeValue(ctx, own_desc.setter);
    return ok;
}

fn hmtCreateTextTrackCueList(ctx: *JSContext, get_cues_fn: JSValue): JSValue {
    const obj = JS_NewObject(ctx);
    if (jsIsException(obj)) return obj;

    const g = JS_GetGlobalObject(ctx);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, "TextTrackCueList") };
    const proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
    JS_FreeValue(ctx, ctor);
    JS_FreeValue(ctx, g);
    if (hmtIsObj(proto)) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);

    unsafe { * = JS_SetPropertyStr(ctx, obj, "_getCues", JS_DupValue(ctx, get_cues_fn)); }

    let data: [1]JSValue = [get_cues_fn];
    const handler = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, handler, "get", JS_NewCFunctionData2(ctx, qjs_ttcl_proxy_get, "get", 2, 0, 1, @ptrCast(&data[0])));
        * = JS_SetPropertyStr(ctx, handler, "has", JS_NewCFunctionData2(ctx, qjs_ttcl_proxy_has, "has", 2, 0, 1, @ptrCast(&data[0])));
        * = JS_SetPropertyStr(ctx, handler, "set", JS_NewCFunctionData2(ctx, qjs_ttcl_proxy_set, "set", 3, 0, 1, @ptrCast(&data[0])));
    }
    const proxy = hmtNewProxy(ctx, obj, handler);
    JS_FreeValue(ctx, handler);
    JS_FreeValue(ctx, obj);
    return proxy;
}

@c fn qjs_ttcl_length_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTextTrackCueListBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const get_cues = unsafe { JS_GetPropertyStr(ctx, this_val, "_getCues") };
    defer JS_FreeValue(ctx, get_cues);
    if (!JS_IsFunction(ctx, get_cues)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const arr = hmtCall0(ctx, get_cues, this_val);
    if (jsIsException(arr)) return arr;
    const alen = hmtGetArrayLen(ctx, arr);
    JS_FreeValue(ctx, arr);
    return jsInt(@as(i32, @intCast(alen)));
}

@c fn qjs_ttcl_get_cue_by_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hmtRequireTextTrackCueListBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'getCueById' on 'TextTrackCueList': 1 argument required, but only 0 present.");
    const arg0 = unsafe { argv[0] };
    const s_val = hmtToJsString(ctx, arg0);
    if (jsIsException(s_val)) return s_val;
    defer JS_FreeValue(ctx, s_val);

    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, s_val, 0);
    if (sptr == null) return jsNull();
    const s_slice = unsafe { sptr.?[0..slen] };
    if (s_slice.len == 0) {
        JS_FreeCString(ctx, sptr);
        return jsNull();
    }

    const get_cues = unsafe { JS_GetPropertyStr(ctx, this_val, "_getCues") };
    defer JS_FreeValue(ctx, get_cues);
    if (!JS_IsFunction(ctx, get_cues)) {
        JS_FreeCString(ctx, sptr);
        return jsNull();
    }
    const arr = hmtCall0(ctx, get_cues, this_val);
    if (jsIsException(arr)) {
        JS_FreeCString(ctx, sptr);
        return arr;
    }
    defer JS_FreeValue(ctx, arr);

    const len = hmtGetArrayLen(ctx, arr);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const cue = JS_GetPropertyUint32(ctx, arr, i);
        if (hmtIsObj(cue)) {
            const cid = unsafe { JS_GetPropertyStr(ctx, cue, "id") };
            if (cid.tag == JS_TAG_STRING) {
                let clen: usize = 0;
                const cptr = JS_ToCStringLen2(ctx, &clen, cid, 0);
                if (cptr != null) {
                    const eq = std.mem.eql(u8, unsafe { cptr.?[0..clen] }, s_slice);
                    JS_FreeCString(ctx, cptr);
                    if (eq) {
                        JS_FreeValue(ctx, cid);
                        JS_FreeCString(ctx, sptr);
                        return cue;
                    }
                }
            }
            JS_FreeValue(ctx, cid);
        }
        JS_FreeValue(ctx, cue);
    }
    JS_FreeCString(ctx, sptr);
    return jsNull();
}

// ============================================================================
// 2. TextTrackCue & VTTCue
// ============================================================================

@c fn qjs_ttc_illegal_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_ev_wrap_call(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const fn_val = unsafe { func_data[0] };
    const ev = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return hmtCall1(ctx, fn_val, this_val, ev);
}

fn hmtRequireTextTrackCueBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!hmtIsObj(this_val)) return false;
    if (hmtHasOwnCtor(ctx, this_val)) return false;
    const atom = unsafe { JS_NewAtom(ctx, "_isTextTrackCue") };
    let own_desc: JSPropertyDescriptor = undefined;
    const rc = unsafe { JS_GetOwnProperty(ctx, &own_desc, this_val, atom) };
    JS_FreeAtom(ctx, atom);
    if (rc < 0) {
        hmtClearException(ctx);
        return false;
    }
    if (rc == 0) return false;
    const ok = JS_ToBool(ctx, own_desc.value) > 0;
    JS_FreeValue(ctx, own_desc.value);
    JS_FreeValue(ctx, own_desc.getter);
    JS_FreeValue(ctx, own_desc.setter);
    return ok;
}

@c fn qjs_ttc_ev_prop_get(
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
    if (!hmtRequireTextTrackCueBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const priv_key = unsafe { func_data[0] };
    const atom = JS_ValueToAtom(ctx, priv_key);
    const val = unsafe { JS_GetProperty(ctx, this_val, atom) };
    JS_FreeAtom(ctx, atom);
    if (jsIsUndefined(val)) {
        JS_FreeValue(ctx, val);
        return jsNull();
    }
    return val;
}

@c fn qjs_ttc_ev_prop_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    if (!hmtRequireTextTrackCueBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const priv_key = unsafe { func_data[0] };
    const wrap_key = unsafe { func_data[1] };
    const ev_type = unsafe { func_data[2] };

    const fn_val = if (JS_IsFunction(ctx, v)) JS_DupValue(ctx, v) else jsNull();

    const wrap_atom = JS_ValueToAtom(ctx, wrap_key);
    const old_wrap = unsafe { JS_GetProperty(ctx, this_val, wrap_atom) };
    if (JS_ToBool(ctx, old_wrap) > 0) {
        const rem_fn = unsafe { JS_GetPropertyStr(ctx, this_val, "removeEventListener") };
        if (JS_IsFunction(ctx, rem_fn)) {
            const rr = hmtCall2(ctx, rem_fn, this_val, ev_type, old_wrap);
            JS_FreeValue(ctx, rr);
        }
        JS_FreeValue(ctx, rem_fn);
        * = JS_DefinePropertyValue(ctx, this_val, wrap_atom, jsNull(), JS_PROP_C_W_E);
    }
    JS_FreeValue(ctx, old_wrap);

    const priv_atom = JS_ValueToAtom(ctx, priv_key);
    * = JS_DefinePropertyValue(ctx, this_val, priv_atom, JS_DupValue(ctx, fn_val), JS_PROP_C_W_E);
    JS_FreeAtom(ctx, priv_atom);

    if (JS_IsFunction(ctx, fn_val)) {
        const add_fn = unsafe { JS_GetPropertyStr(ctx, this_val, "addEventListener") };
        if (JS_IsFunction(ctx, add_fn)) {
            let wdata: [1]JSValue = [fn_val];
            const wrap = unsafe { JS_NewCFunctionData2(ctx, qjs_ev_wrap_call, "", 1, 0, 1, @ptrCast(&wdata[0])) };
            * = JS_DefinePropertyValue(ctx, this_val, wrap_atom, JS_DupValue(ctx, wrap), JS_PROP_C_W_E);
            const ar = hmtCall2(ctx, add_fn, this_val, ev_type, wrap);
            JS_FreeValue(ctx, ar);
            JS_FreeValue(ctx, wrap);
        }
        JS_FreeValue(ctx, add_fn);
    }
    JS_FreeAtom(ctx, wrap_atom);
    JS_FreeValue(ctx, fn_val);
    return jsUndefined();
}

fn hmtDefineCueEventProp(ctx: *JSContext, proto: JSValue, prop_name: []const u8, priv_name: []const u8, wrap_name: []const u8, ev_type: []const u8) {
    const pk = jsNewString(ctx, priv_name);
    const wk = jsNewString(ctx, wrap_name);
    const et = jsNewString(ctx, ev_type);
    defer JS_FreeValue(ctx, pk);
    defer JS_FreeValue(ctx, wk);
    defer JS_FreeValue(ctx, et);
    let gdata: [1]JSValue = [pk];
    let sdata: [3]JSValue = [pk, wk, et];
    const getter = unsafe { JS_NewCFunctionData2(ctx, qjs_ttc_ev_prop_get, "", 0, 0, 1, @ptrCast(&gdata[0])) };
    const setter = unsafe { JS_NewCFunctionData2(ctx, qjs_ttc_ev_prop_set, "", 1, 0, 3, @ptrCast(&sdata[0])) };
    const atom = JS_NewAtom(ctx, prop_name.ptr);
    * = JS_DefinePropertyGetSet(ctx, proto, atom, getter, setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
}

@c fn qjs_ttc_track_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTextTrackCueBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_track") };
    if (jsIsUndefined(v)) {
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

@c fn qjs_ttc_id_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTextTrackCueBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_id") };
    if (jsIsUndefined(v)) {
        JS_FreeValue(ctx, v);
        return jsNewString(ctx, "");
    }
    return v;
}

@c fn qjs_ttc_id_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hmtRequireTextTrackCueBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = hmtToJsString(ctx, v);
    if (jsIsException(s)) return s;
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_id", s); }
    return jsUndefined();
}

@c fn qjs_ttc_start_time_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTextTrackCueBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_startTime") };
    if (jsIsUndefined(v)) {
        JS_FreeValue(ctx, v);
        return jsInt(0);
    }
    return v;
}

@c fn qjs_ttc_start_time_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hmtRequireTextTrackCueBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let n: f64 = 0.0;
    if (JS_ToFloat64(ctx, &n, v) < 0) return jsException();
    if (!std.math.isFinite(n)) {
        return webidlThrowTypeError(ctx, "Failed to set the 'startTime' property on 'TextTrackCue': The provided double value is non-finite.");
    }
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_startTime", jsFloat(n)); }
    return jsUndefined();
}

@c fn qjs_ttc_end_time_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTextTrackCueBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_endTime") };
    if (jsIsUndefined(v)) {
        JS_FreeValue(ctx, v);
        return jsInt(0);
    }
    return v;
}

@c fn qjs_ttc_end_time_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hmtRequireTextTrackCueBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let n: f64 = 0.0;
    if (JS_ToFloat64(ctx, &n, v) < 0) return jsException();
    if (std.math.isNan(n) || (std.math.isInf(n) && n < 0.0)) {
        return webidlThrowTypeError(ctx, "Failed to set the 'endTime' property on 'TextTrackCue': The provided double value is non-finite.");
    }
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_endTime", jsFloat(n)); }
    return jsUndefined();
}

@c fn qjs_ttc_pause_on_exit_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTextTrackCueBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_pauseOnExit") };
    const b = JS_ToBool(ctx, v) > 0;
    JS_FreeValue(ctx, v);
    return jsBool(b);
}

@c fn qjs_ttc_pause_on_exit_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hmtRequireTextTrackCueBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const b = JS_ToBool(ctx, v) > 0;
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_pauseOnExit", jsBool(b)); }
    return jsUndefined();
}

@c fn qjs_vtt_cue_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 3) {
        return webidlThrowTypeError(ctx, "Failed to construct 'VTTCue': 3 arguments required.");
    }
    let st: f64 = 0.0;
    let et: f64 = 0.0;
    if (JS_ToFloat64(ctx, &st, unsafe { argv[0] }) < 0) return jsException();
    if (JS_ToFloat64(ctx, &et, unsafe { argv[1] }) < 0) return jsException();
    if (!std.math.isFinite(st)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'VTTCue': startTime is non-finite.");
    }
    if (std.math.isNan(et) || (std.math.isInf(et) && et < 0.0)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'VTTCue': endTime is non-finite.");
    }
    const text_js = hmtToJsString(ctx, unsafe { argv[2] });
    if (jsIsException(text_js)) return text_js;

    const obj = JS_NewObject(ctx);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, text_js);
        return obj;
    }

    const g = JS_GetGlobalObject(ctx);
    let proto = jsUndefined();
    if (hmtIsObj(this_val)) {
        proto = unsafe { JS_GetPropertyStr(ctx, this_val, "prototype") };
    }
    if (!hmtIsObj(proto)) {
        JS_FreeValue(ctx, proto);
        const ctor = unsafe { JS_GetPropertyStr(ctx, g, "VTTCue") };
        proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
        JS_FreeValue(ctx, ctor);
    }
    if (hmtIsObj(proto)) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);

    const et_ctor = unsafe { JS_GetPropertyStr(ctx, g, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor)) {
        const er = hmtCall0(ctx, et_ctor, obj);
        JS_FreeValue(ctx, er);
    }
    JS_FreeValue(ctx, et_ctor);
    JS_FreeValue(ctx, g);

    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "_isTextTrackCue", jsBool(true));
        * = JS_SetPropertyStr(ctx, obj, "_id", jsNewString(ctx, ""));
        * = JS_SetPropertyStr(ctx, obj, "_startTime", jsFloat(st));
        * = JS_SetPropertyStr(ctx, obj, "_endTime", jsFloat(et));
        * = JS_SetPropertyStr(ctx, obj, "_pauseOnExit", jsBool(false));
        * = JS_SetPropertyStr(ctx, obj, "text", text_js);
        * = JS_SetPropertyStr(ctx, obj, "_track", jsNull());
    }
    return obj;
}

// ============================================================================
// 3. TrackEvent
// ============================================================================

fn hmtRequireTrackEventBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!hmtIsObj(this_val)) return false;
    if (hmtHasOwnCtor(ctx, this_val)) return false;
    const atom = unsafe { JS_NewAtom(ctx, "_isTrackEvent") };
    let own_desc: JSPropertyDescriptor = undefined;
    const rc = unsafe { JS_GetOwnProperty(ctx, &own_desc, this_val, atom) };
    JS_FreeAtom(ctx, atom);
    if (rc < 0) {
        hmtClearException(ctx);
        return false;
    }
    if (rc == 0) return false;
    const ok = JS_ToBool(ctx, own_desc.value) > 0;
    JS_FreeValue(ctx, own_desc.value);
    JS_FreeValue(ctx, own_desc.getter);
    JS_FreeValue(ctx, own_desc.setter);
    return ok;
}

@c fn qjs_track_event_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'TrackEvent': 1 argument required.");
    }
    const ev_type = unsafe { argv[0] };
    const init_dict = if (argc >= 2) unsafe { argv[1] } else jsUndefined();

    const obj = JS_NewObject(ctx);
    if (jsIsException(obj)) return obj;

    const g = JS_GetGlobalObject(ctx);
    let proto = jsUndefined();
    if (hmtIsObj(this_val)) {
        proto = unsafe { JS_GetPropertyStr(ctx, this_val, "prototype") };
    }
    if (!hmtIsObj(proto)) {
        JS_FreeValue(ctx, proto);
        const ctor = unsafe { JS_GetPropertyStr(ctx, g, "TrackEvent") };
        proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
        JS_FreeValue(ctx, ctor);
    }
    if (hmtIsObj(proto)) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);

    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    if (JS_IsFunction(ctx, ev_ctor)) {
        const er = hmtCall2(ctx, ev_ctor, obj, ev_type, init_dict);
        JS_FreeValue(ctx, er);
    }
    JS_FreeValue(ctx, ev_ctor);
    JS_FreeValue(ctx, g);

    let track_val = jsNull();
    if (hmtIsObj(init_dict)) {
        const tv = unsafe { JS_GetPropertyStr(ctx, init_dict, "track") };
        if (!jsIsUndefined(tv)) {
            track_val = tv;
        } else {
            JS_FreeValue(ctx, tv);
        }
    }
    unsafe { * = JS_DefinePropertyValueStr(ctx, obj, "_isTrackEvent", jsBool(true), 0); }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "_track", track_val); }
    return obj;
}

@c fn qjs_track_event_track_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTrackEventBrand(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_track") };
    if (jsIsUndefined(v)) {
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

// ============================================================================
// 4. TextTrack
// ============================================================================

fn hmtIsValidTrackKind(s: []const u8): bool {
    return std.mem.eql(u8, s, "subtitles") ||
        std.mem.eql(u8, s, "captions") ||
        std.mem.eql(u8, s, "descriptions") ||
        std.mem.eql(u8, s, "chapters") ||
        std.mem.eql(u8, s, "metadata");
}

fn hmtIsValidTrackMode(s: []const u8): bool {
    return std.mem.eql(u8, s, "disabled") ||
        std.mem.eql(u8, s, "hidden") ||
        std.mem.eql(u8, s, "showing");
}

@c fn qjs_tt_cue_cmp(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsInt(0);
    const a = unsafe { argv[0] };
    const b = unsafe { argv[1] };
    const ast_v = unsafe { JS_GetPropertyStr(ctx, a, "startTime") };
    const bst_v = unsafe { JS_GetPropertyStr(ctx, b, "startTime") };
    let ast: f64 = 0.0;
    let bst: f64 = 0.0;
    * = JS_ToFloat64(ctx, &ast, ast_v);
    * = JS_ToFloat64(ctx, &bst, bst_v);
    JS_FreeValue(ctx, ast_v);
    JS_FreeValue(ctx, bst_v);
    if (ast != bst) return jsFloat(ast - bst);

    const aet_v = unsafe { JS_GetPropertyStr(ctx, a, "endTime") };
    const bet_v = unsafe { JS_GetPropertyStr(ctx, b, "endTime") };
    let aet: f64 = 0.0;
    let bet: f64 = 0.0;
    * = JS_ToFloat64(ctx, &aet, aet_v);
    * = JS_ToFloat64(ctx, &bet, bet_v);
    JS_FreeValue(ctx, aet_v);
    JS_FreeValue(ctx, bet_v);
    return jsFloat(bet - aet);
}

@c fn qjs_tt_sorted_cues(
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
    * = magic;
    const track = unsafe { func_data[0] };
    const cues_arr = unsafe { JS_GetPropertyStr(ctx, track, "_cuesArr") };
    defer JS_FreeValue(ctx, cues_arr);
    const slice_fn = unsafe { JS_GetPropertyStr(ctx, cues_arr, "slice") };
    defer JS_FreeValue(ctx, slice_fn);
    if (!JS_IsFunction(ctx, slice_fn)) return JS_NewArray(ctx);
    const copy = hmtCall0(ctx, slice_fn, cues_arr);
    if (jsIsException(copy)) return copy;
    const sort_fn = unsafe { JS_GetPropertyStr(ctx, copy, "sort") };
    defer JS_FreeValue(ctx, sort_fn);
    if (JS_IsFunction(ctx, sort_fn)) {
        const cmp_fn = unsafe { JS_NewCFunction2(ctx, qjs_tt_cue_cmp, "cmp", 2, JS_CFUNC_generic, 0) };
        const sorted = hmtCall1(ctx, sort_fn, copy, cmp_fn);
        JS_FreeValue(ctx, cmp_fn);
        JS_FreeValue(ctx, copy);
        return sorted;
    }
    return copy;
}

@c fn qjs_tt_get_active_cues(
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
    * = magic;
    const track = unsafe { func_data[0] };
    return unsafe { JS_GetPropertyStr(ctx, track, "_activeCuesArr") };
}

fn hmtGetMediaStateForTrack(ctx: *JSContext, media_el: JSValue): JSValue {
    if (!hmtIsObj(media_el)) return jsUndefined();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const holder = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_batch3_realm_state") };
    defer JS_FreeValue(ctx, holder);
    if (ptr := JS_GetOpaque(holder, getBatch3RealmStateClassId())) {
        const s = unsafe { @as(*HmtBatch3RealmStateView, @ptrCast(ptr)) };
        if (hmtIsObj(s.media_state)) {
            const get_fn = unsafe { JS_GetPropertyStr(ctx, s.media_state, "get") };
            defer JS_FreeValue(ctx, get_fn);
            if (JS_IsFunction(ctx, get_fn)) {
                return hmtCall1(ctx, get_fn, s.media_state, media_el);
            }
        }
    }
    return jsUndefined();
}

fn hmtSyncActiveCues(ctx: *JSContext, track: JSValue) {
    if (!hmtIsObj(track)) return;
    const active_arr = unsafe { JS_GetPropertyStr(ctx, track, "_activeCuesArr") };
    defer JS_FreeValue(ctx, active_arr);
    if (!hmtIsObj(active_arr)) return;
    unsafe { * = JS_SetPropertyStr(ctx, active_arr, "length", jsInt(0)); }

    const mode_v = unsafe { JS_GetPropertyStr(ctx, track, "_mode") };
    defer JS_FreeValue(ctx, mode_v);
    if (mode_v.tag == JS_TAG_STRING) {
        let mlen: usize = 0;
        const mptr = JS_ToCStringLen2(ctx, &mlen, mode_v, 0);
        if (mptr != null) {
            const is_dis = std.mem.eql(u8, unsafe { mptr.?[0..mlen] }, "disabled");
            JS_FreeCString(ctx, mptr);
            if (is_dis) return;
        }
    }

    let media_el = unsafe { JS_GetPropertyStr(ctx, track, "_mediaEl") };
    if (JS_ToBool(ctx, media_el) <= 0) {
        JS_FreeValue(ctx, media_el);
        const tel = unsafe { JS_GetPropertyStr(ctx, track, "_trackEl") };
        if (hmtIsObj(tel)) {
            media_el = unsafe { JS_GetPropertyStr(ctx, tel, "parentNode") };
        } else {
            media_el = jsNull();
        }
        JS_FreeValue(ctx, tel);
    }
    defer JS_FreeValue(ctx, media_el);
    if (!hmtIsObj(media_el)) return;

    const mst = hmtGetMediaStateForTrack(ctx, media_el);
    defer JS_FreeValue(ctx, mst);
    if (!hmtIsObj(mst)) return;

    const hp_v = unsafe { JS_GetPropertyStr(ctx, mst, "_hasPlayed") };
    const has_played = JS_ToBool(ctx, hp_v) > 0;
    JS_FreeValue(ctx, hp_v);
    if (!has_played) return;

    const ct_v = unsafe { JS_GetPropertyStr(ctx, mst, "currentTime") };
    let cur_t: f64 = 0.0;
    if (JS_ToFloat64(ctx, &cur_t, ct_v) < 0) {
        hmtClearException(ctx);
        cur_t = 0.0;
    }
    JS_FreeValue(ctx, ct_v);

    const cues_arr = unsafe { JS_GetPropertyStr(ctx, track, "_cuesArr") };
    defer JS_FreeValue(ctx, cues_arr);
    const len = hmtGetArrayLen(ctx, cues_arr);
    const push_fn = unsafe { JS_GetPropertyStr(ctx, active_arr, "push") };
    defer JS_FreeValue(ctx, push_fn);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const c = JS_GetPropertyUint32(ctx, cues_arr, i);
        if (hmtIsObj(c)) {
            const st_v = unsafe { JS_GetPropertyStr(ctx, c, "startTime") };
            const et_v = unsafe { JS_GetPropertyStr(ctx, c, "endTime") };
            let st: f64 = 0.0;
            let et: f64 = 0.0;
            * = JS_ToFloat64(ctx, &st, st_v);
            * = JS_ToFloat64(ctx, &et, et_v);
            JS_FreeValue(ctx, st_v);
            JS_FreeValue(ctx, et_v);
            if (st <= cur_t && cur_t < et && JS_IsFunction(ctx, push_fn)) {
                const pr = hmtCall1(ctx, push_fn, active_arr, c);
                JS_FreeValue(ctx, pr);
            }
        }
        JS_FreeValue(ctx, c);
    }
}

@c fn qjs_tt_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_tt_create_internal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const track_el = if (argc >= 1 && JS_ToBool(ctx, unsafe { argv[0] }) > 0) JS_DupValue(ctx, unsafe { argv[0] }) else jsNull();
    const manual_opts = if (argc >= 2 && JS_ToBool(ctx, unsafe { argv[1] }) > 0) JS_DupValue(ctx, unsafe { argv[1] }) else jsNull();

    const obj = JS_NewObject(ctx);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, track_el);
        JS_FreeValue(ctx, manual_opts);
        return obj;
    }

    const g = JS_GetGlobalObject(ctx);
    let proto = jsUndefined();
    if (hmtIsObj(this_val)) {
        proto = unsafe { JS_GetPropertyStr(ctx, this_val, "prototype") };
    }
    if (!hmtIsObj(proto)) {
        JS_FreeValue(ctx, proto);
        const ctor = unsafe { JS_GetPropertyStr(ctx, g, "TextTrack") };
        proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
        JS_FreeValue(ctx, ctor);
    }
    if (hmtIsObj(proto)) {
        * = JS_SetPrototype(ctx, obj, proto);
    }
    JS_FreeValue(ctx, proto);

    const et_ctor = unsafe { JS_GetPropertyStr(ctx, g, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor)) {
        const er = hmtCall0(ctx, et_ctor, obj);
        JS_FreeValue(ctx, er);
    }
    JS_FreeValue(ctx, et_ctor);

    const is_manual = !jsIsNull(manual_opts);
    let init_mode: []const u8 = if (is_manual) "hidden" else "disabled";
    if (!is_manual && track_el.tag == JS_TAG_OBJECT) {
        const has_attr_fn = unsafe { JS_GetPropertyStr(ctx, track_el, "hasAttribute") };
        if (JS_IsFunction(ctx, has_attr_fn)) {
            const def_s = jsNewString(ctx, "default");
            const hr = hmtCall1(ctx, has_attr_fn, track_el, def_s);
            JS_FreeValue(ctx, def_s);
            if (!jsIsException(hr) && JS_ToBool(ctx, hr) > 0) {
                init_mode = "showing";
            }
            if (jsIsException(hr)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            } else {
                JS_FreeValue(ctx, hr);
            }
        }
        JS_FreeValue(ctx, has_attr_fn);
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "_isTextTrack", jsBool(true));
        * = JS_SetPropertyStr(ctx, obj, "_trackEl", track_el);
        * = JS_SetPropertyStr(ctx, obj, "_manualOpts", manual_opts);
        * = JS_SetPropertyStr(ctx, obj, "_mode", jsNewString(ctx, init_mode));
        * = JS_SetPropertyStr(ctx, obj, "_cuesArr", JS_NewArray(ctx));
        * = JS_SetPropertyStr(ctx, obj, "_activeCuesArr", JS_NewArray(ctx));
    }

    JS_FreeValue(ctx, g);

    let tdata: [1]JSValue = [obj];
    const sorted_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_tt_sorted_cues, "sortedCues", 0, 0, 1, @ptrCast(&tdata[0])) };
    const active_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_tt_get_active_cues, "", 0, 0, 1, @ptrCast(&tdata[0])) };

    const clist = hmtCreateTextTrackCueList(ctx, sorted_fn);
    unsafe { * = JS_SetPropertyStr(ctx, obj, "_cuesList", clist); }
    const alist = hmtCreateTextTrackCueList(ctx, active_fn);
    unsafe { * = JS_SetPropertyStr(ctx, obj, "_activeCuesList", alist); }
    JS_FreeValue(ctx, sorted_fn);
    JS_FreeValue(ctx, active_fn);

    return obj;
}

fn hmtRequireTextTrackBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!hmtIsObj(this_val)) return false;
    if (hmtHasOwnCtor(ctx, this_val)) return false;
    const atom = unsafe { JS_NewAtom(ctx, "_isTextTrack") };
    let own_desc: JSPropertyDescriptor = undefined;
    const rc = unsafe { JS_GetOwnProperty(ctx, &own_desc, this_val, atom) };
    JS_FreeAtom(ctx, atom);
    if (rc < 0) {
        hmtClearException(ctx);
        return false;
    }
    if (rc == 0) return false;
    const ok = JS_ToBool(ctx, own_desc.value) > 0;
    JS_FreeValue(ctx, own_desc.value);
    JS_FreeValue(ctx, own_desc.getter);
    JS_FreeValue(ctx, own_desc.setter);
    return ok;
}

@c fn qjs_tt_kind_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTextTrackBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const mopts = unsafe { JS_GetPropertyStr(ctx, this_val, "_manualOpts") };
    if (JS_ToBool(ctx, mopts) > 0) {
        const k = unsafe { JS_GetPropertyStr(ctx, mopts, "kind") };
        JS_FreeValue(ctx, mopts);
        return k;
    }
    JS_FreeValue(ctx, mopts);

    const tel = unsafe { JS_GetPropertyStr(ctx, this_val, "_trackEl") };
    defer JS_FreeValue(ctx, tel);
    if (!hmtIsObj(tel)) return jsNewString(ctx, "subtitles");
    const attr = hmtCallAttrGet(ctx, tel, "kind");
    defer JS_FreeValue(ctx, attr);
    if (jsIsNull(attr) || jsIsUndefined(attr)) return jsNewString(ctx, "subtitles");

    const s_val = hmtToJsString(ctx, attr);
    if (jsIsException(s_val)) return s_val;
    defer JS_FreeValue(ctx, s_val);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, s_val, 0);
    if (ptr == null) return jsNewString(ctx, "metadata");
    defer JS_FreeCString(ctx, ptr);
    let lbuf: [64]u8 = [0; 64];
    const lower = hmtAsciiLowerSlice(&lbuf, unsafe { ptr.?[0..len] });
    if (unsafe { ptr.?[0..len] }.len <= 64 && hmtIsValidTrackKind(lower)) {
        return jsNewString(ctx, lower);
    }
    return jsNewString(ctx, "metadata");
}

fn hmtTrackAttrOrManualGet(ctx: *JSContext, this_val: JSValue, manual_prop: [*:0]const u8, attr_name: []const u8, empty_on_manual: bool): JSValue {
    const mopts = unsafe { JS_GetPropertyStr(ctx, this_val, "_manualOpts") };
    if (JS_ToBool(ctx, mopts) > 0) {
        if (empty_on_manual) {
            JS_FreeValue(ctx, mopts);
            return jsNewString(ctx, "");
        }
        const v = unsafe { JS_GetPropertyStr(ctx, mopts, manual_prop) };
        JS_FreeValue(ctx, mopts);
        return v;
    }
    JS_FreeValue(ctx, mopts);

    const tel = unsafe { JS_GetPropertyStr(ctx, this_val, "_trackEl") };
    defer JS_FreeValue(ctx, tel);
    if (!hmtIsObj(tel)) return jsNewString(ctx, "");
    const attr = hmtCallAttrGet(ctx, tel, attr_name);
    if (JS_ToBool(ctx, attr) > 0) return attr;
    JS_FreeValue(ctx, attr);
    return jsNewString(ctx, "");
}

@c fn qjs_tt_label_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTextTrackBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return hmtTrackAttrOrManualGet(ctx, this_val, "label", "label", false);
}

@c fn qjs_tt_language_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTextTrackBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return hmtTrackAttrOrManualGet(ctx, this_val, "language", "srclang", false);
}

@c fn qjs_tt_id_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTextTrackBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return hmtTrackAttrOrManualGet(ctx, this_val, "id", "id", true);
}

@c fn qjs_tt_in_band_metadata_track_dispatch_type_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTextTrackBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewString(ctx, "");
}

@c fn qjs_tt_mode_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTextTrackBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return unsafe { JS_GetPropertyStr(ctx, this_val, "_mode") };
}

@c fn qjs_tt_mode_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hmtRequireTextTrackBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s_val = hmtToJsString(ctx, v);
    if (jsIsException(s_val)) return s_val;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, s_val, 0);
    if (ptr != null) {
        const valid = hmtIsValidTrackMode(unsafe { ptr.?[0..len] });
        JS_FreeCString(ctx, ptr);
        if (valid) {
            unsafe { * = JS_SetPropertyStr(ctx, this_val, "_mode", s_val); }
            return jsUndefined();
        }
    }
    JS_FreeValue(ctx, s_val);
    return jsUndefined();
}

@c fn qjs_tt_cues_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTextTrackBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const mv = unsafe { JS_GetPropertyStr(ctx, this_val, "_mode") };
    defer JS_FreeValue(ctx, mv);
    if (mv.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, mv, 0);
        if (ptr != null) {
            const is_dis = std.mem.eql(u8, unsafe { ptr.?[0..len] }, "disabled");
            JS_FreeCString(ctx, ptr);
            if (is_dis) return jsNull();
        }
    }
    return unsafe { JS_GetPropertyStr(ctx, this_val, "_cuesList") };
}

@c fn qjs_tt_active_cues_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTextTrackBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const mv = unsafe { JS_GetPropertyStr(ctx, this_val, "_mode") };
    defer JS_FreeValue(ctx, mv);
    if (mv.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, mv, 0);
        if (ptr != null) {
            const is_dis = std.mem.eql(u8, unsafe { ptr.?[0..len] }, "disabled");
            JS_FreeCString(ctx, ptr);
            if (is_dis) return jsNull();
        }
    }
    return unsafe { JS_GetPropertyStr(ctx, this_val, "_activeCuesList") };
}

@c fn qjs_tt_add_cue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hmtRequireTextTrackBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'addCue' on 'TextTrack': 1 argument required, but only 0 present.");
    const cue = unsafe { argv[0] };
    if (!hmtIsObj(cue)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'addCue' on 'TextTrack': parameter 1 is not of type 'TextTrackCue'.");
    }
    const old_track = unsafe { JS_GetPropertyStr(ctx, cue, "track") };
    if (hmtIsObj(old_track) && !hmtObjectIs(ctx, old_track, this_val)) {
        const rem_fn = unsafe { JS_GetPropertyStr(ctx, old_track, "removeCue") };
        if (JS_IsFunction(ctx, rem_fn)) {
            const rr = hmtCall1(ctx, rem_fn, old_track, cue);
            JS_FreeValue(ctx, rr);
        }
        JS_FreeValue(ctx, rem_fn);
    }
    JS_FreeValue(ctx, old_track);

    const cues_arr = unsafe { JS_GetPropertyStr(ctx, this_val, "_cuesArr") };
    defer JS_FreeValue(ctx, cues_arr);
    const idx_fn = unsafe { JS_GetPropertyStr(ctx, cues_arr, "indexOf") };
    defer JS_FreeValue(ctx, idx_fn);
    let idx: i32 = -1;
    if (JS_IsFunction(ctx, idx_fn)) {
        const iv = hmtCall1(ctx, idx_fn, cues_arr, cue);
        * = JS_ToInt32(ctx, &idx, iv);
        JS_FreeValue(ctx, iv);
    }
    if (idx == -1) {
        const push_fn = unsafe { JS_GetPropertyStr(ctx, cues_arr, "push") };
        if (JS_IsFunction(ctx, push_fn)) {
            const pr = hmtCall1(ctx, push_fn, cues_arr, cue);
            JS_FreeValue(ctx, pr);
        }
        JS_FreeValue(ctx, push_fn);
        unsafe { * = JS_SetPropertyStr(ctx, cue, "_track", JS_DupValue(ctx, this_val)); }
        hmtSyncActiveCues(ctx, this_val);
    }
    return jsUndefined();
}

@c fn qjs_tt_remove_cue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hmtRequireTextTrackBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'removeCue' on 'TextTrack': 1 argument required, but only 0 present.");
    const cue = unsafe { argv[0] };
    const cues_arr = unsafe { JS_GetPropertyStr(ctx, this_val, "_cuesArr") };
    defer JS_FreeValue(ctx, cues_arr);
    const idx_fn = unsafe { JS_GetPropertyStr(ctx, cues_arr, "indexOf") };
    defer JS_FreeValue(ctx, idx_fn);
    let idx: i32 = -1;
    if (JS_IsFunction(ctx, idx_fn)) {
        const iv = hmtCall1(ctx, idx_fn, cues_arr, cue);
        * = JS_ToInt32(ctx, &idx, iv);
        JS_FreeValue(ctx, iv);
    }
    if (idx == -1) {
        return webidlThrowDOMException(ctx, "The cue was not found in the track.", "NotFoundError");
    }
    const splice_fn = unsafe { JS_GetPropertyStr(ctx, cues_arr, "splice") };
    defer JS_FreeValue(ctx, splice_fn);
    if (JS_IsFunction(ctx, splice_fn)) {
        const sr = hmtCall2(ctx, splice_fn, cues_arr, jsInt(idx), jsInt(1));
        JS_FreeValue(ctx, sr);
    }
    if (hmtIsObj(cue)) {
        unsafe { * = JS_SetPropertyStr(ctx, cue, "_track", jsNull()); }
    }
    hmtSyncActiveCues(ctx, this_val);
    return jsUndefined();
}

@c fn qjs_simple_ev_prop_get(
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
    if (!hmtRequireTextTrackBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const priv_key = unsafe { func_data[0] };
    const atom = JS_ValueToAtom(ctx, priv_key);
    const val = unsafe { JS_GetProperty(ctx, this_val, atom) };
    JS_FreeAtom(ctx, atom);
    if (jsIsUndefined(val)) {
        JS_FreeValue(ctx, val);
        return jsNull();
    }
    return val;
}

@c fn qjs_simple_ev_prop_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    if (!hmtRequireTextTrackCueBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const priv_key = unsafe { func_data[0] };
    const atom = JS_ValueToAtom(ctx, priv_key);
    const stored = if (JS_IsFunction(ctx, v)) JS_DupValue(ctx, v) else jsNull();
    * = JS_DefinePropertyValue(ctx, this_val, atom, stored, JS_PROP_C_W_E);
    JS_FreeAtom(ctx, atom);
    return jsUndefined();
}

fn hmtDefineSimpleEventProp(ctx: *JSContext, proto: JSValue, prop_name: []const u8, priv_name: []const u8) {
    const pk = jsNewString(ctx, priv_name);
    defer JS_FreeValue(ctx, pk);
    let data: [1]JSValue = [pk];
    const getter = unsafe { JS_NewCFunctionData2(ctx, qjs_simple_ev_prop_get, "", 0, 0, 1, @ptrCast(&data[0])) };
    const setter = unsafe { JS_NewCFunctionData2(ctx, qjs_simple_ev_prop_set, "", 1, 0, 1, @ptrCast(&data[0])) };
    const atom = JS_NewAtom(ctx, prop_name.ptr);
    * = JS_DefinePropertyGetSet(ctx, proto, atom, getter, setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
}

@c fn qjs_ttl_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn hmtHasOwnCtor(ctx: *JSContext, this_val: JSValue): bool {
    if (!hmtIsObj(this_val)) return false;
    const ctor_atom = unsafe { JS_NewAtom(ctx, "constructor") };
    let own_desc: JSPropertyDescriptor = undefined;
    const rc = unsafe { JS_GetOwnProperty(ctx, &own_desc, this_val, ctor_atom) };
    JS_FreeAtom(ctx, ctor_atom);
    if (rc < 0) {
        hmtClearException(ctx);
        return false;
    }
    if (rc > 0) {
        JS_FreeValue(ctx, own_desc.value);
        JS_FreeValue(ctx, own_desc.getter);
        JS_FreeValue(ctx, own_desc.setter);
        return true;
    }
    return false;
}

fn hmtRequireTextTrackListBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!hmtIsObj(this_val)) return false;
    if (hmtHasOwnCtor(ctx, this_val)) return false;
    const atom = unsafe { JS_NewAtom(ctx, "_isTextTrackList") };
    let own_desc: JSPropertyDescriptor = undefined;
    const rc = unsafe { JS_GetOwnProperty(ctx, &own_desc, this_val, atom) };
    JS_FreeAtom(ctx, atom);
    if (rc < 0) {
        hmtClearException(ctx);
        return false;
    }
    if (rc == 0) return false;
    const ok = JS_ToBool(ctx, own_desc.value) > 0;
    JS_FreeValue(ctx, own_desc.value);
    JS_FreeValue(ctx, own_desc.getter);
    JS_FreeValue(ctx, own_desc.setter);
    return ok;
}

@c fn qjs_ttl_length_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireTextTrackListBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(0);
}

@c fn qjs_ttl_get_track_by_id_proto(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argv;
    if (!hmtRequireTextTrackListBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'getTrackById' on 'TextTrackList': 1 argument required, but only 0 present.");
    return jsNull();
}

fn hmtTtlEventStorageProp(magic: i32): [*:0]const u8 {
    if (magic == 1) return "_onaddtrack";
    if (magic == 2) return "_onremovetrack";
    return "_onchange";
}

@c fn qjs_ttl_event_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    if (!hmtRequireTextTrackListBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, hmtTtlEventStorageProp(magic)) };
    if (jsIsUndefined(v)) {
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

@c fn qjs_ttl_event_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = func_data;
    if (!hmtRequireTextTrackListBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc >= 1 && JS_IsFunction(ctx, unsafe { argv[0] })) JS_DupValue(ctx, unsafe { argv[0] }) else jsNull();
    unsafe { * = JS_SetPropertyStr(ctx, this_val, hmtTtlEventStorageProp(magic), val); }
    return jsUndefined();
}

fn hmtDefineTtlEventProp(ctx: *JSContext, proto: JSValue, prop_name: [*:0]const u8, get_name: [*:0]const u8, set_name: [*:0]const u8, magic: i32) {
    let dummy: [1]JSValue = [jsUndefined()];
    const atom = unsafe { JS_NewAtom(ctx, prop_name) };
    const getter = unsafe { JS_NewCFunctionData2(ctx, qjs_ttl_event_get, get_name, 0, magic, 0, @ptrCast(&dummy[0])) };
    const setter = unsafe { JS_NewCFunctionData2(ctx, qjs_ttl_event_set, set_name, 1, magic, 0, @ptrCast(&dummy[0])) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, getter, setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
}

// ============================================================================
// 5. HTMLTitleElement.text, HTMLFrameSetElement rows/cols, Window-reflecting handlers
// ============================================================================

@c fn qjs_title_text_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hmtRequireLocalBrand(ctx, this_val, "title")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const kids = unsafe { JS_GetPropertyStr(ctx, this_val, "childNodes") };
    defer JS_FreeValue(ctx, kids);
    if (hmtIsObj(kids)) {
        const klen = hmtGetArrayLen(ctx, kids);
        if (klen > 0) {
            const g = JS_GetGlobalObject(ctx);
            const arr_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Array") };
            JS_FreeValue(ctx, g);
            JS_FreeValue(ctx, arr_ctor);
            let out = jsNewString(ctx, "");
            let i: u32 = 0;
            while (i < klen) : (i += 1) {
                const c = JS_GetPropertyUint32(ctx, kids, i);
                if (hmtIsObj(c)) {
                    const ntv = unsafe { JS_GetPropertyStr(ctx, c, "nodeType") };
                    let nt: i32 = 0;
                    * = JS_ToInt32(ctx, &nt, ntv);
                    JS_FreeValue(ctx, ntv);
                    if (nt == 3) {
                        const nv = unsafe { JS_GetPropertyStr(ctx, c, "nodeValue") };
                        if (!jsIsNull(nv) && !jsIsUndefined(nv)) {
                            const s = hmtToJsString(ctx, nv);
                            const concat_fn = unsafe { JS_GetPropertyStr(ctx, out, "concat") };
                            if (JS_IsFunction(ctx, concat_fn)) {
                                const next = hmtCall1(ctx, concat_fn, out, s);
                                JS_FreeValue(ctx, out);
                                out = next;
                            }
                            JS_FreeValue(ctx, concat_fn);
                            JS_FreeValue(ctx, s);
                        }
                        JS_FreeValue(ctx, nv);
                    }
                }
                JS_FreeValue(ctx, c);
            }
            return out;
        }
    }
    const tc = unsafe { JS_GetPropertyStr(ctx, this_val, "textContent") };
    if (jsIsNull(tc) || jsIsUndefined(tc)) {
        JS_FreeValue(ctx, tc);
        return jsNewString(ctx, "");
    }
    const res = hmtToJsString(ctx, tc);
    JS_FreeValue(ctx, tc);
    return res;
}

@c fn qjs_title_text_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hmtRequireLocalBrand(ctx, this_val, "title")) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = if (jsIsNull(v) || jsIsUndefined(v)) jsNewString(ctx, "") else hmtToJsString(ctx, v);
    if (jsIsException(s)) return s;
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "textContent", s); }
    return jsUndefined();
}

@c fn qjs_frameset_attr_get(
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
    const attr_js = unsafe { func_data[0] };
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, attr_js, 0);
    if (ptr == null) return jsNewString(ctx, "");
    defer JS_FreeCString(ctx, ptr);
    const raw = hmtCallAttrGet(ctx, this_val, unsafe { ptr.?[0..len] });
    if (jsIsNull(raw) || jsIsUndefined(raw)) {
        JS_FreeValue(ctx, raw);
        return jsNewString(ctx, "");
    }
    const s = hmtToJsString(ctx, raw);
    JS_FreeValue(ctx, raw);
    return s;
}

@c fn qjs_frameset_attr_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const attr_js = unsafe { func_data[0] };
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, attr_js, 0);
    if (ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, ptr);
    // magic == 1 => [LegacyNullToEmptyString]
    const s = if (magic == 1 && jsIsNull(v)) jsNewString(ctx, "") else hmtToJsString(ctx, v);
    if (jsIsException(s)) return s;
    const res = hmtCallAttrSet(ctx, this_val, unsafe { ptr.?[0..len] }, s);
    JS_FreeValue(ctx, s);
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_hmt_reflect_bool_get(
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
    const attr_js = unsafe { func_data[0] };
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, attr_js, 0);
    if (ptr == null) return jsBool(false);
    defer JS_FreeCString(ctx, ptr);
    return jsBool(hmtCallAttrHas(ctx, this_val, unsafe { ptr.?[0..len] }));
}

@c fn qjs_hmt_reflect_bool_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const attr_js = unsafe { func_data[0] };
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, attr_js, 0);
    if (ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, ptr);
    const attr_slice = unsafe { ptr.?[0..len] };
    if (JS_ToBool(ctx, v) > 0) {
        const empty = jsNewString(ctx, "");
        const res = hmtCallAttrSet(ctx, this_val, attr_slice, empty);
        JS_FreeValue(ctx, empty);
        JS_FreeValue(ctx, res);
    } else {
        hmtCallAttrRemove(ctx, this_val, attr_slice);
    }
    return jsUndefined();
}

fn hmtRequireLocalBrand(ctx: *JSContext, this_val: JSValue, expected_local: []const u8): bool {
    if (!hmtIsObj(this_val)) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        hmtClearException(ctx);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    let nt: i32 = 0;
    const rc = unsafe { JS_ToInt32(ctx, &nt, nt_v) };
    JS_FreeValue(ctx, nt_v);
    if (rc < 0) {
        hmtClearException(ctx);
        return false;
    }
    if (nt != 1) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(tv)) {
        hmtClearException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        hmtClearException(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != expected_local.len) return false;
    const s = unsafe { ptr.?[0..len] };
    return std.ascii.eqlIgnoreCase(s, expected_local);
}

fn hmtRequireOutputBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!hmtIsObj(this_val)) return false;
    if (hmtHasOwnCtor(ctx, this_val)) return false;
    return hmtRequireLocalBrand(ctx, this_val, "output");
}

@c fn qjs_output_for_get_cb(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const el = unsafe { func_data[0] };
    const raw = hmtCallAttrGet(ctx, el, "for");
    if (jsIsException(raw)) {
        hmtClearException(ctx);
        return jsNewString(ctx, "");
    }
    if (jsIsNull(raw) || jsIsUndefined(raw)) {
        JS_FreeValue(ctx, raw);
        return jsNewString(ctx, "");
    }
    return raw;
}

@c fn qjs_output_for_set_cb(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = magic;
    const el = unsafe { func_data[0] };
    const val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const res = hmtCallAttrSet(ctx, el, "for", val);
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_output_get_html_for(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hmtRequireOutputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const cached = unsafe { JS_GetPropertyStr(ctx, this_val, "_htmlFor") };
    if (!jsIsUndefined(cached) && !jsIsNull(cached)) return cached;
    JS_FreeValue(ctx, cached);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const dtl_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMTokenList") };
    defer JS_FreeValue(ctx, dtl_ctor);
    if (!JS_IsFunction(ctx, dtl_ctor)) return jsUndefined();

    let fdata: [1]JSValue = [this_val];
    const get_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_output_for_get_cb, "getFor", 0, 0, 1, @ptrCast(&fdata[0])) };
    const set_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_output_for_set_cb, "setFor", 1, 0, 1, @ptrCast(&fdata[0])) };
    defer JS_FreeValue(ctx, get_fn);
    defer JS_FreeValue(ctx, set_fn);

    let cargs: [3]JSValue = [get_fn, set_fn, jsNull()];
    const list_obj = JS_CallConstructor(ctx, dtl_ctor, 3, unsafe { @ptrCast(&cargs[0]) });
    if (jsIsException(list_obj)) return list_obj;
    * = unsafe { JS_SetPropertyStr(ctx, this_val, "_htmlFor", JS_DupValue(ctx, list_obj)) };
    return list_obj;
}

@c fn qjs_output_set_html_for(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hmtRequireOutputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const res = hmtCallAttrSet(ctx, this_val, "for", val);
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

fn hmtOutputToStrVal(ctx: *JSContext, val: JSValue): JSValue {
    let len: usize = 0;
    const ptr = unsafe { JS_ToCStringLen2(ctx, &len, val, 0) };
    if (ptr == null) return jsException();
    const out = jsNewString(ctx, unsafe { ptr.?[0..len] });
    unsafe { JS_FreeCString(ctx, ptr); }
    return out;
}

@c fn qjs_output_get_form(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hmtRequireOutputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, g, "findAssociatedForm") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    return hmtCall1(ctx, fn_val, jsUndefined(), this_val);
}

@c fn qjs_output_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hmtRequireOutputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewString(ctx, "output");
}

@c fn qjs_output_get_default_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hmtRequireOutputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const dv = unsafe { JS_GetPropertyStr(ctx, this_val, "_outputDefaultValue") };
    if (dv.tag == JS_TAG_STRING) return dv;
    JS_FreeValue(ctx, dv);
    const tc = unsafe { JS_GetPropertyStr(ctx, this_val, "textContent") };
    if (jsIsNull(tc) || jsIsUndefined(tc)) {
        JS_FreeValue(ctx, tc);
        return jsNewString(ctx, "");
    }
    return tc;
}

@c fn qjs_output_set_default_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hmtRequireOutputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const s = hmtOutputToStrVal(ctx, raw);
    if (jsIsException(s)) return s;
    const mode = unsafe { JS_GetPropertyStr(ctx, this_val, "_outputValueModeDefault") };
    const is_default_mode = !jsIsUndefined(mode) && JS_ToBool(ctx, mode) != 0;
    const mode_unset = jsIsUndefined(mode);
    JS_FreeValue(ctx, mode);
    * = unsafe { JS_SetPropertyStr(ctx, this_val, "_outputDefaultValue", JS_DupValue(ctx, s)) };
    if (mode_unset || is_default_mode) {
        * = unsafe { JS_SetPropertyStr(ctx, this_val, "textContent", s) };
    } else {
        JS_FreeValue(ctx, s);
    }
    return jsUndefined();
}

@c fn qjs_output_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hmtRequireOutputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const tc = unsafe { JS_GetPropertyStr(ctx, this_val, "textContent") };
    if (jsIsNull(tc) || jsIsUndefined(tc)) {
        JS_FreeValue(ctx, tc);
        return jsNewString(ctx, "");
    }
    return tc;
}

@c fn qjs_output_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hmtRequireOutputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const s = hmtOutputToStrVal(ctx, raw);
    if (jsIsException(s)) return s;
    const dv = unsafe { JS_GetPropertyStr(ctx, this_val, "_outputDefaultValue") };
    const has_dv = dv.tag == JS_TAG_STRING;
    JS_FreeValue(ctx, dv);
    if (!has_dv) {
        const cur = unsafe { JS_GetPropertyStr(ctx, this_val, "textContent") };
        if (cur.tag == JS_TAG_STRING) {
            * = unsafe { JS_SetPropertyStr(ctx, this_val, "_outputDefaultValue", cur) };
        } else {
            JS_FreeValue(ctx, cur);
            * = unsafe { JS_SetPropertyStr(ctx, this_val, "_outputDefaultValue", jsNewString(ctx, "")) };
        }
    }
    * = unsafe { JS_SetPropertyStr(ctx, this_val, "_outputValueModeDefault", jsBool(false)) };
    * = unsafe { JS_SetPropertyStr(ctx, this_val, "textContent", s) };
    return jsUndefined();
}

@c fn qjs_output_get_will_validate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hmtRequireOutputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(false);
}

@c fn qjs_output_get_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hmtRequireOutputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, g, "makeValidityState") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    return hmtCall1(ctx, fn_val, jsUndefined(), this_val);
}

@c fn qjs_output_get_validation_message(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hmtRequireOutputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsNewString(ctx, "");
}

@c fn qjs_output_get_labels(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hmtRequireOutputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getLabelsForControl") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    return hmtCall1(ctx, fn_val, jsUndefined(), this_val);
}

@c fn qjs_output_check_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hmtRequireOutputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(true);
}

@c fn qjs_output_report_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hmtRequireOutputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(true);
}

@c fn qjs_output_set_custom_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hmtRequireOutputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'setCustomValidity' on 'HTMLOutputElement': 1 argument required, but only 0 present.");
    const s = hmtOutputToStrVal(ctx, unsafe { argv[0] });
    if (jsIsException(s)) return s;
    * = unsafe { JS_SetPropertyStr(ctx, this_val, "_customValidityMessage", s) };
    return jsUndefined();
}

fn hmtDefineReadonlyGetter(
    ctx: *JSContext,
    proto: JSValue,
    prop_name: [*:0]const u8,
    get_name: [*:0]const u8,
    getter_fn: auto,
) {
    const g = unsafe { JS_NewCFunction2(ctx, getter_fn, get_name, 0, JS_CFUNC_generic, 0) };
    const atom = unsafe { JS_NewAtom(ctx, prop_name) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
}

fn hmtDefineReadWriteGetterSetter(
    ctx: *JSContext,
    proto: JSValue,
    prop_name: [*:0]const u8,
    get_name: [*:0]const u8,
    set_name: [*:0]const u8,
    getter_fn: auto,
    setter_fn: auto,
) {
    const g = unsafe { JS_NewCFunction2(ctx, getter_fn, get_name, 0, JS_CFUNC_generic, 0) };
    const s = unsafe { JS_NewCFunction2(ctx, setter_fn, set_name, 1, JS_CFUNC_generic, 0) };
    const atom = unsafe { JS_NewAtom(ctx, prop_name) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
}

@c fn qjs_hmt_meta_attr_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtRequireLocalBrand(ctx, this_val, "meta")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_frameset_attr_get(ctx, this_val, argc, argv, magic, func_data);
}

@c fn qjs_hmt_meta_attr_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtRequireLocalBrand(ctx, this_val, "meta")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_frameset_attr_set(ctx, this_val, argc, argv, magic, func_data);
}

fn hmtDefineMetaReflectStr(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_name: []const u8, legacy_null_empty: bool) {
    const aname = jsNewString(ctx, attr_name);
    let adata: [1]JSValue = [aname];
    const magic: i32 = if (legacy_null_empty) 1 else 0;
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_meta_attr_get, "", 0, 0, 1, @ptrCast(&adata[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_meta_attr_set, "", 1, magic, 1, @ptrCast(&adata[0])) };
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
    JS_FreeValue(ctx, aname);
}

@c fn qjs_hmt_body_attr_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtRequireLocalBrand(ctx, this_val, "body")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_frameset_attr_get(ctx, this_val, argc, argv, magic, func_data);
}

@c fn qjs_hmt_body_attr_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtRequireLocalBrand(ctx, this_val, "body")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_frameset_attr_set(ctx, this_val, argc, argv, magic, func_data);
}

fn hmtDefineBodyReflectStr(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_name: []const u8, legacy_null_empty: bool) {
    const aname = jsNewString(ctx, attr_name);
    let adata: [1]JSValue = [aname];
    const magic: i32 = if (legacy_null_empty) 1 else 0;
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_body_attr_get, "", 0, 0, 1, @ptrCast(&adata[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_body_attr_set, "", 1, magic, 1, @ptrCast(&adata[0])) };
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
    JS_FreeValue(ctx, aname);
}

@c fn qjs_hmt_frameset_attr_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtRequireLocalBrand(ctx, this_val, "frameset")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_frameset_attr_get(ctx, this_val, argc, argv, magic, func_data);
}

@c fn qjs_hmt_frameset_attr_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtRequireLocalBrand(ctx, this_val, "frameset")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_frameset_attr_set(ctx, this_val, argc, argv, magic, func_data);
}

@c fn qjs_hmt_param_attr_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtRequireLocalBrand(ctx, this_val, "param")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_frameset_attr_get(ctx, this_val, argc, argv, magic, func_data);
}

@c fn qjs_hmt_param_attr_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtRequireLocalBrand(ctx, this_val, "param")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_frameset_attr_set(ctx, this_val, argc, argv, magic, func_data);
}

fn hmtDefineParamReflectStr(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_name: []const u8, legacy_null_empty: bool) {
    const aname = jsNewString(ctx, attr_name);
    let adata: [1]JSValue = [aname];
    const magic: i32 = if (legacy_null_empty) 1 else 0;
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_param_attr_get, "", 0, 0, 1, @ptrCast(&adata[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_param_attr_set, "", 1, magic, 1, @ptrCast(&adata[0])) };
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
    JS_FreeValue(ctx, aname);
}

@c fn qjs_hmt_html_attr_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtRequireLocalBrand(ctx, this_val, "html")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_frameset_attr_get(ctx, this_val, argc, argv, magic, func_data);
}

@c fn qjs_hmt_html_attr_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtRequireLocalBrand(ctx, this_val, "html")) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_frameset_attr_set(ctx, this_val, argc, argv, magic, func_data);
}

fn hmtDefineHtmlReflectStr(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_name: []const u8, legacy_null_empty: bool) {
    const aname = jsNewString(ctx, attr_name);
    let adata: [1]JSValue = [aname];
    const magic: i32 = if (legacy_null_empty) 1 else 0;
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_html_attr_get, "", 0, 0, 1, @ptrCast(&adata[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_html_attr_set, "", 1, magic, 1, @ptrCast(&adata[0])) };
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
    JS_FreeValue(ctx, aname);
}

fn hmtDefineReflectStr(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_name: []const u8, legacy_null_empty: bool) {
    const aname = jsNewString(ctx, attr_name);
    let adata: [1]JSValue = [aname];
    const magic: i32 = if (legacy_null_empty) 1 else 0;
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_frameset_attr_get, "", 0, 0, 1, @ptrCast(&adata[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_frameset_attr_set, "", 1, magic, 1, @ptrCast(&adata[0])) };
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
    JS_FreeValue(ctx, aname);
}

@c fn qjs_hmt_reflect_int_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    const def_val: i32 = magic;
    const attr_js = unsafe { func_data[0] };
    let alen: usize = 0;
    const aptr = JS_ToCStringLen2(ctx, &alen, attr_js, 0);
    if (aptr == null) return jsInt(def_val);
    defer JS_FreeCString(ctx, aptr);
    const raw = hmtCallAttrGet(ctx, this_val, unsafe { aptr.?[0..alen] });
    defer JS_FreeValue(ctx, raw);
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsInt(def_val);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, raw, 0);
    if (ptr == null) return jsInt(def_val);
    defer JS_FreeCString(ctx, ptr);
    const s = std.mem.trimStart(u8, unsafe { ptr.?[0..len] }, " \t\n\r\x0c");
    if (s.len == 0) return jsInt(def_val);
    let i: usize = 0;
    if (s[0] == '+' || s[0] == '-') i = 1;
    let end = i;
    while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) {}
    if (end == i) return jsInt(def_val);
    const parsed = std.fmt.parseInt(i32, s[0..end], 10) catch return jsInt(def_val);
    return jsInt(parsed);
}

@c fn qjs_hmt_reflect_int_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const attr_js = unsafe { func_data[0] };
    let alen: usize = 0;
    const aptr = JS_ToCStringLen2(ctx, &alen, attr_js, 0);
    if (aptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, aptr);
    let n: i32 = 0;
    * = JS_ToInt32(ctx, &n, v);
    let buf: [32]u8 = undefined;
    const formatted = std.fmt.bufPrint(buf[0..], "{d}", .{n}) catch return jsUndefined();
    const js_s = jsNewString(ctx, formatted);
    const res = hmtCallAttrSet(ctx, this_val, unsafe { aptr.?[0..alen] }, js_s);
    JS_FreeValue(ctx, js_s);
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

fn hmtDefineReflectInt(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_name: []const u8, def_val: i32) {
    const aname = jsNewString(ctx, attr_name);
    let adata: [1]JSValue = [aname];
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_reflect_int_get, "", 0, def_val, 1, @ptrCast(&adata[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_reflect_int_set, "", 1, def_val, 1, @ptrCast(&adata[0])) };
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
    JS_FreeValue(ctx, aname);
}

fn hmtRequireHeadingBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!hmtIsObj(this_val)) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        hmtClearException(ctx);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    let nt: i32 = 0;
    const rc = unsafe { JS_ToInt32(ctx, &nt, nt_v) };
    JS_FreeValue(ctx, nt_v);
    if (rc < 0) {
        hmtClearException(ctx);
        return false;
    }
    if (nt != 1) return false;
    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(tv)) {
        hmtClearException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        hmtClearException(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != 2) return false;
    const s = unsafe { ptr.?[0..len] };
    return (s[0] == 'h' || s[0] == 'H') && s[1] >= '1' && s[1] <= '6';
}

fn hmtCheckReflectBrand(ctx: *JSContext, this_val: JSValue, brand: i32): bool {
    if (brand == 1) return hmtRequireHeadingBrand(ctx, this_val);
    if (brand == 2) return hmtRequireLocalBrand(ctx, this_val, "br");
    if (brand == 3) return hmtRequireLocalBrand(ctx, this_val, "div");
    if (brand == 4) return hmtRequireLocalBrand(ctx, this_val, "p");
    if (brand == 5) return hmtRequireLocalBrand(ctx, this_val, "hr");
    if (brand == 6) return hmtRequireLocalBrand(ctx, this_val, "dl");
    if (brand == 7) {
        return hmtRequireLocalBrand(ctx, this_val, "pre") ||
            hmtRequireLocalBrand(ctx, this_val, "listing") ||
            hmtRequireLocalBrand(ctx, this_val, "xmp");
    }
    if (brand == 8) return hmtRequireLocalBrand(ctx, this_val, "menu");
    if (brand == 9) return hmtRequireLocalBrand(ctx, this_val, "font");
    if (brand == 10) return hmtRequireLocalBrand(ctx, this_val, "output");
    return true;
}

fn hmtBrandFromData(ctx: *JSContext, func_data: [*]JSValue!): i32 {
    let brand: i32 = 0;
    if (unsafe { JS_ToInt32(ctx, &brand, func_data[1]) } < 0) {
        hmtClearException(ctx);
        return 0;
    }
    return brand;
}

@c fn qjs_hmt_branded_str_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtCheckReflectBrand(ctx, this_val, hmtBrandFromData(ctx, func_data))) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_frameset_attr_get(ctx, this_val, argc, argv, magic, func_data);
}

@c fn qjs_hmt_branded_str_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtCheckReflectBrand(ctx, this_val, hmtBrandFromData(ctx, func_data))) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_frameset_attr_set(ctx, this_val, argc, argv, magic, func_data);
}

fn hmtDefineReflectStrBranded(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_name: []const u8, legacy_null_empty: bool, brand: i32) {
    const aname = jsNewString(ctx, attr_name);
    const bval = jsInt(brand);
    let adata: [2]JSValue = [aname, bval];
    const magic: i32 = if (legacy_null_empty) 1 else 0;
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_branded_str_get, "", 0, 0, 2, @ptrCast(&adata[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_branded_str_set, "", 1, magic, 2, @ptrCast(&adata[0])) };
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
    JS_FreeValue(ctx, aname);
    JS_FreeValue(ctx, bval);
}

@c fn qjs_hmt_branded_bool_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtCheckReflectBrand(ctx, this_val, hmtBrandFromData(ctx, func_data))) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_hmt_reflect_bool_get(ctx, this_val, argc, argv, magic, func_data);
}

@c fn qjs_hmt_branded_bool_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtCheckReflectBrand(ctx, this_val, hmtBrandFromData(ctx, func_data))) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_hmt_reflect_bool_set(ctx, this_val, argc, argv, magic, func_data);
}

fn hmtDefineReflectBoolBranded(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_name: []const u8, brand: i32) {
    const aname = jsNewString(ctx, attr_name);
    const bval = jsInt(brand);
    let adata: [2]JSValue = [aname, bval];
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_branded_bool_get, "", 0, 0, 2, @ptrCast(&adata[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_branded_bool_set, "", 1, 0, 2, @ptrCast(&adata[0])) };
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
    JS_FreeValue(ctx, aname);
    JS_FreeValue(ctx, bval);
}

@c fn qjs_hmt_branded_int_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtCheckReflectBrand(ctx, this_val, hmtBrandFromData(ctx, func_data))) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_hmt_reflect_int_get(ctx, this_val, argc, argv, magic, func_data);
}

@c fn qjs_hmt_branded_int_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    if (!hmtCheckReflectBrand(ctx, this_val, hmtBrandFromData(ctx, func_data))) return webidlThrowTypeError(ctx, "Illegal invocation");
    return qjs_hmt_reflect_int_set(ctx, this_val, argc, argv, magic, func_data);
}

fn hmtDefineReflectIntBranded(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_name: []const u8, def_val: i32, brand: i32) {
    const aname = jsNewString(ctx, attr_name);
    const bval = jsInt(brand);
    let adata: [2]JSValue = [aname, bval];
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_branded_int_get, "", 0, def_val, 2, @ptrCast(&adata[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_branded_int_set, "", 1, def_val, 2, @ptrCast(&adata[0])) };
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
    JS_FreeValue(ctx, aname);
    JS_FreeValue(ctx, bval);
}

fn hmtDefineReflectBool(ctx: *JSContext, proto: JSValue, js_name: [*:0]const u8, attr_name: []const u8) {
    const aname = jsNewString(ctx, attr_name);
    let adata: [1]JSValue = [aname];
    const g = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_reflect_bool_get, "", 0, 0, 1, @ptrCast(&adata[0])) };
    const s = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_reflect_bool_set, "", 1, 0, 1, @ptrCast(&adata[0])) };
    const atom = unsafe { JS_NewAtom(ctx, js_name) };
    * = JS_DefinePropertyGetSet(ctx, proto, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
    JS_FreeValue(ctx, aname);
}

fn hmtGetClassProto(ctx: *JSContext, global_obj: JSValue, cls_name: [*:0]const u8): JSValue {
    const ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, cls_name) };
    if (!JS_IsFunction(ctx, ctor)) {
        JS_FreeValue(ctx, ctor);
        return jsUndefined();
    }
    const proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
    JS_FreeValue(ctx, ctor);
    return proto;
}

fn hmtResolveWinForElement(ctx: *JSContext, el: JSValue): JSValue {
    const od = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
    if (hmtIsObj(od)) {
        const dv = unsafe { JS_GetPropertyStr(ctx, od, "defaultView") };
        if (JS_ToBool(ctx, dv) > 0) {
            JS_FreeValue(ctx, od);
            return dv;
        }
        JS_FreeValue(ctx, dv);
    }
    JS_FreeValue(ctx, od);

    const g = JS_GetGlobalObject(ctx);
    const w = unsafe { JS_GetPropertyStr(ctx, g, "window") };
    if (hmtIsObj(w)) {
        JS_FreeValue(ctx, g);
        return w;
    }
    JS_FreeValue(ctx, w);
    return g;
}

@c fn qjs_win_reflect_get(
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
    if (!hmtIsValidHtmlElementReceiver(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const prop_js = unsafe { func_data[0] };
    const win = hmtResolveWinForElement(ctx, this_val);
    defer JS_FreeValue(ctx, win);
    if (!hmtIsObj(win)) return jsNull();
    const atom = JS_ValueToAtom(ctx, prop_js);
    const val = unsafe { JS_GetProperty(ctx, win, atom) };
    JS_FreeAtom(ctx, atom);
    return val;
}

@c fn qjs_win_reflect_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    if (!hmtIsValidHtmlElementReceiver(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const val = if (v.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, v)) JS_DupValue(ctx, v) else jsNull();
    const prop_js = unsafe { func_data[0] };
    const win = hmtResolveWinForElement(ctx, this_val);
    defer JS_FreeValue(ctx, win);
    if (hmtIsObj(win)) {
        const atom = JS_ValueToAtom(ctx, prop_js);
        * = JS_SetProperty(ctx, win, atom, val);
        JS_FreeAtom(ctx, atom);
    } else {
        JS_FreeValue(ctx, val);
    }
    return jsUndefined();
}

const WINDOW_REFLECTING_HANDLERS: [24][]const u8 = [
    "onafterprint", "onbeforeprint", "onbeforeunload", "onblur",
    "onerror", "onfocus", "onhashchange", "onlanguagechange",
    "onload", "onmessage", "onmessageerror", "onoffline",
    "ononline", "onpagehide", "onpagereveal", "onpageshow", "onpageswap", "onpopstate",
    "onrejectionhandled", "onresize", "onscroll", "onstorage",
    "onunhandledrejection", "onunload",
];

fn hmtIsWindowReflectingHandler(lower: []const u8): bool {
    let i: usize = 0;
    while (i < WINDOW_REFLECTING_HANDLERS.len) : (i += 1) {
        if (std.mem.eql(u8, lower, WINDOW_REFLECTING_HANDLERS[i])) return true;
    }
    return false;
}

fn hmtInvalidateWinHandlerIfBody(ctx: *JSContext, el: JSValue, lower_js: JSValue) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    if (!hmtIsObj(doc)) return;
    const body = unsafe { JS_GetPropertyStr(ctx, doc, "body") };
    defer JS_FreeValue(ctx, body);
    if (!hmtObjectIs(ctx, el, body)) return;
    const inv = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_invalidateWindowEventHandler") };
    defer JS_FreeValue(ctx, inv);
    if (JS_IsFunction(ctx, inv)) {
        const r = hmtCall1(ctx, inv, g, lower_js);
        if (jsIsException(r)) hmtClearException(ctx);
        JS_FreeValue(ctx, r);
    }
}

@c fn qjs_win_reflect_set_attr(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_fn = unsafe { func_data[0] };
    const res = JS_Call(ctx, orig_fn, this_val, argc, argv);
    if (jsIsException(res)) return res;

    if (argc >= 1 && unsafe { argv[0] }.tag == JS_TAG_STRING) {
        let nlen: usize = 0;
        const nptr = JS_ToCStringLen2(ctx, &nlen, unsafe { argv[0] }, 0);
        if (nptr != null) {
            let lbuf: [64]u8 = [0; 64];
            const raw_name = unsafe { nptr.?[0..nlen] };
            const is_match = raw_name.len <= 64 && hmtIsWindowReflectingHandler(hmtAsciiLowerSlice(&lbuf, raw_name));
            const lower = if (is_match) hmtAsciiLowerSlice(&lbuf, raw_name) else "";
            JS_FreeCString(ctx, nptr);
            if (is_match) {
                const win = hmtResolveWinForElement(ctx, this_val);
                if (hmtIsObj(win)) {
                    const val = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
                    const code_js = if (jsIsNull(val) || jsIsUndefined(val)) jsNewString(ctx, "") else hmtToJsString(ctx, val);
                    const g = JS_GetGlobalObject(ctx);
                    const fn_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Function") };
                    JS_FreeValue(ctx, g);
                    let compiled = jsNull();
                    if (JS_IsFunction(ctx, fn_ctor) && !jsIsException(code_js)) {
                        if (std.mem.eql(u8, lower, "onerror")) {
                            let fargs: [6]JSValue = [
                                jsNewString(ctx, "event"),
                                jsNewString(ctx, "source"),
                                jsNewString(ctx, "lineno"),
                                jsNewString(ctx, "colno"),
                                jsNewString(ctx, "error"),
                                code_js,
                            ];
                            compiled = JS_CallConstructor(ctx, fn_ctor, 6, unsafe { @ptrCast(&fargs[0]) });
                            let fi: usize = 0;
                            while (fi < 5) : (fi += 1) JS_FreeValue(ctx, fargs[fi]);
                        } else {
                            let fargs: [2]JSValue = [jsNewString(ctx, "event"), code_js];
                            compiled = JS_CallConstructor(ctx, fn_ctor, 2, unsafe { @ptrCast(&fargs[0]) });
                            JS_FreeValue(ctx, fargs[0]);
                        }
                        if (jsIsException(compiled)) {
                            hmtClearException(ctx);
                            JS_FreeValue(ctx, compiled);
                            compiled = jsNull();
                        }
                    }
                    JS_FreeValue(ctx, fn_ctor);
                    JS_FreeValue(ctx, code_js);

                    const latom = JS_NewAtom(ctx, lower.ptr);
                    * = JS_SetProperty(ctx, win, latom, compiled);
                    JS_FreeAtom(ctx, latom);
                }
                JS_FreeValue(ctx, win);

                const lower_js = jsNewString(ctx, lower);
                hmtInvalidateWinHandlerIfBody(ctx, this_val, lower_js);
                JS_FreeValue(ctx, lower_js);
            }
        }
    }
    return res;
}

@c fn qjs_win_reflect_remove_attr(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const orig_fn = unsafe { func_data[0] };
    const res = JS_Call(ctx, orig_fn, this_val, argc, argv);
    if (jsIsException(res)) return res;

    if (argc >= 1 && unsafe { argv[0] }.tag == JS_TAG_STRING) {
        let nlen: usize = 0;
        const nptr = JS_ToCStringLen2(ctx, &nlen, unsafe { argv[0] }, 0);
        if (nptr != null) {
            let lbuf: [64]u8 = [0; 64];
            const raw_name = unsafe { nptr.?[0..nlen] };
            const is_match = raw_name.len <= 64 && hmtIsWindowReflectingHandler(hmtAsciiLowerSlice(&lbuf, raw_name));
            const lower = if (is_match) hmtAsciiLowerSlice(&lbuf, raw_name) else "";
            JS_FreeCString(ctx, nptr);
            if (is_match) {
                const win = hmtResolveWinForElement(ctx, this_val);
                if (hmtIsObj(win)) {
                    const latom = JS_NewAtom(ctx, lower.ptr);
                    * = JS_SetProperty(ctx, win, latom, jsNull());
                    JS_FreeAtom(ctx, latom);
                }
                JS_FreeValue(ctx, win);

                const lower_js = jsNewString(ctx, lower);
                hmtInvalidateWinHandlerIfBody(ctx, this_val, lower_js);
                JS_FreeValue(ctx, lower_js);
            }
        }
    }
    return res;
}

// ============================================================================
// 6. Template Inert Document & processSubtreeTemplates
// ============================================================================

fn hmtGetInertTemplateDocument(ctx: *JSContext, doc: JSValue): JSValue {
    if (!hmtIsObj(doc)) return jsNull();
    const is_td = unsafe { JS_GetPropertyStr(ctx, doc, "_isTemplateDoc") };
    const is_td_b = JS_ToBool(ctx, is_td) > 0;
    JS_FreeValue(ctx, is_td);
    if (is_td_b) return JS_DupValue(ctx, doc);

    const existing = unsafe { JS_GetPropertyStr(ctx, doc, "_inertTemplateDoc") };
    if (hmtIsObj(existing)) return existing;
    JS_FreeValue(ctx, existing);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const create_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "create") };
    defer JS_FreeValue(ctx, create_fn);
    const inert = if (JS_IsFunction(ctx, create_fn)) hmtCall1(ctx, create_fn, obj_ctor, doc) else JS_NewObject(ctx);
    if (jsIsException(inert)) return inert;

    unsafe {
        * = JS_DefinePropertyValueStr(ctx, inert, "_isTemplateDoc", jsBool(true), JS_PROP_CONFIGURABLE);
        * = JS_DefinePropertyValueStr(ctx, inert, "_hostDoc", JS_DupValue(ctx, doc), JS_PROP_CONFIGURABLE);
        * = JS_DefinePropertyValueStr(ctx, inert, "nodeType", jsInt(9), JS_PROP_CONFIGURABLE);
        * = JS_SetPropertyStr(ctx, doc, "_inertTemplateDoc", JS_DupValue(ctx, inert));
    }
    return inert;
}

fn hmtInitTemplateContent(ctx: *JSContext, template: JSValue): JSValue {
    const existing = unsafe { JS_GetPropertyStr(ctx, template, "_templateContent") };
    if (JS_ToBool(ctx, existing) > 0) return existing;
    JS_FreeValue(ctx, existing);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let doc = unsafe { JS_GetPropertyStr(ctx, template, "ownerDocument") };
    if (JS_ToBool(ctx, doc) <= 0) {
        JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    }
    defer JS_FreeValue(ctx, doc);

    let inert_doc = hmtGetInertTemplateDocument(ctx, doc);
    if (JS_ToBool(ctx, inert_doc) <= 0) {
        JS_FreeValue(ctx, inert_doc);
        inert_doc = JS_DupValue(ctx, doc);
    }
    defer JS_FreeValue(ctx, inert_doc);

    let frag = jsUndefined();
    if (hmtIsObj(doc)) {
        const native_cdf = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_native_createDocumentFragment") };
        if (JS_IsFunction(ctx, native_cdf)) {
            frag = hmtCall0(ctx, native_cdf, doc);
        } else {
            const cdf = unsafe { JS_GetPropertyStr(ctx, doc, "createDocumentFragment") };
            if (JS_IsFunction(ctx, cdf)) {
                frag = hmtCall0(ctx, cdf, doc);
            }
            JS_FreeValue(ctx, cdf);
        }
        JS_FreeValue(ctx, native_cdf);
    }
    if (jsIsUndefined(frag)) {
        const df_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DocumentFragment") };
        if (JS_IsFunction(ctx, df_ctor)) {
            let dummy: [1]JSValue = [jsUndefined()];
            frag = JS_CallConstructor(ctx, df_ctor, 0, unsafe { @ptrCast(&dummy[0]) });
        } else {
            frag = JS_NewObject(ctx);
        }
        JS_FreeValue(ctx, df_ctor);
    }
    if (jsIsException(frag)) return frag;

    if (JS_ToBool(ctx, inert_doc) > 0) {
        const r = unsafe { JS_DefinePropertyValueStr(ctx, frag, "ownerDocument", JS_DupValue(ctx, inert_doc), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE) };
        if (r < 0) {
            hmtClearException(ctx);
            unsafe { * = JS_SetPropertyStr(ctx, frag, "ownerDocument", JS_DupValue(ctx, inert_doc)); }
        }
    }

    unsafe { * = JS_SetPropertyStr(ctx, template, "_templateContent", JS_DupValue(ctx, frag)); }

    const append_fn = unsafe { JS_GetPropertyStr(ctx, frag, "appendChild") };
    defer JS_FreeValue(ctx, append_fn);

    // Move existing JS _children if any
    const js_children = unsafe { JS_GetPropertyStr(ctx, template, "_children") };
    if (hmtIsObj(js_children)) {
        const klen = hmtGetArrayLen(ctx, js_children);
        if (klen > 0) {
            const slice_fn = unsafe { JS_GetPropertyStr(ctx, js_children, "slice") };
            const kids = if (JS_IsFunction(ctx, slice_fn)) hmtCall0(ctx, slice_fn, js_children) else JS_DupValue(ctx, js_children);
            JS_FreeValue(ctx, slice_fn);
            unsafe { * = JS_SetPropertyStr(ctx, js_children, "length", jsInt(0)); }
            const nkids = hmtGetArrayLen(ctx, kids);
            let i: u32 = 0;
            while (i < nkids) : (i += 1) {
                const k = JS_GetPropertyUint32(ctx, kids, i);
                if (JS_ToBool(ctx, k) > 0 && JS_IsFunction(ctx, append_fn)) {
                    const up = hmtUpgradeElementIfAvail(ctx, k);
                    const ar = hmtCall1(ctx, append_fn, frag, up);
                    JS_FreeValue(ctx, ar);
                    JS_FreeValue(ctx, up);
                }
                JS_FreeValue(ctx, k);
            }
            JS_FreeValue(ctx, kids);
        }
    }
    JS_FreeValue(ctx, js_children);

    // Move remaining children (native CP or DOM children) via standard firstChild/removeChild
    const rem_fn = unsafe { JS_GetPropertyStr(ctx, template, "removeChild") };
    defer JS_FreeValue(ctx, rem_fn);
    if (JS_IsFunction(ctx, rem_fn)) {
        let guard: u32 = 0;
        while (guard < 100000) : (guard += 1) {
            const c = unsafe { JS_GetPropertyStr(ctx, template, "firstChild") };
            if (jsIsException(c)) {
                hmtClearException(ctx);
                JS_FreeValue(ctx, c);
                break;
            }
            if (!hmtIsObj(c)) {
                JS_FreeValue(ctx, c);
                break;
            }
            const rr = hmtCall1(ctx, rem_fn, template, c);
            if (jsIsException(rr)) {
                hmtClearException(ctx);
                JS_FreeValue(ctx, rr);
                JS_FreeValue(ctx, c);
                break;
            }
            JS_FreeValue(ctx, rr);
            const up = hmtUpgradeElementIfAvail(ctx, c);
            if (hmtIsObj(up)) {
                unsafe { * = JS_SetPropertyStr(ctx, up, "_ownerFragment", JS_DupValue(ctx, frag)); }
                if (JS_IsFunction(ctx, append_fn)) {
                    const ar = hmtCall1(ctx, append_fn, frag, up);
                    if (jsIsException(ar)) hmtClearException(ctx);
                    JS_FreeValue(ctx, ar);
                }
            }
            JS_FreeValue(ctx, up);
            JS_FreeValue(ctx, c);
        }
    }

    unsafe { * = JS_SetPropertyStr(ctx, template, "_children", JS_NewArray(ctx)); }
    return frag;
}

fn hmtProcessSubtreeTemplates(ctx: *JSContext, root: JSValue) {
    if (!hmtIsObj(root)) return;
    const tpls = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, tpls);
    let t_idx: u32 = 0;

    let rbuf: [64]u8 = [0; 64];
    const rlen = hmtGetLowerTagNameLen(ctx, root, &rbuf);
    const rtag = rbuf[0..rlen];
    if (std.mem.eql(u8, rtag, "template")) {
        * = JS_SetPropertyUint32(ctx, tpls, t_idx, JS_DupValue(ctx, root));
        t_idx += 1;
    }

    const qsa = unsafe { JS_GetPropertyStr(ctx, root, "querySelectorAll") };
    if (JS_IsFunction(ctx, qsa)) {
        const sel = jsNewString(ctx, "template");
        const q = hmtCall1(ctx, qsa, root, sel);
        JS_FreeValue(ctx, sel);
        if (jsIsException(q)) {
            hmtClearException(ctx);
        } else if (hmtIsObj(q)) {
            const qlen = hmtGetArrayLen(ctx, q);
            let qi: u32 = 0;
            while (qi < qlen) : (qi += 1) {
                * = JS_SetPropertyUint32(ctx, tpls, t_idx, JS_GetPropertyUint32(ctx, q, qi));
                t_idx += 1;
            }
        }
        JS_FreeValue(ctx, q);
    }
    JS_FreeValue(ctx, qsa);

    let i: u32 = 0;
    while (i < t_idx) : (i += 1) {
        const raw_tpl = JS_GetPropertyUint32(ctx, tpls, i);
        const tpl = hmtUpgradeElementIfAvail(ctx, raw_tpl);
        JS_FreeValue(ctx, raw_tpl);
        if (!hmtIsObj(tpl)) {
            JS_FreeValue(ctx, tpl);
            continue;
        }
        const content = unsafe { JS_GetPropertyStr(ctx, tpl, "content") };
        const shadow_mode = hmtCallAttrGet(ctx, tpl, "shadowrootmode");
        let is_shadow = false;
        let is_open = false;
        let is_closed = false;
        if (shadow_mode.tag == JS_TAG_STRING) {
            let smlen: usize = 0;
            const smptr = JS_ToCStringLen2(ctx, &smlen, shadow_mode, 0);
            if (smptr != null) {
                let smbuf: [16]u8 = [0; 16];
                const sm_raw = unsafe { smptr.?[0..smlen] };
                if (sm_raw.len <= 16) {
                    const sm_low = hmtAsciiLowerSlice(&smbuf, sm_raw);
                    is_open = std.mem.eql(u8, sm_low, "open");
                    is_closed = std.mem.eql(u8, sm_low, "closed");
                    is_shadow = is_open || is_closed;
                }
                JS_FreeCString(ctx, smptr);
            }
        }
        JS_FreeValue(ctx, shadow_mode);

        if (is_shadow) {
            let host = unsafe { JS_GetPropertyStr(ctx, tpl, "parentNode") };
            if (JS_ToBool(ctx, host) <= 0) {
                JS_FreeValue(ctx, host);
                host = unsafe { JS_GetPropertyStr(ctx, tpl, "parentElement") };
            }
            if (hmtIsObj(host)) {
                const hnt_v = unsafe { JS_GetPropertyStr(ctx, host, "nodeType") };
                let hnt: i32 = 0;
                * = JS_ToInt32(ctx, &hnt, hnt_v);
                JS_FreeValue(ctx, hnt_v);
                if (hnt == 1) {
                    const attach_fn = unsafe { JS_GetPropertyStr(ctx, host, "attachShadow") };
                    let shadow = jsNull();
                    if (JS_IsFunction(ctx, attach_fn)) {
                        const opts = JS_NewObject(ctx);
                        const has_fn = unsafe { JS_GetPropertyStr(ctx, tpl, "hasAttribute") };
                        let df = false;
                        let ser = false;
                        let clo = false;
                        let has_reg_attr = false;
                        if (JS_IsFunction(ctx, has_fn)) {
                            const k1 = jsNewString(ctx, "shadowrootdelegatesfocus");
                            const r1 = hmtCall1(ctx, has_fn, tpl, k1);
                            df = JS_ToBool(ctx, r1) > 0;
                            JS_FreeValue(ctx, r1);
                            JS_FreeValue(ctx, k1);

                            const k2 = jsNewString(ctx, "shadowrootserializable");
                            const r2 = hmtCall1(ctx, has_fn, tpl, k2);
                            ser = JS_ToBool(ctx, r2) > 0;
                            JS_FreeValue(ctx, r2);
                            JS_FreeValue(ctx, k2);

                            const k3 = jsNewString(ctx, "shadowrootclonable");
                            const r3 = hmtCall1(ctx, has_fn, tpl, k3);
                            clo = JS_ToBool(ctx, r3) > 0;
                            JS_FreeValue(ctx, r3);
                            JS_FreeValue(ctx, k3);

                            const k4 = jsNewString(ctx, "shadowrootcustomelementregistry");
                            const r4 = hmtCall1(ctx, has_fn, tpl, k4);
                            has_reg_attr = JS_ToBool(ctx, r4) > 0;
                            JS_FreeValue(ctx, r4);
                            JS_FreeValue(ctx, k4);
                        }
                        JS_FreeValue(ctx, has_fn);
                        unsafe {
                            * = JS_SetPropertyStr(ctx, opts, "mode", jsNewString(ctx, if (is_open) "open" else "closed"));
                            * = JS_SetPropertyStr(ctx, opts, "delegatesFocus", jsBool(df));
                            * = JS_SetPropertyStr(ctx, opts, "serializable", jsBool(ser));
                            * = JS_SetPropertyStr(ctx, opts, "clonable", jsBool(clo));
                            if (has_reg_attr) {
                                * = JS_SetPropertyStr(ctx, opts, "customElementRegistry", jsNull());
                            }
                        }
                        shadow = hmtCall1(ctx, attach_fn, host, opts);
                        JS_FreeValue(ctx, opts);
                        if (jsIsException(shadow)) {
                            hmtClearException(ctx);
                            JS_FreeValue(ctx, shadow);
                            shadow = jsNull();
                        } else if (hmtIsObj(shadow)) {
                            unsafe { * = JS_SetPropertyStr(ctx, shadow, "_declarative", jsBool(true)); }
                        }
                    }
                    JS_FreeValue(ctx, attach_fn);

                    if (hmtIsObj(shadow)) {
                        if (hmtIsObj(content)) {
                            const cremove = unsafe { JS_GetPropertyStr(ctx, content, "removeChild") };
                            const sappend = unsafe { JS_GetPropertyStr(ctx, shadow, "appendChild") };
                            while (true) {
                                const ch = unsafe { JS_GetPropertyStr(ctx, content, "firstChild") };
                                if (!hmtIsObj(ch)) {
                                    JS_FreeValue(ctx, ch);
                                    break;
                                }
                                if (JS_IsFunction(ctx, cremove)) {
                                    const rr = hmtCall1(ctx, cremove, content, ch);
                                    if (jsIsException(rr)) hmtClearException(ctx);
                                    JS_FreeValue(ctx, rr);
                                }
                                if (JS_IsFunction(ctx, sappend)) {
                                    const ar = hmtCall1(ctx, sappend, shadow, ch);
                                    if (jsIsException(ar)) hmtClearException(ctx);
                                    JS_FreeValue(ctx, ar);
                                }
                                JS_FreeValue(ctx, ch);
                            }
                            JS_FreeValue(ctx, cremove);
                            JS_FreeValue(ctx, sappend);
                            hmtProcessSubtreeTemplates(ctx, shadow);
                        }
                        const trem = unsafe { JS_GetPropertyStr(ctx, tpl, "remove") };
                        if (JS_IsFunction(ctx, trem)) {
                            const rr = hmtCall0(ctx, trem, tpl);
                            if (jsIsException(rr)) hmtClearException(ctx);
                            JS_FreeValue(ctx, rr);
                        } else {
                            const hrem = unsafe { JS_GetPropertyStr(ctx, host, "removeChild") };
                            if (JS_IsFunction(ctx, hrem)) {
                                const rr = hmtCall1(ctx, hrem, host, tpl);
                                if (jsIsException(rr)) hmtClearException(ctx);
                                JS_FreeValue(ctx, rr);
                            }
                            JS_FreeValue(ctx, hrem);
                        }
                        JS_FreeValue(ctx, trem);
                    }
                    JS_FreeValue(ctx, shadow);
                }
            }
            JS_FreeValue(ctx, host);
        } else if (hmtIsObj(content)) {
            hmtProcessSubtreeTemplates(ctx, content);
        }

        JS_FreeValue(ctx, content);
        JS_FreeValue(ctx, tpl);
    }
}

@c fn qjs_process_subtree_templates(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    hmtProcessSubtreeTemplates(ctx, unsafe { argv[0] });
    return jsUndefined();
}

// ============================================================================
// Registration
// ============================================================================

fn registerHtmlMediaAndTrackImpl(ctx: *JSContext, global_obj: JSValue) {
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    defer JS_FreeValue(ctx, et_ctor);
    const et_proto = if (hmtIsObj(et_ctor)) unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") } else jsUndefined();
    defer JS_FreeValue(ctx, et_proto);

    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    const ev_proto = if (hmtIsObj(ev_ctor)) unsafe { JS_GetPropertyStr(ctx, ev_ctor, "prototype") } else jsUndefined();
    defer JS_FreeValue(ctx, ev_proto);

    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const obj_create = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "create") };
    defer JS_FreeValue(ctx, obj_create);

    // 1. TextTrackCueList
    const ttcl_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ttc_illegal_ctor, "TextTrackCueList", 0, JS_CFUNC_constructor, 0) };
    const ttcl_proto = JS_NewObject(ctx);
    unsafe { * = JS_DefinePropertyValueStr(ctx, ttcl_proto, "constructor", JS_DupValue(ctx, ttcl_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, ttcl_ctor, "prototype", JS_DupValue(ctx, ttcl_proto), 0); }
    webidlDefineToStringTag(ctx, ttcl_proto, "TextTrackCueList");
    webidlDefineGetterSetter(ctx, ttcl_proto, "length", qjs_ttcl_length_get, null);
    webidlDefineMethod(ctx, ttcl_proto, "getCueById", qjs_ttcl_get_cue_by_id, 1);
    JS_FreeValue(ctx, ttcl_proto);
    hmtMarkNative(ctx, global_obj, ttcl_ctor, "TextTrackCueList");
    hmtRegisterGlobal(ctx, global_obj, "TextTrackCueList", ttcl_ctor);

    // 2. TextTrackCue
    const ttc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ttc_illegal_ctor, "TextTrackCue", 0, JS_CFUNC_constructor, 0) };
    if (hmtIsObj(et_ctor)) {
        * = JS_SetPrototype(ctx, ttc_ctor, et_ctor);
    }
    const ttc_proto = if (hmtIsObj(et_proto) && JS_IsFunction(ctx, obj_create))
        hmtCall1(ctx, obj_create, obj_ctor, et_proto)
    else
        JS_NewObject(ctx);
    unsafe { * = JS_DefinePropertyValueStr(ctx, ttc_proto, "constructor", JS_DupValue(ctx, ttc_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, ttc_ctor, "prototype", JS_DupValue(ctx, ttc_proto), 0); }
    webidlDefineToStringTag(ctx, ttc_proto, "TextTrackCue");
    hmtDefineCueEventProp(ctx, ttc_proto, "onenter", "_onenter", "_onenter_wrap", "enter");
    hmtDefineCueEventProp(ctx, ttc_proto, "onexit", "_onexit", "_onexit_wrap", "exit");
    webidlDefineGetterSetter(ctx, ttc_proto, "track", qjs_ttc_track_get, null);
    webidlDefineGetterSetter(ctx, ttc_proto, "id", qjs_ttc_id_get, qjs_ttc_id_set);
    webidlDefineGetterSetter(ctx, ttc_proto, "startTime", qjs_ttc_start_time_get, qjs_ttc_start_time_set);
    webidlDefineGetterSetter(ctx, ttc_proto, "endTime", qjs_ttc_end_time_get, qjs_ttc_end_time_set);
    webidlDefineGetterSetter(ctx, ttc_proto, "pauseOnExit", qjs_ttc_pause_on_exit_get, qjs_ttc_pause_on_exit_set);
    hmtMarkNative(ctx, global_obj, ttc_ctor, "TextTrackCue");
    hmtRegisterGlobal(ctx, global_obj, "TextTrackCue", ttc_ctor);

    // 3. VTTCue
    const vtt_ctor = unsafe { JS_NewCFunction2(ctx, qjs_vtt_cue_ctor, "VTTCue", 3, JS_CFUNC_constructor, 0) };
    const vtt_proto = if (JS_IsFunction(ctx, obj_create)) hmtCall1(ctx, obj_create, obj_ctor, ttc_proto) else JS_NewObject(ctx);
    unsafe { * = JS_DefinePropertyValueStr(ctx, vtt_proto, "constructor", JS_DupValue(ctx, vtt_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, vtt_ctor, "prototype", vtt_proto, 0); }
    JS_FreeValue(ctx, ttc_proto);
    hmtMarkNative(ctx, global_obj, vtt_ctor, "VTTCue");
    hmtRegisterGlobal(ctx, global_obj, "VTTCue", vtt_ctor);

    // 4. TrackEvent
    const te_ctor = unsafe { JS_NewCFunction2(ctx, qjs_track_event_ctor, "TrackEvent", 1, JS_CFUNC_constructor, 0) };
    if (hmtIsObj(ev_ctor)) {
        * = JS_SetPrototype(ctx, te_ctor, ev_ctor);
    }
    const te_proto = if (hmtIsObj(ev_proto) && JS_IsFunction(ctx, obj_create))
        hmtCall1(ctx, obj_create, obj_ctor, ev_proto)
    else
        JS_NewObject(ctx);
    unsafe { * = JS_DefinePropertyValueStr(ctx, te_proto, "constructor", JS_DupValue(ctx, te_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, te_ctor, "prototype", JS_DupValue(ctx, te_proto), 0); }
    webidlDefineGetterSetter(ctx, te_proto, "track", qjs_track_event_track_get, null);
    webidlDefineToStringTag(ctx, te_proto, "TrackEvent");
    JS_FreeValue(ctx, te_proto);
    hmtMarkNative(ctx, global_obj, te_ctor, "TrackEvent");
    hmtRegisterGlobal(ctx, global_obj, "TrackEvent", te_ctor);

    // 5. TextTrack
    const tt_ctor = unsafe { JS_NewCFunction2(ctx, qjs_tt_ctor, "TextTrack", 0, JS_CFUNC_constructor, 0) };
    if (hmtIsObj(et_ctor)) {
        * = JS_SetPrototype(ctx, tt_ctor, et_ctor);
    }
    const tt_proto = if (hmtIsObj(et_proto) && JS_IsFunction(ctx, obj_create))
        hmtCall1(ctx, obj_create, obj_ctor, et_proto)
    else
        JS_NewObject(ctx);
    unsafe { * = JS_DefinePropertyValueStr(ctx, tt_proto, "constructor", JS_DupValue(ctx, tt_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, tt_ctor, "prototype", JS_DupValue(ctx, tt_proto), 0); }
    webidlDefineToStringTag(ctx, tt_proto, "TextTrack");
    webidlDefineGetterSetter(ctx, tt_proto, "kind", qjs_tt_kind_get, null);
    webidlDefineGetterSetter(ctx, tt_proto, "label", qjs_tt_label_get, null);
    webidlDefineGetterSetter(ctx, tt_proto, "language", qjs_tt_language_get, null);
    webidlDefineGetterSetter(ctx, tt_proto, "id", qjs_tt_id_get, null);
    webidlDefineGetterSetter(ctx, tt_proto, "inBandMetadataTrackDispatchType", qjs_tt_in_band_metadata_track_dispatch_type_get, null);
    webidlDefineGetterSetter(ctx, tt_proto, "mode", qjs_tt_mode_get, qjs_tt_mode_set);
    webidlDefineGetterSetter(ctx, tt_proto, "cues", qjs_tt_cues_get, null);
    webidlDefineGetterSetter(ctx, tt_proto, "activeCues", qjs_tt_active_cues_get, null);
    webidlDefineMethod(ctx, tt_proto, "addCue", qjs_tt_add_cue, 1);
    webidlDefineMethod(ctx, tt_proto, "removeCue", qjs_tt_remove_cue, 1);
    hmtDefineSimpleEventProp(ctx, tt_proto, "oncuechange", "_oncuechange");
    JS_FreeValue(ctx, tt_proto);
    hmtMarkNative(ctx, global_obj, tt_ctor, "TextTrack");
    hmtRegisterGlobal(ctx, global_obj, "TextTrack", tt_ctor);
    const tt_create_fn = unsafe { JS_NewCFunction2(ctx, qjs_tt_create_internal, "__capsurf_createTextTrack", 2, JS_CFUNC_generic, 0) };
    hmtRegisterGlobal(ctx, global_obj, "__capsurf_createTextTrack", tt_create_fn);

    // 6. TextTrackList
    const ttl_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ttl_ctor, "TextTrackList", 0, JS_CFUNC_constructor, 0) };
    if (hmtIsObj(et_ctor)) {
        * = JS_SetPrototype(ctx, ttl_ctor, et_ctor);
    }
    const ttl_proto = if (hmtIsObj(et_proto) && JS_IsFunction(ctx, obj_create))
        hmtCall1(ctx, obj_create, obj_ctor, et_proto)
    else
        JS_NewObject(ctx);
    unsafe { * = JS_DefinePropertyValueStr(ctx, ttl_proto, "constructor", JS_DupValue(ctx, ttl_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, ttl_ctor, "prototype", JS_DupValue(ctx, ttl_proto), 0); }
    const ttl_len_atom = unsafe { JS_NewAtom(ctx, "length") };
    const ttl_len_get = unsafe { JS_NewCFunction2(ctx, qjs_ttl_length_get, "get length", 0, JS_CFUNC_generic, 0) };
    * = JS_DefinePropertyGetSet(ctx, ttl_proto, ttl_len_atom, ttl_len_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, ttl_len_atom);
    const ttl_gbi_fn = unsafe { JS_NewCFunction2(ctx, qjs_ttl_get_track_by_id_proto, "getTrackById", 1, JS_CFUNC_generic, 0) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, ttl_proto, "getTrackById", ttl_gbi_fn, JS_PROP_C_W_E); }
    hmtDefineTtlEventProp(ctx, ttl_proto, "onchange", "get onchange", "set onchange", 0);
    hmtDefineTtlEventProp(ctx, ttl_proto, "onaddtrack", "get onaddtrack", "set onaddtrack", 1);
    hmtDefineTtlEventProp(ctx, ttl_proto, "onremovetrack", "get onremovetrack", "set onremovetrack", 2);
    webidlDefineToStringTag(ctx, ttl_proto, "TextTrackList");
    JS_FreeValue(ctx, ttl_proto);
    hmtMarkNative(ctx, global_obj, ttl_ctor, "TextTrackList");
    hmtRegisterGlobal(ctx, global_obj, "TextTrackList", ttl_ctor);

    // 7. SIMPLE_HTML_CLASSES inheritance & markNative
    const html_el_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el_ctor);
    const html_el_proto = if (hmtIsObj(html_el_ctor)) unsafe { JS_GetPropertyStr(ctx, html_el_ctor, "prototype") } else jsUndefined();
    defer JS_FreeValue(ctx, html_el_proto);
    const win_obj = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
    defer JS_FreeValue(ctx, win_obj);

    const simple_classes: [17][]const u8 = [
        "HTMLDivElement", "HTMLHeadingElement", "HTMLSpanElement", "HTMLParagraphElement",
        "HTMLDListElement", "HTMLPreElement", "HTMLBRElement", "HTMLHRElement",
        "HTMLBodyElement", "HTMLFrameSetElement", "HTMLHeadElement", "HTMLHtmlElement",
        "HTMLTitleElement", "HTMLMetaElement", "HTMLOutputElement", "HTMLMarqueeElement", "HTMLParamElement",
    ];
    let si: usize = 0;
    while (si < simple_classes.len) : (si += 1) {
        const cls_name = simple_classes[si];
        const cls_z: [*:0]const u8 = unsafe { @ptrCast(cls_name.ptr) };
        const ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, cls_z) };
        if (JS_IsFunction(ctx, ctor)) {
            const cproto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
            if (hmtIsObj(cproto) && hmtIsObj(html_el_proto)) {
                * = JS_SetPrototype(ctx, cproto, html_el_proto);
            }
            JS_FreeValue(ctx, cproto);
            if (JS_IsFunction(ctx, html_el_ctor)) {
                * = JS_SetPrototype(ctx, ctor, html_el_ctor);
            }
            hmtMarkNative(ctx, global_obj, ctor, cls_name);
            if (hmtIsObj(win_obj)) {
                unsafe { * = JS_SetPropertyStr(ctx, win_obj, cls_z, JS_DupValue(ctx, ctor)); }
            }
        }
        JS_FreeValue(ctx, ctor);
    }

    // 7b. HTMLUnknownElement (inherits from HTMLElement)
    const existing_unk = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLUnknownElement") };
    const has_unk = JS_IsFunction(ctx, existing_unk);
    JS_FreeValue(ctx, existing_unk);
    if (!has_unk) {
        const unk_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ttc_illegal_ctor, "HTMLUnknownElement", 0, JS_CFUNC_constructor, 0) };
        const unk_proto = JS_NewObject(ctx);
        if (hmtIsObj(html_el_proto)) {
            * = JS_SetPrototype(ctx, unk_proto, html_el_proto);
        }
        webidlDefineToStringTag(ctx, unk_proto, "HTMLUnknownElement");
        unsafe { * = JS_DefinePropertyValueStr(ctx, unk_proto, "constructor", JS_DupValue(ctx, unk_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE); }
        unsafe { * = JS_DefinePropertyValueStr(ctx, unk_ctor, "prototype", JS_DupValue(ctx, unk_proto), 0); }
        JS_FreeValue(ctx, unk_proto);
        if (JS_IsFunction(ctx, html_el_ctor)) {
            * = JS_SetPrototype(ctx, unk_ctor, html_el_ctor);
        }
        hmtMarkNative(ctx, global_obj, unk_ctor, "HTMLUnknownElement");
        hmtRegisterGlobal(ctx, global_obj, "HTMLUnknownElement", unk_ctor);
    }

    // 7c. HTMLMenuElement (inherits from HTMLElement)
    {
        const existing_menu = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLMenuElement") };
        const has_menu = JS_IsFunction(ctx, existing_menu);
        JS_FreeValue(ctx, existing_menu);
        if (!has_menu) {
            const menu_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ttc_illegal_ctor, "HTMLMenuElement", 0, JS_CFUNC_constructor, 0) };
            const menu_proto = JS_NewObject(ctx);
            if (hmtIsObj(html_el_proto)) {
                * = JS_SetPrototype(ctx, menu_proto, html_el_proto);
            }
            webidlDefineToStringTag(ctx, menu_proto, "HTMLMenuElement");
            unsafe { * = JS_DefinePropertyValueStr(ctx, menu_proto, "constructor", JS_DupValue(ctx, menu_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE); }
            unsafe { * = JS_DefinePropertyValueStr(ctx, menu_ctor, "prototype", JS_DupValue(ctx, menu_proto), 0); }
            hmtDefineReflectBoolBranded(ctx, menu_proto, "compact", "compact", 8);
            JS_FreeValue(ctx, menu_proto);
            if (JS_IsFunction(ctx, html_el_ctor)) {
                * = JS_SetPrototype(ctx, menu_ctor, html_el_ctor);
            }
            hmtMarkNative(ctx, global_obj, menu_ctor, "HTMLMenuElement");
            hmtRegisterGlobal(ctx, global_obj, "HTMLMenuElement", menu_ctor);
        }
    }

    // 7d. HTMLSelectedContentElement (inherits from HTMLElement)
    {
        const existing_sc = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLSelectedContentElement") };
        const has_sc = JS_IsFunction(ctx, existing_sc);
        JS_FreeValue(ctx, existing_sc);
        if (!has_sc) {
            const sc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_ttc_illegal_ctor, "HTMLSelectedContentElement", 0, JS_CFUNC_constructor, 0) };
            const sc_proto = JS_NewObject(ctx);
            if (hmtIsObj(html_el_proto)) {
                * = JS_SetPrototype(ctx, sc_proto, html_el_proto);
            }
            webidlDefineToStringTag(ctx, sc_proto, "HTMLSelectedContentElement");
            unsafe { * = JS_DefinePropertyValueStr(ctx, sc_proto, "constructor", JS_DupValue(ctx, sc_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE); }
            unsafe { * = JS_DefinePropertyValueStr(ctx, sc_ctor, "prototype", JS_DupValue(ctx, sc_proto), 0); }
            JS_FreeValue(ctx, sc_proto);
            if (JS_IsFunction(ctx, html_el_ctor)) {
                * = JS_SetPrototype(ctx, sc_ctor, html_el_ctor);
            }
            hmtMarkNative(ctx, global_obj, sc_ctor, "HTMLSelectedContentElement");
            hmtRegisterGlobal(ctx, global_obj, "HTMLSelectedContentElement", sc_ctor);
        }
    }

    // 8. HTMLTitleElement.prototype.text
    const title_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLTitleElement") };
    if (JS_IsFunction(ctx, title_ctor)) {
        const title_proto = unsafe { JS_GetPropertyStr(ctx, title_ctor, "prototype") };
        if (hmtIsObj(title_proto)) {
            const tg = unsafe { JS_NewCFunction2(ctx, qjs_title_text_get, "get text", 0, JS_CFUNC_generic, 0) };
            const ts = unsafe { JS_NewCFunction2(ctx, qjs_title_text_set, "set text", 1, JS_CFUNC_generic, 0) };
            const tatom = JS_NewAtom(ctx, "text");
            * = JS_DefinePropertyGetSet(ctx, title_proto, tatom, tg, ts, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
            JS_FreeAtom(ctx, tatom);
        }
        JS_FreeValue(ctx, title_proto);
    }
    JS_FreeValue(ctx, title_ctor);

    // 9. HTMLFrameSetElement.prototype.rows / cols & Window-reflecting handlers
    const fs_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLFrameSetElement") };
    const fs_proto = if (JS_IsFunction(ctx, fs_ctor)) unsafe { JS_GetPropertyStr(ctx, fs_ctor, "prototype") } else jsUndefined();
    JS_FreeValue(ctx, fs_ctor);
    defer JS_FreeValue(ctx, fs_proto);

    if (hmtIsObj(fs_proto)) {
        const fs_attrs: [2][]const u8 = ["rows", "cols"];
        let ai: usize = 0;
        while (ai < fs_attrs.len) : (ai += 1) {
            const aname = jsNewString(ctx, fs_attrs[ai]);
            let adata: [1]JSValue = [aname];
            const fg = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_frameset_attr_get, "", 0, 0, 1, @ptrCast(&adata[0])) };
            const fs = unsafe { JS_NewCFunctionData2(ctx, qjs_hmt_frameset_attr_set, "", 1, 0, 1, @ptrCast(&adata[0])) };
            const aatom = JS_NewAtom(ctx, fs_attrs[ai].ptr);
            * = JS_DefinePropertyGetSet(ctx, fs_proto, aatom, fg, fs, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
            JS_FreeAtom(ctx, aatom);
            JS_FreeValue(ctx, aname);
        }
    }

    const body_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLBodyElement") };
    const body_proto = if (JS_IsFunction(ctx, body_ctor)) unsafe { JS_GetPropertyStr(ctx, body_ctor, "prototype") } else jsUndefined();
    JS_FreeValue(ctx, body_ctor);
    defer JS_FreeValue(ctx, body_proto);

    // 9b. Simple HTML element obsolete/standard reflected attributes
    if (hmtIsObj(body_proto)) {
        hmtDefineBodyReflectStr(ctx, body_proto, "text", "text", true);
        hmtDefineBodyReflectStr(ctx, body_proto, "link", "link", true);
        hmtDefineBodyReflectStr(ctx, body_proto, "vLink", "vlink", true);
        hmtDefineBodyReflectStr(ctx, body_proto, "aLink", "alink", true);
        hmtDefineBodyReflectStr(ctx, body_proto, "bgColor", "bgcolor", true);
        hmtDefineBodyReflectStr(ctx, body_proto, "background", "background", false);
    }
    {
        const p = hmtGetClassProto(ctx, global_obj, "HTMLHeadingElement");
        if (hmtIsObj(p)) hmtDefineReflectStrBranded(ctx, p, "align", "align", false, 1);
        JS_FreeValue(ctx, p);
    }
    {
        const p = hmtGetClassProto(ctx, global_obj, "HTMLBRElement");
        if (hmtIsObj(p)) hmtDefineReflectStrBranded(ctx, p, "clear", "clear", false, 2);
        JS_FreeValue(ctx, p);
    }
    {
        const p = hmtGetClassProto(ctx, global_obj, "HTMLHtmlElement");
        if (hmtIsObj(p)) hmtDefineHtmlReflectStr(ctx, p, "version", "version", false);
        JS_FreeValue(ctx, p);
    }
    {
        const p = hmtGetClassProto(ctx, global_obj, "HTMLDivElement");
        if (hmtIsObj(p)) hmtDefineReflectStrBranded(ctx, p, "align", "align", false, 3);
        JS_FreeValue(ctx, p);
    }
    {
        const p = hmtGetClassProto(ctx, global_obj, "HTMLParagraphElement");
        if (hmtIsObj(p)) hmtDefineReflectStrBranded(ctx, p, "align", "align", false, 4);
        JS_FreeValue(ctx, p);
    }
    {
        const p = hmtGetClassProto(ctx, global_obj, "HTMLHRElement");
        if (hmtIsObj(p)) {
            hmtDefineReflectStrBranded(ctx, p, "align", "align", false, 5);
            hmtDefineReflectStrBranded(ctx, p, "color", "color", false, 5);
            hmtDefineReflectStrBranded(ctx, p, "size", "size", false, 5);
            hmtDefineReflectStrBranded(ctx, p, "width", "width", false, 5);
            hmtDefineReflectBoolBranded(ctx, p, "noShade", "noshade", 5);
        }
        JS_FreeValue(ctx, p);
    }
    {
        const p = hmtGetClassProto(ctx, global_obj, "HTMLDListElement");
        if (hmtIsObj(p)) hmtDefineReflectBoolBranded(ctx, p, "compact", "compact", 6);
        JS_FreeValue(ctx, p);
    }
    {
        const p = hmtGetClassProto(ctx, global_obj, "HTMLPreElement");
        if (hmtIsObj(p)) hmtDefineReflectIntBranded(ctx, p, "width", "width", 0, 7);
        JS_FreeValue(ctx, p);
    }
    {
        const p = hmtGetClassProto(ctx, global_obj, "HTMLMetaElement");
        if (hmtIsObj(p)) {
            hmtDefineMetaReflectStr(ctx, p, "name", "name", false);
            hmtDefineMetaReflectStr(ctx, p, "httpEquiv", "http-equiv", false);
            hmtDefineMetaReflectStr(ctx, p, "content", "content", false);
            hmtDefineMetaReflectStr(ctx, p, "media", "media", false);
            hmtDefineMetaReflectStr(ctx, p, "scheme", "scheme", false);
        }
        JS_FreeValue(ctx, p);
    }
    {
        const p = hmtGetClassProto(ctx, global_obj, "HTMLFontElement");
        if (hmtIsObj(p)) {
            hmtDefineReflectStrBranded(ctx, p, "color", "color", true, 9);
        }
        JS_FreeValue(ctx, p);
    }
    {
        const p = hmtGetClassProto(ctx, global_obj, "HTMLParamElement");
        if (hmtIsObj(p)) {
            hmtDefineParamReflectStr(ctx, p, "name", "name", false);
            hmtDefineParamReflectStr(ctx, p, "value", "value", false);
            hmtDefineParamReflectStr(ctx, p, "type", "type", false);
            hmtDefineParamReflectStr(ctx, p, "valueType", "valuetype", false);
        }
        JS_FreeValue(ctx, p);
    }
    {
        const p = hmtGetClassProto(ctx, global_obj, "HTMLOutputElement");
        if (hmtIsObj(p)) {
            hmtDefineReflectStrBranded(ctx, p, "name", "name", false, 10);
            hmtDefineReadWriteGetterSetter(ctx, p, "htmlFor", "get htmlFor", "set htmlFor", qjs_output_get_html_for, qjs_output_set_html_for);
            hmtDefineReadonlyGetter(ctx, p, "form", "get form", qjs_output_get_form);
            hmtDefineReadonlyGetter(ctx, p, "type", "get type", qjs_output_get_type);
            hmtDefineReadWriteGetterSetter(ctx, p, "defaultValue", "get defaultValue", "set defaultValue", qjs_output_get_default_value, qjs_output_set_default_value);
            hmtDefineReadWriteGetterSetter(ctx, p, "value", "get value", "set value", qjs_output_get_value, qjs_output_set_value);
            hmtDefineReadonlyGetter(ctx, p, "willValidate", "get willValidate", qjs_output_get_will_validate);
            hmtDefineReadonlyGetter(ctx, p, "validity", "get validity", qjs_output_get_validity);
            hmtDefineReadonlyGetter(ctx, p, "validationMessage", "get validationMessage", qjs_output_get_validation_message);
            hmtDefineReadonlyGetter(ctx, p, "labels", "get labels", qjs_output_get_labels);
            webidlDefineMethod(ctx, p, "checkValidity", qjs_output_check_validity, 0);
            webidlDefineMethod(ctx, p, "reportValidity", qjs_output_report_validity, 0);
            webidlDefineMethod(ctx, p, "setCustomValidity", qjs_output_set_custom_validity, 1);
        }
        JS_FreeValue(ctx, p);
    }

    const targets: [2]JSValue = [body_proto, fs_proto];
    let has_target = false;
    let ti: usize = 0;
    while (ti < targets.len) : (ti += 1) {
        if (hmtIsObj(targets[ti])) has_target = true;
    }

    if (has_target) {
        let hi: usize = 0;
        while (hi < WINDOW_REFLECTING_HANDLERS.len) : (hi += 1) {
            const hname = WINDOW_REFLECTING_HANDLERS[hi];
            const h_js = jsNewString(ctx, hname);
            let hdata: [1]JSValue = [h_js];
            const getter = unsafe { JS_NewCFunctionData2(ctx, qjs_win_reflect_get, "", 0, 0, 1, @ptrCast(&hdata[0])) };
            const setter = unsafe { JS_NewCFunctionData2(ctx, qjs_win_reflect_set, "", 1, 0, 1, @ptrCast(&hdata[0])) };
            JS_FreeValue(ctx, h_js);

            ti = 0;
            while (ti < targets.len) : (ti += 1) {
                if (hmtIsObj(targets[ti])) {
                    const hatom = JS_NewAtom(ctx, hname.ptr);
                    * = JS_DefinePropertyGetSet(
                        ctx,
                        targets[ti],
                        hatom,
                        JS_DupValue(ctx, getter),
                        JS_DupValue(ctx, setter),
                        JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE,
                    );
                    JS_FreeAtom(ctx, hatom);
                }
            }
            JS_FreeValue(ctx, getter);
            JS_FreeValue(ctx, setter);
        }

        const nat_set_attr = unsafe { JS_GetPropertyStr(ctx, global_obj, "nativeSetAttribute") };
        const nat_rem_attr = unsafe { JS_GetPropertyStr(ctx, global_obj, "nativeRemoveAttribute") };
        defer JS_FreeValue(ctx, nat_set_attr);
        defer JS_FreeValue(ctx, nat_rem_attr);

        ti = 0;
        while (ti < targets.len) : (ti += 1) {
            const tproto = targets[ti];
            if (!hmtIsObj(tproto)) continue;

            let orig_set = unsafe { JS_GetPropertyStr(ctx, tproto, "setAttribute") };
            if (!JS_IsFunction(ctx, orig_set)) {
                JS_FreeValue(ctx, orig_set);
                orig_set = JS_DupValue(ctx, nat_set_attr);
            }
            let sdata: [1]JSValue = [orig_set];
            const wrapped_set = unsafe { JS_NewCFunctionData2(ctx, qjs_win_reflect_set_attr, "setAttribute", 2, 0, 1, @ptrCast(&sdata[0])) };
            unsafe { * = JS_SetPropertyStr(ctx, tproto, "setAttribute", wrapped_set); }
            JS_FreeValue(ctx, orig_set);

            let orig_rem = unsafe { JS_GetPropertyStr(ctx, tproto, "removeAttribute") };
            if (!JS_IsFunction(ctx, orig_rem)) {
                JS_FreeValue(ctx, orig_rem);
                orig_rem = JS_DupValue(ctx, nat_rem_attr);
            }
            let rdata: [1]JSValue = [orig_rem];
            const wrapped_rem = unsafe { JS_NewCFunctionData2(ctx, qjs_win_reflect_remove_attr, "removeAttribute", 1, 0, 1, @ptrCast(&rdata[0])) };
            unsafe { * = JS_SetPropertyStr(ctx, tproto, "removeAttribute", wrapped_rem); }
            JS_FreeValue(ctx, orig_rem);
        }
    }

    // 10. Trigger pure HTML reflect & SVG classes if registered
    const reg_reflect = unsafe { JS_GetPropertyStr(ctx, global_obj, "__capsurf_register_pure_html_reflect_classes") };
    if (JS_IsFunction(ctx, reg_reflect)) {
        const rr = hmtCall0(ctx, reg_reflect, global_obj);
        if (jsIsException(rr)) hmtClearException(ctx);
        JS_FreeValue(ctx, rr);
    }
    JS_FreeValue(ctx, reg_reflect);

    const reg_svg = unsafe { JS_GetPropertyStr(ctx, global_obj, "__capsurf_register_svg_classes") };
    if (JS_IsFunction(ctx, reg_svg)) {
        const sr = hmtCall0(ctx, reg_svg, global_obj);
        if (jsIsException(sr)) hmtClearException(ctx);
        JS_FreeValue(ctx, sr);
    }
    JS_FreeValue(ctx, reg_svg);

    // 11. __capsurf_processSubtreeTemplates
    const pst_fn = unsafe { JS_NewCFunction2(ctx, qjs_process_subtree_templates, "__capsurf_processSubtreeTemplates", 1, JS_CFUNC_generic, 0) };
    hmtRegisterGlobal(ctx, global_obj, "__capsurf_processSubtreeTemplates", pst_fn);
}

@c fn qjs_register_html_media_track(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    registerHtmlMediaAndTrackImpl(ctx, g);
    return jsUndefined();
}

pub fn registerHtmlMediaAndTrack(ctx: *JSContext, global: JSValue) {
    webidlDefineMethod(ctx, global, "__capsurf_register_html_media_track", qjs_register_html_media_track, 0);
}
