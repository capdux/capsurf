// src/js/impl/wtg/wtg_console_intl_notif.cp
// Split module from window_tail_globals_impl.cp

import {
    JSContext,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_BOOL,
    JS_TAG_FLOAT64,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_GetProperty,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewObject,
    JS_NewArray,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToFloat64,
    JS_ToInt32,
    JS_FreeValue,
    JS_DupValue,
    JS_IsArray,
    JS_IsFunction,
    JS_GetTypedArrayType,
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
} from "../../qjs_engine.cp";
import { webidlDefineMethod, webidlDefineToStringTag, webidlThrowTypeError } from "../../webidl_runtime.cp";
import { OwnedBytes } from "cap:col";
import {
    JS_DeleteProperty,
    JS_IsInstanceOf,
    JS_SetProperty,
    JS_ValueToAtom,
    WTG_CFUNC_CONSTRUCTOR_OR_FUNC,
    wtgClearExc,
    wtgDateNow,
    wtgDefineGlobalCWEAll,
    wtgGetArg,
    wtgIsObj,
    wtgMarkNative,
    wtgObjectCreate,
    wtgPromiseResolve,
    wtgSetGlobalAll,
    wtgToJsString,
} from "./wtg_common.cp";

@c fn wtgDtfCtor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const intl_obj = unsafe { JS_GetPropertyStr(ctx, global, "Intl") };
    defer JS_FreeValue(ctx, intl_obj);
    const dtf_ctor = unsafe { JS_GetPropertyStr(ctx, intl_obj, "DateTimeFormat") };
    defer JS_FreeValue(ctx, dtf_ctor);

    if (!wtgIsObj(this_val) || (JS_IsFunction(ctx, dtf_ctor) && unsafe { JS_IsInstanceOf(ctx, this_val, dtf_ctor) } <= 0)) {
        if (JS_IsFunction(ctx, dtf_ctor)) {
            return unsafe { JS_CallConstructor(ctx, dtf_ctor, argc, argv) };
        }
    }

    const locales = wtgGetArg(argc, argv, 0);
    const options = wtgGetArg(argc, argv, 1);
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_locales", JS_DupValue(ctx, locales)); }
    const opts_val = if (jsToBool(ctx, options)) JS_DupValue(ctx, options) else JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_options", opts_val); }
    return JS_DupValue(ctx, this_val);
}

@c fn wtgDtfFormat(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const date_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Date") };
    defer JS_FreeValue(ctx, date_ctor);
    const arg0 = wtgGetArg(argc, argv, 0);
    const ts_val = if (jsIsUndefined(arg0)) jsFloat(wtgDateNow(ctx, global)) else JS_DupValue(ctx, arg0);
    defer JS_FreeValue(ctx, ts_val);
    const d_args: [1]JSValue = [ ts_val ];
    const d_obj = unsafe { JS_CallConstructor(ctx, date_ctor, 1, @ptrCast(&d_args[0])) };
    if (jsIsException(d_obj)) return d_obj;
    defer JS_FreeValue(ctx, d_obj);
    const to_utc = unsafe { JS_GetPropertyStr(ctx, d_obj, "toUTCString") };
    defer JS_FreeValue(ctx, to_utc);
    if (!JS_IsFunction(ctx, to_utc)) return jsNewString(ctx, "");
    return unsafe { JS_Call(ctx, to_utc, d_obj, 0, @ptrCast(&to_utc)) };
}

@c fn wtgDtfResolvedOptions(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "locale", jsNewString(ctx, "en-US"));
        * = JS_SetPropertyStr(ctx, obj, "calendar", jsNewString(ctx, "gregory"));
        * = JS_SetPropertyStr(ctx, obj, "numberingSystem", jsNewString(ctx, "latn"));
        * = JS_SetPropertyStr(ctx, obj, "timeZone", jsNewString(ctx, "UTC"));
    }
    return obj;
}

@c fn wtgDtfSupportedLocalesOf(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return JS_NewArray(ctx);
}

pub fn installIntlFallback(ctx: *JSContext, global: JSValue) {
    const cur_intl = unsafe { JS_GetPropertyStr(ctx, global, "Intl") };
    const is_undef = jsIsUndefined(cur_intl);
    JS_FreeValue(ctx, cur_intl);
    if (!is_undef) return;

    const ctor = JS_NewCFunction2(ctx, wtgDtfCtor, "DateTimeFormat", 2, WTG_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    const proto = JS_NewObject(ctx);
    webidlDefineToStringTag(ctx, proto, "Intl.DateTimeFormat");
    webidlDefineMethod(ctx, proto, "format", wtgDtfFormat, 1);
    webidlDefineMethod(ctx, proto, "resolvedOptions", wtgDtfResolvedOptions, 0);
    JS_SetConstructor(ctx, ctor, proto);
    JS_FreeValue(ctx, proto);
    webidlDefineMethod(ctx, ctor, "supportedLocalesOf", wtgDtfSupportedLocalesOf, 0);

    const intl_obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, intl_obj, "DateTimeFormat", ctor); }
    wtgSetGlobalAll(ctx, global, "Intl", intl_obj);
    JS_FreeValue(ctx, intl_obj);
}

