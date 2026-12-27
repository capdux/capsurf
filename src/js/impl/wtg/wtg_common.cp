// src/js/impl/wtg/wtg_common.cp
// Split module from window_tail_globals_impl.cp

import {
    JSContext,
    JSRuntime,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewObject,
    JS_NewCFunction2,
    JS_CFUNC_generic,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToFloat64,
    JS_FreeValue,
    JS_DupValue,
    JS_GetException,
    JS_Throw,
    JS_IsFunction,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    jsInt,
    jsBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
    jsToBool,
} from "../../qjs_engine.cp";
import { OwnedBytes } from "cap:col";

pub @c {
    "quickjs.h",
    fn JS_NewAtomLen(ctx: *JSContext, str: [*]const u8, len: usize): u32;
    fn JS_ValueToAtom(ctx: *JSContext, val: JSValue): u32;
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
    fn JS_GetRuntime(ctx: *JSContext): *JSRuntime;
    fn JS_GetOpaque2(ctx: *JSContext, obj: JSValue, class_id: u32): *!?;
    fn JS_GetClassProto(ctx: *JSContext, class_id: u32): JSValue;
    fn JS_NewObjectProto(ctx: *JSContext, proto: JSValue): JSValue;
    fn JS_PreventExtensions(ctx: *JSContext, obj: JSValue): i32;
    fn JS_NewBigInt64(ctx: *JSContext, v: i64): JSValue;
    fn JS_ToBigInt64(ctx: *JSContext, pres: *i64, val: JSValue): i32;
    fn JS_DetachArrayBuffer(ctx: *JSContext, obj: JSValue);
    fn JS_IsProxy(val: JSValue): bool;
    fn JS_GetClassID(v: JSValue): u32;
    fn JS_NewArrayBufferCopy(ctx: *JSContext, buf: [*]const u8!, len: usize): JSValue;
    fn JS_NewArrayBuffer(
        ctx: *JSContext,
        buf: [*]u8!,
        len: usize,
        max_len: usize,
        realloc_func: (@c fn(rt: *JSRuntime, opaque: *!?, ptr: *!?, size: usize): *!?)?,
        opaque: *!?,
        is_shared: bool,
    ): JSValue;
}

pub const WTG_CFUNC_CONSTRUCTOR_OR_FUNC: i32 = 4;

pub fn JS_SetProperty(ctx: *JSContext, obj: JSValue, atom: u32, val: JSValue): i32 {
    return JS_DefinePropertyValue(ctx, obj, atom, val, 7);
}

pub fn wtgGetArg(argc: i32, argv: [*]const JSValue!, idx: i32): JSValue {
    if (idx < argc) return unsafe { argv[idx] };
    return jsUndefined();
}

pub @c fn wtgIsProxyFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    if (argc > 0 && JS_IsProxy(unsafe { argv[0] })) return jsBool(true);
    return jsBool(false);
}

pub @c fn wtgIsNativeObjFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc > 0 && wtgIsObj(unsafe { argv[0] })) {
        const obj = unsafe { argv[0] };
        const cid = JS_GetClassID(obj);
        // JS_CLASS_INIT_COUNT in QuickJS-NG is 67; custom native classes have cid >= 67.
        if (cid >= 67) return jsBool(true);
        // Native CharacterData (Text=3, CDATASection=4, Comment=8) nodes may not carry a custom class_id.
        const nt = unsafe { JS_GetPropertyStr(ctx, obj, "nodeType") };
        if (jsIsException(nt)) {
            wtgClearExc(ctx);
        } else {
            defer JS_FreeValue(ctx, nt);
            if (nt.tag == JS_TAG_INT) {
                let nt_num: f64 = 0.0;
                if (JS_ToFloat64(ctx, &nt_num, nt) == 0 && (nt_num == 3.0 || nt_num == 4.0 || nt_num == 8.0)) {
                    return jsBool(true);
                }
            }
        }
    }
    return jsBool(false);
}

pub fn wtgIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT && !jsIsNull(v);
}

pub fn wtgIsNumber(v: JSValue): bool {
    return v.tag == JS_TAG_INT || v.tag == JS_TAG_FLOAT64;
}

pub fn wtgIsBigInt(v: JSValue): bool {
    return v.tag == -9 || v.tag == 7;
}

