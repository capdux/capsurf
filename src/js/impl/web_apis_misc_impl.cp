// src/js/impl/web_apis_misc_impl.cp
// Native CP implementation for TimeRanges, MediaError, ServiceWorkerContainer,
// ServiceWorkerRegistration, VisualViewport (+ global.visualViewport),
// VTTRegion, NavigateEvent, Navigation (+ global.navigation), CookieChangeEvent.

import { OwnedBytes, ManagedVec } from "cap:col";
import { hlScrollToFragment } from "./history_location_impl.cp";

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JSPropertyEnum,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetProperty,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyValue,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_ValueToAtom,
    JS_FreeAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_NewPromiseCapability,
    JS_GetException,
    JS_Call,
    JS_CallConstructor,
    JS_ParseJSON,
    JS_ToCStringLen2,
    JS_ToFloat64,
    JS_ToInt32,
    JS_AtomToCStringLen,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsArray,
    JS_IsFunction,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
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
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlDefineConstant,
} from "../webidl_runtime.cp";
import { getHostMilliTimestamp } from "../../eval/host_clock.cp";
import { computeActiveWindowStorageKey, computeWindowStorageKey } from "./messaging_impl.cp";
import { ttRequireScriptUrl } from "./trusted_types_impl.cp";

@c {
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_SetProperty(ctx: *JSContext, this_obj: JSValue, prop: u32, val: JSValue): i32;
    fn JS_HasProperty(ctx: *JSContext, this_obj: JSValue, prop: u32): i32;
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
    fn JS_IsSameValue(ctx: *JSContext, op1: JSValue, op2: JSValue): bool;
    fn JS_GetOwnPropertyNames(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue, flags: i32): i32;
    fn JS_FreePropertyEnum(ctx: *JSContext, tab: [*]JSPropertyEnum!?, len: u32);
}

let g_nav_next_entry_uid: u64 = 1;

let g_timeranges_class_id: u32 = 0;
let g_mediaerror_class_id: u32 = 0;
let g_sw_container_class_id: u32 = 0;
let g_sw_reg_class_id: u32 = 0;
let g_sw_class_id: u32 = 0;
let g_visual_viewport_class_id: u32 = 0;
let g_bar_prop_class_id: u32 = 0;
let g_external_class_id: u32 = 0;
let g_vtt_region_class_id: u32 = 0;
let g_navigate_event_class_id: u32 = 0;
let g_navigation_class_id: u32 = 0;
let g_nav_history_entry_class_id: u32 = 0;
let g_nav_transition_class_id: u32 = 0;
let g_nav_activation_class_id: u32 = 0;
let g_nav_dest_class_id: u32 = 0;
let g_nav_precommit_ctrl_class_id: u32 = 0;
let g_nav_current_entry_change_event_class_id: u32 = 0;
let g_page_swap_event_class_id: u32 = 0;
let g_page_reveal_event_class_id: u32 = 0;
let g_cookie_change_event_class_id: u32 = 0;
let g_cookie_store_class_id: u32 = 0;
let g_clipboard_class_id: u32 = 0;
let g_trusted_html_class_id: u32 = 0;
let g_close_watcher_class_id: u32 = 0;
let g_origin_class_id: u32 = 0;
let g_origin_next_opaque_id: i32 = 1;
let g_not_restored_reason_details_class_id: u32 = 0;
let g_not_restored_reasons_class_id: u32 = 0;

fn cwGetFlag(ctx: *JSContext, obj: JSValue, key: [*:0]const u8): bool {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, key) };
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsException(v)) return false;
    return jsToBool(ctx, v);
}

fn cwSetFlag(ctx: *JSContext, obj: JSValue, key: [*:0]const u8, val: bool) {
    unsafe { * = JS_DefinePropertyValueStr(ctx, obj, key, jsBool(val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
}

fn cwDispatchEvent(ctx: *JSContext, obj: JSValue, ev_type: [*:0]const u8, cancelable: bool): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return true;
    const init_obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(cancelable)); }
    let cargs: [2]JSValue = [jsNewString(ctx, std.mem.span(ev_type)), init_obj];
    const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&cargs[0])) };
    JS_FreeValue(ctx, cargs[0]);
    JS_FreeValue(ctx, cargs[1]);
    if (jsIsException(ev)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return true;
    }
    defer JS_FreeValue(ctx, ev);
    const dispatch_fn = unsafe { JS_GetPropertyStr(ctx, obj, "dispatchEvent") };
    defer JS_FreeValue(ctx, dispatch_fn);
    if (!JS_IsFunction(ctx, dispatch_fn)) return true;
    let dargs: [1]JSValue = [ev];
    const r = unsafe { JS_Call(ctx, dispatch_fn, obj, 1, @ptrCast(&dargs[0])) };
    if (jsIsException(r)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return true;
    }
    defer JS_FreeValue(ctx, r);
    return jsToBool(ctx, r);
}

fn cwGetHandler(ctx: *JSContext, this_val: JSValue, key: [*:0]const u8): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_close_watcher_class_id) == null) return jsException();
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, key) };
    if (jsIsUndefined(v) || jsIsException(v)) {
        if (jsIsException(v)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

fn cwSetHandler(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, key: [*:0]const u8, ev_type: [*:0]const u8): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_close_watcher_class_id) == null) return jsException();
    const prev = unsafe { JS_GetPropertyStr(ctx, this_val, key) };
    if (JS_IsFunction(ctx, prev)) {
        const rem = unsafe { JS_GetPropertyStr(ctx, this_val, "removeEventListener") };
        if (JS_IsFunction(ctx, rem)) {
            let rargs: [2]JSValue = [jsNewString(ctx, std.mem.span(ev_type)), prev];
            const r = unsafe { JS_Call(ctx, rem, this_val, 2, @ptrCast(&rargs[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, rargs[0]);
        }
        JS_FreeValue(ctx, rem);
    }
    JS_FreeValue(ctx, prev);
    const val = wmGetArg(argc, argv, 0);
    if (JS_IsFunction(ctx, val)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, key, JS_DupValue(ctx, val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        const add = unsafe { JS_GetPropertyStr(ctx, this_val, "addEventListener") };
        if (JS_IsFunction(ctx, add)) {
            let aargs: [2]JSValue = [jsNewString(ctx, std.mem.span(ev_type)), val];
            const r = unsafe { JS_Call(ctx, add, this_val, 2, @ptrCast(&aargs[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, aargs[0]);
        }
        JS_FreeValue(ctx, add);
    } else {
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, key, jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
    return jsUndefined();
}

@c fn qjs_close_watcher_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const obj = JS_NewObjectClass(ctx, g_close_watcher_class_id);
    if (jsIsException(obj)) return obj;
    unsafe { JS_SetOpaque(obj, @ptrFromInt(1)); }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    wmCallEventTargetInit(ctx, g, obj);
    cwSetFlag(ctx, obj, "__cw_destroyed", false);
    return obj;
}

@c fn qjs_close_watcher_request_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_close_watcher_class_id) == null) return jsException();
    if (cwGetFlag(ctx, this_val, "__cw_destroyed")) return jsUndefined();
    const not_canceled = cwDispatchEvent(ctx, this_val, "cancel", true);
    if (not_canceled && !cwGetFlag(ctx, this_val, "__cw_destroyed")) {
        cwSetFlag(ctx, this_val, "__cw_destroyed", true);
        * = cwDispatchEvent(ctx, this_val, "close", false);
    }
    return jsUndefined();
}

@c fn qjs_close_watcher_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_close_watcher_class_id) == null) return jsException();
    if (cwGetFlag(ctx, this_val, "__cw_destroyed")) return jsUndefined();
    cwSetFlag(ctx, this_val, "__cw_destroyed", true);
    * = cwDispatchEvent(ctx, this_val, "close", false);
    return jsUndefined();
}

@c fn qjs_close_watcher_destroy(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_close_watcher_class_id) == null) return jsException();
    cwSetFlag(ctx, this_val, "__cw_destroyed", true);
    return jsUndefined();
}

@c fn qjs_close_watcher_get_oncancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return cwGetHandler(ctx, this_val, "__cw_oncancel");
}

@c fn qjs_close_watcher_set_oncancel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return cwSetHandler(ctx, this_val, argc, argv, "__cw_oncancel", "cancel");
}

@c fn qjs_close_watcher_get_onclose(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return cwGetHandler(ctx, this_val, "__cw_onclose");
}

@c fn qjs_close_watcher_set_onclose(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return cwSetHandler(ctx, this_val, argc, argv, "__cw_onclose", "close");
}

@c fn qjs_trusted_html_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_trusted_html_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_trusted_html_class_id) == null) return jsException();
    return jsNewString(ctx, "");
}

fn wmGetArg(argc: i32, argv: [*]const JSValue!, idx: i32): JSValue {
    if (idx < argc) return unsafe { argv[idx] };
    return jsUndefined();
}

fn wmToStringSlice(ctx: *JSContext, val: JSValue, len_out: *usize): [*]const u8!? {
    return JS_ToCStringLen2(ctx, len_out, val, 0);
}

fn wmDupEventTargetProto(ctx: *JSContext, global_obj: JSValue): JSValue {
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    defer JS_FreeValue(ctx, et_ctor);
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor)) {
        const et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
        if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
            return et_proto;
        }
        JS_FreeValue(ctx, et_proto);
    }
    return jsUndefined();
}

fn wmCallEventTargetInit(ctx: *JSContext, global_obj: JSValue, obj: JSValue) {
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    defer JS_FreeValue(ctx, et_ctor);
    if (JS_IsFunction(ctx, et_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r = JS_Call(ctx, et_ctor, obj, 0, unsafe { @ptrCast(&dummy[0]) });
        if (jsIsException(r)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, r);
        }
    }
}

fn wmDupEventProto(ctx: *JSContext, global_obj: JSValue): JSValue {
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    if (!jsIsUndefined(ev_ctor) && !jsIsException(ev_ctor)) {
        const ev_proto = unsafe { JS_GetPropertyStr(ctx, ev_ctor, "prototype") };
        if (!jsIsUndefined(ev_proto) && !jsIsException(ev_proto) && ev_proto.tag == JS_TAG_OBJECT) {
            return ev_proto;
        }
        JS_FreeValue(ctx, ev_proto);
    }
    return jsUndefined();
}

fn wmInstallGlobalAlias(ctx: *JSContext, global_obj: JSValue, name: [*:0]const u8, val: JSValue) {
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, name, JS_DupValue(ctx, val), JS_PROP_C_W_E); }
    const win_obj = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
    if (!jsIsUndefined(win_obj) && !jsIsNull(win_obj) && win_obj.tag == JS_TAG_OBJECT) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, win_obj, name, JS_DupValue(ctx, val), JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, win_obj);
}

// ============================================================================
// 1. TimeRanges
// ============================================================================

@c fn qjs_timeranges_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

pub fn createEmptyTimeRanges(ctx: *JSContext): JSValue {
    if (g_timeranges_class_id == 0) return jsUndefined();
    const obj = JS_NewObjectClass(ctx, g_timeranges_class_id);
    if (obj.tag == JS_TAG_OBJECT) {
        unsafe { JS_SetOpaque(obj, @ptrFromInt(1)); }
    }
    return obj;
}

@c fn qjs_timeranges_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_timeranges_class_id) == null) return jsException();
    return jsInt(0);
}

@c fn qjs_timeranges_range_err(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_timeranges_class_id) == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "1 argument required, but only 0 present.");
    return webidlThrowDOMException(ctx, "Index out of range", "IndexSizeError");
}

// ============================================================================
// 2. MediaError
// ============================================================================

pub fn createMediaError(ctx: *JSContext, code: i32, msg: []const u8): JSValue {
    if (g_mediaerror_class_id == 0) return jsNull();
    const obj = JS_NewObjectClass(ctx, g_mediaerror_class_id);
    if (obj.tag == JS_TAG_OBJECT) {
        unsafe {
            JS_SetOpaque(obj, @ptrFromInt(1));
            * = JS_SetPropertyStr(ctx, obj, "_code", jsInt(code));
            * = JS_SetPropertyStr(ctx, obj, "_message", jsNewString(ctx, msg));
        }
    }
    return obj;
}

@c fn qjs_mediaerror_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_mediaerror_get_code(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_mediaerror_class_id) == null) return jsException();
    const cv = unsafe { JS_GetPropertyStr(ctx, this_val, "_code") };
    if (jsIsUndefined(cv) || jsIsNull(cv)) {
        JS_FreeValue(ctx, cv);
        return jsInt(0);
    }
    return cv;
}

@c fn qjs_mediaerror_get_message(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_mediaerror_class_id) == null) return jsException();
    const mv = unsafe { JS_GetPropertyStr(ctx, this_val, "_message") };
    if (mv.tag == JS_TAG_STRING) return mv;
    JS_FreeValue(ctx, mv);
    return jsNewString(ctx, "");
}

// ============================================================================
// 3. ServiceWorkerContainer & ServiceWorkerRegistration
// ============================================================================

@c fn qjs_sw_container_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_sw_reg_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_sw_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@tls let g_sw_next_wid: i32 = 100001;

fn swClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn swGetOwnerWindow(ctx: *JSContext, this_val: JSValue, global: JSValue): JSValue {
    if (this_val.tag == JS_TAG_OBJECT && !jsIsNull(this_val)) {
        const ow = unsafe { JS_GetPropertyStr(ctx, this_val, "_ownerWin") };
        if (!jsIsException(ow) && ow.tag == JS_TAG_OBJECT && !jsIsNull(ow)) {
            return ow;
        }
        if (jsIsException(ow)) swClearExc(ctx) else JS_FreeValue(ctx, ow);
    }
    const ctor_win = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_bc_ctor_win") };
    if (!jsIsException(ctor_win) && ctor_win.tag == JS_TAG_OBJECT && !jsIsNull(ctor_win)) {
        return ctor_win;
    }
    if (jsIsException(ctor_win)) swClearExc(ctx) else JS_FreeValue(ctx, ctor_win);

    const stk = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_active_window_stack") };
    defer if (!jsIsException(stk)) JS_FreeValue(ctx, stk);
    if (jsIsException(stk)) {
        swClearExc(ctx);
        return jsUndefined();
    }
    if (JS_IsArray(stk)) {
        const lval = unsafe { JS_GetPropertyStr(ctx, stk, "length") };
        let slen: i32 = 0;
        if (JS_ToInt32(ctx, &slen, lval) < 0) swClearExc(ctx);
        JS_FreeValue(ctx, lval);
        if (slen > 0) {
            const top_win = JS_GetPropertyUint32(ctx, stk, @as(u32, @intCast(slen - 1)));
            if (top_win.tag == JS_TAG_OBJECT && !jsIsNull(top_win)) return top_win;
            JS_FreeValue(ctx, top_win);
        }
    }
    return jsUndefined();
}

fn swGetBackingContainer(ctx: *JSContext, this_val: JSValue): JSValue {
    if (this_val.tag == JS_TAG_OBJECT && !jsIsNull(this_val)) {
        const sc = unsafe { JS_GetPropertyStr(ctx, this_val, "_sharedContainer") };
        if (!jsIsException(sc) && sc.tag == JS_TAG_OBJECT && !jsIsNull(sc)) {
            return sc;
        }
        if (jsIsException(sc)) swClearExc(ctx) else JS_FreeValue(ctx, sc);
    }
    return JS_DupValue(ctx, this_val);
}

fn swGetActiveBaseHref(ctx: *JSContext, this_val: JSValue, global: JSValue): JSValue {
    const owner_win = swGetOwnerWindow(ctx, this_val, global);
    if (owner_win.tag == JS_TAG_OBJECT && !jsIsNull(owner_win)) {
        defer JS_FreeValue(ctx, owner_win);
        const wloc = unsafe { JS_GetPropertyStr(ctx, owner_win, "location") };
        if (!jsIsException(wloc) && wloc.tag == JS_TAG_OBJECT && !jsIsNull(wloc)) {
            const whref = unsafe { JS_GetPropertyStr(ctx, wloc, "href") };
            if (!jsIsException(whref) && whref.tag == JS_TAG_STRING && jsToBool(ctx, whref)) {
                JS_FreeValue(ctx, wloc);
                return whref;
            }
            if (jsIsException(whref)) swClearExc(ctx) else JS_FreeValue(ctx, whref);
        }
        if (jsIsException(wloc)) swClearExc(ctx) else JS_FreeValue(ctx, wloc);
    } else {
        JS_FreeValue(ctx, owner_win);
    }

    const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
    defer JS_FreeValue(ctx, loc);
    if (!jsIsException(loc) && loc.tag == JS_TAG_OBJECT && !jsIsNull(loc)) {
        const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        if (!jsIsException(href) && href.tag == JS_TAG_STRING && jsToBool(ctx, href)) return href;
        if (jsIsException(href)) swClearExc(ctx) else JS_FreeValue(ctx, href);
    }
    return jsNewString(ctx, "http://127.0.0.1:8787/");
}

fn swResolveUrlAbs(ctx: *JSContext, global: JSValue, raw_val: JSValue, base_val: JSValue): JSValue {
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, global, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) return JS_DupValue(ctx, raw_val);
    let uargs: [2]JSValue = [raw_val, base_val];
    const parsed = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&uargs[0])) };
    if (jsIsException(parsed)) {
        swClearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, parsed);
    const href = unsafe { JS_GetPropertyStr(ctx, parsed, "href") };
    if (jsIsException(href)) {
        swClearExc(ctx);
        return jsUndefined();
    }
    return href;
}

fn swLoadScriptSource(ctx: *JSContext, global: JSValue, abs_url_v: JSValue, origin_v: JSValue): JSValue {
    const gate_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_script_gate") };
    if (JS_IsFunction(ctx, gate_fn)) {
        const w_str = jsNewString(ctx, "worker");
        const e_str = jsNewString(ctx, "");
        const z_str = jsNewString(ctx, "0");
        let gargs: [7]JSValue = [w_str, origin_v, e_str, abs_url_v, e_str, e_str, z_str];
        const gr = unsafe { JS_Call(ctx, gate_fn, global, 7, @ptrCast(&gargs[0])) };
        JS_FreeValue(ctx, w_str);
        JS_FreeValue(ctx, e_str);
        JS_FreeValue(ctx, z_str);
        JS_FreeValue(ctx, gate_fn);
        if (jsIsException(gr)) {
            swClearExc(ctx);
        } else if (gr.tag == JS_TAG_STRING) {
            return gr;
        } else {
            JS_FreeValue(ctx, gr);
        }
    } else {
        JS_FreeValue(ctx, gate_fn);
    }

    const http_get_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_http_get") };
    if (JS_IsFunction(ctx, http_get_fn)) {
        let hargs: [1]JSValue = [abs_url_v];
        const hr = unsafe { JS_Call(ctx, http_get_fn, global, 1, @ptrCast(&hargs[0])) };
        JS_FreeValue(ctx, http_get_fn);
        if (jsIsException(hr)) {
            swClearExc(ctx);
        } else if (hr.tag == JS_TAG_STRING) {
            return hr;
        } else {
            JS_FreeValue(ctx, hr);
        }
    } else {
        JS_FreeValue(ctx, http_get_fn);
    }

    const fix_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_fixture_fetch") };
    if (JS_IsFunction(ctx, fix_fn)) {
        const emp = jsNewString(ctx, "{}");
        let fargs: [2]JSValue = [abs_url_v, emp];
        const fr = unsafe { JS_Call(ctx, fix_fn, global, 2, @ptrCast(&fargs[0])) };
        JS_FreeValue(ctx, emp);
        JS_FreeValue(ctx, fix_fn);
        if (jsIsException(fr)) {
            swClearExc(ctx);
        } else if (fr.tag == JS_TAG_STRING) {
            return fr;
        } else {
            JS_FreeValue(ctx, fr);
        }
    } else {
        JS_FreeValue(ctx, fix_fn);
    }

    const nfix_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_native_load_fixture") };
    if (JS_IsFunction(ctx, nfix_fn)) {
        let nargs: [1]JSValue = [abs_url_v];
        const nr = unsafe { JS_Call(ctx, nfix_fn, global, 1, @ptrCast(&nargs[0])) };
        JS_FreeValue(ctx, nfix_fn);
        if (jsIsException(nr)) {
            swClearExc(ctx);
        } else if (nr.tag == JS_TAG_STRING) {
            return nr;
        } else {
            JS_FreeValue(ctx, nr);
        }
    } else {
        JS_FreeValue(ctx, nfix_fn);
    }

    const http_req_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_http_request") };
    defer JS_FreeValue(ctx, http_req_fn);
    if (JS_IsFunction(ctx, http_req_fn)) {
        const m_get = jsNewString(ctx, "GET");
        defer JS_FreeValue(ctx, m_get);
        const empty_s = jsNewString(ctx, "");
        defer JS_FreeValue(ctx, empty_s);
        const hdr_s = jsNewString(ctx, "{}");
        defer JS_FreeValue(ctx, hdr_s);
        let hargs: [5]JSValue = [abs_url_v, m_get, empty_s, empty_s, hdr_s];
        const resp_v = unsafe { JS_Call(ctx, http_req_fn, global, 5, @ptrCast(&hargs[0])) };
        if (jsIsException(resp_v)) {
            swClearExc(ctx);
        } else {
            defer JS_FreeValue(ctx, resp_v);
            if (resp_v.tag == JS_TAG_STRING) {
                let rlen: usize = 0;
                const rptr = unsafe { JS_ToCStringLen2(ctx, &rlen, resp_v, 0) };
                if (rptr != null) {
                    const rstr = unsafe { rptr.?[0..rlen] };
                    const parsed = unsafe { JS_ParseJSON(ctx, @ptrCast(rstr.ptr), rstr.len, "<sw-http>") };
                    unsafe { JS_FreeCString(ctx, rptr); }
                    if (jsIsException(parsed)) {
                        swClearExc(ctx);
                    } else {
                        defer JS_FreeValue(ctx, parsed);
                        if (parsed.tag == JS_TAG_OBJECT) {
                            let status_code: i32 = 200;
                            const st_v = unsafe { JS_GetPropertyStr(ctx, parsed, "status") };
                            if (jsIsException(st_v)) {
                                swClearExc(ctx);
                            } else {
                                if (!jsIsUndefined(st_v) && !jsIsNull(st_v)) {
                                    * = JS_ToInt32(ctx, &status_code, st_v);
                                }
                                JS_FreeValue(ctx, st_v);
                            }
                            if (status_code >= 200 && status_code <= 299) {
                                const body_v = unsafe { JS_GetPropertyStr(ctx, parsed, "body") };
                                if (jsIsException(body_v)) {
                                    swClearExc(ctx);
                                } else if (body_v.tag == JS_TAG_STRING) {
                                    return body_v;
                                } else {
                                    JS_FreeValue(ctx, body_v);
                                }
                                const b64_v = unsafe { JS_GetPropertyStr(ctx, parsed, "bodyBase64") };
                                if (jsIsException(b64_v)) {
                                    swClearExc(ctx);
                                } else if (b64_v.tag == JS_TAG_STRING) {
                                    defer JS_FreeValue(ctx, b64_v);
                                    let blen: usize = 0;
                                    const bptr = unsafe { JS_ToCStringLen2(ctx, &blen, b64_v, 0) };
                                    if (bptr != null) {
                                        defer unsafe { JS_FreeCString(ctx, bptr); }
                                        const b64_s = unsafe { bptr.?[0..blen] };
                                        if (blen == 0) {
                                            return jsNewString(ctx, "");
                                        }
                                        const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64_s) catch 0;
                                        if (dec_len > 0) {
                                            let dec_buf = OwnedBytes.init(std.heap.c_allocator);
                                            defer dec_buf.deinit();
                                            dec_buf.reserve(dec_len) catch {};
                                            if (dec_buf.capacity() >= dec_len) {
                                                dec_buf.len = dec_len;
                                                dec_buf.items = dec_buf.buf[0..dec_len];
                                                let dec_ok = true;
                                                std.base64.standard.Decoder.decode(dec_buf.asMutSlice(), b64_s) catch {
                                                    dec_ok = false;
                                                };
                                                if (dec_ok) {
                                                    return jsNewString(ctx, dec_buf.asSlice());
                                                }
                                            }
                                        }
                                    }
                                } else {
                                    JS_FreeValue(ctx, b64_v);
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    return jsNull();
}

fn swEnsureSubMap(ctx: *JSContext, container: JSValue, prop_name: [*:0]const u8): JSValue {
    const existing = unsafe { JS_GetPropertyStr(ctx, container, prop_name) };
    if (!jsIsException(existing) && existing.tag == JS_TAG_OBJECT && !jsIsNull(existing)) {
        return existing;
    }
    if (jsIsException(existing)) swClearExc(ctx) else JS_FreeValue(ctx, existing);
    const created = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, container, prop_name, JS_DupValue(ctx, created)); }
    return created;
}

fn swStrPropEquals(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8, expected: []const u8): bool {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    if (jsIsException(v)) {
        swClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, v);
    if (v.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return std.mem.eql(u8, s, expected);
}

fn swSameStringVal(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    if (a.tag != JS_TAG_STRING || b.tag != JS_TAG_STRING) return false;
    let alen: usize = 0;
    const aptr = JS_ToCStringLen2(ctx, &alen, a, 0);
    if (aptr == null) return false;
    defer JS_FreeCString(ctx, aptr);
    let blen: usize = 0;
    const bptr = JS_ToCStringLen2(ctx, &blen, b, 0);
    if (bptr == null) return false;
    defer JS_FreeCString(ctx, bptr);
    const as_ = unsafe { aptr.?[0..alen] };
    const bs_ = unsafe { bptr.?[0..blen] };
    return std.mem.eql(u8, as_, bs_);
}

fn swResolveReady(ctx: *JSContext, store: JSValue, storage_key_v: JSValue, reg: JSValue) {
    if (store.tag != JS_TAG_OBJECT || jsIsNull(store)) return;
    if (storage_key_v.tag != JS_TAG_STRING) return;
    const atom = JS_ValueToAtom(ctx, storage_key_v);
    const ready_res = unsafe { JS_GetPropertyStr(ctx, store, "_sw_ready_resolves") };
    if (!jsIsException(ready_res) && ready_res.tag == JS_TAG_OBJECT && !jsIsNull(ready_res)) {
        const res_fn = JS_GetProperty(ctx, ready_res, atom);
        if (!jsIsException(res_fn) && JS_IsFunction(ctx, res_fn)) {
            let rargs: [1]JSValue = [reg];
            const rr = unsafe { JS_Call(ctx, res_fn, jsUndefined(), 1, @ptrCast(&rargs[0])) };
            if (jsIsException(rr)) swClearExc(ctx) else JS_FreeValue(ctx, rr);
            * = JS_DeleteProperty(ctx, ready_res, atom, 0);
        }
        if (jsIsException(res_fn)) swClearExc(ctx) else JS_FreeValue(ctx, res_fn);
    }
    if (jsIsException(ready_res)) swClearExc(ctx) else JS_FreeValue(ctx, ready_res);

    const ready_proms = unsafe { JS_GetPropertyStr(ctx, store, "_sw_ready_promises") };
    if (!jsIsException(ready_proms) && ready_proms.tag == JS_TAG_OBJECT && !jsIsNull(ready_proms)) {
        * = JS_DeleteProperty(ctx, ready_proms, atom, 0);
    }
    if (jsIsException(ready_proms)) swClearExc(ctx) else JS_FreeValue(ctx, ready_proms);
    JS_FreeAtom(ctx, atom);
}

fn swBuildRegKey(ctx: *JSContext, storage_key: []const u8, scope_v: JSValue): JSValue {
    let sc_len: usize = 0;
    const sc_ptr = wmToStringSlice(ctx, scope_v, &sc_len);
    if (sc_ptr == null) {
        return jsNewString(ctx, storage_key);
    }
    const sc_s = unsafe { sc_ptr.?[0..sc_len] };
    defer JS_FreeCString(ctx, sc_ptr);
    if (sc_s.len == 0) {
        return jsNewString(ctx, storage_key);
    }
    let buf: [2048]u8 = [0; 2048];
    const total = storage_key.len + 1 + sc_s.len;
    if (total <= buf.len) {
        std.mem.copyForwards(u8, buf[0..storage_key.len], storage_key);
        buf[storage_key.len] = '|';
        std.mem.copyForwards(u8, buf[storage_key.len + 1 .. total], sc_s);
        return jsNewString(ctx, buf[0..total]);
    }
    return jsNewString(ctx, storage_key);
}

fn swNotifyWorkerUpdateFound(ctx: *JSContext, reg: JSValue) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_v = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_host_dispatch_updatefound") };
    if (jsIsException(fn_v)) {
        swClearExc(ctx);
        return;
    }
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return;

    let sent_wids: [3]i32 = [0, 0, 0];
    let sent_count: usize = 0;
    let slot_idx: usize = 0;
    while (slot_idx < 3) : (slot_idx += 1) {
        const w = if (slot_idx == 0)
            unsafe { JS_GetPropertyStr(ctx, reg, "active") }
        else if (slot_idx == 1)
            unsafe { JS_GetPropertyStr(ctx, reg, "waiting") }
        else
            unsafe { JS_GetPropertyStr(ctx, reg, "installing") };
        if (jsIsException(w)) {
            swClearExc(ctx);
            continue;
        }
        defer JS_FreeValue(ctx, w);
        if (w.tag != JS_TAG_OBJECT || jsIsNull(w)) continue;
        const wid = swGetGenProp(ctx, w, "_sw_worker_id");
        if (wid <= 0) continue;
        let dup = false;
        let j: usize = 0;
        while (j < sent_count) : (j += 1) {
            if (sent_wids[j] == wid) {
                dup = true;
                break;
            }
        }
        if (dup) continue;
        sent_wids[sent_count] = wid;
        sent_count += 1;
        let uargs: [1]JSValue = [jsInt(wid)];
        const r = unsafe { JS_Call(ctx, fn_v, g, 1, @ptrCast(&uargs[0])) };
        if (jsIsException(r)) {
            swClearExc(ctx);
        } else {
            JS_FreeValue(ctx, r);
        }
    }
}

fn swNotifyWorkerUpdateFoundOnce(ctx: *JSContext, reg: JSValue, sw: JSValue) {
    const sent_v = unsafe { JS_GetPropertyStr(ctx, sw, "_sw_w_updatefound_sent") };
    if (jsIsException(sent_v)) {
        swClearExc(ctx);
    } else {
        const already_sent = jsToBool(ctx, sent_v);
        JS_FreeValue(ctx, sent_v);
        if (already_sent) return;
    }
    unsafe { * = JS_SetPropertyStr(ctx, sw, "_sw_w_updatefound_sent", jsBool(true)); }
    swNotifyWorkerUpdateFound(ctx, reg);
}

fn swNotifyWorkerStateChange(ctx: *JSContext, reg: JSValue, sw: JSValue, state_str: []const u8) {
    const target_wid = swGetGenProp(ctx, sw, "_sw_worker_id");
    if (target_wid <= 0) return;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_v = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_host_dispatch_statechange") };
    if (jsIsException(fn_v)) {
        swClearExc(ctx);
        return;
    }
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return;

    let sent_wids: [3]i32 = [0, 0, 0];
    let sent_count: usize = 0;
    let slot_idx: usize = 0;
    while (slot_idx < 3) : (slot_idx += 1) {
        const w = if (slot_idx == 0)
            unsafe { JS_GetPropertyStr(ctx, reg, "active") }
        else if (slot_idx == 1)
            unsafe { JS_GetPropertyStr(ctx, reg, "waiting") }
        else
            unsafe { JS_GetPropertyStr(ctx, reg, "installing") };
        if (jsIsException(w)) {
            swClearExc(ctx);
            continue;
        }
        defer JS_FreeValue(ctx, w);
        if (w.tag != JS_TAG_OBJECT || jsIsNull(w)) continue;
        const host_wid = swGetGenProp(ctx, w, "_sw_worker_id");
        if (host_wid <= 0) continue;
        let dup = false;
        let j: usize = 0;
        while (j < sent_count) : (j += 1) {
            if (sent_wids[j] == host_wid) {
                dup = true;
                break;
            }
        }
        if (dup) continue;
        sent_wids[sent_count] = host_wid;
        sent_count += 1;
        let sargs: [3]JSValue = [jsInt(host_wid), jsInt(target_wid), jsNewString(ctx, state_str)];
        const r = unsafe { JS_Call(ctx, fn_v, g, 3, @ptrCast(&sargs[0])) };
        JS_FreeValue(ctx, sargs[2]);
        if (jsIsException(r)) {
            swClearExc(ctx);
        } else {
            JS_FreeValue(ctx, r);
        }
    }
}

@c fn qjs_sw_state_advance_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const reg = unsafe { func_data[0] };
    const sw = unsafe { func_data[1] };
    const store = unsafe { func_data[2] };
    const storage_key_v = unsafe { func_data[3] };
    if (reg.tag != JS_TAG_OBJECT || jsIsNull(reg) || sw.tag != JS_TAG_OBJECT || jsIsNull(sw)) {
        return jsUndefined();
    }
    const unreg_v = unsafe { JS_GetPropertyStr(ctx, reg, "_sw_unregistered") };
    if (jsIsException(unreg_v)) {
        swClearExc(ctx);
    } else {
        const is_unreg = jsToBool(ctx, unreg_v);
        JS_FreeValue(ctx, unreg_v);
        if (is_unreg) return jsUndefined();
    }

    if (magic == 0) {
        if (!swStrPropEquals(ctx, sw, "state", "installing")) return jsUndefined();
        * = cwDispatchEvent(ctx, reg, "updatefound", false);
        swNotifyWorkerUpdateFoundOnce(ctx, reg, sw);
        swScheduleStateAdvance(ctx, reg, sw, store, storage_key_v, 1);
    } else if (magic == 1) {
        if (!swStrPropEquals(ctx, sw, "state", "installing")) return jsUndefined();
        if (swWaitForHostInstalled(ctx, reg, sw, store, storage_key_v)) return jsUndefined();
        const old_waiting = unsafe { JS_GetPropertyStr(ctx, reg, "waiting") };
        unsafe {
            * = JS_SetPropertyStr(ctx, sw, "state", jsNewString(ctx, "installed"));
            * = JS_SetPropertyStr(ctx, reg, "installing", jsNull());
            * = JS_SetPropertyStr(ctx, reg, "waiting", JS_DupValue(ctx, sw));
        }
        if (jsIsException(old_waiting)) {
            swClearExc(ctx);
        } else {
            if (old_waiting.tag == JS_TAG_OBJECT && !jsIsNull(old_waiting) && old_waiting.u.uint64 != sw.u.uint64 && !swStrPropEquals(ctx, old_waiting, "state", "redundant")) {
                unsafe { * = JS_SetPropertyStr(ctx, old_waiting, "state", jsNewString(ctx, "redundant")); }
                * = cwDispatchEvent(ctx, old_waiting, "statechange", false);
            }
            JS_FreeValue(ctx, old_waiting);
        }
        * = cwDispatchEvent(ctx, sw, "statechange", false);
        swNotifyWorkerStateChange(ctx, reg, sw, "installed");
        swScheduleStateAdvance(ctx, reg, sw, store, storage_key_v, 2);
    } else if (magic == 2) {
        if (!swStrPropEquals(ctx, sw, "state", "installed")) return jsUndefined();
        const skip_v = unsafe { JS_GetPropertyStr(ctx, reg, "_skip_waiting_pending") };
        let skip_pending = false;
        if (jsIsException(skip_v)) {
            swClearExc(ctx);
        } else {
            skip_pending = jsToBool(ctx, skip_v);
            JS_FreeValue(ctx, skip_v);
        }
        const sw_wid = swGetGenProp(ctx, sw, "_sw_worker_id");
        const skip_pending_wid = swGetGenProp(ctx, reg, "_skip_waiting_pending_wid");
        if (skip_pending && (skip_pending_wid <= 0 || skip_pending_wid == sw_wid)) {
            unsafe {
                * = JS_SetPropertyStr(ctx, reg, "_skip_waiting_pending", jsBool(false));
                * = JS_SetPropertyStr(ctx, reg, "_skip_waiting_pending_wid", jsInt(0));
            }
            if (swTryHostSkipWaiting(ctx, reg, sw)) {
                if (swGetGenProp(ctx, reg, "_sw_activated_gen") < 0) {
                    const act_gen = swBumpGen(ctx);
                    unsafe { * = JS_SetPropertyStr(ctx, reg, "_sw_activated_gen", jsInt(act_gen)); }
                }
                if (swStrPropEquals(ctx, sw, "state", "activated")) {
                    swResolveReady(ctx, store, storage_key_v, reg);
                } else if (!swWaitForHostActivated(ctx, reg, sw, store, storage_key_v)) {
                    swScheduleStateAdvance(ctx, reg, sw, store, storage_key_v, 3);
                }
                return jsUndefined();
            }
        } else if (swIsHostWaiting(ctx, reg, sw)) {
            return jsUndefined();
        }
        const old_active = unsafe { JS_GetPropertyStr(ctx, reg, "active") };
        unsafe {
            * = JS_SetPropertyStr(ctx, sw, "state", jsNewString(ctx, "activating"));
            * = JS_SetPropertyStr(ctx, reg, "waiting", jsNull());
            * = JS_SetPropertyStr(ctx, reg, "active", JS_DupValue(ctx, sw));
        }
        if (swGetGenProp(ctx, reg, "_sw_activated_gen") < 0) {
            const act_gen = swBumpGen(ctx);
            unsafe { * = JS_SetPropertyStr(ctx, reg, "_sw_activated_gen", jsInt(act_gen)); }
        }
        if (jsIsException(old_active)) {
            swClearExc(ctx);
        } else {
            if (old_active.tag == JS_TAG_OBJECT && !jsIsNull(old_active) && old_active.u.uint64 != sw.u.uint64 && !swStrPropEquals(ctx, old_active, "state", "redundant")) {
                unsafe { * = JS_SetPropertyStr(ctx, old_active, "state", jsNewString(ctx, "redundant")); }
                * = cwDispatchEvent(ctx, old_active, "statechange", false);
            }
            JS_FreeValue(ctx, old_active);
        }
        * = cwDispatchEvent(ctx, sw, "statechange", false);
        swNotifyWorkerStateChange(ctx, reg, sw, "activating");
        if (!swWaitForHostActivated(ctx, reg, sw, store, storage_key_v)) {
            swScheduleStateAdvance(ctx, reg, sw, store, storage_key_v, 3);
        }
    } else if (magic == 3) {
        if (swStrPropEquals(ctx, sw, "state", "activated")) {
            swResolveReady(ctx, store, storage_key_v, reg);
            return jsUndefined();
        }
        if (!swStrPropEquals(ctx, sw, "state", "activating")) return jsUndefined();
        if (swWaitForHostActivated(ctx, reg, sw, store, storage_key_v)) return jsUndefined();
        unsafe { * = JS_SetPropertyStr(ctx, sw, "state", jsNewString(ctx, "activated")); }
        if (swGetGenProp(ctx, reg, "_sw_activated_gen") < 0) {
            const act_gen = swBumpGen(ctx);
            unsafe { * = JS_SetPropertyStr(ctx, reg, "_sw_activated_gen", jsInt(act_gen)); }
        }
        * = cwDispatchEvent(ctx, sw, "statechange", false);
        swNotifyWorkerStateChange(ctx, reg, sw, "activated");
        swResolveReady(ctx, store, storage_key_v, reg);
    }
    return jsUndefined();
}

fn swTryHostSkipWaiting(ctx: *JSContext, reg: JSValue, sw: JSValue): bool {
    const wid = swGetGenProp(ctx, sw, "_sw_worker_id");
    if (wid <= 0) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const skip_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_host_skip_waiting") };
    if (jsIsException(skip_fn)) {
        swClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, skip_fn);
    if (!JS_IsFunction(ctx, skip_fn)) return false;
    const scope_v = unsafe { JS_GetPropertyStr(ctx, reg, "scope") };
    if (jsIsException(scope_v)) {
        swClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, scope_v);
    let qargs: [2]JSValue = [jsInt(wid), scope_v];
    const res_v = unsafe { JS_Call(ctx, skip_fn, g, 2, @ptrCast(&qargs[0])) };
    if (jsIsException(res_v)) {
        swClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res_v);
    if (res_v.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, res_v, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    const res_s = unsafe { ptr.?[0..len] };
    if (std.mem.eql(u8, res_s, "PENDING")) {
        const pending_wid = swGetGenProp(ctx, reg, "_skip_waiting_pending_wid");
        if (pending_wid <= 0 || pending_wid == wid) {
            unsafe {
                * = JS_SetPropertyStr(ctx, reg, "_skip_waiting_pending", jsBool(false));
                * = JS_SetPropertyStr(ctx, reg, "_skip_waiting_pending_wid", jsInt(0));
            }
        }
        return false;
    }
    return std.mem.eql(u8, res_s, "OK");
}

fn swIsHostWaiting(ctx: *JSContext, reg: JSValue, sw: JSValue): bool {
    const wid = swGetGenProp(ctx, sw, "_sw_worker_id");
    if (wid <= 0) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const is_wait_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_host_is_waiting") };
    if (jsIsException(is_wait_fn)) {
        swClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, is_wait_fn);
    if (!JS_IsFunction(ctx, is_wait_fn)) return false;
    const scope_v = unsafe { JS_GetPropertyStr(ctx, reg, "scope") };
    if (jsIsException(scope_v)) {
        swClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, scope_v);
    let qargs: [2]JSValue = [jsInt(wid), scope_v];
    const is_wait_v = unsafe { JS_Call(ctx, is_wait_fn, g, 2, @ptrCast(&qargs[0])) };
    if (jsIsException(is_wait_v)) {
        swClearExc(ctx);
        return false;
    }
    const is_waiting = jsToBool(ctx, is_wait_v);
    JS_FreeValue(ctx, is_wait_v);
    return is_waiting;
}

fn swWaitForHostInstalled(ctx: *JSContext, reg: JSValue, sw: JSValue, store: JSValue, storage_key_v: JSValue): bool {
    const wid = swGetGenProp(ctx, sw, "_sw_worker_id");
    if (wid <= 0) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const is_inst_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_host_is_installing") };
    if (jsIsException(is_inst_fn)) {
        swClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, is_inst_fn);
    if (!JS_IsFunction(ctx, is_inst_fn)) return false;
    let qargs: [1]JSValue = [jsInt(wid)];
    const is_inst_v = unsafe { JS_Call(ctx, is_inst_fn, g, 1, @ptrCast(&qargs[0])) };
    if (jsIsException(is_inst_v)) {
        swClearExc(ctx);
        return false;
    }
    const is_installing = jsToBool(ctx, is_inst_v);
    JS_FreeValue(ctx, is_inst_v);
    if (!is_installing) return false;

    const on_inst_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_host_on_installed") };
    if (jsIsException(on_inst_fn)) {
        swClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, on_inst_fn);
    if (!JS_IsFunction(ctx, on_inst_fn)) return false;

    let fd: [4]JSValue = [reg, sw, store, storage_key_v];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_sw_state_advance_cb, "swStateAdvance", 0, 1, 4, @ptrCast(&fd[0])) };
    if (jsIsException(cb)) {
        swClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, cb);
    let wargs: [2]JSValue = [jsInt(wid), cb];
    const r = unsafe { JS_Call(ctx, on_inst_fn, g, 2, @ptrCast(&wargs[0])) };
    if (jsIsException(r)) {
        swClearExc(ctx);
        return false;
    }
    JS_FreeValue(ctx, r);
    return true;
}

fn swWaitForHostActivated(ctx: *JSContext, reg: JSValue, sw: JSValue, store: JSValue, storage_key_v: JSValue): bool {
    const wid = swGetGenProp(ctx, sw, "_sw_worker_id");
    if (wid <= 0) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const is_act_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_host_is_activating") };
    if (jsIsException(is_act_fn)) {
        swClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, is_act_fn);
    if (!JS_IsFunction(ctx, is_act_fn)) return false;
    let qargs: [1]JSValue = [jsInt(wid)];
    const is_act_v = unsafe { JS_Call(ctx, is_act_fn, g, 1, @ptrCast(&qargs[0])) };
    if (jsIsException(is_act_v)) {
        swClearExc(ctx);
        return false;
    }
    const is_activating = jsToBool(ctx, is_act_v);
    JS_FreeValue(ctx, is_act_v);
    if (!is_activating) return false;

    const on_act_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_host_on_activated") };
    if (jsIsException(on_act_fn)) {
        swClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, on_act_fn);
    if (!JS_IsFunction(ctx, on_act_fn)) return false;

    let fd: [4]JSValue = [reg, sw, store, storage_key_v];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_sw_state_advance_cb, "swStateAdvance", 0, 3, 4, @ptrCast(&fd[0])) };
    if (jsIsException(cb)) {
        swClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, cb);
    let wargs: [2]JSValue = [jsInt(wid), cb];
    const r = unsafe { JS_Call(ctx, on_act_fn, g, 2, @ptrCast(&wargs[0])) };
    if (jsIsException(r)) {
        swClearExc(ctx);
        return false;
    }
    JS_FreeValue(ctx, r);
    return true;
}

fn swScheduleStateAdvance(ctx: *JSContext, reg: JSValue, sw: JSValue, store: JSValue, storage_key_v: JSValue, step: i32) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let fd: [4]JSValue = [reg, sw, store, storage_key_v];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_sw_state_advance_cb, "swStateAdvance", 0, step, 4, @ptrCast(&fd[0])) };
    if (jsIsException(cb)) {
        swClearExc(ctx);
        return;
    }
    defer JS_FreeValue(ctx, cb);

    const set_to = unsafe { JS_GetPropertyStr(ctx, g, "setTimeout") };
    if (!jsIsException(set_to) && JS_IsFunction(ctx, set_to)) {
        let targs: [2]JSValue = [cb, jsInt(0)];
        const r = unsafe { JS_Call(ctx, set_to, g, 2, @ptrCast(&targs[0])) };
        if (jsIsException(r)) swClearExc(ctx) else JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, set_to);
        return;
    }
    if (jsIsException(set_to)) swClearExc(ctx) else JS_FreeValue(ctx, set_to);

    const qmt = unsafe { JS_GetPropertyStr(ctx, g, "queueMicrotask") };
    if (!jsIsException(qmt) && JS_IsFunction(ctx, qmt)) {
        let qargs: [1]JSValue = [cb];
        const r = unsafe { JS_Call(ctx, qmt, jsUndefined(), 1, @ptrCast(&qargs[0])) };
        if (jsIsException(r)) swClearExc(ctx) else JS_FreeValue(ctx, r);
    }
    if (jsIsException(qmt)) swClearExc(ctx) else JS_FreeValue(ctx, qmt);
}

@c fn qjs_sw_get_onstatechange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (this_val.tag != JS_TAG_OBJECT || jsIsNull(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_onstatechange") };
    if (jsIsUndefined(v) || jsIsException(v)) {
        if (jsIsException(v)) swClearExc(ctx);
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

@c fn qjs_sw_set_onstatechange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT || jsIsNull(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = wmGetArg(argc, argv, 0);
    if (JS_IsFunction(ctx, val)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, "_onstatechange", JS_DupValue(ctx, val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    } else {
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, "_onstatechange", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
    return jsUndefined();
}

@c fn qjs_sw_post_message(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT || jsIsNull(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let ow_pm = unsafe { JS_GetPropertyStr(ctx, this_val, "_ownerWin") };
    if (jsIsException(ow_pm)) {
        swClearExc(ctx);
        ow_pm = jsUndefined();
    }
    defer JS_FreeValue(ctx, ow_pm);
    let pm_detached = false;
    let src_cid_v = jsUndefined();
    if (ow_pm.tag == JS_TAG_OBJECT && !jsIsNull(ow_pm)) {
        pm_detached = swIsOwnerWindowDetached(ctx, ow_pm);
        if (!pm_detached) {
            const cid_prop = unsafe { JS_GetPropertyStr(ctx, ow_pm, "__capsurf_sw_client_id") };
            if (!jsIsException(cid_prop) && cid_prop.tag == JS_TAG_STRING) {
                src_cid_v = cid_prop;
            } else if (jsIsException(cid_prop)) {
                swClearExc(ctx);
            } else {
                JS_FreeValue(ctx, cid_prop);
            }
        }
    }
    if (pm_detached) {
        JS_FreeValue(ctx, src_cid_v);
        return webidlThrowDOMException(ctx, "Failed to execute 'postMessage' on 'ServiceWorker': Cannot postMessage in a detached window.", "InvalidStateError");
    }
    defer JS_FreeValue(ctx, src_cid_v);
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'postMessage' on 'ServiceWorker': 1 argument required, but only 0 present.");
    }
    if (swStrPropEquals(ctx, this_val, "state", "redundant")) {
        return jsUndefined();
    }
    const wid_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_sw_worker_id") };
    let wid: i32 = 0;
    if (!jsIsException(wid_v)) {
        * = JS_ToInt32(ctx, &wid, wid_v);
        JS_FreeValue(ctx, wid_v);
    } else {
        swClearExc(ctx);
    }
    if (wid > 0) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        let has_src_cid = false;
        if (src_cid_v.tag == JS_TAG_STRING) {
            let clen: usize = 0;
            const cptr = JS_ToCStringLen2(ctx, &clen, src_cid_v, 0);
            if (cptr != null) {
                has_src_cid = clen > 0;
                JS_FreeCString(ctx, cptr);
            }
        }
        if (!has_src_cid) {
            JS_FreeValue(ctx, src_cid_v);
            src_cid_v = jsUndefined();
            const target_win = if (ow_pm.tag == JS_TAG_OBJECT && !jsIsNull(ow_pm)) ow_pm else g;
            const init_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_init_focus_tracking") };
            if (!jsIsException(init_fn) && JS_IsFunction(ctx, init_fn)) {
                let init_args: [1]JSValue = [target_win];
                const ir = unsafe { JS_Call(ctx, init_fn, g, 1, @ptrCast(&init_args[0])) };
                if (jsIsException(ir)) {
                    swClearExc(ctx);
                } else if (ir.tag == JS_TAG_STRING) {
                    src_cid_v = ir;
                } else {
                    JS_FreeValue(ctx, ir);
                    const re_v = unsafe { JS_GetPropertyStr(ctx, target_win, "__capsurf_sw_client_id") };
                    if (jsIsException(re_v)) {
                        swClearExc(ctx);
                    } else if (re_v.tag == JS_TAG_STRING) {
                        src_cid_v = re_v;
                    } else {
                        JS_FreeValue(ctx, re_v);
                    }
                }
            }
            if (jsIsException(init_fn)) swClearExc(ctx) else JS_FreeValue(ctx, init_fn);
        }
        const raw_msg = unsafe { argv[0] };
        const xfer_or_opts = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
        let encoded = JS_DupValue(ctx, raw_msg);
        const enc_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_encodeForWorker") };
        if (!jsIsException(enc_fn) && JS_IsFunction(ctx, enc_fn)) {
            let eargs: [3]JSValue = [raw_msg, xfer_or_opts, jsInt(wid)];
            const er = unsafe { JS_Call(ctx, enc_fn, g, 3, @ptrCast(&eargs[0])) };
            if (jsIsException(er)) {
                JS_FreeValue(ctx, enc_fn);
                JS_FreeValue(ctx, encoded);
                return er;
            }
            JS_FreeValue(ctx, encoded);
            encoded = er;
        }
        if (jsIsException(enc_fn)) swClearExc(ctx) else JS_FreeValue(ctx, enc_fn);
        defer JS_FreeValue(ctx, encoded);

        const post_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_worker_post") };
        if (!jsIsException(post_fn) && JS_IsFunction(ctx, post_fn)) {
            if (src_cid_v.tag == JS_TAG_STRING) {
                let pargs: [4]JSValue = [jsInt(wid), encoded, jsBool(false), src_cid_v];
                const pr = unsafe { JS_Call(ctx, post_fn, g, 4, @ptrCast(&pargs[0])) };
                if (jsIsException(pr)) swClearExc(ctx) else JS_FreeValue(ctx, pr);
            } else {
                let pargs: [3]JSValue = [jsInt(wid), encoded, jsBool(false)];
                const pr = unsafe { JS_Call(ctx, post_fn, g, 3, @ptrCast(&pargs[0])) };
                if (jsIsException(pr)) swClearExc(ctx) else JS_FreeValue(ctx, pr);
            }
        }
        if (jsIsException(post_fn)) swClearExc(ctx) else JS_FreeValue(ctx, post_fn);
    }
    return jsUndefined();
}

@c fn qjs_sw_reg_unregister(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (this_val.tag == JS_TAG_OBJECT && !jsIsNull(this_val)) {
        const ow_unreg = unsafe { JS_GetPropertyStr(ctx, this_val, "_ownerWin") };
        let unreg_detached = false;
        if (!jsIsException(ow_unreg) && ow_unreg.tag == JS_TAG_OBJECT && !jsIsNull(ow_unreg)) {
            unreg_detached = swIsOwnerWindowDetached(ctx, ow_unreg);
        }
        if (jsIsException(ow_unreg)) swClearExc(ctx) else JS_FreeValue(ctx, ow_unreg);
        if (unreg_detached) {
            return csRejectTypeError(ctx, "Failed to execute 'unregister' on 'ServiceWorkerRegistration': Cannot unregister in a detached window.");
        }
        const unreg_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_sw_unregistered") };
        if (jsIsException(unreg_v)) {
            swClearExc(ctx);
        } else {
            const already_unreg = jsToBool(ctx, unreg_v);
            JS_FreeValue(ctx, unreg_v);
            if (already_unreg) {
                return csResolveValue(ctx, jsBool(false));
            }
        }
        const wid_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_sw_worker_id") };
        let wid: i32 = 0;
        if (!jsIsException(wid_v)) {
            * = JS_ToInt32(ctx, &wid, wid_v);
            JS_FreeValue(ctx, wid_v);
        } else {
            swClearExc(ctx);
        }
        let keep_alive = false;
        if (wid > 0) {
            const g = JS_GetGlobalObject(ctx);
            const hc_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_has_client") };
            if (JS_IsFunction(ctx, hc_fn)) {
                let hargs: [1]JSValue = [jsInt(wid)];
                const hr = unsafe { JS_Call(ctx, hc_fn, g, 1, @ptrCast(&hargs[0])) };
                if (jsIsException(hr)) {
                    swClearExc(ctx);
                } else {
                    keep_alive = jsToBool(ctx, hr);
                    JS_FreeValue(ctx, hr);
                }
            }
            if (jsIsException(hc_fn)) swClearExc(ctx) else JS_FreeValue(ctx, hc_fn);
            if (!keep_alive) {
                const term_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_worker_terminate") };
                if (JS_IsFunction(ctx, term_fn)) {
                    let targs: [1]JSValue = [jsInt(wid)];
                    const tr = unsafe { JS_Call(ctx, term_fn, g, 1, @ptrCast(&targs[0])) };
                    if (jsIsException(tr)) swClearExc(ctx) else JS_FreeValue(ctx, tr);
                }
                if (jsIsException(term_fn)) swClearExc(ctx) else JS_FreeValue(ctx, term_fn);
            }
            JS_FreeValue(ctx, g);
            unsafe { * = JS_SetPropertyStr(ctx, this_val, "_sw_worker_id", jsInt(0)); }
        }
        // Transition existing worker slots to "redundant" and fire statechange before clearing.
        // Keep active worker and its state intact while controlled clients remain (keep_alive).
        const slots: [3][]const u8 = ["installing", "waiting", "active"];
        let si: usize = 0;
        while (si < slots.len) : (si += 1) {
            if (keep_alive && si == 2) continue;
            const old_sw = unsafe { JS_GetPropertyStr(ctx, this_val, slots[si].ptr) };
            if (!jsIsException(old_sw) && old_sw.tag == JS_TAG_OBJECT && !jsIsNull(old_sw)) {
                unsafe { * = JS_SetPropertyStr(ctx, old_sw, "state", jsNewString(ctx, "redundant")); }
                * = cwDispatchEvent(ctx, old_sw, "statechange", false);
            }
            if (jsIsException(old_sw)) swClearExc(ctx) else JS_FreeValue(ctx, old_sw);
        }
        unsafe {
            * = JS_SetPropertyStr(ctx, this_val, "_sw_unregistered", jsBool(true));
            * = JS_SetPropertyStr(ctx, this_val, "installing", jsNull());
            * = JS_SetPropertyStr(ctx, this_val, "waiting", jsNull());
            if (!keep_alive) {
                * = JS_SetPropertyStr(ctx, this_val, "active", jsNull());
            }
        }
        const cont = unsafe { JS_GetPropertyStr(ctx, this_val, "_sw_container") };
        const sk = unsafe { JS_GetPropertyStr(ctx, this_val, "_sw_storage_key") };
        const rk = unsafe { JS_GetPropertyStr(ctx, this_val, "_sw_reg_key") };
        if (!jsIsException(cont) && cont.tag == JS_TAG_OBJECT && !jsIsNull(cont)) {
            const regs = unsafe { JS_GetPropertyStr(ctx, cont, "_sw_regs") };
            if (!jsIsException(regs) && regs.tag == JS_TAG_OBJECT && !jsIsNull(regs)) {
                if (!jsIsException(rk) && rk.tag == JS_TAG_STRING) {
                    const rk_atom = JS_ValueToAtom(ctx, rk);
                    const cur_rk = JS_GetProperty(ctx, regs, rk_atom);
                    if (!jsIsException(cur_rk) && cur_rk.tag == JS_TAG_OBJECT) {
                        let same_reg = (cur_rk.u.uint64 == this_val.u.uint64);
                        if (!same_reg) {
                            const cur_key = unsafe { JS_GetPropertyStr(ctx, cur_rk, "_sw_reg_key") };
                            same_reg = swSameStringVal(ctx, cur_key, rk);
                            if (jsIsException(cur_key)) swClearExc(ctx) else JS_FreeValue(ctx, cur_key);
                        }
                        if (same_reg) {
                            * = unsafe { JS_SetPropertyStr(ctx, cur_rk, "_sw_unregistered", jsBool(true)) };
                            * = JS_DeleteProperty(ctx, regs, rk_atom, 0);
                        }
                    }
                    if (jsIsException(cur_rk)) swClearExc(ctx) else JS_FreeValue(ctx, cur_rk);
                    JS_FreeAtom(ctx, rk_atom);
                }
                if (!jsIsException(sk) && sk.tag == JS_TAG_STRING) {
                    const atom = JS_ValueToAtom(ctx, sk);
                    const cur = JS_GetProperty(ctx, regs, atom);
                    if (!jsIsException(cur) && cur.tag == JS_TAG_OBJECT) {
                        let same_reg = (cur.u.uint64 == this_val.u.uint64);
                        if (!same_reg && !jsIsException(rk) && rk.tag == JS_TAG_STRING) {
                            const cur_key = unsafe { JS_GetPropertyStr(ctx, cur, "_sw_reg_key") };
                            same_reg = swSameStringVal(ctx, cur_key, rk);
                            if (jsIsException(cur_key)) swClearExc(ctx) else JS_FreeValue(ctx, cur_key);
                        }
                        if (same_reg) {
                            * = unsafe { JS_SetPropertyStr(ctx, cur, "_sw_unregistered", jsBool(true)) };
                            * = JS_DeleteProperty(ctx, regs, atom, 0);
                        }
                    }
                    if (jsIsException(cur)) swClearExc(ctx) else JS_FreeValue(ctx, cur);
                    JS_FreeAtom(ctx, atom);
                }
            }
            if (jsIsException(regs)) swClearExc(ctx) else JS_FreeValue(ctx, regs);
        }
        if (jsIsException(cont)) swClearExc(ctx) else JS_FreeValue(ctx, cont);
        if (jsIsException(sk)) swClearExc(ctx) else JS_FreeValue(ctx, sk);
        if (jsIsException(rk)) swClearExc(ctx) else JS_FreeValue(ctx, rk);
    }
    return csResolveValue(ctx, jsBool(true));
}

@c fn qjs_sw_reg_update(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (this_val.tag != JS_TAG_OBJECT || jsIsNull(this_val)) {
        return csRejectTypeError(ctx, "Failed to execute 'update' on 'ServiceWorkerRegistration': Illegal invocation.");
    }
    const ow = unsafe { JS_GetPropertyStr(ctx, this_val, "_ownerWin") };
    defer if (!jsIsException(ow)) JS_FreeValue(ctx, ow);
    let detached = false;
    if (!jsIsException(ow) && ow.tag == JS_TAG_OBJECT && !jsIsNull(ow)) {
        detached = swIsOwnerWindowDetached(ctx, ow);
    } else if (jsIsException(ow)) {
        swClearExc(ctx);
    }
    if (detached) {
        return csRejectTypeError(ctx, "Failed to execute 'update' on 'ServiceWorkerRegistration': Cannot update in a detached window.");
    }
    const unreg_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_sw_unregistered") };
    let unreg = false;
    if (!jsIsException(unreg_v)) {
        unreg = jsToBool(ctx, unreg_v);
        JS_FreeValue(ctx, unreg_v);
    } else {
        swClearExc(ctx);
    }
    if (unreg) {
        return csRejectTypeError(ctx, "Failed to execute 'update' on 'ServiceWorkerRegistration': The registration has been unregistered.");
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    let abs_url_v = jsUndefined();
    let si: usize = 0;
    while (si < 3) : (si += 1) {
        const wobj = if (si == 0) unsafe { JS_GetPropertyStr(ctx, this_val, "active") } else if (si == 1) unsafe { JS_GetPropertyStr(ctx, this_val, "waiting") } else unsafe { JS_GetPropertyStr(ctx, this_val, "installing") };
        if (!jsIsException(wobj) && wobj.tag == JS_TAG_OBJECT && !jsIsNull(wobj)) {
            const su = unsafe { JS_GetPropertyStr(ctx, wobj, "scriptURL") };
            if (!jsIsException(su) && su.tag == JS_TAG_STRING) {
                abs_url_v = su;
                JS_FreeValue(ctx, wobj);
                break;
            }
            if (jsIsException(su)) swClearExc(ctx) else JS_FreeValue(ctx, su);
        }
        if (jsIsException(wobj)) swClearExc(ctx) else JS_FreeValue(ctx, wobj);
    }
    if (abs_url_v.tag != JS_TAG_STRING) {
        if (!jsIsUndefined(abs_url_v)) JS_FreeValue(ctx, abs_url_v);
        return csResolveValue(ctx, this_val);
    }
    defer JS_FreeValue(ctx, abs_url_v);

    const scope_v = unsafe { JS_GetPropertyStr(ctx, this_val, "scope") };
    if (jsIsException(scope_v)) {
        swClearExc(ctx);
        return csResolveValue(ctx, this_val);
    }
    defer JS_FreeValue(ctx, scope_v);

    const storage_key_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_sw_storage_key") };
    defer if (!jsIsException(storage_key_v)) JS_FreeValue(ctx, storage_key_v);
    let key_buf: [512]u8 = [0; 512];
    let storage_key_s: []const u8 = "";
    if (!jsIsException(storage_key_v) && storage_key_v.tag == JS_TAG_STRING) {
        let sk_len: usize = 0;
        const sk_ptr = wmToStringSlice(ctx, storage_key_v, &sk_len);
        if (sk_ptr != null) {
            const sk_slice = unsafe { sk_ptr.?[0..sk_len] };
            const copy_len = @min(sk_slice.len, key_buf.len);
            @memcpy(key_buf[0..copy_len], sk_slice[0..copy_len]);
            storage_key_s = key_buf[0..copy_len];
            JS_FreeCString(ctx, sk_ptr);
        }
    } else if (jsIsException(storage_key_v)) {
        swClearExc(ctx);
    }
    let creator_origin_s: []const u8 = storage_key_s;
    if (std.mem.startsWith(u8, storage_key_s, "opaque:")) {
        creator_origin_s = "null";
    } else if (pipe_idx := std.mem.indexOfScalar(u8, storage_key_s, '|')) {
        creator_origin_s = storage_key_s[0..pipe_idx];
    }
    const creator_orig_v = jsNewString(ctx, creator_origin_s);
    defer JS_FreeValue(ctx, creator_orig_v);
    const eff_sk_v = if (!jsIsException(storage_key_v) && storage_key_v.tag == JS_TAG_STRING) JS_DupValue(ctx, storage_key_v) else jsNewString(ctx, "");
    defer JS_FreeValue(ctx, eff_sk_v);

    const store = unsafe { JS_GetPropertyStr(ctx, this_val, "_sw_container") };
    defer if (!jsIsException(store)) JS_FreeValue(ctx, store);
    const eff_store = if (!jsIsException(store) && store.tag == JS_TAG_OBJECT && !jsIsNull(store)) JS_DupValue(ctx, store) else jsNull();
    if (jsIsException(store)) swClearExc(ctx);
    defer JS_FreeValue(ctx, eff_store);

    let spawned_wid: i32 = 0;
    const src_v = swLoadScriptSource(ctx, g, abs_url_v, creator_orig_v);
    defer JS_FreeValue(ctx, src_v);
    if (src_v.tag == JS_TAG_STRING) {
        const spawn_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_worker_spawn") };
        defer JS_FreeValue(ctx, spawn_fn);
        if (JS_IsFunction(ctx, spawn_fn)) {
            const wid = g_sw_next_wid;
            g_sw_next_wid += 1;
            let ua_v = jsNewString(ctx, "");
            const nav = unsafe { JS_GetPropertyStr(ctx, g, "navigator") };
            if (!jsIsException(nav) && nav.tag == JS_TAG_OBJECT && !jsIsNull(nav)) {
                const nua = unsafe { JS_GetPropertyStr(ctx, nav, "userAgent") };
                if (!jsIsException(nua) && nua.tag == JS_TAG_STRING) {
                    JS_FreeValue(ctx, ua_v);
                    ua_v = nua;
                } else {
                    if (jsIsException(nua)) swClearExc(ctx) else JS_FreeValue(ctx, nua);
                }
            }
            if (jsIsException(nav)) swClearExc(ctx) else JS_FreeValue(ctx, nav);
            defer JS_FreeValue(ctx, ua_v);

            const now_ms: f64 = @floatFromInt(getHostMilliTimestamp());
            const empty_name = jsNewString(ctx, "");
            defer JS_FreeValue(ctx, empty_name);
            let sargs: [11]JSValue = [
                jsInt(wid),
                abs_url_v,
                empty_name,
                src_v,
                ua_v,
                creator_orig_v,
                jsFloat(now_ms),
                eff_sk_v,
                jsInt(0),
                jsInt(1),
                scope_v,
            ];
            const st_v = unsafe { JS_Call(ctx, spawn_fn, g, 11, @ptrCast(&sargs[0])) };
            if (jsIsException(st_v)) {
                swClearExc(ctx);
            } else {
                defer JS_FreeValue(ctx, st_v);
                if (st_v.tag == JS_TAG_STRING) {
                    let st_len: usize = 0;
                    const st_ptr = JS_ToCStringLen2(ctx, &st_len, st_v, 0);
                    if (st_ptr != null) {
                        const st_s = unsafe { st_ptr.?[0..st_len] };
                        if (std.mem.eql(u8, st_s, "OK")) {
                            spawned_wid = wid;
                        }
                        JS_FreeCString(ctx, st_ptr);
                    }
                }
            }
        }
    }

    const sw = JS_NewObjectClass(ctx, g_sw_class_id);
    if (jsIsException(sw)) {
        swClearExc(ctx);
        return csResolveValue(ctx, this_val);
    }
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, g, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r2 = unsafe { JS_Call(ctx, et_ctor, sw, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(r2)) swClearExc(ctx) else JS_FreeValue(ctx, r2);
    }
    JS_FreeValue(ctx, et_ctor);

    unsafe {
        * = JS_SetPropertyStr(ctx, sw, "scriptURL", JS_DupValue(ctx, abs_url_v));
        * = JS_SetPropertyStr(ctx, sw, "state", jsNewString(ctx, "installing"));
        * = JS_SetPropertyStr(ctx, sw, "_sw_worker_id", jsInt(spawned_wid));
        * = JS_SetPropertyStr(ctx, this_val, "installing", JS_DupValue(ctx, sw));
        if (spawned_wid != 0) {
            * = JS_SetPropertyStr(ctx, this_val, "_sw_worker_id", jsInt(spawned_wid));
        }
        if (!jsIsException(ow) && ow.tag == JS_TAG_OBJECT && !jsIsNull(ow)) {
            const reg_doc_gen = swGetGenProp(ctx, ow, "_swDocLoadGen");
            * = JS_SetPropertyStr(ctx, sw, "_ownerWin", JS_DupValue(ctx, ow));
            * = JS_SetPropertyStr(ctx, sw, "_sw_doc_gen", jsInt(reg_doc_gen));
        }
    }

    swNotifyWorkerUpdateFoundOnce(ctx, this_val, sw);
    swScheduleStateAdvance(ctx, this_val, sw, eff_store, eff_sk_v, 0);
    JS_FreeValue(ctx, sw);
    return csResolveValue(ctx, this_val);
}

fn swGetOrCreateRealmWorker(ctx: *JSContext, g: JSValue, owner_win: JSValue, doc_gen: i32, base_sw: JSValue): JSValue {
    if (base_sw.tag != JS_TAG_OBJECT || jsIsNull(base_sw)) return jsNull();
    if (owner_win.tag != JS_TAG_OBJECT || jsIsNull(owner_win)) return JS_DupValue(ctx, base_sw);
    const base_owner = unsafe { JS_GetPropertyStr(ctx, base_sw, "_ownerWin") };
    if (jsIsException(base_owner)) {
        swClearExc(ctx);
    } else {
        const same_owner = base_owner.tag == JS_TAG_OBJECT && !jsIsNull(base_owner) && wmSameObj(owner_win, base_owner);
        JS_FreeValue(ctx, base_owner);
        const base_gen = swGetGenProp(ctx, base_sw, "_sw_doc_gen");
        if (same_owner && base_gen == doc_gen) {
            return JS_DupValue(ctx, base_sw);
        }
    }
    const wid = swGetGenProp(ctx, base_sw, "_sw_worker_id");
    let key_buf: [512]u8 = [0; 512];
    let key_slice: []const u8 = "";
    if (wid >= 0) {
        key_slice = std.fmt.bufPrint(key_buf[0..], "{d}|{d}", .{ doc_gen, wid }) catch "0|0";
    } else {
        const su_v = unsafe { JS_GetPropertyStr(ctx, base_sw, "scriptURL") };
        if (!jsIsException(su_v) && su_v.tag == JS_TAG_STRING) {
            let su_len: usize = 0;
            const su_ptr = wmToStringSlice(ctx, su_v, &su_len);
            if (su_ptr != null) {
                const su_s = unsafe { su_ptr.?[0..su_len] };
                key_slice = std.fmt.bufPrint(key_buf[0..], "{d}|{s}", .{ doc_gen, su_s }) catch "0|";
                JS_FreeCString(ctx, su_ptr);
            }
        }
        if (jsIsException(su_v)) swClearExc(ctx) else JS_FreeValue(ctx, su_v);
    }
    const cache = swEnsureSubMap(ctx, owner_win, "_sw_worker_cache");
    defer JS_FreeValue(ctx, cache);
    const key_v = jsNewString(ctx, key_slice);
    const key_atom = JS_ValueToAtom(ctx, key_v);
    JS_FreeValue(ctx, key_v);
    defer JS_FreeAtom(ctx, key_atom);
    const cached = JS_GetProperty(ctx, cache, key_atom);
    if (!jsIsException(cached) && cached.tag == JS_TAG_OBJECT && !jsIsNull(cached)) {
        const cur_state = unsafe { JS_GetPropertyStr(ctx, base_sw, "state") };
        if (!jsIsException(cur_state) && cur_state.tag == JS_TAG_STRING) {
            unsafe { * = JS_SetPropertyStr(ctx, cached, "state", cur_state); }
        } else if (jsIsException(cur_state)) {
            swClearExc(ctx);
        } else {
            JS_FreeValue(ctx, cur_state);
        }
        return cached;
    }
    if (jsIsException(cached)) swClearExc(ctx) else JS_FreeValue(ctx, cached);

    const sw_clone = JS_NewObjectClass(ctx, g_sw_class_id);
    if (jsIsException(sw_clone)) return sw_clone;
    const realm_ctor = unsafe { JS_GetPropertyStr(ctx, owner_win, "ServiceWorker") };
    if (!jsIsException(realm_ctor) && realm_ctor.tag == JS_TAG_OBJECT && !jsIsNull(realm_ctor)) {
        const realm_proto = unsafe { JS_GetPropertyStr(ctx, realm_ctor, "prototype") };
        if (!jsIsException(realm_proto) && realm_proto.tag == JS_TAG_OBJECT && !jsIsNull(realm_proto)) {
            * = JS_SetPrototype(ctx, sw_clone, realm_proto);
        }
        if (jsIsException(realm_proto)) swClearExc(ctx) else JS_FreeValue(ctx, realm_proto);
    }
    if (jsIsException(realm_ctor)) swClearExc(ctx) else JS_FreeValue(ctx, realm_ctor);
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, g, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, et_ctor, sw_clone, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(r)) swClearExc(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, et_ctor);

    const su_v2 = unsafe { JS_GetPropertyStr(ctx, base_sw, "scriptURL") };
    const st_v2 = unsafe { JS_GetPropertyStr(ctx, base_sw, "state") };
    unsafe {
        if (!jsIsException(su_v2)) {
            * = JS_SetPropertyStr(ctx, sw_clone, "scriptURL", su_v2);
        } else {
            swClearExc(ctx);
        }
        if (!jsIsException(st_v2)) {
            * = JS_SetPropertyStr(ctx, sw_clone, "state", st_v2);
        } else {
            swClearExc(ctx);
        }
        * = JS_SetPropertyStr(ctx, sw_clone, "_sw_worker_id", jsInt(wid));
        * = JS_SetPropertyStr(ctx, sw_clone, "_ownerWin", JS_DupValue(ctx, owner_win));
        * = JS_SetPropertyStr(ctx, sw_clone, "_sw_doc_gen", jsInt(doc_gen));
        * = JS_SetProperty(ctx, cache, key_atom, JS_DupValue(ctx, sw_clone));
    }
    return sw_clone;
}

fn swSyncRealmRegWorkers(ctx: *JSContext, g: JSValue, owner_win: JSValue, doc_gen: i32, base_reg: JSValue, target_reg: JSValue) {
    const slots = [ "installing", "waiting", "active" ];
    let i: usize = 0;
    while (i < 3) : (i += 1) {
        const slot = slots[i];
        const w = unsafe { JS_GetPropertyStr(ctx, base_reg, slot.ptr) };
        if (!jsIsException(w) && w.tag == JS_TAG_OBJECT && !jsIsNull(w)) {
            const wrapped = swGetOrCreateRealmWorker(ctx, g, owner_win, doc_gen, w);
            unsafe { * = JS_SetPropertyStr(ctx, target_reg, slot.ptr, wrapped); }
        } else {
            unsafe { * = JS_SetPropertyStr(ctx, target_reg, slot.ptr, jsNull()); }
        }
        if (jsIsException(w)) swClearExc(ctx) else JS_FreeValue(ctx, w);
    }
}

fn swGetOrCreateRealmReg(ctx: *JSContext, g: JSValue, owner_win: JSValue, doc_gen: i32, base_reg: JSValue): JSValue {
    if (base_reg.tag != JS_TAG_OBJECT || jsIsNull(base_reg)) return jsUndefined();
    if (owner_win.tag != JS_TAG_OBJECT || jsIsNull(owner_win)) return JS_DupValue(ctx, base_reg);
    const base_owner = unsafe { JS_GetPropertyStr(ctx, base_reg, "_ownerWin") };
    if (jsIsException(base_owner)) {
        swClearExc(ctx);
    } else {
        const same_owner = base_owner.tag == JS_TAG_OBJECT && !jsIsNull(base_owner) && wmSameObj(owner_win, base_owner);
        JS_FreeValue(ctx, base_owner);
        const base_gen = swGetGenProp(ctx, base_reg, "_sw_doc_gen");
        if (same_owner && base_gen == doc_gen) {
            return JS_DupValue(ctx, base_reg);
        }
    }
    let key_buf: [640]u8 = [0; 640];
    let key_slice: []const u8 = "";
    const rk_v = unsafe { JS_GetPropertyStr(ctx, base_reg, "_sw_reg_key") };
    if (!jsIsException(rk_v) && rk_v.tag == JS_TAG_STRING) {
        let rk_len: usize = 0;
        const rk_ptr = wmToStringSlice(ctx, rk_v, &rk_len);
        if (rk_ptr != null) {
            const rk_s = unsafe { rk_ptr.?[0..rk_len] };
            key_slice = std.fmt.bufPrint(key_buf[0..], "{d}|{s}", .{ doc_gen, rk_s }) catch "0|";
            JS_FreeCString(ctx, rk_ptr);
        }
    }
    if (jsIsException(rk_v)) swClearExc(ctx) else JS_FreeValue(ctx, rk_v);
    const cache = swEnsureSubMap(ctx, owner_win, "_sw_reg_cache");
    defer JS_FreeValue(ctx, cache);
    const key_v = jsNewString(ctx, key_slice);
    const key_atom = JS_ValueToAtom(ctx, key_v);
    JS_FreeValue(ctx, key_v);
    defer JS_FreeAtom(ctx, key_atom);
    const cached = JS_GetProperty(ctx, cache, key_atom);
    if (!jsIsException(cached) && cached.tag == JS_TAG_OBJECT && !jsIsNull(cached)) {
        swSyncRealmRegWorkers(ctx, g, owner_win, doc_gen, base_reg, cached);
        return cached;
    }
    if (jsIsException(cached)) swClearExc(ctx) else JS_FreeValue(ctx, cached);

    const reg_clone = JS_NewObjectClass(ctx, g_sw_reg_class_id);
    if (jsIsException(reg_clone)) return reg_clone;
    const realm_ctor = unsafe { JS_GetPropertyStr(ctx, owner_win, "ServiceWorkerRegistration") };
    if (!jsIsException(realm_ctor) && realm_ctor.tag == JS_TAG_OBJECT && !jsIsNull(realm_ctor)) {
        const realm_proto = unsafe { JS_GetPropertyStr(ctx, realm_ctor, "prototype") };
        if (!jsIsException(realm_proto) && realm_proto.tag == JS_TAG_OBJECT && !jsIsNull(realm_proto)) {
            * = JS_SetPrototype(ctx, reg_clone, realm_proto);
        }
        if (jsIsException(realm_proto)) swClearExc(ctx) else JS_FreeValue(ctx, realm_proto);
    }
    if (jsIsException(realm_ctor)) swClearExc(ctx) else JS_FreeValue(ctx, realm_ctor);
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, g, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, et_ctor, reg_clone, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(r)) swClearExc(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, et_ctor);

    const props = [ "scope", "updateViaCache", "_sw_type", "_sw_worker_id", "_sw_unregistered", "_sw_storage_key", "_sw_reg_key", "_sw_container" ];
    let pi: usize = 0;
    while (pi < props.len) : (pi += 1) {
        const pname = props[pi];
        const pv = unsafe { JS_GetPropertyStr(ctx, base_reg, pname.ptr) };
        if (!jsIsException(pv) && !jsIsUndefined(pv)) {
            unsafe { * = JS_SetPropertyStr(ctx, reg_clone, pname.ptr, pv); }
        } else if (jsIsException(pv)) {
            swClearExc(ctx);
        } else {
            JS_FreeValue(ctx, pv);
        }
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, reg_clone, "_ownerWin", JS_DupValue(ctx, owner_win));
        * = JS_SetPropertyStr(ctx, reg_clone, "_sw_doc_gen", jsInt(doc_gen));
        * = JS_SetProperty(ctx, cache, key_atom, JS_DupValue(ctx, reg_clone));
    }
    swSyncRealmRegWorkers(ctx, g, owner_win, doc_gen, base_reg, reg_clone);
    return reg_clone;
}

@c fn qjs_sw_container_get_registration(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag == JS_TAG_OBJECT && !jsIsNull(this_val)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const owner_win = swGetOwnerWindow(ctx, this_val, g);
        defer JS_FreeValue(ctx, owner_win);
        const store = swGetBackingContainer(ctx, this_val);
        defer JS_FreeValue(ctx, store);
        let key_buf: [512]u8 = [0; 512];
        const storage_key = computeWindowStorageKey(ctx, owner_win, key_buf[0..]);
        let creator_origin_s: []const u8 = storage_key;
        if (std.mem.startsWith(u8, storage_key, "opaque:")) {
            creator_origin_s = "null";
        } else if (pipe_idx := std.mem.indexOfScalar(u8, storage_key, '|')) {
            creator_origin_s = storage_key[0..pipe_idx];
        }
        const base_href = swGetActiveBaseHref(ctx, this_val, g);
        defer JS_FreeValue(ctx, base_href);
        let match_url_v = jsUndefined();
        if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] }) && !jsIsNull(unsafe { argv[0] })) {
            match_url_v = swResolveUrlAbs(ctx, g, unsafe { argv[0] }, base_href);
            if (jsIsUndefined(match_url_v) || jsIsNull(match_url_v)) {
                JS_FreeValue(ctx, match_url_v);
                match_url_v = JS_DupValue(ctx, unsafe { argv[0] });
            }
        } else {
            match_url_v = JS_DupValue(ctx, base_href);
        }
        defer JS_FreeValue(ctx, match_url_v);

        let orig_chk_len: usize = 0;
        const orig_chk_ptr = wmToStringSlice(ctx, match_url_v, &orig_chk_len);
        if (orig_chk_ptr != null) {
            const orig_chk_s = unsafe { orig_chk_ptr.?[0..orig_chk_len] };
            const same_orig = swUrlHasMatchingOrigin(orig_chk_s, creator_origin_s);
            JS_FreeCString(ctx, orig_chk_ptr);
            if (!same_orig) {
                * = webidlThrowDOMException(ctx, "Failed to execute 'getRegistration' on 'ServiceWorkerContainer': The origin of the provided documentURL does not match the current origin.", "SecurityError");
                return swRejectCurrentException(ctx);
            }
        }

        const regs = unsafe { JS_GetPropertyStr(ctx, store, "_sw_regs") };
        if (!jsIsException(regs) && regs.tag == JS_TAG_OBJECT && !jsIsNull(regs)) {
            defer JS_FreeValue(ctx, regs);

            // 1. Exact scope-keyed lookup
            const exact_key_v = swBuildRegKey(ctx, storage_key, match_url_v);
            const exact_atom = JS_ValueToAtom(ctx, exact_key_v);
            const exact_reg = JS_GetProperty(ctx, regs, exact_atom);
            JS_FreeAtom(ctx, exact_atom);
            JS_FreeValue(ctx, exact_key_v);
            if (!jsIsException(exact_reg) && exact_reg.tag == JS_TAG_OBJECT && !jsIsNull(exact_reg)) {
                const doc_gen = swGetGenProp(ctx, owner_win, "_swDocLoadGen");
                const realm_reg = swGetOrCreateRealmReg(ctx, g, owner_win, doc_gen, exact_reg);
                JS_FreeValue(ctx, exact_reg);
                const p = csResolveValue(ctx, realm_reg);
                JS_FreeValue(ctx, realm_reg);
                return p;
            }
            if (jsIsException(exact_reg)) swClearExc(ctx) else JS_FreeValue(ctx, exact_reg);

            // 2. Longest scope prefix match among entries for this storage_key
            let m_len: usize = 0;
            const m_ptr = wmToStringSlice(ctx, match_url_v, &m_len);
            if (m_ptr != null) {
                const m_s = unsafe { m_ptr.?[0..m_len] };
                defer JS_FreeCString(ctx, m_ptr);
                const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
                defer JS_FreeValue(ctx, obj_ctor);
                if (!jsIsException(obj_ctor) && obj_ctor.tag == JS_TAG_OBJECT && !jsIsNull(obj_ctor)) {
                    const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
                    defer JS_FreeValue(ctx, keys_fn);
                    if (!jsIsException(keys_fn) && JS_IsFunction(ctx, keys_fn)) {
                        let kargs: [1]JSValue = [regs];
                        const keys_arr = unsafe { JS_Call(ctx, keys_fn, obj_ctor, 1, @ptrCast(&kargs[0])) };
                        if (!jsIsException(keys_arr) && keys_arr.tag == JS_TAG_OBJECT && !jsIsNull(keys_arr)) {
                            defer JS_FreeValue(ctx, keys_arr);
                            const len_v = unsafe { JS_GetPropertyStr(ctx, keys_arr, "length") };
                            let arr_len: i32 = 0;
                            if (!jsIsException(len_v)) {
                                * = JS_ToInt32(ctx, &arr_len, len_v);
                                JS_FreeValue(ctx, len_v);
                            } else {
                                swClearExc(ctx);
                            }
                            let best_reg = jsUndefined();
                            let best_len: usize = 0;
                            let idx: u32 = 0;
                            while (@as(i32, @intCast(idx)) < arr_len) : (idx += 1) {
                                const k_v = JS_GetPropertyUint32(ctx, keys_arr, idx);
                                if (jsIsException(k_v)) {
                                    swClearExc(ctx);
                                    continue;
                                }
                                let k_len: usize = 0;
                                const k_ptr = wmToStringSlice(ctx, k_v, &k_len);
                                if (k_ptr != null) {
                                    const k_s = unsafe { k_ptr.?[0..k_len] };
                                    const matches_sk = std.mem.eql(u8, k_s, storage_key) ||
                                        (k_s.len > storage_key.len && std.mem.startsWith(u8, k_s, storage_key) && k_s[storage_key.len] == '|');
                                    JS_FreeCString(ctx, k_ptr);
                                    if (matches_sk) {
                                        const atom = JS_ValueToAtom(ctx, k_v);
                                        const cand = JS_GetProperty(ctx, regs, atom);
                                        JS_FreeAtom(ctx, atom);
                                        if (!jsIsException(cand) && cand.tag == JS_TAG_OBJECT && !jsIsNull(cand)) {
                                            const sc_v = unsafe { JS_GetPropertyStr(ctx, cand, "scope") };
                                            if (!jsIsException(sc_v) && sc_v.tag == JS_TAG_STRING) {
                                                let sc_len: usize = 0;
                                                const sc_ptr = wmToStringSlice(ctx, sc_v, &sc_len);
                                                if (sc_ptr != null) {
                                                    const sc_s = unsafe { sc_ptr.?[0..sc_len] };
                                                    if ((m_s.len == 0 || std.mem.startsWith(u8, m_s, sc_s)) && sc_s.len >= best_len) {
                                                        JS_FreeValue(ctx, best_reg);
                                                        best_reg = JS_DupValue(ctx, cand);
                                                        best_len = sc_s.len;
                                                    }
                                                    JS_FreeCString(ctx, sc_ptr);
                                                }
                                            }
                                            if (jsIsException(sc_v)) swClearExc(ctx) else JS_FreeValue(ctx, sc_v);
                                        }
                                        if (jsIsException(cand)) swClearExc(ctx) else JS_FreeValue(ctx, cand);
                                    }
                                }
                                JS_FreeValue(ctx, k_v);
                            }
                            if (!jsIsUndefined(best_reg)) {
                                const doc_gen = swGetGenProp(ctx, owner_win, "_swDocLoadGen");
                                const realm_reg = swGetOrCreateRealmReg(ctx, g, owner_win, doc_gen, best_reg);
                                JS_FreeValue(ctx, best_reg);
                                const p = csResolveValue(ctx, realm_reg);
                                JS_FreeValue(ctx, realm_reg);
                                return p;
                            }
                        } else if (jsIsException(keys_arr)) {
                            swClearExc(ctx);
                        } else {
                            JS_FreeValue(ctx, keys_arr);
                        }
                    } else if (jsIsException(keys_fn)) {
                        swClearExc(ctx);
                    }
                } else if (jsIsException(obj_ctor)) {
                    swClearExc(ctx);
                }
            }
        } else {
            if (jsIsException(regs)) swClearExc(ctx) else JS_FreeValue(ctx, regs);
        }
    }
    return csResolveValue(ctx, jsUndefined());
}

@c fn qjs_sw_container_get_registrations(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const out_arr = JS_NewArray(ctx);
    if (this_val.tag == JS_TAG_OBJECT && !jsIsNull(this_val)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const owner_win = swGetOwnerWindow(ctx, this_val, g);
        defer JS_FreeValue(ctx, owner_win);
        const store = swGetBackingContainer(ctx, this_val);
        defer JS_FreeValue(ctx, store);
        let key_buf: [512]u8 = [0; 512];
        const storage_key = computeWindowStorageKey(ctx, owner_win, key_buf[0..]);
        const doc_gen = swGetGenProp(ctx, owner_win, "_swDocLoadGen");
        const regs = unsafe { JS_GetPropertyStr(ctx, store, "_sw_regs") };
        if (!jsIsException(regs) && regs.tag == JS_TAG_OBJECT && !jsIsNull(regs)) {
            defer JS_FreeValue(ctx, regs);
            const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
            defer JS_FreeValue(ctx, obj_ctor);
            if (!jsIsException(obj_ctor) && obj_ctor.tag == JS_TAG_OBJECT && !jsIsNull(obj_ctor)) {
                const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
                defer JS_FreeValue(ctx, keys_fn);
                if (!jsIsException(keys_fn) && JS_IsFunction(ctx, keys_fn)) {
                    let kargs: [1]JSValue = [regs];
                    const keys_arr = unsafe { JS_Call(ctx, keys_fn, obj_ctor, 1, @ptrCast(&kargs[0])) };
                    if (!jsIsException(keys_arr) && keys_arr.tag == JS_TAG_OBJECT && !jsIsNull(keys_arr)) {
                        defer JS_FreeValue(ctx, keys_arr);
                        const len_v = unsafe { JS_GetPropertyStr(ctx, keys_arr, "length") };
                        let arr_len: i32 = 0;
                        if (!jsIsException(len_v)) {
                            * = JS_ToInt32(ctx, &arr_len, len_v);
                            JS_FreeValue(ctx, len_v);
                        } else {
                            swClearExc(ctx);
                        }
                        let out_idx: u32 = 0;
                        let idx: u32 = 0;
                        while (@as(i32, @intCast(idx)) < arr_len) : (idx += 1) {
                            const k_v = JS_GetPropertyUint32(ctx, keys_arr, idx);
                            if (jsIsException(k_v)) {
                                swClearExc(ctx);
                                continue;
                            }
                            let k_len: usize = 0;
                            const k_ptr = wmToStringSlice(ctx, k_v, &k_len);
                            if (k_ptr != null) {
                                const k_s = unsafe { k_ptr.?[0..k_len] };
                                const matches_sk = k_s.len > storage_key.len &&
                                    std.mem.startsWith(u8, k_s, storage_key) &&
                                    k_s[storage_key.len] == '|';
                                JS_FreeCString(ctx, k_ptr);
                                if (matches_sk) {
                                    const atom = JS_ValueToAtom(ctx, k_v);
                                    const cand = JS_GetProperty(ctx, regs, atom);
                                    JS_FreeAtom(ctx, atom);
                                    if (!jsIsException(cand) && cand.tag == JS_TAG_OBJECT && !jsIsNull(cand)) {
                                        const unreg_v = unsafe { JS_GetPropertyStr(ctx, cand, "_sw_unregistered") };
                                        const is_unreg = !jsIsException(unreg_v) && jsToBool(ctx, unreg_v);
                                        if (jsIsException(unreg_v)) swClearExc(ctx) else JS_FreeValue(ctx, unreg_v);
                                        if (!is_unreg) {
                                            const realm_reg = swGetOrCreateRealmReg(ctx, g, owner_win, doc_gen, cand);
                                            * = JS_SetPropertyUint32(ctx, out_arr, out_idx, realm_reg);
                                            out_idx += 1;
                                        }
                                    }
                                    if (jsIsException(cand)) swClearExc(ctx) else JS_FreeValue(ctx, cand);
                                }
                            }
                            JS_FreeValue(ctx, k_v);
                        }
                    } else if (jsIsException(keys_arr)) {
                        swClearExc(ctx);
                    } else {
                        JS_FreeValue(ctx, keys_arr);
                    }
                } else if (jsIsException(keys_fn)) {
                    swClearExc(ctx);
                }
            } else if (jsIsException(obj_ctor)) {
                swClearExc(ctx);
            }
        } else {
            if (jsIsException(regs)) swClearExc(ctx) else JS_FreeValue(ctx, regs);
        }
    }
    const p = csResolveValue(ctx, out_arr);
    JS_FreeValue(ctx, out_arr);
    return p;
}

@c fn qjs_sw_container_get_ready(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (this_val.tag != JS_TAG_OBJECT || jsIsNull(this_val)) {
        return csResolveValue(ctx, jsUndefined());
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const owner_win = swGetOwnerWindow(ctx, this_val, g);
    defer JS_FreeValue(ctx, owner_win);
    const store = swGetBackingContainer(ctx, this_val);
    defer JS_FreeValue(ctx, store);
    let key_buf: [512]u8 = [0; 512];
    const storage_key = computeWindowStorageKey(ctx, owner_win, key_buf[0..]);
    const key_v = jsNewString(ctx, storage_key);
    defer JS_FreeValue(ctx, key_v);
    const atom = JS_ValueToAtom(ctx, key_v);
    defer JS_FreeAtom(ctx, atom);

    const regs = unsafe { JS_GetPropertyStr(ctx, store, "_sw_regs") };
    if (!jsIsException(regs) && regs.tag == JS_TAG_OBJECT && !jsIsNull(regs)) {
        const reg = JS_GetProperty(ctx, regs, atom);
        JS_FreeValue(ctx, regs);
        if (!jsIsException(reg) && reg.tag == JS_TAG_OBJECT && !jsIsNull(reg)) {
            const act = unsafe { JS_GetPropertyStr(ctx, reg, "active") };
            const is_activated = !jsIsException(act) && act.tag == JS_TAG_OBJECT && !jsIsNull(act) && swStrPropEquals(ctx, act, "state", "activated");
            if (jsIsException(act)) swClearExc(ctx) else JS_FreeValue(ctx, act);
            if (is_activated) {
                const p = csResolveValue(ctx, reg);
                JS_FreeValue(ctx, reg);
                return p;
            }
        }
        if (jsIsException(reg)) swClearExc(ctx) else JS_FreeValue(ctx, reg);
    } else {
        if (jsIsException(regs)) swClearExc(ctx) else JS_FreeValue(ctx, regs);
    }

    const ready_proms = swEnsureSubMap(ctx, store, "_sw_ready_promises");
    defer JS_FreeValue(ctx, ready_proms);
    const existing_p = JS_GetProperty(ctx, ready_proms, atom);
    if (!jsIsException(existing_p) && existing_p.tag == JS_TAG_OBJECT && !jsIsNull(existing_p)) {
        return existing_p;
    }
    if (jsIsException(existing_p)) swClearExc(ctx) else JS_FreeValue(ctx, existing_p);

    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (jsIsException(p)) return p;
    const ready_res = swEnsureSubMap(ctx, store, "_sw_ready_resolves");
    defer JS_FreeValue(ctx, ready_res);
    * = JS_SetProperty(ctx, ready_proms, atom, JS_DupValue(ctx, p));
    * = JS_SetProperty(ctx, ready_res, atom, rf[0]);
    JS_FreeValue(ctx, rf[1]);
    return p;
}

@c fn qjs_sw_container_get_oncontrollerchange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return swGetEventHandler(ctx, this_val, "_oncontrollerchange");
}

@c fn qjs_sw_container_set_oncontrollerchange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return swSetEventHandler(ctx, this_val, "_oncontrollerchange", "controllerchange", argc, argv);
}

@c fn qjs_sw_container_get_onmessage(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return swGetEventHandler(ctx, this_val, "_onmessage");
}

@c fn qjs_sw_container_start_messages(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (this_val.tag != JS_TAG_OBJECT || jsIsNull(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g_sm = JS_GetGlobalObject(ctx);
    const sm_fn = unsafe { JS_GetPropertyStr(ctx, g_sm, "__capsurf_sw_start_messages") };
    if (JS_IsFunction(ctx, sm_fn)) {
        let sargs: [1]JSValue = [this_val];
        const sr = unsafe { JS_Call(ctx, sm_fn, g_sm, 1, @ptrCast(&sargs[0])) };
        if (jsIsException(sr)) swClearExc(ctx) else JS_FreeValue(ctx, sr);
    }
    JS_FreeValue(ctx, sm_fn);
    const fl_fn = unsafe { JS_GetPropertyStr(ctx, g_sm, "__capsurf_sw_flush_early_msgs") };
    if (JS_IsFunction(ctx, fl_fn)) {
        let fargs: [1]JSValue = [this_val];
        const fr = unsafe { JS_Call(ctx, fl_fn, g_sm, 1, @ptrCast(&fargs[0])) };
        if (jsIsException(fr)) swClearExc(ctx) else JS_FreeValue(ctx, fr);
    }
    JS_FreeValue(ctx, fl_fn);
    JS_FreeValue(ctx, g_sm);
    return jsUndefined();
}

@c fn qjs_sw_container_set_onmessage(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ret = swSetEventHandler(ctx, this_val, "_onmessage", "message", argc, argv);
    if (!jsIsException(ret)) {
        const val = wmGetArg(argc, argv, 0);
        if (JS_IsFunction(ctx, val)) {
            const g_fl = JS_GetGlobalObject(ctx);
            const sm_fn = unsafe { JS_GetPropertyStr(ctx, g_fl, "__capsurf_sw_start_messages") };
            if (JS_IsFunction(ctx, sm_fn)) {
                let sargs: [1]JSValue = [this_val];
                const sr = unsafe { JS_Call(ctx, sm_fn, g_fl, 1, @ptrCast(&sargs[0])) };
                if (jsIsException(sr)) swClearExc(ctx) else JS_FreeValue(ctx, sr);
            }
            JS_FreeValue(ctx, sm_fn);
            const fl_fn = unsafe { JS_GetPropertyStr(ctx, g_fl, "__capsurf_sw_flush_early_msgs") };
            if (JS_IsFunction(ctx, fl_fn)) {
                let fargs: [1]JSValue = [this_val];
                const fr = unsafe { JS_Call(ctx, fl_fn, g_fl, 1, @ptrCast(&fargs[0])) };
                if (jsIsException(fr)) swClearExc(ctx) else JS_FreeValue(ctx, fr);
            }
            JS_FreeValue(ctx, fl_fn);
            JS_FreeValue(ctx, g_fl);
        }
    }
    return ret;
}

fn swGetEventHandler(ctx: *JSContext, this_val: JSValue, slot_name: [*:0]const u8): JSValue {
    if (this_val.tag != JS_TAG_OBJECT || jsIsNull(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, slot_name) };
    if (jsIsUndefined(v) || jsIsException(v)) {
        if (jsIsException(v)) swClearExc(ctx);
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

fn swSetEventHandler(ctx: *JSContext, this_val: JSValue, slot_name: [*:0]const u8, ev_type: []const u8, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ev_type;
    if (this_val.tag != JS_TAG_OBJECT || jsIsNull(this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = wmGetArg(argc, argv, 0);
    if (JS_IsFunction(ctx, val)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, slot_name, JS_DupValue(ctx, val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    } else {
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, slot_name, jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
    return jsUndefined();
}

fn swBumpGen(ctx: *JSContext): i32 {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let gen: i32 = 0;
    const gv = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_gen") };
    if (!jsIsException(gv)) {
        if (!jsIsUndefined(gv) && !jsIsNull(gv)) {
            * = JS_ToInt32(ctx, &gen, gv);
        }
        JS_FreeValue(ctx, gv);
    } else {
        swClearExc(ctx);
    }
    gen += 1;
    unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_sw_gen", jsInt(gen)); }
    return gen;
}

fn swGetGenProp(ctx: *JSContext, obj: JSValue, prop_name: [*:0]const u8): i32 {
    if (obj.tag != JS_TAG_OBJECT || jsIsNull(obj)) return -1;
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop_name) };
    if (jsIsException(v)) {
        swClearExc(ctx);
        return -1;
    }
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return -1;
    let out: i32 = -1;
    if (unsafe { JS_ToInt32(ctx, &out, v) } != 0) return -1;
    return out;
}

fn swBoolPropTrue(ctx: *JSContext, obj: JSValue, prop_name: [*:0]const u8): bool {
    if (obj.tag != JS_TAG_OBJECT || jsIsNull(obj)) return false;
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop_name) };
    if (jsIsException(v)) {
        swClearExc(ctx);
        return false;
    }
    const r = jsToBool(ctx, v);
    JS_FreeValue(ctx, v);
    return r;
}

fn swIsOwnerWindowDetached(ctx: *JSContext, owner_win: JSValue): bool {
    if (owner_win.tag != JS_TAG_OBJECT || jsIsNull(owner_win)) return false;
    if (swBoolPropTrue(ctx, owner_win, "__nav_detached") ||
        swBoolPropTrue(ctx, owner_win, "_detached") ||
        swBoolPropTrue(ctx, owner_win, "_capsurf_closed"))
    {
        return true;
    }
    let fe = unsafe { JS_GetPropertyStr(ctx, owner_win, "_frameElement") };
    if (jsIsException(fe)) {
        swClearExc(ctx);
        fe = jsUndefined();
    }
    if (fe.tag != JS_TAG_OBJECT || jsIsNull(fe)) {
        JS_FreeValue(ctx, fe);
        fe = jsUndefined();
        const doc = unsafe { JS_GetPropertyStr(ctx, owner_win, "document") };
        if (!jsIsException(doc) && doc.tag == JS_TAG_OBJECT && !jsIsNull(doc)) {
            const ife = unsafe { JS_GetPropertyStr(ctx, doc, "_iframeElement") };
            if (!jsIsException(ife) && ife.tag == JS_TAG_OBJECT && !jsIsNull(ife)) {
                fe = ife;
            } else {
                if (jsIsException(ife)) swClearExc(ctx) else JS_FreeValue(ctx, ife);
            }
        }
        if (jsIsException(doc)) swClearExc(ctx) else JS_FreeValue(ctx, doc);
    }
    if (fe.tag == JS_TAG_OBJECT && !jsIsNull(fe)) {
        defer JS_FreeValue(ctx, fe);
        const conn_v = unsafe { JS_GetPropertyStr(ctx, fe, "isConnected") };
        if (!jsIsException(conn_v)) {
            defer JS_FreeValue(ctx, conn_v);
            if (!jsIsUndefined(conn_v) && !jsIsNull(conn_v) && !jsToBool(ctx, conn_v)) {
                return true;
            }
        } else {
            swClearExc(ctx);
        }
    } else {
        JS_FreeValue(ctx, fe);
    }
    return false;
}

@c fn qjs_sw_container_get_controller(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (this_val.tag == JS_TAG_OBJECT && !jsIsNull(this_val)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const owner_win = swGetOwnerWindow(ctx, this_val, g);
        defer JS_FreeValue(ctx, owner_win);
        if (swIsOwnerWindowDetached(ctx, owner_win)) {
            return jsNull();
        }
        const doc_gen = swGetGenProp(ctx, owner_win, "_swDocLoadGen");
        if (owner_win.tag == JS_TAG_OBJECT && !jsIsNull(owner_win)) {
            const claimed = unsafe { JS_GetPropertyStr(ctx, owner_win, "__capsurf_sw_claimed_controller") };
            if (!jsIsException(claimed) && claimed.tag == JS_TAG_OBJECT && !jsIsNull(claimed)) {
                if (!swStrPropEquals(ctx, claimed, "state", "redundant")) {
                    const wrapped_claimed = swGetOrCreateRealmWorker(ctx, g, owner_win, doc_gen, claimed);
                    JS_FreeValue(ctx, claimed);
                    return wrapped_claimed;
                }
                JS_FreeValue(ctx, claimed);
            } else {
                if (jsIsException(claimed)) swClearExc(ctx) else JS_FreeValue(ctx, claimed);
            }
        }
        const store = swGetBackingContainer(ctx, this_val);
        defer JS_FreeValue(ctx, store);
        let key_buf: [512]u8 = [0; 512];
        const storage_key = computeWindowStorageKey(ctx, owner_win, key_buf[0..]);
        const regs = unsafe { JS_GetPropertyStr(ctx, store, "_sw_regs") };
        if (!jsIsException(regs) && regs.tag == JS_TAG_OBJECT && !jsIsNull(regs)) {
            defer JS_FreeValue(ctx, regs);
            let win_href_v = jsUndefined();
            if (owner_win.tag == JS_TAG_OBJECT && !jsIsNull(owner_win)) {
                const doc_url_gen = swGetGenProp(ctx, owner_win, "__capsurf_sw_doc_url_gen");
                if (doc_url_gen == doc_gen) {
                    const doc_url_v = unsafe { JS_GetPropertyStr(ctx, owner_win, "__capsurf_sw_doc_url") };
                    if (!jsIsException(doc_url_v) && doc_url_v.tag == JS_TAG_STRING && jsToBool(ctx, doc_url_v)) {
                        win_href_v = doc_url_v;
                    } else {
                        if (jsIsException(doc_url_v)) swClearExc(ctx) else JS_FreeValue(ctx, doc_url_v);
                    }
                }
                if (jsIsUndefined(win_href_v)) {
                    const creation_url_v = unsafe { JS_GetPropertyStr(ctx, owner_win, "__capsurf_sw_creation_url") };
                    if (!jsIsException(creation_url_v) && creation_url_v.tag == JS_TAG_STRING && jsToBool(ctx, creation_url_v)) {
                        win_href_v = creation_url_v;
                    } else {
                        if (jsIsException(creation_url_v)) swClearExc(ctx) else JS_FreeValue(ctx, creation_url_v);
                    }
                }
            }
            if (jsIsUndefined(win_href_v)) {
                win_href_v = swGetActiveBaseHref(ctx, this_val, g);
            }
            // For about:srcdoc iframes, walk up parent windows to inherit controller (skipping opaque sandboxes).
            {
                let h_len: usize = 0;
                const h_ptr = wmToStringSlice(ctx, win_href_v, &h_len);
                let is_srcdoc_url = false;
                if (h_ptr != null) {
                    const hs = unsafe { h_ptr.?[0..h_len] };
                    is_srcdoc_url = std.mem.eql(u8, hs, "about:srcdoc") ||
                        std.mem.startsWith(u8, hs, "about:srcdoc?") ||
                        std.mem.startsWith(u8, hs, "about:srcdoc#") ||
                        std.mem.startsWith(u8, hs, "blob:");
                    JS_FreeCString(ctx, h_ptr);
                }
                if (is_srcdoc_url && owner_win.tag == JS_TAG_OBJECT && !jsIsNull(owner_win)) {
                    let cur_w = JS_DupValue(ctx, owner_win);
                    let depth: i32 = 0;
                    while (depth < 16) : (depth += 1) {
                        const osb_v = unsafe { JS_GetPropertyStr(ctx, cur_w, "_opaqueSandbox") };
                        const is_osb = if (jsIsException(osb_v)) blk: { swClearExc(ctx); break :blk false; } else blk: { const b = jsToBool(ctx, osb_v); JS_FreeValue(ctx, osb_v); break :blk b; };
                        if (is_osb) {
                            JS_FreeValue(ctx, cur_w);
                            JS_FreeValue(ctx, win_href_v);
                            return jsNull();
                        }
                        const par_v = unsafe { JS_GetPropertyStr(ctx, cur_w, "parent") };
                        if (jsIsException(par_v) || par_v.tag != JS_TAG_OBJECT || jsIsNull(par_v) || par_v.u.uint64 == cur_w.u.uint64) {
                            if (jsIsException(par_v)) swClearExc(ctx) else JS_FreeValue(ctx, par_v);
                            break;
                        }
                        JS_FreeValue(ctx, cur_w);
                        cur_w = par_v;
                        const p_claimed = unsafe { JS_GetPropertyStr(ctx, cur_w, "__capsurf_sw_claimed_controller") };
                        if (!jsIsException(p_claimed) && p_claimed.tag == JS_TAG_OBJECT && !jsIsNull(p_claimed)) {
                            if (!swStrPropEquals(ctx, p_claimed, "state", "redundant")) {
                                const wrapped = swGetOrCreateRealmWorker(ctx, g, owner_win, doc_gen, p_claimed);
                                JS_FreeValue(ctx, p_claimed);
                                JS_FreeValue(ctx, cur_w);
                                JS_FreeValue(ctx, win_href_v);
                                return wrapped;
                            }
                            JS_FreeValue(ctx, p_claimed);
                        } else {
                            if (jsIsException(p_claimed)) swClearExc(ctx) else JS_FreeValue(ctx, p_claimed);
                        }
                        let cand_v = unsafe { JS_GetPropertyStr(ctx, cur_w, "__capsurf_sw_doc_url") };
                        if (jsIsException(cand_v) || cand_v.tag != JS_TAG_STRING || !jsToBool(ctx, cand_v)) {
                            if (jsIsException(cand_v)) swClearExc(ctx) else JS_FreeValue(ctx, cand_v);
                            cand_v = unsafe { JS_GetPropertyStr(ctx, cur_w, "__capsurf_sw_creation_url") };
                        }
                        if (jsIsException(cand_v) || cand_v.tag != JS_TAG_STRING || !jsToBool(ctx, cand_v)) {
                            if (jsIsException(cand_v)) swClearExc(ctx) else JS_FreeValue(ctx, cand_v);
                            const p_loc = unsafe { JS_GetPropertyStr(ctx, cur_w, "location") };
                            if (!jsIsException(p_loc) && p_loc.tag == JS_TAG_OBJECT && !jsIsNull(p_loc)) {
                                cand_v = unsafe { JS_GetPropertyStr(ctx, p_loc, "href") };
                            } else {
                                cand_v = jsUndefined();
                            }
                            if (jsIsException(p_loc)) swClearExc(ctx) else JS_FreeValue(ctx, p_loc);
                        }
                        if (!jsIsException(cand_v) && cand_v.tag == JS_TAG_STRING) {
                            let clen: usize = 0;
                            const cptr = wmToStringSlice(ctx, cand_v, &clen);
                            if (cptr != null) {
                                const cs = unsafe { cptr.?[0..clen] };
                                const still_sd = std.mem.eql(u8, cs, "about:srcdoc") ||
                                    std.mem.startsWith(u8, cs, "about:srcdoc?") ||
                                    std.mem.startsWith(u8, cs, "about:srcdoc#");
                                JS_FreeCString(ctx, cptr);
                                if (!still_sd && clen > 0) {
                                    JS_FreeValue(ctx, win_href_v);
                                    win_href_v = cand_v;
                                    break;
                                }
                            }
                            JS_FreeValue(ctx, cand_v);
                        } else {
                            if (jsIsException(cand_v)) swClearExc(ctx) else JS_FreeValue(ctx, cand_v);
                        }
                    }
                    JS_FreeValue(ctx, cur_w);
                }
            }
            defer JS_FreeValue(ctx, win_href_v);
            let wh_len: usize = 0;
            const wh_ptr = wmToStringSlice(ctx, win_href_v, &wh_len);
            if (wh_ptr != null) {
                defer JS_FreeCString(ctx, wh_ptr);
                const wh_s = unsafe { wh_ptr.?[0..wh_len] };
                let best_len: usize = 0;
                let best_act = jsNull();
                const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
                if (!jsIsException(obj_ctor) && JS_IsFunction(ctx, obj_ctor)) {
                    const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
                    if (!jsIsException(keys_fn) && JS_IsFunction(ctx, keys_fn)) {
                        let kargs: [1]JSValue = [regs];
                        const keys_arr = unsafe { JS_Call(ctx, keys_fn, obj_ctor, 1, @ptrCast(&kargs[0])) };
                        if (!jsIsException(keys_arr) && keys_arr.tag == JS_TAG_OBJECT && !jsIsNull(keys_arr)) {
                            let klen: i32 = 0;
                            const len_v = unsafe { JS_GetPropertyStr(ctx, keys_arr, "length") };
                            if (!jsIsException(len_v)) {
                                * = JS_ToInt32(ctx, &klen, len_v);
                                JS_FreeValue(ctx, len_v);
                            } else {
                                swClearExc(ctx);
                            }
                            let ki: u32 = 0;
                            while (@as(i32, @intCast(ki)) < klen) : (ki += 1) {
                                const kv = unsafe { JS_GetPropertyUint32(ctx, keys_arr, ki) };
                                if (!jsIsException(kv) && kv.tag == JS_TAG_STRING) {
                                    const atom = JS_ValueToAtom(ctx, kv);
                                    const reg = JS_GetProperty(ctx, regs, atom);
                                    JS_FreeAtom(ctx, atom);
                                    if (!jsIsException(reg) && reg.tag == JS_TAG_OBJECT && !jsIsNull(reg)) {
                                        let is_unreg = false;
                                        const ur = unsafe { JS_GetPropertyStr(ctx, reg, "_sw_unregistered") };
                                        if (!jsIsException(ur)) {
                                            is_unreg = jsToBool(ctx, ur);
                                            JS_FreeValue(ctx, ur);
                                        } else {
                                            swClearExc(ctx);
                                        }
                                        if (!is_unreg) {
                                            let key_ok = true;
                                            if (doc_gen >= 0) {
                                                const act_gen = swGetGenProp(ctx, reg, "_sw_activated_gen");
                                                if (act_gen > doc_gen) {
                                                    key_ok = false;
                                                }
                                            }
                                            const rsk = unsafe { JS_GetPropertyStr(ctx, reg, "_sw_storage_key") };
                                            if (!jsIsException(rsk) && rsk.tag == JS_TAG_STRING) {
                                                let rsk_len: usize = 0;
                                                const rsk_ptr = wmToStringSlice(ctx, rsk, &rsk_len);
                                                if (rsk_ptr != null) {
                                                    const rsk_s = unsafe { rsk_ptr.?[0..rsk_len] };
                                                    if (rsk_s.len > 0 && !std.mem.eql(u8, rsk_s, storage_key)) {
                                                        key_ok = false;
                                                    }
                                                    JS_FreeCString(ctx, rsk_ptr);
                                                }
                                            }
                                            if (jsIsException(rsk)) swClearExc(ctx) else JS_FreeValue(ctx, rsk);
                                            if (key_ok) {
                                                const sc_v = unsafe { JS_GetPropertyStr(ctx, reg, "scope") };
                                                if (!jsIsException(sc_v) && sc_v.tag == JS_TAG_STRING) {
                                                    let sc_len: usize = 0;
                                                    const sc_ptr = wmToStringSlice(ctx, sc_v, &sc_len);
                                                    if (sc_ptr != null) {
                                                        const sc_s = unsafe { sc_ptr.?[0..sc_len] };
                                                        if (sc_s.len > 0 && sc_s.len >= best_len && std.mem.startsWith(u8, wh_s, sc_s)) {
                                                            const act = unsafe { JS_GetPropertyStr(ctx, reg, "active") };
                                                            if (!jsIsException(act) && act.tag == JS_TAG_OBJECT && !jsIsNull(act)) {
                                                                if (swStrPropEquals(ctx, act, "state", "activated") || swStrPropEquals(ctx, act, "state", "activating")) {
                                                                    JS_FreeValue(ctx, best_act);
                                                                    best_act = act;
                                                                    best_len = sc_s.len;
                                                                } else {
                                                                    JS_FreeValue(ctx, act);
                                                                }
                                                            } else {
                                                                if (jsIsException(act)) swClearExc(ctx) else JS_FreeValue(ctx, act);
                                                                // A strictly longer-matching registration (even installing/waiting)
                                                                // blocks a shorter-scope registration from controlling this client.
                                                                if (sc_s.len > best_len) {
                                                                    JS_FreeValue(ctx, best_act);
                                                                    best_act = jsNull();
                                                                    best_len = sc_s.len;
                                                                }
                                                            }
                                                        }
                                                        JS_FreeCString(ctx, sc_ptr);
                                                    }
                                                }
                                                if (jsIsException(sc_v)) swClearExc(ctx) else JS_FreeValue(ctx, sc_v);
                                            }
                                        }
                                    }
                                    if (jsIsException(reg)) swClearExc(ctx) else JS_FreeValue(ctx, reg);
                                }
                                if (jsIsException(kv)) swClearExc(ctx) else JS_FreeValue(ctx, kv);
                            }
                        }
                        if (jsIsException(keys_arr)) swClearExc(ctx) else JS_FreeValue(ctx, keys_arr);
                    }
                    if (jsIsException(keys_fn)) swClearExc(ctx) else JS_FreeValue(ctx, keys_fn);
                }
                if (jsIsException(obj_ctor)) swClearExc(ctx) else JS_FreeValue(ctx, obj_ctor);
                if (best_act.tag == JS_TAG_OBJECT && !jsIsNull(best_act)) {
                    if (owner_win.tag == JS_TAG_OBJECT && !jsIsNull(owner_win)) {
                        const existing_url = unsafe { JS_GetPropertyStr(ctx, owner_win, "__capsurf_sw_doc_url") };
                        const existing_gen = swGetGenProp(ctx, owner_win, "__capsurf_sw_doc_url_gen");
                        const has_existing = !jsIsException(existing_url) && existing_url.tag == JS_TAG_STRING && jsToBool(ctx, existing_url);
                        if (jsIsException(existing_url)) swClearExc(ctx) else JS_FreeValue(ctx, existing_url);
                        if (!has_existing || existing_gen != doc_gen) {
                            unsafe {
                                * = JS_SetPropertyStr(ctx, owner_win, "__capsurf_sw_doc_url", JS_DupValue(ctx, win_href_v));
                                * = JS_SetPropertyStr(ctx, owner_win, "__capsurf_sw_doc_url_gen", jsInt(doc_gen));
                            }
                        }
                    }
                    const wrapped_act = swGetOrCreateRealmWorker(ctx, g, owner_win, doc_gen, best_act);
                    if (owner_win.tag == JS_TAG_OBJECT && !jsIsNull(owner_win) && wrapped_act.tag == JS_TAG_OBJECT && !jsIsNull(wrapped_act)) {
                        unsafe {
                            * = JS_SetPropertyStr(ctx, owner_win, "__capsurf_sw_active_controller", JS_DupValue(ctx, wrapped_act));
                            * = JS_SetPropertyStr(ctx, owner_win, "__capsurf_sw_active_controller_gen", jsInt(doc_gen));
                        }
                    }
                    JS_FreeValue(ctx, best_act);
                    return wrapped_act;
                }
                JS_FreeValue(ctx, best_act);
            }
        } else {
            if (jsIsException(regs)) swClearExc(ctx) else JS_FreeValue(ctx, regs);
        }
        if (owner_win.tag == JS_TAG_OBJECT && !jsIsNull(owner_win)) {
            const snap_gen = swGetGenProp(ctx, owner_win, "__capsurf_sw_active_controller_gen");
            if (snap_gen == doc_gen) {
                const snap_ctrl = unsafe { JS_GetPropertyStr(ctx, owner_win, "__capsurf_sw_active_controller") };
                if (!jsIsException(snap_ctrl) && snap_ctrl.tag == JS_TAG_OBJECT && !jsIsNull(snap_ctrl)) {
                    return snap_ctrl;
                }
                if (jsIsException(snap_ctrl)) swClearExc(ctx) else JS_FreeValue(ctx, snap_ctrl);
            }
        }
    }
    return jsNull();
}

fn swRejectCurrentException(ctx: *JSContext): JSValue {
    const exc = JS_GetException(ctx);
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (jsIsException(p)) {
        JS_FreeValue(ctx, exc);
        return p;
    }
    let rargs: [1]JSValue = [exc];
    const rr = unsafe { JS_Call(ctx, rf[1], jsUndefined(), 1, @ptrCast(&rargs[0])) };
    JS_FreeValue(ctx, rr);
    JS_FreeValue(ctx, exc);
    JS_FreeValue(ctx, rf[0]);
    JS_FreeValue(ctx, rf[1]);
    return p;
}

fn swStripDefaultPort(scheme: []const u8, auth: []const u8): []const u8 {
    if (std.ascii.eqlIgnoreCase(scheme, "http") && std.mem.endsWith(u8, auth, ":80")) {
        return auth[0 .. auth.len - 3];
    }
    if (std.ascii.eqlIgnoreCase(scheme, "https") && std.mem.endsWith(u8, auth, ":443")) {
        return auth[0 .. auth.len - 4];
    }
    return auth;
}

fn swUrlHasMatchingOrigin(url_s: []const u8, creator_origin: []const u8): bool {
    if (creator_origin.len == 0 || std.mem.eql(u8, creator_origin, "null")) return false;
    if (sep := std.mem.indexOf(u8, url_s, "://")) {
        const scheme = url_s[0..sep];
        if (!std.ascii.eqlIgnoreCase(scheme, "http") && !std.ascii.eqlIgnoreCase(scheme, "https")) return false;
        if (c_sep := std.mem.indexOf(u8, creator_origin, "://")) {
            const c_scheme = creator_origin[0..c_sep];
            if (!std.ascii.eqlIgnoreCase(scheme, c_scheme)) return false;
            const rest = url_s[sep + 3 ..];
            let host_end: usize = rest.len;
            if (e := std.mem.indexOfAny(u8, rest, "/?#")) host_end = e;
            const auth = swStripDefaultPort(scheme, rest[0..host_end]);
            const c_rest = creator_origin[c_sep + 3 ..];
            let c_host_end: usize = c_rest.len;
            if (ce := std.mem.indexOfAny(u8, c_rest, "/?#")) c_host_end = ce;
            const c_auth = swStripDefaultPort(c_scheme, c_rest[0..c_host_end]);
            return std.ascii.eqlIgnoreCase(auth, c_auth);
        }
    }
    return false;
}

fn swHasEncodedSlashOrBackslash(url_s: []const u8): bool {
    if (scheme_pos := std.mem.indexOf(u8, url_s, "://")) {
        const after_scheme = scheme_pos + 3;
        if (rel_slash := std.mem.indexOfScalar(u8, url_s[after_scheme..], '/')) {
            const path_start = after_scheme + rel_slash;
            const path_rest = url_s[path_start..];
            let path_end: usize = path_rest.len;
            if (e := std.mem.indexOfAny(u8, path_rest, "?#")) path_end = e;
            const path_s = path_rest[0..path_end];
            let i: usize = 0;
            while (i + 2 < path_s.len) : (i += 1) {
                if (path_s[i] == '%') {
                    const d1 = path_s[i + 1];
                    const d2 = path_s[i + 2];
                    if ((d1 == '2' && (d2 == 'f' || d2 == 'F')) ||
                        (d1 == '5' && (d2 == 'c' || d2 == 'C')))
                    {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

fn swFetchServiceWorkerAllowedHeader(ctx: *JSContext, g: JSValue, abs_url_v: JSValue): JSValue {
    if (abs_url_v.tag != JS_TAG_STRING) return jsUndefined();
    const http_req_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_http_request") };
    if (jsIsException(http_req_fn)) {
        swClearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, http_req_fn);
    if (!JS_IsFunction(ctx, http_req_fn)) return jsUndefined();

    const m_get = jsNewString(ctx, "GET");
    defer JS_FreeValue(ctx, m_get);
    const empty_s = jsNewString(ctx, "");
    defer JS_FreeValue(ctx, empty_s);
    const hdr_s = jsNewString(ctx, "{}");
    defer JS_FreeValue(ctx, hdr_s);
    let hargs: [5]JSValue = [abs_url_v, m_get, empty_s, empty_s, hdr_s];
    const resp_v = unsafe { JS_Call(ctx, http_req_fn, g, 5, @ptrCast(&hargs[0])) };
    if (jsIsException(resp_v)) {
        swClearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, resp_v);
    if (resp_v.tag != JS_TAG_STRING) return jsUndefined();

    let rlen: usize = 0;
    const rptr = unsafe { JS_ToCStringLen2(ctx, &rlen, resp_v, 0) };
    if (rptr == null) return jsUndefined();
    const rstr = unsafe { rptr.?[0..rlen] };
    const parsed = unsafe { JS_ParseJSON(ctx, @ptrCast(rstr.ptr), rstr.len, "<sw-allowed-http>") };
    unsafe { JS_FreeCString(ctx, rptr); }
    if (jsIsException(parsed)) {
        swClearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, parsed);
    if (parsed.tag != JS_TAG_OBJECT || jsIsNull(parsed)) return jsUndefined();

    const headers_v = unsafe { JS_GetPropertyStr(ctx, parsed, "headers") };
    if (jsIsException(headers_v)) {
        swClearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, headers_v);
    if (headers_v.tag != JS_TAG_OBJECT || jsIsNull(headers_v)) return jsUndefined();

    let ptab: [*]JSPropertyEnum!? = null;
    let plen: u32 = 0;
    if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, headers_v, 1 | 16) < 0) {
        swClearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreePropertyEnum(ctx, ptab, plen);

    let pi: u32 = 0;
    while (pi < plen) : (pi += 1) {
        const atom = unsafe { ptab.?[pi].atom };
        let klen: usize = 0;
        const kptr = JS_AtomToCStringLen(ctx, &klen, atom);
        if (kptr == null) continue;
        const kstr = unsafe { kptr.?[0..klen] };
        const matched = std.ascii.eqlIgnoreCase(kstr, "service-worker-allowed");
        JS_FreeCString(ctx, kptr);
        if (!matched) continue;

        const val_v = JS_GetProperty(ctx, headers_v, atom);
        if (jsIsException(val_v)) {
            swClearExc(ctx);
            break;
        }
        if (val_v.tag == JS_TAG_STRING) {
            let vlen: usize = 0;
            const vptr = unsafe { JS_ToCStringLen2(ctx, &vlen, val_v, 0) };
            if (vptr != null) {
                unsafe { JS_FreeCString(ctx, vptr); }
                if (vlen > 0) {
                    return val_v;
                }
            }
        }
        JS_FreeValue(ctx, val_v);
        break;
    }
    return jsUndefined();
}

@c fn qjs_sw_container_register(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) {
        return csRejectTypeError(ctx, "Failed to execute 'register' on 'ServiceWorkerContainer': 1 argument required, but only 0 present.");
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    const owner_win = swGetOwnerWindow(ctx, this_val, g);
    defer JS_FreeValue(ctx, owner_win);
    const store = swGetBackingContainer(ctx, this_val);
    defer JS_FreeValue(ctx, store);

    const checked_url_v = ttRequireScriptUrl(ctx, unsafe { argv[0] }, "ServiceWorkerContainer register");
    if (jsIsException(checked_url_v)) {
        return swRejectCurrentException(ctx);
    }
    defer JS_FreeValue(ctx, checked_url_v);

    const base_href = swGetActiveBaseHref(ctx, this_val, g);
    defer JS_FreeValue(ctx, base_href);

    let abs_url_v = swResolveUrlAbs(ctx, g, checked_url_v, base_href);
    if (jsIsUndefined(abs_url_v) || jsIsNull(abs_url_v)) {
        JS_FreeValue(ctx, abs_url_v);
        abs_url_v = JS_DupValue(ctx, checked_url_v);
    }
    // Strip URL fragment (#...) per ServiceWorker spec.
    let u_len: usize = 0;
    const u_ptr = wmToStringSlice(ctx, abs_url_v, &u_len);
    if (u_ptr != null) {
        const u_s = unsafe { u_ptr.?[0..u_len] };
        let stripped_v = jsUndefined();
        if (hash_pos := std.mem.indexOfScalar(u8, u_s, '#')) {
            stripped_v = jsNewString(ctx, u_s[0..hash_pos]);
        }
        JS_FreeCString(ctx, u_ptr);
        if (!jsIsUndefined(stripped_v)) {
            JS_FreeValue(ctx, abs_url_v);
            abs_url_v = stripped_v;
        }
    }
    defer JS_FreeValue(ctx, abs_url_v);

    let key_buf: [512]u8 = [0; 512];
    const storage_key = computeWindowStorageKey(ctx, owner_win, key_buf[0..]);
    let creator_origin_s: []const u8 = storage_key;
    if (std.mem.startsWith(u8, storage_key, "opaque:")) {
        creator_origin_s = "null";
    } else if (pipe_idx := std.mem.indexOfScalar(u8, storage_key, '|')) {
        creator_origin_s = storage_key[0..pipe_idx];
    }

    let orig_chk_len: usize = 0;
    const orig_chk_ptr = wmToStringSlice(ctx, abs_url_v, &orig_chk_len);
    if (orig_chk_ptr != null) {
        const orig_chk_s = unsafe { orig_chk_ptr.?[0..orig_chk_len] };
        let is_http_scheme = false;
        if (ci := std.mem.indexOfScalar(u8, orig_chk_s, ':')) {
            const scheme = orig_chk_s[0..ci];
            is_http_scheme = std.ascii.eqlIgnoreCase(scheme, "http") || std.ascii.eqlIgnoreCase(scheme, "https");
        }
        if (!is_http_scheme) {
            JS_FreeCString(ctx, orig_chk_ptr);
            return csRejectTypeError(ctx, "Failed to register a ServiceWorker: The URL protocol of the scriptURL is not supported.");
        }
        const same_orig = swUrlHasMatchingOrigin(orig_chk_s, creator_origin_s);
        JS_FreeCString(ctx, orig_chk_ptr);
        if (!same_orig) {
            * = webidlThrowDOMException(ctx, "Failed to register a ServiceWorker: The origin of the provided scriptURL does not match the current origin.", "SecurityError");
            return swRejectCurrentException(ctx);
        }
    }

    const csp_check_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_native_check_worker_csp") };
    if (!jsIsException(csp_check_fn) && JS_IsFunction(ctx, csp_check_fn)) {
        let csp_args: [1]JSValue = [abs_url_v];
        const csp_res = unsafe { JS_Call(ctx, csp_check_fn, g, 1, @ptrCast(&csp_args[0])) };
        JS_FreeValue(ctx, csp_check_fn);
        if (jsIsException(csp_res)) {
            swClearExc(ctx);
        } else {
            const allowed = jsToBool(ctx, csp_res);
            JS_FreeValue(ctx, csp_res);
            if (!allowed) {
                * = webidlThrowDOMException(ctx, "Failed to register a ServiceWorker: violates the Content Security Policy.", "SecurityError");
                return swRejectCurrentException(ctx);
            }
        }
    } else {
        if (jsIsException(csp_check_fn)) swClearExc(ctx) else JS_FreeValue(ctx, csp_check_fn);
    }

    let scope_raw = jsUndefined();
    let update_via_cache_raw = jsUndefined();
    let type_raw = jsUndefined();
    if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT && !jsIsNull(unsafe { argv[1] })) {
        scope_raw = unsafe { JS_GetPropertyStr(ctx, argv[1], "scope") };
        if (jsIsException(scope_raw)) {
            swClearExc(ctx);
            scope_raw = jsUndefined();
        }
        update_via_cache_raw = unsafe { JS_GetPropertyStr(ctx, argv[1], "updateViaCache") };
        if (jsIsException(update_via_cache_raw)) {
            JS_FreeValue(ctx, scope_raw);
            return swRejectCurrentException(ctx);
        }
        type_raw = unsafe { JS_GetPropertyStr(ctx, argv[1], "type") };
        if (jsIsException(type_raw)) {
            JS_FreeValue(ctx, scope_raw);
            JS_FreeValue(ctx, update_via_cache_raw);
            return swRejectCurrentException(ctx);
        }
    }
    let update_via_cache_v = jsNewString(ctx, "imports");
    if (!jsIsUndefined(update_via_cache_raw)) {
        let uvc_len: usize = 0;
        const uvc_ptr = JS_ToCStringLen2(ctx, &uvc_len, update_via_cache_raw, 0);
        if (uvc_ptr == null) {
            JS_FreeValue(ctx, scope_raw);
            JS_FreeValue(ctx, update_via_cache_raw);
            JS_FreeValue(ctx, type_raw);
            JS_FreeValue(ctx, update_via_cache_v);
            return swRejectCurrentException(ctx);
        }
        const uvc_s = unsafe { uvc_ptr.?[0..uvc_len] };
        const valid_uvc = std.mem.eql(u8, uvc_s, "imports") || std.mem.eql(u8, uvc_s, "all") || std.mem.eql(u8, uvc_s, "none");
        if (!valid_uvc) {
            JS_FreeCString(ctx, uvc_ptr);
            JS_FreeValue(ctx, scope_raw);
            JS_FreeValue(ctx, update_via_cache_raw);
            JS_FreeValue(ctx, type_raw);
            JS_FreeValue(ctx, update_via_cache_v);
            return csRejectTypeError(ctx, "Failed to register a ServiceWorker: Failed to read the 'updateViaCache' property from 'RegistrationOptions': The provided value is not a valid enum value of type ServiceWorkerUpdateViaCache.");
        }
        JS_FreeValue(ctx, update_via_cache_v);
        update_via_cache_v = jsNewString(ctx, uvc_s);
        JS_FreeCString(ctx, uvc_ptr);
    }
    JS_FreeValue(ctx, update_via_cache_raw);
    defer JS_FreeValue(ctx, update_via_cache_v);

    let worker_type_v = jsNewString(ctx, "classic");
    let is_module = false;
    if (!jsIsUndefined(type_raw)) {
        let wt_len: usize = 0;
        const wt_ptr = JS_ToCStringLen2(ctx, &wt_len, type_raw, 0);
        if (wt_ptr == null) {
            JS_FreeValue(ctx, scope_raw);
            JS_FreeValue(ctx, type_raw);
            JS_FreeValue(ctx, worker_type_v);
            return swRejectCurrentException(ctx);
        }
        const wt_s = unsafe { wt_ptr.?[0..wt_len] };
        const is_classic = std.mem.eql(u8, wt_s, "classic");
        const is_mod = std.mem.eql(u8, wt_s, "module");
        if (!is_classic && !is_mod) {
            JS_FreeCString(ctx, wt_ptr);
            JS_FreeValue(ctx, scope_raw);
            JS_FreeValue(ctx, type_raw);
            JS_FreeValue(ctx, worker_type_v);
            return csRejectTypeError(ctx, "Failed to register a ServiceWorker: Failed to read the 'type' property from 'RegistrationOptions': The provided value is not a valid enum value of type WorkerType.");
        }
        is_module = is_mod;
        JS_FreeValue(ctx, worker_type_v);
        worker_type_v = jsNewString(ctx, wt_s);
        JS_FreeCString(ctx, wt_ptr);
    }
    JS_FreeValue(ctx, type_raw);
    defer JS_FreeValue(ctx, worker_type_v);
    let scope_v = jsUndefined();
    if (!jsIsUndefined(scope_raw)) {
        scope_v = swResolveUrlAbs(ctx, g, scope_raw, base_href);
        if (jsIsUndefined(scope_v) || jsIsNull(scope_v)) {
            JS_FreeValue(ctx, scope_v);
            scope_v = JS_DupValue(ctx, scope_raw);
        }
    } else {
        const dot_slash = jsNewString(ctx, "./");
        scope_v = swResolveUrlAbs(ctx, g, dot_slash, abs_url_v);
        JS_FreeValue(ctx, dot_slash);
        if (jsIsUndefined(scope_v) || jsIsNull(scope_v)) {
            JS_FreeValue(ctx, scope_v);
            scope_v = JS_DupValue(ctx, abs_url_v);
        }
    }
    JS_FreeValue(ctx, scope_raw);
    // Strip URL fragment (#...) from scope per ServiceWorker spec.
    let sc_u_len: usize = 0;
    const sc_u_ptr = wmToStringSlice(ctx, scope_v, &sc_u_len);
    if (sc_u_ptr != null) {
        const sc_u_s = unsafe { sc_u_ptr.?[0..sc_u_len] };
        let sc_stripped_v = jsUndefined();
        if (sc_hash_pos := std.mem.indexOfScalar(u8, sc_u_s, '#')) {
            sc_stripped_v = jsNewString(ctx, sc_u_s[0..sc_hash_pos]);
        }
        JS_FreeCString(ctx, sc_u_ptr);
        if (!jsIsUndefined(sc_stripped_v)) {
            JS_FreeValue(ctx, scope_v);
            scope_v = sc_stripped_v;
        }
    }
    defer JS_FreeValue(ctx, scope_v);

    let sc_orig_len: usize = 0;
    const sc_orig_ptr = wmToStringSlice(ctx, scope_v, &sc_orig_len);
    if (sc_orig_ptr != null) {
        const sc_orig_s = unsafe { sc_orig_ptr.?[0..sc_orig_len] };
        let sc_is_http_scheme = false;
        if (sc_ci := std.mem.indexOfScalar(u8, sc_orig_s, ':')) {
            const sc_scheme = sc_orig_s[0..sc_ci];
            sc_is_http_scheme = std.ascii.eqlIgnoreCase(sc_scheme, "http") || std.ascii.eqlIgnoreCase(sc_scheme, "https");
        }
        if (!sc_is_http_scheme) {
            JS_FreeCString(ctx, sc_orig_ptr);
            return csRejectTypeError(ctx, "Failed to register a ServiceWorker: The URL protocol of the scope is not supported.");
        }
        if (swHasEncodedSlashOrBackslash(sc_orig_s)) {
            JS_FreeCString(ctx, sc_orig_ptr);
            return csRejectTypeError(ctx, "Failed to register a ServiceWorker: The provided scope cannot have a URL-encoded slash or backslash.");
        }
        const sc_same_orig = swUrlHasMatchingOrigin(sc_orig_s, creator_origin_s);
        JS_FreeCString(ctx, sc_orig_ptr);
        if (!sc_same_orig) {
            * = webidlThrowDOMException(ctx, "Failed to register a ServiceWorker: The origin of the provided scope does not match the current origin.", "SecurityError");
            return swRejectCurrentException(ctx);
        }
    }

    // Enforce max scope per ServiceWorker spec:
    // If Service-Worker-Allowed response header is present, resolve it against scriptURL,
    // require same origin as scriptURL, and require scope path to start with max scope path.
    // Otherwise fall back to script directory prefix.
    const sw_allowed_v = swFetchServiceWorkerAllowedHeader(ctx, g, abs_url_v);
    defer JS_FreeValue(ctx, sw_allowed_v);
    let chk_script_len: usize = 0;
    const chk_script_ptr = wmToStringSlice(ctx, abs_url_v, &chk_script_len);
    let chk_scope_len: usize = 0;
    const chk_scope_ptr = wmToStringSlice(ctx, scope_v, &chk_scope_len);
    if (chk_script_ptr != null && chk_scope_ptr != null) {
        const script_s = unsafe { chk_script_ptr.?[0..chk_script_len] };
        const scope_s = unsafe { chk_scope_ptr.?[0..chk_scope_len] };
        let scope_allowed = true;
        if (!jsIsUndefined(sw_allowed_v) && sw_allowed_v.tag == JS_TAG_STRING) {
            const max_scope_v = swResolveUrlAbs(ctx, g, sw_allowed_v, abs_url_v);
            if (jsIsUndefined(max_scope_v) || jsIsNull(max_scope_v) || max_scope_v.tag != JS_TAG_STRING) {
                JS_FreeValue(ctx, max_scope_v);
                JS_FreeCString(ctx, chk_script_ptr);
                JS_FreeCString(ctx, chk_scope_ptr);
                * = webidlThrowDOMException(ctx, "Failed to register a ServiceWorker: The Service-Worker-Allowed header value could not be parsed as a URL.", "SecurityError");
                return swRejectCurrentException(ctx);
            }
            defer JS_FreeValue(ctx, max_scope_v);
            let max_sc_len: usize = 0;
            const max_sc_ptr = wmToStringSlice(ctx, max_scope_v, &max_sc_len);
            if (max_sc_ptr == null) {
                JS_FreeCString(ctx, chk_script_ptr);
                JS_FreeCString(ctx, chk_scope_ptr);
                * = webidlThrowDOMException(ctx, "Failed to register a ServiceWorker: The Service-Worker-Allowed header value could not be parsed as a URL.", "SecurityError");
                return swRejectCurrentException(ctx);
            }
            const max_scope_s = unsafe { max_sc_ptr.?[0..max_sc_len] };
            let script_origin_s: []const u8 = "";
            if (s_sep := std.mem.indexOf(u8, script_s, "://")) {
                const s_rest = script_s[s_sep + 3 ..];
                let s_host_end: usize = s_rest.len;
                if (se := std.mem.indexOfAny(u8, s_rest, "/?#")) s_host_end = se;
                script_origin_s = script_s[0 .. s_sep + 3 + s_host_end];
            }
            const max_same_orig = swUrlHasMatchingOrigin(max_scope_s, script_origin_s);
            if (!max_same_orig) {
                JS_FreeCString(ctx, max_sc_ptr);
                JS_FreeCString(ctx, chk_script_ptr);
                JS_FreeCString(ctx, chk_scope_ptr);
                * = webidlThrowDOMException(ctx, "Failed to register a ServiceWorker: The origin of the Service-Worker-Allowed header does not match the script origin.", "SecurityError");
                return swRejectCurrentException(ctx);
            }
            let max_end: usize = max_scope_s.len;
            if (me := std.mem.indexOfAny(u8, max_scope_s, "?#")) max_end = me;
            const max_scope_no_qh = max_scope_s[0..max_end];
            let sc_end: usize = scope_s.len;
            if (sce := std.mem.indexOfAny(u8, scope_s, "?#")) sc_end = sce;
            const scope_no_qh = scope_s[0..sc_end];
            if (!std.mem.startsWith(u8, scope_no_qh, max_scope_no_qh)) {
                scope_allowed = false;
            }
            JS_FreeCString(ctx, max_sc_ptr);
        } else {
            let path_end: usize = script_s.len;
            if (q_pos := std.mem.indexOfScalar(u8, script_s, '?')) {
                if (q_pos < path_end) path_end = q_pos;
            }
            if (h_pos := std.mem.indexOfScalar(u8, script_s, '#')) {
                if (h_pos < path_end) path_end = h_pos;
            }
            const script_no_q = script_s[0..path_end];
            if (scheme_pos := std.mem.indexOf(u8, script_no_q, "://")) {
                const after_scheme = scheme_pos + 3;
                if (rel_slash := std.mem.indexOfScalar(u8, script_no_q[after_scheme..], '/')) {
                    const host_slash = after_scheme + rel_slash;
                    if (last_slash := std.mem.lastIndexOfScalar(u8, script_no_q, '/')) {
                        if (last_slash >= host_slash) {
                            const script_dir = script_no_q[0 .. last_slash + 1];
                            if (!std.mem.startsWith(u8, scope_s, script_dir)) {
                                scope_allowed = false;
                            }
                        }
                    }
                }
            }
        }
        JS_FreeCString(ctx, chk_script_ptr);
        JS_FreeCString(ctx, chk_scope_ptr);
        if (!scope_allowed) {
            * = webidlThrowDOMException(ctx, "Failed to register a ServiceWorker: The path of the provided scope is not under the max scope allowed.", "SecurityError");
            return swRejectCurrentException(ctx);
        }
    } else {
        if (chk_script_ptr != null) JS_FreeCString(ctx, chk_script_ptr);
        if (chk_scope_ptr != null) JS_FreeCString(ctx, chk_scope_ptr);
    }

    const storage_key_v = jsNewString(ctx, storage_key);
    defer JS_FreeValue(ctx, storage_key_v);
    const reg_key_v = swBuildRegKey(ctx, storage_key, scope_v);
    defer JS_FreeValue(ctx, reg_key_v);
    const creator_orig_v = jsNewString(ctx, creator_origin_s);
    defer JS_FreeValue(ctx, creator_orig_v);

    // Reuse an existing non-unregistered registration for the same (storage_key, scope).
    // If it already has an activated worker with the same scriptURL, resolve directly.
    let reuse_reg = jsUndefined();
    defer JS_FreeValue(ctx, reuse_reg);
    if (store.tag == JS_TAG_OBJECT && !jsIsNull(store)) {
        const regs_existing = unsafe { JS_GetPropertyStr(ctx, store, "_sw_regs") };
        if (!jsIsException(regs_existing) && regs_existing.tag == JS_TAG_OBJECT && !jsIsNull(regs_existing)) {
            const ex_atom = JS_ValueToAtom(ctx, reg_key_v);
            const ex_reg = JS_GetProperty(ctx, regs_existing, ex_atom);
            JS_FreeAtom(ctx, ex_atom);
            if (!jsIsException(ex_reg) && ex_reg.tag == JS_TAG_OBJECT && !jsIsNull(ex_reg)) {
                let is_unreg = false;
                const ex_unreg = unsafe { JS_GetPropertyStr(ctx, ex_reg, "_sw_unregistered") };
                if (jsIsException(ex_unreg)) {
                    swClearExc(ctx);
                } else {
                    is_unreg = jsToBool(ctx, ex_unreg);
                    JS_FreeValue(ctx, ex_unreg);
                }
                const ex_scope = unsafe { JS_GetPropertyStr(ctx, ex_reg, "scope") };
                let scope_match = true;
                if (!jsIsException(ex_scope) && ex_scope.tag == JS_TAG_STRING) {
                    scope_match = swSameStringVal(ctx, ex_scope, scope_v);
                }
                if (jsIsException(ex_scope)) swClearExc(ctx) else JS_FreeValue(ctx, ex_scope);
                if (!is_unreg && scope_match) {
                    const ex_act = unsafe { JS_GetPropertyStr(ctx, ex_reg, "active") };
                    let same_active = false;
                    if (!jsIsException(ex_act) && ex_act.tag == JS_TAG_OBJECT && !jsIsNull(ex_act)) {
                        const ex_url = unsafe { JS_GetPropertyStr(ctx, ex_act, "scriptURL") };
                        if (!jsIsException(ex_url)) {
                            const url_state_match = swStrPropEquals(ctx, ex_act, "state", "activated") && swSameStringVal(ctx, ex_url, abs_url_v);
                            JS_FreeValue(ctx, ex_url);
                            if (url_state_match) {
                                let uvc_match = true;
                                const ex_uvc = unsafe { JS_GetPropertyStr(ctx, ex_reg, "updateViaCache") };
                                if (!jsIsException(ex_uvc)) {
                                    if (ex_uvc.tag == JS_TAG_STRING) {
                                        uvc_match = swSameStringVal(ctx, ex_uvc, update_via_cache_v);
                                    } else {
                                        const def_uvc = jsNewString(ctx, "imports");
                                        uvc_match = swSameStringVal(ctx, def_uvc, update_via_cache_v);
                                        JS_FreeValue(ctx, def_uvc);
                                    }
                                    JS_FreeValue(ctx, ex_uvc);
                                } else {
                                    swClearExc(ctx);
                                }
                                let type_match = true;
                                let ex_type = unsafe { JS_GetPropertyStr(ctx, ex_act, "_sw_type") };
                                if (jsIsException(ex_type)) {
                                    swClearExc(ctx);
                                    ex_type = jsUndefined();
                                }
                                if (ex_type.tag != JS_TAG_STRING) {
                                    JS_FreeValue(ctx, ex_type);
                                    ex_type = unsafe { JS_GetPropertyStr(ctx, ex_reg, "_sw_type") };
                                    if (jsIsException(ex_type)) {
                                        swClearExc(ctx);
                                        ex_type = jsUndefined();
                                    }
                                }
                                if (ex_type.tag == JS_TAG_STRING) {
                                    type_match = swSameStringVal(ctx, ex_type, worker_type_v);
                                } else {
                                    const def_type = jsNewString(ctx, "classic");
                                    type_match = swSameStringVal(ctx, def_type, worker_type_v);
                                    JS_FreeValue(ctx, def_type);
                                }
                                JS_FreeValue(ctx, ex_type);
                                same_active = uvc_match && type_match;
                            }
                        } else {
                            swClearExc(ctx);
                        }
                    }
                    if (jsIsException(ex_act)) swClearExc(ctx) else JS_FreeValue(ctx, ex_act);
                    if (same_active) {
                        JS_FreeValue(ctx, regs_existing);
                        const p = csResolveValue(ctx, ex_reg);
                        JS_FreeValue(ctx, ex_reg);
                        return p;
                    }
                    reuse_reg = JS_DupValue(ctx, ex_reg);
                }
            }
            if (jsIsException(ex_reg)) swClearExc(ctx) else JS_FreeValue(ctx, ex_reg);
        }
        if (jsIsException(regs_existing)) swClearExc(ctx) else JS_FreeValue(ctx, regs_existing);
    }

    // Load script source and spawn ServiceWorker runtime slot if available
    let spawned_wid: i32 = 0;
    let parse_stalled = false;
    const src_v = swLoadScriptSource(ctx, g, abs_url_v, creator_orig_v);
    defer JS_FreeValue(ctx, src_v);
    if (src_v.tag == JS_TAG_STRING) {
        const spawn_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_worker_spawn") };
        defer JS_FreeValue(ctx, spawn_fn);
        if (JS_IsFunction(ctx, spawn_fn)) {
            const wid = g_sw_next_wid;
            g_sw_next_wid += 1;
            let ua_v = jsNewString(ctx, "");
            const nav = unsafe { JS_GetPropertyStr(ctx, g, "navigator") };
            if (!jsIsException(nav) && nav.tag == JS_TAG_OBJECT && !jsIsNull(nav)) {
                const nua = unsafe { JS_GetPropertyStr(ctx, nav, "userAgent") };
                if (!jsIsException(nua) && nua.tag == JS_TAG_STRING) {
                    JS_FreeValue(ctx, ua_v);
                    ua_v = nua;
                } else {
                    if (jsIsException(nua)) swClearExc(ctx) else JS_FreeValue(ctx, nua);
                }
            }
            if (jsIsException(nav)) swClearExc(ctx) else JS_FreeValue(ctx, nav);
            defer JS_FreeValue(ctx, ua_v);

            const now_ms: f64 = @floatFromInt(getHostMilliTimestamp());
            const empty_name = jsNewString(ctx, "");
            defer JS_FreeValue(ctx, empty_name);
            let sargs: [12]JSValue = [
                jsInt(wid),
                abs_url_v,
                empty_name,
                src_v,
                ua_v,
                creator_orig_v,
                jsFloat(now_ms),
                storage_key_v,
                jsInt(0),
                jsInt(1),
                scope_v,
                jsInt(if (is_module) 1 else 0),
            ];
            const reuse_is_obj = reuse_reg.tag == JS_TAG_OBJECT && !jsIsNull(reuse_reg);
            let prev_reg_wid: i32 = 0;
            if (reuse_is_obj) {
                prev_reg_wid = swGetGenProp(ctx, reuse_reg, "_sw_worker_id");
                * = JS_SetPropertyStr(ctx, reuse_reg, "_sw_worker_id", jsInt(wid));
            }
            const st_v = unsafe { JS_Call(ctx, spawn_fn, g, 12, @ptrCast(&sargs[0])) };
            if (reuse_is_obj) {
                * = JS_SetPropertyStr(ctx, reuse_reg, "_sw_worker_id", jsInt(prev_reg_wid));
            }
            if (jsIsException(st_v)) {
                swClearExc(ctx);
            } else {
                defer JS_FreeValue(ctx, st_v);
                if (st_v.tag == JS_TAG_STRING) {
                    let st_len: usize = 0;
                    const st_ptr = JS_ToCStringLen2(ctx, &st_len, st_v, 0);
                    if (st_ptr != null) {
                        const st_s = unsafe { st_ptr.?[0..st_len] };
                        if (std.mem.eql(u8, st_s, "OK")) {
                            spawned_wid = wid;
                        } else if (std.mem.eql(u8, st_s, "SW_PARSE_STALLED")) {
                            parse_stalled = true;
                        }
                        JS_FreeCString(ctx, st_ptr);
                    }
                }
            }
        }
    }

    if (parse_stalled) {
        const mk_pend = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_sw_make_pending_register") };
        if (JS_IsFunction(ctx, mk_pend)) {
            defer JS_FreeValue(ctx, mk_pend);
            let pargs: [2]JSValue = [scope_v, creator_orig_v];
            return unsafe { JS_Call(ctx, mk_pend, g, 2, @ptrCast(&pargs[0])) };
        }
        if (jsIsException(mk_pend)) swClearExc(ctx) else JS_FreeValue(ctx, mk_pend);
    }

    const reusing = reuse_reg.tag == JS_TAG_OBJECT && !jsIsNull(reuse_reg);
    if (src_v.tag != JS_TAG_STRING) {
        return csRejectTypeError(ctx, "Failed to register a ServiceWorker: A bad HTTP response code (404) was received when fetching the script.");
    }
    const reg = if (reusing) JS_DupValue(ctx, reuse_reg) else JS_NewObjectClass(ctx, g_sw_reg_class_id);
    if (jsIsException(reg)) return reg;
    const sw = JS_NewObjectClass(ctx, g_sw_class_id);
    if (jsIsException(sw)) {
        JS_FreeValue(ctx, reg);
        return sw;
    }
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, g, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        if (!reusing) {
            const r1 = unsafe { JS_Call(ctx, et_ctor, reg, 0, @ptrCast(&dummy[0])) };
            if (jsIsException(r1)) swClearExc(ctx) else JS_FreeValue(ctx, r1);
        }
        const r2 = unsafe { JS_Call(ctx, et_ctor, sw, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(r2)) swClearExc(ctx) else JS_FreeValue(ctx, r2);
    }
    JS_FreeValue(ctx, et_ctor);

    let defer_install = false;
    if (reusing) {
        const ex_inst = unsafe { JS_GetPropertyStr(ctx, reg, "installing") };
        if (jsIsException(ex_inst)) {
            swClearExc(ctx);
        } else {
            if (ex_inst.tag == JS_TAG_OBJECT && !jsIsNull(ex_inst) && swStrPropEquals(ctx, ex_inst, "state", "installing")) {
                defer_install = true;
            }
            JS_FreeValue(ctx, ex_inst);
        }
    }

    unsafe {
        * = JS_SetPropertyStr(ctx, sw, "scriptURL", JS_DupValue(ctx, abs_url_v));
        * = JS_SetPropertyStr(ctx, sw, "state", jsNewString(ctx, "installing"));
        * = JS_SetPropertyStr(ctx, sw, "_sw_worker_id", jsInt(spawned_wid));
        * = JS_SetPropertyStr(ctx, sw, "_sw_type", JS_DupValue(ctx, worker_type_v));
        * = JS_SetPropertyStr(ctx, sw, "_sw_update_via_cache", JS_DupValue(ctx, update_via_cache_v));
        if (!defer_install) {
            * = JS_SetPropertyStr(ctx, reg, "installing", JS_DupValue(ctx, sw));
            * = JS_SetPropertyStr(ctx, reg, "updateViaCache", JS_DupValue(ctx, update_via_cache_v));
            * = JS_SetPropertyStr(ctx, reg, "_sw_type", JS_DupValue(ctx, worker_type_v));
            if (spawned_wid != 0 || !reusing) {
                * = JS_SetPropertyStr(ctx, reg, "_sw_worker_id", jsInt(spawned_wid));
            }
        }
        if (!reusing) {
            * = JS_SetPropertyStr(ctx, reg, "scope", JS_DupValue(ctx, scope_v));
            * = JS_SetPropertyStr(ctx, reg, "waiting", jsNull());
            * = JS_SetPropertyStr(ctx, reg, "active", jsNull());
            * = JS_SetPropertyStr(ctx, reg, "_sw_unregistered", jsBool(false));
            * = JS_SetPropertyStr(ctx, reg, "_sw_storage_key", JS_DupValue(ctx, storage_key_v));
            * = JS_SetPropertyStr(ctx, reg, "_sw_reg_key", JS_DupValue(ctx, reg_key_v));
            if (store.tag == JS_TAG_OBJECT && !jsIsNull(store)) {
                * = JS_SetPropertyStr(ctx, reg, "_sw_container", JS_DupValue(ctx, store));
            }
        }
        if (owner_win.tag == JS_TAG_OBJECT && !jsIsNull(owner_win)) {
            const reg_doc_gen = swGetGenProp(ctx, owner_win, "_swDocLoadGen");
            if (!reusing) {
                * = JS_SetPropertyStr(ctx, reg, "_ownerWin", JS_DupValue(ctx, owner_win));
                * = JS_SetPropertyStr(ctx, reg, "_sw_doc_gen", jsInt(reg_doc_gen));
            }
            * = JS_SetPropertyStr(ctx, sw, "_ownerWin", JS_DupValue(ctx, owner_win));
            * = JS_SetPropertyStr(ctx, sw, "_sw_doc_gen", jsInt(reg_doc_gen));
        }
    }

    if (defer_install) {
        let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
        const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
        if (jsIsException(p)) {
            JS_FreeValue(ctx, sw);
            JS_FreeValue(ctx, reg);
            return p;
        }
        const g_d = JS_GetGlobalObject(ctx);
        let fd_d: [6]JSValue = [reg, sw, store, storage_key_v, reg_key_v, rf[0]];
        const cb_d = unsafe { JS_NewCFunctionData2(ctx, qjs_sw_deferred_register_cb, "swDeferredRegister", 0, 0, 6, @ptrCast(&fd_d[0])) };
        JS_FreeValue(ctx, rf[0]);
        JS_FreeValue(ctx, rf[1]);
        if (!jsIsException(cb_d)) {
            const set_to = unsafe { JS_GetPropertyStr(ctx, g_d, "setTimeout") };
            if (!jsIsException(set_to) && JS_IsFunction(ctx, set_to)) {
                let targs: [2]JSValue = [cb_d, jsInt(0)];
                const tr = unsafe { JS_Call(ctx, set_to, g_d, 2, @ptrCast(&targs[0])) };
                if (jsIsException(tr)) swClearExc(ctx) else JS_FreeValue(ctx, tr);
                JS_FreeValue(ctx, set_to);
            } else {
                if (jsIsException(set_to)) swClearExc(ctx) else JS_FreeValue(ctx, set_to);
                const qmt = unsafe { JS_GetPropertyStr(ctx, g_d, "queueMicrotask") };
                if (!jsIsException(qmt) && JS_IsFunction(ctx, qmt)) {
                    let qargs: [1]JSValue = [cb_d];
                    const qr = unsafe { JS_Call(ctx, qmt, jsUndefined(), 1, @ptrCast(&qargs[0])) };
                    if (jsIsException(qr)) swClearExc(ctx) else JS_FreeValue(ctx, qr);
                }
                if (jsIsException(qmt)) swClearExc(ctx) else JS_FreeValue(ctx, qmt);
            }
            JS_FreeValue(ctx, cb_d);
        } else {
            swClearExc(ctx);
        }
        JS_FreeValue(ctx, g_d);
        JS_FreeValue(ctx, sw);
        JS_FreeValue(ctx, reg);
        return p;
    }

    // Store registration per StorageKey|scope; advance lifecycle asynchronously via setTimeout(..., 0)
    if (store.tag == JS_TAG_OBJECT && !jsIsNull(store)) {
        const regs = swEnsureSubMap(ctx, store, "_sw_regs");
        const reg_atom = JS_ValueToAtom(ctx, reg_key_v);
        * = JS_SetProperty(ctx, regs, reg_atom, JS_DupValue(ctx, reg));
        JS_FreeAtom(ctx, reg_atom);
        if (!swSameStringVal(ctx, reg_key_v, storage_key_v)) {
            const sk_atom = JS_ValueToAtom(ctx, storage_key_v);
            * = JS_SetProperty(ctx, regs, sk_atom, JS_DupValue(ctx, reg));
            JS_FreeAtom(ctx, sk_atom);
        }
        JS_FreeValue(ctx, regs);
    }

    swNotifyWorkerUpdateFoundOnce(ctx, reg, sw);
    let pending_unreg = false;
    const sw_wid = swGetGenProp(ctx, sw, "_sw_worker_id");
    if (sw_wid > 0) {
        const g_pu = JS_GetGlobalObject(ctx);
        const pu_map = unsafe { JS_GetPropertyStr(ctx, g_pu, "__capsurf_sw_pending_unregister") };
        if (!jsIsException(pu_map) && pu_map.tag == JS_TAG_OBJECT && !jsIsNull(pu_map)) {
            const wid_v = JS_GetPropertyUint32(ctx, pu_map, @intCast(sw_wid));
            if (!jsIsException(wid_v) && jsToBool(ctx, wid_v)) {
                pending_unreg = true;
                const wid_key = jsInt(sw_wid);
                const wid_atom = JS_ValueToAtom(ctx, wid_key);
                * = JS_DeleteProperty(ctx, pu_map, wid_atom, 0);
                JS_FreeAtom(ctx, wid_atom);
                JS_FreeValue(ctx, wid_key);
            }
            if (jsIsException(wid_v)) swClearExc(ctx) else JS_FreeValue(ctx, wid_v);
        }
        if (jsIsException(pu_map)) swClearExc(ctx) else JS_FreeValue(ctx, pu_map);
        JS_FreeValue(ctx, g_pu);
    }
    if (pending_unreg) {
        const g_u = JS_GetGlobalObject(ctx);
        let fd_u: [1]JSValue = [reg];
        const cb_u = unsafe { JS_NewCFunctionData2(ctx, qjs_sw_pending_unreg_cb, "swPendingUnregister", 0, 0, 1, @ptrCast(&fd_u[0])) };
        if (!jsIsException(cb_u)) {
            const qmt = unsafe { JS_GetPropertyStr(ctx, g_u, "queueMicrotask") };
            if (!jsIsException(qmt) && JS_IsFunction(ctx, qmt)) {
                let qargs: [1]JSValue = [cb_u];
                const qr = unsafe { JS_Call(ctx, qmt, jsUndefined(), 1, @ptrCast(&qargs[0])) };
                if (jsIsException(qr)) swClearExc(ctx) else JS_FreeValue(ctx, qr);
                JS_FreeValue(ctx, qmt);
            } else {
                if (jsIsException(qmt)) swClearExc(ctx) else JS_FreeValue(ctx, qmt);
                const set_to = unsafe { JS_GetPropertyStr(ctx, g_u, "setTimeout") };
                if (!jsIsException(set_to) && JS_IsFunction(ctx, set_to)) {
                    let targs: [2]JSValue = [cb_u, jsInt(0)];
                    const tr = unsafe { JS_Call(ctx, set_to, g_u, 2, @ptrCast(&targs[0])) };
                    if (jsIsException(tr)) swClearExc(ctx) else JS_FreeValue(ctx, tr);
                }
                if (jsIsException(set_to)) swClearExc(ctx) else JS_FreeValue(ctx, set_to);
            }
            JS_FreeValue(ctx, cb_u);
        } else {
            swClearExc(ctx);
        }
        JS_FreeValue(ctx, g_u);
    } else {
        swScheduleStateAdvance(ctx, reg, sw, store, storage_key_v, 0);
    }
    JS_FreeValue(ctx, sw);

    const prom = csResolveValue(ctx, reg);
    JS_FreeValue(ctx, reg);
    return prom;
}

@c fn qjs_sw_deferred_register_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const reg = unsafe { func_data[0] };
    const sw = unsafe { func_data[1] };
    const store = unsafe { func_data[2] };
    const storage_key_v = unsafe { func_data[3] };
    const reg_key_v = unsafe { func_data[4] };
    const resolve_fn = unsafe { func_data[5] };

    if (reg.tag != JS_TAG_OBJECT || jsIsNull(reg) || sw.tag != JS_TAG_OBJECT || jsIsNull(sw)) {
        return jsUndefined();
    }

    let is_unreg = false;
    const unreg_v = unsafe { JS_GetPropertyStr(ctx, reg, "_sw_unregistered") };
    if (jsIsException(unreg_v)) {
        swClearExc(ctx);
    } else {
        is_unreg = jsToBool(ctx, unreg_v);
        JS_FreeValue(ctx, unreg_v);
    }
    if (is_unreg) {
        let rargs: [1]JSValue = [reg];
        const rr = unsafe { JS_Call(ctx, resolve_fn, jsUndefined(), 1, @ptrCast(&rargs[0])) };
        if (jsIsException(rr)) swClearExc(ctx) else JS_FreeValue(ctx, rr);
        return jsUndefined();
    }

    const prev_inst = unsafe { JS_GetPropertyStr(ctx, reg, "installing") };
    if (jsIsException(prev_inst)) {
        swClearExc(ctx);
    } else {
        if (prev_inst.tag == JS_TAG_OBJECT && !jsIsNull(prev_inst) && prev_inst.u.uint64 != sw.u.uint64 && swStrPropEquals(ctx, prev_inst, "state", "installing")) {
            unsafe { * = JS_SetPropertyStr(ctx, prev_inst, "state", jsNewString(ctx, "redundant")); }
            * = cwDispatchEvent(ctx, prev_inst, "statechange", false);
        }
        JS_FreeValue(ctx, prev_inst);
    }

    const sw_wid = swGetGenProp(ctx, sw, "_sw_worker_id");
    unsafe {
        * = JS_SetPropertyStr(ctx, reg, "installing", JS_DupValue(ctx, sw));
        const sw_uvc = JS_GetPropertyStr(ctx, sw, "_sw_update_via_cache");
        if (!jsIsException(sw_uvc)) {
            if (sw_uvc.tag == JS_TAG_STRING) {
                * = JS_SetPropertyStr(ctx, reg, "updateViaCache", sw_uvc);
            } else {
                JS_FreeValue(ctx, sw_uvc);
            }
        } else {
            swClearExc(ctx);
        }
        const sw_tp = JS_GetPropertyStr(ctx, sw, "_sw_type");
        if (!jsIsException(sw_tp)) {
            if (sw_tp.tag == JS_TAG_STRING) {
                * = JS_SetPropertyStr(ctx, reg, "_sw_type", sw_tp);
            } else {
                JS_FreeValue(ctx, sw_tp);
            }
        } else {
            swClearExc(ctx);
        }
        if (sw_wid != 0) {
            * = JS_SetPropertyStr(ctx, reg, "_sw_worker_id", jsInt(sw_wid));
        }
    }

    if (store.tag == JS_TAG_OBJECT && !jsIsNull(store)) {
        const regs = swEnsureSubMap(ctx, store, "_sw_regs");
        const reg_atom = JS_ValueToAtom(ctx, reg_key_v);
        * = JS_SetProperty(ctx, regs, reg_atom, JS_DupValue(ctx, reg));
        JS_FreeAtom(ctx, reg_atom);
        if (!swSameStringVal(ctx, reg_key_v, storage_key_v)) {
            const sk_atom = JS_ValueToAtom(ctx, storage_key_v);
            * = JS_SetProperty(ctx, regs, sk_atom, JS_DupValue(ctx, reg));
            JS_FreeAtom(ctx, sk_atom);
        }
        JS_FreeValue(ctx, regs);
    }

    swNotifyWorkerUpdateFoundOnce(ctx, reg, sw);
    swScheduleStateAdvance(ctx, reg, sw, store, storage_key_v, 0);

    let rargs: [1]JSValue = [reg];
    const rr = unsafe { JS_Call(ctx, resolve_fn, jsUndefined(), 1, @ptrCast(&rargs[0])) };
    if (jsIsException(rr)) swClearExc(ctx) else JS_FreeValue(ctx, rr);
    return jsUndefined();
}

@c fn qjs_sw_pending_unreg_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const reg = unsafe { func_data[0] };
    const unreg_fn = unsafe { JS_GetPropertyStr(ctx, reg, "unregister") };
    if (!jsIsException(unreg_fn) && JS_IsFunction(ctx, unreg_fn)) {
        let empty: [1]JSValue = [jsUndefined()];
        const ur = JS_Call(ctx, unreg_fn, reg, 0, unsafe { @ptrCast(&empty[0]) });
        if (jsIsException(ur)) swClearExc(ctx) else JS_FreeValue(ctx, ur);
    }
    if (jsIsException(unreg_fn)) swClearExc(ctx) else JS_FreeValue(ctx, unreg_fn);
    return jsUndefined();
}

// ============================================================================
// 4. VisualViewport
// ============================================================================

@c fn qjs_vv_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_vv_get_zero(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsInt(0);
}

// ============================================================================
// 4b. BarProp
// ============================================================================

@c fn qjs_bar_prop_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

// ============================================================================
// 4c. External
// ============================================================================

@c fn qjs_external_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_external_add_search_provider(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!webidlCheckBrand(ctx, this_val, g_external_class_id)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsUndefined();
}

@c fn qjs_external_is_search_provider_installed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!webidlCheckBrand(ctx, this_val, g_external_class_id)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsUndefined();
}

@c fn qjs_bar_prop_get_visible(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_bar_prop_class_id) == null) return jsException();
    return jsBool(true);
}

fn wmSameObj(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

fn wmCheckGlobalThis(ctx: *JSContext, this_val: JSValue): bool {
    if (jsIsUndefined(this_val) || jsIsNull(this_val)) return true;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (wmSameObj(this_val, g)) return true;
    const gt = unsafe { JS_GetPropertyStr(ctx, g, "globalThis") };
    defer JS_FreeValue(ctx, gt);
    if (gt.tag == JS_TAG_OBJECT && !jsIsNull(gt) && wmSameObj(this_val, gt)) return true;
    const win = unsafe { JS_GetPropertyStr(ctx, g, "window") };
    defer JS_FreeValue(ctx, win);
    if (win.tag == JS_TAG_OBJECT && !jsIsNull(win) && wmSameObj(this_val, win)) return true;
    return false;
}

@c fn qjs_bar_prop_return_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc; * = argv; * = magic;
    if (!wmCheckGlobalThis(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return unsafe { JS_DupValue(ctx, func_data[0]) };
}

@c fn qjs_bar_prop_set_replaceable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = func_data;
    if (!wmCheckGlobalThis(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const target = if (jsIsUndefined(this_val) || jsIsNull(this_val)) JS_GetGlobalObject(ctx) else JS_DupValue(ctx, this_val);
    defer JS_FreeValue(ctx, target);
    const val = if (argc >= 1) unsafe { JS_DupValue(ctx, argv[0]) } else jsUndefined();
    const bp_names: [8][:0]const u8 = [
        "locationbar", "menubar", "personalbar",
        "scrollbars", "statusbar", "toolbar",
        "external", "navigation",
    ];
    if (magic < 0 || magic >= 8) {
        JS_FreeValue(ctx, val);
        return jsUndefined();
    }
    const atom = unsafe { JS_NewAtom(ctx, bp_names[@as(usize, @intCast(magic))].ptr) };
    defer JS_FreeAtom(ctx, atom);
    const rc = unsafe { JS_DefinePropertyValue(ctx, target, atom, val, JS_PROP_C_W_E) };
    if (rc < 0) return jsException();
    return jsUndefined();
}

fn wmReadGlobalF64(ctx: *JSContext, prop: [*:0]const u8, fallback: f64): f64 {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const v = unsafe { JS_GetPropertyStr(ctx, g, prop) };
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v) || jsIsException(v)) return fallback;
    let out: f64 = 0.0;
    if (unsafe { JS_ToFloat64(ctx, &out, v) } != 0) return fallback;
    if (std.math.isNan(out)) return fallback;
    return out;
}

fn wmReadClampedScrollY(ctx: *JSContext): f64 {
    let sy = wmReadGlobalF64(ctx, "scrollY", 0.0);
    if (sy < 0.0) sy = 0.0;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    if (jsIsException(doc)) {
        swClearExc(ctx);
        return sy;
    }
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT || jsIsNull(doc)) return sy;
    const de = unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") };
    if (jsIsException(de)) {
        swClearExc(ctx);
        return sy;
    }
    defer JS_FreeValue(ctx, de);
    if (de.tag != JS_TAG_OBJECT || jsIsNull(de)) return sy;
    const sh_v = unsafe { JS_GetPropertyStr(ctx, de, "scrollHeight") };
    if (jsIsException(sh_v)) {
        swClearExc(ctx);
        return sy;
    }
    defer JS_FreeValue(ctx, sh_v);
    let sh: f64 = 0.0;
    if (unsafe { JS_ToFloat64(ctx, &sh, sh_v) } != 0 || std.math.isNan(sh) || sh <= 0.0) {
        return sy;
    }
    const ih = wmReadGlobalF64(ctx, "innerHeight", 0.0);
    const max_scroll = if (sh > ih) sh - ih else 0.0;
    if (sy > max_scroll) {
        sy = max_scroll;
        unsafe { * = JS_SetPropertyStr(ctx, g, "scrollY", jsFloat(sy)); }
    }
    return sy;
}

@c fn qjs_vv_get_page_left(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return jsFloat(wmReadGlobalF64(ctx, "scrollX", 0.0));
}

@c fn qjs_vv_get_page_top(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return jsFloat(wmReadClampedScrollY(ctx));
}

@c fn qjs_vv_get_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const w = wmReadGlobalF64(ctx, "innerWidth", 1920.0);
    return jsFloat(if (w == 0.0) 1920.0 else w);
}

@c fn qjs_vv_get_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const h = wmReadGlobalF64(ctx, "innerHeight", 1080.0);
    return jsFloat(if (h == 0.0) 1080.0 else h);
}

fn wmParseViewportScaleFromContent(raw: []const u8): f64 {
    let has_init = false;
    let init_s: f64 = 1.0;
    let has_min = false;
    let min_s: f64 = 1.0;
    let has_max = false;
    let max_s: f64 = 1.0;

    let i: usize = 0;
    while (i < raw.len) {
        while (i < raw.len && (raw[i] == ',' || raw[i] == ';' || raw[i] == ' ' || raw[i] == '\t' || raw[i] == '\r' || raw[i] == '\n')) : (i += 1) {}
        if (i >= raw.len) break;
        const start = i;
        while (i < raw.len && raw[i] != ',' && raw[i] != ';' && raw[i] != ' ' && raw[i] != '\t' && raw[i] != '\r' && raw[i] != '\n') : (i += 1) {}
        const tok = raw[start..i];
        if (eq_pos := std.mem.indexOfScalar(u8, tok, '=')) {
            const k = std.mem.trim(u8, tok[0..eq_pos], " \t");
            const v_str = std.mem.trim(u8, tok[eq_pos + 1 ..], " \t");
            const v = std.fmt.parseFloat(f64, v_str) catch continue;
            if (!std.math.isFinite(v) || v <= 0.0) continue;
            if (std.ascii.eqlIgnoreCase(k, "initial-scale")) {
                has_init = true;
                init_s = v;
            } else if (std.ascii.eqlIgnoreCase(k, "minimum-scale")) {
                has_min = true;
                min_s = v;
            } else if (std.ascii.eqlIgnoreCase(k, "maximum-scale")) {
                has_max = true;
                max_s = v;
            }
        }
    }
    if (has_min && has_max && max_s < min_s) max_s = min_s;
    let s = if (has_init) init_s else 1.0;
    if (has_max && s > max_s) s = max_s;
    if (has_min && s < min_s) s = min_s;
    return s;
}

@c fn qjs_vv_get_scale(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    if (jsIsUndefined(doc) || jsIsNull(doc) || doc.tag != JS_TAG_OBJECT) return jsFloat(1.0);
    const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
    defer JS_FreeValue(ctx, qsa);
    if (!JS_IsFunction(ctx, qsa)) return jsFloat(1.0);
    let sel_arg: [1]JSValue = [jsNewString(ctx, "meta[name]")];
    defer JS_FreeValue(ctx, sel_arg[0]);
    const metas = JS_Call(ctx, qsa, doc, 1, unsafe { @ptrCast(&sel_arg[0]) });
    if (jsIsException(metas) || jsIsUndefined(metas) || jsIsNull(metas)) {
        JS_FreeValue(ctx, metas);
        return jsFloat(1.0);
    }
    defer JS_FreeValue(ctx, metas);
    const len_v = unsafe { JS_GetPropertyStr(ctx, metas, "length") };
    let count: f64 = 0.0;
    * = unsafe { JS_ToFloat64(ctx, &count, len_v) };
    JS_FreeValue(ctx, len_v);
    let idx: i64 = @intFromFloat(count);
    while (idx > 0) {
        idx -= 1;
        const meta = unsafe { JS_GetPropertyStr(ctx, metas, "item") };
        let meta_el = jsUndefined();
        if (JS_IsFunction(ctx, meta)) {
            let iarg: [1]JSValue = [jsInt(@intCast(idx))];
            meta_el = JS_Call(ctx, meta, metas, 1, unsafe { @ptrCast(&iarg[0]) });
        }
        JS_FreeValue(ctx, meta);
        if (jsIsUndefined(meta_el) || jsIsNull(meta_el) || jsIsException(meta_el)) {
            JS_FreeValue(ctx, meta_el);
            continue;
        }
        const get_attr = unsafe { JS_GetPropertyStr(ctx, meta_el, "getAttribute") };
        if (JS_IsFunction(ctx, get_attr)) {
            let n_arg: [1]JSValue = [jsNewString(ctx, "name")];
            const n_val = JS_Call(ctx, get_attr, meta_el, 1, unsafe { @ptrCast(&n_arg[0]) });
            JS_FreeValue(ctx, n_arg[0]);
            let n_len: usize = 0;
            const n_ptr = wmToStringSlice(ctx, n_val, &n_len);
            const is_vp = if (n_ptr != null) std.ascii.eqlIgnoreCase(std.mem.trim(u8, unsafe { n_ptr.?[0..n_len] }, " \t\r\n"), "viewport") else false;
            if (n_ptr != null) JS_FreeCString(ctx, n_ptr);
            JS_FreeValue(ctx, n_val);
            if (is_vp) {
                let c_arg: [1]JSValue = [jsNewString(ctx, "content")];
                const c_val = JS_Call(ctx, get_attr, meta_el, 1, unsafe { @ptrCast(&c_arg[0]) });
                JS_FreeValue(ctx, c_arg[0]);
                let c_len: usize = 0;
                const c_ptr = wmToStringSlice(ctx, c_val, &c_len);
                const scale = if (c_ptr != null) wmParseViewportScaleFromContent(unsafe { c_ptr.?[0..c_len] }) else 1.0;
                if (c_ptr != null) JS_FreeCString(ctx, c_ptr);
                JS_FreeValue(ctx, c_val);
                JS_FreeValue(ctx, get_attr);
                JS_FreeValue(ctx, meta_el);
                return jsFloat(scale);
            }
        }
        JS_FreeValue(ctx, get_attr);
        JS_FreeValue(ctx, meta_el);
    }
    return jsFloat(1.0);
}

// ============================================================================
// 5. VTTRegion
// ============================================================================

struct VTTRegionData {
    width: f64;
    region_anchor_x: f64;
    region_anchor_y: f64;
    viewport_anchor_x: f64;
    viewport_anchor_y: f64;
    lines: u32;
    scroll_up: bool;
}

@c fn qjs_vtt_region_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_vtt_region_class_id)) {
        const data = unsafe { @as(*VTTRegionData, @ptrCast(ptr)) };
        // QuickJS GC finalizer releases opaque VTTRegionData.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_vtt_region_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const obj = JS_NewObjectClass(ctx, g_vtt_region_class_id);
    if (jsIsException(obj)) return obj;
    // QuickJS opaque state object; released in qjs_vtt_region_finalizer.
    let data = unsafe { std.heap.c_allocator.create(VTTRegionData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = VTTRegionData{
        width: 100.0,
        region_anchor_x: 0.0,
        region_anchor_y: 100.0,
        viewport_anchor_x: 0.0,
        viewport_anchor_y: 100.0,
        lines: 3,
        scroll_up: false,
    };
    * = JS_SetOpaque(obj, data);
    unsafe { * = JS_SetPropertyStr(ctx, obj, "id", jsNewString(ctx, "")); }
    return obj;
}

fn vttGetPct(ctx: *JSContext, this_val: JSValue, slot: i32): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_vtt_region_class_id) ?? return jsException();
    const d = unsafe { @as(*VTTRegionData, @ptrCast(ptr)) };
    if (slot == 0) return jsFloat(d.width);
    if (slot == 1) return jsFloat(d.region_anchor_x);
    if (slot == 2) return jsFloat(d.region_anchor_y);
    if (slot == 3) return jsFloat(d.viewport_anchor_x);
    return jsFloat(d.viewport_anchor_y);
}

fn vttSetPct(ctx: *JSContext, this_val: JSValue, val: JSValue, slot: i32): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_vtt_region_class_id) ?? return jsException();
    let d = unsafe { @as(*VTTRegionData, @ptrCast(ptr)) };
    let n: f64 = 0.0;
    if (unsafe { JS_ToFloat64(ctx, &n, val) } != 0) return jsException();
    if (!std.math.isFinite(n)) return webidlThrowTypeError(ctx, "The provided double value is non-finite.");
    if (n < 0.0 || n > 100.0) return webidlThrowDOMException(ctx, "Value must be between 0 and 100.", "IndexSizeError");
    if (slot == 0) d.width = n else if (slot == 1) d.region_anchor_x = n else if (slot == 2) d.region_anchor_y = n else if (slot == 3) d.viewport_anchor_x = n else d.viewport_anchor_y = n;
    return jsUndefined();
}

@c fn qjs_vtt_get_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return vttGetPct(ctx, this_val, 0); }
@c fn qjs_vtt_set_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return vttSetPct(ctx, this_val, wmGetArg(argc, argv, 0), 0); }
@c fn qjs_vtt_get_rax(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return vttGetPct(ctx, this_val, 1); }
@c fn qjs_vtt_set_rax(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return vttSetPct(ctx, this_val, wmGetArg(argc, argv, 0), 1); }
@c fn qjs_vtt_get_ray(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return vttGetPct(ctx, this_val, 2); }
@c fn qjs_vtt_set_ray(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return vttSetPct(ctx, this_val, wmGetArg(argc, argv, 0), 2); }
@c fn qjs_vtt_get_vax(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return vttGetPct(ctx, this_val, 3); }
@c fn qjs_vtt_set_vax(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return vttSetPct(ctx, this_val, wmGetArg(argc, argv, 0), 3); }
@c fn qjs_vtt_get_vay(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { * = argc; * = argv; return vttGetPct(ctx, this_val, 4); }
@c fn qjs_vtt_set_vay(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue { return vttSetPct(ctx, this_val, wmGetArg(argc, argv, 0), 4); }

@c fn qjs_vtt_get_lines(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_vtt_region_class_id) ?? return jsException();
    const d = unsafe { @as(*VTTRegionData, @ptrCast(ptr)) };
    return jsFloat(@floatFromInt(d.lines));
}

@c fn qjs_vtt_set_lines(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_vtt_region_class_id) ?? return jsException();
    let d = unsafe { @as(*VTTRegionData, @ptrCast(ptr)) };
    let n: f64 = 0.0;
    if (unsafe { JS_ToFloat64(ctx, &n, wmGetArg(argc, argv, 0)) } != 0) return jsException();
    if (!std.math.isFinite(n)) {
        d.lines = 0;
    } else {
        const iv: i64 = @intFromFloat(@trunc(n));
        d.lines = @truncate(@as(u64, @bitCast(iv)));
    }
    return jsUndefined();
}

@c fn qjs_vtt_get_scroll(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_vtt_region_class_id) ?? return jsException();
    const d = unsafe { @as(*VTTRegionData, @ptrCast(ptr)) };
    return jsNewString(ctx, if (d.scroll_up) "up" else "");
}

@c fn qjs_vtt_set_scroll(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_vtt_region_class_id) ?? return jsException();
    let d = unsafe { @as(*VTTRegionData, @ptrCast(ptr)) };
    let len: usize = 0;
    const s_ptr = wmToStringSlice(ctx, wmGetArg(argc, argv, 0), &len);
    if (s_ptr == null) return jsException();
    defer JS_FreeCString(ctx, s_ptr);
    const s = unsafe { s_ptr.?[0..len] };
    if (s.len == 0) d.scroll_up = false else if (std.mem.eql(u8, s, "up")) d.scroll_up = true;
    return jsUndefined();
}

// ============================================================================
// 6. NavigateEvent & Navigation
// ============================================================================

@c fn qjs_nav_dest_get_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsUndefined();
}

@c fn qjs_nav_noop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsUndefined();
}

@c fn qjs_navigate_event_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const type_val = wmGetArg(argc, argv, 0);
    const init_val = wmGetArg(argc, argv, 1);

    if (argc < 2 || init_val.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to construct 'NavigateEvent': 2 arguments required, and the second argument must be an object.");
    }
    const dest = unsafe { JS_GetPropertyStr(ctx, init_val, "destination") };
    if (jsIsException(dest)) return dest;
    if (dest.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, dest);
        return webidlThrowTypeError(ctx, "Failed to construct 'NavigateEvent': Failed to read the 'destination' property from 'NavigateEventInit': Required member is undefined or not an object.");
    }
    const sig = unsafe { JS_GetPropertyStr(ctx, init_val, "signal") };
    if (jsIsException(sig)) {
        JS_FreeValue(ctx, dest);
        return sig;
    }
    if (sig.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, dest);
        JS_FreeValue(ctx, sig);
        return webidlThrowTypeError(ctx, "Failed to construct 'NavigateEvent': Failed to read the 'signal' property from 'NavigateEventInit': Required member is undefined or not an object.");
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);

    const cv = unsafe { JS_GetPropertyStr(ctx, init_val, "cancelable") };
    const cancelable = jsToBool(ctx, cv);
    JS_FreeValue(ctx, cv);

    const ev_init = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, ev_init, "bubbles", jsBool(false));
        * = JS_SetPropertyStr(ctx, ev_init, "cancelable", jsBool(cancelable));
        * = JS_SetPropertyStr(ctx, ev_init, "composed", jsBool(false));
    }
    defer JS_FreeValue(ctx, ev_init);

    let obj = JS_NewObjectClass(ctx, g_navigate_event_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, dest);
        JS_FreeValue(ctx, sig);
        return obj;
    }
    if (JS_IsFunction(ctx, ev_ctor)) {
        let ev_args: [2]JSValue = [type_val, ev_init];
        const r = JS_Call(ctx, ev_ctor, obj, 2, unsafe { @ptrCast(&ev_args[0]) });
        JS_FreeValue(ctx, r);
    }

    let nav_type = jsNewString(ctx, "push");
    let can_intercept = false;
    let user_initiated = false;
    let hash_change = false;
    let form_data = jsNull();
    let dl_req = jsNull();
    let info = jsUndefined();
    let has_ua_vt = false;
    let source_el = jsNull();

    const nt = unsafe { JS_GetPropertyStr(ctx, init_val, "navigationType") };
    if (jsToBool(ctx, nt)) {
        JS_FreeValue(ctx, nav_type);
        nav_type = nt;
    } else JS_FreeValue(ctx, nt);
    const ci = unsafe { JS_GetPropertyStr(ctx, init_val, "canIntercept") };
    can_intercept = jsToBool(ctx, ci);
    JS_FreeValue(ctx, ci);
    const ui = unsafe { JS_GetPropertyStr(ctx, init_val, "userInitiated") };
    user_initiated = jsToBool(ctx, ui);
    JS_FreeValue(ctx, ui);
    const hc = unsafe { JS_GetPropertyStr(ctx, init_val, "hashChange") };
    hash_change = jsToBool(ctx, hc);
    JS_FreeValue(ctx, hc);
    const fd = unsafe { JS_GetPropertyStr(ctx, init_val, "formData") };
    if (!jsIsUndefined(fd)) { JS_FreeValue(ctx, form_data); form_data = fd; } else JS_FreeValue(ctx, fd);
    const dr = unsafe { JS_GetPropertyStr(ctx, init_val, "downloadRequest") };
    if (!jsIsUndefined(dr)) { JS_FreeValue(ctx, dl_req); dl_req = dr; } else JS_FreeValue(ctx, dr);
    info = unsafe { JS_GetPropertyStr(ctx, init_val, "info") };
    const hvt = unsafe { JS_GetPropertyStr(ctx, init_val, "hasUAVisualTransition") };
    has_ua_vt = jsToBool(ctx, hvt);
    JS_FreeValue(ctx, hvt);
    const se = unsafe { JS_GetPropertyStr(ctx, init_val, "sourceElement") };
    if (!jsIsUndefined(se)) {
        JS_FreeValue(ctx, source_el);
        source_el = se;
    } else {
        JS_FreeValue(ctx, se);
        const g_se = JS_GetGlobalObject(ctx);
        const pending_se = unsafe { JS_GetPropertyStr(ctx, g_se, "__capsurf_nav_source_element") };
        if (!jsIsException(pending_se) && pending_se.tag == JS_TAG_OBJECT) {
            JS_FreeValue(ctx, source_el);
            source_el = pending_se;
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, g_se, "__capsurf_nav_source_element", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
        } else {
            if (jsIsException(pending_se)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, pending_se);
        }
        JS_FreeValue(ctx, g_se);
    }

    unsafe {
        JS_SetOpaque(obj, @ptrFromInt(1));
        * = JS_DefinePropertyValueStr(ctx, obj, "__ne_navigationType", nav_type, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__ne_destination", dest, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__ne_canIntercept", jsBool(can_intercept), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__ne_userInitiated", jsBool(user_initiated), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__ne_hashChange", jsBool(hash_change), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__ne_signal", sig, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__ne_formData", form_data, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__ne_downloadRequest", dl_req, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__ne_info", info, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__ne_hasUAVisualTransition", jsBool(has_ua_vt), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__ne_sourceElement", source_el, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "_intercepted", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "_interceptHandlers", JS_NewArray(ctx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "_precommitHandlers", JS_NewArray(ctx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "_deferPageSwap", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "_deferPageSwapHandlers", JS_NewArray(ctx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "_deferRestoreCallbacks", JS_NewArray(ctx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    return obj;
}

fn navEvGetProp(ctx: *JSContext, this_val: JSValue, key: [*:0]const u8, fallback: JSValue): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_navigate_event_class_id) == null) {
        JS_FreeValue(ctx, fallback);
        return jsException();
    }
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, key) };
    if (jsIsUndefined(v) || jsIsException(v)) {
        if (jsIsException(v)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, v);
        return fallback;
    }
    JS_FreeValue(ctx, fallback);
    return v;
}

@c fn qjs_ne_get_navigation_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navEvGetProp(ctx, this_val, "__ne_navigationType", jsNewString(ctx, "push"));
}

@c fn qjs_ne_get_destination(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navEvGetProp(ctx, this_val, "__ne_destination", jsNull());
}

@c fn qjs_ne_get_can_intercept(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navEvGetProp(ctx, this_val, "__ne_canIntercept", jsBool(false));
}

@c fn qjs_ne_get_user_initiated(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navEvGetProp(ctx, this_val, "__ne_userInitiated", jsBool(false));
}

@c fn qjs_ne_get_hash_change(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navEvGetProp(ctx, this_val, "__ne_hashChange", jsBool(false));
}

@c fn qjs_ne_get_signal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navEvGetProp(ctx, this_val, "__ne_signal", jsNull());
}

@c fn qjs_ne_get_form_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navEvGetProp(ctx, this_val, "__ne_formData", jsNull());
}

@c fn qjs_ne_get_download_request(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navEvGetProp(ctx, this_val, "__ne_downloadRequest", jsNull());
}

@c fn qjs_ne_get_info(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigate_event_class_id) == null) return jsException();
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "__ne_info") };
    if (jsIsException(v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    return v;
}

@c fn qjs_ne_get_has_ua_visual_transition(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navEvGetProp(ctx, this_val, "__ne_hasUAVisualTransition", jsBool(false));
}

@c fn qjs_ne_get_source_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navEvGetProp(ctx, this_val, "__ne_sourceElement", jsNull());
}

@c fn qjs_navigate_event_scroll(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigate_event_class_id) == null) return jsException();
    const trusted_v = unsafe { JS_GetPropertyStr(ctx, this_val, "__nav_trusted") };
    const is_trusted = jsToBool(ctx, trusted_v);
    JS_FreeValue(ctx, trusted_v);
    if (!is_trusted) {
        return webidlThrowDOMException(ctx, "Failed to execute 'scroll' on 'NavigateEvent': Cannot scroll on a synthetic NavigateEvent.", "SecurityError");
    }
    const ic_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_intercepted") };
    const is_intercepted = jsToBool(ctx, ic_v);
    JS_FreeValue(ctx, ic_v);
    if (!is_intercepted) {
        return webidlThrowDOMException(ctx, "Failed to execute 'scroll' on 'NavigateEvent': Cannot scroll on a NavigateEvent that was not intercepted.", "InvalidStateError");
    }
    const dp_v = unsafe { JS_GetPropertyStr(ctx, this_val, "defaultPrevented") };
    const is_dp = jsToBool(ctx, dp_v);
    JS_FreeValue(ctx, dp_v);
    if (is_dp) {
        return webidlThrowDOMException(ctx, "Failed to execute 'scroll' on 'NavigateEvent': The event has already been canceled.", "InvalidStateError");
    }
    const sc_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_scrollCalled") };
    const already_called = jsToBool(ctx, sc_v);
    JS_FreeValue(ctx, sc_v);
    if (already_called) {
        return webidlThrowDOMException(ctx, "Failed to execute 'scroll' on 'NavigateEvent': scroll() has already been called.", "InvalidStateError");
    }
    const owner = unsafe { JS_GetPropertyStr(ctx, this_val, "__nav_owner") };
    defer JS_FreeValue(ctx, owner);
    if (owner.tag != JS_TAG_OBJECT || navIsDetached(ctx, owner)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'scroll' on 'NavigateEvent': Cannot scroll in a detached window.", "InvalidStateError");
    }
    const tr_v = unsafe { JS_GetPropertyStr(ctx, owner, "__nav_transition") };
    const has_transition = tr_v.tag == JS_TAG_OBJECT;
    JS_FreeValue(ctx, tr_v);
    const pc_v = unsafe { JS_GetPropertyStr(ctx, this_val, "__nav_in_precommit") };
    const in_precommit = jsToBool(ctx, pc_v);
    JS_FreeValue(ctx, pc_v);
    if (in_precommit) {
        return webidlThrowDOMException(ctx, "Failed to execute 'scroll' on 'NavigateEvent': Cannot scroll in a precommit handler.", "InvalidStateError");
    }
    const ongoing_ev = unsafe { JS_GetPropertyStr(ctx, owner, "__nav_ongoing_ev") };
    const is_ongoing = ongoing_ev.tag == JS_TAG_OBJECT && ongoing_ev.u.uint64 == this_val.u.uint64;
    JS_FreeValue(ctx, ongoing_ev);
    if (!has_transition || !is_ongoing) {
        return webidlThrowDOMException(ctx, "Failed to execute 'scroll' on 'NavigateEvent': The navigation transition is not active.", "InvalidStateError");
    }
    unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, "_scrollCalled", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    let target_url = jsUndefined();
    const dest = unsafe { JS_GetPropertyStr(ctx, this_val, "__ne_destination") };
    if (dest.tag == JS_TAG_OBJECT) {
        target_url = unsafe { JS_GetPropertyStr(ctx, dest, "__nd_url") };
    }
    JS_FreeValue(ctx, dest);
    defer JS_FreeValue(ctx, target_url);
    navDoScroll(ctx, owner, target_url);
    return jsUndefined();
}

@c fn qjs_navigate_event_intercept(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_navigate_event_class_id) == null) return jsException();
    const trusted_v = unsafe { JS_GetPropertyStr(ctx, this_val, "__nav_trusted") };
    const is_trusted = jsToBool(ctx, trusted_v);
    JS_FreeValue(ctx, trusted_v);
    if (!is_trusted) {
        return webidlThrowDOMException(ctx, "Failed to execute 'intercept' on 'NavigateEvent': intercept() may only be called on trusted NavigateEvent instances.", "SecurityError");
    }
    const owner = unsafe { JS_GetPropertyStr(ctx, this_val, "__nav_owner") };
    const owner_detached = (owner.tag == JS_TAG_OBJECT) && navIsDetached(ctx, owner);
    JS_FreeValue(ctx, owner);
    if (owner_detached) {
        return webidlThrowDOMException(ctx, "Failed to execute 'intercept' on 'NavigateEvent': Cannot intercept navigation in a detached window.", "InvalidStateError");
    }
    const ci = unsafe { JS_GetPropertyStr(ctx, this_val, "__ne_canIntercept") };
    const can_i = jsToBool(ctx, ci);
    JS_FreeValue(ctx, ci);
    if (!can_i) {
        return webidlThrowDOMException(ctx, "Failed to execute 'intercept' on 'NavigateEvent': Cannot intercept cross-origin navigation.", "SecurityError");
    }
    const disp_v = unsafe { JS_GetPropertyStr(ctx, this_val, "__nav_dispatching") };
    const is_dispatching = jsToBool(ctx, disp_v);
    JS_FreeValue(ctx, disp_v);
    if (!is_dispatching) {
        return webidlThrowDOMException(ctx, "Failed to execute 'intercept' on 'NavigateEvent': intercept() may only be called while the NavigateEvent is being dispatched.", "InvalidStateError");
    }
    const opts = wmGetArg(argc, argv, 0);
    let handler_val = jsUndefined();
    defer JS_FreeValue(ctx, handler_val);
    let precommit_val = jsUndefined();
    defer JS_FreeValue(ctx, precommit_val);
    let focus_reset_manual: i32 = -1; // -1 = unset, 0 = after-transition, 1 = manual
    let scroll_manual: i32 = -1; // -1 = unset, 0 = after-transition, 1 = manual
    if (opts.tag == JS_TAG_OBJECT) {
        const fr = unsafe { JS_GetPropertyStr(ctx, opts, "focusReset") };
        if (jsIsException(fr)) return fr;
        if (!jsIsUndefined(fr)) {
            let fr_len: usize = 0;
            const fr_ptr = wmToStringSlice(ctx, fr, &fr_len);
            JS_FreeValue(ctx, fr);
            if (fr_ptr == null) return jsException();
            const fr_s = unsafe { fr_ptr.?[0..fr_len] };
            const is_after = std.mem.eql(u8, fr_s, "after-transition");
            const is_manual = std.mem.eql(u8, fr_s, "manual");
            JS_FreeCString(ctx, fr_ptr);
            if (!is_after && !is_manual) {
                return webidlThrowTypeError(ctx, "Failed to execute 'intercept' on 'NavigateEvent': Failed to read the 'focusReset' property from 'NavigationInterceptOptions': The provided value is not a valid enum value of type NavigationFocusReset.");
            }
            focus_reset_manual = if (is_manual) 1 else 0;
        } else {
            JS_FreeValue(ctx, fr);
        }
        const sc = unsafe { JS_GetPropertyStr(ctx, opts, "scroll") };
        if (jsIsException(sc)) return sc;
        if (!jsIsUndefined(sc)) {
            let sc_len: usize = 0;
            const sc_ptr = wmToStringSlice(ctx, sc, &sc_len);
            JS_FreeValue(ctx, sc);
            if (sc_ptr == null) return jsException();
            const sc_s = unsafe { sc_ptr.?[0..sc_len] };
            const is_sc_after = std.mem.eql(u8, sc_s, "after-transition");
            const is_sc_manual = std.mem.eql(u8, sc_s, "manual");
            JS_FreeCString(ctx, sc_ptr);
            if (!is_sc_after && !is_sc_manual) {
                return webidlThrowTypeError(ctx, "Failed to execute 'intercept' on 'NavigateEvent': Failed to read the 'scroll' property from 'NavigationInterceptOptions': The provided value is not a valid enum value of type NavigationScrollBehavior.");
            }
            scroll_manual = if (is_sc_manual) 1 else 0;
        } else {
            JS_FreeValue(ctx, sc);
        }
        const h = unsafe { JS_GetPropertyStr(ctx, opts, "handler") };
        if (jsIsException(h)) return h;
        if (!jsIsUndefined(h)) {
            if (!JS_IsFunction(ctx, h)) {
                JS_FreeValue(ctx, h);
                return webidlThrowTypeError(ctx, "Failed to execute 'intercept' on 'NavigateEvent': Failed to read the 'handler' property from 'NavigationInterceptOptions': The provided value is not of type 'Function'.");
            }
            handler_val = h;
        } else {
            JS_FreeValue(ctx, h);
        }
        const pc = unsafe { JS_GetPropertyStr(ctx, opts, "precommitHandler") };
        if (jsIsException(pc)) return pc;
        if (!jsIsUndefined(pc)) {
            if (!JS_IsFunction(ctx, pc)) {
                JS_FreeValue(ctx, pc);
                return webidlThrowTypeError(ctx, "Failed to execute 'intercept' on 'NavigateEvent': Failed to read the 'precommitHandler' property from 'NavigationInterceptOptions': The provided value is not of type 'Function'.");
            }
            const c_v = unsafe { JS_GetPropertyStr(ctx, this_val, "cancelable") };
            const is_cancelable = jsToBool(ctx, c_v);
            JS_FreeValue(ctx, c_v);
            if (!is_cancelable) {
                JS_FreeValue(ctx, pc);
                return webidlThrowDOMException(ctx, "Failed to execute 'intercept' on 'NavigateEvent': Cannot use precommitHandler on a non-cancelable NavigateEvent.", "InvalidStateError");
            }
            precommit_val = pc;
        } else {
            JS_FreeValue(ctx, pc);
        }
    }
    const dp = unsafe { JS_GetPropertyStr(ctx, this_val, "defaultPrevented") };
    const def_p = jsToBool(ctx, dp);
    JS_FreeValue(ctx, dp);
    if (def_p) {
        return webidlThrowDOMException(ctx, "Failed to execute 'intercept' on 'NavigateEvent': The event has already been canceled.", "InvalidStateError");
    }
    unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, "_intercepted", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    if (focus_reset_manual >= 0) {
        const fr_val = if (focus_reset_manual == 1) jsNewString(ctx, "manual") else jsNewString(ctx, "after-transition");
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, "_focusReset", fr_val, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
    if (scroll_manual >= 0) {
        const sc_val = if (scroll_manual == 1) jsNewString(ctx, "manual") else jsNewString(ctx, "after-transition");
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, "_scroll", sc_val, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
    if (JS_IsFunction(ctx, handler_val)) {
        const arr = unsafe { JS_GetPropertyStr(ctx, this_val, "_interceptHandlers") };
        const push_fn = unsafe { JS_GetPropertyStr(ctx, arr, "push") };
        if (JS_IsFunction(ctx, push_fn)) {
            let pargs: [1]JSValue = [handler_val];
            const pr = JS_Call(ctx, push_fn, arr, 1, unsafe { @ptrCast(&pargs[0]) });
            JS_FreeValue(ctx, pr);
        }
        JS_FreeValue(ctx, push_fn);
        JS_FreeValue(ctx, arr);
    }
    if (JS_IsFunction(ctx, precommit_val)) {
        const arr = unsafe { JS_GetPropertyStr(ctx, this_val, "_precommitHandlers") };
        const push_fn = unsafe { JS_GetPropertyStr(ctx, arr, "push") };
        if (JS_IsFunction(ctx, push_fn)) {
            let pargs: [1]JSValue = [precommit_val];
            const pr = JS_Call(ctx, push_fn, arr, 1, unsafe { @ptrCast(&pargs[0]) });
            JS_FreeValue(ctx, pr);
        }
        JS_FreeValue(ctx, push_fn);
        JS_FreeValue(ctx, arr);
    }
    return jsUndefined();
}

fn navIsSameDocumentEvent(ctx: *JSContext, ev: JSValue): bool {
    const dest = unsafe { JS_GetPropertyStr(ctx, ev, "__ne_destination") };
    if (jsIsException(dest)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    if (dest.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, dest);
        return false;
    }
    const sd = unsafe { JS_GetPropertyStr(ctx, dest, "__nd_sameDocument") };
    JS_FreeValue(ctx, dest);
    if (jsIsException(sd)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    const same_doc = jsToBool(ctx, sd);
    JS_FreeValue(ctx, sd);
    return same_doc;
}

fn navIsTraverseEvent(ctx: *JSContext, ev: JSValue): bool {
    const nt = unsafe { JS_GetPropertyStr(ctx, ev, "__ne_navigationType") };
    if (jsIsException(nt)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    let nt_len: usize = 0;
    const nt_ptr = wmToStringSlice(ctx, nt, &nt_len);
    JS_FreeValue(ctx, nt);
    if (nt_ptr == null) return false;
    defer JS_FreeCString(ctx, nt_ptr);
    return std.mem.eql(u8, unsafe { nt_ptr.?[0..nt_len] }, "traverse");
}

@c fn qjs_navigate_event_defer_page_swap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_navigate_event_class_id) == null) return jsException();
    const trusted_v = unsafe { JS_GetPropertyStr(ctx, this_val, "__nav_trusted") };
    const is_trusted = jsToBool(ctx, trusted_v);
    JS_FreeValue(ctx, trusted_v);
    if (!is_trusted) {
        return webidlThrowDOMException(ctx, "Failed to execute 'deferPageSwap' on 'NavigateEvent': deferPageSwap() may only be called on trusted NavigateEvent instances.", "SecurityError");
    }
    const owner = unsafe { JS_GetPropertyStr(ctx, this_val, "__nav_owner") };
    const owner_detached = (owner.tag == JS_TAG_OBJECT) && navIsDetached(ctx, owner);
    JS_FreeValue(ctx, owner);
    if (owner_detached) {
        return webidlThrowDOMException(ctx, "Failed to execute 'deferPageSwap' on 'NavigateEvent': Cannot defer navigation in a detached window.", "InvalidStateError");
    }
    const same_doc = navIsSameDocumentEvent(ctx, this_val);
    const is_traverse = navIsTraverseEvent(ctx, this_val);
    const ci = unsafe { JS_GetPropertyStr(ctx, this_val, "__ne_canIntercept") };
    const can_i = jsToBool(ctx, ci);
    JS_FreeValue(ctx, ci);
    if (!can_i || (is_traverse && !same_doc)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'deferPageSwap' on 'NavigateEvent': Cannot defer cross-origin or traverse navigation.", "SecurityError");
    }
    const disp_v = unsafe { JS_GetPropertyStr(ctx, this_val, "__nav_dispatching") };
    const is_dispatching = jsToBool(ctx, disp_v);
    JS_FreeValue(ctx, disp_v);
    if (!is_dispatching) {
        return webidlThrowDOMException(ctx, "Failed to execute 'deferPageSwap' on 'NavigateEvent': deferPageSwap() may only be called while the NavigateEvent is being dispatched.", "InvalidStateError");
    }
    if (same_doc) {
        return webidlThrowDOMException(ctx, "Failed to execute 'deferPageSwap' on 'NavigateEvent': deferPageSwap() is not allowed for same-document navigations.", "InvalidStateError");
    }
    const opts = wmGetArg(argc, argv, 0);
    let handler_val = jsUndefined();
    defer JS_FreeValue(ctx, handler_val);
    if (opts.tag == JS_TAG_OBJECT) {
        const h = unsafe { JS_GetPropertyStr(ctx, opts, "handler") };
        if (jsIsException(h)) return h;
        if (!jsIsUndefined(h)) {
            if (!JS_IsFunction(ctx, h)) {
                JS_FreeValue(ctx, h);
                return webidlThrowTypeError(ctx, "Failed to execute 'deferPageSwap' on 'NavigateEvent': Failed to read the 'handler' property from 'NavigationDeferPageSwapOptions': The provided value is not of type 'Function'.");
            }
            handler_val = h;
        } else {
            JS_FreeValue(ctx, h);
        }
    }
    const dp = unsafe { JS_GetPropertyStr(ctx, this_val, "defaultPrevented") };
    const def_p = jsToBool(ctx, dp);
    JS_FreeValue(ctx, dp);
    if (def_p) {
        return webidlThrowDOMException(ctx, "Failed to execute 'deferPageSwap' on 'NavigateEvent': The event has already been canceled.", "InvalidStateError");
    }
    unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, "_deferPageSwap", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    if (JS_IsFunction(ctx, handler_val)) {
        let arr = unsafe { JS_GetPropertyStr(ctx, this_val, "_deferPageSwapHandlers") };
        if (!JS_IsArray(arr)) {
            JS_FreeValue(ctx, arr);
            arr = JS_NewArray(ctx);
            unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, "_deferPageSwapHandlers", JS_DupValue(ctx, arr), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        }
        const push_fn = unsafe { JS_GetPropertyStr(ctx, arr, "push") };
        if (JS_IsFunction(ctx, push_fn)) {
            let pargs: [1]JSValue = [handler_val];
            const pr = JS_Call(ctx, push_fn, arr, 1, unsafe { @ptrCast(&pargs[0]) });
            JS_FreeValue(ctx, pr);
        }
        JS_FreeValue(ctx, push_fn);
        JS_FreeValue(ctx, arr);
    }
    return jsUndefined();
}

fn navRunDeferRestoreCallbacks(ctx: *JSContext, ev: JSValue) {
    const arr = unsafe { JS_GetPropertyStr(ctx, ev, "_deferRestoreCallbacks") };
    if (jsIsException(arr)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    if (!JS_IsArray(arr)) {
        JS_FreeValue(ctx, arr);
        return;
    }
    defer JS_FreeValue(ctx, arr);
    const len = navGetArrayLen(ctx, arr);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const cb = unsafe { JS_GetPropertyUint32(ctx, arr, i) };
        if (JS_IsFunction(ctx, cb)) {
            let empty_args: [1]JSValue = [jsUndefined()];
            const r = unsafe { JS_Call(ctx, cb, jsUndefined(), 0, @ptrCast(&empty_args[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, cb);
    }
}

@c fn qjs_nav_defer_add_restore_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const cb = wmGetArg(argc, argv, 0);
    if (!JS_IsFunction(ctx, cb)) return jsUndefined();
    const arr = unsafe { func_data[0] };
    if (!JS_IsArray(arr)) return jsUndefined();
    const push_fn = unsafe { JS_GetPropertyStr(ctx, arr, "push") };
    if (JS_IsFunction(ctx, push_fn)) {
        let pargs: [1]JSValue = [cb];
        const pr = unsafe { JS_Call(ctx, push_fn, arr, 1, @ptrCast(&pargs[0])) };
        if (jsIsException(pr)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, pr);
    }
    JS_FreeValue(ctx, push_fn);
    return jsUndefined();
}

fn navGetArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    const lv = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    * = unsafe { JS_ToInt32(ctx, &n, lv) };
    if (n <= 0) return 0;
    return @intCast(n);
}

fn navNextUid(prefix: []const u8, buf: []u8): []const u8 {
    * = prefix;
    const uid = g_nav_next_entry_uid;
    g_nav_next_entry_uid += 1;
    const p1: u32 = @truncate(uid >> 32);
    const p2: u16 = @truncate(uid >> 16);
    const p3: u16 = @truncate(uid & 0x0fff);
    const p4: u16 = @truncate((uid >> 48) & 0x0fff);
    const p5: u64 = uid & 0x0000_ffff_ffff_ffff;
    return std.fmt.bufPrint(buf, "{x:0>8}-{x:0>4}-4{x:0>3}-8{x:0>3}-{x:0>12}", .{ p1, p2, p3, p4, p5 }) catch "00000000-0000-4000-8000-000000000000";
}

fn navGetLocationHrefForNav(ctx: *JSContext, nav_obj: JSValue): JSValue {
    const g = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, g);
    const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
    defer JS_FreeValue(ctx, loc);
    if (loc.tag == JS_TAG_OBJECT) {
        const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        if (!jsIsException(href) && !jsIsUndefined(href) && !jsIsNull(href)) {
            return href;
        }
        if (jsIsException(href)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, href);
    }
    return jsNewString(ctx, "");
}

fn navGetLocationHref(ctx: *JSContext): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
    defer JS_FreeValue(ctx, loc);
    if (loc.tag == JS_TAG_OBJECT) {
        const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        if (!jsIsException(href) && !jsIsUndefined(href) && !jsIsNull(href)) {
            return href;
        }
        if (jsIsException(href)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, href);
    }
    return jsNewString(ctx, "");
}

fn navGetDocId(ctx: *JSContext, entry: JSValue): i32 {
    if (entry.tag != JS_TAG_OBJECT) return 1;
    const v = unsafe { JS_GetPropertyStr(ctx, entry, "__nhe_docId") };
    if (jsIsException(v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return 1;
    }
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return 1;
    let id: i32 = 1;
    * = unsafe { JS_ToInt32(ctx, &id, v) };
    return if (id <= 0) 1 else id;
}

fn navGetCurrentDocId(ctx: *JSContext, nav_obj: JSValue): i32 {
    if (nav_obj.tag != JS_TAG_OBJECT) return 1;
    const v = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_cur_doc_id") };
    if (jsIsException(v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return 1;
    }
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return 1;
    let id: i32 = 1;
    * = unsafe { JS_ToInt32(ctx, &id, v) };
    return if (id <= 0) 1 else id;
}

fn navAllocDocId(ctx: *JSContext, nav_obj: JSValue): i32 {
    if (nav_obj.tag != JS_TAG_OBJECT) return 2;
    let seq: i32 = 1;
    const v = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_doc_seq") };
    if (jsIsException(v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        if (!jsIsUndefined(v) && !jsIsNull(v)) {
            * = unsafe { JS_ToInt32(ctx, &seq, v) };
        }
        JS_FreeValue(ctx, v);
    }
    if (seq <= 0) seq = 1;
    seq += 1;
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_doc_seq", jsInt(seq), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    return seq;
}

fn navUpdateSameDocumentFlags(ctx: *JSContext, entries: JSValue, cur_doc_id: i32) {
    if (!JS_IsArray(entries)) return;
    const len = navGetArrayLen(ctx, entries);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const ent = unsafe { JS_GetPropertyUint32(ctx, entries, i) };
        if (ent.tag == JS_TAG_OBJECT) {
            const is_same = navGetDocId(ctx, ent) == cur_doc_id;
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, ent, "__nhe_sameDocument", jsBool(is_same), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
        }
        JS_FreeValue(ctx, ent);
    }
}

fn navDispatchDispose(ctx: *JSContext, entry: JSValue) {
    if (entry.tag != JS_TAG_OBJECT) return;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return;
    const type_val = jsNewString(ctx, "dispose");
    let cargs: [1]JSValue = [type_val];
    const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 1, @ptrCast(&cargs[0])) };
    JS_FreeValue(ctx, type_val);
    if (jsIsException(ev)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    defer JS_FreeValue(ctx, ev);
    const disp = unsafe { JS_GetPropertyStr(ctx, entry, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp);
    if (JS_IsFunction(ctx, disp)) {
        let dargs: [1]JSValue = [ev];
        const r = unsafe { JS_Call(ctx, disp, entry, 1, @ptrCast(&dargs[0])) };
        if (jsIsException(r)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, r);
        }
    }
}

fn navDispatchDisposeList(ctx: *JSContext, disposed: JSValue) {
    if (!JS_IsArray(disposed)) return;
    const len = navGetArrayLen(ctx, disposed);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const ent = unsafe { JS_GetPropertyUint32(ctx, disposed, i) };
        if (ent.tag == JS_TAG_OBJECT) {
            navDispatchDispose(ctx, ent);
        }
        JS_FreeValue(ctx, ent);
    }
}

fn navIsNoReferrerPolicy(raw: []const u8): bool {
    let found_policy = false;
    let is_no_ref = false;
    let start: usize = 0;
    while (start <= raw.len) {
        let end: usize = start;
        while (end < raw.len && raw[end] != ',') : (end += 1) {}
        const tok = std.mem.trim(u8, raw[start..end], " \t\r\n");
        if (tok.len > 0) {
            if (std.ascii.eqlIgnoreCase(tok, "no-referrer")) {
                found_policy = true;
                is_no_ref = true;
            } else if (std.ascii.eqlIgnoreCase(tok, "no-referrer-when-downgrade") ||
                std.ascii.eqlIgnoreCase(tok, "same-origin") ||
                std.ascii.eqlIgnoreCase(tok, "origin") ||
                std.ascii.eqlIgnoreCase(tok, "strict-origin") ||
                std.ascii.eqlIgnoreCase(tok, "origin-when-cross-origin") ||
                std.ascii.eqlIgnoreCase(tok, "strict-origin-when-cross-origin") ||
                std.ascii.eqlIgnoreCase(tok, "unsafe-url"))
            {
                found_policy = true;
                is_no_ref = false;
            }
        }
        if (end >= raw.len) break;
        start = end + 1;
    }
    return found_policy && is_no_ref;
}

fn navDocHasNoReferrer(ctx: *JSContext, nav_obj: JSValue): bool {
    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    if (jsIsException(realm_g)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    defer JS_FreeValue(ctx, realm_g);
    if (realm_g.tag != JS_TAG_OBJECT) return false;

    let has_meta = false;
    let meta_no_ref = false;
    let doc_rp_no_ref = false;
    let has_doc_rp = false;

    const doc = unsafe { JS_GetPropertyStr(ctx, realm_g, "document") };
    if (jsIsException(doc)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        if (doc.tag == JS_TAG_OBJECT) {
            const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
            if (jsIsException(qsa)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                if (JS_IsFunction(ctx, qsa)) {
                    const sel = jsNewString(ctx, "meta[name=\"referrer\" i]");
                    let qargs: [1]JSValue = [sel];
                    const metas = unsafe { JS_Call(ctx, qsa, doc, 1, @ptrCast(&qargs[0])) };
                    JS_FreeValue(ctx, sel);
                    if (jsIsException(metas)) {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    } else {
                        const mlen = navGetArrayLen(ctx, metas);
                        let mi: u32 = 0;
                        while (mi < mlen) : (mi += 1) {
                            const mel = unsafe { JS_GetPropertyUint32(ctx, metas, mi) };
                            if (mel.tag == JS_TAG_OBJECT) {
                                const ga = unsafe { JS_GetPropertyStr(ctx, mel, "getAttribute") };
                                if (JS_IsFunction(ctx, ga)) {
                                    const cname = jsNewString(ctx, "content");
                                    let gargs: [1]JSValue = [cname];
                                    const cv = unsafe { JS_Call(ctx, ga, mel, 1, @ptrCast(&gargs[0])) };
                                    JS_FreeValue(ctx, cname);
                                    if (!jsIsException(cv) && cv.tag == JS_TAG_STRING) {
                                        let clen: usize = 0;
                                        const cptr = wmToStringSlice(ctx, cv, &clen);
                                        if (cptr != null) {
                                            const cs = unsafe { cptr.?[0..clen] };
                                            const trimmed = std.mem.trim(u8, cs, " \t\r\n");
                                            if (trimmed.len > 0) {
                                                has_meta = true;
                                                meta_no_ref = navIsNoReferrerPolicy(trimmed);
                                            }
                                            JS_FreeCString(ctx, cptr);
                                        }
                                    }
                                    if (jsIsException(cv)) JS_FreeValue(ctx, JS_GetException(ctx));
                                    JS_FreeValue(ctx, cv);
                                }
                                if (jsIsException(ga)) JS_FreeValue(ctx, JS_GetException(ctx));
                                JS_FreeValue(ctx, ga);
                            }
                            JS_FreeValue(ctx, mel);
                        }
                        JS_FreeValue(ctx, metas);
                    }
                }
                JS_FreeValue(ctx, qsa);
            }
            const drp = unsafe { JS_GetPropertyStr(ctx, doc, "_referrerPolicy") };
            if (jsIsException(drp)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                if (drp.tag == JS_TAG_STRING) {
                    let dl: usize = 0;
                    const dp = wmToStringSlice(ctx, drp, &dl);
                    if (dp != null) {
                        const ds = std.mem.trim(u8, unsafe { dp.?[0..dl] }, " \t\r\n");
                        if (ds.len > 0) {
                            has_doc_rp = true;
                            doc_rp_no_ref = navIsNoReferrerPolicy(ds);
                        }
                        JS_FreeCString(ctx, dp);
                    }
                }
                JS_FreeValue(ctx, drp);
            }
        }
        JS_FreeValue(ctx, doc);
    }

    if (has_meta) return meta_no_ref;
    if (has_doc_rp) return doc_rp_no_ref;

    const wrp = unsafe { JS_GetPropertyStr(ctx, realm_g, "__capsurf_referrer_policy") };
    if (jsIsException(wrp)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    defer JS_FreeValue(ctx, wrp);
    if (wrp.tag == JS_TAG_STRING) {
        let wl: usize = 0;
        const wp = wmToStringSlice(ctx, wrp, &wl);
        if (wp != null) {
            const ws = unsafe { wp.?[0..wl] };
            const res = navIsNoReferrerPolicy(ws);
            JS_FreeCString(ctx, wp);
            return res;
        }
    }
    return false;
}

fn navSnapshotDocNoReferrer(ctx: *JSContext, nav_obj: JSValue, entries: JSValue, doc_id: i32) {
    if (!JS_IsArray(entries)) return;
    const is_no_ref = navDocHasNoReferrer(ctx, nav_obj);
    const len = navGetArrayLen(ctx, entries);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const ent = unsafe { JS_GetPropertyUint32(ctx, entries, i) };
        if (ent.tag == JS_TAG_OBJECT && navGetDocId(ctx, ent) == doc_id) {
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, ent, "__nhe_urlCensored", jsBool(is_no_ref), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
        }
        JS_FreeValue(ctx, ent);
    }
}

fn navCreateEntry(ctx: *JSContext, nav_obj: JSValue, url_val: JSValue, key_val: JSValue, id_val: JSValue, idx: i32, same_doc: bool, state_val: JSValue): JSValue {
    const entry = JS_NewObjectClass(ctx, g_nav_history_entry_class_id);
    if (jsIsException(entry)) return entry;
    const g = JS_GetGlobalObject(ctx);
    wmCallEventTargetInit(ctx, g, entry);
    JS_FreeValue(ctx, g);
    const doc_id: i32 = if (same_doc) navGetCurrentDocId(ctx, nav_obj) else navAllocDocId(ctx, nav_obj);
    unsafe {
        JS_SetOpaque(entry, @ptrFromInt(1));
        * = JS_DefinePropertyValueStr(ctx, entry, "__nhe_owner", JS_DupValue(ctx, nav_obj), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, entry, "__nhe_url", JS_DupValue(ctx, url_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, entry, "__nhe_key", JS_DupValue(ctx, key_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, entry, "__nhe_id", JS_DupValue(ctx, id_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, entry, "__nhe_index", jsInt(idx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, entry, "__nhe_sameDocument", jsBool(same_doc), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, entry, "__nhe_docId", jsInt(doc_id), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, entry, "__nhe_urlCensored", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, entry, "__nhe_state", JS_DupValue(ctx, state_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    return entry;
}

fn navCreateDest(ctx: *JSContext, url_val: JSValue, key_val: JSValue, id_val: JSValue, idx: i32, same_doc: bool, state_val: JSValue): JSValue {
    const dest = JS_NewObjectClass(ctx, g_nav_dest_class_id);
    if (jsIsException(dest)) return dest;
    unsafe {
        JS_SetOpaque(dest, @ptrFromInt(1));
        * = JS_DefinePropertyValueStr(ctx, dest, "__nd_url", JS_DupValue(ctx, url_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, dest, "__nd_key", JS_DupValue(ctx, key_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, dest, "__nd_id", JS_DupValue(ctx, id_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, dest, "__nd_index", jsInt(idx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, dest, "__nd_sameDocument", jsBool(same_doc), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, dest, "__nd_state", JS_DupValue(ctx, state_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    return dest;
}

fn navCreateActivation(ctx: *JSContext, entry_val: JSValue, from_val: JSValue, nav_type_val: JSValue): JSValue {
    const obj = JS_NewObjectClass(ctx, g_nav_activation_class_id);
    if (jsIsException(obj)) return obj;
    unsafe {
        JS_SetOpaque(obj, @ptrFromInt(1));
        * = JS_DefinePropertyValueStr(ctx, obj, "__na_entry", JS_DupValue(ctx, entry_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__na_from", JS_DupValue(ctx, from_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__na_navigationType", JS_DupValue(ctx, nav_type_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    return obj;
}

fn navCreateTransition(ctx: *JSContext, nt_val: JSValue, from_entry: JSValue, to_dest: JSValue, committed_p: JSValue, finished_p: JSValue): JSValue {
    const obj = JS_NewObjectClass(ctx, g_nav_transition_class_id);
    if (jsIsException(obj)) return obj;
    // Per HTML spec, navigation.transition.finished is a distinct Promise<undefined>
    // from the return value's finished Promise<NavigationHistoryEntry>.
    let tr_rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const tr_finished = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&tr_rf[0])) };
    const use_distinct = !jsIsException(tr_finished);
    unsafe {
        JS_SetOpaque(obj, @ptrFromInt(1));
        * = JS_DefinePropertyValueStr(ctx, obj, "__nt_navigationType", JS_DupValue(ctx, nt_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__nt_from", JS_DupValue(ctx, from_entry), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__nt_to", JS_DupValue(ctx, to_dest), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__nt_committed", JS_DupValue(ctx, committed_p), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        if (use_distinct) {
            * = JS_DefinePropertyValueStr(ctx, obj, "__nt_finished", tr_finished, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            * = JS_DefinePropertyValueStr(ctx, obj, "__nt_res_finished", tr_rf[0], JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            * = JS_DefinePropertyValueStr(ctx, obj, "__nt_rej_finished", tr_rf[1], JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, tr_rf[0]);
            JS_FreeValue(ctx, tr_rf[1]);
            * = JS_DefinePropertyValueStr(ctx, obj, "__nt_finished", JS_DupValue(ctx, finished_p), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
    }
    return obj;
}

fn navResolveTransitionFinished(ctx: *JSContext, nav_obj: JSValue) {
    const tr = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_transition") };
    if (jsIsException(tr)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    if (tr.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, tr);
        return;
    }
    defer JS_FreeValue(ctx, tr);
    const res_f = unsafe { JS_GetPropertyStr(ctx, tr, "__nt_res_finished") };
    if (jsIsException(res_f)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    defer JS_FreeValue(ctx, res_f);
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, tr, "__nt_res_finished", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, tr, "__nt_rej_finished", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    if (JS_IsFunction(ctx, res_f)) {
        let a: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, res_f, jsUndefined(), 1, @ptrCast(&a[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r);
    }
}

fn navRejectTransitionFinished(ctx: *JSContext, nav_obj: JSValue, err_val: JSValue) {
    const tr = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_transition") };
    if (jsIsException(tr)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    if (tr.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, tr);
        return;
    }
    defer JS_FreeValue(ctx, tr);
    const rej_f = unsafe { JS_GetPropertyStr(ctx, tr, "__nt_rej_finished") };
    if (jsIsException(rej_f)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    defer JS_FreeValue(ctx, rej_f);
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, tr, "__nt_res_finished", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, tr, "__nt_rej_finished", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    if (JS_IsFunction(ctx, rej_f)) {
        let a: [1]JSValue = [err_val];
        const r = unsafe { JS_Call(ctx, rej_f, jsUndefined(), 1, @ptrCast(&a[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r);
    }
}

fn navClearTransition(ctx: *JSContext, nav_obj: JSValue) {
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_transition", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
}

fn navClearOngoing(ctx: *JSContext, nav_obj: JSValue) {
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_ongoing_ev", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_ongoing_state", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_ongoing_reject_finished", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
}

fn navSetOngoing(ctx: *JSContext, nav_obj: JSValue, ev: JSValue, state_obj: JSValue, reject_finished: JSValue) {
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_ongoing_ev", JS_DupValue(ctx, ev), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_ongoing_state", JS_DupValue(ctx, state_obj), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_ongoing_reject_finished", JS_DupValue(ctx, reject_finished), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
}

fn navStateIsFailed(ctx: *JSContext, state_obj: JSValue): bool {
    const done_v = unsafe { JS_GetPropertyStr(ctx, state_obj, "failed") };
    const failed = jsToBool(ctx, done_v);
    JS_FreeValue(ctx, done_v);
    return failed;
}

fn navAbortOngoing(ctx: *JSContext, nav_obj: JSValue) {
    const old_ev = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_ongoing_ev") };
    if (jsIsException(old_ev)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    if (old_ev.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, old_ev);
        return;
    }
    defer JS_FreeValue(ctx, old_ev);

    const old_state = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_ongoing_state") };
    const old_reject_fin = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_ongoing_reject_finished") };
    defer {
        if (jsIsException(old_state)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, old_state);
        }
        if (jsIsException(old_reject_fin)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, old_reject_fin);
        }
    }

    // Clear slots first to prevent re-entrant double-abort.
    navClearOngoing(ctx, nav_obj);

    const disp_v = unsafe { JS_GetPropertyStr(ctx, old_ev, "__nav_dispatching") };
    const is_dispatching = jsToBool(ctx, disp_v);
    JS_FreeValue(ctx, disp_v);
    if (is_dispatching) {
        const pd_fn = unsafe { JS_GetPropertyStr(ctx, old_ev, "preventDefault") };
        if (JS_IsFunction(ctx, pd_fn)) {
            let empty_pd: [1]JSValue = [jsUndefined()];
            const pdr = unsafe { JS_Call(ctx, pd_fn, old_ev, 0, @ptrCast(&empty_pd[0])) };
            if (jsIsException(pdr)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, pdr);
        }
        JS_FreeValue(ctx, pd_fn);
    }

    if (!jsIsException(old_state) && old_state.tag == JS_TAG_OBJECT) {
        unsafe { * = JS_SetPropertyStr(ctx, old_state, "failed", jsBool(true)); }
        const old_ctrl = unsafe { JS_GetPropertyStr(ctx, old_state, "controller") };
        if (jsIsException(old_ctrl)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (old_ctrl.tag == JS_TAG_OBJECT) {
                unsafe { * = JS_SetPropertyStr(ctx, old_ctrl, "_npc_finished", jsBool(true)); }
            }
            JS_FreeValue(ctx, old_ctrl);
        }
    }

    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, realm_g);
    const abort_err = navMakeDOMExceptionInRealm(ctx, realm_g, "Navigation was aborted.", "AbortError");
    defer JS_FreeValue(ctx, abort_err);

    navAbortEventSignal(ctx, old_ev, abort_err);
    navDispatchErrorEvent(ctx, nav_obj, abort_err);
    navRunDeferRestoreCallbacks(ctx, old_ev);
    navRejectTransitionFinished(ctx, nav_obj, abort_err);
    navClearTransition(ctx, nav_obj);

    if (!jsIsException(old_state) && old_state.tag == JS_TAG_OBJECT) {
        const old_rej_c = unsafe { JS_GetPropertyStr(ctx, old_state, "rej_c") };
        if (jsIsException(old_rej_c)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (JS_IsFunction(ctx, old_rej_c)) {
                let ac: [1]JSValue = [abort_err];
                const rc = unsafe { JS_Call(ctx, old_rej_c, jsUndefined(), 1, @ptrCast(&ac[0])) };
                if (jsIsException(rc)) JS_FreeValue(ctx, JS_GetException(ctx));
                JS_FreeValue(ctx, rc);
            }
            JS_FreeValue(ctx, old_rej_c);
        }
    }

    if (!jsIsException(old_reject_fin) && JS_IsFunction(ctx, old_reject_fin)) {
        let a: [1]JSValue = [abort_err];
        const r = unsafe { JS_Call(ctx, old_reject_fin, jsUndefined(), 1, @ptrCast(&a[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r);
    }
}

fn navIsIframeRealm(ctx: *JSContext, realm_g: JSValue): bool {
    if (realm_g.tag != JS_TAG_OBJECT) return false;
    let fe = unsafe { JS_GetPropertyStr(ctx, realm_g, "_frameElement") };
    if (jsIsException(fe)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        fe = jsUndefined();
    }
    if (fe.tag == JS_TAG_OBJECT) {
        JS_FreeValue(ctx, fe);
        return true;
    }
    JS_FreeValue(ctx, fe);
    const doc = unsafe { JS_GetPropertyStr(ctx, realm_g, "document") };
    if (jsIsException(doc)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return false;
    let ife = unsafe { JS_GetPropertyStr(ctx, doc, "_iframeElement") };
    if (jsIsException(ife)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    const is_ifr = ife.tag == JS_TAG_OBJECT;
    JS_FreeValue(ctx, ife);
    return is_ifr;
}

fn navBumpJointHistoryExtra(ctx: *JSContext, top_g: JSValue, realm_g: JSValue) {
    if (!navIsIframeRealm(ctx, realm_g)) return;
    if (top_g.tag != JS_TAG_OBJECT) return;
    let extra: i32 = 0;
    const ev = unsafe { JS_GetPropertyStr(ctx, top_g, "__capsurf_joint_history_extra") };
    if (!jsIsException(ev) && !jsIsUndefined(ev) && !jsIsNull(ev)) {
        * = unsafe { JS_ToInt32(ctx, &extra, ev) };
    }
    if (jsIsException(ev)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        JS_FreeValue(ctx, ev);
    }
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, top_g, "__capsurf_joint_history_extra", jsInt(extra + 1), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
}

fn navObjEq(a: JSValue, b: JSValue): bool {
    return a.tag == JS_TAG_OBJECT && b.tag == JS_TAG_OBJECT && a.u.uint64 == b.u.uint64;
}

fn navEnsureJointHistory(ctx: *JSContext, top_g: JSValue): JSValue {
    const cur = unsafe { JS_GetPropertyStr(ctx, top_g, "__capsurf_joint_history") };
    if (!jsIsException(cur) && cur.tag == JS_TAG_OBJECT && !jsIsNull(cur)) {
        return cur;
    }
    if (jsIsException(cur)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, cur);
    const arr = JS_NewArray(ctx);
    const sentinel = JS_NewObject(ctx);
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, sentinel, "nav", jsNull(), JS_PROP_C_W_E);
        * = JS_SetPropertyUint32(ctx, arr, 0, sentinel);
        * = JS_DefinePropertyValueStr(ctx, top_g, "__capsurf_joint_history", JS_DupValue(ctx, arr), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, top_g, "__capsurf_joint_history_idx", jsInt(0), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    return arr;
}

fn navGetJointHistoryIdx(ctx: *JSContext, top_g: JSValue): i32 {
    let idx: i32 = 0;
    const iv = unsafe { JS_GetPropertyStr(ctx, top_g, "__capsurf_joint_history_idx") };
    if (!jsIsException(iv) && !jsIsUndefined(iv) && !jsIsNull(iv)) {
        * = unsafe { JS_ToInt32(ctx, &idx, iv) };
    }
    if (jsIsException(iv)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, iv);
    if (idx < 0) idx = 0;
    return idx;
}

fn navRecordJointPush(ctx: *JSContext, top_g: JSValue, nav_obj: JSValue, prev_entry: JSValue, dest_key: JSValue, prev_idx: i32, new_idx: i32) {
    if (top_g.tag != JS_TAG_OBJECT || nav_obj.tag != JS_TAG_OBJECT) return;
    const jh = navEnsureJointHistory(ctx, top_g);
    defer JS_FreeValue(ctx, jh);
    const cur_j = navGetJointHistoryIdx(ctx, top_g);
    const old_len: i32 = @intCast(navGetArrayLen(ctx, jh));
    let eff_cur_j = cur_j;
    if (eff_cur_j >= old_len) eff_cur_j = old_len - 1;
    if (eff_cur_j < 0) eff_cur_j = 0;

    if (eff_cur_j + 1 < old_len) {
        const seen_other = JS_NewArray(ctx);
        defer JS_FreeValue(ctx, seen_other);
        let seen_cnt: u32 = 0;
        let j: i32 = eff_cur_j + 1;
        while (j < old_len) : (j += 1) {
            const st = unsafe { JS_GetPropertyUint32(ctx, jh, @intCast(j)) };
            if (st.tag == JS_TAG_OBJECT && !jsIsNull(st)) {
                const sn = unsafe { JS_GetPropertyStr(ctx, st, "nav") };
                if (sn.tag == JS_TAG_OBJECT && !jsIsNull(sn) && !navObjEq(sn, nav_obj)) {
                    let already = false;
                    let si: u32 = 0;
                    while (si < seen_cnt) : (si += 1) {
                        const se = unsafe { JS_GetPropertyUint32(ctx, seen_other, si) };
                        const eq = navObjEq(se, sn);
                        JS_FreeValue(ctx, se);
                        if (eq) {
                            already = true;
                            break;
                        }
                    }
                    if (!already) {
                        * = unsafe { JS_SetPropertyUint32(ctx, seen_other, seen_cnt, JS_DupValue(ctx, sn)) };
                        seen_cnt += 1;
                    }
                }
                JS_FreeValue(ctx, sn);
            }
            JS_FreeValue(ctx, st);
        }

        let oi: u32 = 0;
        while (oi < seen_cnt) : (oi += 1) {
            const other_nav = unsafe { JS_GetPropertyUint32(ctx, seen_other, oi) };
            const other_entries = navEnsureEntries(ctx, other_nav);
            if (!jsIsException(other_entries)) {
                const other_idx = navGetCurrentIndex(ctx, other_nav);
                const other_len = navGetArrayLen(ctx, other_entries);
                if (@as(i32, @intCast(other_len)) > other_idx + 1) {
                    const new_other = JS_NewArray(ctx);
                    let k: i32 = 0;
                    while (k <= other_idx) : (k += 1) {
                        const oe = unsafe { JS_GetPropertyUint32(ctx, other_entries, @intCast(k)) };
                        * = unsafe { JS_SetPropertyUint32(ctx, new_other, @intCast(k), oe) };
                    }
                    const disp_other = JS_NewArray(ctx);
                    let disp_cnt: u32 = 0;
                    let di: u32 = @intCast(other_idx + 1);
                    while (di < other_len) : (di += 1) {
                        const old_e = unsafe { JS_GetPropertyUint32(ctx, other_entries, di) };
                        if (old_e.tag == JS_TAG_OBJECT && !jsIsNull(old_e)) {
                            unsafe { * = JS_DefinePropertyValueStr(ctx, old_e, "__nhe_index", jsInt(-1), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                            * = unsafe { JS_SetPropertyUint32(ctx, disp_other, disp_cnt, old_e) };
                            disp_cnt += 1;
                        } else {
                            JS_FreeValue(ctx, old_e);
                        }
                    }
                    unsafe { * = JS_DefinePropertyValueStr(ctx, other_nav, "__nav_entries", new_other, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                    if (disp_cnt > 0) {
                        navDispatchDisposeList(ctx, disp_other);
                    }
                    JS_FreeValue(ctx, disp_other);
                }
                JS_FreeValue(ctx, other_entries);
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
            JS_FreeValue(ctx, other_nav);
        }
    }

    const new_jh = JS_NewArray(ctx);
    let ci: i32 = 0;
    while (ci <= eff_cur_j) : (ci += 1) {
        const prev_st = unsafe { JS_GetPropertyUint32(ctx, jh, @intCast(ci)) };
        * = unsafe { JS_SetPropertyUint32(ctx, new_jh, @intCast(ci), prev_st) };
    }
    const step = JS_NewObject(ctx);
    let prev_key_v = jsNewString(ctx, "");
    if (prev_entry.tag == JS_TAG_OBJECT && !jsIsNull(prev_entry)) {
        const pk = unsafe { JS_GetPropertyStr(ctx, prev_entry, "__nhe_key") };
        if (!jsIsException(pk) && pk.tag == JS_TAG_STRING) {
            JS_FreeValue(ctx, prev_key_v);
            prev_key_v = pk;
        } else if (jsIsException(pk)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, pk);
        }
    }
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, step, "nav", JS_DupValue(ctx, nav_obj), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, step, "key", JS_DupValue(ctx, dest_key), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, step, "prevKey", prev_key_v, JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, step, "navIdx", jsInt(new_idx), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, step, "prevNavIdx", jsInt(prev_idx), JS_PROP_C_W_E);
        * = JS_SetPropertyUint32(ctx, new_jh, @intCast(eff_cur_j + 1), step);
        * = JS_DefinePropertyValueStr(ctx, top_g, "__capsurf_joint_history", new_jh, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, top_g, "__capsurf_joint_history_idx", jsInt(eff_cur_j + 1), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
}

fn navIsSandboxedAgainstFrame(ctx: *JSContext, top_g: JSValue, caller_realm: JSValue, target_realm: JSValue): bool {
    if (caller_realm.tag != JS_TAG_OBJECT || target_realm.tag != JS_TAG_OBJECT) return false;
    if (navObjEq(caller_realm, target_realm)) return false;

    let has_sb = false;
    let fe = unsafe { JS_GetPropertyStr(ctx, caller_realm, "_frameElement") };
    if (jsIsException(fe)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        fe = jsNull();
    }
    const cdoc = unsafe { JS_GetPropertyStr(ctx, caller_realm, "document") };
    if (!jsIsException(cdoc) && cdoc.tag == JS_TAG_OBJECT && !jsIsNull(cdoc)) {
        if (fe.tag != JS_TAG_OBJECT || jsIsNull(fe)) {
            JS_FreeValue(ctx, fe);
            fe = unsafe { JS_GetPropertyStr(ctx, cdoc, "_iframeElement") };
            if (jsIsException(fe)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                fe = jsNull();
            }
        }
        const csp_sb = unsafe { JS_GetPropertyStr(ctx, cdoc, "_cspSandbox") };
        if (!jsIsException(csp_sb) && !jsIsNull(csp_sb) && !jsIsUndefined(csp_sb)) {
            has_sb = true;
        }
        if (jsIsException(csp_sb)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, csp_sb);
    }
    if (jsIsException(cdoc)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, cdoc);

    let sb_attr_val = jsNull();
    if (fe.tag == JS_TAG_OBJECT && !jsIsNull(fe)) {
        const has_attr_fn = unsafe { JS_GetPropertyStr(ctx, fe, "hasAttribute") };
        if (JS_IsFunction(ctx, has_attr_fn)) {
            let ha_args: [1]JSValue = [jsNewString(ctx, "sandbox")];
            const ha_r = unsafe { JS_Call(ctx, has_attr_fn, fe, 1, @ptrCast(&ha_args[0])) };
            JS_FreeValue(ctx, ha_args[0]);
            if (!jsIsException(ha_r) && jsToBool(ctx, ha_r)) {
                has_sb = true;
                const get_attr_fn = unsafe { JS_GetPropertyStr(ctx, fe, "getAttribute") };
                if (JS_IsFunction(ctx, get_attr_fn)) {
                    let ga_args: [1]JSValue = [jsNewString(ctx, "sandbox")];
                    const ga_r = unsafe { JS_Call(ctx, get_attr_fn, fe, 1, @ptrCast(&ga_args[0])) };
                    JS_FreeValue(ctx, ga_args[0]);
                    if (!jsIsException(ga_r)) {
                        JS_FreeValue(ctx, sb_attr_val);
                        sb_attr_val = ga_r;
                    } else {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    }
                } else if (jsIsException(get_attr_fn)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
                JS_FreeValue(ctx, get_attr_fn);
            }
            if (jsIsException(ha_r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, ha_r);
        } else if (jsIsException(has_attr_fn)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        JS_FreeValue(ctx, has_attr_fn);
    }
    JS_FreeValue(ctx, fe);
    defer JS_FreeValue(ctx, sb_attr_val);
    if (!has_sb) return false;

    // Descendant of caller is always allowed.
    let cur = JS_DupValue(ctx, target_realm);
    let depth: i32 = 0;
    while (depth < 16 && cur.tag == JS_TAG_OBJECT && !jsIsNull(cur)) : (depth += 1) {
        let p = unsafe { JS_GetPropertyStr(ctx, cur, "_capsurf_parentWin") };
        if (jsIsException(p) || p.tag != JS_TAG_OBJECT || jsIsNull(p)) {
            if (jsIsException(p)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, p);
            p = unsafe { JS_GetPropertyStr(ctx, cur, "parent") };
        }
        if (jsIsException(p) || p.tag != JS_TAG_OBJECT || jsIsNull(p) || navObjEq(p, cur)) {
            if (jsIsException(p)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, p);
            break;
        }
        if (navObjEq(p, caller_realm)) {
            JS_FreeValue(ctx, p);
            JS_FreeValue(ctx, cur);
            return false;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);

    if (navObjEq(target_realm, top_g) && sb_attr_val.tag == JS_TAG_STRING) {
        let slen: usize = 0;
        const sptr = JS_ToCStringLen2(ctx, &slen, sb_attr_val, 0);
        if (sptr != null) {
            const s = unsafe { sptr.?[0..slen] };
            const allow_top = std.mem.indexOf(u8, s, "allow-top-navigation") != null &&
                std.mem.indexOf(u8, s, "allow-top-navigation-by-user-activation") == null;
            JS_FreeCString(ctx, sptr);
            if (allow_top) return false;
        }
    }
    return true;
}

fn navAttachNewAbortSignal(ctx: *JSContext, g: JSValue, init_obj: JSValue): JSValue {
    const ac_ctor = unsafe { JS_GetPropertyStr(ctx, g, "AbortController") };
    defer JS_FreeValue(ctx, ac_ctor);
    if (JS_IsFunction(ctx, ac_ctor)) {
        let ac_args: [1]JSValue = [jsUndefined()];
        const ac = unsafe { JS_CallConstructor(ctx, ac_ctor, 0, @ptrCast(&ac_args[0])) };
        if (!jsIsException(ac) && ac.tag == JS_TAG_OBJECT) {
            const sig = unsafe { JS_GetPropertyStr(ctx, ac, "signal") };
            unsafe { * = JS_SetPropertyStr(ctx, init_obj, "signal", sig); }
            return ac;
        }
        if (jsIsException(ac)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, ac);
    }
    const sig = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, sig, "aborted", jsBool(false));
        * = JS_SetPropertyStr(ctx, sig, "reason", jsUndefined());
    }
    webidlDefineMethod(ctx, sig, "addEventListener", qjs_nav_noop, 2);
    webidlDefineMethod(ctx, sig, "removeEventListener", qjs_nav_noop, 2);
    unsafe { * = JS_SetPropertyStr(ctx, init_obj, "signal", sig); }
    return jsUndefined();
}

fn navAbortEventSignal(ctx: *JSContext, ev: JSValue, reason: JSValue) {
    const ac = unsafe { JS_GetPropertyStr(ctx, ev, "__ne_abort_controller") };
    if (ac.tag == JS_TAG_OBJECT) {
        const abort_fn = unsafe { JS_GetPropertyStr(ctx, ac, "abort") };
        if (JS_IsFunction(ctx, abort_fn)) {
            let aargs: [1]JSValue = [reason];
            const ar = unsafe { JS_Call(ctx, abort_fn, ac, 1, @ptrCast(&aargs[0])) };
            if (jsIsException(ar)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, ar);
        }
        JS_FreeValue(ctx, abort_fn);
        JS_FreeValue(ctx, ac);
        return;
    }
    JS_FreeValue(ctx, ac);
    const sig = unsafe { JS_GetPropertyStr(ctx, ev, "__ne_signal") };
    if (sig.tag == JS_TAG_OBJECT) {
        unsafe {
            * = JS_SetPropertyStr(ctx, sig, "aborted", jsBool(true));
            * = JS_SetPropertyStr(ctx, sig, "reason", JS_DupValue(ctx, reason));
        }
    }
    JS_FreeValue(ctx, sig);
}

fn navIsEventAborted(ctx: *JSContext, ev: JSValue): bool {
    const sig = unsafe { JS_GetPropertyStr(ctx, ev, "signal") };
    if (jsIsException(sig)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    defer JS_FreeValue(ctx, sig);
    if (sig.tag != JS_TAG_OBJECT) return false;
    const ab = unsafe { JS_GetPropertyStr(ctx, sig, "aborted") };
    if (jsIsException(ab)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    defer JS_FreeValue(ctx, ab);
    return jsToBool(ctx, ab);
}

fn navEnsureEntries(ctx: *JSContext, nav_obj: JSValue): JSValue {
    const existing = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_entries") };
    if (!jsIsException(existing) && JS_IsArray(existing)) {
        if (navGetArrayLen(ctx, existing) > 0) return existing;
    } else if (jsIsException(existing)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, existing);

    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    const href = navGetLocationHrefForNav(ctx, nav_obj);
    let key_buf: [64]u8 = [0; 64];
    let id_buf: [64]u8 = [0; 64];
    const key_s = navNextUid("nav-key", key_buf[0..]);
    const id_s = navNextUid("nav-id", id_buf[0..]);
    const key_val = jsNewString(ctx, key_s);
    const id_val = jsNewString(ctx, id_s);
    const entry = navCreateEntry(ctx, nav_obj, href, key_val, id_val, 0, true, jsUndefined());
    JS_FreeValue(ctx, href);
    JS_FreeValue(ctx, key_val);
    JS_FreeValue(ctx, id_val);
    if (jsIsException(entry)) {
        JS_FreeValue(ctx, arr);
        return entry;
    }
    unsafe {
        * = JS_SetPropertyUint32(ctx, arr, 0, entry);
        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_entries", JS_DupValue(ctx, arr), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_index", jsInt(0), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    if (!jsIsException(realm_g) && realm_g.tag == JS_TAG_OBJECT) {
        const cur_doc = unsafe { JS_GetPropertyStr(ctx, realm_g, "document") };
        if (!jsIsException(cur_doc) && cur_doc.tag == JS_TAG_OBJECT) {
            const existing_doc = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_act_doc") };
            const has_existing = !jsIsException(existing_doc) && existing_doc.tag == JS_TAG_OBJECT;
            if (jsIsException(existing_doc)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, existing_doc);
            if (!has_existing) {
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_act_doc", cur_doc, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                }
            } else {
                JS_FreeValue(ctx, cur_doc);
            }
        } else {
            if (jsIsException(cur_doc)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, cur_doc);
        }
    } else if (jsIsException(realm_g)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, realm_g);
    return arr;
}

fn navGetCurrentIndex(ctx: *JSContext, nav_obj: JSValue): i32 {
    const iv = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_index") };
    defer JS_FreeValue(ctx, iv);
    if (jsIsException(iv) || jsIsUndefined(iv)) {
        if (jsIsException(iv)) JS_FreeValue(ctx, JS_GetException(ctx));
        return 0;
    }
    let idx: i32 = 0;
    * = unsafe { JS_ToInt32(ctx, &idx, iv) };
    return if (idx < 0) 0 else idx;
}

fn navGetRealmGlobal(ctx: *JSContext, nav_obj: JSValue): JSValue {
    if (nav_obj.tag == JS_TAG_OBJECT) {
        const rg = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_realm") };
        if (!jsIsException(rg) && rg.tag == JS_TAG_OBJECT) return rg;
        if (jsIsException(rg)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, rg);
    }
    return JS_GetGlobalObject(ctx);
}

fn navIsDetached(ctx: *JSContext, nav_obj: JSValue): bool {
    if (nav_obj.tag != JS_TAG_OBJECT) return false;
    const dv = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_detached") };
    if (jsIsException(dv)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        const res = jsToBool(ctx, dv);
        JS_FreeValue(ctx, dv);
        if (res) return true;
    }
    const rg = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, rg);
    if (rg.tag == JS_TAG_OBJECT) {
        const rd = unsafe { JS_GetPropertyStr(ctx, rg, "_detached") };
        if (jsIsException(rd)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            const res = jsToBool(ctx, rd);
            JS_FreeValue(ctx, rd);
            if (res) return true;
        }
    }
    return false;
}

fn navIsOpaqueOrigin(ctx: *JSContext, nav_obj: JSValue): bool {
    if (nav_obj.tag != JS_TAG_OBJECT) return false;
    const rg = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, rg);
    if (rg.tag == JS_TAG_OBJECT) {
        const op = unsafe { JS_GetPropertyStr(ctx, rg, "_opaqueSandbox") };
        if (jsIsException(op)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            const res = jsToBool(ctx, op);
            JS_FreeValue(ctx, op);
            if (res) return true;
        }
    }
    const href = navGetLocationHrefForNav(ctx, nav_obj);
    if (jsIsException(href)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    defer JS_FreeValue(ctx, href);
    let h_len: usize = 0;
    const h_ptr = wmToStringSlice(ctx, href, &h_len);
    if (h_ptr == null) return false;
    defer JS_FreeCString(ctx, h_ptr);
    const hs = unsafe { h_ptr.?[0..h_len] };
    return hs.len >= 5 && std.ascii.eqlIgnoreCase(hs[0..5], "data:");
}

fn navIsUnloading(ctx: *JSContext, nav_obj: JSValue): bool {
    if (nav_obj.tag != JS_TAG_OBJECT) return false;
    const rg = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, rg);
    if (rg.tag == JS_TAG_OBJECT) {
        const ru = unsafe { JS_GetPropertyStr(ctx, rg, "_nav_unloading") };
        if (jsIsException(ru)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            const res = jsToBool(ctx, ru);
            JS_FreeValue(ctx, ru);
            if (res) return true;
        }
    }
    return false;
}

fn navIsInitialAboutBlank(ctx: *JSContext, cur_entry: JSValue): bool {
    if (cur_entry.tag != JS_TAG_OBJECT) return false;
    const uv = unsafe { JS_GetPropertyStr(ctx, cur_entry, "__nhe_url") };
    if (jsIsException(uv)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    defer JS_FreeValue(ctx, uv);
    let u_len: usize = 0;
    const u_ptr = wmToStringSlice(ctx, uv, &u_len);
    if (u_ptr == null) return false;
    defer JS_FreeCString(ctx, u_ptr);
    const us = unsafe { u_ptr.?[0..u_len] };
    return us.len == 0 || std.mem.eql(u8, us, "about:blank") || std.mem.startsWith(u8, us, "about:blank#");
}

fn navMakeRealmObject(ctx: *JSContext, realm_g: JSValue): JSValue {
    const obj = JS_NewObject(ctx);
    if (jsIsException(obj)) return obj;
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, realm_g, "Object") };
    if (!jsIsException(obj_ctor) && JS_IsFunction(ctx, obj_ctor)) {
        const proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
        if (!jsIsException(proto) && proto.tag == JS_TAG_OBJECT) {
            * = JS_SetPrototype(ctx, obj, proto);
        } else if (jsIsException(proto)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        JS_FreeValue(ctx, proto);
    } else if (jsIsException(obj_ctor)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, obj_ctor);
    return obj;
}

fn navMakeDOMExceptionInRealm(ctx: *JSContext, realm_g: JSValue, msg: [*:0]const u8, name: [*:0]const u8): JSValue {
    const ctor = unsafe { JS_GetPropertyStr(ctx, realm_g, "DOMException") };
    if (!jsIsException(ctor) && JS_IsFunction(ctx, ctor)) {
        let args: [2]JSValue = [jsNewString(ctx, std.mem.span(msg)), jsNewString(ctx, std.mem.span(name))];
        const exc = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
        JS_FreeValue(ctx, ctor);
        if (!jsIsException(exc)) return exc;
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        if (jsIsException(ctor)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, ctor);
    }
    return navMakeDOMException(ctx, msg, name);
}

fn navMakeDOMException(ctx: *JSContext, msg: [*:0]const u8, name: [*:0]const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMException") };
    defer JS_FreeValue(ctx, ctor);
    if (JS_IsFunction(ctx, ctor)) {
        let args: [2]JSValue = [jsNewString(ctx, std.mem.span(msg)), jsNewString(ctx, std.mem.span(name))];
        const exc = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
        if (!jsIsException(exc)) return exc;
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    * = webidlThrowDOMException(ctx, std.mem.span(msg), std.mem.span(name));
    return JS_GetException(ctx);
}

fn navMakeRejectedPromiseInRealm(ctx: *JSContext, realm_g: JSValue, reason: JSValue): JSValue {
    const promise_ctor = unsafe { JS_GetPropertyStr(ctx, realm_g, "Promise") };
    if (!jsIsException(promise_ctor) && JS_IsFunction(ctx, promise_ctor)) {
        const reject_fn = unsafe { JS_GetPropertyStr(ctx, promise_ctor, "reject") };
        if (!jsIsException(reject_fn) && JS_IsFunction(ctx, reject_fn)) {
            let a: [1]JSValue = [reason];
            const p = unsafe { JS_Call(ctx, reject_fn, promise_ctor, 1, @ptrCast(&a[0])) };
            JS_FreeValue(ctx, reject_fn);
            JS_FreeValue(ctx, promise_ctor);
            if (!jsIsException(p)) return p;
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (jsIsException(reject_fn)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, reject_fn);
            JS_FreeValue(ctx, promise_ctor);
        }
    } else {
        if (jsIsException(promise_ctor)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, promise_ctor);
    }
    return navMakeRejectedPromise(ctx, reason);
}

fn navMakeResolvedPromiseInRealm(ctx: *JSContext, realm_g: JSValue, val: JSValue): JSValue {
    const promise_ctor = unsafe { JS_GetPropertyStr(ctx, realm_g, "Promise") };
    if (!jsIsException(promise_ctor) && JS_IsFunction(ctx, promise_ctor)) {
        const resolve_fn = unsafe { JS_GetPropertyStr(ctx, promise_ctor, "resolve") };
        if (!jsIsException(resolve_fn) && JS_IsFunction(ctx, resolve_fn)) {
            let a: [1]JSValue = [val];
            const p = unsafe { JS_Call(ctx, resolve_fn, promise_ctor, 1, @ptrCast(&a[0])) };
            JS_FreeValue(ctx, resolve_fn);
            JS_FreeValue(ctx, promise_ctor);
            if (!jsIsException(p)) return p;
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (jsIsException(resolve_fn)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, resolve_fn);
            JS_FreeValue(ctx, promise_ctor);
        }
    } else {
        if (jsIsException(promise_ctor)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, promise_ctor);
    }
    return navMakeResolvedPromise(ctx, val);
}

fn navMakeRejectedPromise(ctx: *JSContext, reason: JSValue): JSValue {
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (!jsIsException(p)) {
        let a: [1]JSValue = [reason];
        const r = unsafe { JS_Call(ctx, rf[1], jsUndefined(), 1, @ptrCast(&a[0])) };
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, rf[0]);
    JS_FreeValue(ctx, rf[1]);
    return p;
}

fn navMakeResolvedPromise(ctx: *JSContext, val: JSValue): JSValue {
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (!jsIsException(p)) {
        let a: [1]JSValue = [val];
        const r = unsafe { JS_Call(ctx, rf[0], jsUndefined(), 1, @ptrCast(&a[0])) };
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, rf[0]);
    JS_FreeValue(ctx, rf[1]);
    return p;
}

@c fn qjs_nav_noop_executor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

fn navMakePendingPromiseInRealm(ctx: *JSContext, realm_g: JSValue): JSValue {
    const promise_ctor = unsafe { JS_GetPropertyStr(ctx, realm_g, "Promise") };
    if (!jsIsException(promise_ctor) && JS_IsFunction(ctx, promise_ctor)) {
        const exec_fn = unsafe { JS_NewCFunction2(ctx, qjs_nav_noop_executor, "", 2, JS_CFUNC_generic, 0) };
        let a: [1]JSValue = [exec_fn];
        const p = unsafe { JS_CallConstructor(ctx, promise_ctor, 1, @ptrCast(&a[0])) };
        JS_FreeValue(ctx, exec_fn);
        JS_FreeValue(ctx, promise_ctor);
        if (!jsIsException(p)) return p;
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        if (jsIsException(promise_ctor)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, promise_ctor);
    }
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    JS_FreeValue(ctx, rf[0]);
    JS_FreeValue(ctx, rf[1]);
    return p;
}

fn navMakeResultPair(ctx: *JSContext, realm_g: JSValue, committed_p: JSValue, finished_p: JSValue): JSValue {
    const obj = navMakeRealmObject(ctx, realm_g);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, committed_p);
        JS_FreeValue(ctx, finished_p);
        return obj;
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "committed", committed_p);
        * = JS_SetPropertyStr(ctx, obj, "finished", finished_p);
    }
    return obj;
}

fn navMakeRejectedResultWithExc(ctx: *JSContext, nav_obj: JSValue, exc: JSValue): JSValue {
    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, realm_g);
    const p1 = navMakeRejectedPromiseInRealm(ctx, realm_g, exc);
    const p2 = navMakeRejectedPromiseInRealm(ctx, realm_g, exc);
    return navMakeResultPair(ctx, realm_g, p1, p2);
}

fn navIsInstanceOfGlobal(ctx: *JSContext, val: JSValue, g: JSValue, ctor_name: [*:0]const u8): bool {
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    if (jsIsException(ctor)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    const is_inst = if (JS_IsFunction(ctx, ctor)) unsafe { JS_IsInstanceOf(ctx, val, ctor) } else 0;
    JS_FreeValue(ctx, ctor);
    if (is_inst < 0) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    return is_inst > 0;
}

fn navIsUnserializableStream(ctx: *JSContext, val: JSValue, g: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    if (navIsInstanceOfGlobal(ctx, val, g, "WritableStream")) return true;
    if (navIsInstanceOfGlobal(ctx, val, g, "ReadableStream")) return true;
    if (navIsInstanceOfGlobal(ctx, val, g, "TransformStream")) return true;
    return false;
}

fn navCloneState(ctx: *JSContext, val: JSValue): JSValue {
    if (jsIsUndefined(val) || jsIsNull(val)) {
        return JS_DupValue(ctx, val);
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (navIsUnserializableStream(ctx, val, g)) {
        return webidlThrowDOMException(ctx, "Value cannot be cloned.", "DataCloneError");
    }
    const sc_fn = unsafe { JS_GetPropertyStr(ctx, g, "structuredClone") };
    if (jsIsException(sc_fn)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return JS_DupValue(ctx, val);
    }
    defer JS_FreeValue(ctx, sc_fn);
    if (!JS_IsFunction(ctx, sc_fn)) {
        return JS_DupValue(ctx, val);
    }
    let args: [1]JSValue = [val];
    return unsafe { JS_Call(ctx, sc_fn, jsUndefined(), 1, @ptrCast(&args[0])) };
}

fn navDestOwnerDetached(ctx: *JSContext, dest_obj: JSValue): bool {
    if (dest_obj.tag != JS_TAG_OBJECT) return false;
    const owner = unsafe { JS_GetPropertyStr(ctx, dest_obj, "__nd_owner") };
    if (jsIsException(owner)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    defer JS_FreeValue(ctx, owner);
    if (owner.tag != JS_TAG_OBJECT) return false;
    return navIsDetached(ctx, owner);
}

fn navMakeRejectedResultForNav(ctx: *JSContext, nav_obj: JSValue, name: [*:0]const u8, msg: [*:0]const u8): JSValue {
    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, realm_g);
    const exc = navMakeDOMExceptionInRealm(ctx, realm_g, msg, name);
    const p1 = navMakeRejectedPromiseInRealm(ctx, realm_g, exc);
    const p2 = navMakeRejectedPromiseInRealm(ctx, realm_g, exc);
    JS_FreeValue(ctx, exc);
    return navMakeResultPair(ctx, realm_g, p1, p2);
}

fn navMakeRejectedResult(ctx: *JSContext, name: [*:0]const u8, msg: [*:0]const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const exc = navMakeDOMExceptionInRealm(ctx, g, msg, name);
    const p1 = navMakeRejectedPromiseInRealm(ctx, g, exc);
    const p2 = navMakeRejectedPromiseInRealm(ctx, g, exc);
    JS_FreeValue(ctx, exc);
    return navMakeResultPair(ctx, g, p1, p2);
}

fn navDispatchSimpleEvent(ctx: *JSContext, nav_obj: JSValue, ev_type: [*:0]const u8) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return;
    let cargs: [1]JSValue = [jsNewString(ctx, std.mem.span(ev_type))];
    const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 1, @ptrCast(&cargs[0])) };
    JS_FreeValue(ctx, cargs[0]);
    if (jsIsException(ev)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    defer JS_FreeValue(ctx, ev);
    const dispatch_fn = unsafe { JS_GetPropertyStr(ctx, nav_obj, "dispatchEvent") };
    defer JS_FreeValue(ctx, dispatch_fn);
    if (!JS_IsFunction(ctx, dispatch_fn)) return;
    let dargs: [1]JSValue = [ev];
    const r = unsafe { JS_Call(ctx, dispatch_fn, nav_obj, 1, @ptrCast(&dargs[0])) };
    if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, r);
}

fn navDispatchPageSwapEvent(ctx: *JSContext, realm_g: JSValue, nav_obj: JSValue) {
    if (realm_g.tag != JS_TAG_OBJECT || jsIsNull(realm_g)) return;
    const g_ps = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g_ps);
    let ps_ctor = unsafe { JS_GetPropertyStr(ctx, realm_g, "PageSwapEvent") };
    if (!JS_IsFunction(ctx, ps_ctor)) {
        if (jsIsException(ps_ctor)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, ps_ctor);
        ps_ctor = unsafe { JS_GetPropertyStr(ctx, g_ps, "PageSwapEvent") };
    }
    defer if (!jsIsException(ps_ctor)) JS_FreeValue(ctx, ps_ctor);
    if (!JS_IsFunction(ctx, ps_ctor)) {
        if (jsIsException(ps_ctor)) JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    let act_v = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_activation") };
    if (jsIsException(act_v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        act_v = jsNull();
    } else if (JS_GetOpaque(act_v, g_nav_activation_class_id) == null) {
        JS_FreeValue(ctx, act_v);
        act_v = jsNull();
    }
    const init_obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, init_obj, "activation", act_v); }
    let cargs: [2]JSValue = [jsNewString(ctx, "pageswap"), init_obj];
    const ev = unsafe { JS_CallConstructor(ctx, ps_ctor, 2, @ptrCast(&cargs[0])) };
    JS_FreeValue(ctx, cargs[0]);
    JS_FreeValue(ctx, init_obj);
    if (jsIsException(ev)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    defer JS_FreeValue(ctx, ev);
    const dispatch_fn = unsafe { JS_GetPropertyStr(ctx, realm_g, "dispatchEvent") };
    defer if (!jsIsException(dispatch_fn)) JS_FreeValue(ctx, dispatch_fn);
    if (!JS_IsFunction(ctx, dispatch_fn)) {
        if (jsIsException(dispatch_fn)) JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    let dargs: [1]JSValue = [ev];
    const r = unsafe { JS_Call(ctx, dispatch_fn, realm_g, 1, @ptrCast(&dargs[0])) };
    if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, r);
}

fn navDispatchPopState(ctx: *JSContext, realm_g: JSValue, state_val: JSValue) {
    if (realm_g.tag != JS_TAG_OBJECT) return;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let ev = jsUndefined();
    const ps_ctor = unsafe { JS_GetPropertyStr(ctx, g, "PopStateEvent") };
    if (JS_IsFunction(ctx, ps_ctor)) {
        const init_obj = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, init_obj, "state", JS_DupValue(ctx, state_val)); }
        let cargs: [2]JSValue = [jsNewString(ctx, "popstate"), init_obj];
        ev = unsafe { JS_CallConstructor(ctx, ps_ctor, 2, @ptrCast(&cargs[0])) };
        JS_FreeValue(ctx, cargs[0]);
        JS_FreeValue(ctx, cargs[1]);
        if (jsIsException(ev)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            ev = jsUndefined();
        }
    } else if (jsIsException(ps_ctor)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, ps_ctor);
    if (jsIsUndefined(ev)) {
        const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
        if (JS_IsFunction(ctx, ev_ctor)) {
            let cargs: [1]JSValue = [jsNewString(ctx, "popstate")];
            ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 1, @ptrCast(&cargs[0])) };
            JS_FreeValue(ctx, cargs[0]);
            if (jsIsException(ev)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                ev = jsUndefined();
            }
        } else if (jsIsException(ev_ctor)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        JS_FreeValue(ctx, ev_ctor);
    }
    if (jsIsUndefined(ev)) return;
    defer JS_FreeValue(ctx, ev);
    const dispatch_fn = unsafe { JS_GetPropertyStr(ctx, realm_g, "dispatchEvent") };
    if (JS_IsFunction(ctx, dispatch_fn)) {
        let dargs: [1]JSValue = [ev];
        const r = unsafe { JS_Call(ctx, dispatch_fn, realm_g, 1, @ptrCast(&dargs[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r);
    } else if (jsIsException(dispatch_fn)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, dispatch_fn);
    const handled_v = unsafe { JS_GetPropertyStr(ctx, ev, "_handledByOnProp") };
    const handled = !jsIsException(handled_v) && jsToBool(ctx, handled_v);
    if (jsIsException(handled_v)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, handled_v);
    if (!handled) {
        const on_ps = unsafe { JS_GetPropertyStr(ctx, realm_g, "onpopstate") };
        if (JS_IsFunction(ctx, on_ps)) {
            let pargs: [1]JSValue = [ev];
            const r = unsafe { JS_Call(ctx, on_ps, realm_g, 1, @ptrCast(&pargs[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r);
        } else if (jsIsException(on_ps)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        JS_FreeValue(ctx, on_ps);
    }
}

fn navDispatchErrorEvent(ctx: *JSContext, nav_obj: JSValue, err_val: JSValue) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "ErrorEvent") };
    defer JS_FreeValue(ctx, ev_ctor);
    let ev = jsUndefined();
    if (JS_IsFunction(ctx, ev_ctor)) {
        const init_obj = JS_NewObject(ctx);
        let msg_val = jsNewString(ctx, "");
        let msg_empty = true;
        let filename_val = jsUndefined();
        let lineno_val: i32 = 1;
        let colno_val: i32 = 1;
        if (!jsIsUndefined(err_val) && !jsIsNull(err_val)) {
            let m_len: usize = 0;
            const m_ptr = wmToStringSlice(ctx, err_val, &m_len);
            if (m_ptr != null) {
                if (m_len > 0) {
                    JS_FreeValue(ctx, msg_val);
                    msg_val = jsNewString(ctx, unsafe { m_ptr.?[0..m_len] });
                    msg_empty = false;
                }
                JS_FreeCString(ctx, m_ptr);
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
        if (err_val.tag == JS_TAG_OBJECT) {
            if (msg_empty) {
                const em = unsafe { JS_GetPropertyStr(ctx, err_val, "message") };
                if (!jsIsException(em) && !jsIsUndefined(em) && !jsIsNull(em)) {
                    let m_len: usize = 0;
                    const m_ptr = wmToStringSlice(ctx, em, &m_len);
                    JS_FreeValue(ctx, em);
                    if (m_ptr != null) {
                        JS_FreeValue(ctx, msg_val);
                        msg_val = jsNewString(ctx, unsafe { m_ptr.?[0..m_len] });
                        JS_FreeCString(ctx, m_ptr);
                    }
                } else {
                    if (jsIsException(em)) JS_FreeValue(ctx, JS_GetException(ctx));
                    JS_FreeValue(ctx, em);
                }
            }
            const fn_prop = unsafe { JS_GetPropertyStr(ctx, err_val, "fileName") };
            if (!jsIsException(fn_prop) && !jsIsUndefined(fn_prop) && !jsIsNull(fn_prop)) {
                let f_len: usize = 0;
                const f_ptr = wmToStringSlice(ctx, fn_prop, &f_len);
                JS_FreeValue(ctx, fn_prop);
                if (f_ptr != null) {
                    if (f_len > 0) {
                        filename_val = jsNewString(ctx, unsafe { f_ptr.?[0..f_len] });
                    }
                    JS_FreeCString(ctx, f_ptr);
                }
            } else {
                if (jsIsException(fn_prop)) JS_FreeValue(ctx, JS_GetException(ctx));
                JS_FreeValue(ctx, fn_prop);
            }
            const ln_prop = unsafe { JS_GetPropertyStr(ctx, err_val, "lineNumber") };
            if (!jsIsException(ln_prop) && !jsIsUndefined(ln_prop) && !jsIsNull(ln_prop)) {
                let ln: i32 = 0;
                const ln_rc = unsafe { JS_ToInt32(ctx, &ln, ln_prop) };
                if (ln_rc != 0) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else if (ln > 0) {
                    lineno_val = ln;
                }
            } else if (jsIsException(ln_prop)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
            JS_FreeValue(ctx, ln_prop);
            const cn_prop = unsafe { JS_GetPropertyStr(ctx, err_val, "columnNumber") };
            if (!jsIsException(cn_prop) && !jsIsUndefined(cn_prop) && !jsIsNull(cn_prop)) {
                let cn: i32 = 0;
                const cn_rc = unsafe { JS_ToInt32(ctx, &cn, cn_prop) };
                if (cn_rc != 0) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else if (cn > 0) {
                    colno_val = cn;
                }
            } else if (jsIsException(cn_prop)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
            JS_FreeValue(ctx, cn_prop);
        }
        if (jsIsUndefined(filename_val) && err_val.tag == JS_TAG_OBJECT) {
            const st_v = unsafe { JS_GetPropertyStr(ctx, err_val, "stack") };
            if (!jsIsException(st_v) && st_v.tag == JS_TAG_STRING) {
                let st_len: usize = 0;
                const st_ptr = wmToStringSlice(ctx, st_v, &st_len);
                if (st_ptr != null) {
                    const stack_s = unsafe { st_ptr.?[0..st_len] };
                    let it = std.mem.splitScalar(u8, stack_s, '\n');
                    while (line_raw := it.next()) {
                        let start: usize = 0;
                        let end: usize = line_raw.len;
                        while (start < end && (line_raw[start] == ' ' || line_raw[start] == '\t' || line_raw[start] == '\r')) : (start += 1) {}
                        while (end > start && (line_raw[end - 1] == ' ' || line_raw[end - 1] == '\t' || line_raw[end - 1] == '\r')) : (end -= 1) {}
                        const line = line_raw[start..end];
                        if (line.len == 0) continue;
                        let body: []const u8 = "";
                        if (std.mem.endsWith(u8, line, ")")) {
                            if (lp := std.mem.lastIndexOfScalar(u8, line, '(')) {
                                body = line[lp + 1 .. line.len - 1];
                            }
                        } else if (at_pos := std.mem.indexOf(u8, line, "at ")) {
                            let bs: usize = at_pos + 3;
                            while (bs < line.len && (line[bs] == ' ' || line[bs] == '\t')) : (bs += 1) {}
                            body = line[bs..];
                        }
                        if (body.len == 0) continue;
                        const c2 = std.mem.lastIndexOfScalar(u8, body, ':') orelse continue;
                        const col_s = body[c2 + 1 ..];
                        const rest1 = body[0..c2];
                        const c1 = std.mem.lastIndexOfScalar(u8, rest1, ':') orelse continue;
                        const line_s = rest1[c1 + 1 ..];
                        const fname = rest1[0..c1];
                        if (fname.len == 0 || fname[0] == '<') continue;
                        const ln = std.fmt.parseInt(i32, line_s, 10) catch continue;
                        const cn = std.fmt.parseInt(i32, col_s, 10) catch continue;
                        if (std.mem.indexOf(u8, fname, "://") != null) {
                            filename_val = jsNewString(ctx, fname);
                        }
                        if (ln > 0) lineno_val = ln;
                        if (cn > 0) colno_val = cn;
                        break;
                    }
                    JS_FreeCString(ctx, st_ptr);
                }
            } else if (jsIsException(st_v)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
            JS_FreeValue(ctx, st_v);
        }
        let in_detach_abort = false;
        if (nav_obj.tag == JS_TAG_OBJECT) {
            const ida_v = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_in_detach_abort") };
            if (jsIsException(ida_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else {
                in_detach_abort = jsToBool(ctx, ida_v);
                JS_FreeValue(ctx, ida_v);
            }
        }
        if (jsIsUndefined(filename_val) && (navIsDetached(ctx, nav_obj) || in_detach_abort)) {
            const top_g_err = JS_GetGlobalObject(ctx);
            const loc_err = unsafe { JS_GetPropertyStr(ctx, top_g_err, "location") };
            if (!jsIsException(loc_err) && loc_err.tag == JS_TAG_OBJECT) {
                const href_err = unsafe { JS_GetPropertyStr(ctx, loc_err, "href") };
                if (!jsIsException(href_err) && href_err.tag == JS_TAG_STRING) {
                    let hu_len: usize = 0;
                    const hu_ptr = wmToStringSlice(ctx, href_err, &hu_len);
                    if (hu_ptr != null) {
                        if (hu_len > 0) filename_val = JS_DupValue(ctx, href_err);
                        JS_FreeCString(ctx, hu_ptr);
                    }
                } else if (jsIsException(href_err)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
                JS_FreeValue(ctx, href_err);
            } else if (jsIsException(loc_err)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
            JS_FreeValue(ctx, loc_err);
            JS_FreeValue(ctx, top_g_err);
        }
        if (jsIsUndefined(filename_val)) {
            const tr_obj = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_transition") };
            if (!jsIsException(tr_obj) && tr_obj.tag == JS_TAG_OBJECT) {
                const tr_from = unsafe { JS_GetPropertyStr(ctx, tr_obj, "__nt_from") };
                if (!jsIsException(tr_from) && tr_from.tag == JS_TAG_OBJECT) {
                    const from_url = unsafe { JS_GetPropertyStr(ctx, tr_from, "__nhe_url") };
                    if (!jsIsException(from_url) && from_url.tag == JS_TAG_STRING) {
                        let fu_len: usize = 0;
                        const fu_ptr = wmToStringSlice(ctx, from_url, &fu_len);
                        if (fu_ptr != null) {
                            if (fu_len > 0) {
                                filename_val = JS_DupValue(ctx, from_url);
                            }
                            JS_FreeCString(ctx, fu_ptr);
                        }
                    } else if (jsIsException(from_url)) {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    }
                    JS_FreeValue(ctx, from_url);
                } else if (jsIsException(tr_from)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
                JS_FreeValue(ctx, tr_from);
            } else if (jsIsException(tr_obj)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
            JS_FreeValue(ctx, tr_obj);
        }
        if (jsIsUndefined(filename_val)) {
            filename_val = navGetLocationHrefForNav(ctx, nav_obj);
        }
        unsafe {
            * = JS_SetPropertyStr(ctx, init_obj, "error", JS_DupValue(ctx, err_val));
            * = JS_SetPropertyStr(ctx, init_obj, "message", msg_val);
            * = JS_SetPropertyStr(ctx, init_obj, "filename", filename_val);
            * = JS_SetPropertyStr(ctx, init_obj, "lineno", jsInt(lineno_val));
            * = JS_SetPropertyStr(ctx, init_obj, "colno", jsInt(colno_val));
        }
        let cargs: [2]JSValue = [jsNewString(ctx, "navigateerror"), init_obj];
        ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&cargs[0])) };
        JS_FreeValue(ctx, cargs[0]);
        JS_FreeValue(ctx, cargs[1]);
    }
    if (jsIsException(ev) || jsIsUndefined(ev)) {
        if (jsIsException(ev)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, ev);
        navDispatchSimpleEvent(ctx, nav_obj, "navigateerror");
        return;
    }
    defer JS_FreeValue(ctx, ev);
    const dispatch_fn = unsafe { JS_GetPropertyStr(ctx, nav_obj, "dispatchEvent") };
    defer JS_FreeValue(ctx, dispatch_fn);
    if (!JS_IsFunction(ctx, dispatch_fn)) return;
    let dargs: [1]JSValue = [ev];
    const r = unsafe { JS_Call(ctx, dispatch_fn, nav_obj, 1, @ptrCast(&dargs[0])) };
    if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, r);
}

fn navDispatchCurrentEntryChange(ctx: *JSContext, nav_obj: JSValue, nav_type: JSValue, from_entry: JSValue) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, "NavigationCurrentEntryChangeEvent") };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return;
    const init_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "navigationType", JS_DupValue(ctx, nav_type));
        * = JS_SetPropertyStr(ctx, init_obj, "from", JS_DupValue(ctx, from_entry));
    }
    let cargs: [2]JSValue = [jsNewString(ctx, "currententrychange"), init_obj];
    const ev = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&cargs[0])) };
    JS_FreeValue(ctx, cargs[0]);
    JS_FreeValue(ctx, cargs[1]);
    if (jsIsException(ev)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    defer JS_FreeValue(ctx, ev);
    unsafe { * = JS_SetPropertyStr(ctx, ev, "_isTrusted", jsBool(true)); }
    const trusted_dispatch_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_dispatchTrustedEvent") };
    if (!jsIsException(trusted_dispatch_fn) && JS_IsFunction(ctx, trusted_dispatch_fn)) {
        defer JS_FreeValue(ctx, trusted_dispatch_fn);
        let dargs: [2]JSValue = [nav_obj, ev];
        const r = unsafe { JS_Call(ctx, trusted_dispatch_fn, jsUndefined(), 2, @ptrCast(&dargs[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r);
        return;
    }
    if (jsIsException(trusted_dispatch_fn)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, trusted_dispatch_fn);
    const dispatch_fn = unsafe { JS_GetPropertyStr(ctx, nav_obj, "dispatchEvent") };
    defer JS_FreeValue(ctx, dispatch_fn);
    if (!JS_IsFunction(ctx, dispatch_fn)) return;
    let dargs: [1]JSValue = [ev];
    const r = unsafe { JS_Call(ctx, dispatch_fn, nav_obj, 1, @ptrCast(&dargs[0])) };
    if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, r);
}

@c fn qjs_nav_current_entry_change_task_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const task = unsafe { func_data[0] };
    if (task.tag != JS_TAG_OBJECT) return jsUndefined();
    const nav_obj = unsafe { JS_GetPropertyStr(ctx, task, "nav") };
    const nt_val = unsafe { JS_GetPropertyStr(ctx, task, "nt") };
    const from_entry = unsafe { JS_GetPropertyStr(ctx, task, "from") };
    navDispatchCurrentEntryChange(ctx, nav_obj, nt_val, from_entry);
    JS_FreeValue(ctx, nav_obj);
    JS_FreeValue(ctx, nt_val);
    JS_FreeValue(ctx, from_entry);
    return jsUndefined();
}

fn navSaveEntryScroll(ctx: *JSContext, realm_g: JSValue, entry: JSValue) {
    if (entry.tag != JS_TAG_OBJECT || realm_g.tag != JS_TAG_OBJECT) return;
    let sx: f64 = 0.0;
    let sy: f64 = 0.0;
    const sx_v = unsafe { JS_GetPropertyStr(ctx, realm_g, "scrollX") };
    if (!jsIsUndefined(sx_v) && !jsIsNull(sx_v) && !jsIsException(sx_v)) {
        * = unsafe { JS_ToFloat64(ctx, &sx, sx_v) };
    }
    JS_FreeValue(ctx, sx_v);
    const sy_v = unsafe { JS_GetPropertyStr(ctx, realm_g, "scrollY") };
    if (!jsIsUndefined(sy_v) && !jsIsNull(sy_v) && !jsIsException(sy_v)) {
        * = unsafe { JS_ToFloat64(ctx, &sy, sy_v) };
    }
    JS_FreeValue(ctx, sy_v);
    if (std.math.isNan(sx)) sx = 0.0;
    if (std.math.isNan(sy)) sy = 0.0;
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, entry, "__nhe_scroll_x", jsFloat(sx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, entry, "__nhe_scroll_y", jsFloat(sy), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
}

fn navRestoreEntryScroll(ctx: *JSContext, nav_obj: JSValue, entry: JSValue): bool {
    if (entry.tag != JS_TAG_OBJECT) return false;
    const sx_v = unsafe { JS_GetPropertyStr(ctx, entry, "__nhe_scroll_x") };
    const sy_v = unsafe { JS_GetPropertyStr(ctx, entry, "__nhe_scroll_y") };
    defer {
        JS_FreeValue(ctx, sx_v);
        JS_FreeValue(ctx, sy_v);
    }
    if (jsIsUndefined(sx_v) || jsIsNull(sx_v) || jsIsException(sx_v)) return false;
    if (jsIsUndefined(sy_v) || jsIsNull(sy_v) || jsIsException(sy_v)) return false;
    let sx: f64 = 0.0;
    let sy: f64 = 0.0;
    if (unsafe { JS_ToFloat64(ctx, &sx, sx_v) } != 0 || unsafe { JS_ToFloat64(ctx, &sy, sy_v) } != 0) return false;
    if (std.math.isNan(sx) || std.math.isNan(sy)) return false;
    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, realm_g);
    if (realm_g.tag != JS_TAG_OBJECT) return false;
    const scroll_fn = unsafe { JS_GetPropertyStr(ctx, realm_g, "scrollTo") };
    defer JS_FreeValue(ctx, scroll_fn);
    if (!JS_IsFunction(ctx, scroll_fn)) return false;
    let sargs: [2]JSValue = [jsFloat(sx), jsFloat(sy)];
    const sr = unsafe { JS_Call(ctx, scroll_fn, realm_g, 2, @ptrCast(&sargs[0])) };
    if (jsIsException(sr)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, sr);
    return true;
}

fn navDoScroll(ctx: *JSContext, nav_obj: JSValue, target_url_val: JSValue) {
    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, realm_g);
    if (realm_g.tag != JS_TAG_OBJECT) return;
    if (target_url_val.tag == JS_TAG_STRING) {
        let u_len: usize = 0;
        const u_ptr = wmToStringSlice(ctx, target_url_val, &u_len);
        if (u_ptr != null) {
            const url_s = unsafe { u_ptr.?[0..u_len] };
            const has_hash = std.mem.indexOfScalar(u8, url_s, '#') != null;
            if (has_hash) {
                const found = hlScrollToFragment(ctx, realm_g, url_s);
                JS_FreeCString(ctx, u_ptr);
                if (found) return;
            } else {
                JS_FreeCString(ctx, u_ptr);
            }
        }
    }
    const scroll_fn = unsafe { JS_GetPropertyStr(ctx, realm_g, "scrollTo") };
    defer JS_FreeValue(ctx, scroll_fn);
    if (JS_IsFunction(ctx, scroll_fn)) {
        let sargs: [2]JSValue = [jsInt(0), jsInt(0)];
        const sr = unsafe { JS_Call(ctx, scroll_fn, realm_g, 2, @ptrCast(&sargs[0])) };
        if (jsIsException(sr)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, sr);
    }
}

fn navMaybeScroll(ctx: *JSContext, nav_obj: JSValue, state_obj: JSValue) {
    const sc_v = unsafe { JS_GetPropertyStr(ctx, state_obj, "scroll") };
    let is_manual = false;
    if (sc_v.tag == JS_TAG_STRING) {
        let sc_len: usize = 0;
        const sc_ptr = wmToStringSlice(ctx, sc_v, &sc_len);
        if (sc_ptr != null) {
            is_manual = std.mem.eql(u8, unsafe { sc_ptr.?[0..sc_len] }, "manual");
            JS_FreeCString(ctx, sc_ptr);
        }
    }
    JS_FreeValue(ctx, sc_v);
    if (is_manual) return;

    const ev = unsafe { JS_GetPropertyStr(ctx, state_obj, "ev") };
    defer JS_FreeValue(ctx, ev);
    let is_traverse = false;
    if (ev.tag == JS_TAG_OBJECT) {
        const called_v = unsafe { JS_GetPropertyStr(ctx, ev, "_scrollCalled") };
        const already_called = jsToBool(ctx, called_v);
        JS_FreeValue(ctx, called_v);
        if (already_called) return;
        unsafe { * = JS_DefinePropertyValueStr(ctx, ev, "_scrollCalled", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        const nt_v = unsafe { JS_GetPropertyStr(ctx, ev, "__ne_navigationType") };
        if (nt_v.tag == JS_TAG_STRING) {
            let nt_len: usize = 0;
            const nt_ptr = wmToStringSlice(ctx, nt_v, &nt_len);
            if (nt_ptr != null) {
                is_traverse = std.mem.eql(u8, unsafe { nt_ptr.?[0..nt_len] }, "traverse");
                JS_FreeCString(ctx, nt_ptr);
            }
        }
        JS_FreeValue(ctx, nt_v);
    }

    if (is_traverse) {
        const entries = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_entries") };
        const idx_v = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_index") };
        let idx: i32 = -1;
        if (!jsIsUndefined(idx_v) && !jsIsNull(idx_v)) {
            * = unsafe { JS_ToInt32(ctx, &idx, idx_v) };
        }
        JS_FreeValue(ctx, idx_v);
        let restored = false;
        if (idx >= 0 && JS_IsArray(entries)) {
            const target_entry = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(idx)) };
            restored = navRestoreEntryScroll(ctx, nav_obj, target_entry);
            JS_FreeValue(ctx, target_entry);
        }
        JS_FreeValue(ctx, entries);
        if (restored) return;
    }

    let target_url = unsafe { JS_GetPropertyStr(ctx, state_obj, "targetUrl") };
    if (target_url.tag != JS_TAG_STRING && ev.tag == JS_TAG_OBJECT) {
        JS_FreeValue(ctx, target_url);
        target_url = jsUndefined();
        const dest = unsafe { JS_GetPropertyStr(ctx, ev, "__ne_destination") };
        if (dest.tag == JS_TAG_OBJECT) {
            target_url = unsafe { JS_GetPropertyStr(ctx, dest, "__nd_url") };
        }
        JS_FreeValue(ctx, dest);
    }
    defer JS_FreeValue(ctx, target_url);
    navDoScroll(ctx, nav_obj, target_url);
}

fn navMaybeResetFocus(ctx: *JSContext, nav_obj: JSValue, state_obj: JSValue) {
    const fr_v = unsafe { JS_GetPropertyStr(ctx, state_obj, "focusReset") };
    let is_manual = false;
    if (fr_v.tag == JS_TAG_STRING) {
        let fr_len: usize = 0;
        const fr_ptr = wmToStringSlice(ctx, fr_v, &fr_len);
        if (fr_ptr != null) {
            is_manual = std.mem.eql(u8, unsafe { fr_ptr.?[0..fr_len] }, "manual");
            JS_FreeCString(ctx, fr_ptr);
        }
    }
    JS_FreeValue(ctx, fr_v);
    if (is_manual) return;

    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, realm_g);
    const doc = unsafe { JS_GetPropertyStr(ctx, realm_g, "document") };
    if (doc.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, doc);
        return;
    }
    defer JS_FreeValue(ctx, doc);

    // HTML Navigation API: skip focus reset if focus changed during the ongoing transition.
    {
        const start_v = unsafe { JS_GetPropertyStr(ctx, state_obj, "focusSeq") };
        const cur_v = unsafe { JS_GetPropertyStr(ctx, doc, "_focusChangeSeq") };
        let start_seq: i32 = 0;
        let cur_seq: i32 = 0;
        if (!jsIsUndefined(start_v) && !jsIsNull(start_v)) * = unsafe { JS_ToInt32(ctx, &start_seq, start_v) };
        if (!jsIsUndefined(cur_v) && !jsIsNull(cur_v)) * = unsafe { JS_ToInt32(ctx, &cur_seq, cur_v) };
        JS_FreeValue(ctx, start_v);
        JS_FreeValue(ctx, cur_v);
        if (cur_seq != start_seq) return;
    }

    let focused_autofocus = false;
    const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
    if (JS_IsFunction(ctx, qsa)) {
        const sel_js = jsNewString(ctx, "[autofocus]");
        let qargs: [1]JSValue = [sel_js];
        const list = unsafe { JS_Call(ctx, qsa, doc, 1, @ptrCast(&qargs[0])) };
        JS_FreeValue(ctx, sel_js);
        if (list.tag == JS_TAG_OBJECT) {
            const len = navGetArrayLen(ctx, list);
            let i: u32 = 0;
            while (i < len) : (i += 1) {
                const el = unsafe { JS_GetPropertyUint32(ctx, list, i) };
                if (el.tag == JS_TAG_OBJECT) {
                    const dis_v = unsafe { JS_GetPropertyStr(ctx, el, "disabled") };
                    const is_dis = jsToBool(ctx, dis_v);
                    JS_FreeValue(ctx, dis_v);
                    if (!is_dis) {
                        const focus_fn = unsafe { JS_GetPropertyStr(ctx, el, "focus") };
                        if (JS_IsFunction(ctx, focus_fn)) {
                            let fargs: [1]JSValue = [jsUndefined()];
                            const fr = unsafe { JS_Call(ctx, focus_fn, el, 0, @ptrCast(&fargs[0])) };
                            if (jsIsException(fr)) JS_FreeValue(ctx, JS_GetException(ctx));
                            JS_FreeValue(ctx, fr);
                            focused_autofocus = true;
                        }
                        JS_FreeValue(ctx, focus_fn);
                        JS_FreeValue(ctx, el);
                        break;
                    }
                }
                JS_FreeValue(ctx, el);
            }
        } else if (jsIsException(list)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        JS_FreeValue(ctx, list);
    }
    JS_FreeValue(ctx, qsa);

    if (!focused_autofocus) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, doc, "_activeElement", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
}

fn navClearPendingNonIntercepted(ctx: *JSContext, nav_obj: JSValue) {
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_pending_seq", jsInt(0), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_pending_ev", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
}

fn navSetPendingNonIntercepted(ctx: *JSContext, nav_obj: JSValue, ev: JSValue): i32 {
    let next_seq: i32 = 0;
    const sv = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_pending_next_seq") };
    if (jsIsException(sv)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        if (!jsIsUndefined(sv) && !jsIsNull(sv)) {
            * = unsafe { JS_ToInt32(ctx, &next_seq, sv) };
        }
        JS_FreeValue(ctx, sv);
    }
    next_seq += 1;
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_pending_next_seq", jsInt(next_seq), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_pending_seq", jsInt(next_seq), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        const ev_store = if (ev.tag == JS_TAG_OBJECT) JS_DupValue(ctx, ev) else jsNull();
        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_pending_ev", ev_store, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    return next_seq;
}

fn navAbortPendingNonIntercepted(ctx: *JSContext, nav_obj: JSValue) {
    let guard: i32 = 0;
    while (guard < 32) : (guard += 1) {
        let pending_seq: i32 = 0;
        const sv = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_pending_seq") };
        if (jsIsException(sv)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            return;
        }
        if (!jsIsUndefined(sv) && !jsIsNull(sv)) {
            * = unsafe { JS_ToInt32(ctx, &pending_seq, sv) };
        }
        JS_FreeValue(ctx, sv);
        if (pending_seq == 0) return;

        let pending_ev = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_pending_ev") };
        if (jsIsException(pending_ev)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            pending_ev = jsNull();
        }
        // Clear slots first to prevent re-entrant double-abort while letting nested navs re-arm.
        navClearPendingNonIntercepted(ctx, nav_obj);

        const realm_g = navGetRealmGlobal(ctx, nav_obj);
        const abort_err = navMakeDOMExceptionInRealm(ctx, realm_g, "Navigation was aborted.", "AbortError");
        if (pending_ev.tag == JS_TAG_OBJECT) {
            navAbortEventSignal(ctx, pending_ev, abort_err);
        }
        navDispatchErrorEvent(ctx, nav_obj, abort_err);
        JS_FreeValue(ctx, abort_err);
        JS_FreeValue(ctx, realm_g);
        JS_FreeValue(ctx, pending_ev);
    }
}

@c fn qjs_nav_success_microtask_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const nav_obj = unsafe { func_data[0] };
    const seq_val = unsafe { func_data[1] };
    if (nav_obj.tag == JS_TAG_OBJECT) {
        let expected_seq: i32 = 0;
        if (!jsIsUndefined(seq_val) && !jsIsNull(seq_val)) {
            * = unsafe { JS_ToInt32(ctx, &expected_seq, seq_val) };
        }
        let cur_seq: i32 = 0;
        const sv = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_pending_seq") };
        if (jsIsException(sv)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            return jsUndefined();
        }
        if (!jsIsUndefined(sv) && !jsIsNull(sv)) {
            * = unsafe { JS_ToInt32(ctx, &cur_seq, sv) };
        }
        JS_FreeValue(ctx, sv);
        if (expected_seq == 0 || cur_seq != expected_seq) {
            return jsUndefined();
        }
        navClearPendingNonIntercepted(ctx, nav_obj);
        navDispatchSimpleEvent(ctx, nav_obj, "navigatesuccess");
    }
    return jsUndefined();
}

@c fn qjs_nav_resolve_delayed_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const resolve_fn = unsafe { func_data[0] };
    const entry_val = unsafe { func_data[1] };
    if (magic == 1) {
        const nav_obj = unsafe { func_data[2] };
        if (nav_obj.tag == JS_TAG_OBJECT) {
            navDispatchSimpleEvent(ctx, nav_obj, "navigatesuccess");
        }
    } else if (magic == 2) {
        const nav_obj = unsafe { func_data[2] };
        const state_obj = unsafe { func_data[3] };
        if (state_obj.tag == JS_TAG_OBJECT && navStateIsFailed(ctx, state_obj)) {
            return jsUndefined();
        }
        if (nav_obj.tag == JS_TAG_OBJECT) {
            navClearOngoing(ctx, nav_obj);
            navDispatchSimpleEvent(ctx, nav_obj, "navigatesuccess");
        }
    }
    let a: [1]JSValue = [entry_val];
    const r = unsafe { JS_Call(ctx, resolve_fn, jsUndefined(), 1, @ptrCast(&a[0])) };
    if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn qjs_nav_intercept_on_ok(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const nav_obj = unsafe { func_data[0] };
    const resolve_fn = unsafe { func_data[1] };
    const state_obj = unsafe { func_data[2] };
    const entry_val = unsafe { func_data[3] };
    if (navStateIsFailed(ctx, state_obj)) return jsUndefined();
    const pv = unsafe { JS_GetPropertyStr(ctx, state_obj, "pending") };
    let pending: i32 = 0;
    * = unsafe { JS_ToInt32(ctx, &pending, pv) };
    JS_FreeValue(ctx, pv);
    pending -= 1;
    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "pending", jsInt(pending)); }
    if (pending <= 0) {
        if (navIsDetached(ctx, nav_obj)) {
            unsafe { * = JS_SetPropertyStr(ctx, state_obj, "failed", jsBool(true)); }
            const reject_fn = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_ongoing_reject_finished") };
            const ongoing_ev = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_ongoing_ev") };
            const has_ongoing_ev = ongoing_ev.tag == JS_TAG_OBJECT;
            const state_ev = if (has_ongoing_ev) ongoing_ev else unsafe { JS_GetPropertyStr(ctx, state_obj, "ev") };
            const realm_g = navGetRealmGlobal(ctx, nav_obj);
            const abort_exc = navMakeDOMExceptionInRealm(ctx, realm_g, "Navigation was aborted.", "AbortError");
            navClearOngoing(ctx, nav_obj);
            if (state_ev.tag == JS_TAG_OBJECT) {
                navAbortEventSignal(ctx, state_ev, abort_exc);
            }
            navMaybeResetFocus(ctx, nav_obj, state_obj);
            navDispatchErrorEvent(ctx, nav_obj, abort_exc);
            navRejectTransitionFinished(ctx, nav_obj, abort_exc);
            navClearTransition(ctx, nav_obj);
            if (JS_IsFunction(ctx, reject_fn)) {
                let a: [1]JSValue = [abort_exc];
                const r = unsafe { JS_Call(ctx, reject_fn, jsUndefined(), 1, @ptrCast(&a[0])) };
                if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
                JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, abort_exc);
            JS_FreeValue(ctx, realm_g);
            if (has_ongoing_ev) {
                JS_FreeValue(ctx, ongoing_ev);
            } else {
                JS_FreeValue(ctx, ongoing_ev);
                JS_FreeValue(ctx, state_ev);
            }
            JS_FreeValue(ctx, reject_fn);
            return jsUndefined();
        }
        navClearOngoing(ctx, nav_obj);
        navMaybeScroll(ctx, nav_obj, state_obj);
        navMaybeResetFocus(ctx, nav_obj, state_obj);
        navDispatchSimpleEvent(ctx, nav_obj, "navigatesuccess");
        navResolveTransitionFinished(ctx, nav_obj);
        navClearTransition(ctx, nav_obj);
        let a: [1]JSValue = [entry_val];
        const r = unsafe { JS_Call(ctx, resolve_fn, jsUndefined(), 1, @ptrCast(&a[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

fn navCommitDeferredSwap(
    ctx: *JSContext,
    nav_obj: JSValue,
    state_obj: JSValue,
    target_url_val: JSValue,
    nt_val: JSValue,
) {
    if (navStateIsFailed(ctx, state_obj)) return;
    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "failed", jsBool(true)); }
    navClearOngoing(ctx, nav_obj);
    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, realm_g);
    const top_g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, top_g);
    let nt_len: usize = 0;
    const nt_ptr = wmToStringSlice(ctx, nt_val, &nt_len);
    const nt_slice = if (nt_ptr != null) unsafe { nt_ptr.?[0..nt_len] } else "";
    if (!navRealmWillNavigateIframe(ctx, top_g, realm_g)) {
        navDispatchSimpleEvent(ctx, realm_g, "pagehide");
    }
    navMaybeNavigateIframe(ctx, top_g, realm_g, target_url_val, nt_slice);
    if (nt_ptr != null) JS_FreeCString(ctx, nt_ptr);
}

@c fn qjs_nav_defer_on_ok(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const nav_obj = unsafe { func_data[0] };
    const state_obj = unsafe { func_data[1] };
    const target_url_val = unsafe { func_data[2] };
    const nt_val = unsafe { func_data[3] };
    if (navStateIsFailed(ctx, state_obj)) return jsUndefined();
    const pv = unsafe { JS_GetPropertyStr(ctx, state_obj, "pending") };
    let pending: i32 = 0;
    * = unsafe { JS_ToInt32(ctx, &pending, pv) };
    JS_FreeValue(ctx, pv);
    pending -= 1;
    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "pending", jsInt(pending)); }
    if (pending <= 0) {
        navCommitDeferredSwap(ctx, nav_obj, state_obj, target_url_val, nt_val);
    }
    return jsUndefined();
}

@c fn qjs_nav_defer_on_err(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const nav_obj = unsafe { func_data[0] };
    const state_obj = unsafe { func_data[1] };
    const target_url_val = unsafe { func_data[2] };
    const nt_val = unsafe { func_data[3] };
    navCommitDeferredSwap(ctx, nav_obj, state_obj, target_url_val, nt_val);
    return jsUndefined();
}

@c fn qjs_nav_intercept_on_err(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const nav_obj = unsafe { func_data[0] };
    const reject_fn = unsafe { func_data[1] };
    const state_obj = unsafe { func_data[2] };
    const ev = unsafe { func_data[3] };
    if (navStateIsFailed(ctx, state_obj)) return jsUndefined();
    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "failed", jsBool(true)); }
    navClearOngoing(ctx, nav_obj);
    const err_val = wmGetArg(argc, argv, 0);
    if (ev.tag == JS_TAG_OBJECT) {
        navAbortEventSignal(ctx, ev, err_val);
    }
    navMaybeResetFocus(ctx, nav_obj, state_obj);
    navDispatchErrorEvent(ctx, nav_obj, err_val);
    navRejectTransitionFinished(ctx, nav_obj, err_val);
    navClearTransition(ctx, nav_obj);
    let a: [1]JSValue = [err_val];
    const r = unsafe { JS_Call(ctx, reject_fn, jsUndefined(), 1, @ptrCast(&a[0])) };
    if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, r);
    return jsUndefined();
}

fn navIsSameOriginUrl(ctx: *JSContext, a_val: JSValue, b_val: JSValue): bool {
    let a_l: usize = 0;
    let b_l: usize = 0;
    const a_p = wmToStringSlice(ctx, a_val, &a_l);
    const b_p = wmToStringSlice(ctx, b_val, &b_l);
    defer {
        if (a_p != null) JS_FreeCString(ctx, a_p);
        if (b_p != null) JS_FreeCString(ctx, b_p);
    }
    if (a_p == null || b_p == null) return false;
    const as_ = unsafe { a_p.?[0..a_l] };
    const bs_ = unsafe { b_p.?[0..b_l] };
    if (a_sep := std.mem.indexOf(u8, as_, "://")) {
        if (b_sep := std.mem.indexOf(u8, bs_, "://")) {
            const a_rest = as_[a_sep + 3 ..];
            const b_rest = bs_[b_sep + 3 ..];
            const a_end = std.mem.indexOfAny(u8, a_rest, "/?#") orelse a_rest.len;
            const b_end = std.mem.indexOfAny(u8, b_rest, "/?#") orelse b_rest.len;
            return std.ascii.eqlIgnoreCase(as_[0..a_sep], bs_[0..b_sep]) &&
                std.ascii.eqlIgnoreCase(a_rest[0..a_end], b_rest[0..b_end]);
        }
        return false;
    }
    if (std.mem.indexOf(u8, bs_, "://") != null) return false;
    return true;
}

fn navPrecommitSetCtrlFlag(ctx: *JSContext, pstate: JSValue, flag: [*:0]const u8) {
    const ctrl = unsafe { JS_GetPropertyStr(ctx, pstate, "controller") };
    if (jsIsException(ctrl)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    if (ctrl.tag == JS_TAG_OBJECT) {
        unsafe { * = JS_SetPropertyStr(ctx, ctrl, flag, jsBool(true)); }
    }
    JS_FreeValue(ctx, ctrl);
}

fn navPrecommitRedirectImpl(ctx: *JSContext, ctrl: JSValue, pstate: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'redirect' on 'NavigationPrecommitController': 1 argument required, but only 0 present.");
    }
    if (ctrl.tag == JS_TAG_OBJECT && navPrecommitIsClosed(ctx, ctrl)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'redirect' on 'NavigationPrecommitController': Cannot call redirect() after the navigation has committed or finished.", "InvalidStateError");
    }
    if (pstate.tag != JS_TAG_OBJECT || navStateIsFailed(ctx, pstate)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'redirect' on 'NavigationPrecommitController': Cannot call redirect() after the navigation has committed or finished.", "InvalidStateError");
    }

    const nt_val = unsafe { JS_GetPropertyStr(ctx, pstate, "nt_val") };
    if (jsIsException(nt_val)) return nt_val;
    let nt_len: usize = 0;
    const nt_ptr = wmToStringSlice(ctx, nt_val, &nt_len);
    const nt_slice = if (nt_ptr != null) unsafe { nt_ptr.?[0..nt_len] } else "";
    const nt_disallowed = std.mem.eql(u8, nt_slice, "reload") || std.mem.eql(u8, nt_slice, "traverse");
    if (nt_ptr != null) JS_FreeCString(ctx, nt_ptr);
    JS_FreeValue(ctx, nt_val);
    if (nt_disallowed) {
        return webidlThrowDOMException(ctx, "Failed to execute 'redirect' on 'NavigationPrecommitController': Cannot redirect a reload or traverse navigation.", "InvalidStateError");
    }

    const nav_obj = unsafe { JS_GetPropertyStr(ctx, pstate, "nav_obj") };
    const ev = unsafe { JS_GetPropertyStr(ctx, pstate, "ev") };
    defer {
        JS_FreeValue(ctx, nav_obj);
        JS_FreeValue(ctx, ev);
    }
    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, realm_g);
    const base_url = navGetWindowBaseUrl(ctx, realm_g);
    defer JS_FreeValue(ctx, base_url);

    const url_arg = wmGetArg(argc, argv, 0);
    const resolved_url = navTryResolveUrl(ctx, url_arg, base_url);
    if (jsIsException(resolved_url)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return webidlThrowDOMException(ctx, "Failed to execute 'redirect' on 'NavigationPrecommitController': Invalid URL.", "SyntaxError");
    }
    defer JS_FreeValue(ctx, resolved_url);

    if (!navIsSameOriginUrl(ctx, base_url, resolved_url)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'redirect' on 'NavigationPrecommitController': Cannot redirect to a cross-origin URL.", "SecurityError");
    }

    let has_new_history = false;
    let new_history = jsUndefined();
    let has_new_info = false;
    let new_info = jsUndefined();
    let has_new_state = false;
    let cloned_state = jsUndefined();
    defer {
        JS_FreeValue(ctx, new_history);
        JS_FreeValue(ctx, new_info);
        JS_FreeValue(ctx, cloned_state);
    }

    if (argc >= 2) {
        const opts = wmGetArg(argc, argv, 1);
        if (!jsIsUndefined(opts) && !jsIsNull(opts)) {
            if (opts.tag != JS_TAG_OBJECT) {
                return webidlThrowTypeError(ctx, "Failed to execute 'redirect' on 'NavigationPrecommitController': The provided value is not of type 'NavigationInterceptOptions'.");
            }
            const hist_v = unsafe { JS_GetPropertyStr(ctx, opts, "history") };
            if (jsIsException(hist_v)) return hist_v;
            if (!jsIsUndefined(hist_v)) {
                let hl: usize = 0;
                const hp = wmToStringSlice(ctx, hist_v, &hl);
                const hs = if (hp != null) unsafe { hp.?[0..hl] } else "";
                if (std.mem.eql(u8, hs, "push")) {
                    has_new_history = true;
                    new_history = jsNewString(ctx, "push");
                } else if (std.mem.eql(u8, hs, "replace")) {
                    has_new_history = true;
                    new_history = jsNewString(ctx, "replace");
                }
                if (hp != null) JS_FreeCString(ctx, hp);
            }
            JS_FreeValue(ctx, hist_v);

            const info_v = unsafe { JS_GetPropertyStr(ctx, opts, "info") };
            if (jsIsException(info_v)) return info_v;
            if (!jsIsUndefined(info_v)) {
                has_new_info = true;
                new_info = info_v;
            } else {
                JS_FreeValue(ctx, info_v);
            }

            const state_v = unsafe { JS_GetPropertyStr(ctx, opts, "state") };
            if (jsIsException(state_v)) return state_v;
            if (!jsIsUndefined(state_v)) {
                const cs = navCloneState(ctx, state_v);
                JS_FreeValue(ctx, state_v);
                if (jsIsException(cs)) return cs;
                has_new_state = true;
                cloned_state = cs;
            } else {
                JS_FreeValue(ctx, state_v);
            }
        }
    }

    unsafe {
        * = JS_SetPropertyStr(ctx, pstate, "redirect_url", JS_DupValue(ctx, resolved_url));
    }
    if (has_new_history) {
        unsafe { * = JS_SetPropertyStr(ctx, pstate, "nt_val", JS_DupValue(ctx, new_history)); }
    }
    if (has_new_info && ev.tag == JS_TAG_OBJECT) {
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, ev, "__ne_info", JS_DupValue(ctx, new_info), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
    }
    if (has_new_state) {
        unsafe {
            * = JS_SetPropertyStr(ctx, pstate, "state_val", JS_DupValue(ctx, cloned_state));
            * = JS_SetPropertyStr(ctx, pstate, "has_state", jsBool(true));
        }
    }

    const dest = unsafe { JS_GetPropertyStr(ctx, ev, "__ne_destination") };
    if (dest.tag == JS_TAG_OBJECT) {
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, dest, "__nd_url", JS_DupValue(ctx, resolved_url), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            if (has_new_state) {
                * = JS_DefinePropertyValueStr(ctx, dest, "__nd_state", JS_DupValue(ctx, cloned_state), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
        }
    }
    JS_FreeValue(ctx, dest);
    return jsUndefined();
}

@c fn qjs_nav_precommit_redirect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const pstate = unsafe { func_data[0] };
    return navPrecommitRedirectImpl(ctx, this_val, pstate, argc, argv);
}

fn navPrecommitFail(ctx: *JSContext, pstate: JSValue, err_val: JSValue) {
    if (navStateIsFailed(ctx, pstate)) return;
    unsafe { * = JS_SetPropertyStr(ctx, pstate, "failed", jsBool(true)); }
    navPrecommitSetCtrlFlag(ctx, pstate, "_npc_finished");
    const nav_obj = unsafe { JS_GetPropertyStr(ctx, pstate, "nav_obj") };
    const ev = unsafe { JS_GetPropertyStr(ctx, pstate, "ev") };
    const rej_c = unsafe { JS_GetPropertyStr(ctx, pstate, "rej_c") };
    const rej_f = unsafe { JS_GetPropertyStr(ctx, pstate, "rej_f") };
    defer {
        JS_FreeValue(ctx, nav_obj);
        JS_FreeValue(ctx, ev);
        JS_FreeValue(ctx, rej_c);
        JS_FreeValue(ctx, rej_f);
    }
    navClearOngoing(ctx, nav_obj);
    if (ev.tag == JS_TAG_OBJECT) {
        navAbortEventSignal(ctx, ev, err_val);
    }
    navDispatchErrorEvent(ctx, nav_obj, err_val);
    navRejectTransitionFinished(ctx, nav_obj, err_val);
    navClearTransition(ctx, nav_obj);
    if (JS_IsFunction(ctx, rej_c)) {
        let a: [1]JSValue = [err_val];
        const r = unsafe { JS_Call(ctx, rej_c, jsUndefined(), 1, @ptrCast(&a[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r);
    }
    if (JS_IsFunction(ctx, rej_f)) {
        let a: [1]JSValue = [err_val];
        const r = unsafe { JS_Call(ctx, rej_f, jsUndefined(), 1, @ptrCast(&a[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r);
    }
}

fn navPrecommitCommit(ctx: *JSContext, pstate: JSValue) {
    if (navStateIsFailed(ctx, pstate)) return;
    navPrecommitSetCtrlFlag(ctx, pstate, "_npc_committed");
    const nav_obj = unsafe { JS_GetPropertyStr(ctx, pstate, "nav_obj") };
    const ev = unsafe { JS_GetPropertyStr(ctx, pstate, "ev") };
    const nt_val = unsafe { JS_GetPropertyStr(ctx, pstate, "nt_val") };
    const prev_entry = unsafe { JS_GetPropertyStr(ctx, pstate, "prev_entry") };
    const entries = unsafe { JS_GetPropertyStr(ctx, pstate, "entries") };
    const target_url_init = unsafe { JS_GetPropertyStr(ctx, pstate, "target_url") };
    const redirect_url = unsafe { JS_GetPropertyStr(ctx, pstate, "redirect_url") };
    const dest_key = unsafe { JS_GetPropertyStr(ctx, pstate, "dest_key") };
    const dest_id = unsafe { JS_GetPropertyStr(ctx, pstate, "dest_id") };
    const state_val = unsafe { JS_GetPropertyStr(ctx, pstate, "state_val") };
    const res_c = unsafe { JS_GetPropertyStr(ctx, pstate, "res_c") };
    const res_f = unsafe { JS_GetPropertyStr(ctx, pstate, "res_f") };
    const rej_f = unsafe { JS_GetPropertyStr(ctx, pstate, "rej_f") };
    const focus_reset_v = unsafe { JS_GetPropertyStr(ctx, pstate, "focus_reset") };
    const scroll_behavior_v = unsafe { JS_GetPropertyStr(ctx, pstate, "scroll_behavior") };
    defer {
        JS_FreeValue(ctx, nav_obj);
        JS_FreeValue(ctx, ev);
        JS_FreeValue(ctx, nt_val);
        JS_FreeValue(ctx, prev_entry);
        JS_FreeValue(ctx, entries);
        JS_FreeValue(ctx, target_url_init);
        JS_FreeValue(ctx, redirect_url);
        JS_FreeValue(ctx, dest_key);
        JS_FreeValue(ctx, dest_id);
        JS_FreeValue(ctx, state_val);
        JS_FreeValue(ctx, res_c);
        JS_FreeValue(ctx, res_f);
        JS_FreeValue(ctx, rej_f);
        JS_FreeValue(ctx, focus_reset_v);
        JS_FreeValue(ctx, scroll_behavior_v);
    }

    let cur_idx: i32 = 0;
    let target_idx: i32 = 0;
    let focus_seq: i32 = 0;
    const ci_v = unsafe { JS_GetPropertyStr(ctx, pstate, "cur_idx") };
    * = unsafe { JS_ToInt32(ctx, &cur_idx, ci_v) };
    JS_FreeValue(ctx, ci_v);
    const ti_v = unsafe { JS_GetPropertyStr(ctx, pstate, "target_idx") };
    * = unsafe { JS_ToInt32(ctx, &target_idx, ti_v) };
    JS_FreeValue(ctx, ti_v);
    const fs_v = unsafe { JS_GetPropertyStr(ctx, pstate, "focus_seq") };
    * = unsafe { JS_ToInt32(ctx, &focus_seq, fs_v) };
    JS_FreeValue(ctx, fs_v);

    const sd_v = unsafe { JS_GetPropertyStr(ctx, pstate, "same_doc") };
    const same_doc = jsToBool(ctx, sd_v);
    JS_FreeValue(ctx, sd_v);
    const hc_v = unsafe { JS_GetPropertyStr(ctx, pstate, "hash_change") };
    const orig_hash_change = jsToBool(ctx, hc_v);
    JS_FreeValue(ctx, hc_v);
    const hs_v = unsafe { JS_GetPropertyStr(ctx, pstate, "has_state") };
    const has_state = jsToBool(ctx, hs_v);
    JS_FreeValue(ctx, hs_v);
    const bump_v = unsafe { JS_GetPropertyStr(ctx, pstate, "bump_joint") };
    const bump_joint = jsToBool(ctx, bump_v);
    JS_FreeValue(ctx, bump_v);

    const has_redirect = redirect_url.tag == JS_TAG_STRING;
    const final_url_val = if (has_redirect) redirect_url else target_url_init;

    let nt_len: usize = 0;
    const nt_ptr = wmToStringSlice(ctx, nt_val, &nt_len);
    const nt_slice = if (nt_ptr != null) unsafe { nt_ptr.?[0..nt_len] } else "";
    defer if (nt_ptr != null) JS_FreeCString(ctx, nt_ptr);

    if (ev.tag == JS_TAG_OBJECT) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, ev, "__nav_in_precommit", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }

    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, realm_g);
    const top_g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, top_g);

    let committed_entry = JS_DupValue(ctx, prev_entry);
    defer JS_FreeValue(ctx, committed_entry);
    if (std.mem.eql(u8, nt_slice, "push")) {
        const new_arr = JS_NewArray(ctx);
        let i: i32 = 0;
        while (i <= cur_idx) : (i += 1) {
            const existing_e = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(i)) };
            * = unsafe { JS_SetPropertyUint32(ctx, new_arr, @intCast(i), existing_e) };
        }
        const new_idx = cur_idx + 1;
        const new_entry = navCreateEntry(ctx, nav_obj, final_url_val, dest_key, dest_id, new_idx, same_doc, state_val);
        if (!jsIsException(new_entry)) {
            JS_FreeValue(ctx, committed_entry);
            committed_entry = JS_DupValue(ctx, new_entry);
            unsafe {
                * = JS_SetPropertyUint32(ctx, new_arr, @intCast(new_idx), new_entry);
                * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_entries", new_arr, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_index", jsInt(new_idx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
            if (bump_joint) {
                navBumpJointHistoryExtra(ctx, top_g, realm_g);
                navRecordJointPush(ctx, top_g, nav_obj, prev_entry, dest_key, cur_idx, new_idx);
            }
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, new_arr);
        }
    } else if (std.mem.eql(u8, nt_slice, "replace")) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, prev_entry, "__nhe_index", jsInt(-1), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        const new_entry = navCreateEntry(ctx, nav_obj, final_url_val, dest_key, dest_id, cur_idx, same_doc, state_val);
        if (!jsIsException(new_entry)) {
            JS_FreeValue(ctx, committed_entry);
            committed_entry = JS_DupValue(ctx, new_entry);
            unsafe {
                * = JS_SetPropertyUint32(ctx, entries, @intCast(cur_idx), new_entry);
                * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_index", jsInt(cur_idx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    } else if (std.mem.eql(u8, nt_slice, "reload")) {
        if (has_state) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, prev_entry, "__nhe_state", JS_DupValue(ctx, state_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        }
    } else if (std.mem.eql(u8, nt_slice, "traverse")) {
        JS_FreeValue(ctx, committed_entry);
        committed_entry = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(target_idx)) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_index", jsInt(target_idx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }

    let do_hash_update = orig_hash_change;
    if (!do_hash_update && has_redirect) {
        const prev_url = unsafe { JS_GetPropertyStr(ctx, prev_entry, "__nhe_url") };
        do_hash_update = navCheckHashChange(ctx, prev_url, final_url_val);
        JS_FreeValue(ctx, prev_url);
    }
    if (do_hash_update) {
        navUpdateLocationHash(ctx, realm_g, final_url_val);
    }

    const state_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, state_obj);
    unsafe {
        * = JS_SetPropertyStr(ctx, state_obj, "pending", jsInt(0));
        * = JS_SetPropertyStr(ctx, state_obj, "failed", jsBool(false));
        * = JS_SetPropertyStr(ctx, state_obj, "focusSeq", jsInt(focus_seq));
        if (focus_reset_v.tag == JS_TAG_STRING) {
            * = JS_SetPropertyStr(ctx, state_obj, "focusReset", JS_DupValue(ctx, focus_reset_v));
        } else {
            * = JS_SetPropertyStr(ctx, state_obj, "focusReset", jsNewString(ctx, "after-transition"));
        }
        if (scroll_behavior_v.tag == JS_TAG_STRING) {
            * = JS_SetPropertyStr(ctx, state_obj, "scroll", JS_DupValue(ctx, scroll_behavior_v));
        } else {
            * = JS_SetPropertyStr(ctx, state_obj, "scroll", jsNewString(ctx, "after-transition"));
        }
        * = JS_SetPropertyStr(ctx, state_obj, "ev", JS_DupValue(ctx, ev));
        * = JS_SetPropertyStr(ctx, state_obj, "targetUrl", JS_DupValue(ctx, final_url_val));
    }
    navSetOngoing(ctx, nav_obj, ev, state_obj, rej_f);

    navSaveEntryScroll(ctx, realm_g, prev_entry);
    navDispatchCurrentEntryChange(ctx, nav_obj, nt_val, prev_entry);
    if (navStateIsFailed(ctx, state_obj)) {
        if (JS_IsFunction(ctx, res_c)) {
            let ca: [1]JSValue = [committed_entry];
            const cr = unsafe { JS_Call(ctx, res_c, jsUndefined(), 1, @ptrCast(&ca[0])) };
            if (jsIsException(cr)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, cr);
        }
        return;
    }

    const handlers = unsafe { JS_GetPropertyStr(ctx, ev, "_interceptHandlers") };
    defer JS_FreeValue(ctx, handlers);
    const h_len = navGetArrayLen(ctx, handlers);

    const p_ctor = unsafe { JS_GetPropertyStr(ctx, realm_g, "Promise") };
    const p_resolve_fn = if (JS_IsFunction(ctx, p_ctor)) unsafe { JS_GetPropertyStr(ctx, p_ctor, "resolve") } else jsUndefined();
    defer {
        JS_FreeValue(ctx, p_ctor);
        JS_FreeValue(ctx, p_resolve_fn);
    }
    let pending: i32 = 0;
    let sync_failed = false;
    let sync_err = jsUndefined();

    let hi: u32 = 0;
    while (hi < h_len) : (hi += 1) {
        const hfn = unsafe { JS_GetPropertyUint32(ctx, handlers, hi) };
        if (JS_IsFunction(ctx, hfn)) {
            let empty_args: [1]JSValue = [jsUndefined()];
            const hr = unsafe { JS_Call(ctx, hfn, jsUndefined(), 0, @ptrCast(&empty_args[0])) };
            if (jsIsException(hr)) {
                sync_failed = true;
                sync_err = JS_GetException(ctx);
                JS_FreeValue(ctx, hfn);
                break;
            }
            if (JS_IsFunction(ctx, p_resolve_fn)) {
                let r_args: [1]JSValue = [hr];
                const hp = unsafe { JS_Call(ctx, p_resolve_fn, p_ctor, 1, @ptrCast(&r_args[0])) };
                JS_FreeValue(ctx, hr);
                if (jsIsException(hp)) {
                    sync_failed = true;
                    sync_err = JS_GetException(ctx);
                    JS_FreeValue(ctx, hfn);
                    break;
                }
                const hp_then = unsafe { JS_GetPropertyStr(ctx, hp, "then") };
                if (JS_IsFunction(ctx, hp_then)) {
                    pending += 1;
                    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "pending", jsInt(pending)); }
                    let ok_data: [4]JSValue = [nav_obj, res_f, state_obj, committed_entry];
                    let err_data: [4]JSValue = [nav_obj, rej_f, state_obj, ev];
                    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_intercept_on_ok, "onFulfilled", 1, 0, 4, @ptrCast(&ok_data[0])) };
                    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_intercept_on_err, "onRejected", 1, 0, 4, @ptrCast(&err_data[0])) };
                    let targs: [2]JSValue = [on_ok, on_err];
                    const tr = unsafe { JS_Call(ctx, hp_then, hp, 2, @ptrCast(&targs[0])) };
                    if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx));
                    JS_FreeValue(ctx, tr);
                    JS_FreeValue(ctx, on_ok);
                    JS_FreeValue(ctx, on_err);
                }
                JS_FreeValue(ctx, hp_then);
                JS_FreeValue(ctx, hp);
            } else {
                JS_FreeValue(ctx, hr);
            }
        }
        JS_FreeValue(ctx, hfn);
    }

    if (JS_IsFunction(ctx, res_c)) {
        let ca: [1]JSValue = [committed_entry];
        const cr = unsafe { JS_Call(ctx, res_c, jsUndefined(), 1, @ptrCast(&ca[0])) };
        if (jsIsException(cr)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, cr);
    }

    if (std.mem.eql(u8, nt_slice, "traverse") && !navIsDetached(ctx, nav_obj)) {
        const ps_hs_v = unsafe { JS_GetPropertyStr(ctx, committed_entry, "__nhe_historyState") };
        const ps_hs_exc = jsIsException(ps_hs_v);
        if (ps_hs_exc) JS_FreeValue(ctx, JS_GetException(ctx));
        const ps_src = if (!ps_hs_exc && !jsIsUndefined(ps_hs_v)) ps_hs_v else state_val;
        const cloned_ps_state = navCloneState(ctx, ps_src);
        if (!ps_hs_exc) JS_FreeValue(ctx, ps_hs_v);
        if (jsIsException(cloned_ps_state)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            navDispatchPopState(ctx, realm_g, jsUndefined());
        } else {
            navDispatchPopState(ctx, realm_g, cloned_ps_state);
            JS_FreeValue(ctx, cloned_ps_state);
        }
    }

    if (sync_failed) {
        if (!navStateIsFailed(ctx, state_obj)) {
            unsafe { * = JS_SetPropertyStr(ctx, state_obj, "failed", jsBool(true)); }
            navClearOngoing(ctx, nav_obj);
            navAbortEventSignal(ctx, ev, sync_err);
            navMaybeResetFocus(ctx, nav_obj, state_obj);
            navDispatchErrorEvent(ctx, nav_obj, sync_err);
            navRejectTransitionFinished(ctx, nav_obj, sync_err);
            navClearTransition(ctx, nav_obj);
            let a: [1]JSValue = [sync_err];
            const r = unsafe { JS_Call(ctx, rej_f, jsUndefined(), 1, @ptrCast(&a[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, sync_err);
    } else if (pending == 0) {
        if (!navStateIsFailed(ctx, state_obj)) {
            navClearOngoing(ctx, nav_obj);
            navMaybeScroll(ctx, nav_obj, state_obj);
            navMaybeResetFocus(ctx, nav_obj, state_obj);
            navDispatchSimpleEvent(ctx, nav_obj, "navigatesuccess");
            navResolveTransitionFinished(ctx, nav_obj);
            navClearTransition(ctx, nav_obj);
            let a: [1]JSValue = [committed_entry];
            const r = unsafe { JS_Call(ctx, res_f, jsUndefined(), 1, @ptrCast(&a[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r);
        }
    }
}

@c fn qjs_nav_precommit_on_ok(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const pstate = unsafe { func_data[0] };
    if (navStateIsFailed(ctx, pstate)) return jsUndefined();
    const pv = unsafe { JS_GetPropertyStr(ctx, pstate, "pending") };
    let pending: i32 = 0;
    * = unsafe { JS_ToInt32(ctx, &pending, pv) };
    JS_FreeValue(ctx, pv);
    pending -= 1;
    unsafe { * = JS_SetPropertyStr(ctx, pstate, "pending", jsInt(pending)); }
    if (pending <= 0) {
        navPrecommitCommit(ctx, pstate);
    }
    return jsUndefined();
}

@c fn qjs_nav_precommit_on_err(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const pstate = unsafe { func_data[0] };
    const err_val = wmGetArg(argc, argv, 0);
    navPrecommitFail(ctx, pstate, err_val);
    return jsUndefined();
}

fn navStartPrecommit(
    ctx: *JSContext,
    nav_obj: JSValue,
    ev: JSValue,
    nt_val: JSValue,
    prev_entry: JSValue,
    entries: JSValue,
    cur_idx: i32,
    target_idx: i32,
    target_url_val: JSValue,
    dest_key: JSValue,
    dest_id: JSValue,
    same_doc: bool,
    hash_change: bool,
    has_state: bool,
    state_val: JSValue,
    bump_joint: bool,
    committed_p: JSValue,
    finished_p: JSValue,
    res_c: JSValue,
    rej_c: JSValue,
    res_f: JSValue,
    rej_f: JSValue,
) {
    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, realm_g);

    const to_dest = unsafe { JS_GetPropertyStr(ctx, ev, "__ne_destination") };
    defer JS_FreeValue(ctx, to_dest);
    const trans_obj = navCreateTransition(ctx, nt_val, prev_entry, to_dest, committed_p, finished_p);
    if (!jsIsException(trans_obj)) {
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_transition", trans_obj, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
    } else {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }

    const pstate = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, pstate);
    const ev_fr = unsafe { JS_GetPropertyStr(ctx, ev, "_focusReset") };
    const ev_sc = unsafe { JS_GetPropertyStr(ctx, ev, "_scroll") };
    let start_focus_seq: i32 = 0;
    {
        const doc_s = unsafe { JS_GetPropertyStr(ctx, realm_g, "document") };
        if (doc_s.tag == JS_TAG_OBJECT) {
            const sv = unsafe { JS_GetPropertyStr(ctx, doc_s, "_focusChangeSeq") };
            if (!jsIsUndefined(sv) && !jsIsNull(sv)) * = unsafe { JS_ToInt32(ctx, &start_focus_seq, sv) };
            JS_FreeValue(ctx, sv);
        }
        JS_FreeValue(ctx, doc_s);
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, pstate, "pending", jsInt(0));
        * = JS_SetPropertyStr(ctx, pstate, "failed", jsBool(false));
        * = JS_SetPropertyStr(ctx, pstate, "nav_obj", JS_DupValue(ctx, nav_obj));
        * = JS_SetPropertyStr(ctx, pstate, "ev", JS_DupValue(ctx, ev));
        * = JS_SetPropertyStr(ctx, pstate, "nt_val", JS_DupValue(ctx, nt_val));
        * = JS_SetPropertyStr(ctx, pstate, "prev_entry", JS_DupValue(ctx, prev_entry));
        * = JS_SetPropertyStr(ctx, pstate, "entries", JS_DupValue(ctx, entries));
        * = JS_SetPropertyStr(ctx, pstate, "cur_idx", jsInt(cur_idx));
        * = JS_SetPropertyStr(ctx, pstate, "target_idx", jsInt(target_idx));
        * = JS_SetPropertyStr(ctx, pstate, "target_url", JS_DupValue(ctx, target_url_val));
        * = JS_SetPropertyStr(ctx, pstate, "redirect_url", jsUndefined());
        * = JS_SetPropertyStr(ctx, pstate, "dest_key", JS_DupValue(ctx, dest_key));
        * = JS_SetPropertyStr(ctx, pstate, "dest_id", JS_DupValue(ctx, dest_id));
        * = JS_SetPropertyStr(ctx, pstate, "same_doc", jsBool(same_doc));
        * = JS_SetPropertyStr(ctx, pstate, "hash_change", jsBool(hash_change));
        * = JS_SetPropertyStr(ctx, pstate, "has_state", jsBool(has_state));
        * = JS_SetPropertyStr(ctx, pstate, "state_val", JS_DupValue(ctx, state_val));
        * = JS_SetPropertyStr(ctx, pstate, "bump_joint", jsBool(bump_joint));
        * = JS_SetPropertyStr(ctx, pstate, "focus_seq", jsInt(start_focus_seq));
        if (ev_fr.tag == JS_TAG_STRING) {
            * = JS_SetPropertyStr(ctx, pstate, "focus_reset", ev_fr);
        } else {
            JS_FreeValue(ctx, ev_fr);
            * = JS_SetPropertyStr(ctx, pstate, "focus_reset", jsNewString(ctx, "after-transition"));
        }
        if (ev_sc.tag == JS_TAG_STRING) {
            * = JS_SetPropertyStr(ctx, pstate, "scroll_behavior", ev_sc);
        } else {
            JS_FreeValue(ctx, ev_sc);
            * = JS_SetPropertyStr(ctx, pstate, "scroll_behavior", jsNewString(ctx, "after-transition"));
        }
        * = JS_SetPropertyStr(ctx, pstate, "res_c", JS_DupValue(ctx, res_c));
        * = JS_SetPropertyStr(ctx, pstate, "rej_c", JS_DupValue(ctx, rej_c));
        * = JS_SetPropertyStr(ctx, pstate, "res_f", JS_DupValue(ctx, res_f));
        * = JS_SetPropertyStr(ctx, pstate, "rej_f", JS_DupValue(ctx, rej_f));
    }
    navSetOngoing(ctx, nav_obj, ev, pstate, rej_f);

    const controller = JS_NewObjectClass(ctx, g_nav_precommit_ctrl_class_id);
    if (jsIsException(controller)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    defer JS_FreeValue(ctx, controller);
    unsafe {
        JS_SetOpaque(controller, @ptrFromInt(1));
        * = JS_DefinePropertyValueStr(ctx, controller, "_pstate", JS_DupValue(ctx, pstate), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, controller, "_npc_committed", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, controller, "_npc_finished", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, controller, "_npc_detached", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_SetPropertyStr(ctx, pstate, "controller", JS_DupValue(ctx, controller));
    }

    const pc_handlers = unsafe { JS_GetPropertyStr(ctx, ev, "_precommitHandlers") };
    defer JS_FreeValue(ctx, pc_handlers);
    const pc_len = navGetArrayLen(ctx, pc_handlers);

    const p_ctor = unsafe { JS_GetPropertyStr(ctx, realm_g, "Promise") };
    const p_resolve_fn = if (JS_IsFunction(ctx, p_ctor)) unsafe { JS_GetPropertyStr(ctx, p_ctor, "resolve") } else jsUndefined();
    defer {
        JS_FreeValue(ctx, p_ctor);
        JS_FreeValue(ctx, p_resolve_fn);
    }

    let pending: i32 = 0;
    let sync_failed = false;
    let sync_err = jsUndefined();

    if (ev.tag == JS_TAG_OBJECT) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, ev, "__nav_in_precommit", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
    let pi: u32 = 0;
    while (pi < pc_len) : (pi += 1) {
        const pfn = unsafe { JS_GetPropertyUint32(ctx, pc_handlers, pi) };
        if (JS_IsFunction(ctx, pfn)) {
            let cargs: [1]JSValue = [controller];
            const pr = unsafe { JS_Call(ctx, pfn, jsUndefined(), 1, @ptrCast(&cargs[0])) };
            if (jsIsException(pr)) {
                sync_failed = true;
                sync_err = JS_GetException(ctx);
                JS_FreeValue(ctx, pfn);
                break;
            }
            if (JS_IsFunction(ctx, p_resolve_fn)) {
                let r_args: [1]JSValue = [pr];
                const pp = unsafe { JS_Call(ctx, p_resolve_fn, p_ctor, 1, @ptrCast(&r_args[0])) };
                JS_FreeValue(ctx, pr);
                if (jsIsException(pp)) {
                    sync_failed = true;
                    sync_err = JS_GetException(ctx);
                    JS_FreeValue(ctx, pfn);
                    break;
                }
                const pp_then = unsafe { JS_GetPropertyStr(ctx, pp, "then") };
                if (JS_IsFunction(ctx, pp_then)) {
                    pending += 1;
                    unsafe { * = JS_SetPropertyStr(ctx, pstate, "pending", jsInt(pending)); }
                    let cb_data: [1]JSValue = [pstate];
                    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_precommit_on_ok, "onFulfilled", 1, 0, 1, @ptrCast(&cb_data[0])) };
                    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_precommit_on_err, "onRejected", 1, 0, 1, @ptrCast(&cb_data[0])) };
                    let targs: [2]JSValue = [on_ok, on_err];
                    const tr = unsafe { JS_Call(ctx, pp_then, pp, 2, @ptrCast(&targs[0])) };
                    if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx));
                    JS_FreeValue(ctx, tr);
                    JS_FreeValue(ctx, on_ok);
                    JS_FreeValue(ctx, on_err);
                }
                JS_FreeValue(ctx, pp_then);
                JS_FreeValue(ctx, pp);
            } else {
                JS_FreeValue(ctx, pr);
            }
        }
        JS_FreeValue(ctx, pfn);
    }

    if (sync_failed) {
        navPrecommitFail(ctx, pstate, sync_err);
        JS_FreeValue(ctx, sync_err);
    } else if (pending == 0) {
        navPrecommitCommit(ctx, pstate);
    }
}

fn navIsUsableBaseUrl(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_STRING) return false;
    let s_len: usize = 0;
    const s_ptr = wmToStringSlice(ctx, val, &s_len);
    if (s_ptr == null) return false;
    defer JS_FreeCString(ctx, s_ptr);
    const s = unsafe { s_ptr.?[0..s_len] };
    return s.len > 0 && !std.mem.eql(u8, s, "about:blank");
}

fn navGetWindowBaseUrl(ctx: *JSContext, win_obj: JSValue): JSValue {
    if (win_obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const doc = unsafe { JS_GetPropertyStr(ctx, win_obj, "document") };
    if (!jsIsException(doc) && doc.tag == JS_TAG_OBJECT) {
        const g = JS_GetGlobalObject(ctx);
        const comp_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_computeDocumentBaseURI") };
        JS_FreeValue(ctx, g);
        if (!jsIsException(comp_fn) && JS_IsFunction(ctx, comp_fn)) {
            let cargs: [1]JSValue = [doc];
            const cb = unsafe { JS_Call(ctx, comp_fn, jsUndefined(), 1, @ptrCast(&cargs[0])) };
            JS_FreeValue(ctx, comp_fn);
            if (!jsIsException(cb) && navIsUsableBaseUrl(ctx, cb)) {
                JS_FreeValue(ctx, doc);
                return cb;
            }
            if (jsIsException(cb)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, cb);
        } else {
            if (jsIsException(comp_fn)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, comp_fn);
        }
        const b = unsafe { JS_GetPropertyStr(ctx, doc, "baseURI") };
        if (!jsIsException(b) && navIsUsableBaseUrl(ctx, b)) {
            JS_FreeValue(ctx, doc);
            return b;
        }
        if (jsIsException(b)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, b);
    } else if (jsIsException(doc)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, doc);
    const loc = unsafe { JS_GetPropertyStr(ctx, win_obj, "location") };
    if (!jsIsException(loc) && loc.tag == JS_TAG_OBJECT) {
        const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        if (!jsIsException(href) && navIsUsableBaseUrl(ctx, href)) {
            JS_FreeValue(ctx, loc);
            return href;
        }
        if (jsIsException(href)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, href);
    } else if (jsIsException(loc)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, loc);
    return jsUndefined();
}

fn navGetEffectiveBaseUrl(ctx: *JSContext, nav_obj: JSValue, cur_url: JSValue): JSValue {
    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, realm_g);
    const rb = navGetWindowBaseUrl(ctx, realm_g);
    if (navIsUsableBaseUrl(ctx, rb)) return rb;
    JS_FreeValue(ctx, rb);
    if (navIsUsableBaseUrl(ctx, cur_url)) return JS_DupValue(ctx, cur_url);
    const parent_w = unsafe { JS_GetPropertyStr(ctx, realm_g, "parent") };
    if (!jsIsException(parent_w) && parent_w.tag == JS_TAG_OBJECT) {
        const pb = navGetWindowBaseUrl(ctx, parent_w);
        if (navIsUsableBaseUrl(ctx, pb)) {
            JS_FreeValue(ctx, parent_w);
            return pb;
        }
        JS_FreeValue(ctx, pb);
    } else if (jsIsException(parent_w)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, parent_w);
    const top_g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, top_g);
    const tb = navGetWindowBaseUrl(ctx, top_g);
    if (navIsUsableBaseUrl(ctx, tb)) return tb;
    JS_FreeValue(ctx, tb);
    return JS_DupValue(ctx, cur_url);
}

fn navTryResolveUrl(ctx: *JSContext, url_val: JSValue, base_val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (JS_IsFunction(ctx, url_ctor)) {
        let base_len: usize = 0;
        const base_ptr = wmToStringSlice(ctx, base_val, &base_len);
        const has_base = base_ptr != null && base_len > 0;
        if (base_ptr != null) JS_FreeCString(ctx, base_ptr);
        if (has_base) {
            let cargs: [2]JSValue = [url_val, base_val];
            const uobj = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&cargs[0])) };
            if (!jsIsException(uobj)) {
                const href = unsafe { JS_GetPropertyStr(ctx, uobj, "href") };
                JS_FreeValue(ctx, uobj);
                if (!jsIsException(href)) return href;
                return href;
            }
            return uobj;
        } else {
            let cargs: [1]JSValue = [url_val];
            const uobj = unsafe { JS_CallConstructor(ctx, url_ctor, 1, @ptrCast(&cargs[0])) };
            if (!jsIsException(uobj)) {
                const href = unsafe { JS_GetPropertyStr(ctx, uobj, "href") };
                JS_FreeValue(ctx, uobj);
                if (!jsIsException(href)) return href;
                return href;
            }
            return uobj;
        }
    }
    return JS_DupValue(ctx, url_val);
}

fn navResolveUrl(ctx: *JSContext, url_val: JSValue, base_val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (JS_IsFunction(ctx, url_ctor)) {
        let base_len: usize = 0;
        const base_ptr = wmToStringSlice(ctx, base_val, &base_len);
        const has_base = base_ptr != null && base_len > 0;
        if (base_ptr != null) JS_FreeCString(ctx, base_ptr);
        if (has_base) {
            let cargs: [2]JSValue = [url_val, base_val];
            const uobj = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&cargs[0])) };
            if (!jsIsException(uobj)) {
                const href = unsafe { JS_GetPropertyStr(ctx, uobj, "href") };
                JS_FreeValue(ctx, uobj);
                if (!jsIsException(href)) return href;
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
    }
    return JS_DupValue(ctx, url_val);
}

fn navSplitHash(s: []const u8): usize {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '#') return i;
    }
    return s.len;
}

fn navCheckHashChange(ctx: *JSContext, cur_url_val: JSValue, target_url_val: JSValue): bool {
    let c_len: usize = 0;
    const c_ptr = wmToStringSlice(ctx, cur_url_val, &c_len);
    if (c_ptr == null) return false;
    defer JS_FreeCString(ctx, c_ptr);
    let t_len: usize = 0;
    const t_ptr = wmToStringSlice(ctx, target_url_val, &t_len);
    if (t_ptr == null) return false;
    defer JS_FreeCString(ctx, t_ptr);
    const cs = unsafe { c_ptr.?[0..c_len] };
    const ts = unsafe { t_ptr.?[0..t_len] };
    const c_hash = navSplitHash(cs);
    const t_hash = navSplitHash(ts);
    const c_base = cs[0..c_hash];
    const t_base = ts[0..t_hash];
    if (!std.mem.eql(u8, c_base, t_base)) return false;
    return !std.mem.eql(u8, cs[c_hash..], ts[t_hash..]);
}

fn navIsSameDocument(ctx: *JSContext, cur_url_val: JSValue, target_url_val: JSValue): bool {
    let c_len: usize = 0;
    const c_ptr = wmToStringSlice(ctx, cur_url_val, &c_len);
    if (c_ptr == null) return false;
    defer JS_FreeCString(ctx, c_ptr);
    let t_len: usize = 0;
    const t_ptr = wmToStringSlice(ctx, target_url_val, &t_len);
    if (t_ptr == null) return false;
    defer JS_FreeCString(ctx, t_ptr);
    const cs = unsafe { c_ptr.?[0..c_len] };
    const ts = unsafe { t_ptr.?[0..t_len] };
    const c_hash = navSplitHash(cs);
    const t_hash = navSplitHash(ts);
    return std.mem.eql(u8, cs[0..c_hash], ts[0..t_hash]);
}

fn navIsExactSameUrl(ctx: *JSContext, cur_url_val: JSValue, target_url_val: JSValue): bool {
    let c_len: usize = 0;
    const c_ptr = wmToStringSlice(ctx, cur_url_val, &c_len);
    if (c_ptr == null) return false;
    defer JS_FreeCString(ctx, c_ptr);
    let t_len: usize = 0;
    const t_ptr = wmToStringSlice(ctx, target_url_val, &t_len);
    if (t_ptr == null) return false;
    defer JS_FreeCString(ctx, t_ptr);
    return std.mem.eql(u8, unsafe { c_ptr.?[0..c_len] }, unsafe { t_ptr.?[0..t_len] });
}

fn navIsFileUrlVal(ctx: *JSContext, url_val: JSValue): bool {
    let u_len: usize = 0;
    const u_ptr = wmToStringSlice(ctx, url_val, &u_len);
    if (u_ptr == null) return false;
    defer JS_FreeCString(ctx, u_ptr);
    const us = unsafe { u_ptr.?[0..u_len] };
    return us.len >= 5 && std.ascii.eqlIgnoreCase(us[0..5], "file:");
}

fn navIsJavaScriptUrlVal(ctx: *JSContext, url_val: JSValue): bool {
    let u_len: usize = 0;
    const u_ptr = wmToStringSlice(ctx, url_val, &u_len);
    if (u_ptr == null) return false;
    defer JS_FreeCString(ctx, u_ptr);
    const us = unsafe { u_ptr.?[0..u_len] };
    return us.len >= 11 && std.ascii.eqlIgnoreCase(us[0..11], "javascript:");
}

fn navUpdateLocationUrl(ctx: *JSContext, realm_g: JSValue, target_url_val: JSValue) {
    if (realm_g.tag != JS_TAG_OBJECT) return;
    const hist = unsafe { JS_GetPropertyStr(ctx, realm_g, "history") };
    defer JS_FreeValue(ctx, hist);
    if (hist.tag != JS_TAG_OBJECT) return;
    const rs_fn = unsafe { JS_GetPropertyStr(ctx, hist, "replaceState") };
    defer JS_FreeValue(ctx, rs_fn);
    if (!JS_IsFunction(ctx, rs_fn)) return;
    const empty_title = jsNewString(ctx, "");
    defer JS_FreeValue(ctx, empty_title);
    unsafe { * = JS_DefinePropertyValueStr(ctx, realm_g, "__capsurf_skip_nav_sync", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    let rs_args: [3]JSValue = [jsNull(), empty_title, target_url_val];
    const rsr = unsafe { JS_Call(ctx, rs_fn, hist, 3, @ptrCast(&rs_args[0])) };
    if (jsIsException(rsr)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, rsr);
    unsafe { * = JS_DefinePropertyValueStr(ctx, realm_g, "__capsurf_skip_nav_sync", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
}

fn navUpdateLocationHash(ctx: *JSContext, realm_g: JSValue, target_url_val: JSValue) {
    let t_len: usize = 0;
    const t_ptr = wmToStringSlice(ctx, target_url_val, &t_len);
    if (t_ptr == null) return;
    defer JS_FreeCString(ctx, t_ptr);
    const ts = unsafe { t_ptr.?[0..t_len] };
    const t_hash = navSplitHash(ts);
    if (realm_g.tag != JS_TAG_OBJECT) return;
    const loc = unsafe { JS_GetPropertyStr(ctx, realm_g, "location") };
    defer JS_FreeValue(ctx, loc);
    if (loc.tag == JS_TAG_OBJECT) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, realm_g, "__capsurf_skip_nav_sync", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        const set_no_nav = unsafe { JS_GetPropertyStr(ctx, loc, "_setCurrentNoNav") };
        if (!jsIsException(set_no_nav) && JS_IsFunction(ctx, set_no_nav)) {
            let sargs: [1]JSValue = [target_url_val];
            const sr = unsafe { JS_Call(ctx, set_no_nav, loc, 1, @ptrCast(&sargs[0])) };
            if (jsIsException(sr)) swClearExc(ctx) else JS_FreeValue(ctx, sr);
        } else {
            if (jsIsException(set_no_nav)) swClearExc(ctx);
            const hval = jsNewString(ctx, ts[t_hash..]);
            const hr = unsafe { JS_SetPropertyStr(ctx, loc, "hash", hval) };
            if (hr < 0) swClearExc(ctx);
        }
        if (!jsIsException(set_no_nav)) JS_FreeValue(ctx, set_no_nav);
        unsafe { * = JS_DefinePropertyValueStr(ctx, realm_g, "__capsurf_skip_nav_sync", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
}

fn navRealmWillNavigateIframe(ctx: *JSContext, top_g: JSValue, realm_g: JSValue): bool {
    if (realm_g.tag != JS_TAG_OBJECT || top_g.tag != JS_TAG_OBJECT) return false;
    let iframe_el = unsafe { JS_GetPropertyStr(ctx, realm_g, "_frameElement") };
    if (jsIsException(iframe_el)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        iframe_el = jsUndefined();
    }
    if (iframe_el.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, iframe_el);
        iframe_el = jsUndefined();
        const doc = unsafe { JS_GetPropertyStr(ctx, realm_g, "document") };
        if (jsIsException(doc)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else if (doc.tag == JS_TAG_OBJECT) {
            iframe_el = unsafe { JS_GetPropertyStr(ctx, doc, "_iframeElement") };
            if (jsIsException(iframe_el)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                iframe_el = jsUndefined();
            }
        }
        JS_FreeValue(ctx, doc);
    }
    const has_iframe = iframe_el.tag == JS_TAG_OBJECT;
    JS_FreeValue(ctx, iframe_el);
    if (!has_iframe) return false;
    const nav_iframe_fn = unsafe { JS_GetPropertyStr(ctx, top_g, "__capsurf_navigate_iframe") };
    const is_fn = JS_IsFunction(ctx, nav_iframe_fn);
    JS_FreeValue(ctx, nav_iframe_fn);
    return is_fn;
}

fn navMaybeNavigateIframe(
    ctx: *JSContext,
    top_g: JSValue,
    realm_g: JSValue,
    target_url_val: JSValue,
    nt_slice: []const u8,
) {
    if (realm_g.tag != JS_TAG_OBJECT || top_g.tag != JS_TAG_OBJECT) return;
    let iframe_el = unsafe { JS_GetPropertyStr(ctx, realm_g, "_frameElement") };
    if (jsIsException(iframe_el)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        iframe_el = jsUndefined();
    }
    if (iframe_el.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, iframe_el);
        iframe_el = jsUndefined();
        const doc = unsafe { JS_GetPropertyStr(ctx, realm_g, "document") };
        if (jsIsException(doc)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else if (doc.tag == JS_TAG_OBJECT) {
            iframe_el = unsafe { JS_GetPropertyStr(ctx, doc, "_iframeElement") };
            if (jsIsException(iframe_el)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                iframe_el = jsUndefined();
            }
        }
        JS_FreeValue(ctx, doc);
    }
    defer JS_FreeValue(ctx, iframe_el);
    if (iframe_el.tag != JS_TAG_OBJECT) return;

    const nav_iframe_fn = unsafe { JS_GetPropertyStr(ctx, top_g, "__capsurf_navigate_iframe") };
    defer JS_FreeValue(ctx, nav_iframe_fn);
    if (!JS_IsFunction(ctx, nav_iframe_fn)) return;

    let opts_type: []const u8 = "";
    if (std.mem.eql(u8, nt_slice, "reload")) {
        opts_type = "reload";
    } else if (std.mem.eql(u8, nt_slice, "replace")) {
        opts_type = "replace";
    } else if (std.mem.eql(u8, nt_slice, "traverse")) {
        opts_type = "back_forward";
    }

    if (opts_type.len > 0) {
        const opts = JS_NewObject(ctx);
        if (jsIsException(opts)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            return;
        }
        defer JS_FreeValue(ctx, opts);
        unsafe {
            * = JS_SetPropertyStr(ctx, opts, "type", jsNewString(ctx, opts_type));
            if (std.mem.eql(u8, opts_type, "reload")) {
                * = JS_SetPropertyStr(ctx, opts, "cache", jsNewString(ctx, "no-cache"));
                * = JS_SetPropertyStr(ctx, opts, "isReloadNavigation", jsBool(true));
            }
        }
        let nargs: [3]JSValue = [iframe_el, target_url_val, opts];
        const nr = unsafe { JS_Call(ctx, nav_iframe_fn, top_g, 3, @ptrCast(&nargs[0])) };
        if (jsIsException(nr)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, nr);
    } else {
        let nargs: [2]JSValue = [iframe_el, target_url_val];
        const nr = unsafe { JS_Call(ctx, nav_iframe_fn, top_g, 2, @ptrCast(&nargs[0])) };
        if (jsIsException(nr)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, nr);
    }
}

fn navPerformNavigationWithCaps(
    ctx: *JSContext,
    nav_obj: JSValue,
    nav_type_str: [*:0]const u8,
    target_url_val: JSValue,
    target_idx: i32,
    dest_key: JSValue,
    dest_id: JSValue,
    state_val: JSValue,
    has_state: bool,
    info_val: JSValue,
    same_doc: bool,
    has_outer: bool,
    outer_committed_p: JSValue,
    outer_finished_p: JSValue,
    outer_res_c: JSValue,
    outer_rej_c: JSValue,
    outer_res_f: JSValue,
    outer_rej_f: JSValue,
): JSValue {
    const entries = navEnsureEntries(ctx, nav_obj);
    if (jsIsException(entries)) return entries;
    defer JS_FreeValue(ctx, entries);
    const cur_idx = navGetCurrentIndex(ctx, nav_obj);
    const prev_entry = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(cur_idx)) };
    defer JS_FreeValue(ctx, prev_entry);
    const cur_url = unsafe { JS_GetPropertyStr(ctx, prev_entry, "__nhe_url") };
    defer JS_FreeValue(ctx, cur_url);

    // Abort any previous ongoing intercepted navigation before starting the new one.
    let abort_guard: u32 = 0;
    while (abort_guard < 32) : (abort_guard += 1) {
        const ongoing_chk = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_ongoing_ev") };
        const has_ongoing = ongoing_chk.tag == JS_TAG_OBJECT;
        if (jsIsException(ongoing_chk)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, ongoing_chk);
        }
        if (!has_ongoing) break;
        navAbortOngoing(ctx, nav_obj);
    }

    const hash_change = same_doc && navCheckHashChange(ctx, cur_url, target_url_val);
    const is_traverse = std.mem.eql(u8, std.mem.span(nav_type_str), "traverse");
    const ev_dest_key = if (is_traverse) dest_key else jsNewString(ctx, "");
    const ev_dest_id = if (is_traverse) dest_id else jsNewString(ctx, "");
    const ev_dest_idx: i32 = if (is_traverse) target_idx else -1;
    const dest = navCreateDest(ctx, target_url_val, ev_dest_key, ev_dest_id, ev_dest_idx, same_doc, state_val);
    if (!is_traverse) {
        JS_FreeValue(ctx, ev_dest_key);
        JS_FreeValue(ctx, ev_dest_id);
    }
    if (jsIsException(dest)) return dest;
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, dest, "__nd_owner", JS_DupValue(ctx, nav_obj), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    if (is_traverse) {
        const entries_arr = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_entries") };
        if (entries_arr.tag == JS_TAG_OBJECT) {
            const target_entry = unsafe { JS_GetPropertyUint32(ctx, entries_arr, @intCast(target_idx)) };
            if (target_entry.tag == JS_TAG_OBJECT) {
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, dest, "__nd_entry", target_entry, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                }
            } else {
                JS_FreeValue(ctx, target_entry);
            }
        }
        JS_FreeValue(ctx, entries_arr);
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ne_ctor = unsafe { JS_GetPropertyStr(ctx, g, "NavigateEvent") };
    defer JS_FreeValue(ctx, ne_ctor);

    const init_obj = JS_NewObject(ctx);
    const nt_val = jsNewString(ctx, std.mem.span(nav_type_str));
    let can_intercept = same_doc || std.mem.eql(u8, std.mem.span(nav_type_str), "reload");
    if (!can_intercept && !is_traverse) {
        let cur_l: usize = 0;
        let tgt_l: usize = 0;
        const cur_p = wmToStringSlice(ctx, cur_url, &cur_l);
        const tgt_p = wmToStringSlice(ctx, target_url_val, &tgt_l);
        if (cur_p != null && tgt_p != null) {
            const cs = unsafe { cur_p.?[0..cur_l] };
            const ts = unsafe { tgt_p.?[0..tgt_l] };
            if (c_sep := std.mem.indexOf(u8, cs, "://")) {
                if (t_sep := std.mem.indexOf(u8, ts, "://")) {
                    const c_rest = cs[c_sep + 3 ..];
                    const t_rest = ts[t_sep + 3 ..];
                    const c_end = std.mem.indexOfAny(u8, c_rest, "/?#") orelse c_rest.len;
                    const t_end = std.mem.indexOfAny(u8, t_rest, "/?#") orelse t_rest.len;
                    can_intercept = std.ascii.eqlIgnoreCase(cs[0..c_sep], ts[0..t_sep]) &&
                        std.ascii.eqlIgnoreCase(c_rest[0..c_end], t_rest[0..t_end]);
                }
            }
        }
        if (cur_p != null) JS_FreeCString(ctx, cur_p);
        if (tgt_p != null) JS_FreeCString(ctx, tgt_p);
    }
    let cancelable = true;
    if (std.mem.eql(u8, std.mem.span(nav_type_str), "traverse")) {
        if (!same_doc) {
            cancelable = false;
        } else {
            const rg_chk = navGetRealmGlobal(ctx, nav_obj);
            if (navIsIframeRealm(ctx, rg_chk)) {
                cancelable = false;
            }
            JS_FreeValue(ctx, rg_chk);
        }
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(cancelable));
        * = JS_SetPropertyStr(ctx, init_obj, "navigationType", JS_DupValue(ctx, nt_val));
        * = JS_SetPropertyStr(ctx, init_obj, "destination", dest);
        * = JS_SetPropertyStr(ctx, init_obj, "canIntercept", jsBool(can_intercept));
        * = JS_SetPropertyStr(ctx, init_obj, "userInitiated", jsBool(false));
        * = JS_SetPropertyStr(ctx, init_obj, "hashChange", jsBool(hash_change));
        * = JS_SetPropertyStr(ctx, init_obj, "info", JS_DupValue(ctx, info_val));
    }
    const nav_ac = navAttachNewAbortSignal(ctx, g, init_obj);

    let cargs: [2]JSValue = [jsNewString(ctx, "navigate"), init_obj];
    const ev = unsafe { JS_CallConstructor(ctx, ne_ctor, 2, @ptrCast(&cargs[0])) };
    JS_FreeValue(ctx, cargs[0]);
    JS_FreeValue(ctx, cargs[1]);
    if (jsIsException(ev)) {
        JS_FreeValue(ctx, nav_ac);
        JS_FreeValue(ctx, nt_val);
        return ev;
    }
    defer JS_FreeValue(ctx, ev);
    if (nav_ac.tag == JS_TAG_OBJECT) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, ev, "__ne_abort_controller", nav_ac, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    } else {
        JS_FreeValue(ctx, nav_ac);
    }
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, ev, "__nav_trusted", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, ev, "__nav_owner", JS_DupValue(ctx, nav_obj), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, ev, "__nav_dispatching", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    navSetOngoing(ctx, nav_obj, ev, jsNull(), jsNull());

    const skip_navigate_event = navIsInitialAboutBlank(ctx, prev_entry) && !same_doc;
    if (!skip_navigate_event) {
        const dispatch_fn = unsafe { JS_GetPropertyStr(ctx, nav_obj, "dispatchEvent") };
        if (JS_IsFunction(ctx, dispatch_fn)) {
            let dargs: [1]JSValue = [ev];
            const dr = unsafe { JS_Call(ctx, dispatch_fn, nav_obj, 1, @ptrCast(&dargs[0])) };
            if (jsIsException(dr)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, dr);
        }
        JS_FreeValue(ctx, dispatch_fn);
    }
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, ev, "__nav_dispatching", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }

    if (navIsEventAborted(ctx, ev)) {
        JS_FreeValue(ctx, nt_val);
        const realm_g = navGetRealmGlobal(ctx, nav_obj);
        defer JS_FreeValue(ctx, realm_g);
        let exc = jsUndefined();
        const sig = unsafe { JS_GetPropertyStr(ctx, ev, "signal") };
        if (jsIsException(sig)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (sig.tag == JS_TAG_OBJECT) {
                const reason = unsafe { JS_GetPropertyStr(ctx, sig, "reason") };
                if (jsIsException(reason)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else if (!jsIsUndefined(reason)) {
                    exc = reason;
                } else {
                    JS_FreeValue(ctx, reason);
                }
            }
            JS_FreeValue(ctx, sig);
        }
        if (jsIsUndefined(exc)) {
            exc = navMakeDOMExceptionInRealm(ctx, realm_g, "Navigation was aborted.", "AbortError");
        }
        if (has_outer) {
            let a1: [1]JSValue = [exc];
            const r1 = unsafe { JS_Call(ctx, outer_rej_c, jsUndefined(), 1, @ptrCast(&a1[0])) };
            if (jsIsException(r1)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r1);
            let a2: [1]JSValue = [exc];
            const r2 = unsafe { JS_Call(ctx, outer_rej_f, jsUndefined(), 1, @ptrCast(&a2[0])) };
            if (jsIsException(r2)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r2);
            JS_FreeValue(ctx, exc);
            return jsUndefined();
        }
        const p1 = navMakeRejectedPromiseInRealm(ctx, realm_g, exc);
        const p2 = navMakeRejectedPromiseInRealm(ctx, realm_g, exc);
        JS_FreeValue(ctx, exc);
        return navMakeResultPair(ctx, realm_g, p1, p2);
    }

    if (navIsDetached(ctx, nav_obj)) {
        navClearOngoing(ctx, nav_obj);
        JS_FreeValue(ctx, nt_val);
        const realm_g = navGetRealmGlobal(ctx, nav_obj);
        defer JS_FreeValue(ctx, realm_g);
        const abort_exc = navMakeDOMExceptionInRealm(ctx, realm_g, "Navigation was aborted.", "AbortError");
        const pd_fn = unsafe { JS_GetPropertyStr(ctx, ev, "preventDefault") };
        if (JS_IsFunction(ctx, pd_fn)) {
            let empty_pd: [1]JSValue = [jsUndefined()];
            const pdr = unsafe { JS_Call(ctx, pd_fn, ev, 0, @ptrCast(&empty_pd[0])) };
            if (jsIsException(pdr)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, pdr);
        }
        JS_FreeValue(ctx, pd_fn);
        unsafe { * = JS_SetPropertyStr(ctx, ev, "_canceled", jsBool(true)); }
        navAbortEventSignal(ctx, ev, abort_exc);
        if (has_outer) {
            let a1: [1]JSValue = [abort_exc];
            const r1 = unsafe { JS_Call(ctx, outer_rej_c, jsUndefined(), 1, @ptrCast(&a1[0])) };
            if (jsIsException(r1)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r1);
            let a2: [1]JSValue = [abort_exc];
            const r2 = unsafe { JS_Call(ctx, outer_rej_f, jsUndefined(), 1, @ptrCast(&a2[0])) };
            if (jsIsException(r2)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r2);
            JS_FreeValue(ctx, abort_exc);
            return jsUndefined();
        }
        const p1 = navMakeRejectedPromiseInRealm(ctx, realm_g, abort_exc);
        const p2 = navMakeRejectedPromiseInRealm(ctx, realm_g, abort_exc);
        JS_FreeValue(ctx, abort_exc);
        return navMakeResultPair(ctx, realm_g, p1, p2);
    }

    const dp = unsafe { JS_GetPropertyStr(ctx, ev, "defaultPrevented") };
    const prevented = jsToBool(ctx, dp);
    JS_FreeValue(ctx, dp);
    if (prevented) {
        navClearOngoing(ctx, nav_obj);
        JS_FreeValue(ctx, nt_val);
        const realm_g = navGetRealmGlobal(ctx, nav_obj);
        defer JS_FreeValue(ctx, realm_g);
        const exc = navMakeDOMExceptionInRealm(ctx, realm_g, "Navigation was aborted.", "AbortError");
        navAbortEventSignal(ctx, ev, exc);
        navDispatchErrorEvent(ctx, nav_obj, exc);
        if (has_outer) {
            let a1: [1]JSValue = [exc];
            const r1 = unsafe { JS_Call(ctx, outer_rej_c, jsUndefined(), 1, @ptrCast(&a1[0])) };
            if (jsIsException(r1)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r1);
            let a2: [1]JSValue = [exc];
            const r2 = unsafe { JS_Call(ctx, outer_rej_f, jsUndefined(), 1, @ptrCast(&a2[0])) };
            if (jsIsException(r2)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r2);
            JS_FreeValue(ctx, exc);
            return jsUndefined();
        }
        const p1 = navMakeRejectedPromiseInRealm(ctx, realm_g, exc);
        const p2 = navMakeRejectedPromiseInRealm(ctx, realm_g, exc);
        JS_FreeValue(ctx, exc);
        return navMakeResultPair(ctx, realm_g, p1, p2);
    }

    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, realm_g);

    const int_v_pre = unsafe { JS_GetPropertyStr(ctx, ev, "_intercepted") };
    const intercepted_pre = jsToBool(ctx, int_v_pre);
    JS_FreeValue(ctx, int_v_pre);
    if (intercepted_pre) {
        const pc_arr = unsafe { JS_GetPropertyStr(ctx, ev, "_precommitHandlers") };
        const pc_len = if (JS_IsArray(pc_arr)) navGetArrayLen(ctx, pc_arr) else 0;
        JS_FreeValue(ctx, pc_arr);
        if (pc_len > 0) {
            let committed_p_pc = jsUndefined();
            let finished_p_pc = jsUndefined();
            let rfc: [2]JSValue = [jsUndefined(), jsUndefined()];
            let rff: [2]JSValue = [jsUndefined(), jsUndefined()];
            if (has_outer) {
                committed_p_pc = JS_DupValue(ctx, outer_committed_p);
                finished_p_pc = JS_DupValue(ctx, outer_finished_p);
                rfc[0] = JS_DupValue(ctx, outer_res_c);
                rfc[1] = JS_DupValue(ctx, outer_rej_c);
                rff[0] = JS_DupValue(ctx, outer_res_f);
                rff[1] = JS_DupValue(ctx, outer_rej_f);
            } else {
                committed_p_pc = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rfc[0])) };
                finished_p_pc = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rff[0])) };
            }
            navStartPrecommit(
                ctx,
                nav_obj,
                ev,
                nt_val,
                prev_entry,
                entries,
                cur_idx,
                target_idx,
                target_url_val,
                dest_key,
                dest_id,
                same_doc,
                hash_change,
                has_state,
                state_val,
                true,
                committed_p_pc,
                finished_p_pc,
                rfc[0],
                rfc[1],
                rff[0],
                rff[1],
            );
            JS_FreeValue(ctx, rfc[0]);
            JS_FreeValue(ctx, rfc[1]);
            JS_FreeValue(ctx, rff[0]);
            JS_FreeValue(ctx, rff[1]);
            JS_FreeValue(ctx, nt_val);
            if (has_outer) {
                JS_FreeValue(ctx, committed_p_pc);
                JS_FreeValue(ctx, finished_p_pc);
                return jsUndefined();
            }
            return navMakeResultPair(ctx, realm_g, committed_p_pc, finished_p_pc);
        }
    }

    const int_v = unsafe { JS_GetPropertyStr(ctx, ev, "_intercepted") };
    const intercepted = jsToBool(ctx, int_v);
    JS_FreeValue(ctx, int_v);
    const effective_same_doc = same_doc || intercepted;

    if (!effective_same_doc && navIsFileUrlVal(ctx, target_url_val) && !navIsFileUrlVal(ctx, cur_url)) {
        navClearOngoing(ctx, nav_obj);
        JS_FreeValue(ctx, nt_val);
        const abort_exc = navMakeDOMExceptionInRealm(ctx, realm_g, "Not allowed to navigate to file: URL.", "AbortError");
        navAbortEventSignal(ctx, ev, abort_exc);
        navDispatchErrorEvent(ctx, nav_obj, abort_exc);
        if (has_outer) {
            let a1: [1]JSValue = [abort_exc];
            const r1 = unsafe { JS_Call(ctx, outer_rej_c, jsUndefined(), 1, @ptrCast(&a1[0])) };
            if (jsIsException(r1)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r1);
            let a2: [1]JSValue = [abort_exc];
            const r2 = unsafe { JS_Call(ctx, outer_rej_f, jsUndefined(), 1, @ptrCast(&a2[0])) };
            if (jsIsException(r2)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r2);
            JS_FreeValue(ctx, abort_exc);
            return jsUndefined();
        }
        const p1 = navMakeRejectedPromiseInRealm(ctx, realm_g, abort_exc);
        const p2 = navMakeRejectedPromiseInRealm(ctx, realm_g, abort_exc);
        JS_FreeValue(ctx, abort_exc);
        return navMakeResultPair(ctx, realm_g, p1, p2);
    }

    // Update session history entries and current index.
    const nt_slice = std.mem.span(nav_type_str);
    let committed_entry = JS_DupValue(ctx, prev_entry);
    const disposed_entries = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, disposed_entries);
    let disposed_count: u32 = 0;
    if (!effective_same_doc) {
        const prev_doc_id = navGetCurrentDocId(ctx, nav_obj);
        navSnapshotDocNoReferrer(ctx, nav_obj, entries, prev_doc_id);
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_pending_prev_entries", JS_DupValue(ctx, entries), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_pending_prev_index", jsInt(cur_idx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_pending_prev_doc_id", jsInt(prev_doc_id), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
    }
    if (std.mem.eql(u8, nt_slice, "push")) {
        const old_len = navGetArrayLen(ctx, entries);
        const new_arr = JS_NewArray(ctx);
        let i: i32 = 0;
        while (i <= cur_idx) : (i += 1) {
            const existing_e = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(i)) };
            * = unsafe { JS_SetPropertyUint32(ctx, new_arr, @intCast(i), existing_e) };
        }
        let di: u32 = @intCast(cur_idx + 1);
        while (di < old_len) : (di += 1) {
            const old_e = unsafe { JS_GetPropertyUint32(ctx, entries, di) };
            if (old_e.tag == JS_TAG_OBJECT) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, old_e, "__nhe_index", jsInt(-1), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                if (effective_same_doc) {
                    * = unsafe { JS_SetPropertyUint32(ctx, disposed_entries, disposed_count, old_e) };
                    disposed_count += 1;
                } else {
                    JS_FreeValue(ctx, old_e);
                }
            } else {
                JS_FreeValue(ctx, old_e);
            }
        }
        const new_idx = cur_idx + 1;
        const new_entry = navCreateEntry(ctx, nav_obj, target_url_val, dest_key, dest_id, new_idx, effective_same_doc, state_val);
        JS_FreeValue(ctx, committed_entry);
        committed_entry = JS_DupValue(ctx, new_entry);
        unsafe {
            * = JS_SetPropertyUint32(ctx, new_arr, @intCast(new_idx), new_entry);
            * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_entries", new_arr, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_index", jsInt(new_idx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
        navBumpJointHistoryExtra(ctx, g, realm_g);
        navRecordJointPush(ctx, g, nav_obj, prev_entry, dest_key, cur_idx, new_idx);
    } else if (std.mem.eql(u8, nt_slice, "replace")) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, prev_entry, "__nhe_index", jsInt(-1), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        if (effective_same_doc && prev_entry.tag == JS_TAG_OBJECT) {
            * = unsafe { JS_SetPropertyUint32(ctx, disposed_entries, disposed_count, JS_DupValue(ctx, prev_entry)) };
            disposed_count += 1;
        }
        const new_entry = navCreateEntry(ctx, nav_obj, target_url_val, dest_key, dest_id, cur_idx, effective_same_doc, state_val);
        JS_FreeValue(ctx, committed_entry);
        committed_entry = JS_DupValue(ctx, new_entry);
        unsafe {
            * = JS_SetPropertyUint32(ctx, entries, @intCast(cur_idx), new_entry);
            * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_index", jsInt(cur_idx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
    } else if (std.mem.eql(u8, nt_slice, "reload")) {
        if (has_state) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, prev_entry, "__nhe_state", JS_DupValue(ctx, state_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        }
    } else if (std.mem.eql(u8, nt_slice, "traverse")) {
        JS_FreeValue(ctx, committed_entry);
        committed_entry = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(target_idx)) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_index", jsInt(target_idx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
    defer JS_FreeValue(ctx, committed_entry);

    if (intercepted && !same_doc) {
        navUpdateLocationUrl(ctx, realm_g, target_url_val);
    } else if (hash_change || intercepted) {
        navUpdateLocationHash(ctx, realm_g, target_url_val);
    }

    if (!intercepted) {
        navClearOngoing(ctx, nav_obj);
        if (same_doc) {
            navDispatchCurrentEntryChange(ctx, nav_obj, nt_val, prev_entry);
            if (disposed_count > 0) {
                navDispatchDisposeList(ctx, disposed_entries);
            }
            if (std.mem.eql(u8, nt_slice, "traverse")) {
                const hs_v = unsafe { JS_GetPropertyStr(ctx, committed_entry, "__nhe_historyState") };
                const hs_exc = jsIsException(hs_v);
                if (hs_exc) JS_FreeValue(ctx, JS_GetException(ctx));
                const ps_src = if (!hs_exc && !jsIsUndefined(hs_v)) hs_v else state_val;
                const cloned_ps_state = navCloneState(ctx, ps_src);
                if (!hs_exc) JS_FreeValue(ctx, hs_v);
                if (jsIsException(cloned_ps_state)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                    navDispatchPopState(ctx, realm_g, jsUndefined());
                } else {
                    navDispatchPopState(ctx, realm_g, cloned_ps_state);
                    JS_FreeValue(ctx, cloned_ps_state);
                }
            }
            if (hash_change) {
                navDoScroll(ctx, nav_obj, target_url_val);
            }
        }
        if (!same_doc) {
            if (std.mem.eql(u8, nt_slice, "push") || std.mem.eql(u8, nt_slice, "replace") || std.mem.eql(u8, nt_slice, "traverse")) {
                const prev_is_initial_blank = navIsInitialAboutBlank(ctx, prev_entry);
                let prev_url_act = unsafe { JS_GetPropertyStr(ctx, prev_entry, "__nhe_url") };
                if (jsIsException(prev_url_act)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                    prev_url_act = jsNewString(ctx, "");
                }
                const same_origin_act = !prev_is_initial_blank && navIsSameOriginUrl(ctx, prev_url_act, target_url_val);
                JS_FreeValue(ctx, prev_url_act);
                const act_from = if (same_origin_act) prev_entry else jsNull();
                const act = navCreateActivation(ctx, committed_entry, act_from, nt_val);
                if (!jsIsException(act)) {
                    unsafe {
                        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_activation", act, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                    }
                } else {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_act_pending_url", JS_DupValue(ctx, target_url_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                }
            }
            const def_v = unsafe { JS_GetPropertyStr(ctx, ev, "_deferPageSwap") };
            const is_deferred = jsToBool(ctx, def_v);
            JS_FreeValue(ctx, def_v);
            if (is_deferred) {
                const state_obj = JS_NewObject(ctx);
                unsafe {
                    * = JS_SetPropertyStr(ctx, state_obj, "pending", jsInt(0));
                    * = JS_SetPropertyStr(ctx, state_obj, "failed", jsBool(false));
                }
                navSetOngoing(ctx, nav_obj, ev, state_obj, jsUndefined());

                const controller = JS_NewObject(ctx);
                let restore_arr = unsafe { JS_GetPropertyStr(ctx, ev, "_deferRestoreCallbacks") };
                if (!JS_IsArray(restore_arr)) {
                    JS_FreeValue(ctx, restore_arr);
                    restore_arr = JS_NewArray(ctx);
                    unsafe { * = JS_DefinePropertyValueStr(ctx, ev, "_deferRestoreCallbacks", JS_DupValue(ctx, restore_arr), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                }
                let cb_data: [1]JSValue = [restore_arr];
                const add_cb_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_defer_add_restore_cb, "addRestoreCallback", 1, 0, 1, @ptrCast(&cb_data[0])) };
                unsafe { * = JS_SetPropertyStr(ctx, controller, "addRestoreCallback", add_cb_fn); }
                JS_FreeValue(ctx, restore_arr);

                const d_handlers = unsafe { JS_GetPropertyStr(ctx, ev, "_deferPageSwapHandlers") };
                const dh_len = if (JS_IsArray(d_handlers)) navGetArrayLen(ctx, d_handlers) else 0;
                const p_ctor = unsafe { JS_GetPropertyStr(ctx, realm_g, "Promise") };
                const p_resolve_fn = if (JS_IsFunction(ctx, p_ctor)) unsafe { JS_GetPropertyStr(ctx, p_ctor, "resolve") } else jsUndefined();
                let pending: i32 = 0;
                let sync_failed = false;

                let hi: u32 = 0;
                while (hi < dh_len) : (hi += 1) {
                    const hfn = unsafe { JS_GetPropertyUint32(ctx, d_handlers, hi) };
                    if (JS_IsFunction(ctx, hfn)) {
                        let hargs: [1]JSValue = [controller];
                        const hr = unsafe { JS_Call(ctx, hfn, jsUndefined(), 1, @ptrCast(&hargs[0])) };
                        if (jsIsException(hr)) {
                            JS_FreeValue(ctx, JS_GetException(ctx));
                            sync_failed = true;
                            JS_FreeValue(ctx, hfn);
                            break;
                        }
                        if (JS_IsFunction(ctx, p_resolve_fn)) {
                            let r_args: [1]JSValue = [hr];
                            const hp = unsafe { JS_Call(ctx, p_resolve_fn, p_ctor, 1, @ptrCast(&r_args[0])) };
                            JS_FreeValue(ctx, hr);
                            if (jsIsException(hp)) {
                                JS_FreeValue(ctx, JS_GetException(ctx));
                                sync_failed = true;
                                JS_FreeValue(ctx, hfn);
                                break;
                            }
                            const hp_then = unsafe { JS_GetPropertyStr(ctx, hp, "then") };
                            if (JS_IsFunction(ctx, hp_then)) {
                                pending += 1;
                                unsafe { * = JS_SetPropertyStr(ctx, state_obj, "pending", jsInt(pending)); }
                                let d_data: [4]JSValue = [nav_obj, state_obj, target_url_val, nt_val];
                                const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_defer_on_ok, "onFulfilled", 1, 0, 4, @ptrCast(&d_data[0])) };
                                const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_defer_on_err, "onRejected", 1, 0, 4, @ptrCast(&d_data[0])) };
                                let targs: [2]JSValue = [on_ok, on_err];
                                const tr = unsafe { JS_Call(ctx, hp_then, hp, 2, @ptrCast(&targs[0])) };
                                if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx));
                                JS_FreeValue(ctx, tr);
                                JS_FreeValue(ctx, on_ok);
                                JS_FreeValue(ctx, on_err);
                            }
                            JS_FreeValue(ctx, hp_then);
                            JS_FreeValue(ctx, hp);
                        } else {
                            JS_FreeValue(ctx, hr);
                        }
                    }
                    JS_FreeValue(ctx, hfn);
                }

                JS_FreeValue(ctx, p_resolve_fn);
                JS_FreeValue(ctx, p_ctor);
                JS_FreeValue(ctx, d_handlers);
                JS_FreeValue(ctx, controller);

                if (sync_failed || pending == 0) {
                    navCommitDeferredSwap(ctx, nav_obj, state_obj, target_url_val, nt_val);
                }
                JS_FreeValue(ctx, state_obj);
                JS_FreeValue(ctx, nt_val);
                if (has_outer) return jsUndefined();
                const pending_committed = navMakePendingPromiseInRealm(ctx, realm_g);
                const pending_finished = navMakePendingPromiseInRealm(ctx, realm_g);
                return navMakeResultPair(ctx, realm_g, pending_committed, pending_finished);
            }
            JS_FreeValue(ctx, nt_val);
            if (realm_g.tag == JS_TAG_OBJECT) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, realm_g, "_nav_unloading", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
            }
            navDispatchPageSwapEvent(ctx, realm_g, nav_obj);
            if (!navRealmWillNavigateIframe(ctx, g, realm_g)) {
                navDispatchSimpleEvent(ctx, realm_g, "pagehide");
            }
            if (realm_g.tag == JS_TAG_OBJECT) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, realm_g, "_nav_unloading", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
            }
            if (std.mem.eql(u8, nt_slice, "push") || std.mem.eql(u8, nt_slice, "replace") || std.mem.eql(u8, nt_slice, "traverse")) {
                if (std.mem.eql(u8, nt_slice, "traverse")) {
                    const prev_doc_id_rb = navGetCurrentDocId(ctx, nav_obj);
                    unsafe {
                        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_pending_prev_index", jsInt(cur_idx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_pending_prev_doc_id", jsInt(prev_doc_id_rb), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                    }
                }
                const new_doc_id = navGetDocId(ctx, committed_entry);
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_cur_doc_id", jsInt(new_doc_id), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                }
                const cur_entries_upd = navEnsureEntries(ctx, nav_obj);
                if (!jsIsException(cur_entries_upd)) {
                    navUpdateSameDocumentFlags(ctx, cur_entries_upd, new_doc_id);
                    JS_FreeValue(ctx, cur_entries_upd);
                } else {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
            }
            navMaybeNavigateIframe(ctx, g, realm_g, target_url_val, nt_slice);
            if (has_outer) return jsUndefined();
            navSetOngoing(ctx, nav_obj, ev, jsNull(), jsNull());
            const pending_committed = navMakePendingPromiseInRealm(ctx, realm_g);
            const pending_finished = navMakePendingPromiseInRealm(ctx, realm_g);
            return navMakeResultPair(ctx, realm_g, pending_committed, pending_finished);
        }
        JS_FreeValue(ctx, nt_val);
        if (has_outer) {
            // Resolve committed first so caller's committed.then() runs before navigatesuccess.
            let ca: [1]JSValue = [committed_entry];
            const cr = unsafe { JS_Call(ctx, outer_res_c, jsUndefined(), 1, @ptrCast(&ca[0])) };
            if (jsIsException(cr)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, cr);
            const c_then = unsafe { JS_GetPropertyStr(ctx, outer_committed_p, "then") };
            if (JS_IsFunction(ctx, c_then)) {
                let d_data: [3]JSValue = [outer_res_f, committed_entry, nav_obj];
                const d_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_resolve_delayed_cb, "", 1, 1, 3, @ptrCast(&d_data[0])) };
                let targs: [1]JSValue = [d_cb];
                const tr = unsafe { JS_Call(ctx, c_then, outer_committed_p, 1, @ptrCast(&targs[0])) };
                if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx));
                JS_FreeValue(ctx, tr);
                JS_FreeValue(ctx, d_cb);
            } else {
                navDispatchSimpleEvent(ctx, nav_obj, "navigatesuccess");
                let fa: [1]JSValue = [committed_entry];
                const fr = unsafe { JS_Call(ctx, outer_res_f, jsUndefined(), 1, @ptrCast(&fa[0])) };
                if (jsIsException(fr)) JS_FreeValue(ctx, JS_GetException(ctx));
                JS_FreeValue(ctx, fr);
            }
            JS_FreeValue(ctx, c_then);
            return jsUndefined();
        }
        const committed_p = navMakeResolvedPromiseInRealm(ctx, realm_g, committed_entry);
        let rf_same: [2]JSValue = [jsUndefined(), jsUndefined()];
        const finished_p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf_same[0])) };
        if (!jsIsException(finished_p) && !jsIsException(committed_p)) {
            const c_then = unsafe { JS_GetPropertyStr(ctx, committed_p, "then") };
            if (JS_IsFunction(ctx, c_then)) {
                const same_state = JS_NewObject(ctx);
                unsafe { * = JS_SetPropertyStr(ctx, same_state, "failed", jsBool(false)); }
                navSetOngoing(ctx, nav_obj, ev, same_state, rf_same[1]);
                let d_data: [4]JSValue = [rf_same[0], committed_entry, nav_obj, same_state];
                const d_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_resolve_delayed_cb, "", 1, 2, 4, @ptrCast(&d_data[0])) };
                JS_FreeValue(ctx, same_state);
                let targs: [1]JSValue = [d_cb];
                const tr = unsafe { JS_Call(ctx, c_then, committed_p, 1, @ptrCast(&targs[0])) };
                if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx));
                JS_FreeValue(ctx, tr);
                JS_FreeValue(ctx, d_cb);
            } else {
                let a: [1]JSValue = [committed_entry];
                const r = unsafe { JS_Call(ctx, rf_same[0], jsUndefined(), 1, @ptrCast(&a[0])) };
                if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
                JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, c_then);
        }
        JS_FreeValue(ctx, rf_same[0]);
        JS_FreeValue(ctx, rf_same[1]);
        return navMakeResultPair(ctx, realm_g, committed_p, finished_p);
    }

    let committed_p = jsUndefined();
    let finished_p = jsUndefined();
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    if (has_outer) {
        committed_p = JS_DupValue(ctx, outer_committed_p);
        finished_p = JS_DupValue(ctx, outer_finished_p);
        rf[0] = JS_DupValue(ctx, outer_res_f);
        rf[1] = JS_DupValue(ctx, outer_rej_f);
        let ca: [1]JSValue = [committed_entry];
        const cr = unsafe { JS_Call(ctx, outer_res_c, jsUndefined(), 1, @ptrCast(&ca[0])) };
        if (jsIsException(cr)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, cr);
    } else {
        committed_p = navMakeResolvedPromiseInRealm(ctx, realm_g, committed_entry);
        finished_p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    }

    const handlers = unsafe { JS_GetPropertyStr(ctx, ev, "_interceptHandlers") };
    defer JS_FreeValue(ctx, handlers);
    const h_len = navGetArrayLen(ctx, handlers);

    const to_dest = unsafe { JS_GetPropertyStr(ctx, ev, "__ne_destination") };
    defer JS_FreeValue(ctx, to_dest);
    const trans_obj = navCreateTransition(ctx, nt_val, prev_entry, to_dest, committed_p, finished_p);
    if (!jsIsException(trans_obj)) {
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_transition", trans_obj, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
    } else {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    const state_obj = JS_NewObject(ctx);
    const ev_fr = unsafe { JS_GetPropertyStr(ctx, ev, "_focusReset") };
    const ev_sc = unsafe { JS_GetPropertyStr(ctx, ev, "_scroll") };
    let start_focus_seq: i32 = 0;
    {
        const doc_s = unsafe { JS_GetPropertyStr(ctx, realm_g, "document") };
        if (doc_s.tag == JS_TAG_OBJECT) {
            const sv = unsafe { JS_GetPropertyStr(ctx, doc_s, "_focusChangeSeq") };
            if (!jsIsUndefined(sv) && !jsIsNull(sv)) * = unsafe { JS_ToInt32(ctx, &start_focus_seq, sv) };
            JS_FreeValue(ctx, sv);
        }
        JS_FreeValue(ctx, doc_s);
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, state_obj, "pending", jsInt(0));
        * = JS_SetPropertyStr(ctx, state_obj, "failed", jsBool(false));
        * = JS_SetPropertyStr(ctx, state_obj, "focusSeq", jsInt(start_focus_seq));
        if (ev_fr.tag == JS_TAG_STRING) {
            * = JS_SetPropertyStr(ctx, state_obj, "focusReset", ev_fr);
        } else {
            JS_FreeValue(ctx, ev_fr);
            * = JS_SetPropertyStr(ctx, state_obj, "focusReset", jsNewString(ctx, "after-transition"));
        }
        if (ev_sc.tag == JS_TAG_STRING) {
            * = JS_SetPropertyStr(ctx, state_obj, "scroll", ev_sc);
        } else {
            JS_FreeValue(ctx, ev_sc);
            * = JS_SetPropertyStr(ctx, state_obj, "scroll", jsNewString(ctx, "after-transition"));
        }
        * = JS_SetPropertyStr(ctx, state_obj, "ev", JS_DupValue(ctx, ev));
    }
    navSetOngoing(ctx, nav_obj, ev, state_obj, rf[1]);
    navSaveEntryScroll(ctx, realm_g, prev_entry);
    if (disposed_count > 0) {
        navDispatchDisposeList(ctx, disposed_entries);
    }
    navDispatchCurrentEntryChange(ctx, nav_obj, nt_val, prev_entry);
    if (std.mem.eql(u8, nt_slice, "traverse")) {
        const hs_v = unsafe { JS_GetPropertyStr(ctx, committed_entry, "__nhe_historyState") };
        const hs_exc = jsIsException(hs_v);
        if (hs_exc) JS_FreeValue(ctx, JS_GetException(ctx));
        const ps_src = if (!hs_exc && !jsIsUndefined(hs_v)) hs_v else state_val;
        const cloned_ps_state = navCloneState(ctx, ps_src);
        if (!hs_exc) JS_FreeValue(ctx, hs_v);
        if (jsIsException(cloned_ps_state)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            navDispatchPopState(ctx, realm_g, jsUndefined());
        } else {
            navDispatchPopState(ctx, realm_g, cloned_ps_state);
            JS_FreeValue(ctx, cloned_ps_state);
        }
    }
    JS_FreeValue(ctx, nt_val);
    if (navStateIsFailed(ctx, state_obj)) {
        JS_FreeValue(ctx, state_obj);
        JS_FreeValue(ctx, rf[0]);
        JS_FreeValue(ctx, rf[1]);
        return navMakeResultPair(ctx, realm_g, committed_p, finished_p);
    }
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, realm_g, "Promise") };
    const p_resolve_fn = if (JS_IsFunction(ctx, p_ctor)) unsafe { JS_GetPropertyStr(ctx, p_ctor, "resolve") } else jsUndefined();
    defer {
        JS_FreeValue(ctx, p_ctor);
        JS_FreeValue(ctx, p_resolve_fn);
    }
    let pending: i32 = 0;
    let sync_failed = false;
    let sync_err = jsUndefined();

    let hi: u32 = 0;
    while (hi < h_len) : (hi += 1) {
        const hfn = unsafe { JS_GetPropertyUint32(ctx, handlers, hi) };
        if (JS_IsFunction(ctx, hfn)) {
            let empty_args: [1]JSValue = [jsUndefined()];
            const hr = unsafe { JS_Call(ctx, hfn, jsUndefined(), 0, @ptrCast(&empty_args[0])) };
            if (jsIsException(hr)) {
                sync_failed = true;
                sync_err = JS_GetException(ctx);
                JS_FreeValue(ctx, hfn);
                break;
            }
            if (JS_IsFunction(ctx, p_resolve_fn)) {
                let r_args: [1]JSValue = [hr];
                const hp = unsafe { JS_Call(ctx, p_resolve_fn, p_ctor, 1, @ptrCast(&r_args[0])) };
                JS_FreeValue(ctx, hr);
                if (jsIsException(hp)) {
                    sync_failed = true;
                    sync_err = JS_GetException(ctx);
                    JS_FreeValue(ctx, hfn);
                    break;
                }
                const hp_then = unsafe { JS_GetPropertyStr(ctx, hp, "then") };
                if (JS_IsFunction(ctx, hp_then)) {
                    pending += 1;
                    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "pending", jsInt(pending)); }
                    let ok_data: [4]JSValue = [nav_obj, rf[0], state_obj, committed_entry];
                    let err_data: [4]JSValue = [nav_obj, rf[1], state_obj, ev];
                    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_intercept_on_ok, "onFulfilled", 1, 0, 4, @ptrCast(&ok_data[0])) };
                    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_intercept_on_err, "onRejected", 1, 0, 4, @ptrCast(&err_data[0])) };
                    let targs: [2]JSValue = [on_ok, on_err];
                    const tr = unsafe { JS_Call(ctx, hp_then, hp, 2, @ptrCast(&targs[0])) };
                    if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx));
                    JS_FreeValue(ctx, tr);
                    JS_FreeValue(ctx, on_ok);
                    JS_FreeValue(ctx, on_err);
                }
                JS_FreeValue(ctx, hp_then);
                JS_FreeValue(ctx, hp);
            } else {
                JS_FreeValue(ctx, hr);
            }
        }
        JS_FreeValue(ctx, hfn);
    }

    if (sync_failed) {
        if (!navStateIsFailed(ctx, state_obj)) {
            unsafe { * = JS_SetPropertyStr(ctx, state_obj, "failed", jsBool(true)); }
            navClearOngoing(ctx, nav_obj);
            navAbortEventSignal(ctx, ev, sync_err);
            navMaybeResetFocus(ctx, nav_obj, state_obj);
            navDispatchErrorEvent(ctx, nav_obj, sync_err);
            navRejectTransitionFinished(ctx, nav_obj, sync_err);
            navClearTransition(ctx, nav_obj);
            let a: [1]JSValue = [sync_err];
            const r = unsafe { JS_Call(ctx, rf[1], jsUndefined(), 1, @ptrCast(&a[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, sync_err);
    } else if (pending == 0) {
        if (!navStateIsFailed(ctx, state_obj)) {
            if (JS_IsFunction(ctx, p_resolve_fn)) {
                let r_args: [1]JSValue = [jsUndefined()];
                const hp = unsafe { JS_Call(ctx, p_resolve_fn, p_ctor, 1, @ptrCast(&r_args[0])) };
                if (!jsIsException(hp)) {
                    const hp_then = unsafe { JS_GetPropertyStr(ctx, hp, "then") };
                    if (JS_IsFunction(ctx, hp_then)) {
                        pending = 1;
                        unsafe { * = JS_SetPropertyStr(ctx, state_obj, "pending", jsInt(1)); }
                        let ok_data: [4]JSValue = [nav_obj, rf[0], state_obj, committed_entry];
                        const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_intercept_on_ok, "onFulfilled", 1, 0, 4, @ptrCast(&ok_data[0])) };
                        let targs: [1]JSValue = [on_ok];
                        const tr = unsafe { JS_Call(ctx, hp_then, hp, 1, @ptrCast(&targs[0])) };
                        if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx));
                        JS_FreeValue(ctx, tr);
                        JS_FreeValue(ctx, on_ok);
                    }
                    JS_FreeValue(ctx, hp_then);
                    JS_FreeValue(ctx, hp);
                } else {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
            }
            if (pending == 0) {
                navClearOngoing(ctx, nav_obj);
                navMaybeScroll(ctx, nav_obj, state_obj);
                navMaybeResetFocus(ctx, nav_obj, state_obj);
                navDispatchSimpleEvent(ctx, nav_obj, "navigatesuccess");
                navResolveTransitionFinished(ctx, nav_obj);
                navClearTransition(ctx, nav_obj);
                let a: [1]JSValue = [committed_entry];
                const r = unsafe { JS_Call(ctx, rf[0], jsUndefined(), 1, @ptrCast(&a[0])) };
                if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
                JS_FreeValue(ctx, r);
            }
        }
    }

    JS_FreeValue(ctx, state_obj);
    JS_FreeValue(ctx, rf[0]);
    JS_FreeValue(ctx, rf[1]);

    if (has_outer) {
        JS_FreeValue(ctx, committed_p);
        JS_FreeValue(ctx, finished_p);
        return jsUndefined();
    }
    return navMakeResultPair(ctx, realm_g, committed_p, finished_p);
}

fn navPerformNavigation(
    ctx: *JSContext,
    nav_obj: JSValue,
    nav_type_str: [*:0]const u8,
    target_url_val: JSValue,
    target_idx: i32,
    dest_key: JSValue,
    dest_id: JSValue,
    state_val: JSValue,
    has_state: bool,
    info_val: JSValue,
    same_doc: bool,
): JSValue {
    const u = jsUndefined();
    return navPerformNavigationWithCaps(
        ctx,
        nav_obj,
        nav_type_str,
        target_url_val,
        target_idx,
        dest_key,
        dest_id,
        state_val,
        has_state,
        info_val,
        same_doc,
        false,
        u,
        u,
        u,
        u,
        u,
        u,
    );
}

fn navGetHandler(ctx: *JSContext, this_val: JSValue, key: [*:0]const u8): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_navigation_class_id) == null) return jsException();
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, key) };
    if (jsIsUndefined(v) || jsIsException(v)) {
        if (jsIsException(v)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

fn navSetHandler(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, key: [*:0]const u8, ev_type: [*:0]const u8): JSValue {
    * = ev_type;
    if (webidlCheckBrand(ctx, this_val, g_navigation_class_id) == null) return jsException();
    const val = wmGetArg(argc, argv, 0);
    if (JS_IsFunction(ctx, val)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, key, JS_DupValue(ctx, val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    } else {
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, key, jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
    return jsUndefined();
}

fn navMakeResult(ctx: *JSContext): JSValue {
    const obj = JS_NewObject(ctx);
    if (jsIsException(obj)) return obj;
    let rf1: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p1 = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf1[0])) };
    if (!jsIsException(p1)) {
        let a1: [1]JSValue = [jsUndefined()];
        const r1 = unsafe { JS_Call(ctx, rf1[0], jsUndefined(), 1, @ptrCast(&a1[0])) };
        JS_FreeValue(ctx, r1);
    }
    JS_FreeValue(ctx, rf1[0]);
    JS_FreeValue(ctx, rf1[1]);
    let rf2: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p2 = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf2[0])) };
    if (!jsIsException(p2)) {
        let a2: [1]JSValue = [jsUndefined()];
        const r2 = unsafe { JS_Call(ctx, rf2[0], jsUndefined(), 1, @ptrCast(&a2[0])) };
        JS_FreeValue(ctx, r2);
    }
    JS_FreeValue(ctx, rf2[0]);
    JS_FreeValue(ctx, rf2[1]);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "committed", p1);
        * = JS_SetPropertyStr(ctx, obj, "finished", p2);
    }
    return obj;
}

@c fn qjs_navigation_entries(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigation_class_id) == null) return jsException();
    if (navIsDetached(ctx, this_val) || navIsOpaqueOrigin(ctx, this_val)) return JS_NewArray(ctx);
    const entries = navEnsureEntries(ctx, this_val);
    if (jsIsException(entries)) return entries;
    defer JS_FreeValue(ctx, entries);
    const out = JS_NewArray(ctx);
    const n = navGetArrayLen(ctx, entries);
    let i: u32 = 0;
    while (i < n) : (i += 1) {
        const e = unsafe { JS_GetPropertyUint32(ctx, entries, i) };
        * = unsafe { JS_SetPropertyUint32(ctx, out, i, e) };
    }
    return out;
}

@c fn qjs_navigation_get_current_entry(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigation_class_id) == null) return jsException();
    if (navIsDetached(ctx, this_val) || navIsOpaqueOrigin(ctx, this_val)) return jsNull();
    const entries = navEnsureEntries(ctx, this_val);
    if (jsIsException(entries)) return entries;
    defer JS_FreeValue(ctx, entries);
    const idx = navGetCurrentIndex(ctx, this_val);
    const n = navGetArrayLen(ctx, entries);
    if (idx < 0 || @as(u32, @intCast(idx)) >= n) return jsNull();
    return unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(idx)) };
}

@c fn qjs_navigation_get_can_go_back(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigation_class_id) == null) return jsException();
    if (navIsDetached(ctx, this_val) || navIsOpaqueOrigin(ctx, this_val)) return jsBool(false);
    const entries = navEnsureEntries(ctx, this_val);
    if (jsIsException(entries)) return entries;
    JS_FreeValue(ctx, entries);
    return jsBool(navGetCurrentIndex(ctx, this_val) > 0);
}

@c fn qjs_navigation_get_can_go_forward(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigation_class_id) == null) return jsException();
    if (navIsDetached(ctx, this_val) || navIsOpaqueOrigin(ctx, this_val)) return jsBool(false);
    const entries = navEnsureEntries(ctx, this_val);
    if (jsIsException(entries)) return entries;
    defer JS_FreeValue(ctx, entries);
    const idx = navGetCurrentIndex(ctx, this_val);
    const n = navGetArrayLen(ctx, entries);
    return jsBool(@as(u32, @intCast(idx)) + 1 < n);
}

@c fn qjs_navigation_update_current_entry(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_navigation_class_id) == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'updateCurrentEntry' on 'Navigation': 1 argument required, but only 0 present.");
    const opts = wmGetArg(argc, argv, 0);
    if (opts.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to execute 'updateCurrentEntry' on 'Navigation': The provided value is not of type 'NavigationUpdateCurrentEntryOptions'.");
    }
    const state_atom = unsafe { JS_NewAtom(ctx, "state") };
    const has_state = unsafe { JS_HasProperty(ctx, opts, state_atom) };
    JS_FreeAtom(ctx, state_atom);
    if (has_state <= 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'updateCurrentEntry' on 'Navigation': Failed to read the 'state' property from 'NavigationUpdateCurrentEntryOptions': Required member is undefined.");
    }
    const state_val = unsafe { JS_GetPropertyStr(ctx, opts, "state") };
    if (jsIsException(state_val)) return state_val;
    if (navIsDetached(ctx, this_val)) {
        JS_FreeValue(ctx, state_val);
        return webidlThrowDOMException(ctx, "Failed to execute 'updateCurrentEntry' on 'Navigation': Cannot update the current entry in a document that is not fully active.", "InvalidStateError");
    }
    const entries = navEnsureEntries(ctx, this_val);
    if (jsIsException(entries)) {
        JS_FreeValue(ctx, state_val);
        return entries;
    }
    defer JS_FreeValue(ctx, entries);
    const idx = navGetCurrentIndex(ctx, this_val);
    const cur_entry = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(idx)) };
    defer JS_FreeValue(ctx, cur_entry);
    if (navIsInitialAboutBlank(ctx, cur_entry)) {
        JS_FreeValue(ctx, state_val);
        return webidlThrowDOMException(ctx, "Failed to execute 'updateCurrentEntry' on 'Navigation': Cannot update the current entry on the initial about:blank document.", "InvalidStateError");
    }
    const cloned = navCloneState(ctx, state_val);
    JS_FreeValue(ctx, state_val);
    if (jsIsException(cloned)) return cloned;
    unsafe { * = JS_DefinePropertyValueStr(ctx, cur_entry, "__nhe_state", cloned, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    navDispatchCurrentEntryChange(ctx, this_val, jsNull(), cur_entry);
    return jsUndefined();
}

@c fn qjs_navigation_navigate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_navigation_class_id) == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'navigate' on 'Navigation': 1 argument required, but only 0 present.");
    const entries = navEnsureEntries(ctx, this_val);
    if (jsIsException(entries)) return entries;
    defer JS_FreeValue(ctx, entries);
    const cur_idx = navGetCurrentIndex(ctx, this_val);
    const cur_entry = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(cur_idx)) };
    defer JS_FreeValue(ctx, cur_entry);
    const cur_url = unsafe { JS_GetPropertyStr(ctx, cur_entry, "__nhe_url") };
    defer JS_FreeValue(ctx, cur_url);

    const url_arg = wmGetArg(argc, argv, 0);
    const base_url = navGetEffectiveBaseUrl(ctx, this_val, cur_url);
    defer JS_FreeValue(ctx, base_url);
    const resolved_url = navTryResolveUrl(ctx, url_arg, base_url);
    if (jsIsException(resolved_url)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return navMakeRejectedResultForNav(ctx, this_val, "SyntaxError", "Failed to execute 'navigate' on 'Navigation': Invalid URL.");
    }
    defer JS_FreeValue(ctx, resolved_url);

    const opts = wmGetArg(argc, argv, 1);
    let is_replace = false;
    let is_auto = true;
    let state_val = jsUndefined();
    let has_state = false;
    let info_val = jsUndefined();

    if (opts.tag == JS_TAG_OBJECT) {
        const hv = unsafe { JS_GetPropertyStr(ctx, opts, "history") };
        if (!jsIsUndefined(hv) && !jsIsException(hv)) {
            let h_len: usize = 0;
            const h_ptr = wmToStringSlice(ctx, hv, &h_len);
            if (h_ptr != null) {
                const hs = unsafe { h_ptr.?[0..h_len] };
                if (std.mem.eql(u8, hs, "replace")) { is_replace = true; is_auto = false; }
                else if (std.mem.eql(u8, hs, "push")) { is_replace = false; is_auto = false; }
                JS_FreeCString(ctx, h_ptr);
            }
        } else if (jsIsException(hv)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        JS_FreeValue(ctx, hv);

        const state_atom = unsafe { JS_NewAtom(ctx, "state") };
        const hs_prop = unsafe { JS_HasProperty(ctx, opts, state_atom) };
        JS_FreeAtom(ctx, state_atom);
        if (hs_prop > 0) {
            state_val = unsafe { JS_GetPropertyStr(ctx, opts, "state") };
            has_state = true;
        }
        info_val = unsafe { JS_GetPropertyStr(ctx, opts, "info") };
        if (jsIsException(info_val)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            info_val = jsUndefined();
        }
    }
    defer JS_FreeValue(ctx, state_val);
    defer JS_FreeValue(ctx, info_val);

    if (has_state) {
        if (jsIsException(state_val)) return state_val;
        const cloned_state = navCloneState(ctx, state_val);
        if (jsIsException(cloned_state)) {
            const exc = JS_GetException(ctx);
            defer JS_FreeValue(ctx, exc);
            return navMakeRejectedResultWithExc(ctx, this_val, exc);
        }
        JS_FreeValue(ctx, state_val);
        state_val = cloned_state;
    }

    if (navIsDetached(ctx, this_val)) {
        return navMakeRejectedResultForNav(ctx, this_val, "InvalidStateError", "Cannot navigate in a detached window.");
    }
    if (navIsUnloading(ctx, this_val)) {
        return navMakeRejectedResultForNav(ctx, this_val, "InvalidStateError", "Cannot navigate during unload.");
    }
    if (navIsJavaScriptUrlVal(ctx, resolved_url)) {
        return navMakeRejectedResultForNav(ctx, this_val, "NotSupportedError", "A \"javascript:\" URL is not supported by navigation.navigate().");
    }
    if (!is_auto && !is_replace && navIsInitialAboutBlank(ctx, cur_entry)) {
        return navMakeRejectedResultForNav(ctx, this_val, "NotSupportedError", "A navigation with history: \"push\" cannot be performed on the initial about:blank document.");
    }

    const was_explicit_replace = is_replace;
    if (is_auto) {
        if (navIsInitialAboutBlank(ctx, cur_entry)) {
            is_replace = true;
        } else {
            let c_len: usize = 0;
            let r_len: usize = 0;
            const c_ptr = wmToStringSlice(ctx, cur_url, &c_len);
            const r_ptr = wmToStringSlice(ctx, resolved_url, &r_len);
            if (c_ptr != null && r_ptr != null) {
                if (std.mem.eql(u8, unsafe { c_ptr.?[0..c_len] }, unsafe { r_ptr.?[0..r_len] })) {
                    is_replace = true;
                }
            }
            if (c_ptr != null) JS_FreeCString(ctx, c_ptr);
            if (r_ptr != null) JS_FreeCString(ctx, r_ptr);
        }
    }

    let id_buf: [64]u8 = [0; 64];
    const new_id = jsNewString(ctx, navNextUid("nav-id", id_buf[0..]));
    defer JS_FreeValue(ctx, new_id);

    let same_doc = navIsSameDocument(ctx, cur_url, resolved_url);
    if (!was_explicit_replace && same_doc && navIsExactSameUrl(ctx, cur_url, resolved_url)) {
        same_doc = false;
    }
    if (is_replace) {
        const key_val = unsafe { JS_GetPropertyStr(ctx, cur_entry, "__nhe_key") };
        defer JS_FreeValue(ctx, key_val);
        return navPerformNavigation(ctx, this_val, "replace", resolved_url, cur_idx, key_val, new_id, state_val, has_state, info_val, same_doc);
    } else {
        let key_buf: [64]u8 = [0; 64];
        const new_key = jsNewString(ctx, navNextUid("nav-key", key_buf[0..]));
        defer JS_FreeValue(ctx, new_key);
        return navPerformNavigation(ctx, this_val, "push", resolved_url, cur_idx + 1, new_key, new_id, state_val, has_state, info_val, same_doc);
    }
}

@c fn qjs_navigation_reload(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_navigation_class_id) == null) return jsException();
    const entries = navEnsureEntries(ctx, this_val);
    if (jsIsException(entries)) return entries;
    defer JS_FreeValue(ctx, entries);
    const cur_idx = navGetCurrentIndex(ctx, this_val);
    const cur_entry = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(cur_idx)) };
    defer JS_FreeValue(ctx, cur_entry);
    const cur_url = unsafe { JS_GetPropertyStr(ctx, cur_entry, "__nhe_url") };
    defer JS_FreeValue(ctx, cur_url);
    const cur_key = unsafe { JS_GetPropertyStr(ctx, cur_entry, "__nhe_key") };
    defer JS_FreeValue(ctx, cur_key);
    const cur_id = unsafe { JS_GetPropertyStr(ctx, cur_entry, "__nhe_id") };
    defer JS_FreeValue(ctx, cur_id);

    const opts = wmGetArg(argc, argv, 0);
    let state_val = unsafe { JS_GetPropertyStr(ctx, cur_entry, "__nhe_state") };
    let has_state = false;
    let info_val = jsUndefined();
    if (opts.tag == JS_TAG_OBJECT) {
        const state_atom = unsafe { JS_NewAtom(ctx, "state") };
        const hs_prop = unsafe { JS_HasProperty(ctx, opts, state_atom) };
        JS_FreeAtom(ctx, state_atom);
        if (hs_prop > 0) {
            const sv = unsafe { JS_GetPropertyStr(ctx, opts, "state") };
            if (jsIsException(sv)) {
                JS_FreeValue(ctx, state_val);
                return sv;
            }
            if (!jsIsUndefined(sv)) {
                JS_FreeValue(ctx, state_val);
                state_val = sv;
                has_state = true;
            } else {
                JS_FreeValue(ctx, sv);
            }
        }
        info_val = unsafe { JS_GetPropertyStr(ctx, opts, "info") };
        if (jsIsException(info_val)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            info_val = jsUndefined();
        }
    }
    defer JS_FreeValue(ctx, state_val);
    defer JS_FreeValue(ctx, info_val);

    if (has_state) {
        if (jsIsException(state_val)) return state_val;
        const cloned_state = navCloneState(ctx, state_val);
        if (jsIsException(cloned_state)) {
            const exc = JS_GetException(ctx);
            defer JS_FreeValue(ctx, exc);
            return navMakeRejectedResultWithExc(ctx, this_val, exc);
        }
        JS_FreeValue(ctx, state_val);
        state_val = cloned_state;
    }

    if (navIsDetached(ctx, this_val)) {
        return navMakeRejectedResultForNav(ctx, this_val, "InvalidStateError", "Cannot reload in a detached window.");
    }
    if (navIsUnloading(ctx, this_val)) {
        return navMakeRejectedResultForNav(ctx, this_val, "InvalidStateError", "Cannot navigate during unload.");
    }
    return navPerformNavigation(ctx, this_val, "reload", cur_url, cur_idx, cur_key, cur_id, state_val, has_state, info_val, false);
}

fn navRunJointOtherTraverse(ctx: *JSContext, sn: JSValue, new_other_idx: i32): bool {
    const oents = navEnsureEntries(ctx, sn);
    if (jsIsException(oents)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    defer JS_FreeValue(ctx, oents);
    const olen: i32 = @intCast(navGetArrayLen(ctx, oents));
    if (olen <= 0) return false;
    let clamped = new_other_idx;
    if (clamped < 0) clamped = 0;
    if (clamped >= olen) clamped = olen - 1;
    const cur_o_idx = navGetCurrentIndex(ctx, sn);
    if (clamped == cur_o_idx) return true;

    const cur_e = unsafe { JS_GetPropertyUint32(ctx, oents, @as(u32, @intCast(if (cur_o_idx >= 0 && cur_o_idx < olen) cur_o_idx else 0))) };
    const tgt_e = unsafe { JS_GetPropertyUint32(ctx, oents, @as(u32, @intCast(clamped))) };
    defer JS_FreeValue(ctx, cur_e);
    defer JS_FreeValue(ctx, tgt_e);
    if (tgt_e.tag != JS_TAG_OBJECT || jsIsNull(tgt_e)) return false;

    const cur_url = if (cur_e.tag == JS_TAG_OBJECT && !jsIsNull(cur_e)) unsafe { JS_GetPropertyStr(ctx, cur_e, "__nhe_url") } else jsNewString(ctx, "");
    const t_url = unsafe { JS_GetPropertyStr(ctx, tgt_e, "__nhe_url") };
    const t_key = unsafe { JS_GetPropertyStr(ctx, tgt_e, "__nhe_key") };
    const t_id = unsafe { JS_GetPropertyStr(ctx, tgt_e, "__nhe_id") };
    const t_state = unsafe { JS_GetPropertyStr(ctx, tgt_e, "__nhe_state") };
    defer JS_FreeValue(ctx, cur_url);
    defer JS_FreeValue(ctx, t_url);
    defer JS_FreeValue(ctx, t_key);
    defer JS_FreeValue(ctx, t_id);
    defer JS_FreeValue(ctx, t_state);

    const o_same_doc = navIsSameDocument(ctx, cur_url, t_url);
    const rv = navPerformNavigationWithCaps(
        ctx,
        sn,
        "traverse",
        t_url,
        clamped,
        t_key,
        t_id,
        t_state,
        false,
        jsUndefined(),
        o_same_doc,
        false,
        jsUndefined(),
        jsUndefined(),
        jsUndefined(),
        jsUndefined(),
        jsUndefined(),
        jsUndefined(),
    );
    if (jsIsException(rv)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    JS_FreeValue(ctx, rv);
    return navGetCurrentIndex(ctx, sn) == clamped;
}

@c fn qjs_nav_traverse_task_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const task_obj = unsafe { func_data[0] };
    if (task_obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const nav_obj = unsafe { JS_GetPropertyStr(ctx, task_obj, "nav") };
    const t_url = unsafe { JS_GetPropertyStr(ctx, task_obj, "url") };
    const t_key = unsafe { JS_GetPropertyStr(ctx, task_obj, "key") };
    const t_id = unsafe { JS_GetPropertyStr(ctx, task_obj, "id") };
    const t_state = unsafe { JS_GetPropertyStr(ctx, task_obj, "state") };
    const info_val = unsafe { JS_GetPropertyStr(ctx, task_obj, "info") };
    const idx_v = unsafe { JS_GetPropertyStr(ctx, task_obj, "targetIdx") };
    const same_v = unsafe { JS_GetPropertyStr(ctx, task_obj, "sameDoc") };
    const committed_p = unsafe { JS_GetPropertyStr(ctx, task_obj, "committedP") };
    const finished_p = unsafe { JS_GetPropertyStr(ctx, task_obj, "finishedP") };
    const res_c = unsafe { JS_GetPropertyStr(ctx, task_obj, "resC") };
    const rej_c = unsafe { JS_GetPropertyStr(ctx, task_obj, "rejC") };
    const res_f = unsafe { JS_GetPropertyStr(ctx, task_obj, "resF") };
    const rej_f = unsafe { JS_GetPropertyStr(ctx, task_obj, "rejF") };
    defer {
        JS_FreeValue(ctx, nav_obj);
        JS_FreeValue(ctx, t_url);
        JS_FreeValue(ctx, t_key);
        JS_FreeValue(ctx, t_id);
        JS_FreeValue(ctx, t_state);
        JS_FreeValue(ctx, info_val);
        JS_FreeValue(ctx, idx_v);
        JS_FreeValue(ctx, same_v);
        JS_FreeValue(ctx, committed_p);
        JS_FreeValue(ctx, finished_p);
        JS_FreeValue(ctx, res_c);
        JS_FreeValue(ctx, rej_c);
        JS_FreeValue(ctx, res_f);
        JS_FreeValue(ctx, rej_f);
    }
    let target_idx: i32 = 0;
    * = unsafe { JS_ToInt32(ctx, &target_idx, idx_v) };
    {
        const upcoming = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_upcoming_traverses") };
        if (upcoming.tag == JS_TAG_OBJECT) {
            const ka = unsafe { JS_ValueToAtom(ctx, t_key) };
            * = unsafe { JS_DeleteProperty(ctx, upcoming, ka, 0) };
            JS_FreeAtom(ctx, ka);
        }
        JS_FreeValue(ctx, upcoming);
    }
    if (navIsDetached(ctx, nav_obj)) {
        const realm_g = navGetRealmGlobal(ctx, nav_obj);
        defer JS_FreeValue(ctx, realm_g);
        const exc = navMakeDOMExceptionInRealm(ctx, realm_g, "Navigation was aborted because the frame was detached.", "AbortError");
        let a1: [1]JSValue = [exc];
        const r1 = unsafe { JS_Call(ctx, rej_c, jsUndefined(), 1, @ptrCast(&a1[0])) };
        if (jsIsException(r1)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r1);
        let a2: [1]JSValue = [exc];
        const r2 = unsafe { JS_Call(ctx, rej_f, jsUndefined(), 1, @ptrCast(&a2[0])) };
        if (jsIsException(r2)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r2);
        JS_FreeValue(ctx, exc);
        return jsUndefined();
    }
    const entries = navEnsureEntries(ctx, nav_obj);
    let key_found = false;
    if (!jsIsException(entries)) {
        defer JS_FreeValue(ctx, entries);
        let key_len: usize = 0;
        const key_ptr = wmToStringSlice(ctx, t_key, &key_len);
        if (key_ptr != null) {
            defer JS_FreeCString(ctx, key_ptr);
            const want_key = unsafe { key_ptr.?[0..key_len] };
            const n = navGetArrayLen(ctx, entries);
            let i: u32 = 0;
            while (i < n) : (i += 1) {
                const e = unsafe { JS_GetPropertyUint32(ctx, entries, i) };
                const ek = unsafe { JS_GetPropertyStr(ctx, e, "__nhe_key") };
                let ek_len: usize = 0;
                const ek_ptr = wmToStringSlice(ctx, ek, &ek_len);
                if (ek_ptr != null) {
                    if (std.mem.eql(u8, unsafe { ek_ptr.?[0..ek_len] }, want_key)) {
                        target_idx = @intCast(i);
                        key_found = true;
                    }
                    JS_FreeCString(ctx, ek_ptr);
                }
                JS_FreeValue(ctx, ek);
                JS_FreeValue(ctx, e);
                if (key_found) break;
            }
        }
    } else {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    if (!key_found) {
        const realm_g = navGetRealmGlobal(ctx, nav_obj);
        defer JS_FreeValue(ctx, realm_g);
        const exc = navMakeDOMExceptionInRealm(ctx, realm_g, "The navigation entry was removed.", "AbortError");
        let a1: [1]JSValue = [exc];
        const r1 = unsafe { JS_Call(ctx, rej_c, jsUndefined(), 1, @ptrCast(&a1[0])) };
        if (jsIsException(r1)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r1);
        let a2: [1]JSValue = [exc];
        const r2 = unsafe { JS_Call(ctx, rej_f, jsUndefined(), 1, @ptrCast(&a2[0])) };
        if (jsIsException(r2)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r2);
        JS_FreeValue(ctx, exc);
        return jsUndefined();
    }
    const same_doc = jsToBool(ctx, same_v);
    let defer_aff_navs = jsNull();
    let defer_aff_idxs: [32]i32 = [0; 32];
    let defer_aff_cnt: u32 = 0;
    let defer_target_j: i32 = -1;
    let has_deferred_others = false;
    {
        const top_g_jh = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, top_g_jh);
        const jh = unsafe { JS_GetPropertyStr(ctx, top_g_jh, "__capsurf_joint_history") };
        if (!jsIsException(jh) && jh.tag == JS_TAG_OBJECT && !jsIsNull(jh)) {
            const jh_len: i32 = @intCast(navGetArrayLen(ctx, jh));
            if (jh_len > 1) {
                const cur_j = navGetJointHistoryIdx(ctx, top_g_jh);
                const cur_nav_idx = navGetCurrentIndex(ctx, nav_obj);
                let target_j: i32 = -1;
                if (target_idx < cur_nav_idx) {
                    let j: i32 = cur_j;
                    while (j >= 1) : (j -= 1) {
                        const st = unsafe { JS_GetPropertyUint32(ctx, jh, @intCast(j)) };
                        if (st.tag == JS_TAG_OBJECT && !jsIsNull(st)) {
                            const sn = unsafe { JS_GetPropertyStr(ctx, st, "nav") };
                            let pni: i32 = -1;
                            const pniv = unsafe { JS_GetPropertyStr(ctx, st, "prevNavIdx") };
                            if (!jsIsException(pniv) && !jsIsUndefined(pniv)) * = unsafe { JS_ToInt32(ctx, &pni, pniv) };
                            if (jsIsException(pniv)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, pniv);
                            const eq_nav = navObjEq(sn, nav_obj);
                            JS_FreeValue(ctx, sn);
                            if (eq_nav && pni == target_idx) {
                                target_j = j - 1;
                                JS_FreeValue(ctx, st);
                                break;
                            }
                        }
                        JS_FreeValue(ctx, st);
                    }
                } else if (target_idx > cur_nav_idx) {
                    let j: i32 = cur_j + 1;
                    while (j < jh_len) : (j += 1) {
                        const st = unsafe { JS_GetPropertyUint32(ctx, jh, @intCast(j)) };
                        if (st.tag == JS_TAG_OBJECT && !jsIsNull(st)) {
                            const sn = unsafe { JS_GetPropertyStr(ctx, st, "nav") };
                            let ni_v: i32 = -1;
                            const niv = unsafe { JS_GetPropertyStr(ctx, st, "navIdx") };
                            if (!jsIsException(niv) && !jsIsUndefined(niv)) * = unsafe { JS_ToInt32(ctx, &ni_v, niv) };
                            if (jsIsException(niv)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, niv);
                            const eq_nav = navObjEq(sn, nav_obj);
                            JS_FreeValue(ctx, sn);
                            if (eq_nav && ni_v == target_idx) {
                                target_j = j;
                                JS_FreeValue(ctx, st);
                                break;
                            }
                        }
                        JS_FreeValue(ctx, st);
                    }
                }
                if (target_j >= 0 && target_j != cur_j) {
                    const caller_realm_jh = navGetRealmGlobal(ctx, nav_obj);
                    defer JS_FreeValue(ctx, caller_realm_jh);
                    const going_back = target_j < cur_j;
                    const scan_start = if (going_back) (target_j + 1) else (cur_j + 1);
                    const scan_end = if (going_back) cur_j else target_j;

                    // Pass 1: Sandbox pre-check before mutating any frame or firing events.
                    let sj: i32 = scan_start;
                    while (sj <= scan_end) : (sj += 1) {
                        const st = unsafe { JS_GetPropertyUint32(ctx, jh, @intCast(sj)) };
                        if (st.tag == JS_TAG_OBJECT && !jsIsNull(st)) {
                            const sn = unsafe { JS_GetPropertyStr(ctx, st, "nav") };
                            if (sn.tag == JS_TAG_OBJECT && !jsIsNull(sn) && !navObjEq(sn, nav_obj)) {
                                const tgt_realm = navGetRealmGlobal(ctx, sn);
                                const blocked = navIsSandboxedAgainstFrame(ctx, top_g_jh, caller_realm_jh, tgt_realm);
                                JS_FreeValue(ctx, tgt_realm);
                                if (blocked) {
                                    JS_FreeValue(ctx, sn);
                                    JS_FreeValue(ctx, st);
                                    JS_FreeValue(ctx, jh);
                                    const exc = navMakeDOMExceptionInRealm(ctx, caller_realm_jh, "The frame attempting navigation is sandboxed, and is therefore disallowed from navigating this frame.", "SecurityError");
                                    let a1: [1]JSValue = [exc];
                                    const r1 = unsafe { JS_Call(ctx, rej_c, jsUndefined(), 1, @ptrCast(&a1[0])) };
                                    if (jsIsException(r1)) JS_FreeValue(ctx, JS_GetException(ctx));
                                    JS_FreeValue(ctx, r1);
                                    let a2: [1]JSValue = [exc];
                                    const r2 = unsafe { JS_Call(ctx, rej_f, jsUndefined(), 1, @ptrCast(&a2[0])) };
                                    if (jsIsException(r2)) JS_FreeValue(ctx, JS_GetException(ctx));
                                    JS_FreeValue(ctx, r2);
                                    JS_FreeValue(ctx, exc);
                                    return jsUndefined();
                                }
                            }
                            JS_FreeValue(ctx, sn);
                        }
                        JS_FreeValue(ctx, st);
                    }

                    // Pass 2: Collect deduplicated affected other frames (final index wins).
                    const aff_navs = JS_NewArray(ctx);
                    defer JS_FreeValue(ctx, aff_navs);
                    let aff_idxs: [32]i32 = [0; 32];
                    let aff_cnt: u32 = 0;
                    let top_aff_pos: i32 = -1;

                    sj = if (going_back) cur_j else (cur_j + 1);
                    while (if (going_back) sj > target_j else sj <= target_j) : (sj += if (going_back) @as(i32, -1) else @as(i32, 1)) {
                        const st = unsafe { JS_GetPropertyUint32(ctx, jh, @intCast(sj)) };
                        if (st.tag == JS_TAG_OBJECT && !jsIsNull(st)) {
                            const sn = unsafe { JS_GetPropertyStr(ctx, st, "nav") };
                            if (sn.tag == JS_TAG_OBJECT && !jsIsNull(sn) && !navObjEq(sn, nav_obj)) {
                                let new_other_idx: i32 = 0;
                                const ov = if (going_back) unsafe { JS_GetPropertyStr(ctx, st, "prevNavIdx") } else unsafe { JS_GetPropertyStr(ctx, st, "navIdx") };
                                if (!jsIsException(ov) && !jsIsUndefined(ov)) * = unsafe { JS_ToInt32(ctx, &new_other_idx, ov) };
                                if (jsIsException(ov)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, ov);
                                let found_pos: i32 = -1;
                                let ai: u32 = 0;
                                while (ai < aff_cnt) : (ai += 1) {
                                    const an = unsafe { JS_GetPropertyUint32(ctx, aff_navs, ai) };
                                    const eq = navObjEq(an, sn);
                                    JS_FreeValue(ctx, an);
                                    if (eq) {
                                        found_pos = @intCast(ai);
                                        break;
                                    }
                                }
                                if (found_pos >= 0) {
                                    aff_idxs[@as(usize, @intCast(found_pos))] = new_other_idx;
                                } else if (aff_cnt < 32) {
                                    const other_realm = navGetRealmGlobal(ctx, sn);
                                    if (!navIsIframeRealm(ctx, other_realm)) top_aff_pos = @intCast(aff_cnt);
                                    JS_FreeValue(ctx, other_realm);
                                    * = unsafe { JS_SetPropertyUint32(ctx, aff_navs, aff_cnt, JS_DupValue(ctx, sn)) };
                                    aff_idxs[aff_cnt] = new_other_idx;
                                    aff_cnt += 1;
                                }
                            }
                            JS_FreeValue(ctx, sn);
                        }
                        JS_FreeValue(ctx, st);
                    }

                    const initiator_is_iframe = navIsIframeRealm(ctx, caller_realm_jh);
                    // If initiator is an iframe and top is affected, run top FIRST so preventDefault() cancels the traversal.
                    if (initiator_is_iframe && top_aff_pos >= 0) {
                        const top_nav = unsafe { JS_GetPropertyUint32(ctx, aff_navs, @intCast(top_aff_pos)) };
                        const top_ok = navRunJointOtherTraverse(ctx, top_nav, aff_idxs[@as(usize, @intCast(top_aff_pos))]);
                        JS_FreeValue(ctx, top_nav);
                        if (!top_ok) {
                            JS_FreeValue(ctx, jh);
                            const exc = navMakeDOMExceptionInRealm(ctx, caller_realm_jh, "Navigation was aborted.", "AbortError");
                            let a1: [1]JSValue = [exc];
                            const r1 = unsafe { JS_Call(ctx, rej_c, jsUndefined(), 1, @ptrCast(&a1[0])) };
                            if (jsIsException(r1)) JS_FreeValue(ctx, JS_GetException(ctx));
                            JS_FreeValue(ctx, r1);
                            let a2: [1]JSValue = [exc];
                            const r2 = unsafe { JS_Call(ctx, rej_f, jsUndefined(), 1, @ptrCast(&a2[0])) };
                            if (jsIsException(r2)) JS_FreeValue(ctx, JS_GetException(ctx));
                            JS_FreeValue(ctx, r2);
                            JS_FreeValue(ctx, exc);
                            return jsUndefined();
                        }
                    }

                    if (!initiator_is_iframe && aff_cnt > 0) {
                        defer_aff_navs = JS_DupValue(ctx, aff_navs);
                        defer_aff_idxs = aff_idxs;
                        defer_aff_cnt = aff_cnt;
                        defer_target_j = target_j;
                        has_deferred_others = true;
                    } else {
                        unsafe {
                            * = JS_DefinePropertyValueStr(ctx, top_g_jh, "__capsurf_joint_history_idx", jsInt(target_j), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                        }
                        let ai2: u32 = 0;
                        while (ai2 < aff_cnt) : (ai2 += 1) {
                            if (initiator_is_iframe && top_aff_pos >= 0 && @as(i32, @intCast(ai2)) == top_aff_pos) continue;
                            const o_nav = unsafe { JS_GetPropertyUint32(ctx, aff_navs, ai2) };
                            * = navRunJointOtherTraverse(ctx, o_nav, aff_idxs[ai2]);
                            JS_FreeValue(ctx, o_nav);
                        }
                    }
                }
            }
        }
        if (jsIsException(jh)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, jh);
    }
    if (!same_doc) {
        const realm_g = navGetRealmGlobal(ctx, nav_obj);
        if (!jsIsException(realm_g)) {
            if (realm_g.tag == JS_TAG_OBJECT) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, realm_g, "_nav_unloading", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                navDispatchSimpleEvent(ctx, realm_g, "beforeunload");
                unsafe { * = JS_DefinePropertyValueStr(ctx, realm_g, "_nav_unloading", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
            }
            JS_FreeValue(ctx, realm_g);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    }
    const rv = navPerformNavigationWithCaps(
        ctx,
        nav_obj,
        "traverse",
        t_url,
        target_idx,
        t_key,
        t_id,
        t_state,
        false,
        info_val,
        same_doc,
        true,
        committed_p,
        finished_p,
        res_c,
        rej_c,
        res_f,
        rej_f,
    );
    if (jsIsException(rv)) {
        const exc = JS_GetException(ctx);
        let a1: [1]JSValue = [exc];
        const r1 = unsafe { JS_Call(ctx, rej_c, jsUndefined(), 1, @ptrCast(&a1[0])) };
        if (jsIsException(r1)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r1);
        let a2: [1]JSValue = [exc];
        const r2 = unsafe { JS_Call(ctx, rej_f, jsUndefined(), 1, @ptrCast(&a2[0])) };
        if (jsIsException(r2)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r2);
        JS_FreeValue(ctx, exc);
    } else {
        JS_FreeValue(ctx, rv);
        if (has_deferred_others && navGetCurrentIndex(ctx, nav_obj) == target_idx) {
            const top_g_post = JS_GetGlobalObject(ctx);
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, top_g_post, "__capsurf_joint_history_idx", jsInt(defer_target_j), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
            JS_FreeValue(ctx, top_g_post);
            let dai: u32 = 0;
            while (dai < defer_aff_cnt) : (dai += 1) {
                const o_nav = unsafe { JS_GetPropertyUint32(ctx, defer_aff_navs, dai) };
                * = navRunJointOtherTraverse(ctx, o_nav, defer_aff_idxs[dai]);
                JS_FreeValue(ctx, o_nav);
            }
        }
    }
    if (has_deferred_others) {
        JS_FreeValue(ctx, defer_aff_navs);
    }
    return jsUndefined();
}

fn navTraverseToIndex(ctx: *JSContext, nav_obj: JSValue, entries: JSValue, target_idx: i32, info_val: JSValue): JSValue {
    if (navIsUnloading(ctx, nav_obj)) {
        return navMakeRejectedResultForNav(ctx, nav_obj, "InvalidStateError", "Cannot navigate during unload.");
    }
    const cur_idx = navGetCurrentIndex(ctx, nav_obj);
    const cur_entry = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(cur_idx)) };
    defer JS_FreeValue(ctx, cur_entry);
    const cur_url = unsafe { JS_GetPropertyStr(ctx, cur_entry, "__nhe_url") };
    defer JS_FreeValue(ctx, cur_url);
    const target_entry = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(target_idx)) };
    defer JS_FreeValue(ctx, target_entry);
    const t_url = unsafe { JS_GetPropertyStr(ctx, target_entry, "__nhe_url") };
    defer JS_FreeValue(ctx, t_url);
    const t_key = unsafe { JS_GetPropertyStr(ctx, target_entry, "__nhe_key") };
    defer JS_FreeValue(ctx, t_key);
    const t_id = unsafe { JS_GetPropertyStr(ctx, target_entry, "__nhe_id") };
    defer JS_FreeValue(ctx, t_id);
    const t_state = unsafe { JS_GetPropertyStr(ctx, target_entry, "__nhe_state") };
    defer JS_FreeValue(ctx, t_state);
    const same_doc = navIsSameDocument(ctx, cur_url, t_url);

    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, realm_g);

    let upcoming = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_upcoming_traverses") };
    if (upcoming.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, upcoming);
        upcoming = JS_NewObject(ctx);
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_upcoming_traverses", JS_DupValue(ctx, upcoming), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
    }
    defer JS_FreeValue(ctx, upcoming);
    const key_atom = unsafe { JS_ValueToAtom(ctx, t_key) };
    const existing = unsafe { JS_GetProperty(ctx, upcoming, key_atom) };
    if (existing.tag == JS_TAG_OBJECT) {
        const ex_c = unsafe { JS_GetPropertyStr(ctx, existing, "committedP") };
        const ex_f = unsafe { JS_GetPropertyStr(ctx, existing, "finishedP") };
        JS_FreeValue(ctx, existing);
        JS_FreeAtom(ctx, key_atom);
        return navMakeResultPair(ctx, realm_g, ex_c, ex_f);
    }
    JS_FreeValue(ctx, existing);

    let rf_c: [2]JSValue = [jsUndefined(), jsUndefined()];
    const committed_p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf_c[0])) };
    let rf_f: [2]JSValue = [jsUndefined(), jsUndefined()];
    const finished_p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf_f[0])) };

    const rec = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, rec, "committedP", JS_DupValue(ctx, committed_p));
        * = JS_SetPropertyStr(ctx, rec, "finishedP", JS_DupValue(ctx, finished_p));
        * = JS_SetProperty(ctx, upcoming, key_atom, rec);
    }
    JS_FreeAtom(ctx, key_atom);

    const task_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, task_obj, "nav", JS_DupValue(ctx, nav_obj));
        * = JS_SetPropertyStr(ctx, task_obj, "url", JS_DupValue(ctx, t_url));
        * = JS_SetPropertyStr(ctx, task_obj, "key", JS_DupValue(ctx, t_key));
        * = JS_SetPropertyStr(ctx, task_obj, "id", JS_DupValue(ctx, t_id));
        * = JS_SetPropertyStr(ctx, task_obj, "state", JS_DupValue(ctx, t_state));
        * = JS_SetPropertyStr(ctx, task_obj, "info", JS_DupValue(ctx, info_val));
        * = JS_SetPropertyStr(ctx, task_obj, "targetIdx", jsInt(target_idx));
        * = JS_SetPropertyStr(ctx, task_obj, "sameDoc", jsBool(same_doc));
        * = JS_SetPropertyStr(ctx, task_obj, "committedP", JS_DupValue(ctx, committed_p));
        * = JS_SetPropertyStr(ctx, task_obj, "finishedP", JS_DupValue(ctx, finished_p));
        * = JS_SetPropertyStr(ctx, task_obj, "resC", rf_c[0]);
        * = JS_SetPropertyStr(ctx, task_obj, "rejC", rf_c[1]);
        * = JS_SetPropertyStr(ctx, task_obj, "resF", rf_f[0]);
        * = JS_SetPropertyStr(ctx, task_obj, "rejF", rf_f[1]);
    }
    let fd: [1]JSValue = [task_obj];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_traverse_task_cb, "navTraverseTask", 0, 0, 1, @ptrCast(&fd[0])) };
    JS_FreeValue(ctx, task_obj);
    if (!jsIsException(cb)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const set_to = unsafe { JS_GetPropertyStr(ctx, g, "setTimeout") };
        if (!jsIsException(set_to) && JS_IsFunction(ctx, set_to)) {
            let targs: [2]JSValue = [cb, jsInt(0)];
            const r = unsafe { JS_Call(ctx, set_to, g, 2, @ptrCast(&targs[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, set_to);
        } else {
            if (jsIsException(set_to)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, set_to);
            const qmt = unsafe { JS_GetPropertyStr(ctx, g, "queueMicrotask") };
            if (!jsIsException(qmt) && JS_IsFunction(ctx, qmt)) {
                let qargs: [1]JSValue = [cb];
                const r = unsafe { JS_Call(ctx, qmt, jsUndefined(), 1, @ptrCast(&qargs[0])) };
                if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r);
            }
            if (jsIsException(qmt)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, qmt);
        }
        JS_FreeValue(ctx, cb);
    } else {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    return navMakeResultPair(ctx, realm_g, committed_p, finished_p);
}

@c fn qjs_navigation_traverse_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_navigation_class_id) == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'traverseTo' on 'Navigation': 1 argument required, but only 0 present.");
    if (navIsDetached(ctx, this_val)) {
        return navMakeRejectedResultForNav(ctx, this_val, "InvalidStateError", "Cannot traverse in a detached window.");
    }
    const entries = navEnsureEntries(ctx, this_val);
    if (jsIsException(entries)) return entries;
    defer JS_FreeValue(ctx, entries);

    let key_len: usize = 0;
    const key_ptr = wmToStringSlice(ctx, wmGetArg(argc, argv, 0), &key_len);
    if (key_ptr == null) return jsException();
    defer JS_FreeCString(ctx, key_ptr);
    const want_key = unsafe { key_ptr.?[0..key_len] };

    const n = navGetArrayLen(ctx, entries);
    let found_idx: i32 = -1;
    let i: u32 = 0;
    while (i < n) : (i += 1) {
        const e = unsafe { JS_GetPropertyUint32(ctx, entries, i) };
        const ek = unsafe { JS_GetPropertyStr(ctx, e, "__nhe_key") };
        let ek_len: usize = 0;
        const ek_ptr = wmToStringSlice(ctx, ek, &ek_len);
        if (ek_ptr != null) {
            if (std.mem.eql(u8, unsafe { ek_ptr.?[0..ek_len] }, want_key)) {
                found_idx = @intCast(i);
            }
            JS_FreeCString(ctx, ek_ptr);
        }
        JS_FreeValue(ctx, ek);
        JS_FreeValue(ctx, e);
        if (found_idx >= 0) break;
    }
    if (found_idx < 0) {
        return navMakeRejectedResultForNav(ctx, this_val, "InvalidStateError", "The specified key does not match any navigation history entry.");
    }
    const opts = wmGetArg(argc, argv, 1);
    let info_val = jsUndefined();
    if (opts.tag == JS_TAG_OBJECT) {
        info_val = unsafe { JS_GetPropertyStr(ctx, opts, "info") };
        if (jsIsException(info_val)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            info_val = jsUndefined();
        }
    }
    defer JS_FreeValue(ctx, info_val);
    return navTraverseToIndex(ctx, this_val, entries, found_idx, info_val);
}

@c fn qjs_navigation_back(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_navigation_class_id) == null) return jsException();
    if (navIsDetached(ctx, this_val)) {
        return navMakeRejectedResultForNav(ctx, this_val, "InvalidStateError", "Cannot go back in a detached window.");
    }
    const entries = navEnsureEntries(ctx, this_val);
    if (jsIsException(entries)) return entries;
    defer JS_FreeValue(ctx, entries);
    const cur_idx = navGetCurrentIndex(ctx, this_val);
    if (cur_idx <= 0) {
        return navMakeRejectedResultForNav(ctx, this_val, "InvalidStateError", "Cannot go back from the first navigation history entry.");
    }
    const opts = wmGetArg(argc, argv, 0);
    let info_val = jsUndefined();
    if (opts.tag == JS_TAG_OBJECT) {
        info_val = unsafe { JS_GetPropertyStr(ctx, opts, "info") };
        if (jsIsException(info_val)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            info_val = jsUndefined();
        }
    }
    defer JS_FreeValue(ctx, info_val);
    return navTraverseToIndex(ctx, this_val, entries, cur_idx - 1, info_val);
}

@c fn qjs_navigation_forward(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_navigation_class_id) == null) return jsException();
    if (navIsDetached(ctx, this_val)) {
        return navMakeRejectedResultForNav(ctx, this_val, "InvalidStateError", "Cannot go forward in a detached window.");
    }
    const entries = navEnsureEntries(ctx, this_val);
    if (jsIsException(entries)) return entries;
    defer JS_FreeValue(ctx, entries);
    const cur_idx = navGetCurrentIndex(ctx, this_val);
    const n = navGetArrayLen(ctx, entries);
    if (@as(u32, @intCast(cur_idx)) + 1 >= n) {
        return navMakeRejectedResultForNav(ctx, this_val, "InvalidStateError", "Cannot go forward from the last navigation history entry.");
    }
    const opts = wmGetArg(argc, argv, 0);
    let info_val = jsUndefined();
    if (opts.tag == JS_TAG_OBJECT) {
        info_val = unsafe { JS_GetPropertyStr(ctx, opts, "info") };
        if (jsIsException(info_val)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            info_val = jsUndefined();
        }
    }
    defer JS_FreeValue(ctx, info_val);
    return navTraverseToIndex(ctx, this_val, entries, cur_idx + 1, info_val);
}

@c fn qjs_navigation_get_activation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigation_class_id) == null) return jsException();
    const existing = unsafe { JS_GetPropertyStr(ctx, this_val, "__nav_activation") };
    if (!jsIsException(existing) && !jsIsUndefined(existing) && !jsIsNull(existing)) {
        return existing;
    }
    if (jsIsException(existing)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, existing);

    const entries = navEnsureEntries(ctx, this_val);
    if (jsIsException(entries)) return entries;
    defer JS_FreeValue(ctx, entries);
    const cur_idx = navGetCurrentIndex(ctx, this_val);
    const cur_entry = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(cur_idx)) };
    defer JS_FreeValue(ctx, cur_entry);
    if (navIsInitialAboutBlank(ctx, cur_entry)) {
        return jsNull();
    }
    let nt = jsNewString(ctx, "push");
    const last_nt = unsafe { JS_GetPropertyStr(ctx, this_val, "__nav_last_nav_type") };
    if (!jsIsException(last_nt) && last_nt.tag == JS_TAG_STRING) {
        JS_FreeValue(ctx, nt);
        nt = last_nt;
    } else {
        if (jsIsException(last_nt)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, last_nt);
    }
    defer JS_FreeValue(ctx, nt);
    const act = navCreateActivation(ctx, cur_entry, jsNull(), nt);
    if (jsIsException(act)) return act;
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, this_val, "__nav_activation", JS_DupValue(ctx, act), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    const realm_g = navGetRealmGlobal(ctx, this_val);
    if (!jsIsException(realm_g) && realm_g.tag == JS_TAG_OBJECT) {
        const cur_doc = unsafe { JS_GetPropertyStr(ctx, realm_g, "document") };
        if (!jsIsException(cur_doc) && cur_doc.tag == JS_TAG_OBJECT) {
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, this_val, "__nav_act_doc", cur_doc, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
        } else {
            if (jsIsException(cur_doc)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, cur_doc);
        }
    } else if (jsIsException(realm_g)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, realm_g);
    return act;
}

@c fn qjs_capsurf_nav_sync_history(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsUndefined();
    const nav_obj = wmGetArg(argc, argv, 0);
    if (nav_obj.tag != JS_TAG_OBJECT || webidlCheckBrand(ctx, nav_obj, g_navigation_class_id) == null) {
        if (nav_obj.tag == JS_TAG_OBJECT) JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    const skip_realm = navGetRealmGlobal(ctx, nav_obj);
    if (!jsIsException(skip_realm) && skip_realm.tag == JS_TAG_OBJECT) {
        const skip_v = unsafe { JS_GetPropertyStr(ctx, skip_realm, "__capsurf_skip_nav_sync") };
        const should_skip = jsToBool(ctx, skip_v);
        JS_FreeValue(ctx, skip_v);
        if (should_skip) {
            JS_FreeValue(ctx, skip_realm);
            return jsUndefined();
        }
    } else if (jsIsException(skip_realm)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, skip_realm);

    // Read __nav_act_doc BEFORE navEnsureEntries, which lazily initializes it to the current document.
    let last_doc_sync = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_act_doc") };
    if (jsIsException(last_doc_sync)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        last_doc_sync = jsUndefined();
    }
    defer JS_FreeValue(ctx, last_doc_sync);

    const entries = navEnsureEntries(ctx, nav_obj);
    if (jsIsException(entries) || !JS_IsArray(entries)) {
        if (jsIsException(entries)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, entries);
        return jsUndefined();
    }
    const entries_len = navGetArrayLen(ctx, entries);
    if (entries_len == 0) {
        JS_FreeValue(ctx, entries);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, entries);

    const nt_val = wmGetArg(argc, argv, 1);
    const url_val = wmGetArg(argc, argv, 2);
    const target_idx_val = wmGetArg(argc, argv, 3);
    const state_val = wmGetArg(argc, argv, 4);
    const hc_val = wmGetArg(argc, argv, 5);

    let nt_len: usize = 0;
    const nt_ptr = wmToStringSlice(ctx, nt_val, &nt_len);
    if (nt_ptr == null) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    const nt_slice = unsafe { nt_ptr.?[0..nt_len] };
    defer JS_FreeCString(ctx, nt_ptr);

    let target_idx: i32 = 0;
    * = unsafe { JS_ToInt32(ctx, &target_idx, target_idx_val) };
    const hash_change = jsToBool(ctx, hc_val);

    const cur_idx = navGetCurrentIndex(ctx, nav_obj);
    const prev_entry = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(cur_idx)) };
    defer JS_FreeValue(ctx, prev_entry);

    const realm_g_sync = navGetRealmGlobal(ctx, nav_obj);
    let cur_doc_sync = jsUndefined();
    if (!jsIsException(realm_g_sync) && realm_g_sync.tag == JS_TAG_OBJECT) {
        cur_doc_sync = unsafe { JS_GetPropertyStr(ctx, realm_g_sync, "document") };
        if (jsIsException(cur_doc_sync)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            cur_doc_sync = jsUndefined();
        }
    } else if (jsIsException(realm_g_sync)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, realm_g_sync);
    defer JS_FreeValue(ctx, cur_doc_sync);

    const prev_is_initial_blank = navIsInitialAboutBlank(ctx, prev_entry);
    let effective_nt = nt_slice;
    let effective_nt_val = JS_DupValue(ctx, nt_val);
    defer JS_FreeValue(ctx, effective_nt_val);
    let pre_load_hash_replace = false;
    if (hash_change && cur_doc_sync.tag == JS_TAG_OBJECT && !jsIsNull(cur_doc_sync)) {
        const rs_v = unsafe { JS_GetPropertyStr(ctx, cur_doc_sync, "readyState") };
        if (!jsIsException(rs_v)) {
            if (rs_v.tag == JS_TAG_STRING) {
                let rs_len: usize = 0;
                const rs_ptr = wmToStringSlice(ctx, rs_v, &rs_len);
                if (rs_ptr != null) {
                    const rs_s = unsafe { rs_ptr.?[0..rs_len] };
                    pre_load_hash_replace = !std.mem.eql(u8, rs_s, "complete");
                    JS_FreeCString(ctx, rs_ptr);
                }
            }
            JS_FreeValue(ctx, rs_v);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    }
    if (std.mem.eql(u8, effective_nt, "push") && ((cur_idx == 0 && prev_is_initial_blank) || pre_load_hash_replace)) {
        effective_nt = "replace";
        JS_FreeValue(ctx, effective_nt_val);
        effective_nt_val = jsNewString(ctx, "replace");
    }

    const is_same_doc_sync = !prev_is_initial_blank && cur_doc_sync.tag == JS_TAG_OBJECT && last_doc_sync.tag == JS_TAG_OBJECT && unsafe { JS_IsSameValue(ctx, cur_doc_sync, last_doc_sync) };

    const pending_act_url = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_act_pending_url") };
    if (!jsIsException(pending_act_url) && pending_act_url.tag == JS_TAG_STRING && navIsExactSameUrl(ctx, pending_act_url, url_val)) {
        JS_FreeValue(ctx, pending_act_url);
        const cur_e_sync = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(cur_idx)) };
        const new_doc_id = navGetDocId(ctx, cur_e_sync);
        if (std.mem.eql(u8, effective_nt, "push") || std.mem.eql(u8, effective_nt, "replace") || std.mem.eql(u8, effective_nt, "traverse")) {
            let need_act = false;
            const cur_act = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_activation") };
            if (jsIsException(cur_act) || jsIsUndefined(cur_act) || jsIsNull(cur_act)) {
                if (jsIsException(cur_act)) JS_FreeValue(ctx, JS_GetException(ctx));
                need_act = true;
            } else {
                const cur_nt = unsafe { JS_GetPropertyStr(ctx, cur_act, "__na_navigationType") };
                if (!jsIsException(cur_nt) && cur_nt.tag == JS_TAG_STRING) {
                    let cur_nt_len: usize = 0;
                    const cur_nt_ptr = wmToStringSlice(ctx, cur_nt, &cur_nt_len);
                    if (cur_nt_ptr != null) {
                        const cur_nt_slice = unsafe { cur_nt_ptr.?[0..cur_nt_len] };
                        if (!std.mem.eql(u8, cur_nt_slice, effective_nt)) {
                            need_act = true;
                        }
                        JS_FreeCString(ctx, cur_nt_ptr);
                    }
                } else {
                    if (jsIsException(cur_nt)) JS_FreeValue(ctx, JS_GetException(ctx));
                    need_act = true;
                }
                JS_FreeValue(ctx, cur_nt);
            }
            JS_FreeValue(ctx, cur_act);
            if (need_act && cur_e_sync.tag == JS_TAG_OBJECT) {
                let prev_url = unsafe { JS_GetPropertyStr(ctx, prev_entry, "__nhe_url") };
                if (jsIsException(prev_url)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                    prev_url = jsNewString(ctx, "");
                }
                const same_origin = !prev_is_initial_blank && navIsSameOriginUrl(ctx, prev_url, url_val);
                JS_FreeValue(ctx, prev_url);
                const act_from = if (same_origin) prev_entry else jsNull();
                const act = navCreateActivation(ctx, cur_e_sync, act_from, effective_nt_val);
                if (!jsIsException(act)) {
                    unsafe {
                        * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_activation", act, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                    }
                } else {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
            }
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_last_nav_type", JS_DupValue(ctx, effective_nt_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
        }
        JS_FreeValue(ctx, cur_e_sync);
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_act_pending_url", jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            if (cur_doc_sync.tag == JS_TAG_OBJECT) {
                * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_act_doc", JS_DupValue(ctx, cur_doc_sync), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
            * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_cur_doc_id", jsInt(new_doc_id), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
        navUpdateSameDocumentFlags(ctx, entries, new_doc_id);
        return jsUndefined();
    }
    if (jsIsException(pending_act_url)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, pending_act_url);

    const entry_state_val = if (!is_same_doc_sync && jsIsNull(state_val)) jsUndefined() else state_val;

    let dest_key = jsNewString(ctx, "");
    let dest_id = jsNewString(ctx, "");
    defer {
        JS_FreeValue(ctx, dest_key);
        JS_FreeValue(ctx, dest_id);
    }
    if (std.mem.eql(u8, effective_nt, "push")) {
        let kb: [64]u8 = [0; 64];
        let ib: [64]u8 = [0; 64];
        JS_FreeValue(ctx, dest_key);
        JS_FreeValue(ctx, dest_id);
        dest_key = jsNewString(ctx, navNextUid("nav-key", kb[0..]));
        dest_id = jsNewString(ctx, navNextUid("nav-id", ib[0..]));
    } else if (std.mem.eql(u8, effective_nt, "replace")) {
        const pk = unsafe { JS_GetPropertyStr(ctx, prev_entry, "__nhe_key") };
        if (!jsIsException(pk) && !jsIsUndefined(pk)) {
            JS_FreeValue(ctx, dest_key);
            dest_key = pk;
        } else {
            if (jsIsException(pk)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, pk);
        }
        let ib: [64]u8 = [0; 64];
        JS_FreeValue(ctx, dest_id);
        dest_id = jsNewString(ctx, navNextUid("nav-id", ib[0..]));
    } else if (std.mem.eql(u8, effective_nt, "traverse")) {
        if (target_idx < 0 || @as(u32, @intCast(target_idx)) >= entries_len) {
            return jsUndefined();
        }
        const te = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(target_idx)) };
        const tk = unsafe { JS_GetPropertyStr(ctx, te, "__nhe_key") };
        const ti = unsafe { JS_GetPropertyStr(ctx, te, "__nhe_id") };
        JS_FreeValue(ctx, te);
        if (!jsIsException(tk) && !jsIsUndefined(tk)) {
            JS_FreeValue(ctx, dest_key);
            dest_key = tk;
        } else {
            if (jsIsException(tk)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, tk);
        }
        if (!jsIsException(ti) && !jsIsUndefined(ti)) {
            JS_FreeValue(ctx, dest_id);
            dest_id = ti;
        } else {
            if (jsIsException(ti)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, ti);
        }
    }

    let skip_dispatch_once = false;
    const sdo_v = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_skip_dispatch_once") };
    if (jsIsException(sdo_v)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        skip_dispatch_once = jsToBool(ctx, sdo_v);
        JS_FreeValue(ctx, sdo_v);
    }
    if (skip_dispatch_once) {
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_skip_dispatch_once", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
    }

    let intercepted_ev = jsUndefined();
    defer JS_FreeValue(ctx, intercepted_ev);
    let pending_non_intr_ev = jsUndefined();
    defer JS_FreeValue(ctx, pending_non_intr_ev);
    if (!skip_dispatch_once) {
        navAbortPendingNonIntercepted(ctx, nav_obj);
        navAbortOngoing(ctx, nav_obj);
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const ne_ctor = unsafe { JS_GetPropertyStr(ctx, g, "NavigateEvent") };
        if (JS_IsFunction(ctx, ne_ctor)) {
            const is_push_or_replace = std.mem.eql(u8, effective_nt, "push") || std.mem.eql(u8, effective_nt, "replace");
            const dest_idx: i32 = if (is_push_or_replace) -1 else target_idx;
            const empty_dest_str = jsNewString(ctx, "");
            defer JS_FreeValue(ctx, empty_dest_str);
            const ev_dest_key = if (is_push_or_replace) empty_dest_str else dest_key;
            const ev_dest_id = if (is_push_or_replace) empty_dest_str else dest_id;
            const dest = navCreateDest(ctx, url_val, ev_dest_key, ev_dest_id, dest_idx, true, state_val);
            if (!jsIsException(dest)) {
                const init_obj = JS_NewObject(ctx);
                unsafe {
                    * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(true));
                    * = JS_SetPropertyStr(ctx, init_obj, "navigationType", JS_DupValue(ctx, effective_nt_val));
                    * = JS_SetPropertyStr(ctx, init_obj, "destination", dest);
                    * = JS_SetPropertyStr(ctx, init_obj, "canIntercept", jsBool(true));
                    * = JS_SetPropertyStr(ctx, init_obj, "userInitiated", jsBool(false));
                    * = JS_SetPropertyStr(ctx, init_obj, "hashChange", jsBool(hash_change));
                }
                const nav_ac = navAttachNewAbortSignal(ctx, g, init_obj);
                let cargs: [2]JSValue = [jsNewString(ctx, "navigate"), init_obj];
                const ev = unsafe { JS_CallConstructor(ctx, ne_ctor, 2, @ptrCast(&cargs[0])) };
                JS_FreeValue(ctx, cargs[0]);
                JS_FreeValue(ctx, cargs[1]);
                if (!jsIsException(ev)) {
                    if (nav_ac.tag == JS_TAG_OBJECT) {
                        unsafe { * = JS_DefinePropertyValueStr(ctx, ev, "__ne_abort_controller", nav_ac, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                    } else {
                        JS_FreeValue(ctx, nav_ac);
                    }
                    unsafe {
                        * = JS_DefinePropertyValueStr(ctx, ev, "__nav_trusted", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                        * = JS_DefinePropertyValueStr(ctx, ev, "__nav_owner", JS_DupValue(ctx, nav_obj), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                        * = JS_DefinePropertyValueStr(ctx, ev, "__nav_dispatching", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                    }
                    const disp = unsafe { JS_GetPropertyStr(ctx, nav_obj, "dispatchEvent") };
                    if (JS_IsFunction(ctx, disp)) {
                        let dargs: [1]JSValue = [ev];
                        const dr = unsafe { JS_Call(ctx, disp, nav_obj, 1, @ptrCast(&dargs[0])) };
                        if (jsIsException(dr)) JS_FreeValue(ctx, JS_GetException(ctx));
                        JS_FreeValue(ctx, dr);
                    }
                    JS_FreeValue(ctx, disp);
                    unsafe {
                        * = JS_DefinePropertyValueStr(ctx, ev, "__nav_dispatching", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                    }
                    const dp_v = unsafe { JS_GetPropertyStr(ctx, ev, "defaultPrevented") };
                    const is_prevented = jsToBool(ctx, dp_v);
                    JS_FreeValue(ctx, dp_v);
                    if (is_prevented) {
                        const realm_dp = navGetRealmGlobal(ctx, nav_obj);
                        const exc = navMakeDOMExceptionInRealm(ctx, realm_dp, "Navigation was aborted.", "AbortError");
                        navAbortEventSignal(ctx, ev, exc);
                        navDispatchErrorEvent(ctx, nav_obj, exc);
                        JS_FreeValue(ctx, exc);
                        JS_FreeValue(ctx, realm_dp);
                        JS_FreeValue(ctx, ev);
                        JS_FreeValue(ctx, ne_ctor);
                        return jsBool(false);
                    }
                    const intr_v = unsafe { JS_GetPropertyStr(ctx, ev, "_intercepted") };
                    const is_intr = jsToBool(ctx, intr_v);
                    JS_FreeValue(ctx, intr_v);
                    if (is_intr) {
                        intercepted_ev = ev;
                    } else {
                        pending_non_intr_ev = ev;
                    }
                } else {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
        }
        JS_FreeValue(ctx, ne_ctor);
    }

    let committed_entry = JS_DupValue(ctx, prev_entry);
    defer JS_FreeValue(ctx, committed_entry);
    const disposed_sync = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, disposed_sync);
    let disposed_sync_count: u32 = 0;
    if (!is_same_doc_sync) {
        const prev_doc_id = navGetCurrentDocId(ctx, nav_obj);
        navSnapshotDocNoReferrer(ctx, nav_obj, entries, prev_doc_id);
    }
    if (std.mem.eql(u8, effective_nt, "push")) {
        let reset_cross_origin = false;
        if (!is_same_doc_sync) {
            let prev_url_co = unsafe { JS_GetPropertyStr(ctx, prev_entry, "__nhe_url") };
            if (jsIsException(prev_url_co)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                prev_url_co = jsNewString(ctx, "");
            }
            reset_cross_origin = !navIsSameOriginUrl(ctx, prev_url_co, url_val);
            JS_FreeValue(ctx, prev_url_co);
        }
        const new_arr = JS_NewArray(ctx);
        if (reset_cross_origin) {
            let di: u32 = 0;
            while (di < entries_len) : (di += 1) {
                const old_e = unsafe { JS_GetPropertyUint32(ctx, entries, di) };
                if (old_e.tag == JS_TAG_OBJECT) {
                    unsafe { * = JS_DefinePropertyValueStr(ctx, old_e, "__nhe_index", jsInt(-1), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                }
                JS_FreeValue(ctx, old_e);
            }
        } else {
            let i: i32 = 0;
            while (i <= cur_idx) : (i += 1) {
                const existing_e = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(i)) };
                * = unsafe { JS_SetPropertyUint32(ctx, new_arr, @intCast(i), existing_e) };
            }
            let di: u32 = @intCast(cur_idx + 1);
            while (di < entries_len) : (di += 1) {
                const old_e = unsafe { JS_GetPropertyUint32(ctx, entries, di) };
                if (old_e.tag == JS_TAG_OBJECT) {
                    unsafe { * = JS_DefinePropertyValueStr(ctx, old_e, "__nhe_index", jsInt(-1), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                    if (is_same_doc_sync) {
                        * = unsafe { JS_SetPropertyUint32(ctx, disposed_sync, disposed_sync_count, old_e) };
                        disposed_sync_count += 1;
                    } else {
                        JS_FreeValue(ctx, old_e);
                    }
                } else {
                    JS_FreeValue(ctx, old_e);
                }
            }
        }
        let new_idx: i32 = cur_idx + 1;
        if (reset_cross_origin) {
            new_idx = 0;
        }
        const new_entry = navCreateEntry(ctx, nav_obj, url_val, dest_key, dest_id, new_idx, is_same_doc_sync, entry_state_val);
        if (!jsIsException(new_entry)) {
            const new_doc_id = navGetDocId(ctx, new_entry);
            JS_FreeValue(ctx, committed_entry);
            committed_entry = JS_DupValue(ctx, new_entry);
            unsafe {
                * = JS_SetPropertyUint32(ctx, new_arr, @intCast(new_idx), new_entry);
                * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_entries", new_arr, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_index", jsInt(new_idx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
            if (!is_same_doc_sync) {
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_cur_doc_id", jsInt(new_doc_id), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                }
                navUpdateSameDocumentFlags(ctx, new_arr, new_doc_id);
            }
            const g_bump = JS_GetGlobalObject(ctx);
            const realm_g_bump = navGetRealmGlobal(ctx, nav_obj);
            navBumpJointHistoryExtra(ctx, g_bump, realm_g_bump);
            navRecordJointPush(ctx, g_bump, nav_obj, prev_entry, dest_key, cur_idx, new_idx);
            if (reset_cross_origin) {
                const jh_co = unsafe { JS_GetPropertyStr(ctx, g_bump, "__capsurf_joint_history") };
                if (!jsIsException(jh_co) && jh_co.tag == JS_TAG_OBJECT && !jsIsNull(jh_co)) {
                    const jh_idx_co = navGetJointHistoryIdx(ctx, g_bump);
                    const st_co = unsafe { JS_GetPropertyUint32(ctx, jh_co, @intCast(jh_idx_co)) };
                    if (st_co.tag == JS_TAG_OBJECT && !jsIsNull(st_co)) {
                        unsafe {
                            * = JS_DefinePropertyValueStr(ctx, st_co, "crossOriginReset", jsBool(true), JS_PROP_C_W_E);
                        }
                    }
                    JS_FreeValue(ctx, st_co);
                }
                if (jsIsException(jh_co)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, jh_co);
            }
            JS_FreeValue(ctx, realm_g_bump);
            JS_FreeValue(ctx, g_bump);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, new_arr);
        }
    } else if (std.mem.eql(u8, effective_nt, "replace")) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, prev_entry, "__nhe_index", jsInt(-1), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        if (is_same_doc_sync && prev_entry.tag == JS_TAG_OBJECT) {
            * = unsafe { JS_SetPropertyUint32(ctx, disposed_sync, disposed_sync_count, JS_DupValue(ctx, prev_entry)) };
            disposed_sync_count += 1;
        }
        const new_entry = navCreateEntry(ctx, nav_obj, url_val, dest_key, dest_id, cur_idx, is_same_doc_sync, entry_state_val);
        if (!jsIsException(new_entry)) {
            const new_doc_id = navGetDocId(ctx, new_entry);
            JS_FreeValue(ctx, committed_entry);
            committed_entry = JS_DupValue(ctx, new_entry);
            unsafe {
                * = JS_SetPropertyUint32(ctx, entries, @intCast(cur_idx), new_entry);
                * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_index", jsInt(cur_idx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
            if (!is_same_doc_sync) {
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, prev_entry, "__nhe_sameDocument", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                    * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_cur_doc_id", jsInt(new_doc_id), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                }
                navUpdateSameDocumentFlags(ctx, entries, new_doc_id);
            }
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    } else if (std.mem.eql(u8, effective_nt, "traverse")) {
        const nc_v = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_traverse_non_contiguous") };
        const non_contig_tr = !jsIsException(nc_v) && jsToBool(ctx, nc_v);
        if (jsIsException(nc_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, nc_v);
        if (non_contig_tr) {
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_traverse_non_contiguous", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_last_traverse_non_contig", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
            const new_arr_nc = JS_NewArray(ctx);
            const new_entry_nc = navCreateEntry(ctx, nav_obj, url_val, dest_key, dest_id, 0, false, entry_state_val);
            if (!jsIsException(new_entry_nc)) {
                const new_doc_id = navGetDocId(ctx, new_entry_nc);
                JS_FreeValue(ctx, committed_entry);
                committed_entry = JS_DupValue(ctx, new_entry_nc);
                unsafe {
                    * = JS_SetPropertyUint32(ctx, new_arr_nc, 0, new_entry_nc);
                    * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_entries", new_arr_nc, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                    * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_index", jsInt(0), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                    * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_cur_doc_id", jsInt(new_doc_id), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                }
                navUpdateSameDocumentFlags(ctx, new_arr_nc, new_doc_id);
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
                JS_FreeValue(ctx, new_arr_nc);
            }
        } else {
            JS_FreeValue(ctx, committed_entry);
            committed_entry = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(target_idx)) };
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_index", jsInt(target_idx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
            if (!is_same_doc_sync) {
                const new_doc_id = navGetDocId(ctx, committed_entry);
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_cur_doc_id", jsInt(new_doc_id), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                }
                navUpdateSameDocumentFlags(ctx, entries, new_doc_id);
            }
        }
    }

    // Update navigation.activation for cross-document navigations (push/replace/traverse).
    // Same-document history.pushState/replaceState keep the same document object.
    if (std.mem.eql(u8, effective_nt, "push") || std.mem.eql(u8, effective_nt, "replace") || std.mem.eql(u8, effective_nt, "traverse")) {
        if (!is_same_doc_sync) {
            let prev_url = unsafe { JS_GetPropertyStr(ctx, prev_entry, "__nhe_url") };
            if (jsIsException(prev_url)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
                prev_url = jsNewString(ctx, "");
            }
            const nc_flag_v = unsafe { JS_GetPropertyStr(ctx, nav_obj, "__nav_last_traverse_non_contig") };
            const is_nc_act = !jsIsException(nc_flag_v) && jsToBool(ctx, nc_flag_v);
            if (jsIsException(nc_flag_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, nc_flag_v);
            if (is_nc_act) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_last_traverse_non_contig", jsBool(false), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
            }
            const same_origin = !prev_is_initial_blank && !is_nc_act && navIsSameOriginUrl(ctx, prev_url, url_val);
            JS_FreeValue(ctx, prev_url);
            const act_from = if (same_origin) prev_entry else jsNull();
            const act = navCreateActivation(ctx, committed_entry, act_from, effective_nt_val);
            if (!jsIsException(act)) {
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_activation", act, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                }
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_last_nav_type", JS_DupValue(ctx, effective_nt_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
            if (cur_doc_sync.tag == JS_TAG_OBJECT) {
                unsafe {
                    * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_act_doc", JS_DupValue(ctx, cur_doc_sync), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                }
            }
        }
    }

    if (!jsIsUndefined(intercepted_ev)) {
        const realm_intr = navGetRealmGlobal(ctx, nav_obj);
        defer JS_FreeValue(ctx, realm_intr);
        navAbortOngoing(ctx, nav_obj);
        const committed_p_s = navMakeResolvedPromiseInRealm(ctx, realm_intr, committed_entry);
        defer JS_FreeValue(ctx, committed_p_s);
        let rf_s: [2]JSValue = [jsUndefined(), jsUndefined()];
        const finished_p_s = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf_s[0])) };
        defer JS_FreeValue(ctx, finished_p_s);
        defer {
            JS_FreeValue(ctx, rf_s[0]);
            JS_FreeValue(ctx, rf_s[1]);
        }
        const to_dest_s = unsafe { JS_GetPropertyStr(ctx, intercepted_ev, "__ne_destination") };
        defer JS_FreeValue(ctx, to_dest_s);
        const trans_obj_s = navCreateTransition(ctx, effective_nt_val, prev_entry, to_dest_s, committed_p_s, finished_p_s);
        if (!jsIsException(trans_obj_s)) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_transition", trans_obj_s, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        const state_obj_s = JS_NewObject(ctx);
        defer JS_FreeValue(ctx, state_obj_s);
        const ev_fr_s = unsafe { JS_GetPropertyStr(ctx, intercepted_ev, "_focusReset") };
        const ev_sc_s = unsafe { JS_GetPropertyStr(ctx, intercepted_ev, "_scroll") };
        let start_focus_seq_s: i32 = 0;
        if (realm_intr.tag == JS_TAG_OBJECT) {
            const doc_s = unsafe { JS_GetPropertyStr(ctx, realm_intr, "document") };
            if (doc_s.tag == JS_TAG_OBJECT) {
                const sv = unsafe { JS_GetPropertyStr(ctx, doc_s, "_focusChangeSeq") };
                if (!jsIsUndefined(sv) && !jsIsNull(sv)) * = unsafe { JS_ToInt32(ctx, &start_focus_seq_s, sv) };
                JS_FreeValue(ctx, sv);
            }
            JS_FreeValue(ctx, doc_s);
        }
        unsafe {
            * = JS_SetPropertyStr(ctx, state_obj_s, "pending", jsInt(0));
            * = JS_SetPropertyStr(ctx, state_obj_s, "failed", jsBool(false));
            * = JS_SetPropertyStr(ctx, state_obj_s, "focusSeq", jsInt(start_focus_seq_s));
            if (ev_fr_s.tag == JS_TAG_STRING) {
                * = JS_SetPropertyStr(ctx, state_obj_s, "focusReset", ev_fr_s);
            } else {
                JS_FreeValue(ctx, ev_fr_s);
                * = JS_SetPropertyStr(ctx, state_obj_s, "focusReset", jsNewString(ctx, "after-transition"));
            }
            if (ev_sc_s.tag == JS_TAG_STRING) {
                * = JS_SetPropertyStr(ctx, state_obj_s, "scroll", ev_sc_s);
            } else {
                JS_FreeValue(ctx, ev_sc_s);
                * = JS_SetPropertyStr(ctx, state_obj_s, "scroll", jsNewString(ctx, "after-transition"));
            }
            * = JS_SetPropertyStr(ctx, state_obj_s, "ev", JS_DupValue(ctx, intercepted_ev));
        }
        navSetOngoing(ctx, nav_obj, intercepted_ev, state_obj_s, rf_s[1]);
        navSaveEntryScroll(ctx, realm_intr, prev_entry);
        if (disposed_sync_count > 0) {
            navDispatchDisposeList(ctx, disposed_sync);
        }
        navDispatchCurrentEntryChange(ctx, nav_obj, effective_nt_val, prev_entry);
        if (!navStateIsFailed(ctx, state_obj_s)) {
            const handlers_s = unsafe { JS_GetPropertyStr(ctx, intercepted_ev, "_interceptHandlers") };
            defer JS_FreeValue(ctx, handlers_s);
            const h_len_s = navGetArrayLen(ctx, handlers_s);
            const p_ctor_s = unsafe { JS_GetPropertyStr(ctx, realm_intr, "Promise") };
            const p_resolve_fn_s = if (JS_IsFunction(ctx, p_ctor_s)) unsafe { JS_GetPropertyStr(ctx, p_ctor_s, "resolve") } else jsUndefined();
            defer {
                JS_FreeValue(ctx, p_ctor_s);
                JS_FreeValue(ctx, p_resolve_fn_s);
            }
            let pending_s: i32 = 0;
            let sync_failed_s = false;
            let sync_err_s = jsUndefined();
            let hi_s: u32 = 0;
            while (hi_s < h_len_s) : (hi_s += 1) {
                const hfn = unsafe { JS_GetPropertyUint32(ctx, handlers_s, hi_s) };
                if (JS_IsFunction(ctx, hfn)) {
                    let empty_args: [1]JSValue = [jsUndefined()];
                    const hr = unsafe { JS_Call(ctx, hfn, jsUndefined(), 0, @ptrCast(&empty_args[0])) };
                    if (jsIsException(hr)) {
                        sync_failed_s = true;
                        sync_err_s = JS_GetException(ctx);
                        JS_FreeValue(ctx, hfn);
                        break;
                    }
                    if (JS_IsFunction(ctx, p_resolve_fn_s)) {
                        let r_args: [1]JSValue = [hr];
                        const hp = unsafe { JS_Call(ctx, p_resolve_fn_s, p_ctor_s, 1, @ptrCast(&r_args[0])) };
                        JS_FreeValue(ctx, hr);
                        if (jsIsException(hp)) {
                            sync_failed_s = true;
                            sync_err_s = JS_GetException(ctx);
                            JS_FreeValue(ctx, hfn);
                            break;
                        }
                        const hp_then = unsafe { JS_GetPropertyStr(ctx, hp, "then") };
                        if (JS_IsFunction(ctx, hp_then)) {
                            pending_s += 1;
                            unsafe { * = JS_SetPropertyStr(ctx, state_obj_s, "pending", jsInt(pending_s)); }
                            let ok_data: [4]JSValue = [nav_obj, rf_s[0], state_obj_s, committed_entry];
                            let err_data: [4]JSValue = [nav_obj, rf_s[1], state_obj_s, intercepted_ev];
                            const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_intercept_on_ok, "onFulfilled", 1, 0, 4, @ptrCast(&ok_data[0])) };
                            const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_intercept_on_err, "onRejected", 1, 0, 4, @ptrCast(&err_data[0])) };
                            let targs: [2]JSValue = [on_ok, on_err];
                            const tr = unsafe { JS_Call(ctx, hp_then, hp, 2, @ptrCast(&targs[0])) };
                            if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx));
                            JS_FreeValue(ctx, tr);
                            JS_FreeValue(ctx, on_ok);
                            JS_FreeValue(ctx, on_err);
                        }
                        JS_FreeValue(ctx, hp_then);
                        JS_FreeValue(ctx, hp);
                    } else {
                        JS_FreeValue(ctx, hr);
                    }
                }
                JS_FreeValue(ctx, hfn);
            }
            if (sync_failed_s) {
                if (!navStateIsFailed(ctx, state_obj_s)) {
                    unsafe { * = JS_SetPropertyStr(ctx, state_obj_s, "failed", jsBool(true)); }
                    navClearOngoing(ctx, nav_obj);
                    navAbortEventSignal(ctx, intercepted_ev, sync_err_s);
                    navMaybeResetFocus(ctx, nav_obj, state_obj_s);
                    navDispatchErrorEvent(ctx, nav_obj, sync_err_s);
                    navRejectTransitionFinished(ctx, nav_obj, sync_err_s);
                    navClearTransition(ctx, nav_obj);
                    let a: [1]JSValue = [sync_err_s];
                    const r = unsafe { JS_Call(ctx, rf_s[1], jsUndefined(), 1, @ptrCast(&a[0])) };
                    if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
                    JS_FreeValue(ctx, r);
                }
                JS_FreeValue(ctx, sync_err_s);
            } else if (pending_s == 0 && !navStateIsFailed(ctx, state_obj_s)) {
                if (JS_IsFunction(ctx, p_resolve_fn_s)) {
                    let r_args: [1]JSValue = [jsUndefined()];
                    const hp = unsafe { JS_Call(ctx, p_resolve_fn_s, p_ctor_s, 1, @ptrCast(&r_args[0])) };
                    if (!jsIsException(hp)) {
                        const hp_then = unsafe { JS_GetPropertyStr(ctx, hp, "then") };
                        if (JS_IsFunction(ctx, hp_then)) {
                            pending_s = 1;
                            unsafe { * = JS_SetPropertyStr(ctx, state_obj_s, "pending", jsInt(1)); }
                            let ok_data: [4]JSValue = [nav_obj, rf_s[0], state_obj_s, committed_entry];
                            const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_intercept_on_ok, "onFulfilled", 1, 0, 4, @ptrCast(&ok_data[0])) };
                            let targs: [1]JSValue = [on_ok];
                            const tr = unsafe { JS_Call(ctx, hp_then, hp, 1, @ptrCast(&targs[0])) };
                            if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx));
                            JS_FreeValue(ctx, tr);
                            JS_FreeValue(ctx, on_ok);
                        }
                        JS_FreeValue(ctx, hp_then);
                        JS_FreeValue(ctx, hp);
                    } else {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    }
                }
                if (pending_s == 0) {
                    navClearOngoing(ctx, nav_obj);
                    navMaybeScroll(ctx, nav_obj, state_obj_s);
                    navMaybeResetFocus(ctx, nav_obj, state_obj_s);
                    navDispatchSimpleEvent(ctx, nav_obj, "navigatesuccess");
                    navResolveTransitionFinished(ctx, nav_obj);
                    navClearTransition(ctx, nav_obj);
                    let a: [1]JSValue = [committed_entry];
                    const r = unsafe { JS_Call(ctx, rf_s[0], jsUndefined(), 1, @ptrCast(&a[0])) };
                    if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
                    JS_FreeValue(ctx, r);
                }
            }
        }
        return jsUndefined();
    }

    if (std.mem.eql(u8, effective_nt, "traverse")) {
        const task_obj = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, task_obj, "nav", JS_DupValue(ctx, nav_obj));
            * = JS_SetPropertyStr(ctx, task_obj, "nt", JS_DupValue(ctx, effective_nt_val));
            * = JS_SetPropertyStr(ctx, task_obj, "from", JS_DupValue(ctx, prev_entry));
        }
        let fd: [1]JSValue = [task_obj];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_current_entry_change_task_cb, "navCurrentEntryChangeTask", 0, 0, 1, @ptrCast(&fd[0])) };
        JS_FreeValue(ctx, task_obj);
        if (!jsIsException(cb)) {
            const glob_cec = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, glob_cec);
            const set_to = unsafe { JS_GetPropertyStr(ctx, glob_cec, "setTimeout") };
            if (!jsIsException(set_to) && JS_IsFunction(ctx, set_to)) {
                let targs: [2]JSValue = [cb, jsInt(0)];
                const r = unsafe { JS_Call(ctx, set_to, glob_cec, 2, @ptrCast(&targs[0])) };
                if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, set_to);
            } else {
                if (jsIsException(set_to)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, set_to);
                const qmt = unsafe { JS_GetPropertyStr(ctx, glob_cec, "queueMicrotask") };
                if (!jsIsException(qmt) && JS_IsFunction(ctx, qmt)) {
                    let qargs: [1]JSValue = [cb];
                    const r = unsafe { JS_Call(ctx, qmt, jsUndefined(), 1, @ptrCast(&qargs[0])) };
                    if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r);
                }
                if (jsIsException(qmt)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, qmt);
            }
            JS_FreeValue(ctx, cb);
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    } else {
        if (disposed_sync_count > 0) {
            navDispatchDisposeList(ctx, disposed_sync);
        }
        if (!prev_is_initial_blank) {
            navDispatchCurrentEntryChange(ctx, nav_obj, effective_nt_val, prev_entry);
            let is_cross_doc_iframe = false;
            if (!is_same_doc_sync && last_doc_sync.tag != JS_TAG_OBJECT && prev_entry.tag == JS_TAG_OBJECT) {
                let prev_url_cd = unsafe { JS_GetPropertyStr(ctx, prev_entry, "__nhe_url") };
                if (jsIsException(prev_url_cd)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                    prev_url_cd = jsUndefined();
                }
                if (prev_url_cd.tag == JS_TAG_STRING && !navIsSameOriginUrl(ctx, prev_url_cd, url_val)) {
                    is_cross_doc_iframe = true;
                }
                JS_FreeValue(ctx, prev_url_cd);
            }
            if (is_same_doc_sync || (last_doc_sync.tag != JS_TAG_OBJECT && !prev_is_initial_blank && !is_cross_doc_iframe)) {
                const pending_seq = navSetPendingNonIntercepted(ctx, nav_obj, pending_non_intr_ev);
                const glob_ns = JS_GetGlobalObject(ctx);
                defer JS_FreeValue(ctx, glob_ns);
                const qmt_ns = unsafe { JS_GetPropertyStr(ctx, glob_ns, "queueMicrotask") };
                if (!jsIsException(qmt_ns) && JS_IsFunction(ctx, qmt_ns)) {
                    let ns_data: [2]JSValue = [nav_obj, jsInt(pending_seq)];
                    const ns_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_success_microtask_cb, "navSuccessTask", 0, 0, 2, @ptrCast(&ns_data[0])) };
                    if (!jsIsException(ns_cb)) {
                        let qargs: [1]JSValue = [ns_cb];
                        const r = unsafe { JS_Call(ctx, qmt_ns, jsUndefined(), 1, @ptrCast(&qargs[0])) };
                        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r);
                        JS_FreeValue(ctx, ns_cb);
                    } else {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    }
                }
                if (jsIsException(qmt_ns)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, qmt_ns);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_capsurf_nav_abort_ongoing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const nav_obj = wmGetArg(argc, argv, 0);
    if (nav_obj.tag != JS_TAG_OBJECT || webidlCheckBrand(ctx, nav_obj, g_navigation_class_id) == null) {
        if (nav_obj.tag == JS_TAG_OBJECT) JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    navAbortOngoing(ctx, nav_obj);
    navAbortPendingNonIntercepted(ctx, nav_obj);
    return jsUndefined();
}

@c fn qjs_capsurf_nav_run_intercept(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsUndefined();
    const nav_obj = wmGetArg(argc, argv, 0);
    if (nav_obj.tag != JS_TAG_OBJECT || webidlCheckBrand(ctx, nav_obj, g_navigation_class_id) == null) {
        if (nav_obj.tag == JS_TAG_OBJECT) JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    const ev = wmGetArg(argc, argv, 1);
    const nt_val = wmGetArg(argc, argv, 2);
    const url_val = wmGetArg(argc, argv, 3);
    const state_val = if (argc >= 5) wmGetArg(argc, argv, 4) else jsNull();

    // Abort any previous ongoing intercepted navigation before starting the new one.
    navAbortOngoing(ctx, nav_obj);

    const entries = navEnsureEntries(ctx, nav_obj);
    if (jsIsException(entries)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, entries);

    let nt_len: usize = 0;
    const nt_ptr = wmToStringSlice(ctx, nt_val, &nt_len);
    if (nt_ptr == null) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    const nt_slice = unsafe { nt_ptr.?[0..nt_len] };
    defer JS_FreeCString(ctx, nt_ptr);

    const cur_idx = navGetCurrentIndex(ctx, nav_obj);
    const prev_entry = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(cur_idx)) };
    defer JS_FreeValue(ctx, prev_entry);

    let dest_key = jsNewString(ctx, "");
    let dest_id = jsNewString(ctx, "");
    defer {
        JS_FreeValue(ctx, dest_key);
        JS_FreeValue(ctx, dest_id);
    }
    let kb: [64]u8 = [0; 64];
    let ib: [64]u8 = [0; 64];
    if (std.mem.eql(u8, nt_slice, "push")) {
        JS_FreeValue(ctx, dest_key);
        JS_FreeValue(ctx, dest_id);
        dest_key = jsNewString(ctx, navNextUid("nav-key", kb[0..]));
        dest_id = jsNewString(ctx, navNextUid("nav-id", ib[0..]));
    } else {
        const pk = unsafe { JS_GetPropertyStr(ctx, prev_entry, "__nhe_key") };
        if (!jsIsException(pk) && !jsIsUndefined(pk)) {
            JS_FreeValue(ctx, dest_key);
            dest_key = pk;
        } else {
            if (jsIsException(pk)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, pk);
        }
        JS_FreeValue(ctx, dest_id);
        dest_id = jsNewString(ctx, navNextUid("nav-id", ib[0..]));
    }

    const pc_arr = unsafe { JS_GetPropertyStr(ctx, ev, "_precommitHandlers") };
    const pc_len = if (JS_IsArray(pc_arr)) navGetArrayLen(ctx, pc_arr) else 0;
    JS_FreeValue(ctx, pc_arr);
    if (pc_len > 0) {
        let rfc: [2]JSValue = [jsUndefined(), jsUndefined()];
        let rff: [2]JSValue = [jsUndefined(), jsUndefined()];
        const committed_p_pc = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rfc[0])) };
        const finished_p_pc = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rff[0])) };
        navStartPrecommit(
            ctx,
            nav_obj,
            ev,
            nt_val,
            prev_entry,
            entries,
            cur_idx,
            cur_idx,
            url_val,
            dest_key,
            dest_id,
            true,
            false,
            argc >= 5,
            state_val,
            false,
            committed_p_pc,
            finished_p_pc,
            rfc[0],
            rfc[1],
            rff[0],
            rff[1],
        );
        JS_FreeValue(ctx, rfc[0]);
        JS_FreeValue(ctx, rfc[1]);
        JS_FreeValue(ctx, rff[0]);
        JS_FreeValue(ctx, rff[1]);
        JS_FreeValue(ctx, committed_p_pc);
        JS_FreeValue(ctx, finished_p_pc);
        return jsUndefined();
    }

    let committed_entry = JS_DupValue(ctx, prev_entry);
    defer JS_FreeValue(ctx, committed_entry);
    const disposed_intr = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, disposed_intr);
    let disposed_intr_count: u32 = 0;
    if (std.mem.eql(u8, nt_slice, "push")) {
        const entries_len = navGetArrayLen(ctx, entries);
        const new_arr = JS_NewArray(ctx);
        let i: i32 = 0;
        while (i <= cur_idx) : (i += 1) {
            const existing_e = unsafe { JS_GetPropertyUint32(ctx, entries, @intCast(i)) };
            * = unsafe { JS_SetPropertyUint32(ctx, new_arr, @intCast(i), existing_e) };
        }
        let di: u32 = @intCast(cur_idx + 1);
        while (di < entries_len) : (di += 1) {
            const old_e = unsafe { JS_GetPropertyUint32(ctx, entries, di) };
            if (old_e.tag == JS_TAG_OBJECT) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, old_e, "__nhe_index", jsInt(-1), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                * = unsafe { JS_SetPropertyUint32(ctx, disposed_intr, disposed_intr_count, old_e) };
                disposed_intr_count += 1;
            } else {
                JS_FreeValue(ctx, old_e);
            }
        }
        const new_idx = cur_idx + 1;
        const new_entry = navCreateEntry(ctx, nav_obj, url_val, dest_key, dest_id, new_idx, true, state_val);
        if (!jsIsException(new_entry)) {
            JS_FreeValue(ctx, committed_entry);
            committed_entry = JS_DupValue(ctx, new_entry);
            unsafe {
                * = JS_SetPropertyUint32(ctx, new_arr, @intCast(new_idx), new_entry);
                * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_entries", new_arr, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_index", jsInt(new_idx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, new_arr);
        }
    } else {
        unsafe { * = JS_DefinePropertyValueStr(ctx, prev_entry, "__nhe_index", jsInt(-1), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        if (prev_entry.tag == JS_TAG_OBJECT) {
            * = unsafe { JS_SetPropertyUint32(ctx, disposed_intr, disposed_intr_count, JS_DupValue(ctx, prev_entry)) };
            disposed_intr_count += 1;
        }
        const new_entry = navCreateEntry(ctx, nav_obj, url_val, dest_key, dest_id, cur_idx, true, state_val);
        if (!jsIsException(new_entry)) {
            JS_FreeValue(ctx, committed_entry);
            committed_entry = JS_DupValue(ctx, new_entry);
            unsafe {
                * = JS_SetPropertyUint32(ctx, entries, @intCast(cur_idx), new_entry);
                * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_index", jsInt(cur_idx), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
        } else {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
    }

    const realm_g = navGetRealmGlobal(ctx, nav_obj);
    defer JS_FreeValue(ctx, realm_g);
    const committed_p = navMakeResolvedPromiseInRealm(ctx, realm_g, committed_entry);
    defer JS_FreeValue(ctx, committed_p);
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const finished_p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    defer JS_FreeValue(ctx, finished_p);
    const to_dest = unsafe { JS_GetPropertyStr(ctx, ev, "__ne_destination") };
    defer JS_FreeValue(ctx, to_dest);
    const trans_obj = navCreateTransition(ctx, nt_val, prev_entry, to_dest, committed_p, finished_p);
    if (!jsIsException(trans_obj)) {
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, nav_obj, "__nav_transition", trans_obj, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        }
    } else {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }

    const state_obj = JS_NewObject(ctx);
    const ev_fr = unsafe { JS_GetPropertyStr(ctx, ev, "_focusReset") };
    const ev_sc = unsafe { JS_GetPropertyStr(ctx, ev, "_scroll") };
    let start_focus_seq: i32 = 0;
    {
        const doc_s = unsafe { JS_GetPropertyStr(ctx, realm_g, "document") };
        if (doc_s.tag == JS_TAG_OBJECT) {
            const sv = unsafe { JS_GetPropertyStr(ctx, doc_s, "_focusChangeSeq") };
            if (!jsIsUndefined(sv) && !jsIsNull(sv)) * = unsafe { JS_ToInt32(ctx, &start_focus_seq, sv) };
            JS_FreeValue(ctx, sv);
        }
        JS_FreeValue(ctx, doc_s);
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, state_obj, "pending", jsInt(0));
        * = JS_SetPropertyStr(ctx, state_obj, "failed", jsBool(false));
        * = JS_SetPropertyStr(ctx, state_obj, "focusSeq", jsInt(start_focus_seq));
        if (ev_fr.tag == JS_TAG_STRING) {
            * = JS_SetPropertyStr(ctx, state_obj, "focusReset", ev_fr);
        } else {
            JS_FreeValue(ctx, ev_fr);
            * = JS_SetPropertyStr(ctx, state_obj, "focusReset", jsNewString(ctx, "after-transition"));
        }
        if (ev_sc.tag == JS_TAG_STRING) {
            * = JS_SetPropertyStr(ctx, state_obj, "scroll", ev_sc);
        } else {
            JS_FreeValue(ctx, ev_sc);
            * = JS_SetPropertyStr(ctx, state_obj, "scroll", jsNewString(ctx, "after-transition"));
        }
        * = JS_SetPropertyStr(ctx, state_obj, "ev", JS_DupValue(ctx, ev));
    }
    navSetOngoing(ctx, nav_obj, ev, state_obj, rf[1]);

    navSaveEntryScroll(ctx, realm_g, prev_entry);
    navUpdateLocationHash(ctx, realm_g, url_val);
    if (disposed_intr_count > 0) {
        navDispatchDisposeList(ctx, disposed_intr);
    }
    navDispatchCurrentEntryChange(ctx, nav_obj, nt_val, prev_entry);
    if (navStateIsFailed(ctx, state_obj)) {
        JS_FreeValue(ctx, state_obj);
        JS_FreeValue(ctx, rf[0]);
        JS_FreeValue(ctx, rf[1]);
        return jsUndefined();
    }

    const handlers = unsafe { JS_GetPropertyStr(ctx, ev, "_interceptHandlers") };
    defer JS_FreeValue(ctx, handlers);
    const h_len = navGetArrayLen(ctx, handlers);

    const p_ctor = unsafe { JS_GetPropertyStr(ctx, realm_g, "Promise") };
    const p_resolve_fn = if (JS_IsFunction(ctx, p_ctor)) unsafe { JS_GetPropertyStr(ctx, p_ctor, "resolve") } else jsUndefined();
    defer {
        JS_FreeValue(ctx, p_ctor);
        JS_FreeValue(ctx, p_resolve_fn);
    }
    let pending: i32 = 0;
    let sync_failed = false;
    let sync_err = jsUndefined();

    let hi: u32 = 0;
    while (hi < h_len) : (hi += 1) {
        const hfn = unsafe { JS_GetPropertyUint32(ctx, handlers, hi) };
        if (JS_IsFunction(ctx, hfn)) {
            let empty_args: [1]JSValue = [jsUndefined()];
            const hr = unsafe { JS_Call(ctx, hfn, jsUndefined(), 0, @ptrCast(&empty_args[0])) };
            if (jsIsException(hr)) {
                sync_failed = true;
                sync_err = JS_GetException(ctx);
                JS_FreeValue(ctx, hfn);
                break;
            }
            if (JS_IsFunction(ctx, p_resolve_fn)) {
                let r_args: [1]JSValue = [hr];
                const hp = unsafe { JS_Call(ctx, p_resolve_fn, p_ctor, 1, @ptrCast(&r_args[0])) };
                JS_FreeValue(ctx, hr);
                if (jsIsException(hp)) {
                    sync_failed = true;
                    sync_err = JS_GetException(ctx);
                    JS_FreeValue(ctx, hfn);
                    break;
                }
                const hp_then = unsafe { JS_GetPropertyStr(ctx, hp, "then") };
                if (JS_IsFunction(ctx, hp_then)) {
                    pending += 1;
                    unsafe { * = JS_SetPropertyStr(ctx, state_obj, "pending", jsInt(pending)); }
                    let ok_data: [4]JSValue = [nav_obj, rf[0], state_obj, committed_entry];
                    let err_data: [4]JSValue = [nav_obj, rf[1], state_obj, ev];
                    const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_intercept_on_ok, "onFulfilled", 1, 0, 4, @ptrCast(&ok_data[0])) };
                    const on_err = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_intercept_on_err, "onRejected", 1, 0, 4, @ptrCast(&err_data[0])) };
                    let targs: [2]JSValue = [on_ok, on_err];
                    const tr = unsafe { JS_Call(ctx, hp_then, hp, 2, @ptrCast(&targs[0])) };
                    if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx));
                    JS_FreeValue(ctx, tr);
                    JS_FreeValue(ctx, on_ok);
                    JS_FreeValue(ctx, on_err);
                }
                JS_FreeValue(ctx, hp_then);
                JS_FreeValue(ctx, hp);
            } else {
                JS_FreeValue(ctx, hr);
            }
        }
        JS_FreeValue(ctx, hfn);
    }

    if (sync_failed) {
        if (!navStateIsFailed(ctx, state_obj)) {
            unsafe { * = JS_SetPropertyStr(ctx, state_obj, "failed", jsBool(true)); }
            navClearOngoing(ctx, nav_obj);
            navAbortEventSignal(ctx, ev, sync_err);
            navMaybeResetFocus(ctx, nav_obj, state_obj);
            navDispatchErrorEvent(ctx, nav_obj, sync_err);
            navRejectTransitionFinished(ctx, nav_obj, sync_err);
            navClearTransition(ctx, nav_obj);
            let a: [1]JSValue = [sync_err];
            const r = unsafe { JS_Call(ctx, rf[1], jsUndefined(), 1, @ptrCast(&a[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, sync_err);
    } else if (pending == 0) {
        if (!navStateIsFailed(ctx, state_obj)) {
            if (JS_IsFunction(ctx, p_resolve_fn)) {
                let r_args: [1]JSValue = [jsUndefined()];
                const hp = unsafe { JS_Call(ctx, p_resolve_fn, p_ctor, 1, @ptrCast(&r_args[0])) };
                if (!jsIsException(hp)) {
                    const hp_then = unsafe { JS_GetPropertyStr(ctx, hp, "then") };
                    if (JS_IsFunction(ctx, hp_then)) {
                        pending = 1;
                        unsafe { * = JS_SetPropertyStr(ctx, state_obj, "pending", jsInt(1)); }
                        let ok_data: [4]JSValue = [nav_obj, rf[0], state_obj, committed_entry];
                        const on_ok = unsafe { JS_NewCFunctionData2(ctx, qjs_nav_intercept_on_ok, "onFulfilled", 1, 0, 4, @ptrCast(&ok_data[0])) };
                        let targs: [1]JSValue = [on_ok];
                        const tr = unsafe { JS_Call(ctx, hp_then, hp, 1, @ptrCast(&targs[0])) };
                        if (jsIsException(tr)) JS_FreeValue(ctx, JS_GetException(ctx));
                        JS_FreeValue(ctx, tr);
                        JS_FreeValue(ctx, on_ok);
                    }
                    JS_FreeValue(ctx, hp_then);
                    JS_FreeValue(ctx, hp);
                } else {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
            }
            if (pending == 0) {
                navClearOngoing(ctx, nav_obj);
                navMaybeScroll(ctx, nav_obj, state_obj);
                navMaybeResetFocus(ctx, nav_obj, state_obj);
                navDispatchSimpleEvent(ctx, nav_obj, "navigatesuccess");
                navResolveTransitionFinished(ctx, nav_obj);
                navClearTransition(ctx, nav_obj);
                let a: [1]JSValue = [committed_entry];
                const r = unsafe { JS_Call(ctx, rf[0], jsUndefined(), 1, @ptrCast(&a[0])) };
                if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
                JS_FreeValue(ctx, r);
            }
        }
    }

    JS_FreeValue(ctx, state_obj);
    JS_FreeValue(ctx, rf[0]);
    JS_FreeValue(ctx, rf[1]);
    return jsUndefined();
}

@c fn qjs_navigation_get_null(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigation_class_id) == null) return jsException();
    return jsNull();
}

@c fn qjs_navigation_get_transition(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navObjGetSlot(ctx, this_val, g_navigation_class_id, "__nav_transition", jsNull());
}

@c fn qjs_navigation_get_false(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigation_class_id) == null) return jsException();
    return jsBool(false);
}

@c fn qjs_navigation_get_onnavigate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navGetHandler(ctx, this_val, "__nav_onnavigate");
}

@c fn qjs_navigation_set_onnavigate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return navSetHandler(ctx, this_val, argc, argv, "__nav_onnavigate", "navigate");
}

@c fn qjs_navigation_get_onnavigatesuccess(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navGetHandler(ctx, this_val, "__nav_onnavigatesuccess");
}

@c fn qjs_navigation_set_onnavigatesuccess(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return navSetHandler(ctx, this_val, argc, argv, "__nav_onnavigatesuccess", "navigatesuccess");
}

@c fn qjs_navigation_get_onnavigateerror(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navGetHandler(ctx, this_val, "__nav_onnavigateerror");
}

@c fn qjs_navigation_set_onnavigateerror(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return navSetHandler(ctx, this_val, argc, argv, "__nav_onnavigateerror", "navigateerror");
}

@c fn qjs_navigation_get_oncurrententrychange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navGetHandler(ctx, this_val, "__nav_oncurrententrychange");
}

@c fn qjs_navigation_set_oncurrententrychange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return navSetHandler(ctx, this_val, argc, argv, "__nav_oncurrententrychange", "currententrychange");
}

@c fn qjs_navigation_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

// ============================================================================
// 6b. NavigationHistoryEntry, NavigationTransition, NavigationActivation
// ============================================================================

@c fn qjs_nav_history_entry_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn navObjGetSlot(ctx: *JSContext, this_val: JSValue, class_id: u32, key: [*:0]const u8, fallback: JSValue): JSValue {
    if (webidlCheckBrand(ctx, this_val, class_id) == null) {
        JS_FreeValue(ctx, fallback);
        return jsException();
    }
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, key) };
    if (jsIsUndefined(v) || jsIsException(v)) {
        if (jsIsException(v)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, v);
        return fallback;
    }
    JS_FreeValue(ctx, fallback);
    return v;
}

fn nheIsDetached(ctx: *JSContext, entry: JSValue): bool {
    const owner = unsafe { JS_GetPropertyStr(ctx, entry, "__nhe_owner") };
    if (jsIsException(owner)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return false;
    }
    defer JS_FreeValue(ctx, owner);
    return navIsDetached(ctx, owner);
}

@c fn qjs_nhe_get_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_nav_history_entry_class_id) == null) return jsException();
    if (nheIsDetached(ctx, this_val)) return jsNewString(ctx, "");
    const sd = unsafe { JS_GetPropertyStr(ctx, this_val, "__nhe_sameDocument") };
    let is_same_doc = false;
    if (jsIsException(sd)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        is_same_doc = jsToBool(ctx, sd);
        JS_FreeValue(ctx, sd);
    }
    if (!is_same_doc) {
        const cens = unsafe { JS_GetPropertyStr(ctx, this_val, "__nhe_urlCensored") };
        let is_censored = false;
        if (jsIsException(cens)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            is_censored = jsToBool(ctx, cens);
            JS_FreeValue(ctx, cens);
        }
        if (is_censored) return jsNull();
    }
    return navObjGetSlot(ctx, this_val, g_nav_history_entry_class_id, "__nhe_url", jsNull());
}

@c fn qjs_nhe_get_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_nav_history_entry_class_id) == null) return jsException();
    if (nheIsDetached(ctx, this_val)) return jsNewString(ctx, "");
    return navObjGetSlot(ctx, this_val, g_nav_history_entry_class_id, "__nhe_key", jsNewString(ctx, ""));
}

@c fn qjs_nhe_get_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_nav_history_entry_class_id) == null) return jsException();
    if (nheIsDetached(ctx, this_val)) return jsNewString(ctx, "");
    return navObjGetSlot(ctx, this_val, g_nav_history_entry_class_id, "__nhe_id", jsNewString(ctx, ""));
}

@c fn qjs_nhe_get_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_nav_history_entry_class_id) == null) return jsException();
    if (nheIsDetached(ctx, this_val)) return jsInt(-1);
    return navObjGetSlot(ctx, this_val, g_nav_history_entry_class_id, "__nhe_index", jsInt(-1));
}

@c fn qjs_nhe_get_same_document(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_nav_history_entry_class_id) == null) return jsException();
    if (nheIsDetached(ctx, this_val)) return jsBool(false);
    return navObjGetSlot(ctx, this_val, g_nav_history_entry_class_id, "__nhe_sameDocument", jsBool(false));
}

@c fn qjs_nhe_get_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_nav_history_entry_class_id) == null) return jsException();
    const raw = unsafe { JS_GetPropertyStr(ctx, this_val, "__nhe_state") };
    if (jsIsException(raw)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    if (jsIsUndefined(raw) || jsIsNull(raw)) {
        return raw;
    }
    defer JS_FreeValue(ctx, raw);
    return navCloneState(ctx, raw);
}

@c fn qjs_nhe_get_ondispose(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_nav_history_entry_class_id) == null) return jsException();
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "__nhe_ondispose") };
    if (jsIsUndefined(v) || jsIsException(v)) {
        if (jsIsException(v)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

@c fn qjs_nhe_set_ondispose(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_nav_history_entry_class_id) == null) return jsException();
    const prev = unsafe { JS_GetPropertyStr(ctx, this_val, "__nhe_ondispose") };
    if (JS_IsFunction(ctx, prev)) {
        const rem = unsafe { JS_GetPropertyStr(ctx, this_val, "removeEventListener") };
        if (JS_IsFunction(ctx, rem)) {
            let rargs: [2]JSValue = [jsNewString(ctx, "dispose"), prev];
            const r = unsafe { JS_Call(ctx, rem, this_val, 2, @ptrCast(&rargs[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, rargs[0]);
        }
        JS_FreeValue(ctx, rem);
    }
    JS_FreeValue(ctx, prev);
    const val = wmGetArg(argc, argv, 0);
    if (JS_IsFunction(ctx, val)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, "__nhe_ondispose", JS_DupValue(ctx, val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
        const add = unsafe { JS_GetPropertyStr(ctx, this_val, "addEventListener") };
        if (JS_IsFunction(ctx, add)) {
            let aargs: [2]JSValue = [jsNewString(ctx, "dispose"), val];
            const r = unsafe { JS_Call(ctx, add, this_val, 2, @ptrCast(&aargs[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, aargs[0]);
        }
        JS_FreeValue(ctx, add);
    } else {
        unsafe { * = JS_DefinePropertyValueStr(ctx, this_val, "__nhe_ondispose", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
    return jsUndefined();
}

@c fn qjs_nav_transition_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_nav_transition_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navObjGetSlot(ctx, this_val, g_nav_transition_class_id, "__nt_navigationType", jsNewString(ctx, "push"));
}

@c fn qjs_nav_transition_get_from(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navObjGetSlot(ctx, this_val, g_nav_transition_class_id, "__nt_from", jsNull());
}

@c fn qjs_nav_transition_get_to(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navObjGetSlot(ctx, this_val, g_nav_transition_class_id, "__nt_to", jsNull());
}

fn navTransitionGetPromiseSlot(ctx: *JSContext, this_val: JSValue, key: [*:0]const u8): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_nav_transition_class_id) == null) {
        const exc = JS_GetException(ctx);
        let rrf: [2]JSValue = [jsUndefined(), jsUndefined()];
        const rp = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rrf[0])) };
        if (!jsIsException(rp)) {
            let ra: [1]JSValue = [exc];
            const rr = unsafe { JS_Call(ctx, rrf[1], jsUndefined(), 1, @ptrCast(&ra[0])) };
            JS_FreeValue(ctx, rr);
        }
        JS_FreeValue(ctx, exc);
        JS_FreeValue(ctx, rrf[0]);
        JS_FreeValue(ctx, rrf[1]);
        return rp;
    }
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, key) };
    if (!jsIsUndefined(v) && !jsIsNull(v) && !jsIsException(v)) return v;
    if (jsIsException(v)) JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, v);
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (!jsIsException(p)) {
        let a: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, rf[0], jsUndefined(), 1, @ptrCast(&a[0])) };
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, rf[0]);
    JS_FreeValue(ctx, rf[1]);
    return p;
}

@c fn qjs_nav_transition_get_committed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navTransitionGetPromiseSlot(ctx, this_val, "__nt_committed");
}

@c fn qjs_nav_transition_get_finished(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navTransitionGetPromiseSlot(ctx, this_val, "__nt_finished");
}

@c fn qjs_nav_transition_get_promise(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navTransitionGetPromiseSlot(ctx, this_val, "__nt_finished");
}

@c fn qjs_nav_activation_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_nav_activation_get_from(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navObjGetSlot(ctx, this_val, g_nav_activation_class_id, "__na_from", jsNull());
}

@c fn qjs_nav_activation_get_entry(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navObjGetSlot(ctx, this_val, g_nav_activation_class_id, "__na_entry", jsNull());
}

@c fn qjs_nav_activation_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navObjGetSlot(ctx, this_val, g_nav_activation_class_id, "__na_navigationType", jsNewString(ctx, "push"));
}

// ============================================================================
// 6c. NavigationDestination, NavigationPrecommitController, NavigationCurrentEntryChangeEvent
// ============================================================================

@c fn qjs_nav_dest_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_nav_dest_get_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navObjGetSlot(ctx, this_val, g_nav_dest_class_id, "__nd_url", jsNewString(ctx, ""));
}

@c fn qjs_nav_dest_get_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_nav_dest_class_id) == null) return jsException();
    if (navDestOwnerDetached(ctx, this_val)) return jsNewString(ctx, "");
    return navObjGetSlot(ctx, this_val, g_nav_dest_class_id, "__nd_key", jsNewString(ctx, ""));
}

@c fn qjs_nav_dest_get_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_nav_dest_class_id) == null) return jsException();
    if (navDestOwnerDetached(ctx, this_val)) return jsNewString(ctx, "");
    return navObjGetSlot(ctx, this_val, g_nav_dest_class_id, "__nd_id", jsNewString(ctx, ""));
}

@c fn qjs_nav_dest_get_index(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_nav_dest_class_id) == null) return jsException();
    if (navDestOwnerDetached(ctx, this_val)) return jsInt(-1);
    const entry_ref = unsafe { JS_GetPropertyStr(ctx, this_val, "__nd_entry") };
    if (!jsIsException(entry_ref)) {
        if (entry_ref.tag == JS_TAG_OBJECT) {
            defer JS_FreeValue(ctx, entry_ref);
            return navObjGetSlot(ctx, entry_ref, g_nav_history_entry_class_id, "__nhe_index", jsInt(-1));
        }
        JS_FreeValue(ctx, entry_ref);
    } else {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    return navObjGetSlot(ctx, this_val, g_nav_dest_class_id, "__nd_index", jsInt(-1));
}

@c fn qjs_nav_dest_get_same_document(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    return navObjGetSlot(ctx, this_val, g_nav_dest_class_id, "__nd_sameDocument", jsBool(false));
}

@c fn qjs_nav_dest_brand_get_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_nav_dest_class_id) == null) return jsException();
    const raw = unsafe { JS_GetPropertyStr(ctx, this_val, "__nd_state") };
    if (jsIsException(raw)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    if (jsIsUndefined(raw) || jsIsNull(raw)) {
        return raw;
    }
    defer JS_FreeValue(ctx, raw);
    return navCloneState(ctx, raw);
}

@c fn qjs_nav_precommit_ctrl_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn navPrecommitIsClosed(ctx: *JSContext, ctrl: JSValue): bool {
    const cv = unsafe { JS_GetPropertyStr(ctx, ctrl, "_npc_committed") };
    const committed = jsToBool(ctx, cv);
    JS_FreeValue(ctx, cv);
    if (committed) return true;
    const fv = unsafe { JS_GetPropertyStr(ctx, ctrl, "_npc_finished") };
    const finished = jsToBool(ctx, fv);
    JS_FreeValue(ctx, fv);
    if (finished) return true;
    const dv = unsafe { JS_GetPropertyStr(ctx, ctrl, "_npc_detached") };
    const detached = jsToBool(ctx, dv);
    JS_FreeValue(ctx, dv);
    return detached;
}

@c fn qjs_nav_precommit_ctrl_redirect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_nav_precommit_ctrl_class_id) == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'redirect' on 'NavigationPrecommitController': 1 argument required, but only 0 present.");
    if (navPrecommitIsClosed(ctx, this_val)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'redirect' on 'NavigationPrecommitController': Cannot call redirect() after the navigation has committed or finished.", "InvalidStateError");
    }
    const pstate = unsafe { JS_GetPropertyStr(ctx, this_val, "_pstate") };
    if (jsIsException(pstate)) return pstate;
    defer JS_FreeValue(ctx, pstate);
    return navPrecommitRedirectImpl(ctx, this_val, pstate, argc, argv);
}

@c fn qjs_nav_precommit_ctrl_add_handler(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_nav_precommit_ctrl_class_id) == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'addHandler' on 'NavigationPrecommitController': 1 argument required, but only 0 present.");
    const handler = wmGetArg(argc, argv, 0);
    if (!JS_IsFunction(ctx, handler)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'addHandler' on 'NavigationPrecommitController': The callback provided as parameter 1 is not a function.");
    }
    if (navPrecommitIsClosed(ctx, this_val)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'addHandler' on 'NavigationPrecommitController': Cannot call addHandler() after the navigation has committed or finished.", "InvalidStateError");
    }
    const pstate = unsafe { JS_GetPropertyStr(ctx, this_val, "_pstate") };
    if (jsIsException(pstate)) return pstate;
    defer JS_FreeValue(ctx, pstate);
    if (pstate.tag != JS_TAG_OBJECT || navStateIsFailed(ctx, pstate)) {
        return webidlThrowDOMException(ctx, "Failed to execute 'addHandler' on 'NavigationPrecommitController': Cannot call addHandler() after the navigation has failed.", "InvalidStateError");
    }
    const ev = unsafe { JS_GetPropertyStr(ctx, pstate, "ev") };
    if (jsIsException(ev)) return ev;
    defer JS_FreeValue(ctx, ev);
    if (ev.tag == JS_TAG_OBJECT) {
        const handlers = unsafe { JS_GetPropertyStr(ctx, ev, "_interceptHandlers") };
        if (jsIsException(handlers)) return handlers;
        defer JS_FreeValue(ctx, handlers);
        const h_len = navGetArrayLen(ctx, handlers);
        unsafe { * = JS_SetPropertyUint32(ctx, handlers, h_len, JS_DupValue(ctx, handler)); }
    }
    return jsUndefined();
}

@c fn qjs_nav_ce_change_event_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 2) return webidlThrowTypeError(ctx, "Failed to construct 'NavigationCurrentEntryChangeEvent': 2 arguments required.");
    const type_val = wmGetArg(argc, argv, 0);
    const init_val = wmGetArg(argc, argv, 1);
    if (init_val.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to construct 'NavigationCurrentEntryChangeEvent': The provided value is not of type 'NavigationCurrentEntryChangeEventInit'.");
    }
    const from_val = unsafe { JS_GetPropertyStr(ctx, init_val, "from") };
    if (webidlCheckBrand(ctx, from_val, g_nav_history_entry_class_id) == null) {
        JS_FreeValue(ctx, from_val);
        return jsException();
    }
    const nt_val = unsafe { JS_GetPropertyStr(ctx, init_val, "navigationType") };
    let nav_type = jsNull();
    if (!jsIsUndefined(nt_val) && !jsIsNull(nt_val)) {
        nav_type = nt_val;
    } else {
        JS_FreeValue(ctx, nt_val);
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);

    const obj = JS_NewObjectClass(ctx, g_nav_current_entry_change_event_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, from_val);
        JS_FreeValue(ctx, nav_type);
        return obj;
    }
    if (JS_IsFunction(ctx, ev_ctor)) {
        let ev_args: [2]JSValue = [type_val, init_val];
        const r = JS_Call(ctx, ev_ctor, obj, 2, unsafe { @ptrCast(&ev_args[0]) });
        JS_FreeValue(ctx, r);
    }
    unsafe {
        JS_SetOpaque(obj, @ptrFromInt(1));
        * = JS_DefinePropertyValueStr(ctx, obj, "__nav_ce_navigationType", nav_type, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__nav_ce_from", from_val, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    return obj;
}

@c fn qjs_nav_ce_change_event_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_nav_current_entry_change_event_class_id) == null) return jsException();
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "__nav_ce_navigationType") };
    if (jsIsUndefined(v) || jsIsException(v)) {
        if (jsIsException(v)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

@c fn qjs_nav_ce_change_event_get_from(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_nav_current_entry_change_event_class_id) == null) return jsException();
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "__nav_ce_from") };
    if (jsIsUndefined(v) || jsIsException(v)) {
        if (jsIsException(v)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

// ============================================================================
// 6d. PageSwapEvent & PageRevealEvent (HTML Living Standard)
// ============================================================================

@c fn qjs_page_swap_event_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to construct 'PageSwapEvent': 1 argument required, but only 0 present.");
    const type_val = wmGetArg(argc, argv, 0);
    const init_val = wmGetArg(argc, argv, 1);
    if (!jsIsUndefined(init_val) && !jsIsNull(init_val) && init_val.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to construct 'PageSwapEvent': The provided value is not of type 'PageSwapEventInit'.");
    }

    let act_val = jsNull();
    let vt_val = jsNull();
    if (init_val.tag == JS_TAG_OBJECT) {
        const av = unsafe { JS_GetPropertyStr(ctx, init_val, "activation") };
        if (jsIsException(av)) {
            JS_FreeValue(ctx, av);
            return jsException();
        }
        if (!jsIsUndefined(av) && !jsIsNull(av)) {
            if (g_nav_activation_class_id != 0 && webidlCheckBrand(ctx, av, g_nav_activation_class_id) == null) {
                JS_FreeValue(ctx, av);
                return jsException();
            }
            act_val = av;
        } else {
            JS_FreeValue(ctx, av);
        }

        const vv = unsafe { JS_GetPropertyStr(ctx, init_val, "viewTransition") };
        if (jsIsException(vv)) {
            JS_FreeValue(ctx, vv);
            JS_FreeValue(ctx, act_val);
            return jsException();
        }
        if (!jsIsUndefined(vv) && !jsIsNull(vv)) {
            vt_val = vv;
        } else {
            JS_FreeValue(ctx, vv);
        }
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);

    const obj = JS_NewObjectClass(ctx, g_page_swap_event_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, act_val);
        JS_FreeValue(ctx, vt_val);
        return obj;
    }
    if (JS_IsFunction(ctx, ev_ctor)) {
        let ev_args: [2]JSValue = [type_val, init_val];
        const r = JS_Call(ctx, ev_ctor, obj, 2, unsafe { @ptrCast(&ev_args[0]) });
        JS_FreeValue(ctx, r);
    }
    unsafe {
        JS_SetOpaque(obj, @ptrFromInt(1));
        * = JS_DefinePropertyValueStr(ctx, obj, "__pse_activation", act_val, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, obj, "__pse_viewTransition", vt_val, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    return obj;
}

@c fn qjs_page_swap_event_get_activation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_page_swap_event_class_id) == null) return jsException();
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "__pse_activation") };
    if (jsIsUndefined(v) || jsIsException(v)) {
        if (jsIsException(v)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

@c fn qjs_page_swap_event_get_view_transition(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_page_swap_event_class_id) == null) return jsException();
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "__pse_viewTransition") };
    if (jsIsUndefined(v) || jsIsException(v)) {
        if (jsIsException(v)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

@c fn qjs_page_reveal_event_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to construct 'PageRevealEvent': 1 argument required, but only 0 present.");
    const type_val = wmGetArg(argc, argv, 0);
    const init_val = wmGetArg(argc, argv, 1);
    if (!jsIsUndefined(init_val) && !jsIsNull(init_val) && init_val.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to construct 'PageRevealEvent': The provided value is not of type 'PageRevealEventInit'.");
    }

    let vt_val = jsNull();
    if (init_val.tag == JS_TAG_OBJECT) {
        const vv = unsafe { JS_GetPropertyStr(ctx, init_val, "viewTransition") };
        if (jsIsException(vv)) {
            JS_FreeValue(ctx, vv);
            return jsException();
        }
        if (!jsIsUndefined(vv) && !jsIsNull(vv)) {
            vt_val = vv;
        } else {
            JS_FreeValue(ctx, vv);
        }
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);

    const obj = JS_NewObjectClass(ctx, g_page_reveal_event_class_id);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, vt_val);
        return obj;
    }
    if (JS_IsFunction(ctx, ev_ctor)) {
        let ev_args: [2]JSValue = [type_val, init_val];
        const r = JS_Call(ctx, ev_ctor, obj, 2, unsafe { @ptrCast(&ev_args[0]) });
        JS_FreeValue(ctx, r);
    }
    unsafe {
        JS_SetOpaque(obj, @ptrFromInt(1));
        * = JS_DefinePropertyValueStr(ctx, obj, "__pre_viewTransition", vt_val, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    return obj;
}

@c fn qjs_page_reveal_event_get_view_transition(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_page_reveal_event_class_id) == null) return jsException();
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "__pre_viewTransition") };
    if (jsIsUndefined(v) || jsIsException(v)) {
        if (jsIsException(v)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, v);
        return jsNull();
    }
    return v;
}

// ============================================================================
// 7. CookieChangeEvent
// ============================================================================

@c fn qjs_cookie_change_event_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const type_val = wmGetArg(argc, argv, 0);
    const init_val = wmGetArg(argc, argv, 1);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);

    const obj = JS_NewObjectClass(ctx, g_cookie_change_event_class_id);
    if (jsIsException(obj)) return obj;
    if (JS_IsFunction(ctx, ev_ctor)) {
        let ev_args: [2]JSValue = [type_val, init_val];
        const r = JS_Call(ctx, ev_ctor, obj, 2, unsafe { @ptrCast(&ev_args[0]) });
        JS_FreeValue(ctx, r);
    }

    let changed = JS_NewArray(ctx);
    let deleted = JS_NewArray(ctx);
    if (init_val.tag == JS_TAG_OBJECT) {
        const ch = unsafe { JS_GetPropertyStr(ctx, init_val, "changed") };
        if (JS_IsArray(ch)) {
            const slice_fn = unsafe { JS_GetPropertyStr(ctx, ch, "slice") };
            if (JS_IsFunction(ctx, slice_fn)) {
                let dummy: [1]JSValue = [jsUndefined()];
                const cp = JS_Call(ctx, slice_fn, ch, 0, unsafe { @ptrCast(&dummy[0]) });
                if (!jsIsException(cp)) {
                    JS_FreeValue(ctx, changed);
                    changed = cp;
                } else JS_FreeValue(ctx, cp);
            }
            JS_FreeValue(ctx, slice_fn);
        }
        JS_FreeValue(ctx, ch);

        const dl = unsafe { JS_GetPropertyStr(ctx, init_val, "deleted") };
        if (JS_IsArray(dl)) {
            const slice_fn = unsafe { JS_GetPropertyStr(ctx, dl, "slice") };
            if (JS_IsFunction(ctx, slice_fn)) {
                let dummy: [1]JSValue = [jsUndefined()];
                const cp = JS_Call(ctx, slice_fn, dl, 0, unsafe { @ptrCast(&dummy[0]) });
                if (!jsIsException(cp)) {
                    JS_FreeValue(ctx, deleted);
                    deleted = cp;
                } else JS_FreeValue(ctx, cp);
            }
            JS_FreeValue(ctx, slice_fn);
        }
        JS_FreeValue(ctx, dl);
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "changed", changed);
        * = JS_SetPropertyStr(ctx, obj, "deleted", deleted);
    }
    return obj;
}

// ============================================================================
// Registration
// ============================================================================

fn navCopyGlobalCtorToRealm(ctx: *JSContext, top_g: JSValue, realm_val: JSValue, name: [*:0]const u8) {
    const existing = unsafe { JS_GetPropertyStr(ctx, realm_val, name) };
    if (jsIsException(existing)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    if (!jsIsUndefined(existing)) {
        JS_FreeValue(ctx, existing);
        return;
    }
    JS_FreeValue(ctx, existing);
    const ctor = unsafe { JS_GetPropertyStr(ctx, top_g, name) };
    if (!jsIsException(ctor) && !jsIsUndefined(ctor)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, realm_val, name, ctor, JS_PROP_C_W_E); }
    } else {
        if (jsIsException(ctor)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, ctor);
    }
}

@c fn qjs_capsurf_create_navigation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (g_navigation_class_id == 0) return jsNull();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const nav_inst = JS_NewObjectClass(ctx, g_navigation_class_id);
    if (jsIsException(nav_inst)) return nav_inst;
    unsafe { JS_SetOpaque(nav_inst, @ptrFromInt(1)); }
    wmCallEventTargetInit(ctx, g, nav_inst);
    if (argc >= 1) {
        const realm_val = unsafe { argv[0] };
        if (realm_val.tag == JS_TAG_OBJECT && !jsIsNull(realm_val)) {
            unsafe { * = JS_SetPropertyStr(ctx, nav_inst, "__nav_realm", JS_DupValue(ctx, realm_val)); }
            navCopyGlobalCtorToRealm(ctx, g, realm_val, "Navigation");
            navCopyGlobalCtorToRealm(ctx, g, realm_val, "NavigationTransition");
            navCopyGlobalCtorToRealm(ctx, g, realm_val, "NavigationHistoryEntry");
            navCopyGlobalCtorToRealm(ctx, g, realm_val, "NavigationDestination");
            navCopyGlobalCtorToRealm(ctx, g, realm_val, "NavigationActivation");
            navCopyGlobalCtorToRealm(ctx, g, realm_val, "NavigationPrecommitController");
            navCopyGlobalCtorToRealm(ctx, g, realm_val, "NavigateEvent");
            navCopyGlobalCtorToRealm(ctx, g, realm_val, "NavigationCurrentEntryChangeEvent");
            navCopyGlobalCtorToRealm(ctx, g, realm_val, "PageSwapEvent");
            navCopyGlobalCtorToRealm(ctx, g, realm_val, "PageRevealEvent");
        }
    }
    return nav_inst;
}

@c fn qjs_nav_traverse_joint_delta(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    let delta: i32 = 0;
    * = unsafe { JS_ToInt32(ctx, &delta, argv[0]) };
    if (delta == 0) return jsBool(false);

    const top_g_jh = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, top_g_jh);

    const jh = unsafe { JS_GetPropertyStr(ctx, top_g_jh, "__capsurf_joint_history") };
    if (jsIsException(jh)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsBool(false);
    }
    defer JS_FreeValue(ctx, jh);
    if (jh.tag != JS_TAG_OBJECT || jsIsNull(jh)) return jsBool(false);

    const jh_len: i32 = @intCast(navGetArrayLen(ctx, jh));
    if (jh_len <= 1) return jsBool(false);
    const cur_j = navGetJointHistoryIdx(ctx, top_g_jh);
    const target_j = cur_j + delta;
    if (target_j < 0 || target_j >= jh_len) return jsBool(false);

    const going_back = target_j < cur_j;
    const aff_navs = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, aff_navs);
    let aff_idxs: [32]i32 = [0; 32];
    let aff_crossed_co: [32]bool = [false; 32];
    let aff_deltas: [32]i32 = [0; 32];
    let aff_cnt: u32 = 0;
    let top_aff_pos: i32 = -1;

    let sj: i32 = if (going_back) cur_j else (cur_j + 1);
    while (if (going_back) sj > target_j else sj <= target_j) : (sj += if (going_back) @as(i32, -1) else @as(i32, 1)) {
        const st = unsafe { JS_GetPropertyUint32(ctx, jh, @intCast(sj)) };
        if (st.tag == JS_TAG_OBJECT && !jsIsNull(st)) {
            const sn = unsafe { JS_GetPropertyStr(ctx, st, "nav") };
            if (sn.tag == JS_TAG_OBJECT && !jsIsNull(sn)) {
                let new_idx: i32 = 0;
                const ov = if (going_back) unsafe { JS_GetPropertyStr(ctx, st, "prevNavIdx") } else unsafe { JS_GetPropertyStr(ctx, st, "navIdx") };
                if (!jsIsException(ov) && !jsIsUndefined(ov)) * = unsafe { JS_ToInt32(ctx, &new_idx, ov) };
                if (jsIsException(ov)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, ov);
                const co_v = unsafe { JS_GetPropertyStr(ctx, st, "crossOriginReset") };
                const step_co = !jsIsException(co_v) && jsToBool(ctx, co_v);
                if (jsIsException(co_v)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, co_v);
                const step_delta: i32 = if (going_back) -1 else 1;

                let found_pos: i32 = -1;
                let ai: u32 = 0;
                while (ai < aff_cnt) : (ai += 1) {
                    const an = unsafe { JS_GetPropertyUint32(ctx, aff_navs, ai) };
                    const eq = navObjEq(an, sn);
                    JS_FreeValue(ctx, an);
                    if (eq) {
                        found_pos = @intCast(ai);
                        break;
                    }
                }
                if (found_pos >= 0) {
                    const fp = @as(usize, @intCast(found_pos));
                    aff_idxs[fp] = new_idx;
                    aff_deltas[fp] += step_delta;
                    if (step_co) aff_crossed_co[fp] = true;
                } else if (aff_cnt < 32) {
                    const other_realm = navGetRealmGlobal(ctx, sn);
                    if (!navIsIframeRealm(ctx, other_realm)) top_aff_pos = @intCast(aff_cnt);
                    JS_FreeValue(ctx, other_realm);
                    * = unsafe { JS_SetPropertyUint32(ctx, aff_navs, aff_cnt, JS_DupValue(ctx, sn)) };
                    aff_idxs[aff_cnt] = new_idx;
                    aff_deltas[aff_cnt] = step_delta;
                    aff_crossed_co[aff_cnt] = step_co;
                    aff_cnt += 1;
                }
            }
            JS_FreeValue(ctx, sn);
        }
        JS_FreeValue(ctx, st);
    }

    unsafe {
        * = JS_DefinePropertyValueStr(ctx, top_g_jh, "__capsurf_joint_history_idx", jsInt(target_j), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }
    if (top_aff_pos >= 0) {
        const top_nav = unsafe { JS_GetPropertyUint32(ctx, aff_navs, @intCast(top_aff_pos)) };
        * = navRunJointOtherTraverse(ctx, top_nav, aff_idxs[@as(usize, @intCast(top_aff_pos))]);
        JS_FreeValue(ctx, top_nav);
    }
    let ai2: u32 = 0;
    while (ai2 < aff_cnt) : (ai2 += 1) {
        if (top_aff_pos >= 0 && @as(i32, @intCast(ai2)) == top_aff_pos) continue;
        const o_nav = unsafe { JS_GetPropertyUint32(ctx, aff_navs, ai2) };
        if (aff_crossed_co[ai2]) {
            unsafe {
                * = JS_DefinePropertyValueStr(ctx, o_nav, "__nav_traverse_non_contiguous", jsBool(true), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
            }
            const o_realm = navGetRealmGlobal(ctx, o_nav);
            if (o_realm.tag == JS_TAG_OBJECT && !jsIsNull(o_realm)) {
                const o_hist = unsafe { JS_GetPropertyStr(ctx, o_realm, "history") };
                if (!jsIsException(o_hist) && o_hist.tag == JS_TAG_OBJECT && !jsIsNull(o_hist)) {
                    const o_go = unsafe { JS_GetPropertyStr(ctx, o_hist, "go") };
                    if (!jsIsException(o_go) && JS_IsFunction(ctx, o_go)) {
                        let go_args: [1]JSValue = [jsInt(aff_deltas[ai2])];
                        const go_r = unsafe { JS_Call(ctx, o_go, o_hist, 1, @ptrCast(&go_args[0])) };
                        if (jsIsException(go_r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, go_r);
                    }
                    if (jsIsException(o_go)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, o_go);
                }
                if (jsIsException(o_hist)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, o_hist);
            }
            JS_FreeValue(ctx, o_realm);
        } else {
            * = navRunJointOtherTraverse(ctx, o_nav, aff_idxs[ai2]);
        }
        JS_FreeValue(ctx, o_nav);
    }
    return jsBool(aff_cnt > 0);
}

pub fn registerWebApisMiscClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    const et_proto = wmDupEventTargetProto(ctx, global_obj);
    defer JS_FreeValue(ctx, et_proto);
    const ev_proto = wmDupEventProto(ctx, global_obj);
    defer JS_FreeValue(ctx, ev_proto);

    // 1. TimeRanges
    const jhd_fn = unsafe { JS_NewCFunction2(ctx, qjs_nav_traverse_joint_delta, "__capsurf_nav_traverse_joint_delta", 1, JS_CFUNC_generic, 0) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_nav_traverse_joint_delta", jhd_fn, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
    if (g_timeranges_class_id == 0) * = JS_NewClassID(rt, &g_timeranges_class_id);
    let tr_def = JSClassDef{ class_name: "TimeRanges", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_timeranges_class_id, &tr_def);
    webidlRegisterDescriptor(g_timeranges_class_id, 0, "TimeRanges");
    const tr_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, tr_proto, "length", qjs_timeranges_get_length, null);
    webidlDefineMethod(ctx, tr_proto, "start", qjs_timeranges_range_err, 1);
    webidlDefineMethod(ctx, tr_proto, "end", qjs_timeranges_range_err, 1);
    webidlDefineToStringTag(ctx, tr_proto, "TimeRanges");
    JS_SetClassProto(ctx, g_timeranges_class_id, JS_DupValue(ctx, tr_proto));
    const tr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_timeranges_ctor, "TimeRanges", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, tr_ctor, tr_proto);
    wmInstallGlobalAlias(ctx, global_obj, "TimeRanges", tr_ctor);
    JS_FreeValue(ctx, tr_ctor);
    JS_FreeValue(ctx, tr_proto);

    // 2. MediaError
    if (g_mediaerror_class_id == 0) * = JS_NewClassID(rt, &g_mediaerror_class_id);
    let me_def = JSClassDef{ class_name: "MediaError", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_mediaerror_class_id, &me_def);
    webidlRegisterDescriptor(g_mediaerror_class_id, 0, "MediaError");
    const me_proto = JS_NewObject(ctx);
    const me_code_atom = unsafe { JS_NewAtom(ctx, "code") };
    const me_code_get = unsafe { JS_NewCFunction2(ctx, qjs_mediaerror_get_code, "get code", 0, JS_CFUNC_generic, 0) };
    * = unsafe { JS_DefinePropertyGetSet(ctx, me_proto, me_code_atom, me_code_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
    JS_FreeAtom(ctx, me_code_atom);
    const me_msg_atom = unsafe { JS_NewAtom(ctx, "message") };
    const me_msg_get = unsafe { JS_NewCFunction2(ctx, qjs_mediaerror_get_message, "get message", 0, JS_CFUNC_generic, 0) };
    * = unsafe { JS_DefinePropertyGetSet(ctx, me_proto, me_msg_atom, me_msg_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
    JS_FreeAtom(ctx, me_msg_atom);
    webidlDefineToStringTag(ctx, me_proto, "MediaError");
    JS_SetClassProto(ctx, g_mediaerror_class_id, JS_DupValue(ctx, me_proto));
    const me_ctor = unsafe { JS_NewCFunction2(ctx, qjs_mediaerror_ctor, "MediaError", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, me_ctor, me_proto);
    webidlDefineConstant(ctx, me_ctor, me_proto, "MEDIA_ERR_ABORTED", 1);
    webidlDefineConstant(ctx, me_ctor, me_proto, "MEDIA_ERR_NETWORK", 2);
    webidlDefineConstant(ctx, me_ctor, me_proto, "MEDIA_ERR_DECODE", 3);
    webidlDefineConstant(ctx, me_ctor, me_proto, "MEDIA_ERR_SRC_NOT_SUPPORTED", 4);
    wmInstallGlobalAlias(ctx, global_obj, "MediaError", me_ctor);
    JS_FreeValue(ctx, me_ctor);
    JS_FreeValue(ctx, me_proto);

    // 3. ServiceWorker, ServiceWorkerContainer & ServiceWorkerRegistration
    if (g_sw_class_id == 0) * = JS_NewClassID(rt, &g_sw_class_id);
    let sw_def = JSClassDef{ class_name: "ServiceWorker", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_sw_class_id, &sw_def);
    webidlRegisterDescriptor(g_sw_class_id, 0, "ServiceWorker");
    const sw_proto = JS_NewObject(ctx);
    if (et_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, sw_proto, et_proto);
    webidlDefineGetterSetter(ctx, sw_proto, "onstatechange", qjs_sw_get_onstatechange, qjs_sw_set_onstatechange);
    webidlDefineMethod(ctx, sw_proto, "postMessage", qjs_sw_post_message, 1);
    webidlDefineToStringTag(ctx, sw_proto, "ServiceWorker");
    JS_SetClassProto(ctx, g_sw_class_id, JS_DupValue(ctx, sw_proto));
    const sw_ctor = unsafe { JS_NewCFunction2(ctx, qjs_sw_ctor, "ServiceWorker", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, sw_ctor, sw_proto);
    wmInstallGlobalAlias(ctx, global_obj, "ServiceWorker", sw_ctor);
    JS_FreeValue(ctx, sw_ctor);
    JS_FreeValue(ctx, sw_proto);

    if (g_sw_container_class_id == 0) * = JS_NewClassID(rt, &g_sw_container_class_id);
    let swc_def = JSClassDef{ class_name: "ServiceWorkerContainer", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_sw_container_class_id, &swc_def);
    webidlRegisterDescriptor(g_sw_container_class_id, 0, "ServiceWorkerContainer");
    const swc_proto = JS_NewObject(ctx);
    if (et_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, swc_proto, et_proto);
    webidlDefineGetterSetter(ctx, swc_proto, "ready", qjs_sw_container_get_ready, null);
    webidlDefineGetterSetter(ctx, swc_proto, "controller", qjs_sw_container_get_controller, null);
    webidlDefineGetterSetter(ctx, swc_proto, "oncontrollerchange", qjs_sw_container_get_oncontrollerchange, qjs_sw_container_set_oncontrollerchange);
    webidlDefineGetterSetter(ctx, swc_proto, "onmessage", qjs_sw_container_get_onmessage, qjs_sw_container_set_onmessage);
    webidlDefineMethod(ctx, swc_proto, "getRegistration", qjs_sw_container_get_registration, 0);
    webidlDefineMethod(ctx, swc_proto, "getRegistrations", qjs_sw_container_get_registrations, 0);
    webidlDefineMethod(ctx, swc_proto, "register", qjs_sw_container_register, 1);
    webidlDefineMethod(ctx, swc_proto, "startMessages", qjs_sw_container_start_messages, 0);
    webidlDefineToStringTag(ctx, swc_proto, "ServiceWorkerContainer");
    JS_SetClassProto(ctx, g_sw_container_class_id, JS_DupValue(ctx, swc_proto));
    const swc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_sw_container_ctor, "ServiceWorkerContainer", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, swc_ctor, swc_proto);
    wmInstallGlobalAlias(ctx, global_obj, "ServiceWorkerContainer", swc_ctor);
    const swc_inst = JS_NewObjectClass(ctx, g_sw_container_class_id);
    if (!jsIsException(swc_inst)) {
        const et_ctor_sw = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
        if (JS_IsFunction(ctx, et_ctor_sw)) {
            let dummy_sw: [1]JSValue = [jsUndefined()];
            const r_sw = unsafe { JS_Call(ctx, et_ctor_sw, swc_inst, 0, @ptrCast(&dummy_sw[0])) };
            if (jsIsException(r_sw)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r_sw);
        }
        JS_FreeValue(ctx, et_ctor_sw);
        unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_service_worker_instance", swc_inst, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, swc_ctor);
    JS_FreeValue(ctx, swc_proto);

    if (g_sw_reg_class_id == 0) * = JS_NewClassID(rt, &g_sw_reg_class_id);
    let swr_def = JSClassDef{ class_name: "ServiceWorkerRegistration", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_sw_reg_class_id, &swr_def);
    webidlRegisterDescriptor(g_sw_reg_class_id, 0, "ServiceWorkerRegistration");
    const swr_proto = JS_NewObject(ctx);
    if (et_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, swr_proto, et_proto);
    webidlDefineMethod(ctx, swr_proto, "unregister", qjs_sw_reg_unregister, 0);
    webidlDefineMethod(ctx, swr_proto, "update", qjs_sw_reg_update, 0);
    webidlDefineToStringTag(ctx, swr_proto, "ServiceWorkerRegistration");
    JS_SetClassProto(ctx, g_sw_reg_class_id, JS_DupValue(ctx, swr_proto));
    const swr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_sw_reg_ctor, "ServiceWorkerRegistration", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, swr_ctor, swr_proto);
    wmInstallGlobalAlias(ctx, global_obj, "ServiceWorkerRegistration", swr_ctor);
    JS_FreeValue(ctx, swr_ctor);
    JS_FreeValue(ctx, swr_proto);

    const np_boot_js: []const u8 =
        "(function(g){" ++
        "if(typeof g.NavigationPreloadManager==='function')return;" ++
        "var localNp=Object.create(null);" ++
        "function _getState(k){" ++
        "try{if(typeof g.__capsurf_sw_np_get_state==='function'){var raw=g.__capsurf_sw_np_get_state(k);if(raw&&typeof raw==='string'){var p=JSON.parse(raw);return{enabled:Boolean(p.enabled),headerValue:(typeof p.headerValue==='string')?p.headerValue:'true'};}}}catch(_e){}" ++
        "var st=localNp[k];return st?{enabled:Boolean(st.enabled),headerValue:String(st.headerValue)}:{enabled:false,headerValue:'true'};" ++
        "}" ++
        "function _setState(k,en,hv){" ++
        "localNp[k]={enabled:Boolean(en),headerValue:String(hv)};" ++
        "try{if(typeof g.__capsurf_sw_np_set_state==='function')g.__capsurf_sw_np_set_state(k,Boolean(en),String(hv));}catch(_e){}" ++
        "}" ++
        "function NavigationPreloadManager(){throw new TypeError('Illegal constructor');}" ++
        "NavigationPreloadManager.prototype._key=function(){return(this._reg&&this._reg.scope)?String(this._reg.scope):'';};" ++
        "NavigationPreloadManager.prototype._hasActive=function(){return Boolean(this._reg&&this._reg.active);};" ++
        "NavigationPreloadManager.prototype.getState=function(){return Promise.resolve(_getState(this._key()));};" ++
        "NavigationPreloadManager.prototype.enable=function(){if(!this._hasActive())return Promise.reject(new DOMException(\"Failed to execute 'enable' on 'NavigationPreloadManager': No active worker.\",'InvalidStateError'));var s=_getState(this._key());_setState(this._key(),true,s.headerValue);return Promise.resolve(undefined);};" ++
        "NavigationPreloadManager.prototype.disable=function(){if(!this._hasActive())return Promise.reject(new DOMException(\"Failed to execute 'disable' on 'NavigationPreloadManager': No active worker.\",'InvalidStateError'));var s=_getState(this._key());_setState(this._key(),false,s.headerValue);return Promise.resolve(undefined);};" ++
        "NavigationPreloadManager.prototype.setHeaderValue=function(value){" ++
        "if(arguments.length<1||value===undefined)return Promise.reject(new TypeError(\"Failed to execute 'setHeaderValue' on 'NavigationPreloadManager': 1 argument required.\"));" ++
        "var hv=String(value);" ++
        "for(var i=0;i<hv.length;i++){var c=hv.charCodeAt(i);if(c>0xFF||c===0x00||c===0x0A||c===0x0D)return Promise.reject(new TypeError(\"Failed to execute 'setHeaderValue' on 'NavigationPreloadManager': Invalid header value.\"));}" ++
        "if(!this._hasActive())return Promise.reject(new DOMException(\"Failed to execute 'setHeaderValue' on 'NavigationPreloadManager': No active worker.\",'InvalidStateError'));" ++
        "var s=_getState(this._key());_setState(this._key(),s.enabled,hv);return Promise.resolve(undefined);" ++
        "};" ++
        "Object.defineProperty(NavigationPreloadManager.prototype,Symbol.toStringTag,{value:'NavigationPreloadManager',configurable:true});" ++
        "g.NavigationPreloadManager=NavigationPreloadManager;" ++
        "if(g.ServiceWorkerRegistration&&g.ServiceWorkerRegistration.prototype&&!Object.prototype.hasOwnProperty.call(g.ServiceWorkerRegistration.prototype,'navigationPreload')){" ++
        "Object.defineProperty(g.ServiceWorkerRegistration.prototype,'navigationPreload',{" ++
        "configurable:true,enumerable:true," ++
        "get:function(){if(!this._navigationPreload){var np=Object.create(NavigationPreloadManager.prototype);np._reg=this;this._navigationPreload=np;}return this._navigationPreload;}" ++
        "});}" ++
        "})(globalThis);";
    const np_eval_fn = unsafe { JS_GetPropertyStr(ctx, global_obj, "eval") };
    if (JS_IsFunction(ctx, np_eval_fn)) {
        const np_code_v = jsNewString(ctx, np_boot_js);
        let np_args: [1]JSValue = [np_code_v];
        const np_r = unsafe { JS_Call(ctx, np_eval_fn, global_obj, 1, @ptrCast(&np_args[0])) };
        JS_FreeValue(ctx, np_code_v);
        if (jsIsException(np_r)) swClearExc(ctx) else JS_FreeValue(ctx, np_r);
    }
    JS_FreeValue(ctx, np_eval_fn);

    // 4. VisualViewport + global.visualViewport
    if (g_visual_viewport_class_id == 0) * = JS_NewClassID(rt, &g_visual_viewport_class_id);
    let vv_def = JSClassDef{ class_name: "VisualViewport", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_visual_viewport_class_id, &vv_def);
    webidlRegisterDescriptor(g_visual_viewport_class_id, 0, "VisualViewport");
    const vv_proto = JS_NewObject(ctx);
    if (et_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, vv_proto, et_proto);
    webidlDefineGetterSetter(ctx, vv_proto, "offsetLeft", qjs_vv_get_zero, null);
    webidlDefineGetterSetter(ctx, vv_proto, "offsetTop", qjs_vv_get_zero, null);
    webidlDefineGetterSetter(ctx, vv_proto, "pageLeft", qjs_vv_get_page_left, null);
    webidlDefineGetterSetter(ctx, vv_proto, "pageTop", qjs_vv_get_page_top, null);
    webidlDefineGetterSetter(ctx, vv_proto, "width", qjs_vv_get_width, null);
    webidlDefineGetterSetter(ctx, vv_proto, "height", qjs_vv_get_height, null);
    webidlDefineGetterSetter(ctx, vv_proto, "scale", qjs_vv_get_scale, null);
    webidlDefineToStringTag(ctx, vv_proto, "VisualViewport");
    JS_SetClassProto(ctx, g_visual_viewport_class_id, JS_DupValue(ctx, vv_proto));
    const vv_ctor = unsafe { JS_NewCFunction2(ctx, qjs_vv_ctor, "VisualViewport", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, vv_ctor, vv_proto);
    wmInstallGlobalAlias(ctx, global_obj, "VisualViewport", vv_ctor);
    const vv_inst = JS_NewObjectClass(ctx, g_visual_viewport_class_id);
    if (!jsIsException(vv_inst)) {
        wmCallEventTargetInit(ctx, global_obj, vv_inst);
        wmInstallGlobalAlias(ctx, global_obj, "visualViewport", vv_inst);
        JS_FreeValue(ctx, vv_inst);
    }
    JS_FreeValue(ctx, vv_ctor);
    JS_FreeValue(ctx, vv_proto);

    // 4b. BarProp + Window BarProp readonly attributes
    if (g_bar_prop_class_id == 0) * = JS_NewClassID(rt, &g_bar_prop_class_id);
    let bp_def = JSClassDef{ class_name: "BarProp", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_bar_prop_class_id, &bp_def);
    webidlRegisterDescriptor(g_bar_prop_class_id, 0, "BarProp");
    const bp_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, bp_proto, "visible", qjs_bar_prop_get_visible, null);
    webidlDefineToStringTag(ctx, bp_proto, "BarProp");
    JS_SetClassProto(ctx, g_bar_prop_class_id, JS_DupValue(ctx, bp_proto));
    const bp_ctor = unsafe { JS_NewCFunction2(ctx, qjs_bar_prop_ctor, "BarProp", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, bp_ctor, bp_proto);
    wmInstallGlobalAlias(ctx, global_obj, "BarProp", bp_ctor);
    JS_FreeValue(ctx, bp_ctor);
    JS_FreeValue(ctx, bp_proto);

    const bp_names: [6][:0]const u8 = [
        "locationbar", "menubar", "personalbar",
        "scrollbars", "statusbar", "toolbar",
    ];
    let bp_i: usize = 0;
    while (bp_i < bp_names.len) : (bp_i += 1) {
        const bp_inst = JS_NewObjectClass(ctx, g_bar_prop_class_id);
        if (!jsIsException(bp_inst)) {
            unsafe { JS_SetOpaque(bp_inst, @ptrFromInt(1)); }
            const bp_atom = unsafe { JS_NewAtom(ctx, bp_names[bp_i].ptr) };
            let bp_fd: [1]JSValue = [bp_inst];
            const bp_getter = unsafe { JS_NewCFunctionData2(ctx, qjs_bar_prop_return_data, bp_names[bp_i].ptr, 0, 0, 1, @ptrCast(&bp_fd[0])) };
            const bp_setter = unsafe { JS_NewCFunctionData2(ctx, qjs_bar_prop_set_replaceable, bp_names[bp_i].ptr, 1, @as(i32, @intCast(bp_i)), 1, @ptrCast(&bp_fd[0])) };
            * = unsafe { JS_DefinePropertyGetSet(ctx, global_obj, bp_atom, bp_getter, bp_setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
            const win_bp = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
            if (!jsIsUndefined(win_bp) && !jsIsNull(win_bp) && win_bp.tag == JS_TAG_OBJECT) {
                const bp_getter_w = unsafe { JS_NewCFunctionData2(ctx, qjs_bar_prop_return_data, bp_names[bp_i].ptr, 0, 0, 1, @ptrCast(&bp_fd[0])) };
                const bp_setter_w = unsafe { JS_NewCFunctionData2(ctx, qjs_bar_prop_set_replaceable, bp_names[bp_i].ptr, 1, @as(i32, @intCast(bp_i)), 1, @ptrCast(&bp_fd[0])) };
                * = unsafe { JS_DefinePropertyGetSet(ctx, win_bp, bp_atom, bp_getter_w, bp_setter_w, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
            }
            JS_FreeValue(ctx, win_bp);
            JS_FreeAtom(ctx, bp_atom);
            JS_FreeValue(ctx, bp_inst);
        }
    }

    // 4c. External + Window.external [Replaceable] attribute
    if (g_external_class_id == 0) * = JS_NewClassID(rt, &g_external_class_id);
    let ext_def = JSClassDef{ class_name: "External", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_external_class_id, &ext_def);
    webidlRegisterDescriptor(g_external_class_id, 0, "External");
    const ext_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, ext_proto, "AddSearchProvider", qjs_external_add_search_provider, 0);
    webidlDefineMethod(ctx, ext_proto, "IsSearchProviderInstalled", qjs_external_is_search_provider_installed, 0);
    webidlDefineToStringTag(ctx, ext_proto, "External");
    JS_SetClassProto(ctx, g_external_class_id, JS_DupValue(ctx, ext_proto));
    const ext_ctor = unsafe { JS_NewCFunction2(ctx, qjs_external_ctor, "External", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ext_ctor, ext_proto);
    wmInstallGlobalAlias(ctx, global_obj, "External", ext_ctor);
    JS_FreeValue(ctx, ext_ctor);
    JS_FreeValue(ctx, ext_proto);

    const ext_inst = JS_NewObjectClass(ctx, g_external_class_id);
    if (!jsIsException(ext_inst)) {
        const ext_atom = unsafe { JS_NewAtom(ctx, "external") };
        let ext_fd: [1]JSValue = [ext_inst];
        const ext_getter = unsafe { JS_NewCFunctionData2(ctx, qjs_bar_prop_return_data, "get external", 0, 0, 1, @ptrCast(&ext_fd[0])) };
        const ext_setter = unsafe { JS_NewCFunctionData2(ctx, qjs_bar_prop_set_replaceable, "set external", 1, 6, 1, @ptrCast(&ext_fd[0])) };
        * = unsafe { JS_DefinePropertyGetSet(ctx, global_obj, ext_atom, ext_getter, ext_setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
        const win_ext = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
        if (!jsIsUndefined(win_ext) && !jsIsNull(win_ext) && win_ext.tag == JS_TAG_OBJECT && !wmSameObj(win_ext, global_obj)) {
            const ext_getter_w = unsafe { JS_NewCFunctionData2(ctx, qjs_bar_prop_return_data, "get external", 0, 0, 1, @ptrCast(&ext_fd[0])) };
            const ext_setter_w = unsafe { JS_NewCFunctionData2(ctx, qjs_bar_prop_set_replaceable, "set external", 1, 6, 1, @ptrCast(&ext_fd[0])) };
            * = unsafe { JS_DefinePropertyGetSet(ctx, win_ext, ext_atom, ext_getter_w, ext_setter_w, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
        }
        JS_FreeValue(ctx, win_ext);
        JS_FreeAtom(ctx, ext_atom);
        JS_FreeValue(ctx, ext_inst);
    }

    // 5. VTTRegion
    if (g_vtt_region_class_id == 0) * = JS_NewClassID(rt, &g_vtt_region_class_id);
    let vtt_def = JSClassDef{ class_name: "VTTRegion", finalizer: qjs_vtt_region_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_vtt_region_class_id, &vtt_def);
    webidlRegisterDescriptor(g_vtt_region_class_id, 0, "VTTRegion");
    const vtt_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, vtt_proto, "width", qjs_vtt_get_width, qjs_vtt_set_width);
    webidlDefineGetterSetter(ctx, vtt_proto, "regionAnchorX", qjs_vtt_get_rax, qjs_vtt_set_rax);
    webidlDefineGetterSetter(ctx, vtt_proto, "regionAnchorY", qjs_vtt_get_ray, qjs_vtt_set_ray);
    webidlDefineGetterSetter(ctx, vtt_proto, "viewportAnchorX", qjs_vtt_get_vax, qjs_vtt_set_vax);
    webidlDefineGetterSetter(ctx, vtt_proto, "viewportAnchorY", qjs_vtt_get_vay, qjs_vtt_set_vay);
    webidlDefineGetterSetter(ctx, vtt_proto, "lines", qjs_vtt_get_lines, qjs_vtt_set_lines);
    webidlDefineGetterSetter(ctx, vtt_proto, "scroll", qjs_vtt_get_scroll, qjs_vtt_set_scroll);
    webidlDefineToStringTag(ctx, vtt_proto, "VTTRegion");
    JS_SetClassProto(ctx, g_vtt_region_class_id, JS_DupValue(ctx, vtt_proto));
    const vtt_ctor = unsafe { JS_NewCFunction2(ctx, qjs_vtt_region_ctor, "VTTRegion", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, vtt_ctor, vtt_proto);
    wmInstallGlobalAlias(ctx, global_obj, "VTTRegion", vtt_ctor);
    JS_FreeValue(ctx, vtt_ctor);
    JS_FreeValue(ctx, vtt_proto);

    // 6. NavigateEvent & Navigation + global.navigation
    if (g_navigate_event_class_id == 0) * = JS_NewClassID(rt, &g_navigate_event_class_id);
    let ne_def = JSClassDef{ class_name: "NavigateEvent", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_navigate_event_class_id, &ne_def);
    webidlRegisterDescriptor(g_navigate_event_class_id, 0, "NavigateEvent");
    const ne_proto = JS_NewObject(ctx);
    if (ev_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, ne_proto, ev_proto);
    webidlDefineGetterSetter(ctx, ne_proto, "navigationType", qjs_ne_get_navigation_type, null);
    webidlDefineGetterSetter(ctx, ne_proto, "destination", qjs_ne_get_destination, null);
    webidlDefineGetterSetter(ctx, ne_proto, "canIntercept", qjs_ne_get_can_intercept, null);
    webidlDefineGetterSetter(ctx, ne_proto, "userInitiated", qjs_ne_get_user_initiated, null);
    webidlDefineGetterSetter(ctx, ne_proto, "hashChange", qjs_ne_get_hash_change, null);
    webidlDefineGetterSetter(ctx, ne_proto, "signal", qjs_ne_get_signal, null);
    webidlDefineGetterSetter(ctx, ne_proto, "formData", qjs_ne_get_form_data, null);
    webidlDefineGetterSetter(ctx, ne_proto, "downloadRequest", qjs_ne_get_download_request, null);
    webidlDefineGetterSetter(ctx, ne_proto, "info", qjs_ne_get_info, null);
    webidlDefineGetterSetter(ctx, ne_proto, "hasUAVisualTransition", qjs_ne_get_has_ua_visual_transition, null);
    webidlDefineGetterSetter(ctx, ne_proto, "sourceElement", qjs_ne_get_source_element, null);
    webidlDefineMethod(ctx, ne_proto, "intercept", qjs_navigate_event_intercept, 0);
    webidlDefineMethod(ctx, ne_proto, "deferPageSwap", qjs_navigate_event_defer_page_swap, 0);
    webidlDefineMethod(ctx, ne_proto, "scroll", qjs_navigate_event_scroll, 0);
    webidlDefineToStringTag(ctx, ne_proto, "NavigateEvent");
    JS_SetClassProto(ctx, g_navigate_event_class_id, JS_DupValue(ctx, ne_proto));
    const ne_ctor = unsafe { JS_NewCFunction2(ctx, qjs_navigate_event_ctor, "NavigateEvent", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ne_ctor, ne_proto);
    const ev_ctor_ne = unsafe { JS_GetPropertyStr(ctx, global_obj, "Event") };
    if (JS_IsFunction(ctx, ev_ctor_ne)) * = JS_SetPrototype(ctx, ne_ctor, ev_ctor_ne);
    JS_FreeValue(ctx, ev_ctor_ne);
    wmInstallGlobalAlias(ctx, global_obj, "NavigateEvent", ne_ctor);
    JS_FreeValue(ctx, ne_ctor);
    JS_FreeValue(ctx, ne_proto);

    if (g_navigation_class_id == 0) * = JS_NewClassID(rt, &g_navigation_class_id);
    let nav_def = JSClassDef{ class_name: "Navigation", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_navigation_class_id, &nav_def);
    webidlRegisterDescriptor(g_navigation_class_id, 0, "Navigation");
    const nav_proto = JS_NewObject(ctx);
    if (et_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, nav_proto, et_proto);
    webidlDefineMethod(ctx, nav_proto, "entries", qjs_navigation_entries, 0);
    webidlDefineMethod(ctx, nav_proto, "updateCurrentEntry", qjs_navigation_update_current_entry, 1);
    webidlDefineMethod(ctx, nav_proto, "navigate", qjs_navigation_navigate, 1);
    webidlDefineMethod(ctx, nav_proto, "reload", qjs_navigation_reload, 0);
    webidlDefineMethod(ctx, nav_proto, "traverseTo", qjs_navigation_traverse_to, 1);
    webidlDefineMethod(ctx, nav_proto, "back", qjs_navigation_back, 0);
    webidlDefineMethod(ctx, nav_proto, "forward", qjs_navigation_forward, 0);
    webidlDefineGetterSetter(ctx, nav_proto, "currentEntry", qjs_navigation_get_current_entry, null);
    webidlDefineGetterSetter(ctx, nav_proto, "transition", qjs_navigation_get_transition, null);
    webidlDefineGetterSetter(ctx, nav_proto, "activation", qjs_navigation_get_activation, null);
    webidlDefineGetterSetter(ctx, nav_proto, "canGoBack", qjs_navigation_get_can_go_back, null);
    webidlDefineGetterSetter(ctx, nav_proto, "canGoForward", qjs_navigation_get_can_go_forward, null);
    webidlDefineGetterSetter(ctx, nav_proto, "onnavigate", qjs_navigation_get_onnavigate, qjs_navigation_set_onnavigate);
    webidlDefineGetterSetter(ctx, nav_proto, "onnavigatesuccess", qjs_navigation_get_onnavigatesuccess, qjs_navigation_set_onnavigatesuccess);
    webidlDefineGetterSetter(ctx, nav_proto, "onnavigateerror", qjs_navigation_get_onnavigateerror, qjs_navigation_set_onnavigateerror);
    webidlDefineGetterSetter(ctx, nav_proto, "oncurrententrychange", qjs_navigation_get_oncurrententrychange, qjs_navigation_set_oncurrententrychange);
    webidlDefineToStringTag(ctx, nav_proto, "Navigation");
    JS_SetClassProto(ctx, g_navigation_class_id, JS_DupValue(ctx, nav_proto));
    const nav_ctor = unsafe { JS_NewCFunction2(ctx, qjs_navigation_ctor, "Navigation", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, nav_ctor, nav_proto);
    const et_ctor_nav = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor_nav)) * = JS_SetPrototype(ctx, nav_ctor, et_ctor_nav);
    JS_FreeValue(ctx, et_ctor_nav);
    wmInstallGlobalAlias(ctx, global_obj, "Navigation", nav_ctor);
    const nav_inst = JS_NewObjectClass(ctx, g_navigation_class_id);
    if (!jsIsException(nav_inst)) {
        unsafe { JS_SetOpaque(nav_inst, @ptrFromInt(1)); }
        wmCallEventTargetInit(ctx, global_obj, nav_inst);
        const nav_atom = unsafe { JS_NewAtom(ctx, "navigation") };
        let nav_fd: [1]JSValue = [nav_inst];
        const nav_getter = unsafe { JS_NewCFunctionData2(ctx, qjs_bar_prop_return_data, "get navigation", 0, 0, 1, @ptrCast(&nav_fd[0])) };
        const nav_setter = unsafe { JS_NewCFunctionData2(ctx, qjs_bar_prop_set_replaceable, "set navigation", 1, 7, 1, @ptrCast(&nav_fd[0])) };
        * = unsafe { JS_DefinePropertyGetSet(ctx, global_obj, nav_atom, nav_getter, nav_setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
        const win_nav = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
        if (!jsIsUndefined(win_nav) && !jsIsNull(win_nav) && win_nav.tag == JS_TAG_OBJECT && !wmSameObj(win_nav, global_obj)) {
            const nav_getter_w = unsafe { JS_NewCFunctionData2(ctx, qjs_bar_prop_return_data, "get navigation", 0, 0, 1, @ptrCast(&nav_fd[0])) };
            const nav_setter_w = unsafe { JS_NewCFunctionData2(ctx, qjs_bar_prop_set_replaceable, "set navigation", 1, 7, 1, @ptrCast(&nav_fd[0])) };
            * = unsafe { JS_DefinePropertyGetSet(ctx, win_nav, nav_atom, nav_getter_w, nav_setter_w, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
        }
        JS_FreeValue(ctx, win_nav);
        JS_FreeAtom(ctx, nav_atom);
        JS_FreeValue(ctx, nav_inst);
    }
    unsafe { * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_createNavigation", JS_NewCFunction2(ctx, qjs_capsurf_create_navigation, "__capsurf_createNavigation", 1, JS_CFUNC_generic, 0)); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_nav_sync_history", JS_NewCFunction2(ctx, qjs_capsurf_nav_sync_history, "__capsurf_nav_sync_history", 6, JS_CFUNC_generic, 0), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_nav_run_intercept", JS_NewCFunction2(ctx, qjs_capsurf_nav_run_intercept, "__capsurf_nav_run_intercept", 5, JS_CFUNC_generic, 0), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_nav_abort_ongoing", JS_NewCFunction2(ctx, qjs_capsurf_nav_abort_ongoing, "__capsurf_nav_abort_ongoing", 1, JS_CFUNC_generic, 0), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    let dummy: [1]JSValue = [jsUndefined()];
    JS_FreeValue(ctx, nav_ctor);
    JS_FreeValue(ctx, nav_proto);

    // 6b. NavigationHistoryEntry, NavigationTransition, NavigationActivation
    if (g_nav_history_entry_class_id == 0) * = JS_NewClassID(rt, &g_nav_history_entry_class_id);
    let nhe_def = JSClassDef{ class_name: "NavigationHistoryEntry", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_nav_history_entry_class_id, &nhe_def);
    webidlRegisterDescriptor(g_nav_history_entry_class_id, 0, "NavigationHistoryEntry");
    const nhe_proto = JS_NewObject(ctx);
    if (et_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, nhe_proto, et_proto);
    webidlDefineGetterSetter(ctx, nhe_proto, "url", qjs_nhe_get_url, null);
    webidlDefineGetterSetter(ctx, nhe_proto, "key", qjs_nhe_get_key, null);
    webidlDefineGetterSetter(ctx, nhe_proto, "id", qjs_nhe_get_id, null);
    webidlDefineGetterSetter(ctx, nhe_proto, "index", qjs_nhe_get_index, null);
    webidlDefineGetterSetter(ctx, nhe_proto, "sameDocument", qjs_nhe_get_same_document, null);
    webidlDefineMethod(ctx, nhe_proto, "getState", qjs_nhe_get_state, 0);
    webidlDefineGetterSetter(ctx, nhe_proto, "ondispose", qjs_nhe_get_ondispose, qjs_nhe_set_ondispose);
    webidlDefineToStringTag(ctx, nhe_proto, "NavigationHistoryEntry");
    JS_SetClassProto(ctx, g_nav_history_entry_class_id, JS_DupValue(ctx, nhe_proto));
    const nhe_ctor = unsafe { JS_NewCFunction2(ctx, qjs_nav_history_entry_ctor, "NavigationHistoryEntry", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, nhe_ctor, nhe_proto);
    const et_ctor_nhe = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor_nhe)) * = JS_SetPrototype(ctx, nhe_ctor, et_ctor_nhe);
    JS_FreeValue(ctx, et_ctor_nhe);
    wmInstallGlobalAlias(ctx, global_obj, "NavigationHistoryEntry", nhe_ctor);
    JS_FreeValue(ctx, nhe_ctor);
    JS_FreeValue(ctx, nhe_proto);

    if (g_nav_transition_class_id == 0) * = JS_NewClassID(rt, &g_nav_transition_class_id);
    let nt_def = JSClassDef{ class_name: "NavigationTransition", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_nav_transition_class_id, &nt_def);
    webidlRegisterDescriptor(g_nav_transition_class_id, 0, "NavigationTransition");
    const nt_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, nt_proto, "navigationType", qjs_nav_transition_get_type, null);
    webidlDefineGetterSetter(ctx, nt_proto, "from", qjs_nav_transition_get_from, null);
    webidlDefineGetterSetter(ctx, nt_proto, "to", qjs_nav_transition_get_to, null);
    webidlDefineGetterSetter(ctx, nt_proto, "committed", qjs_nav_transition_get_committed, null);
    webidlDefineGetterSetter(ctx, nt_proto, "finished", qjs_nav_transition_get_finished, null);
    webidlDefineToStringTag(ctx, nt_proto, "NavigationTransition");
    JS_SetClassProto(ctx, g_nav_transition_class_id, JS_DupValue(ctx, nt_proto));
    const nt_ctor = unsafe { JS_NewCFunction2(ctx, qjs_nav_transition_ctor, "NavigationTransition", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, nt_ctor, nt_proto);
    wmInstallGlobalAlias(ctx, global_obj, "NavigationTransition", nt_ctor);
    JS_FreeValue(ctx, nt_ctor);
    JS_FreeValue(ctx, nt_proto);

    if (g_nav_activation_class_id == 0) * = JS_NewClassID(rt, &g_nav_activation_class_id);
    let na_def = JSClassDef{ class_name: "NavigationActivation", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_nav_activation_class_id, &na_def);
    webidlRegisterDescriptor(g_nav_activation_class_id, 0, "NavigationActivation");
    const na_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, na_proto, "from", qjs_nav_activation_get_from, null);
    webidlDefineGetterSetter(ctx, na_proto, "entry", qjs_nav_activation_get_entry, null);
    webidlDefineGetterSetter(ctx, na_proto, "navigationType", qjs_nav_activation_get_type, null);
    webidlDefineToStringTag(ctx, na_proto, "NavigationActivation");
    JS_SetClassProto(ctx, g_nav_activation_class_id, JS_DupValue(ctx, na_proto));
    const na_ctor = unsafe { JS_NewCFunction2(ctx, qjs_nav_activation_ctor, "NavigationActivation", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, na_ctor, na_proto);
    wmInstallGlobalAlias(ctx, global_obj, "NavigationActivation", na_ctor);
    JS_FreeValue(ctx, na_ctor);
    JS_FreeValue(ctx, na_proto);

    // 6c. NavigationDestination, NavigationPrecommitController, NavigationCurrentEntryChangeEvent
    if (g_nav_dest_class_id == 0) * = JS_NewClassID(rt, &g_nav_dest_class_id);
    let nd_def = JSClassDef{ class_name: "NavigationDestination", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_nav_dest_class_id, &nd_def);
    webidlRegisterDescriptor(g_nav_dest_class_id, 0, "NavigationDestination");
    const nd_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, nd_proto, "url", qjs_nav_dest_get_url, null);
    webidlDefineGetterSetter(ctx, nd_proto, "key", qjs_nav_dest_get_key, null);
    webidlDefineGetterSetter(ctx, nd_proto, "id", qjs_nav_dest_get_id, null);
    webidlDefineGetterSetter(ctx, nd_proto, "index", qjs_nav_dest_get_index, null);
    webidlDefineGetterSetter(ctx, nd_proto, "sameDocument", qjs_nav_dest_get_same_document, null);
    webidlDefineMethod(ctx, nd_proto, "getState", qjs_nav_dest_brand_get_state, 0);
    webidlDefineToStringTag(ctx, nd_proto, "NavigationDestination");
    JS_SetClassProto(ctx, g_nav_dest_class_id, JS_DupValue(ctx, nd_proto));
    const nd_ctor = unsafe { JS_NewCFunction2(ctx, qjs_nav_dest_ctor, "NavigationDestination", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, nd_ctor, nd_proto);
    wmInstallGlobalAlias(ctx, global_obj, "NavigationDestination", nd_ctor);
    JS_FreeValue(ctx, nd_ctor);
    JS_FreeValue(ctx, nd_proto);

    if (g_nav_precommit_ctrl_class_id == 0) * = JS_NewClassID(rt, &g_nav_precommit_ctrl_class_id);
    let npc_def = JSClassDef{ class_name: "NavigationPrecommitController", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_nav_precommit_ctrl_class_id, &npc_def);
    webidlRegisterDescriptor(g_nav_precommit_ctrl_class_id, 0, "NavigationPrecommitController");
    const npc_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, npc_proto, "redirect", qjs_nav_precommit_ctrl_redirect, 1);
    webidlDefineMethod(ctx, npc_proto, "addHandler", qjs_nav_precommit_ctrl_add_handler, 1);
    webidlDefineToStringTag(ctx, npc_proto, "NavigationPrecommitController");
    JS_SetClassProto(ctx, g_nav_precommit_ctrl_class_id, JS_DupValue(ctx, npc_proto));
    const npc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_nav_precommit_ctrl_ctor, "NavigationPrecommitController", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, npc_ctor, npc_proto);
    wmInstallGlobalAlias(ctx, global_obj, "NavigationPrecommitController", npc_ctor);
    JS_FreeValue(ctx, npc_ctor);
    JS_FreeValue(ctx, npc_proto);

    if (g_nav_current_entry_change_event_class_id == 0) * = JS_NewClassID(rt, &g_nav_current_entry_change_event_class_id);
    let nce_def = JSClassDef{ class_name: "NavigationCurrentEntryChangeEvent", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_nav_current_entry_change_event_class_id, &nce_def);
    webidlRegisterDescriptor(g_nav_current_entry_change_event_class_id, 0, "NavigationCurrentEntryChangeEvent");
    const nce_proto = JS_NewObject(ctx);
    if (ev_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, nce_proto, ev_proto);
    webidlDefineGetterSetter(ctx, nce_proto, "navigationType", qjs_nav_ce_change_event_get_type, null);
    webidlDefineGetterSetter(ctx, nce_proto, "from", qjs_nav_ce_change_event_get_from, null);
    webidlDefineToStringTag(ctx, nce_proto, "NavigationCurrentEntryChangeEvent");
    JS_SetClassProto(ctx, g_nav_current_entry_change_event_class_id, JS_DupValue(ctx, nce_proto));
    const nce_ctor = unsafe { JS_NewCFunction2(ctx, qjs_nav_ce_change_event_ctor, "NavigationCurrentEntryChangeEvent", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, nce_ctor, nce_proto);
    const ev_ctor_nce = unsafe { JS_GetPropertyStr(ctx, global_obj, "Event") };
    if (JS_IsFunction(ctx, ev_ctor_nce)) * = JS_SetPrototype(ctx, nce_ctor, ev_ctor_nce);
    JS_FreeValue(ctx, ev_ctor_nce);
    wmInstallGlobalAlias(ctx, global_obj, "NavigationCurrentEntryChangeEvent", nce_ctor);
    JS_FreeValue(ctx, nce_ctor);
    JS_FreeValue(ctx, nce_proto);

    // 6d. PageSwapEvent & PageRevealEvent
    if (g_page_swap_event_class_id == 0) * = JS_NewClassID(rt, &g_page_swap_event_class_id);
    let pse_def = JSClassDef{ class_name: "PageSwapEvent", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_page_swap_event_class_id, &pse_def);
    webidlRegisterDescriptor(g_page_swap_event_class_id, 0, "PageSwapEvent");
    const pse_proto = JS_NewObject(ctx);
    if (ev_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, pse_proto, ev_proto);
    webidlDefineGetterSetter(ctx, pse_proto, "activation", qjs_page_swap_event_get_activation, null);
    webidlDefineGetterSetter(ctx, pse_proto, "viewTransition", qjs_page_swap_event_get_view_transition, null);
    webidlDefineToStringTag(ctx, pse_proto, "PageSwapEvent");
    JS_SetClassProto(ctx, g_page_swap_event_class_id, JS_DupValue(ctx, pse_proto));
    const pse_ctor = unsafe { JS_NewCFunction2(ctx, qjs_page_swap_event_ctor, "PageSwapEvent", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, pse_ctor, pse_proto);
    const ev_ctor_pse = unsafe { JS_GetPropertyStr(ctx, global_obj, "Event") };
    if (JS_IsFunction(ctx, ev_ctor_pse)) * = JS_SetPrototype(ctx, pse_ctor, ev_ctor_pse);
    JS_FreeValue(ctx, ev_ctor_pse);
    wmInstallGlobalAlias(ctx, global_obj, "PageSwapEvent", pse_ctor);
    JS_FreeValue(ctx, pse_ctor);
    JS_FreeValue(ctx, pse_proto);

    if (g_page_reveal_event_class_id == 0) * = JS_NewClassID(rt, &g_page_reveal_event_class_id);
    let pre_def = JSClassDef{ class_name: "PageRevealEvent", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_page_reveal_event_class_id, &pre_def);
    webidlRegisterDescriptor(g_page_reveal_event_class_id, 0, "PageRevealEvent");
    const pre_proto = JS_NewObject(ctx);
    if (ev_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, pre_proto, ev_proto);
    webidlDefineGetterSetter(ctx, pre_proto, "viewTransition", qjs_page_reveal_event_get_view_transition, null);
    webidlDefineToStringTag(ctx, pre_proto, "PageRevealEvent");
    JS_SetClassProto(ctx, g_page_reveal_event_class_id, JS_DupValue(ctx, pre_proto));
    const pre_ctor = unsafe { JS_NewCFunction2(ctx, qjs_page_reveal_event_ctor, "PageRevealEvent", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, pre_ctor, pre_proto);
    const ev_ctor_pre = unsafe { JS_GetPropertyStr(ctx, global_obj, "Event") };
    if (JS_IsFunction(ctx, ev_ctor_pre)) * = JS_SetPrototype(ctx, pre_ctor, ev_ctor_pre);
    JS_FreeValue(ctx, ev_ctor_pre);
    wmInstallGlobalAlias(ctx, global_obj, "PageRevealEvent", pre_ctor);
    JS_FreeValue(ctx, pre_ctor);
    JS_FreeValue(ctx, pre_proto);

    // 7. CookieChangeEvent
    if (g_cookie_change_event_class_id == 0) * = JS_NewClassID(rt, &g_cookie_change_event_class_id);
    let cce_def = JSClassDef{ class_name: "CookieChangeEvent", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_cookie_change_event_class_id, &cce_def);
    webidlRegisterDescriptor(g_cookie_change_event_class_id, 0, "CookieChangeEvent");
    const cce_proto = JS_NewObject(ctx);
    if (ev_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, cce_proto, ev_proto);
    webidlDefineToStringTag(ctx, cce_proto, "CookieChangeEvent");
    JS_SetClassProto(ctx, g_cookie_change_event_class_id, JS_DupValue(ctx, cce_proto));
    const cce_ctor = unsafe { JS_NewCFunction2(ctx, qjs_cookie_change_event_ctor, "CookieChangeEvent", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, cce_ctor, cce_proto);
    wmInstallGlobalAlias(ctx, global_obj, "CookieChangeEvent", cce_ctor);
    JS_FreeValue(ctx, cce_ctor);
    JS_FreeValue(ctx, cce_proto);

    // 8. CookieStore + global.cookieStore
    if (g_cookie_store_class_id == 0) * = JS_NewClassID(rt, &g_cookie_store_class_id);
    let cs_def = JSClassDef{
        class_name: "CookieStore",
        finalizer: qjs_cookie_store_finalizer,
        gc_mark: qjs_cookie_store_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_cookie_store_class_id, &cs_def);
    webidlRegisterDescriptor(g_cookie_store_class_id, 0, "CookieStore");
    const cs_proto = JS_NewObject(ctx);
    if (et_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, cs_proto, et_proto);
    webidlDefineGetterSetter(ctx, cs_proto, "onchange", qjs_cs_get_onchange, qjs_cs_set_onchange);
    webidlDefineMethod(ctx, cs_proto, "get", qjs_cs_get, 1);
    webidlDefineMethod(ctx, cs_proto, "getAll", qjs_cs_get_all, 1);
    webidlDefineMethod(ctx, cs_proto, "set", qjs_cs_set, 2);
    webidlDefineMethod(ctx, cs_proto, "delete", qjs_cs_delete, 1);
    webidlDefineToStringTag(ctx, cs_proto, "CookieStore");
    JS_SetClassProto(ctx, g_cookie_store_class_id, JS_DupValue(ctx, cs_proto));
    const cs_ctor = unsafe { JS_NewCFunction2(ctx, qjs_cookie_store_ctor, "CookieStore", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, cs_ctor, cs_proto);
    wmInstallGlobalAlias(ctx, global_obj, "CookieStore", cs_ctor);
    const cs_inst = JS_CallConstructor(ctx, cs_ctor, 0, unsafe { @ptrCast(&dummy[0]) });
    if (!jsIsException(cs_inst)) {
        wmInstallGlobalAlias(ctx, global_obj, "cookieStore", cs_inst);
    }
    JS_FreeValue(ctx, cs_inst);
    JS_FreeValue(ctx, cs_ctor);
    JS_FreeValue(ctx, cs_proto);

    // 9. Clipboard + __capsurf_clipboard_instance
    if (g_clipboard_class_id == 0) * = JS_NewClassID(rt, &g_clipboard_class_id);
    let cb_def = JSClassDef{ class_name: "Clipboard", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_clipboard_class_id, &cb_def);
    webidlRegisterDescriptor(g_clipboard_class_id, 0, "Clipboard");
    const cb_proto = JS_NewObject(ctx);
    if (et_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, cb_proto, et_proto);
    webidlDefineMethod(ctx, cb_proto, "readText", qjs_clipboard_read_text, 0);
    webidlDefineMethod(ctx, cb_proto, "writeText", qjs_clipboard_write_text, 1);
    webidlDefineToStringTag(ctx, cb_proto, "Clipboard");
    JS_SetClassProto(ctx, g_clipboard_class_id, JS_DupValue(ctx, cb_proto));
    const cb_ctor = unsafe { JS_NewCFunction2(ctx, qjs_clipboard_ctor, "Clipboard", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, cb_ctor, cb_proto);
    wmInstallGlobalAlias(ctx, global_obj, "Clipboard", cb_ctor);
    const cb_inst = JS_NewObjectClass(ctx, g_clipboard_class_id);
    if (!jsIsException(cb_inst)) {
        const et_ctor2 = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
        if (JS_IsFunction(ctx, et_ctor2)) {
            const r = unsafe { JS_Call(ctx, et_ctor2, cb_inst, 0, @ptrCast(&dummy[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, et_ctor2);
        unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_clipboard_instance", cb_inst, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, cb_ctor);
    JS_FreeValue(ctx, cb_proto);

    // 10. User Interaction Prompts (alert, confirm, prompt, stop) & Window.status
    const alert_fn = unsafe { JS_NewCFunction2(ctx, qjs_window_alert, "alert", 0, JS_CFUNC_generic, 0) };
    wmInstallGlobalAlias(ctx, global_obj, "alert", alert_fn);
    JS_FreeValue(ctx, alert_fn);
    const confirm_fn = unsafe { JS_NewCFunction2(ctx, qjs_window_confirm, "confirm", 0, JS_CFUNC_generic, 0) };
    wmInstallGlobalAlias(ctx, global_obj, "confirm", confirm_fn);
    JS_FreeValue(ctx, confirm_fn);
    const prompt_fn = unsafe { JS_NewCFunction2(ctx, qjs_window_prompt, "prompt", 0, JS_CFUNC_generic, 0) };
    wmInstallGlobalAlias(ctx, global_obj, "prompt", prompt_fn);
    JS_FreeValue(ctx, prompt_fn);
    const stop_fn = unsafe { JS_NewCFunction2(ctx, qjs_window_stop, "stop", 0, JS_CFUNC_generic, 0) };
    wmInstallGlobalAlias(ctx, global_obj, "stop", stop_fn);
    * = unsafe { JS_SetPropertyStr(ctx, global_obj, "__capsurf_raw_stop", JS_DupValue(ctx, stop_fn)) };
    JS_FreeValue(ctx, stop_fn);
    const close_fn = unsafe { JS_NewCFunction2(ctx, qjs_window_close, "close", 0, JS_CFUNC_generic, 0) };
    wmInstallGlobalAlias(ctx, global_obj, "close", close_fn);
    JS_FreeValue(ctx, close_fn);
    const blur_fn = unsafe { JS_NewCFunction2(ctx, qjs_window_blur, "blur", 0, JS_CFUNC_generic, 0) };
    wmInstallGlobalAlias(ctx, global_obj, "blur", blur_fn);
    JS_FreeValue(ctx, blur_fn);
    const print_fn = unsafe { JS_NewCFunction2(ctx, qjs_window_print, "print", 0, JS_CFUNC_generic, 0) };
    wmInstallGlobalAlias(ctx, global_obj, "print", print_fn);
    JS_FreeValue(ctx, print_fn);
    const capture_events_fn = unsafe { JS_NewCFunction2(ctx, qjs_window_capture_events, "captureEvents", 0, JS_CFUNC_generic, 0) };
    wmInstallGlobalAlias(ctx, global_obj, "captureEvents", capture_events_fn);
    JS_FreeValue(ctx, capture_events_fn);
    const release_events_fn = unsafe { JS_NewCFunction2(ctx, qjs_window_release_events, "releaseEvents", 0, JS_CFUNC_generic, 0) };
    wmInstallGlobalAlias(ctx, global_obj, "releaseEvents", release_events_fn);
    JS_FreeValue(ctx, release_events_fn);

    // TrustedHTML minimal WebIDL interface (allows union `(TrustedHTML or DOMString)` checks in idlharness)
    if (g_trusted_html_class_id == 0) * = JS_NewClassID(rt, &g_trusted_html_class_id);
    let th_def = JSClassDef{ class_name: "TrustedHTML", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_trusted_html_class_id, &th_def);
    webidlRegisterDescriptor(g_trusted_html_class_id, 0, "TrustedHTML");
    const th_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, th_proto, "toString", qjs_trusted_html_to_string, 0);
    webidlDefineMethod(ctx, th_proto, "toJSON", qjs_trusted_html_to_string, 0);
    webidlDefineToStringTag(ctx, th_proto, "TrustedHTML");
    JS_SetClassProto(ctx, g_trusted_html_class_id, JS_DupValue(ctx, th_proto));
    const th_ctor = unsafe { JS_NewCFunction2(ctx, qjs_trusted_html_ctor, "TrustedHTML", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, th_ctor, th_proto);
    wmInstallGlobalAlias(ctx, global_obj, "TrustedHTML", th_ctor);
    JS_FreeValue(ctx, th_ctor);
    JS_FreeValue(ctx, th_proto);

    // CloseWatcher (HTML Living Standard, inherits from EventTarget)
    if (g_close_watcher_class_id == 0) * = JS_NewClassID(rt, &g_close_watcher_class_id);
    let cw_def = JSClassDef{ class_name: "CloseWatcher", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_close_watcher_class_id, &cw_def);
    webidlRegisterDescriptor(g_close_watcher_class_id, 0, "CloseWatcher");
    const cw_proto = JS_NewObject(ctx);
    if (et_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, cw_proto, et_proto);
    webidlDefineMethod(ctx, cw_proto, "requestClose", qjs_close_watcher_request_close, 0);
    webidlDefineMethod(ctx, cw_proto, "close", qjs_close_watcher_close, 0);
    webidlDefineMethod(ctx, cw_proto, "destroy", qjs_close_watcher_destroy, 0);
    webidlDefineGetterSetter(ctx, cw_proto, "oncancel", qjs_close_watcher_get_oncancel, qjs_close_watcher_set_oncancel);
    webidlDefineGetterSetter(ctx, cw_proto, "onclose", qjs_close_watcher_get_onclose, qjs_close_watcher_set_onclose);
    webidlDefineToStringTag(ctx, cw_proto, "CloseWatcher");
    JS_SetClassProto(ctx, g_close_watcher_class_id, JS_DupValue(ctx, cw_proto));
    const cw_ctor = unsafe { JS_NewCFunction2(ctx, qjs_close_watcher_ctor, "CloseWatcher", 0, JS_CFUNC_constructor, 0) };
    const et_ctor_cw = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor_cw)) * = JS_SetPrototype(ctx, cw_ctor, et_ctor_cw);
    JS_FreeValue(ctx, et_ctor_cw);
    * = JS_SetConstructor(ctx, cw_ctor, cw_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CloseWatcher", JS_DupValue(ctx, cw_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    JS_FreeValue(ctx, cw_ctor);
    JS_FreeValue(ctx, cw_proto);

    // 10b. Origin (HTML Living Standard)
    if (g_origin_class_id == 0) * = JS_NewClassID(rt, &g_origin_class_id);
    let origin_def = JSClassDef{ class_name: "Origin", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_origin_class_id, &origin_def);
    webidlRegisterDescriptor(g_origin_class_id, 0, "Origin");
    const origin_proto = JS_NewObject(ctx);
    const origin_opaque_atom = unsafe { JS_NewAtom(ctx, "opaque") };
    const origin_opaque_get = unsafe { JS_NewCFunction2(ctx, qjs_origin_get_opaque, "get opaque", 0, JS_CFUNC_generic, 0) };
    * = unsafe { JS_DefinePropertyGetSet(ctx, origin_proto, origin_opaque_atom, origin_opaque_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
    JS_FreeAtom(ctx, origin_opaque_atom);
    webidlDefineMethod(ctx, origin_proto, "isSameOrigin", qjs_origin_is_same_origin, 1);
    webidlDefineMethod(ctx, origin_proto, "isSameSite", qjs_origin_is_same_site, 1);
    webidlDefineToStringTag(ctx, origin_proto, "Origin");
    JS_SetClassProto(ctx, g_origin_class_id, JS_DupValue(ctx, origin_proto));
    const origin_ctor = unsafe { JS_NewCFunction2(ctx, qjs_origin_ctor, "Origin", 0, JS_CFUNC_constructor, 0) };
    webidlDefineMethod(ctx, origin_ctor, "from", qjs_origin_from, 1);
    * = JS_SetConstructor(ctx, origin_ctor, origin_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Origin", JS_DupValue(ctx, origin_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    const win_orig = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
    if (!jsIsUndefined(win_orig) && !jsIsNull(win_orig) && win_orig.tag == JS_TAG_OBJECT && !wmSameObj(win_orig, global_obj)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, win_orig, "Origin", JS_DupValue(ctx, origin_ctor), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    }
    JS_FreeValue(ctx, win_orig);
    JS_FreeValue(ctx, origin_ctor);
    JS_FreeValue(ctx, origin_proto);

    // 10c. NotRestoredReasonDetails (HTML Living Standard, [Exposed=Window])
    if (g_not_restored_reason_details_class_id == 0) * = JS_NewClassID(rt, &g_not_restored_reason_details_class_id);
    let nrrd_def = JSClassDef{ class_name: "NotRestoredReasonDetails", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_not_restored_reason_details_class_id, &nrrd_def);
    webidlRegisterDescriptor(g_not_restored_reason_details_class_id, 0, "NotRestoredReasonDetails");
    const nrrd_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, nrrd_proto, "reason", qjs_not_restored_reason_details_get_reason, null);
    webidlDefineMethod(ctx, nrrd_proto, "toJSON", qjs_not_restored_reason_details_to_json, 0);
    webidlDefineToStringTag(ctx, nrrd_proto, "NotRestoredReasonDetails");
    JS_SetClassProto(ctx, g_not_restored_reason_details_class_id, JS_DupValue(ctx, nrrd_proto));
    const nrrd_ctor = unsafe { JS_NewCFunction2(ctx, qjs_not_restored_reason_details_ctor, "NotRestoredReasonDetails", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, nrrd_ctor, nrrd_proto);
    wmInstallGlobalAlias(ctx, global_obj, "NotRestoredReasonDetails", nrrd_ctor);
    JS_FreeValue(ctx, nrrd_ctor);
    JS_FreeValue(ctx, nrrd_proto);

    // 10d. NotRestoredReasons (HTML Living Standard, [Exposed=Window])
    if (g_not_restored_reasons_class_id == 0) * = JS_NewClassID(rt, &g_not_restored_reasons_class_id);
    let nrr_def = JSClassDef{ class_name: "NotRestoredReasons", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_not_restored_reasons_class_id, &nrr_def);
    webidlRegisterDescriptor(g_not_restored_reasons_class_id, 0, "NotRestoredReasons");
    const nrr_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, nrr_proto, "src", qjs_not_restored_reasons_get_src, null);
    webidlDefineGetterSetter(ctx, nrr_proto, "id", qjs_not_restored_reasons_get_id, null);
    webidlDefineGetterSetter(ctx, nrr_proto, "name", qjs_not_restored_reasons_get_name, null);
    webidlDefineGetterSetter(ctx, nrr_proto, "url", qjs_not_restored_reasons_get_url, null);
    webidlDefineGetterSetter(ctx, nrr_proto, "reasons", qjs_not_restored_reasons_get_reasons, null);
    webidlDefineGetterSetter(ctx, nrr_proto, "children", qjs_not_restored_reasons_get_children, null);
    webidlDefineMethod(ctx, nrr_proto, "toJSON", qjs_not_restored_reasons_to_json, 0);
    webidlDefineToStringTag(ctx, nrr_proto, "NotRestoredReasons");
    JS_SetClassProto(ctx, g_not_restored_reasons_class_id, JS_DupValue(ctx, nrr_proto));
    const nrr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_not_restored_reasons_ctor, "NotRestoredReasons", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, nrr_ctor, nrr_proto);
    wmInstallGlobalAlias(ctx, global_obj, "NotRestoredReasons", nrr_ctor);
    JS_FreeValue(ctx, nrr_ctor);
    JS_FreeValue(ctx, nrr_proto);

    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_window_status", jsNewString(ctx, ""), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    const st_atom = unsafe { JS_NewAtom(ctx, "status") };
    const st_get = unsafe { JS_NewCFunction2(ctx, qjs_window_get_status, "get status", 0, JS_CFUNC_generic, 0) };
    const st_set = unsafe { JS_NewCFunction2(ctx, qjs_window_set_status, "set status", 1, JS_CFUNC_generic, 0) };
    * = unsafe { JS_DefinePropertyGetSet(ctx, global_obj, st_atom, st_get, st_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
    const win_st = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
    if (!jsIsUndefined(win_st) && !jsIsNull(win_st) && win_st.tag == JS_TAG_OBJECT && !wmSameObj(win_st, global_obj)) {
        const st_get_w = unsafe { JS_NewCFunction2(ctx, qjs_window_get_status, "get status", 0, JS_CFUNC_generic, 0) };
        const st_set_w = unsafe { JS_NewCFunction2(ctx, qjs_window_set_status, "set status", 1, JS_CFUNC_generic, 0) };
        * = unsafe { JS_DefinePropertyGetSet(ctx, win_st, st_atom, st_get_w, st_set_w, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
    }
    JS_FreeValue(ctx, win_st);
    JS_FreeAtom(ctx, st_atom);

    const cl_atom = unsafe { JS_NewAtom(ctx, "closed") };
    const cl_get = unsafe { JS_NewCFunction2(ctx, qjs_window_get_closed, "get closed", 0, JS_CFUNC_generic, 0) };
    * = unsafe { JS_DefinePropertyGetSet(ctx, global_obj, cl_atom, cl_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
    const win_cl = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
    if (!jsIsUndefined(win_cl) && !jsIsNull(win_cl) && win_cl.tag == JS_TAG_OBJECT && !wmSameObj(win_cl, global_obj)) {
        const cl_get_w = unsafe { JS_NewCFunction2(ctx, qjs_window_get_closed, "get closed", 0, JS_CFUNC_generic, 0) };
        * = unsafe { JS_DefinePropertyGetSet(ctx, win_cl, cl_atom, cl_get_w, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
    }
    JS_FreeValue(ctx, win_cl);
    JS_FreeAtom(ctx, cl_atom);

    const oac_atom = unsafe { JS_NewAtom(ctx, "originAgentCluster") };
    const oac_get = unsafe { JS_NewCFunction2(ctx, qjs_window_get_origin_agent_cluster, "get originAgentCluster", 0, JS_CFUNC_generic, 0) };
    * = unsafe { JS_DefinePropertyGetSet(ctx, global_obj, oac_atom, oac_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
    const win_oac = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
    if (!jsIsUndefined(win_oac) && !jsIsNull(win_oac) && win_oac.tag == JS_TAG_OBJECT && !wmSameObj(win_oac, global_obj)) {
        const oac_get_w = unsafe { JS_NewCFunction2(ctx, qjs_window_get_origin_agent_cluster, "get originAgentCluster", 0, JS_CFUNC_generic, 0) };
        * = unsafe { JS_DefinePropertyGetSet(ctx, win_oac, oac_atom, oac_get_w, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) };
    }
    JS_FreeValue(ctx, win_oac);
    JS_FreeAtom(ctx, oac_atom);

    // 11. CDP Runtime.addBinding & Runtime.bindingCalled queue
    const bq = JS_NewArray(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, global_obj, "__capsurf_binding_queue", bq) };
    webidlDefineMethod(ctx, global_obj, "__capsurf_call_binding", qjs_call_binding, 2);
    webidlDefineMethod(ctx, global_obj, "__capsurf_drain_bindings", qjs_drain_bindings, 0);
    webidlDefineMethod(ctx, global_obj, "__capsurf_install_window_misc_tail", qjs_install_window_misc_tail, 0);
}

@c fn qjs_window_get_closed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wmCheckGlobalThis(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(false);
}

@c fn qjs_window_get_origin_agent_cluster(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wmCheckGlobalThis(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(false);
}

@c fn qjs_window_get_status(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!wmCheckGlobalThis(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const v = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_window_status") };
    if (v.tag == JS_TAG_STRING) return v;
    JS_FreeValue(ctx, v);
    return jsNewString(ctx, "");
}

@c fn qjs_window_set_status(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!wmCheckGlobalThis(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, val, 0);
    if (sptr == null) return jsException();
    defer JS_FreeCString(ctx, sptr);
    const s = unsafe { sptr.?[0..slen] };
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    unsafe { * = JS_DefinePropertyValueStr(ctx, g, "__capsurf_window_status", jsNewString(ctx, s), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
    return jsUndefined();
}

fn wmIsHeadlessNonBlockingDialog(ctx: *JSContext, g: JSValue): bool {
    const dis = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_dialog_disabled") };
    const is_dis = dis.tag == 1 && jsToBool(ctx, dis);
    JS_FreeValue(ctx, dis);
    if (is_dis) return true;
    const testing_v = unsafe { JS_GetPropertyStr(ctx, g, "testing") };
    defer JS_FreeValue(ctx, testing_v);
    if (testing_v.tag == JS_TAG_OBJECT && !jsIsNull(testing_v)) {
        const aok = unsafe { JS_GetPropertyStr(ctx, testing_v, "assertOk") };
        const has_aok = JS_IsFunction(ctx, aok);
        JS_FreeValue(ctx, aok);
        if (has_aok) return true;
    }
    return false;
}

fn wmCallDialogOpen(ctx: *JSContext, kind: [*:0]const u8, msg_val: JSValue, def_val: JSValue, has_def: bool): (JSValue)? {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (wmIsHeadlessNonBlockingDialog(ctx, g)) return null;
    const open_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_dialog_open") };
    defer JS_FreeValue(ctx, open_fn);
    if (!JS_IsFunction(ctx, open_fn)) return null;
    const alloc = std.heap.c_allocator;
    const msg_s = if (jsIsUndefined(msg_val)) unsafe { alloc.dupe(u8, "") } catch unreachable else csToSlice(ctx, alloc, msg_val);
    defer unsafe { alloc.free(msg_s); }
    const def_s = if (!has_def || jsIsUndefined(def_val)) unsafe { alloc.dupe(u8, "") } catch unreachable else csToSlice(ctx, alloc, def_val);
    defer unsafe { alloc.free(def_s); }
    let args: [3]JSValue = [jsNewString(ctx, std.mem.span(kind)), jsNewString(ctx, msg_s), jsNewString(ctx, def_s)];
    const r = unsafe { JS_Call(ctx, open_fn, g, 3, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[0]);
    JS_FreeValue(ctx, args[1]);
    JS_FreeValue(ctx, args[2]);
    return r;
}

@c fn qjs_window_alert(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const msg_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (r := wmCallDialogOpen(ctx, "alert", msg_v, jsUndefined(), false)) {
        if (jsIsException(r)) return r;
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_window_confirm(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const msg_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (r := wmCallDialogOpen(ctx, "confirm", msg_v, jsUndefined(), false)) {
        if (jsIsException(r)) return r;
        const b = jsToBool(ctx, r);
        JS_FreeValue(ctx, r);
        return jsBool(b);
    }
    return jsBool(false);
}

@c fn qjs_window_prompt(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const msg_v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const def_v = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    if (r := wmCallDialogOpen(ctx, "prompt", msg_v, def_v, argc >= 2)) {
        return r;
    }
    return jsNull();
}

@c fn qjs_window_stop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!wmCheckGlobalThis(ctx, this_val)) {
        if (this_val.tag == JS_TAG_OBJECT) {
            const p_nav = unsafe { JS_GetPropertyStr(ctx, this_val, "navigation") };
            if (!jsIsException(p_nav) && p_nav.tag == JS_TAG_OBJECT) {
                if (webidlCheckBrand(ctx, p_nav, g_navigation_class_id) != null) {
                    * = unsafe { JS_SetPropertyStr(ctx, this_val, "__capsurf_pending_navigation", jsNewString(ctx, "")) };
                    * = unsafe { JS_SetPropertyStr(ctx, this_val, "__capsurf_window_stopped", jsBool(true)) };
                    navAbortOngoing(ctx, p_nav);
                    JS_FreeValue(ctx, p_nav);
                    return jsUndefined();
                }
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else if (jsIsException(p_nav)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
            JS_FreeValue(ctx, p_nav);
        }
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    * = unsafe { JS_SetPropertyStr(ctx, g, "__capsurf_pending_navigation", jsNewString(ctx, "")) };
    * = unsafe { JS_SetPropertyStr(ctx, g, "__capsurf_window_stopped", jsBool(true)) };
    const nav_obj = unsafe { JS_GetPropertyStr(ctx, g, "navigation") };
    if (!jsIsException(nav_obj) && nav_obj.tag == JS_TAG_OBJECT) {
        navAbortOngoing(ctx, nav_obj);
    } else if (jsIsException(nav_obj)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, nav_obj);
    return jsUndefined();
}

@c fn qjs_window_close(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!wmCheckGlobalThis(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsUndefined();
}

fn wmDispatchWindowFocusEvent(ctx: *JSContext, global: JSValue, target: JSValue, ev_name: []const u8) {
    let ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "FocusEvent") };
    if (!JS_IsFunction(ctx, ev_ctor)) {
        JS_FreeValue(ctx, ev_ctor);
        ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    }
    defer JS_FreeValue(ctx, ev_ctor);
    if (!JS_IsFunction(ctx, ev_ctor)) return;

    const init_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(false));
        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false));
    }
    let ctor_args: [2]JSValue = [jsNewString(ctx, ev_name), init_obj];
    const ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&ctor_args[0])) };
    JS_FreeValue(ctx, ctor_args[0]);
    JS_FreeValue(ctx, ctor_args[1]);
    if (jsIsException(ev)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    defer JS_FreeValue(ctx, ev);

    const dispatch_fn = unsafe { JS_GetPropertyStr(ctx, target, "dispatchEvent") };
    defer JS_FreeValue(ctx, dispatch_fn);
    if (!JS_IsFunction(ctx, dispatch_fn)) return;
    let dargs: [1]JSValue = [ev];
    const r = unsafe { JS_Call(ctx, dispatch_fn, target, 1, @ptrCast(&dargs[0])) };
    if (jsIsException(r)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    JS_FreeValue(ctx, r);
}

@c fn qjs_window_blur(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!wmCheckGlobalThis(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const target = if (jsIsNull(this_val) || jsIsUndefined(this_val)) g else this_val;
    wmDispatchWindowFocusEvent(ctx, g, target, "blur");
    return jsUndefined();
}

@c fn qjs_window_print(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!wmCheckGlobalThis(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsUndefined();
}

@c fn qjs_window_capture_events(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!wmCheckGlobalThis(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsUndefined();
}

@c fn qjs_window_release_events(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!wmCheckGlobalThis(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsUndefined();
}

@c fn qjs_call_binding(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let q = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_binding_queue") };
    if (!JS_IsArray(q)) {
        JS_FreeValue(ctx, q);
        q = JS_NewArray(ctx);
        * = unsafe { JS_SetPropertyStr(ctx, g, "__capsurf_binding_queue", JS_DupValue(ctx, q)) };
    }
    defer JS_FreeValue(ctx, q);
    const alloc = std.heap.c_allocator;
    const n_s = if (argc >= 1) csToSlice(ctx, alloc, unsafe { argv[0] }) else unsafe { alloc.dupe(u8, "undefined") } catch unreachable;
    defer unsafe { alloc.free(n_s); }
    const p_s = if (argc >= 2) csToSlice(ctx, alloc, unsafe { argv[1] }) else unsafe { alloc.dupe(u8, "undefined") } catch unreachable;
    defer unsafe { alloc.free(p_s); }
    const item = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, item, "name", jsNewString(ctx, n_s)) };
    * = unsafe { JS_SetPropertyStr(ctx, item, "payload", jsNewString(ctx, p_s)) };
    const push_fn = unsafe { JS_GetPropertyStr(ctx, q, "push") };
    if (JS_IsFunction(ctx, push_fn)) {
        let pargs: [1]JSValue = [item];
        const r = unsafe { JS_Call(ctx, push_fn, q, 1, @ptrCast(&pargs[0])) };
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, push_fn);
    JS_FreeValue(ctx, item);
    return jsUndefined();
}

@c fn qjs_drain_bindings(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const q = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_binding_queue") };
    defer JS_FreeValue(ctx, q);
    * = unsafe { JS_SetPropertyStr(ctx, g, "__capsurf_binding_queue", JS_NewArray(ctx)) };
    if (!JS_IsArray(q)) return jsNewString(ctx, "[]");
    const len_v = unsafe { JS_GetPropertyStr(ctx, q, "length") };
    let qlen: i32 = 0;
    * = JS_ToInt32(ctx, &qlen, len_v);
    JS_FreeValue(ctx, len_v);
    if (qlen <= 0) return jsNewString(ctx, "[]");
    const json_obj = unsafe { JS_GetPropertyStr(ctx, g, "JSON") };
    defer JS_FreeValue(ctx, json_obj);
    const str_fn = unsafe { JS_GetPropertyStr(ctx, json_obj, "stringify") };
    defer JS_FreeValue(ctx, str_fn);
    if (JS_IsFunction(ctx, str_fn)) {
        let jargs: [1]JSValue = [q];
        const r = unsafe { JS_Call(ctx, str_fn, json_obj, 1, @ptrCast(&jargs[0])) };
        if (!jsIsException(r)) return r;
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    return jsNewString(ctx, "[]");
}

@c fn qjs_clipboard_ctor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_clipboard_read_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (jsIsException(p)) return p;
    const g = JS_GetGlobalObject(ctx);
    const de_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMException") };
    let err_obj = jsUndefined();
    if (JS_IsFunction(ctx, de_ctor)) {
        let args: [2]JSValue = [jsNewString(ctx, "Read permission denied."), jsNewString(ctx, "NotAllowedError")];
        err_obj = unsafe { JS_CallConstructor(ctx, de_ctor, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
    } else {
        err_obj = jsNewString(ctx, "Read permission denied.");
    }
    JS_FreeValue(ctx, de_ctor);
    JS_FreeValue(ctx, g);
    let rargs: [1]JSValue = [err_obj];
    const rr = unsafe { JS_Call(ctx, rf[1], jsUndefined(), 1, @ptrCast(&rargs[0])) };
    JS_FreeValue(ctx, rr);
    JS_FreeValue(ctx, err_obj);
    JS_FreeValue(ctx, rf[0]);
    JS_FreeValue(ctx, rf[1]);
    return p;
}

@c fn qjs_clipboard_write_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        return csRejectTypeError(ctx, "Failed to execute 'writeText' on 'Clipboard': 1 argument required, but only 0 present.");
    }
    const alloc = std.heap.c_allocator;
    const s = csToSlice(ctx, alloc, unsafe { argv[0] });
    defer unsafe { alloc.free(s); }
    const g = JS_GetGlobalObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, g, "__capsurf_clipboard_text", jsNewString(ctx, s)) };
    JS_FreeValue(ctx, g);
    return csResolveValue(ctx, jsUndefined());
}

// ============================================================================
// CookieStore Implementation
// ============================================================================

struct CookieEntry {
    name: []u8;
    value: []u8;
    domain: ([]u8)?;
    path: []u8;
    expires: f64;
    has_expires: bool;
    same_site: []u8;
    partitioned: bool;
    secure: bool;
}

struct CookieStoreData {
    entries: ManagedVec<CookieEntry>;
    onchange: JSValue;
    onchange_wrapper: JSValue;
}

fn csFreeEntry(alloc: std.mem.Allocator, e: *CookieEntry) {
    // CookieEntry slices are heap-owned by CookieStoreData (freed on remove/finalizer).
    unsafe {
        alloc.free(e.name);
        alloc.free(e.value);
        if (d := e.domain) alloc.free(d);
        alloc.free(e.path);
        alloc.free(e.same_site);
    }
}

fn csToSlice(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []u8 {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return unsafe { alloc.dupe(u8, "") } catch unreachable;
    defer JS_FreeCString(ctx, ptr);
    const out = unsafe { alloc.alloc(u8, len) } catch return unsafe { alloc.dupe(u8, "") } catch unreachable;
    unsafe { @memcpy(out, ptr.?[0..len]); }
    return out;
}

fn csEntryToJS(ctx: *JSContext, e: CookieEntry, include_val: bool): JSValue {
    const obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, obj, "name", jsNewString(ctx, e.name)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "value", if (include_val) jsNewString(ctx, e.value) else jsUndefined()) };
    if (d := e.domain) {
        * = unsafe { JS_SetPropertyStr(ctx, obj, "domain", jsNewString(ctx, d)) };
    } else {
        * = unsafe { JS_SetPropertyStr(ctx, obj, "domain", jsNull()) };
    }
    * = unsafe { JS_SetPropertyStr(ctx, obj, "path", jsNewString(ctx, e.path)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "expires", if (e.has_expires) jsFloat(e.expires) else jsNull()) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "sameSite", jsNewString(ctx, e.same_site)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "partitioned", jsBool(e.partitioned)) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "secure", jsBool(e.secure)) };
    return obj;
}

fn csRejectTypeError(ctx: *JSContext, msg: [*:0]const u8): JSValue {
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (jsIsException(p)) return p;
    const g = JS_GetGlobalObject(ctx);
    const te_ctor = unsafe { JS_GetPropertyStr(ctx, g, "TypeError") };
    let e_val = jsNewString(ctx, std.mem.span(msg));
    if (JS_IsFunction(ctx, te_ctor)) {
        let margs: [1]JSValue = [e_val];
        const err_obj = unsafe { JS_CallConstructor(ctx, te_ctor, 1, @ptrCast(&margs[0])) };
        JS_FreeValue(ctx, e_val);
        e_val = err_obj;
    }
    JS_FreeValue(ctx, te_ctor);
    JS_FreeValue(ctx, g);
    let rargs: [1]JSValue = [e_val];
    const rr = unsafe { JS_Call(ctx, rf[1], jsUndefined(), 1, @ptrCast(&rargs[0])) };
    JS_FreeValue(ctx, rr);
    JS_FreeValue(ctx, e_val);
    JS_FreeValue(ctx, rf[0]);
    JS_FreeValue(ctx, rf[1]);
    return p;
}

fn csResolveValue(ctx: *JSContext, val: JSValue): JSValue {
    let rf: [2]JSValue = [jsUndefined(), jsUndefined()];
    const p = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&rf[0])) };
    if (jsIsException(p)) return p;
    let rargs: [1]JSValue = [val];
    const rr = unsafe { JS_Call(ctx, rf[0], jsUndefined(), 1, @ptrCast(&rargs[0])) };
    JS_FreeValue(ctx, rr);
    JS_FreeValue(ctx, rf[0]);
    JS_FreeValue(ctx, rf[1]);
    return p;
}

@c fn qjs_cookie_store_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_cookie_store_class_id)) {
        let d = unsafe { @as(*CookieStoreData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        let i: usize = 0;
        while (i < d.entries.items.len) : (i += 1) {
            csFreeEntry(alloc, &d.entries.items[i]);
        }
        d.entries.deinit();
        JS_FreeValueRT(rt, d.onchange);
        JS_FreeValueRT(rt, d.onchange_wrapper);
        // QuickJS GC finalizer releases opaque CookieStoreData.
        unsafe { alloc.destroy(d); }
    }
}

@c fn qjs_cookie_store_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_cookie_store_class_id)) {
        const d = unsafe { @as(*CookieStoreData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.onchange, mark_func);
        JS_MarkValue(rt, d.onchange_wrapper, mark_func);
    }
}

@c fn qjs_cookie_store_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    * = new_target;
    const obj = JS_NewObjectClass(ctx, g_cookie_store_class_id);
    if (jsIsException(obj)) return obj;
    const g = JS_GetGlobalObject(ctx);
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, g, "EventTarget") };
    if (JS_IsFunction(ctx, et_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, et_ctor, obj, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, et_ctor);
    JS_FreeValue(ctx, g);
    // QuickJS opaque state object; released in qjs_cookie_store_finalizer.
    let d = unsafe { std.heap.c_allocator.create(CookieStoreData) } catch return jsException();
    d.* = CookieStoreData{ entries: ManagedVec<CookieEntry>.init(std.heap.c_allocator), onchange: jsNull(), onchange_wrapper: jsNull() };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(d)) };
    return obj;
}

@c fn qjs_cs_onchange_wrapper_fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const fn_val = unsafe { func_data[0] };
    if (JS_IsFunction(ctx, fn_val)) {
        return unsafe { JS_Call(ctx, fn_val, this_val, argc, argv) };
    }
    return jsUndefined();
}

@c fn qjs_cs_get_onchange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = JS_GetOpaque(this_val, g_cookie_store_class_id) orelse return jsNull();
    const d = unsafe { @as(*CookieStoreData, @ptrCast(ptr)) };
    return JS_DupValue(ctx, d.onchange);
}

@c fn qjs_cs_set_onchange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_cookie_store_class_id) orelse return jsUndefined();
    let d = unsafe { @as(*CookieStoreData, @ptrCast(ptr)) };
    if (!jsIsNull(d.onchange_wrapper) && !jsIsUndefined(d.onchange_wrapper)) {
        const rem = unsafe { JS_GetPropertyStr(ctx, this_val, "removeEventListener") };
        if (JS_IsFunction(ctx, rem)) {
            let args: [2]JSValue = [jsNewString(ctx, "change"), d.onchange_wrapper];
            const r = unsafe { JS_Call(ctx, rem, this_val, 2, @ptrCast(&args[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, args[0]);
        }
        JS_FreeValue(ctx, rem);
        JS_FreeValue(ctx, d.onchange_wrapper);
        d.onchange_wrapper = jsNull();
    }
    JS_FreeValue(ctx, d.onchange);
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    if (JS_IsFunction(ctx, v)) {
        d.onchange = JS_DupValue(ctx, v);
        let fd: [1]JSValue = [v];
        const wrap = unsafe { JS_NewCFunctionData2(ctx, qjs_cs_onchange_wrapper_fn, "onchange", 1, 0, 1, @ptrCast(&fd[0])) };
        d.onchange_wrapper = wrap;
        const add = unsafe { JS_GetPropertyStr(ctx, this_val, "addEventListener") };
        if (JS_IsFunction(ctx, add)) {
            let args: [2]JSValue = [jsNewString(ctx, "change"), wrap];
            const r = unsafe { JS_Call(ctx, add, this_val, 2, @ptrCast(&args[0])) };
            if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, args[0]);
        }
        JS_FreeValue(ctx, add);
    } else {
        d.onchange = jsNull();
    }
    return jsUndefined();
}

fn csExtractNameOpt(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): ([]u8)? {
    if (val.tag == JS_TAG_OBJECT) {
        const nv = unsafe { JS_GetPropertyStr(ctx, val, "name") };
        defer JS_FreeValue(ctx, nv);
        if (jsIsUndefined(nv) || jsIsNull(nv)) return null;
        return csToSlice(ctx, alloc, nv);
    }
    if (jsIsUndefined(val) || jsIsNull(val)) return null;
    return csToSlice(ctx, alloc, val);
}

@c fn qjs_cs_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1 || jsIsUndefined(unsafe { argv[0] })) {
        return csRejectTypeError(ctx, "Failed to execute 'get' on 'CookieStore': 1 argument required.");
    }
    const ptr = JS_GetOpaque(this_val, g_cookie_store_class_id) orelse return csResolveValue(ctx, jsNull());
    let d = unsafe { @as(*CookieStoreData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const name = csExtractNameOpt(ctx, alloc, unsafe { argv[0] }) orelse return csResolveValue(ctx, jsNull());
    defer unsafe { alloc.free(name); }
    if (name.len == 0) return csResolveValue(ctx, jsNull());

    const now = @as(f64, @floatFromInt(getHostMilliTimestamp()));
    let i: usize = 0;
    while (i < d.entries.items.len) : (i += 1) {
        if (std.mem.eql(u8, d.entries.items[i].name, name)) {
            if (d.entries.items[i].has_expires && d.entries.items[i].expires <= now) {
                if (rem_val := d.entries.orderedRemove(i)) {
                    let rem = rem_val;
                    csFreeEntry(alloc, &rem);
                }
                return csResolveValue(ctx, jsNull());
            }
            const js_obj = csEntryToJS(ctx, d.entries.items[i], true);
            const res = csResolveValue(ctx, js_obj);
            JS_FreeValue(ctx, js_obj);
            return res;
        }
    }
    return csResolveValue(ctx, jsNull());
}

@c fn qjs_cs_get_all(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_cookie_store_class_id) orelse {
        const arr = JS_NewArray(ctx);
        defer JS_FreeValue(ctx, arr);
        return csResolveValue(ctx, arr);
    };
    let d = unsafe { @as(*CookieStoreData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const name_opt = if (argc >= 1) csExtractNameOpt(ctx, alloc, unsafe { argv[0] }) else null;
    defer if (n := name_opt) unsafe { alloc.free(n); }

    const now = @as(f64, @floatFromInt(getHostMilliTimestamp()));
    const out = JS_NewArray(ctx);
    let out_idx: u32 = 0;
    let i: usize = 0;
    while (i < d.entries.items.len) {
        if (d.entries.items[i].has_expires && d.entries.items[i].expires <= now) {
            if (rem_val := d.entries.orderedRemove(i)) {
                let rem = rem_val;
                csFreeEntry(alloc, &rem);
            }
            continue;
        }
        const is_match = if (n := name_opt) (n.len == 0 || std.mem.eql(u8, d.entries.items[i].name, n)) else true;
        if (is_match) {
            * = unsafe { JS_SetPropertyUint32(ctx, out, out_idx, csEntryToJS(ctx, d.entries.items[i], true)) };
            out_idx += 1;
        }
        i += 1;
    }
    const res = csResolveValue(ctx, out);
    JS_FreeValue(ctx, out);
    return res;
}

@c fn qjs_cs_dispatch_change_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const cs_obj = unsafe { func_data[0] };
    const evt = unsafe { func_data[1] };
    const disp = unsafe { JS_GetPropertyStr(ctx, cs_obj, "dispatchEvent") };
    if (JS_IsFunction(ctx, disp)) {
        let args: [1]JSValue = [evt];
        const r = unsafe { JS_Call(ctx, disp, cs_obj, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, disp);
    return jsUndefined();
}

fn csScheduleChangeEvent(ctx: *JSContext, cs_obj: JSValue, changed_arr: JSValue, deleted_arr: JSValue) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const cce_ctor = unsafe { JS_GetPropertyStr(ctx, g, "CookieChangeEvent") };
    defer JS_FreeValue(ctx, cce_ctor);
    if (!JS_IsFunction(ctx, cce_ctor)) return;
    const init_obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "changed", JS_DupValue(ctx, changed_arr)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "deleted", JS_DupValue(ctx, deleted_arr)) };
    let args: [2]JSValue = [jsNewString(ctx, "change"), init_obj];
    const evt = unsafe { JS_CallConstructor(ctx, cce_ctor, 2, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, args[0]);
    JS_FreeValue(ctx, init_obj);
    if (jsIsException(evt)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    defer JS_FreeValue(ctx, evt);

    const qmt = unsafe { JS_GetPropertyStr(ctx, g, "queueMicrotask") };
    defer JS_FreeValue(ctx, qmt);
    if (JS_IsFunction(ctx, qmt)) {
        let fd: [2]JSValue = [cs_obj, evt];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_cs_dispatch_change_cb, "csChange", 0, 0, 2, @ptrCast(&fd[0])) };
        let qargs: [1]JSValue = [cb];
        const r = unsafe { JS_Call(ctx, qmt, jsUndefined(), 1, @ptrCast(&qargs[0])) };
        if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx));
        JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, cb);
    }
}

@c fn qjs_cs_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_cookie_store_class_id) orelse return csResolveValue(ctx, jsUndefined());
    let d = unsafe { @as(*CookieStoreData, @ptrCast(ptr)) };
    const arg0 = wmGetArg(argc, argv, 0);
    if (arg0.tag != JS_TAG_OBJECT && argc < 2) {
        return csRejectTypeError(ctx, "Failed to execute 'set' on 'CookieStore': 2 arguments required when passing a string name.");
    }
    const alloc = std.heap.c_allocator;
    let name: []u8 = undefined;
    let value: []u8 = undefined;
    let domain: ([]u8)? = null;
    let path: []u8 = unsafe { alloc.dupe(u8, "/") } catch unreachable;
    let same_site: []u8 = unsafe { alloc.dupe(u8, "strict") } catch unreachable;
    let has_expires = false;
    let expires: f64 = 0.0;
    let partitioned = false;

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sec_v = unsafe { JS_GetPropertyStr(ctx, g, "isSecureContext") };
    let secure = jsToBool(ctx, sec_v);
    JS_FreeValue(ctx, sec_v);

    if (arg0.tag == JS_TAG_OBJECT) {
        const ma_v = unsafe { JS_GetPropertyStr(ctx, arg0, "maxAge") };
        const ex_v = unsafe { JS_GetPropertyStr(ctx, arg0, "expires") };
        const has_ma = !jsIsUndefined(ma_v) && !jsIsNull(ma_v);
        const has_ex = !jsIsUndefined(ex_v) && !jsIsNull(ex_v);
        if (has_ma && has_ex) {
            JS_FreeValue(ctx, ma_v);
            JS_FreeValue(ctx, ex_v);
            unsafe {
                alloc.free(path);
                alloc.free(same_site);
            }
            return csRejectTypeError(ctx, "Failed to execute 'set' on 'CookieStore': Cannot specify both 'maxAge' and 'expires'.");
        }
        const nv = unsafe { JS_GetPropertyStr(ctx, arg0, "name") };
        name = if (!jsIsUndefined(nv) && !jsIsNull(nv)) csToSlice(ctx, alloc, nv) else unsafe { alloc.dupe(u8, "") } catch unreachable;
        JS_FreeValue(ctx, nv);
        const vv = unsafe { JS_GetPropertyStr(ctx, arg0, "value") };
        value = if (!jsIsUndefined(vv) && !jsIsNull(vv)) csToSlice(ctx, alloc, vv) else unsafe { alloc.dupe(u8, "") } catch unreachable;
        JS_FreeValue(ctx, vv);

        if (has_ma) {
            let ma: f64 = 0.0;
            * = JS_ToFloat64(ctx, &ma, ma_v);
            JS_FreeValue(ctx, ma_v);
            JS_FreeValue(ctx, ex_v);
            if (std.math.isNan(ma) || std.math.isInf(ma) || ma <= 0.0) {
                let i: usize = 0;
                while (i < d.entries.items.len) : (i += 1) {
                    if (std.mem.eql(u8, d.entries.items[i].name, name)) {
                        if (rem_val := d.entries.orderedRemove(i)) {
                            let rem = rem_val;
                            csFreeEntry(alloc, &rem);
                        }
                        break;
                    }
                }
                unsafe {
                    alloc.free(name);
                    alloc.free(value);
                    alloc.free(path);
                    alloc.free(same_site);
                }
                return csResolveValue(ctx, jsUndefined());
            }
            has_expires = true;
            expires = @as(f64, @floatFromInt(getHostMilliTimestamp())) + ma * 1000.0;
        } else {
            JS_FreeValue(ctx, ma_v);
            if (has_ex) {
                * = JS_ToFloat64(ctx, &expires, ex_v);
                has_expires = true;
            }
            JS_FreeValue(ctx, ex_v);
        }

        const dv = unsafe { JS_GetPropertyStr(ctx, arg0, "domain") };
        if (!jsIsUndefined(dv) && !jsIsNull(dv)) domain = csToSlice(ctx, alloc, dv);
        JS_FreeValue(ctx, dv);

        const pv = unsafe { JS_GetPropertyStr(ctx, arg0, "path") };
        if (!jsIsUndefined(pv) && !jsIsNull(pv)) {
            unsafe { alloc.free(path); }
            path = csToSlice(ctx, alloc, pv);
        }
        JS_FreeValue(ctx, pv);

        const ssv = unsafe { JS_GetPropertyStr(ctx, arg0, "sameSite") };
        if (!jsIsUndefined(ssv) && !jsIsNull(ssv)) {
            unsafe { alloc.free(same_site); }
            same_site = csToSlice(ctx, alloc, ssv);
        }
        JS_FreeValue(ctx, ssv);

        const partv = unsafe { JS_GetPropertyStr(ctx, arg0, "partitioned") };
        partitioned = jsToBool(ctx, partv);
        JS_FreeValue(ctx, partv);

        const sec_opt = unsafe { JS_GetPropertyStr(ctx, arg0, "secure") };
        if (!jsIsUndefined(sec_opt)) secure = jsToBool(ctx, sec_opt);
        JS_FreeValue(ctx, sec_opt);
    } else {
        name = csToSlice(ctx, alloc, arg0);
        const arg1 = wmGetArg(argc, argv, 1);
        value = if (!jsIsUndefined(arg1) && !jsIsNull(arg1)) csToSlice(ctx, alloc, arg1) else unsafe { alloc.dupe(u8, "") } catch unreachable;
    }

    const entry = CookieEntry{
        name: name,
        value: value,
        domain: domain,
        path: path,
        expires: expires,
        has_expires: has_expires,
        same_site: same_site,
        partitioned: partitioned,
        secure: secure,
    };

    let replaced = false;
    let i: usize = 0;
    while (i < d.entries.items.len) : (i += 1) {
        if (std.mem.eql(u8, d.entries.items[i].name, entry.name)) {
            csFreeEntry(alloc, &d.entries.items[i]);
            d.entries.items[i] = entry;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        d.entries.push(entry) catch {};
    }

    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    if (doc.tag == JS_TAG_OBJECT) {
        let cookie_line = OwnedBytes.init(alloc);
        cookie_line.appendFmt("{s}={s}", .{ entry.name, entry.value }) catch {};
        if (cookie_line.len > 0) {
            * = unsafe { JS_SetPropertyStr(ctx, doc, "cookie", jsNewString(ctx, cookie_line.asSlice())) };
        }
    }
    JS_FreeValue(ctx, doc);

    const ch_arr = JS_NewArray(ctx);
    const del_arr = JS_NewArray(ctx);
    * = unsafe { JS_SetPropertyUint32(ctx, ch_arr, 0, csEntryToJS(ctx, entry, true)) };
    csScheduleChangeEvent(ctx, this_val, ch_arr, del_arr);
    JS_FreeValue(ctx, ch_arr);
    JS_FreeValue(ctx, del_arr);

    return csResolveValue(ctx, jsUndefined());
}

@c fn qjs_cs_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_cookie_store_class_id) orelse return csResolveValue(ctx, jsUndefined());
    let d = unsafe { @as(*CookieStoreData, @ptrCast(ptr)) };
    const alloc = std.heap.c_allocator;
    const name = if (argc >= 1) (csExtractNameOpt(ctx, alloc, unsafe { argv[0] }) orelse unsafe { alloc.dupe(u8, "") } catch unreachable) else unsafe { alloc.dupe(u8, "") } catch unreachable;
    defer unsafe { alloc.free(name); }

    let i: usize = 0;
    while (i < d.entries.items.len) : (i += 1) {
        if (std.mem.eql(u8, d.entries.items[i].name, name)) {
            if (rem_val := d.entries.orderedRemove(i)) {
                let rem = rem_val;
                const ch_arr = JS_NewArray(ctx);
                const del_arr = JS_NewArray(ctx);
                * = unsafe { JS_SetPropertyUint32(ctx, del_arr, 0, csEntryToJS(ctx, rem, false)) };
                csScheduleChangeEvent(ctx, this_val, ch_arr, del_arr);
                JS_FreeValue(ctx, ch_arr);
                JS_FreeValue(ctx, del_arr);
                csFreeEntry(alloc, &rem);
            }
            break;
        }
    }
    return csResolveValue(ctx, jsUndefined());
}

// ============================================================================
// Window Misc Tail (kitesurf.internals, nodeName conformance, innerHTML script marking)
// ============================================================================

@c fn qjs_ks_noop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsUndefined();
}

@c fn qjs_ks_zero(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsInt(0);
}

@c fn qjs_ks_fonts_ready(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return csResolveValue(ctx, jsUndefined());
}

@c fn qjs_node_name_el(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt == 3) return jsNewString(ctx, "#text");
    if (nt == 8) return jsNewString(ctx, "#comment");
    if (nt == 11) return jsNewString(ctx, "#document-fragment");
    if (nt == 9) return jsNewString(ctx, "#document");
    const tn = unsafe { JS_GetPropertyStr(ctx, this_val, "tagName") };
    if (jsIsUndefined(tn) || jsIsNull(tn)) {
        JS_FreeValue(ctx, tn);
        return jsNewString(ctx, "");
    }
    return tn;
}

@c fn qjs_node_name_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (this_val.tag != JS_TAG_OBJECT || jsIsNull(this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        return jsException();
    }
    let nt: i32 = 0;
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v) || JS_ToInt32(ctx, &nt, nt_v) < 0 || nt < 1 || nt > 12) {
        JS_FreeValue(ctx, nt_v);
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    JS_FreeValue(ctx, nt_v);
    if (nt == 3) return jsNewString(ctx, "#text");
    if (nt == 8) return jsNewString(ctx, "#comment");
    if (nt == 11) return jsNewString(ctx, "#document-fragment");
    if (nt == 9) return jsNewString(ctx, "#document");
    if (nt == 4) return jsNewString(ctx, "#cdata-section");
    if (nt == 7) {
        const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "target") };
        if (jsIsUndefined(tv) || jsIsNull(tv)) {
            JS_FreeValue(ctx, tv);
            return jsNewString(ctx, "");
        }
        return tv;
    }
    if (nt == 10 || nt == 2) {
        const nv = unsafe { JS_GetPropertyStr(ctx, this_val, "name") };
        if (jsIsUndefined(nv) || jsIsNull(nv)) {
            JS_FreeValue(ctx, nv);
            return jsNewString(ctx, "");
        }
        return nv;
    }
    const tn = unsafe { JS_GetPropertyStr(ctx, this_val, "tagName") };
    if (jsIsUndefined(tn) || jsIsNull(tn)) {
        JS_FreeValue(ctx, tn);
        return jsNewString(ctx, "");
    }
    return tn;
}

@c fn qjs_node_name_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return jsNewString(ctx, "#text");
}

@c fn qjs_node_name_comment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return jsNewString(ctx, "#comment");
}

@c fn qjs_node_name_frag(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return jsNewString(ctx, "#document-fragment");
}

fn wmMarkSubtreeScripts(ctx: *JSContext, root: JSValue) {
    if (root.tag != JS_TAG_OBJECT || jsIsNull(root)) return;
    let curr = unsafe { JS_GetPropertyStr(ctx, root, "firstChild") };
    while (curr.tag == JS_TAG_OBJECT && !jsIsNull(curr)) {
        let tag_v = unsafe { JS_GetPropertyStr(ctx, curr, "localName") };
        if (jsIsUndefined(tag_v) || jsIsNull(tag_v)) {
            JS_FreeValue(ctx, tag_v);
            tag_v = unsafe { JS_GetPropertyStr(ctx, curr, "tagName") };
        }
        if (!jsIsUndefined(tag_v) && !jsIsNull(tag_v)) {
            let len: usize = 0;
            const ptr = JS_ToCStringLen2(ctx, &len, tag_v, 0);
            if (ptr != null) {
                const is_script = std.ascii.eqlIgnoreCase(unsafe { ptr.?[0..len] }, "script");
                JS_FreeCString(ctx, ptr);
                if (is_script) {
                    * = unsafe { JS_SetPropertyStr(ctx, curr, "_alreadyStarted", jsBool(true)) };
                }
            }
        }
        JS_FreeValue(ctx, tag_v);
        wmMarkSubtreeScripts(ctx, curr);
        const nxt = unsafe { JS_GetPropertyStr(ctx, curr, "nextSibling") };
        JS_FreeValue(ctx, curr);
        curr = nxt;
    }
    JS_FreeValue(ctx, curr);
}

fn wmContainsScriptTag(s: []const u8): bool {
    if (s.len < 7) return false;
    let i: usize = 0;
    while (i + 7 <= s.len) : (i += 1) {
        if (s[i] == '<' && std.ascii.eqlIgnoreCase(s[i .. i + 7], "<script")) return true;
    }
    return false;
}

@c fn qjs_innerhtml_set_wrap(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const prev_set = unsafe { func_data[0] };
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let args: [1]JSValue = [v];
    const r = unsafe { JS_Call(ctx, prev_set, this_val, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) return r;
    JS_FreeValue(ctx, r);
    const alloc = std.heap.c_allocator;
    const s = csToSlice(ctx, alloc, v);
    defer unsafe { alloc.free(s); }
    if (wmContainsScriptTag(s)) {
        wmMarkSubtreeScripts(ctx, this_val);
    }
    return jsUndefined();
}

fn wmInstallNodeNameGetter(ctx: *JSContext, global_obj: JSValue, ctor_name: [*:0]const u8, getter_fn: @c fn(*JSContext, JSValue, i32, [*]const JSValue!) JSValue) {
    const ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (ctor.tag != JS_TAG_OBJECT && !JS_IsFunction(ctx, ctor)) return;
    const proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
    defer JS_FreeValue(ctx, proto);
    if (proto.tag != JS_TAG_OBJECT) return;
    webidlDefineGetterSetter(ctx, proto, "nodeName", getter_fn, null);
}

@c fn qjs_install_window_misc_tail(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    // 1. kitesurf.internals
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    if (JS_IsFunction(ctx, sym_ctor)) {
        const for_fn = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "for") };
        defer JS_FreeValue(ctx, for_fn);
        if (JS_IsFunction(ctx, for_fn)) {
            let sargs: [1]JSValue = [jsNewString(ctx, "kitesurf.internals")];
            const sym = unsafe { JS_Call(ctx, for_fn, sym_ctor, 1, @ptrCast(&sargs[0])) };
            JS_FreeValue(ctx, sargs[0]);
            if (!jsIsException(sym)) {
                const atom = JS_ValueToAtom(ctx, sym);
                let internals = JS_GetProperty(ctx, g, atom);
                if (internals.tag != JS_TAG_OBJECT || jsIsNull(internals)) {
                    JS_FreeValue(ctx, internals);
                    internals = JS_NewObject(ctx);
                    * = unsafe { JS_DefinePropertyValue(ctx, g, atom, JS_DupValue(ctx, internals), JS_PROP_C_W_E) };
                }
                const dfo = unsafe { JS_GetPropertyStr(ctx, internals, "demandFontOutlines") };
                if (!JS_IsFunction(ctx, dfo)) webidlDefineMethod(ctx, internals, "demandFontOutlines", qjs_ks_noop, 0);
                JS_FreeValue(ctx, dfo);
                const fic = unsafe { JS_GetPropertyStr(ctx, internals, "fontsInflightCount") };
                if (!JS_IsFunction(ctx, fic)) webidlDefineMethod(ctx, internals, "fontsInflightCount", qjs_ks_zero, 0);
                JS_FreeValue(ctx, fic);
                const fr = unsafe { JS_GetPropertyStr(ctx, internals, "fontsReady") };
                if (!JS_IsFunction(ctx, fr)) webidlDefineMethod(ctx, internals, "fontsReady", qjs_ks_fonts_ready, 0);
                JS_FreeValue(ctx, fr);
                const win = unsafe { JS_GetPropertyStr(ctx, g, "window") };
                if (win.tag == JS_TAG_OBJECT) {
                    const w_int = JS_GetProperty(ctx, win, atom);
                    if (w_int.tag != JS_TAG_OBJECT || jsIsNull(w_int)) {
                        * = unsafe { JS_DefinePropertyValue(ctx, win, atom, JS_DupValue(ctx, internals), JS_PROP_C_W_E) };
                    }
                    JS_FreeValue(ctx, w_int);
                }
                JS_FreeValue(ctx, win);
                JS_FreeValue(ctx, internals);
                JS_FreeAtom(ctx, atom);
            } else {
                JS_FreeValue(ctx, JS_GetException(ctx));
            }
            JS_FreeValue(ctx, sym);
        }
    }

    // 2. NodeName conformance
    wmInstallNodeNameGetter(ctx, g, "Element", qjs_node_name_el);
    wmInstallNodeNameGetter(ctx, g, "Node", qjs_node_name_node);
    wmInstallNodeNameGetter(ctx, g, "Text", qjs_node_name_text);
    wmInstallNodeNameGetter(ctx, g, "Comment", qjs_node_name_comment);
    wmInstallNodeNameGetter(ctx, g, "DocumentFragment", qjs_node_name_frag);

    // 3. Wrap Element.prototype.innerHTML setter to mark <script> as _alreadyStarted
    const el_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Element") };
    defer JS_FreeValue(ctx, el_ctor);
    if (el_ctor.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, el_ctor)) {
        const el_proto = unsafe { JS_GetPropertyStr(ctx, el_ctor, "prototype") };
        defer JS_FreeValue(ctx, el_proto);
        const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
        defer JS_FreeValue(ctx, obj_ctor);
        const gopd = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor") };
        defer JS_FreeValue(ctx, gopd);
        const dp = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "defineProperty") };
        defer JS_FreeValue(ctx, dp);
        if (el_proto.tag == JS_TAG_OBJECT && JS_IsFunction(ctx, gopd) && JS_IsFunction(ctx, dp)) {
            let gargs: [2]JSValue = [el_proto, jsNewString(ctx, "innerHTML")];
            const desc = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&gargs[0])) };
            JS_FreeValue(ctx, gargs[1]);
            if (!jsIsException(desc) && desc.tag == JS_TAG_OBJECT) {
                const prev_set = unsafe { JS_GetPropertyStr(ctx, desc, "set") };
                if (JS_IsFunction(ctx, prev_set)) {
                    let fd: [1]JSValue = [prev_set];
                    const wrap_set = unsafe { JS_NewCFunctionData2(ctx, qjs_innerhtml_set_wrap, "innerHTML", 1, 0, 1, @ptrCast(&fd[0])) };
                    const new_desc = JS_NewObject(ctx);
                    * = unsafe { JS_SetPropertyStr(ctx, new_desc, "get", JS_GetPropertyStr(ctx, desc, "get")) };
                    * = unsafe { JS_SetPropertyStr(ctx, new_desc, "set", wrap_set) };
                    * = unsafe { JS_SetPropertyStr(ctx, new_desc, "configurable", jsBool(true)) };
                    * = unsafe { JS_SetPropertyStr(ctx, new_desc, "enumerable", JS_GetPropertyStr(ctx, desc, "enumerable")) };
                    let dargs: [3]JSValue = [el_proto, jsNewString(ctx, "innerHTML"), new_desc];
                    const dr = unsafe { JS_Call(ctx, dp, obj_ctor, 3, @ptrCast(&dargs[0])) };
                    JS_FreeValue(ctx, dargs[1]);
                    JS_FreeValue(ctx, dr);
                    JS_FreeValue(ctx, new_desc);
                }
                JS_FreeValue(ctx, prev_set);
            }
            if (jsIsException(desc)) JS_FreeValue(ctx, JS_GetException(ctx));
            JS_FreeValue(ctx, desc);
        }
    }
    return jsUndefined();
}

// ============================================================================
// Origin (HTML Living Standard)
// ============================================================================

fn originCreateObject(ctx: *JSContext, is_opaque: bool, opaque_id: i32, origin_val: JSValue): JSValue {
    const obj = JS_NewObjectClass(ctx, g_origin_class_id);
    if (jsIsException(obj)) return obj;
    unsafe {
        JS_SetOpaque(obj, @ptrFromInt(1));
        * = JS_DefinePropertyValueStr(ctx, obj, "__origin_opaque", jsBool(is_opaque), 0);
        * = JS_DefinePropertyValueStr(ctx, obj, "__origin_id", jsInt(opaque_id), 0);
        * = JS_DefinePropertyValueStr(ctx, obj, "__origin_value", JS_DupValue(ctx, origin_val), 0);
    }
    return obj;
}

fn originIsOpaque(ctx: *JSContext, obj: JSValue): bool {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, "__origin_opaque") };
    const b = jsToBool(ctx, v);
    JS_FreeValue(ctx, v);
    return b;
}

fn originGetId(ctx: *JSContext, obj: JSValue): i32 {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, "__origin_id") };
    let out: i32 = 0;
    * = unsafe { JS_ToInt32(ctx, &out, v) };
    JS_FreeValue(ctx, v);
    return out;
}

fn originStringsEqual(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    let alen: usize = 0;
    let blen: usize = 0;
    const ap_opt = wmToStringSlice(ctx, a, &alen);
    if (ap_opt == null) return false;
    const bp_opt = wmToStringSlice(ctx, b, &blen);
    if (bp_opt == null) {
        if (ap := ap_opt) unsafe { JS_FreeCString(ctx, @ptrCast(ap)); }
        return false;
    }
    let eq = false;
    if (ap := ap_opt) {
        if (bp := bp_opt) {
            if (alen == blen) {
                eq = unsafe { std.mem.eql(u8, ap[0..alen], bp[0..blen]) };
            }
            unsafe { JS_FreeCString(ctx, @ptrCast(bp)); }
        }
        unsafe { JS_FreeCString(ctx, @ptrCast(ap)); }
    }
    return eq;
}

fn originCompareSameOrigin(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    const ao = originIsOpaque(ctx, a);
    const bo = originIsOpaque(ctx, b);
    if (ao != bo) return false;
    if (ao) {
        return originGetId(ctx, a) == originGetId(ctx, b);
    }
    const av = unsafe { JS_GetPropertyStr(ctx, a, "__origin_value") };
    const bv = unsafe { JS_GetPropertyStr(ctx, b, "__origin_value") };
    const eq = originStringsEqual(ctx, av, bv);
    JS_FreeValue(ctx, av);
    JS_FreeValue(ctx, bv);
    return eq;
}

@c fn qjs_origin_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    const id = g_origin_next_opaque_id;
    g_origin_next_opaque_id += 1;
    const empty = jsNewString(ctx, "");
    const obj = originCreateObject(ctx, true, id, empty);
    JS_FreeValue(ctx, empty);
    return obj;
}

@c fn qjs_origin_from(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'from' on 'Origin': 1 argument required, but only 0 present.");
    }
    const val = wmGetArg(argc, argv, 0);
    if (val.tag == JS_TAG_OBJECT) {
        if (JS_GetOpaque(val, g_origin_class_id) != null) {
            const is_op = originIsOpaque(ctx, val);
            const oid = originGetId(ctx, val);
            const ov = unsafe { JS_GetPropertyStr(ctx, val, "__origin_value") };
            const copy = originCreateObject(ctx, is_op, oid, ov);
            JS_FreeValue(ctx, ov);
            return copy;
        }
        const orig_prop = unsafe { JS_GetPropertyStr(ctx, val, "origin") };
        if (orig_prop.tag == JS_TAG_STRING) {
            let olen: usize = 0;
            const op_opt = wmToStringSlice(ctx, orig_prop, &olen);
            let is_null_str = false;
            if (op := op_opt) {
                is_null_str = unsafe { std.mem.eql(u8, op[0..olen], "null") };
                unsafe { JS_FreeCString(ctx, @ptrCast(op)); }
            }
            if (is_null_str) {
                JS_FreeValue(ctx, orig_prop);
                const id = g_origin_next_opaque_id;
                g_origin_next_opaque_id += 1;
                const empty = jsNewString(ctx, "");
                const obj = originCreateObject(ctx, true, id, empty);
                JS_FreeValue(ctx, empty);
                return obj;
            }
            const obj = originCreateObject(ctx, false, 0, orig_prop);
            JS_FreeValue(ctx, orig_prop);
            return obj;
        }
        JS_FreeValue(ctx, orig_prop);
    }
    return webidlThrowTypeError(ctx, "Cannot extract origin from value");
}

@c fn qjs_origin_get_opaque(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_origin_class_id) == null) return jsException();
    return jsBool(originIsOpaque(ctx, this_val));
}

@c fn qjs_origin_is_same_origin(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_origin_class_id) == null) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'isSameOrigin' on 'Origin': 1 argument required, but only 0 present.");
    }
    const other = wmGetArg(argc, argv, 0);
    if (webidlCheckBrand(ctx, other, g_origin_class_id) == null) return jsException();
    return jsBool(originCompareSameOrigin(ctx, this_val, other));
}

@c fn qjs_origin_is_same_site(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_origin_class_id) == null) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'isSameSite' on 'Origin': 1 argument required, but only 0 present.");
    }
    const other = wmGetArg(argc, argv, 0);
    if (webidlCheckBrand(ctx, other, g_origin_class_id) == null) return jsException();
    return jsBool(originCompareSameOrigin(ctx, this_val, other));
}

// ---------------------------------------------------------------------------
// NotRestoredReasonDetails / NotRestoredReasons (HTML Living Standard)
// ---------------------------------------------------------------------------

@c fn qjs_not_restored_reason_details_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_not_restored_reason_details_get_reason(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_not_restored_reason_details_class_id) == null) return jsException();
    return jsNewString(ctx, "");
}

@c fn qjs_not_restored_reason_details_to_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_not_restored_reason_details_class_id) == null) return jsException();
    const obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, obj, "reason", jsNewString(ctx, "")); }
    return obj;
}

@c fn qjs_not_restored_reasons_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_not_restored_reasons_get_src(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_not_restored_reasons_class_id) == null) return jsException();
    return jsNull();
}

@c fn qjs_not_restored_reasons_get_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_not_restored_reasons_class_id) == null) return jsException();
    return jsNull();
}

@c fn qjs_not_restored_reasons_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_not_restored_reasons_class_id) == null) return jsException();
    return jsNull();
}

@c fn qjs_not_restored_reasons_get_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_not_restored_reasons_class_id) == null) return jsException();
    return jsNull();
}

@c fn qjs_not_restored_reasons_get_reasons(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_not_restored_reasons_class_id) == null) return jsException();
    return jsNull();
}

@c fn qjs_not_restored_reasons_get_children(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_not_restored_reasons_class_id) == null) return jsException();
    return jsNull();
}

@c fn qjs_not_restored_reasons_to_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_not_restored_reasons_class_id) == null) return jsException();
    const obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "src", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "id", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "name", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "url", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "reasons", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "children", jsNull());
    }
    return obj;
}