@c fn wtgNotifCtor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!wtgIsObj(this_val)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Notification': Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Notification': 1 argument required, but only 0 present.");
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const notif_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Notification") };
    defer JS_FreeValue(ctx, notif_ctor);

    let proto = unsafe { JS_GetPropertyStr(ctx, this_val, "prototype") };
    if (!wtgIsObj(proto)) {
        JS_FreeValue(ctx, proto);
        proto = unsafe { JS_GetPropertyStr(ctx, notif_ctor, "prototype") };
    }
    const inst = wtgObjectCreate(ctx, global, proto);
    JS_FreeValue(ctx, proto);
    if (jsIsException(inst)) return inst;

    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor)) {
        const et_res = unsafe { JS_Call(ctx, et_ctor, inst, 0, @ptrCast(&et_ctor)) };
        if (jsIsException(et_res)) wtgClearExc(ctx);
        JS_FreeValue(ctx, et_res);
    }
    JS_FreeValue(ctx, et_ctor);

    const title_js = wtgToJsString(ctx, wtgGetArg(argc, argv, 0));
    if (jsIsException(title_js)) {
        JS_FreeValue(ctx, inst);
        return title_js;
    }
    unsafe { * = JS_SetPropertyStr(ctx, inst, "title", title_js); }

    const raw_opts = wtgGetArg(argc, argv, 1);
    const has_opts = wtgIsObj(raw_opts);

    let body_v = jsNewString(ctx, "");
    let icon_v = jsNewString(ctx, "");
    let tag_v = jsNewString(ctx, "");
    let lang_v = jsNewString(ctx, "");
    let dir_v = jsNewString(ctx, "auto");
    let silent_v = jsBool(false);
    let req_int_v = jsBool(false);
    let data_v = jsNull();

    if (has_opts) {
        const ob = unsafe { JS_GetPropertyStr(ctx, raw_opts, "body") };
        if (!jsIsUndefined(ob)) {
            JS_FreeValue(ctx, body_v);
            body_v = wtgToJsString(ctx, ob);
            if (jsIsException(body_v)) { JS_FreeValue(ctx, ob); return body_v; }
        }
        JS_FreeValue(ctx, ob);

        const oi = unsafe { JS_GetPropertyStr(ctx, raw_opts, "icon") };
        if (!jsIsUndefined(oi)) {
            JS_FreeValue(ctx, icon_v);
            icon_v = wtgToJsString(ctx, oi);
            if (jsIsException(icon_v)) { JS_FreeValue(ctx, oi); return icon_v; }
        }
        JS_FreeValue(ctx, oi);

        const ot = unsafe { JS_GetPropertyStr(ctx, raw_opts, "tag") };
        if (!jsIsUndefined(ot)) {
            JS_FreeValue(ctx, tag_v);
            tag_v = wtgToJsString(ctx, ot);
            if (jsIsException(tag_v)) { JS_FreeValue(ctx, ot); return tag_v; }
        }
        JS_FreeValue(ctx, ot);

        const ol = unsafe { JS_GetPropertyStr(ctx, raw_opts, "lang") };
        if (!jsIsUndefined(ol)) {
            JS_FreeValue(ctx, lang_v);
            lang_v = wtgToJsString(ctx, ol);
            if (jsIsException(lang_v)) { JS_FreeValue(ctx, ol); return lang_v; }
        }
        JS_FreeValue(ctx, ol);

        const od = unsafe { JS_GetPropertyStr(ctx, raw_opts, "dir") };
        if (!jsIsUndefined(od)) {
            JS_FreeValue(ctx, dir_v);
            dir_v = wtgToJsString(ctx, od);
            if (jsIsException(dir_v)) { JS_FreeValue(ctx, od); return dir_v; }
        }
        JS_FreeValue(ctx, od);

        const os = unsafe { JS_GetPropertyStr(ctx, raw_opts, "silent") };
        silent_v = jsBool(jsToBool(ctx, os));
        JS_FreeValue(ctx, os);

        const or_i = unsafe { JS_GetPropertyStr(ctx, raw_opts, "requireInteraction") };
        req_int_v = jsBool(jsToBool(ctx, or_i));
        JS_FreeValue(ctx, or_i);

        const odata = unsafe { JS_GetPropertyStr(ctx, raw_opts, "data") };
        if (!jsIsUndefined(odata)) {
            const sc_fn = unsafe { JS_GetPropertyStr(ctx, global, "structuredClone") };
            let cloned_data = odata;
            if (JS_IsFunction(ctx, sc_fn)) {
                const sc_args: [1]JSValue = [ odata ];
                cloned_data = unsafe { JS_Call(ctx, sc_fn, jsUndefined(), 1, @ptrCast(&sc_args[0])) };
                JS_FreeValue(ctx, odata);
            }
            JS_FreeValue(ctx, sc_fn);
            if (jsIsException(cloned_data)) {
                JS_FreeValue(ctx, body_v);
                JS_FreeValue(ctx, icon_v);
                JS_FreeValue(ctx, tag_v);
                JS_FreeValue(ctx, lang_v);
                JS_FreeValue(ctx, dir_v);
                JS_FreeValue(ctx, silent_v);
                JS_FreeValue(ctx, req_int_v);
                JS_FreeValue(ctx, data_v);
                JS_FreeValue(ctx, inst);
                return cloned_data;
            }
            JS_FreeValue(ctx, data_v);
            data_v = cloned_data;
        } else {
            JS_FreeValue(ctx, odata);
        }
    }

    unsafe {
        * = JS_SetPropertyStr(ctx, inst, "body", body_v);
        * = JS_SetPropertyStr(ctx, inst, "icon", icon_v);
        * = JS_SetPropertyStr(ctx, inst, "tag", tag_v);
        * = JS_SetPropertyStr(ctx, inst, "lang", lang_v);
        * = JS_SetPropertyStr(ctx, inst, "dir", dir_v);
        * = JS_SetPropertyStr(ctx, inst, "silent", silent_v);
        * = JS_SetPropertyStr(ctx, inst, "requireInteraction", req_int_v);
        * = JS_SetPropertyStr(ctx, inst, "data", data_v);
    }
    return inst;
}

@c fn wtgNotifClose(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

@c fn wtgNotifPermissionGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return jsNewString(ctx, "default");
}

@c fn wtgNotifMaxActionsGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsInt(2);
}