pub fn wtgSameObj(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

pub fn wtgClearExc(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

pub fn wtgToSlice(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []u8 {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        wtgClearExc(ctx);
        return "";
    }
    defer JS_FreeCString(ctx, ptr);
    if (len == 0) return "";
    let out = OwnedBytes.init(alloc);
    unsafe {
        out.appendSlice(ptr.?[0..len]) catch return "";
    }
    return out.toOwnedSlice() catch "";
}

pub fn wtgToJsString(ctx: *JSContext, val: JSValue): JSValue {
    if (val.tag == JS_TAG_STRING) return JS_DupValue(ctx, val);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);
    return jsNewString(ctx, unsafe { ptr.?[0..len] });
}

pub fn wtgSetGlobalAll(ctx: *JSContext, global: JSValue, name: [*:0]const u8, val: JSValue) {
    unsafe { * = JS_SetPropertyStr(ctx, global, name, JS_DupValue(ctx, val)); }
    const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    if (wtgIsObj(win) && !wtgSameObj(win, global)) {
        unsafe { * = JS_SetPropertyStr(ctx, win, name, JS_DupValue(ctx, val)); }
    }
    JS_FreeValue(ctx, win);
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (wtgIsObj(gt) && !wtgSameObj(gt, global)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, name, JS_DupValue(ctx, val)); }
    }
    JS_FreeValue(ctx, gt);
}

pub fn wtgSetGlobalNonEnum(ctx: *JSContext, global: JSValue, name: [*:0]const u8, val: JSValue) {
    const flags: i32 = JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE;
    unsafe { * = JS_DefinePropertyValueStr(ctx, global, name, JS_DupValue(ctx, val), flags); }
    const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    if (wtgIsObj(win) && !wtgSameObj(win, global)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, win, name, JS_DupValue(ctx, val), flags); }
    }
    JS_FreeValue(ctx, win);
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (wtgIsObj(gt) && !wtgSameObj(gt, global)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, gt, name, JS_DupValue(ctx, val), flags); }
    }
    JS_FreeValue(ctx, gt);
}

type WtgCFunction = @c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue;

pub fn wtgWasmDefineAccessor(
    ctx: *JSContext,
    proto: JSValue,
    prop_name: [*:0]const u8,
    get_name: [*:0]const u8,
    get_fn: WtgCFunction?,
    set_name: ([*:0]const u8)?,
    set_fn: WtgCFunction?,
) {
    const getter = if (gf := get_fn) JS_NewCFunction2(ctx, gf, get_name, 0, JS_CFUNC_generic, 0) else jsUndefined();
    const setter = if (sf := set_fn) JS_NewCFunction2(ctx, sf, set_name ?? "set", 1, JS_CFUNC_generic, 0) else jsUndefined();
    const atom = JS_NewAtom(ctx, prop_name);
    * = JS_DefinePropertyGetSet(ctx, proto, atom, getter, setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
}

fn wtgDefineCWE(ctx: *JSContext, target: JSValue, name: [*:0]const u8, val: JSValue) {
    const r = unsafe { JS_DefinePropertyValueStr(ctx, target, name, JS_DupValue(ctx, val), JS_PROP_C_W_E) };
    if (r < 0) {
        wtgClearExc(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, target, name, JS_DupValue(ctx, val)); }
    }
}

pub fn wtgDefineGlobalCWEAll(ctx: *JSContext, global: JSValue, name: [*:0]const u8, val: JSValue) {
    wtgDefineCWE(ctx, global, name, val);
    const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    if (wtgIsObj(win) && !wtgSameObj(win, global)) {
        wtgDefineCWE(ctx, win, name, val);
    }
    JS_FreeValue(ctx, win);
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (wtgIsObj(gt) && !wtgSameObj(gt, global)) {
        wtgDefineCWE(ctx, gt, name, val);
    }
    JS_FreeValue(ctx, gt);
}

pub fn wtgMarkNative(ctx: *JSContext, global: JSValue, func: JSValue, name_str: []const u8) {
    let mark_fn = unsafe { JS_GetPropertyStr(ctx, global, "markNative") };
    if (!JS_IsFunction(ctx, mark_fn)) {
        JS_FreeValue(ctx, mark_fn);
        mark_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_markNative") };
    }
    if (JS_IsFunction(ctx, mark_fn)) {
        const nv = jsNewString(ctx, name_str);
        const args: [2]JSValue = [ func, nv ];
        const res = unsafe { JS_Call(ctx, mark_fn, jsUndefined(), 2, @ptrCast(&args[0])) };
        if (jsIsException(res)) wtgClearExc(ctx);
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, nv);
    }
    JS_FreeValue(ctx, mark_fn);
}