@c fn wtgNotifRequestPermission(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const res_str = jsNewString(ctx, "default");
    defer JS_FreeValue(ctx, res_str);
    const cb = wtgGetArg(argc, argv, 0);
    if (JS_IsFunction(ctx, cb)) {
        const args: [1]JSValue = [ res_str ];
        const r = unsafe { JS_Call(ctx, cb, jsUndefined(), 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    return wtgPromiseResolve(ctx, global, res_str);
}

pub fn installNotification(ctx: *JSContext, global: JSValue) {
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global, "EventTarget") };
    let parent_proto = jsUndefined();
    if (JS_IsFunction(ctx, et_ctor)) {
        parent_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
    } else {
        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
        parent_proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
        JS_FreeValue(ctx, obj_ctor);
    }
    JS_FreeValue(ctx, et_ctor);

    const proto = wtgObjectCreate(ctx, global, parent_proto);
    JS_FreeValue(ctx, parent_proto);

    const ctor = JS_NewCFunction2(ctx, wtgNotifCtor, "Notification", 2, WTG_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    JS_SetConstructor(ctx, ctor, proto);
    webidlDefineToStringTag(ctx, proto, "Notification");

    const close_fn = JS_NewCFunction2(ctx, wtgNotifClose, "close", 0, JS_CFUNC_generic, 0);
    wtgMarkNative(ctx, global, close_fn, "close");
    unsafe { * = JS_SetPropertyStr(ctx, proto, "close", close_fn); }
    JS_FreeValue(ctx, proto);

    const perm_get = JS_NewCFunction2(ctx, wtgNotifPermissionGet, "get permission", 0, JS_CFUNC_generic, 0);
    const perm_atom = JS_NewAtom(ctx, "permission");
    * = JS_DefinePropertyGetSet(ctx, ctor, perm_atom, perm_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, perm_atom);

    const ma_get = JS_NewCFunction2(ctx, wtgNotifMaxActionsGet, "get maxActions", 0, JS_CFUNC_generic, 0);
    const ma_atom = JS_NewAtom(ctx, "maxActions");
    * = JS_DefinePropertyGetSet(ctx, ctor, ma_atom, ma_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, ma_atom);

    const req_fn = JS_NewCFunction2(ctx, wtgNotifRequestPermission, "requestPermission", 1, JS_CFUNC_generic, 0);
    wtgMarkNative(ctx, global, req_fn, "requestPermission");
    unsafe { * = JS_SetPropertyStr(ctx, ctor, "requestPermission", req_fn); }

    wtgMarkNative(ctx, global, ctor, "Notification");
    wtgDefineGlobalCWEAll(ctx, global, "Notification", ctor);
    JS_FreeValue(ctx, ctor);
}

const WTG_JS_TAG_SYMBOL: i64 = -8;

pub fn wtgGetBidiLogState(ctx: *JSContext, global: JSValue, create_if_missing: bool): JSValue {
    const existing = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_bidi_log") };
    if (wtgIsObj(existing)) return existing;
    JS_FreeValue(ctx, existing);
    if (!create_if_missing) return jsUndefined();
    const st = JS_NewObject(ctx);
    const listeners = JS_NewArray(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, st, "subs", jsInt(0));
        * = JS_SetPropertyStr(ctx, st, "listeners", listeners);
        * = JS_DefinePropertyValueStr(
            ctx,
            global,
            "__capsurf_bidi_log",
            JS_DupValue(ctx, st),
            JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE,
        );
    }
    return st;
}

fn wtgBidiSerializeArg(ctx: *JSContext, val: JSValue): JSValue {
    const o = JS_NewObject(ctx);
    if (val.tag == JS_TAG_STRING) {
        unsafe {
            * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "string"));
            * = JS_SetPropertyStr(ctx, o, "value", JS_DupValue(ctx, val));
        }
        return o;
    }
    if (val.tag == JS_TAG_INT) {
        unsafe {
            * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "number"));
            * = JS_SetPropertyStr(ctx, o, "value", JS_DupValue(ctx, val));
        }
        return o;
    }
    if (val.tag == JS_TAG_FLOAT64) {
        let fv: f64 = 0.0;
        * = JS_ToFloat64(ctx, &fv, val);
        unsafe { * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "number")); }
        if (std.math.isNan(fv)) {
            unsafe { * = JS_SetPropertyStr(ctx, o, "value", jsNewString(ctx, "NaN")); }
        } else if (std.math.isPositiveInf(fv)) {
            unsafe { * = JS_SetPropertyStr(ctx, o, "value", jsNewString(ctx, "Infinity")); }
        } else if (std.math.isNegativeInf(fv)) {
            unsafe { * = JS_SetPropertyStr(ctx, o, "value", jsNewString(ctx, "-Infinity")); }
        } else {
            unsafe { * = JS_SetPropertyStr(ctx, o, "value", JS_DupValue(ctx, val)); }
        }
        return o;
    }
    if (val.tag == JS_TAG_BOOL) {
        unsafe {
            * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "boolean"));
            * = JS_SetPropertyStr(ctx, o, "value", JS_DupValue(ctx, val));
        }
        return o;
    }
    if (jsIsNull(val)) {
        unsafe { * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "null")); }
        return o;
    }
    if (jsIsUndefined(val)) {
        unsafe { * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "undefined")); }
        return o;
    }
    if (val.tag == WTG_JS_TAG_SYMBOL) {
        unsafe { * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "symbol")); }
        return o;
    }
    unsafe { * = JS_SetPropertyStr(ctx, o, "type", jsNewString(ctx, "object")); }
    return o;
}

fn wtgConsoleAppendValSafe(ctx: *JSContext, alloc: std.mem.Allocator, out: *OwnedBytes, val: JSValue) {
    if (val.tag == WTG_JS_TAG_SYMBOL) {
        out.appendSlice("Symbol()") catch {};
        return;
    }
    if (wtgConsoleIsLargeArrayOrTypedArray(ctx, val)) {
        out.appendSlice("[Array]") catch {};
        return;
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        wtgClearExc(ctx);
        out.appendSlice("[object]") catch {};
        return;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len > 0) {
        out.appendSlice(unsafe { ptr.?[0..len] }) catch {};
    }
}