pub fn wtgPromiseResolve(ctx: *JSContext, global: JSValue, val: JSValue): JSValue {
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Promise") };
    defer JS_FreeValue(ctx, p_ctor);
    const res_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "resolve") };
    defer JS_FreeValue(ctx, res_fn);
    if (!JS_IsFunction(ctx, res_fn)) return JS_DupValue(ctx, val);
    const args: [1]JSValue = [ val ];
    return unsafe { JS_Call(ctx, res_fn, p_ctor, 1, @ptrCast(&args[0])) };
}

pub fn wtgPromiseReject(ctx: *JSContext, global: JSValue, err_val: JSValue): JSValue {
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Promise") };
    defer JS_FreeValue(ctx, p_ctor);
    const rej_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "reject") };
    defer JS_FreeValue(ctx, rej_fn);
    if (!JS_IsFunction(ctx, rej_fn)) return JS_Throw(ctx, JS_DupValue(ctx, err_val));
    const args: [1]JSValue = [ err_val ];
    return unsafe { JS_Call(ctx, rej_fn, p_ctor, 1, @ptrCast(&args[0])) };
}

pub fn wtgCheckGlobalThis(ctx: *JSContext, global: JSValue, this_val: JSValue): bool {
    if (jsIsUndefined(this_val) || jsIsNull(this_val)) return true;
    if (wtgSameObj(this_val, global)) return true;
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    defer JS_FreeValue(ctx, gt);
    if (wtgIsObj(gt) && wtgSameObj(this_val, gt)) return true;
    const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    defer JS_FreeValue(ctx, win);
    if (wtgIsObj(win) && wtgSameObj(this_val, win)) return true;
    return false;
}

pub fn wtgGetOwnPropDesc(ctx: *JSContext, global: JSValue, target: JSValue, prop_name: [*:0]const u8): JSValue {
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const gopd = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor") };
    defer JS_FreeValue(ctx, gopd);
    if (!JS_IsFunction(ctx, gopd)) return jsUndefined();
    const key = jsNewString(ctx, std.mem.span(prop_name));
    defer JS_FreeValue(ctx, key);
    const args: [2]JSValue = [ target, key ];
    const res = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        wtgClearExc(ctx);
        return jsUndefined();
    }
    return res;
}

pub fn wtgIsConfigurableOrMissing(ctx: *JSContext, global: JSValue, target: JSValue, prop_name: [*:0]const u8): bool {
    const desc = wtgGetOwnPropDesc(ctx, global, target, prop_name);
    defer JS_FreeValue(ctx, desc);
    if (jsIsUndefined(desc) || jsIsNull(desc)) return true;
    const cfg = unsafe { JS_GetPropertyStr(ctx, desc, "configurable") };
    defer JS_FreeValue(ctx, cfg);
    return jsToBool(ctx, cfg);
}

pub fn wtgDateNow(ctx: *JSContext, global: JSValue): f64 {
    const date_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Date") };
    defer JS_FreeValue(ctx, date_ctor);
    const now_fn = unsafe { JS_GetPropertyStr(ctx, date_ctor, "now") };
    defer JS_FreeValue(ctx, now_fn);
    if (!JS_IsFunction(ctx, now_fn)) return 0.0;
    const res = unsafe { JS_Call(ctx, now_fn, date_ctor, 0, @ptrCast(&now_fn)) };
    defer JS_FreeValue(ctx, res);
    let out: f64 = 0.0;
    if (JS_ToFloat64(ctx, &out, res) < 0) {
        wtgClearExc(ctx);
        return 0.0;
    }
    return out;
}

pub fn wtgCallNewURL(ctx: *JSContext, global: JSValue, raw: JSValue, base_opt: JSValue): JSValue {
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, global, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) return jsException();
    if (jsIsUndefined(base_opt)) {
        const args: [1]JSValue = [ raw ];
        return unsafe { JS_CallConstructor(ctx, url_ctor, 1, @ptrCast(&args[0])) };
    }
    const args: [2]JSValue = [ raw, base_opt ];
    return unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&args[0])) };
}

pub fn wtgObjectCreate(ctx: *JSContext, global: JSValue, proto: JSValue): JSValue {
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const create_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "create") };
    defer JS_FreeValue(ctx, create_fn);
    if (!JS_IsFunction(ctx, create_fn)) return JS_NewObject(ctx);
    const args: [1]JSValue = [ proto ];
    const res = unsafe { JS_Call(ctx, create_fn, obj_ctor, 1, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        wtgClearExc(ctx);
        return JS_NewObject(ctx);
    }
    return res;
}