fn wtgConsoleFormatArgs(ctx: *JSContext, alloc: std.mem.Allocator, argc: i32, argv: [*]const JSValue!): []u8 {
    if (argc <= 0) return "";
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    const n: usize = @intCast(argc);
    const first = unsafe { argv[0] };
    if (n >= 2 && first.tag == JS_TAG_STRING) {
        let flen: usize = 0;
        const fptr = JS_ToCStringLen2(ctx, &flen, first, 0);
        if (fptr != null) {
            defer JS_FreeCString(ctx, fptr);
            const fmt_s = unsafe { fptr.?[0..flen] };
            let has_pct = false;
            let k: usize = 0;
            while (k + 1 < fmt_s.len) : (k += 1) {
                if (fmt_s[k] == '%') {
                    has_pct = true;
                    break;
                }
            }
            if (has_pct) {
                let arg_idx: usize = 1;
                let i: usize = 0;
                while (i < fmt_s.len) {
                    if (fmt_s[i] == '%' && i + 1 < fmt_s.len) {
                        const spec = fmt_s[i + 1];
                        if (spec == '%') {
                            out.appendByte('%') catch {};
                            i += 2;
                            continue;
                        }
                        if (arg_idx < n && (spec == 'd' || spec == 'i' || spec == 'f' || spec == 's' || spec == 'o' || spec == 'O' || spec == 'c')) {
                            const arg = unsafe { argv[arg_idx] };
                            arg_idx += 1;
                            if (spec == 'd' || spec == 'i') {
                                if (arg.tag == WTG_JS_TAG_SYMBOL) {
                                    out.appendSlice("NaN") catch {};
                                } else {
                                    let fv: f64 = 0.0;
                                    if (JS_ToFloat64(ctx, &fv, arg) < 0) {
                                        wtgClearExc(ctx);
                                        out.appendSlice("NaN") catch {};
                                    } else if (std.math.isNan(fv) || std.math.isInf(fv)) {
                                        out.appendSlice("NaN") catch {};
                                    } else {
                                        const iv = @as(i64, @intFromFloat(@trunc(fv)));
                                        let nbuf: [64]u8 = [0; 64];
                                        const ns = std.fmt.bufPrint(&nbuf, "{d}", .{ iv }) catch "0";
                                        out.appendSlice(ns) catch {};
                                    }
                                }
                            } else if (spec == 'f') {
                                if (arg.tag == WTG_JS_TAG_SYMBOL) {
                                    out.appendSlice("NaN") catch {};
                                } else {
                                    let fv: f64 = 0.0;
                                    if (JS_ToFloat64(ctx, &fv, arg) < 0) {
                                        wtgClearExc(ctx);
                                        out.appendSlice("NaN") catch {};
                                    } else if (std.math.isNan(fv)) {
                                        out.appendSlice("NaN") catch {};
                                    } else {
                                        let nbuf: [64]u8 = [0; 64];
                                        const ns = std.fmt.bufPrint(&nbuf, "{d}", .{ fv }) catch "0";
                                        out.appendSlice(ns) catch {};
                                    }
                                }
                            } else if (spec == 'c') {
                                // CSS format specifier consumes arg without emitting text
                            } else {
                                wtgConsoleAppendValSafe(ctx, alloc, &out, arg);
                            }
                            i += 2;
                            continue;
                        }
                    }
                    out.appendByte(fmt_s[i]) catch {};
                    i += 1;
                }
                while (arg_idx < n) : (arg_idx += 1) {
                    if (out.items.len > 0) out.appendByte(' ') catch {};
                    wtgConsoleAppendValSafe(ctx, alloc, &out, unsafe { argv[arg_idx] });
                }
                return unsafe { alloc.dupe(u8, out.items) } catch unreachable;
            }
        }
    }
    let i: usize = 0;
    while (i < n) : (i += 1) {
        if (i > 0) out.appendByte(' ') catch {};
        wtgConsoleAppendValSafe(ctx, alloc, &out, unsafe { argv[i] });
    }
    return unsafe { alloc.dupe(u8, out.items) } catch unreachable;
}

fn wtgBidiEmitConsole(ctx: *JSContext, method: []const u8, level: []const u8, text: []const u8, argc: i32, argv: [*]const JSValue!) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const st = wtgGetBidiLogState(ctx, global, false);
    if (!wtgIsObj(st)) return;
    defer JS_FreeValue(ctx, st);

    const subs_v = unsafe { JS_GetPropertyStr(ctx, st, "subs") };
    let subs: i32 = 0;
    * = JS_ToInt32(ctx, &subs, subs_v);
    JS_FreeValue(ctx, subs_v);
    if (subs <= 0) return;

    const listeners = unsafe { JS_GetPropertyStr(ctx, st, "listeners") };
    defer JS_FreeValue(ctx, listeners);
    if (!wtgIsObj(listeners)) return;
    const len_v = unsafe { JS_GetPropertyStr(ctx, listeners, "length") };
    let llen: i32 = 0;
    * = JS_ToInt32(ctx, &llen, len_v);
    JS_FreeValue(ctx, len_v);
    if (llen <= 0) return;

    const entry = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, entry);
    const args_arr = JS_NewArray(ctx);
    let ai: i32 = 0;
    while (ai < argc) : (ai += 1) {
        const idx: usize = @intCast(ai);
        const ser = wtgBidiSerializeArg(ctx, unsafe { argv[idx] });
        * = JS_SetPropertyUint32(ctx, args_arr, @intCast(ai), ser);
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, entry, "type", jsNewString(ctx, "console"));
        * = JS_SetPropertyStr(ctx, entry, "method", jsNewString(ctx, method));
        * = JS_SetPropertyStr(ctx, entry, "level", jsNewString(ctx, level));
        * = JS_SetPropertyStr(ctx, entry, "text", jsNewString(ctx, text));
        * = JS_SetPropertyStr(ctx, entry, "timestamp", jsFloat(wtgDateNow(ctx, global)));
        * = JS_SetPropertyStr(ctx, entry, "args", args_arr);
    }

    const alloc = std.heap.c_allocator;
    const count: usize = @intCast(llen);
    let snap = unsafe { alloc.alloc(JSValue, count) } catch return;
    defer unsafe { alloc.free(snap); }
    let i: usize = 0;
    while (i < count) : (i += 1) {
        snap[i] = JS_GetPropertyUint32(ctx, listeners, @intCast(i));
    }
    i = 0;
    while (i < count) : (i += 1) {
        if (JS_IsFunction(ctx, snap[i])) {
            const call_args: [1]JSValue = [ entry ];
            const r = unsafe { JS_Call(ctx, snap[i], jsUndefined(), 1, @ptrCast(&call_args[0])) };
            if (jsIsException(r)) wtgClearExc(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, snap[i]);
    }
}

fn wtgConsoleLabelToSlice(ctx: *JSContext, alloc: std.mem.Allocator, argc: i32, argv: [*]const JSValue!): ([]u8)? {
    if (argc < 1 || jsIsUndefined(unsafe { argv[0] })) {
        return unsafe { alloc.dupe(u8, "default") } catch unreachable;
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const out = unsafe { alloc.alloc(u8, len) } catch return "";
    if (len > 0) unsafe { @memcpy(out, ptr.?[0..len]); }
    return out;
}

fn wtgConsoleAtomFromSlice(ctx: *JSContext, s: []const u8): u32 {
    const js_s = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, js_s);
    return JS_ValueToAtom(ctx, js_s);
}