pub fn wtgGetInternalFrameElement(ctx: *JSContext, win: JSValue): JSValue {
    if (!wtgIsObj(win)) return jsNull();
    const doc = unsafe { JS_GetPropertyStr(ctx, win, "document") };
    if (wtgIsObj(doc)) {
        const dfe = unsafe { JS_GetPropertyStr(ctx, doc, "_iframeElement") };
        if (jsIsException(dfe)) {
            wtgClearExc(ctx);
        } else if (wtgIsObj(dfe)) {
            JS_FreeValue(ctx, doc);
            return dfe;
        } else {
            JS_FreeValue(ctx, dfe);
        }
    }
    JS_FreeValue(ctx, doc);

    const wfe = unsafe { JS_GetPropertyStr(ctx, win, "_frameElement") };
    if (jsIsException(wfe)) {
        wtgClearExc(ctx);
    } else if (wtgIsObj(wfe)) {
        return wfe;
    } else {
        JS_FreeValue(ctx, wfe);
    }

    const fe = unsafe { JS_GetPropertyStr(ctx, win, "frameElement") };
    if (jsIsException(fe)) {
        wtgClearExc(ctx);
        return jsNull();
    }
    return fe;
}

pub fn wtgDupeZ(alloc: std.mem.Allocator, s: []const u8): []u8! {
    let out = unsafe { alloc.alloc(u8, s.len + 1) }?;
    if (s.len > 0) @memcpy(out[0..s.len], s);
    out[s.len] = 0;
    return out;
}

pub fn wtgTdGetBoolProp(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): bool {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    const b = jsToBool(ctx, v);
    JS_FreeValue(ctx, v);
    return b;
}

pub fn wtgTdGetNumProp(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, def_val: f64): f64 {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, v);
    if (v.tag == JS_TAG_INT || v.tag == JS_TAG_FLOAT64) {
        let out: f64 = def_val;
        * = JS_ToFloat64(ctx, &out, v);
        if (!std.math.isNan(out)) return out;
    }
    return def_val;
}

pub fn wtgTdHasAttr(ctx: *JSContext, el: JSValue, attr: []const u8): bool {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, el, "hasAttribute") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return false;
    const name_js = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, name_js);
    const args: [1]JSValue = [name_js];
    const r = unsafe { JS_Call(ctx, fn_val, el, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        wtgClearExc(ctx);
        return false;
    }
    const ok = jsToBool(ctx, r);
    JS_FreeValue(ctx, r);
    return ok;
}

pub fn wtgTdTagIs(ctx: *JSContext, el: JSValue, tag: []const u8): bool {
    if (!wtgIsObj(el)) return false;
    const tv = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
    defer JS_FreeValue(ctx, tv);
    if (tv.tag != JS_TAG_STRING) return false;
    let tlen: usize = 0;
    const tptr = JS_ToCStringLen2(ctx, &tlen, tv, 0);
    if (tptr == null) return false;
    defer JS_FreeCString(ctx, tptr);
    return std.ascii.eqlIgnoreCase(unsafe { tptr.?[0..tlen] }, tag);
}

pub fn wtgTdGetAttrSlice(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, attr: []const u8): []u8 {
    const empty = unsafe { alloc.alloc(u8, 0) } catch unreachable;
    if (!wtgIsObj(el)) return empty;
    const ga = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    defer JS_FreeValue(ctx, ga);
    if (!JS_IsFunction(ctx, ga)) return empty;
    const name_js = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, name_js);
    const args: [1]JSValue = [name_js];
    const r = unsafe { JS_Call(ctx, ga, el, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        wtgClearExc(ctx);
        return empty;
    }
    defer JS_FreeValue(ctx, r);
    if (r.tag != JS_TAG_STRING) return empty;
    unsafe { alloc.free(empty); }
    return wtgToSlice(ctx, alloc, r);
}

pub fn wtgTdIsContentEditableEl(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): bool {
    if (!wtgIsObj(el)) return false;
    if (wtgTdGetBoolProp(ctx, el, "isContentEditable")) return true;
    if (wtgTdHasAttr(ctx, el, "contenteditable")) {
        const av = wtgTdGetAttrSlice(ctx, alloc, el, "contenteditable");
        const ok = !std.ascii.eqlIgnoreCase(av, "false");
        unsafe { alloc.free(av); }
        return ok;
    }
    return false;
}