@c fn wtgConsoleTime(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const timers = unsafe { JS_GetPropertyStr(ctx, state, "timers") };
    defer JS_FreeValue(ctx, timers);
    const alloc = std.heap.c_allocator;
    const k = wtgConsoleLabelToSlice(ctx, alloc, argc, argv) orelse return jsException();
    defer unsafe { alloc.free(k); }
    const atom = wtgConsoleAtomFromSlice(ctx, k);
    defer JS_FreeAtom(ctx, atom);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    * = JS_SetProperty(ctx, timers, atom, jsFloat(wtgDateNow(ctx, global)));
    return jsUndefined();
}

@c fn wtgConsoleTimeLog(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const c_obj = unsafe { JS_GetPropertyStr(ctx, state, "console") };
    defer JS_FreeValue(ctx, c_obj);
    const timers = unsafe { JS_GetPropertyStr(ctx, state, "timers") };
    defer JS_FreeValue(ctx, timers);

    const alloc = std.heap.c_allocator;
    const k = wtgConsoleLabelToSlice(ctx, alloc, argc, argv) orelse return jsException();
    defer unsafe { alloc.free(k); }
    const atom = wtgConsoleAtomFromSlice(ctx, k);
    defer JS_FreeAtom(ctx, atom);

    const start_v = JS_GetProperty(ctx, timers, atom);
    defer JS_FreeValue(ctx, start_v);
    if (jsIsUndefined(start_v)) {
        const msg = std.fmt.allocPrint(alloc, "Timer '{s}' does not exist", .{ k }) catch return jsUndefined();
        defer unsafe { alloc.free(msg); }
        const mv = jsNewString(ctx, msg);
        defer JS_FreeValue(ctx, mv);
        const args: [1]JSValue = [ mv ];
        unsafe { wtgBidiEmitConsole(ctx, "timeLog", "warn", msg, 1, @ptrCast(&args[0])); }
        const warn_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_warn") };
        defer JS_FreeValue(ctx, warn_fn);
        if (JS_IsFunction(ctx, warn_fn)) {
            const r = unsafe { JS_Call(ctx, warn_fn, c_obj, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
        return jsUndefined();
    }

    let start_ms: f64 = 0.0;
    * = JS_ToFloat64(ctx, &start_ms, start_v);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const elapsed = wtgDateNow(ctx, global) - start_ms;
    const msg = std.fmt.allocPrint(alloc, "{s}: {d} ms", .{ k, elapsed }) catch return jsUndefined();
    defer unsafe { alloc.free(msg); }

    const extra_count: usize = if (argc > 1) @intCast(argc - 1) else 0;
    let args = unsafe { alloc.alloc(JSValue, 1 + extra_count) } catch return jsUndefined();
    defer unsafe { alloc.free(args); }
    args[0] = jsNewString(ctx, msg);
    defer JS_FreeValue(ctx, args[0]);
    let i: usize = 0;
    while (i < extra_count) : (i += 1) {
        args[1 + i] = unsafe { argv[i + 1] };
    }
    const total_argc: i32 = @intCast(1 + extra_count);
    const full_text = unsafe { wtgConsoleFormatArgs(ctx, alloc, total_argc, @ptrCast(&args[0])) };
    defer unsafe { alloc.free(full_text); }
    unsafe { wtgBidiEmitConsole(ctx, "timeLog", "info", full_text, total_argc, @ptrCast(&args[0])); }

    const log_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_log") };
    defer JS_FreeValue(ctx, log_fn);
    if (JS_IsFunction(ctx, log_fn)) {
        const r = unsafe { JS_Call(ctx, log_fn, c_obj, total_argc, @ptrCast(&args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn wtgConsoleTimeEnd(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const c_obj = unsafe { JS_GetPropertyStr(ctx, state, "console") };
    defer JS_FreeValue(ctx, c_obj);
    const timers = unsafe { JS_GetPropertyStr(ctx, state, "timers") };
    defer JS_FreeValue(ctx, timers);

    const alloc = std.heap.c_allocator;
    const k = wtgConsoleLabelToSlice(ctx, alloc, argc, argv) orelse return jsException();
    defer unsafe { alloc.free(k); }
    const atom = wtgConsoleAtomFromSlice(ctx, k);
    defer JS_FreeAtom(ctx, atom);

    const start_v = JS_GetProperty(ctx, timers, atom);
    defer JS_FreeValue(ctx, start_v);
    if (jsIsUndefined(start_v)) {
        const msg = std.fmt.allocPrint(alloc, "Timer '{s}' does not exist", .{ k }) catch return jsUndefined();
        defer unsafe { alloc.free(msg); }
        const mv = jsNewString(ctx, msg);
        defer JS_FreeValue(ctx, mv);
        const args: [1]JSValue = [ mv ];
        unsafe { wtgBidiEmitConsole(ctx, "timeEnd", "warn", msg, 1, @ptrCast(&args[0])); }
        const warn_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_warn") };
        defer JS_FreeValue(ctx, warn_fn);
        if (JS_IsFunction(ctx, warn_fn)) {
            const r = unsafe { JS_Call(ctx, warn_fn, c_obj, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
        return jsUndefined();
    }

    * = JS_DeleteProperty(ctx, timers, atom, 0);
    let start_ms: f64 = 0.0;
    * = JS_ToFloat64(ctx, &start_ms, start_v);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const elapsed = wtgDateNow(ctx, global) - start_ms;
    const msg = std.fmt.allocPrint(alloc, "{s}: {d} ms", .{ k, elapsed }) catch return jsUndefined();
    defer unsafe { alloc.free(msg); }
    const mv = jsNewString(ctx, msg);
    defer JS_FreeValue(ctx, mv);
    const args: [1]JSValue = [ mv ];
    unsafe { wtgBidiEmitConsole(ctx, "timeEnd", "info", msg, 1, @ptrCast(&args[0])); }

    const te_fn = unsafe { JS_GetPropertyStr(ctx, state, "native_timeEnd") };
    defer JS_FreeValue(ctx, te_fn);
    if (JS_IsFunction(ctx, te_fn)) {
        const r = unsafe { JS_Call(ctx, te_fn, c_obj, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    } else {
        const log_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_log") };
        defer JS_FreeValue(ctx, log_fn);
        if (JS_IsFunction(ctx, log_fn)) {
            const r = unsafe { JS_Call(ctx, log_fn, c_obj, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
    }
    return jsUndefined();
}

@c fn wtgConsoleCount(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const c_obj = unsafe { JS_GetPropertyStr(ctx, state, "console") };
    defer JS_FreeValue(ctx, c_obj);
    const counters = unsafe { JS_GetPropertyStr(ctx, state, "counters") };
    defer JS_FreeValue(ctx, counters);

    const alloc = std.heap.c_allocator;
    const k = wtgConsoleLabelToSlice(ctx, alloc, argc, argv) orelse return jsException();
    defer unsafe { alloc.free(k); }
    const atom = wtgConsoleAtomFromSlice(ctx, k);
    defer JS_FreeAtom(ctx, atom);

    const cur_v = JS_GetProperty(ctx, counters, atom);
    defer JS_FreeValue(ctx, cur_v);
    let cur: i32 = 0;
    if (!jsIsUndefined(cur_v)) {
        * = JS_ToInt32(ctx, &cur, cur_v);
    }
    const next = cur + 1;
    * = JS_SetProperty(ctx, counters, atom, jsInt(next));

    const msg = std.fmt.allocPrint(alloc, "{s}: {d}", .{ k, next }) catch return jsUndefined();
    defer unsafe { alloc.free(msg); }
    const mv = jsNewString(ctx, msg);
    defer JS_FreeValue(ctx, mv);
    const args: [1]JSValue = [ mv ];
    unsafe { wtgBidiEmitConsole(ctx, "count", "info", msg, 1, @ptrCast(&args[0])); }
    const log_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_log") };
    defer JS_FreeValue(ctx, log_fn);
    if (JS_IsFunction(ctx, log_fn)) {
        const r = unsafe { JS_Call(ctx, log_fn, c_obj, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn wtgConsoleCountReset(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const c_obj = unsafe { JS_GetPropertyStr(ctx, state, "console") };
    defer JS_FreeValue(ctx, c_obj);
    const counters = unsafe { JS_GetPropertyStr(ctx, state, "counters") };
    defer JS_FreeValue(ctx, counters);

    const alloc = std.heap.c_allocator;
    const k = wtgConsoleLabelToSlice(ctx, alloc, argc, argv) orelse return jsException();
    defer unsafe { alloc.free(k); }
    const atom = wtgConsoleAtomFromSlice(ctx, k);
    defer JS_FreeAtom(ctx, atom);

    const cur_v = JS_GetProperty(ctx, counters, atom);
    defer JS_FreeValue(ctx, cur_v);
    if (jsIsUndefined(cur_v)) {
        const msg = std.fmt.allocPrint(alloc, "Count for '{s}' does not exist", .{ k }) catch return jsUndefined();
        defer unsafe { alloc.free(msg); }
        const mv = jsNewString(ctx, msg);
        defer JS_FreeValue(ctx, mv);
        const args: [1]JSValue = [ mv ];
        unsafe { wtgBidiEmitConsole(ctx, "countReset", "warn", msg, 1, @ptrCast(&args[0])); }
        const warn_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_warn") };
        defer JS_FreeValue(ctx, warn_fn);
        if (JS_IsFunction(ctx, warn_fn)) {
            const r = unsafe { JS_Call(ctx, warn_fn, c_obj, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
        return jsUndefined();
    }
    * = JS_DeleteProperty(ctx, counters, atom, 0);
    return jsUndefined();
}

fn wtgConsoleIsLargeArrayOrTypedArray(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    const is_arr = JS_IsArray(val);
    const is_ta = JS_GetTypedArrayType(val) >= 0;
    if (!is_arr && !is_ta) return false;
    const len_v = unsafe { JS_GetPropertyStr(ctx, val, "length") };
    defer JS_FreeValue(ctx, len_v);
    if (jsIsException(len_v)) {
        wtgClearExc(ctx);
        return false;
    }
    let len_f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &len_f, len_v) < 0) {
        wtgClearExc(ctx);
        return false;
    }
    return len_f > 1024.0;
}

@c fn wtgConsoleLogWrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const c_obj = unsafe { func_data[0] };
    const orig_log = unsafe { func_data[1] };
    const method: []const u8 = if (magic == 1) "info" else if (magic == 2) "warn" else if (magic == 3) "error" else if (magic == 4) "debug" else "log";
    const level: []const u8 = if (magic == 2) "warn" else if (magic == 3) "error" else if (magic == 4) "debug" else "info";
    if (argc <= 0) {
        wtgBidiEmitConsole(ctx, method, level, "", 0, argv);
        return unsafe { JS_Call(ctx, orig_log, c_obj, 0, argv) };
    }
    const alloc = std.heap.c_allocator;
    const formatted = wtgConsoleFormatArgs(ctx, alloc, argc, argv);
    defer unsafe { alloc.free(formatted); }
    wtgBidiEmitConsole(ctx, method, level, formatted, argc, argv);

    let has_large = false;
    let i: usize = 0;
    const n: usize = @intCast(argc);
    while (i < n) : (i += 1) {
        if (wtgConsoleIsLargeArrayOrTypedArray(ctx, unsafe { argv[i] })) {
            has_large = true;
            break;
        }
    }
    if (!has_large) {
        return unsafe { JS_Call(ctx, orig_log, c_obj, argc, argv) };
    }
    let safe_args = unsafe { alloc.alloc(JSValue, n) } catch return jsUndefined();
    defer unsafe { alloc.free(safe_args); }
    let owned = unsafe { alloc.alloc(bool, n) } catch return jsUndefined();
    defer unsafe { alloc.free(owned); }
    i = 0;
    while (i < n) : (i += 1) {
        const a = unsafe { argv[i] };
        if (wtgConsoleIsLargeArrayOrTypedArray(ctx, a)) {
            safe_args[i] = jsNewString(ctx, "[Array]");
            owned[i] = true;
        } else {
            safe_args[i] = a;
            owned[i] = false;
        }
    }
    const res = unsafe { JS_Call(ctx, orig_log, c_obj, argc, @ptrCast(&safe_args[0])) };
    i = 0;
    while (i < n) : (i += 1) {
        if (owned[i]) JS_FreeValue(ctx, safe_args[i]);
    }
    return res;
}

@c fn wtgConsoleAssert(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const c_obj = unsafe { func_data[0] };
    const cond = wtgGetArg(argc, argv, 0);
    if (jsToBool(ctx, cond)) return jsUndefined();

    const err_fn = unsafe { JS_GetPropertyStr(ctx, c_obj, "error") };
    defer JS_FreeValue(ctx, err_fn);
    if (!JS_IsFunction(ctx, err_fn)) return jsUndefined();

    if (argc <= 1) {
        const mv = jsNewString(ctx, "Assertion failed");
        defer JS_FreeValue(ctx, mv);
        const args: [1]JSValue = [ mv ];
        const r = unsafe { JS_Call(ctx, err_fn, c_obj, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
        return jsUndefined();
    }
    const alloc = std.heap.c_allocator;
    const n: usize = @intCast(argc);
    let args = unsafe { alloc.alloc(JSValue, n) } catch return jsUndefined();
    defer unsafe { alloc.free(args); }
    args[0] = jsNewString(ctx, "Assertion failed:");
    defer JS_FreeValue(ctx, args[0]);
    let i: usize = 1;
    while (i < n) : (i += 1) {
        args[i] = unsafe { argv[i] };
    }
    const r = unsafe { JS_Call(ctx, err_fn, c_obj, argc, @ptrCast(&args[0])) };
    if (jsIsException(r)) wtgClearExc(ctx);
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn wtgConsoleFirstArgLog(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 1) return jsUndefined();
    const c_obj = unsafe { func_data[0] };
    const log_fn = unsafe { JS_GetPropertyStr(ctx, c_obj, "log") };
    defer JS_FreeValue(ctx, log_fn);
    if (JS_IsFunction(ctx, log_fn)) {
        const args: [1]JSValue = [ unsafe { argv[0] } ];
        const r = unsafe { JS_Call(ctx, log_fn, c_obj, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn wtgConsoleForwardLog(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const c_obj = unsafe { JS_GetPropertyStr(ctx, state, "console") };
    defer JS_FreeValue(ctx, c_obj);
    const alloc = std.heap.c_allocator;
    const formatted = wtgConsoleFormatArgs(ctx, alloc, argc, argv);
    defer unsafe { alloc.free(formatted); }
    wtgBidiEmitConsole(ctx, "dirxml", "info", formatted, argc, argv);
    const log_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_log") };
    defer JS_FreeValue(ctx, log_fn);
    if (JS_IsFunction(ctx, log_fn)) {
        const r = unsafe { JS_Call(ctx, log_fn, c_obj, argc, argv) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn wtgConsoleForwardNonEmptyLog(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    const state = unsafe { func_data[0] };
    const c_obj = unsafe { JS_GetPropertyStr(ctx, state, "console") };
    defer JS_FreeValue(ctx, c_obj);
    const method: []const u8 = if (magic == 1) "groupCollapsed" else "group";
    if (argc < 1) {
        wtgBidiEmitConsole(ctx, method, "info", "", 0, argv);
        return jsUndefined();
    }
    const alloc = std.heap.c_allocator;
    const formatted = wtgConsoleFormatArgs(ctx, alloc, argc, argv);
    defer unsafe { alloc.free(formatted); }
    wtgBidiEmitConsole(ctx, method, "info", formatted, argc, argv);
    const log_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_log") };
    defer JS_FreeValue(ctx, log_fn);
    if (JS_IsFunction(ctx, log_fn)) {
        const r = unsafe { JS_Call(ctx, log_fn, c_obj, argc, argv) };
        if (jsIsException(r)) wtgClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn wtgConsoleTrace(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const c_obj = unsafe { JS_GetPropertyStr(ctx, state, "console") };
    defer JS_FreeValue(ctx, c_obj);
    const log_fn = unsafe { JS_GetPropertyStr(ctx, state, "orig_log") };
    defer JS_FreeValue(ctx, log_fn);
    if (argc > 0) {
        const alloc = std.heap.c_allocator;
        const formatted = wtgConsoleFormatArgs(ctx, alloc, argc, argv);
        defer unsafe { alloc.free(formatted); }
        wtgBidiEmitConsole(ctx, "trace", "info", formatted, argc, argv);
        if (JS_IsFunction(ctx, log_fn)) {
            const r = unsafe { JS_Call(ctx, log_fn, c_obj, argc, argv) };
            if (jsIsException(r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
    } else {
        const mv = jsNewString(ctx, "console.trace");
        defer JS_FreeValue(ctx, mv);
        const args: [1]JSValue = [ mv ];
        unsafe { wtgBidiEmitConsole(ctx, "trace", "info", "console.trace", 1, @ptrCast(&args[0])); }
        if (JS_IsFunction(ctx, log_fn)) {
            const r = unsafe { JS_Call(ctx, log_fn, c_obj, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) wtgClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
    }
    return jsUndefined();
}

@c fn wtgConsoleNoop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

fn wtgFuncLenIsZero(ctx: *JSContext, fn_val: JSValue): bool {
    const len_v = unsafe { JS_GetPropertyStr(ctx, fn_val, "length") };
    defer JS_FreeValue(ctx, len_v);
    let n: i32 = -1;
    if (JS_ToInt32(ctx, &n, len_v) < 0) {
        wtgClearExc(ctx);
        return false;
    }
    return n == 0;
}

fn wtgWrapConsoleZeroLen(ctx: *JSContext, c_obj: JSValue, name: [*:0]const u8!, magic: i32) {
    const cur_fn = unsafe { JS_GetPropertyStr(ctx, c_obj, name) };
    if (JS_IsFunction(ctx, cur_fn)) {
        let log_data: [2]JSValue = [ c_obj, cur_fn ];
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleLogWrap, name, 0, magic, 2, @ptrCast(&log_data[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, name, f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_fn);
}

pub fn installConsoleMethods(ctx: *JSContext, global: JSValue) {
    const c_obj = unsafe { JS_GetPropertyStr(ctx, global, "console") };
    defer JS_FreeValue(ctx, c_obj);
    if (!wtgIsObj(c_obj)) return;

    // Per Console Standard / WebIDL namespace: global.console is { writable: true, enumerable: false, configurable: true }
    unsafe {
        * = JS_DefinePropertyValueStr(
            ctx,
            global,
            "console",
            JS_DupValue(ctx, c_obj),
            JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE,
        );
    }

    // Per Console Standard: console's [[Prototype]] is an empty ordinary object whose [[Prototype]] is %Object.prototype%
    const empty_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, c_obj, empty_proto);
    JS_FreeValue(ctx, empty_proto);

    webidlDefineToStringTag(ctx, c_obj, "console");

    const state = JS_NewObject(ctx);
    const timers = JS_NewObject(ctx);
    const counters = JS_NewObject(ctx);
    const orig_log = unsafe { JS_GetPropertyStr(ctx, c_obj, "log") };
    const orig_warn = unsafe { JS_GetPropertyStr(ctx, c_obj, "warn") };
    const native_te = unsafe { JS_GetPropertyStr(ctx, c_obj, "__capsurf_timeEnd") };
    unsafe {
        * = JS_SetPropertyStr(ctx, state, "console", JS_DupValue(ctx, c_obj));
        * = JS_SetPropertyStr(ctx, state, "timers", timers);
        * = JS_SetPropertyStr(ctx, state, "counters", counters);
        * = JS_SetPropertyStr(ctx, state, "orig_log", orig_log);
        * = JS_SetPropertyStr(ctx, state, "orig_warn", orig_warn);
        if (JS_IsFunction(ctx, native_te)) {
            * = JS_SetPropertyStr(ctx, state, "native_timeEnd", native_te);
            const te_atom = JS_NewAtom(ctx, "__capsurf_timeEnd");
            * = JS_DeleteProperty(ctx, c_obj, te_atom, 0);
            JS_FreeAtom(ctx, te_atom);
        } else {
            JS_FreeValue(ctx, native_te);
        }
    }
    defer JS_FreeValue(ctx, state);
    let state_arr: [1]JSValue = [ state ];
    let c_arr: [1]JSValue = [ c_obj ];

    const cur_time = unsafe { JS_GetPropertyStr(ctx, c_obj, "time") };
    if (!JS_IsFunction(ctx, cur_time) || !wtgFuncLenIsZero(ctx, cur_time)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleTime, "time", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "time", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_time);

    const cur_timelog = unsafe { JS_GetPropertyStr(ctx, c_obj, "timeLog") };
    if (!JS_IsFunction(ctx, cur_timelog) || !wtgFuncLenIsZero(ctx, cur_timelog)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleTimeLog, "timeLog", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "timeLog", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_timelog);

    const cur_timeend = unsafe { JS_GetPropertyStr(ctx, c_obj, "timeEnd") };
    if (!JS_IsFunction(ctx, cur_timeend) || !wtgFuncLenIsZero(ctx, cur_timeend)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleTimeEnd, "timeEnd", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "timeEnd", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_timeend);

    const cur_count = unsafe { JS_GetPropertyStr(ctx, c_obj, "count") };
    if (!JS_IsFunction(ctx, cur_count) || !wtgFuncLenIsZero(ctx, cur_count)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleCount, "count", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "count", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_count);

    const cur_countreset = unsafe { JS_GetPropertyStr(ctx, c_obj, "countReset") };
    if (!JS_IsFunction(ctx, cur_countreset) || !wtgFuncLenIsZero(ctx, cur_countreset)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleCountReset, "countReset", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "countReset", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_countreset);

    wtgWrapConsoleZeroLen(ctx, c_obj, "log", 0);
    wtgWrapConsoleZeroLen(ctx, c_obj, "info", 1);
    wtgWrapConsoleZeroLen(ctx, c_obj, "warn", 2);
    wtgWrapConsoleZeroLen(ctx, c_obj, "error", 3);
    wtgWrapConsoleZeroLen(ctx, c_obj, "debug", 4);

    const cur_assert = unsafe { JS_GetPropertyStr(ctx, c_obj, "assert") };
    if (!JS_IsFunction(ctx, cur_assert) || !wtgFuncLenIsZero(ctx, cur_assert)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleAssert, "assert", 0, 0, 1, @ptrCast(&c_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "assert", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_assert);

    const cur_dir = unsafe { JS_GetPropertyStr(ctx, c_obj, "dir") };
    if (!JS_IsFunction(ctx, cur_dir) || !wtgFuncLenIsZero(ctx, cur_dir)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleFirstArgLog, "dir", 0, 0, 1, @ptrCast(&c_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "dir", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_dir);

    const cur_dirxml = unsafe { JS_GetPropertyStr(ctx, c_obj, "dirxml") };
    if (!JS_IsFunction(ctx, cur_dirxml) || !wtgFuncLenIsZero(ctx, cur_dirxml)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleForwardLog, "dirxml", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "dirxml", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_dirxml);

    const cur_table = unsafe { JS_GetPropertyStr(ctx, c_obj, "table") };
    if (!JS_IsFunction(ctx, cur_table) || !wtgFuncLenIsZero(ctx, cur_table)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleFirstArgLog, "table", 0, 0, 1, @ptrCast(&c_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "table", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_table);

    const cur_trace = unsafe { JS_GetPropertyStr(ctx, c_obj, "trace") };
    if (!JS_IsFunction(ctx, cur_trace) || !wtgFuncLenIsZero(ctx, cur_trace)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleTrace, "trace", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "trace", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_trace);

    const cur_group = unsafe { JS_GetPropertyStr(ctx, c_obj, "group") };
    if (!JS_IsFunction(ctx, cur_group) || !wtgFuncLenIsZero(ctx, cur_group)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleForwardNonEmptyLog, "group", 0, 0, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "group", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_group);

    const cur_gc = unsafe { JS_GetPropertyStr(ctx, c_obj, "groupCollapsed") };
    if (!JS_IsFunction(ctx, cur_gc) || !wtgFuncLenIsZero(ctx, cur_gc)) {
        const f = unsafe { JS_NewCFunctionData2(ctx, wtgConsoleForwardNonEmptyLog, "groupCollapsed", 0, 1, 1, @ptrCast(&state_arr[0])) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, c_obj, "groupCollapsed", f, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cur_gc);

    const cur_ge = unsafe { JS_GetPropertyStr(ctx, c_obj, "groupEnd") };
    if (!JS_IsFunction(ctx, cur_ge) || !wtgFuncLenIsZero(ctx, cur_ge)) {
        webidlDefineMethod(ctx, c_obj, "groupEnd", wtgConsoleNoop, 0);
    }
    JS_FreeValue(ctx, cur_ge);

    const cur_clear = unsafe { JS_GetPropertyStr(ctx, c_obj, "clear") };
    if (!JS_IsFunction(ctx, cur_clear) || !wtgFuncLenIsZero(ctx, cur_clear)) {
        webidlDefineMethod(ctx, c_obj, "clear", wtgConsoleNoop, 0);
    }
    JS_FreeValue(ctx, cur_clear);
}