pub fn wtgTdInsertTextIntoFormEl(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    el: JSValue,
    ins: []const u8,
    is_backspace: bool,
    is_delete: bool,
): bool {
    const val_v = unsafe { JS_GetPropertyStr(ctx, el, "value") };
    const cur = wtgToSlice(ctx, alloc, val_v);
    JS_FreeValue(ctx, val_v);
    defer unsafe { alloc.free(cur); }

    let sel_s: usize = cur.len;
    let sel_e: usize = cur.len;
    const ss_v = unsafe { JS_GetPropertyStr(ctx, el, "selectionStart") };
    const se_v = unsafe { JS_GetPropertyStr(ctx, el, "selectionEnd") };
    if (ss_v.tag == JS_TAG_INT || ss_v.tag == JS_TAG_FLOAT64) {
        let f_s: f64 = 0.0;
        if (JS_ToFloat64(ctx, &f_s, ss_v) == 0 && !std.math.isNan(f_s) && f_s >= 0.0) {
            sel_s = @as(usize, @intFromFloat(f_s));
        }
    }
    if (se_v.tag == JS_TAG_INT || se_v.tag == JS_TAG_FLOAT64) {
        let f_e: f64 = 0.0;
        if (JS_ToFloat64(ctx, &f_e, se_v) == 0 && !std.math.isNan(f_e) && f_e >= 0.0) {
            sel_e = @as(usize, @intFromFloat(f_e));
        }
    }
    JS_FreeValue(ctx, ss_v);
    JS_FreeValue(ctx, se_v);

    if (sel_s > cur.len) sel_s = cur.len;
    if (sel_e < sel_s) sel_e = sel_s;
    if (sel_e > cur.len) sel_e = cur.len;

    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    let next_pos: usize = sel_s;
    let mutated = false;

    if (is_backspace) {
        if (sel_e > sel_s) {
            out.appendSlice(cur[0..sel_s]) catch return false;
            out.appendSlice(cur[sel_e..]) catch return false;
            next_pos = sel_s;
            mutated = true;
        } else if (sel_s > 0) {
            out.appendSlice(cur[0 .. sel_s - 1]) catch return false;
            out.appendSlice(cur[sel_s..]) catch return false;
            next_pos = sel_s - 1;
            mutated = true;
        }
    } else if (is_delete) {
        if (sel_e > sel_s) {
            out.appendSlice(cur[0..sel_s]) catch return false;
            out.appendSlice(cur[sel_e..]) catch return false;
            next_pos = sel_s;
            mutated = true;
        } else if (sel_s < cur.len) {
            out.appendSlice(cur[0..sel_s]) catch return false;
            out.appendSlice(cur[sel_s + 1 ..]) catch return false;
            next_pos = sel_s;
            mutated = true;
        }
    } else {
        let actual_ins = ins;
        if (wtgTdHasAttr(ctx, el, "maxlength")) {
            let maxlength_applies = wtgTdTagIs(ctx, el, "TEXTAREA");
            if (!maxlength_applies) {
                const tp_v = unsafe { JS_GetPropertyStr(ctx, el, "type") };
                const tp_s = wtgToSlice(ctx, alloc, tp_v);
                JS_FreeValue(ctx, tp_v);
                defer unsafe { alloc.free(tp_s); }
                maxlength_applies =
                    std.ascii.eqlIgnoreCase(tp_s, "text") ||
                    std.ascii.eqlIgnoreCase(tp_s, "search") ||
                    std.ascii.eqlIgnoreCase(tp_s, "url") ||
                    std.ascii.eqlIgnoreCase(tp_s, "tel") ||
                    std.ascii.eqlIgnoreCase(tp_s, "email") ||
                    std.ascii.eqlIgnoreCase(tp_s, "password");
            }
            if (maxlength_applies) {
                const ml = @as(i32, @intFromFloat(wtgTdGetNumProp(ctx, el, "maxLength", -1.0)));
                if (ml >= 0) {
                    const max_u = @as(usize, @intCast(ml));
                    const base_len = cur.len - (sel_e - sel_s);
                    if (base_len >= max_u) {
                        actual_ins = "";
                    } else {
                        const rem = max_u - base_len;
                        if (actual_ins.len > rem) actual_ins = actual_ins[0..rem];
                    }
                }
            }
        }
        if (actual_ins.len > 0 || sel_e > sel_s) {
            out.appendSlice(cur[0..sel_s]) catch return false;
            out.appendSlice(actual_ins) catch return false;
            out.appendSlice(cur[sel_e..]) catch return false;
            next_pos = sel_s + actual_ins.len;
            mutated = true;
        }
    }

    if (!mutated) return false;

    const ssr = unsafe { JS_GetPropertyStr(ctx, el, "setSelectionRange") };
    if (JS_IsFunction(ctx, ssr) && next_pos < cur.len && (next_pos != sel_s || next_pos != sel_e)) {
        const sargs_pre: [2]JSValue = [jsInt(@as(i32, @intCast(next_pos))), jsInt(@as(i32, @intCast(next_pos)))];
        const sr_pre = unsafe { JS_Call(ctx, ssr, el, 2, @ptrCast(&sargs_pre[0])) };
        if (jsIsException(sr_pre)) wtgClearExc(ctx) else JS_FreeValue(ctx, sr_pre);
    }

    const nv_js = jsNewString(ctx, out.items);
    unsafe { * = JS_SetPropertyStr(ctx, el, "value", nv_js); }

    if (JS_IsFunction(ctx, ssr)) {
        const sargs: [2]JSValue = [jsInt(@as(i32, @intCast(next_pos))), jsInt(@as(i32, @intCast(next_pos)))];
        const sr = unsafe { JS_Call(ctx, ssr, el, 2, @ptrCast(&sargs[0])) };
        if (jsIsException(sr)) wtgClearExc(ctx) else JS_FreeValue(ctx, sr);
    } else {
        unsafe {
            * = JS_SetPropertyStr(ctx, el, "_selectionStart", jsInt(@as(i32, @intCast(next_pos))));
            * = JS_SetPropertyStr(ctx, el, "_selectionEnd", jsInt(@as(i32, @intCast(next_pos))));
        }
    }
    JS_FreeValue(ctx, ssr);
    const pending_g = JS_GetGlobalObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, pending_g, "_capsurfPendingChangeEl", JS_DupValue(ctx, el)); }
    JS_FreeValue(ctx, pending_g);
    return true;
}

pub fn wtgTdDispatchInputEv(
    ctx: *JSContext,
    ewin: JSValue,
    global: JSValue,
    el: JSValue,
    ev_type: []const u8,
    cancelable: bool,
    input_type: []const u8,
    data_str: ([]const u8)?,
): bool {
    const disp = unsafe { JS_GetPropertyStr(ctx, el, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp);
    if (!JS_IsFunction(ctx, disp)) return true;
    let ictor = unsafe { JS_GetPropertyStr(ctx, ewin, "InputEvent") };
    if (!JS_IsFunction(ctx, ictor)) {
        JS_FreeValue(ctx, ictor);
        ictor = unsafe { JS_GetPropertyStr(ctx, global, "InputEvent") };
    }
    if (!JS_IsFunction(ctx, ictor)) {
        JS_FreeValue(ctx, ictor);
        ictor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    }
    defer JS_FreeValue(ctx, ictor);
    if (!JS_IsFunction(ctx, ictor)) return true;

    const init_o = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, init_o);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_o, "bubbles", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_o, "cancelable", jsBool(cancelable));
        * = JS_SetPropertyStr(ctx, init_o, "composed", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_o, "inputType", jsNewString(ctx, input_type));
        * = JS_SetPropertyStr(ctx, init_o, "view", JS_DupValue(ctx, ewin));
        if (ds := data_str) {
            * = JS_SetPropertyStr(ctx, init_o, "data", jsNewString(ctx, ds));
        } else {
            * = JS_SetPropertyStr(ctx, init_o, "data", jsNull());
        }
    }
    const t_js = jsNewString(ctx, ev_type);
    defer JS_FreeValue(ctx, t_js);
    const iargs: [2]JSValue = [t_js, init_o];
    const iev = unsafe { JS_CallConstructor(ctx, ictor, 2, @ptrCast(&iargs[0])) };
    if (jsIsException(iev)) {
        wtgClearExc(ctx);
        return true;
    }
    defer JS_FreeValue(ctx, iev);
    const dargs: [1]JSValue = [iev];
    const ir = unsafe { JS_Call(ctx, disp, el, 1, @ptrCast(&dargs[0])) };
    if (jsIsException(ir)) wtgClearExc(ctx) else JS_FreeValue(ctx, ir);
    return !wtgTdGetBoolProp(ctx, iev, "defaultPrevented");
}

pub fn wtgCvTrimAscii(s: []const u8): []const u8 {
    let a: usize = 0;
    let b: usize = s.len;
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\n' || s[a] == '\r')) : (a += 1) {}
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\n' || s[b - 1] == '\r')) : (b -= 1) {}
    return s[a..b];
}

